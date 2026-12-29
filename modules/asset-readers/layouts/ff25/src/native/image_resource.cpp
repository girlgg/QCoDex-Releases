#include <qcodex/serialization/binary.hpp>
#include <qcodex/localization/message.hpp>
// Resources retain source image ownership.
#include "image_resource.hpp"
#include "images.hpp"
#include "fastfile/source_input.hpp"
#include <qcodex/io/error.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>

namespace qcodex::asset_readers::ff25::native::storage {
    struct ImageIdentity {
        std::string provider, family, format_version, adapter_revision;
    };
    /// @brief ff25.material-image/1 的私有记录；三个原始字节字段均以 CBOR major type 2 保存。
    struct ImageSnapshot {
        serialization::Binary header, streams, resident;
        ImageIdentity identity;
        std::string source_path, input_sha256, reader_revision;
        bool patched = false;
        std::optional<ImageCoordinates> source_layout;
    };
}
template<> struct glz::meta<qcodex::asset_readers::ff25::native::storage::ImageSnapshot> {
    using T = qcodex::asset_readers::ff25::native::storage::ImageSnapshot;
    static constexpr auto value = glz::object("header",
        &T::header,
        "streams",
        &T::streams,
        "resident",
        &T::resident,
        "identity",
        &T::identity,
        "source_path",
        &T::source_path,
        "input_sha256",
        &T::input_sha256,
        "reader_revision",
        &T::reader_revision,
        "patched",
        &T::patched,
        "source_layout",
        &T::source_layout);
    static constexpr bool requires_key(std::string_view key, bool) {
        return key != "source_path" && key != "patched" && key != "source_layout";
    }
};
namespace qcodex::asset_readers::ff25::native {
    ImageStreams::ImageStreams(const source::SourceContext &installation,
        CdnStore &cdn,
        std::optional<std::uint32_t> mip,
        const asset::StreamProgressSink &progress,
        std::stop_token stop,
        cache::ICache *indices)
        : installation(installation), cdn(cdn), mip(mip), progress(progress), stop(stop), indices(indices) {}
    bool ImageStreams::read(std::uint64_t key, std::size_t size, StreamData &output, diagnostics::Failure &failure) {
        QCODEX_MEASURE_SCOPE(Ff25::ReadImageStream);
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        std::call_once(streams_once, [&] {
            Streams local;
            streams_ready = Streams::open_images(installation, local, streams_failure, stop, indices);
            if (streams_ready) {
                streams.emplace(std::move(local));
            }
        });
        if (!streams_ready) {
            failure = streams_failure;
            return false;
        }
        diagnostics::Failure local_failure;
        if (streams->read(key, size, output, local_failure, stop)) {
            return true;
        }
        if (local_failure.code != "missing_stream") {
            failure = std::move(local_failure);
            return false;
        }
        CdnData found;
        std::call_once(catalog_once, [&] {
            catalog_ready = cdn.prepare_session(installation.asset_root, catalog_session, catalog_failure, stop);
        });
        if (!catalog_ready) {
            failure = catalog_failure;
            return false;
        }
        const auto lookup = mip ? &CdnStore::read : &CdnStore::read_available_image;
        if (!(cdn.*lookup)(installation.asset_root,
                *streams,
                key,
                size,
                found,
                failure,
                stop,
                [this](const asset::StreamProgress &value) {
            updates.dispatch(value, progress);
        },
                &catalog_session)) {
            return false;
        }
        {
            const std::lock_guard lock(files_mutex);
            files.insert(files.end(), found.leases.begin(), found.leases.end());
        }
        output = std::move(found.data);
        return true;
    }
    bool ImageStreams::bind(asset::SourceReceipt &source, diagnostics::Failure &failure) const {
        if (!catalog_session.verify_cache_packages(failure, stop)) {
            return false;
        }
        struct Inputs final : asset::ISourceLease {
            std::shared_ptr<const asset::ISourceLease> source, catalog;
            bool verify(diagnostics::Failure &failure) const override {
                return (!source || source->verify(failure)) && catalog->verify(failure);
            }
        };
        if (catalog_ready) {
            auto inputs = std::make_shared<Inputs>();
            inputs->source = source.lease;
            inputs->catalog = catalog_session.lease();
            source.lease = std::move(inputs);
        }
        auto inputs = files;
        if (streams) {
            const auto local = streams->leases();
            inputs.insert(inputs.end(), local.begin(), local.end());
        }
        if (inputs.empty()) {
            return true;
        }
        for (const auto &file : inputs) {
            source.components.push_back(
                {file->path(), file->opened_observation().size, file->opened_observation().revision_key()});
        }
        source.lease =
            fastfile::source_lease(std::move(inputs), streams ? streams->bind_lease(source.lease) : source.lease);
        return true;
    }
    namespace {
        bool read_image_snapshot(
            const asset::ProviderPayload &payload, storage::ImageSnapshot &snapshot, diagnostics::Failure &failure) {
            if (payload.provider_id != "native" || payload.format != "ff25.material-image" || payload.version != 1) {
                failure = diagnostics::Failure{"invalid_image_resource",
                    qcodex::localization::message("message.image-resource.unsupported_retained_image_snapshot")};
                return false;
            }
            constexpr glz::opts options_cbor{.format = glz::CBOR,
                .error_on_unknown_keys = false,
                .skip_null_members = false,
                .error_on_missing_keys = true};
            const auto parse_error = glz::read<options_cbor>(snapshot, payload.bytes);
            if (parse_error) {
                failure = {"invalid_image_resource", glz::format_error(parse_error, payload.bytes)};
                return false;
            }
            if (parse_error.count != payload.bytes.size()) {
                failure = {"invalid_image_resource", "Trailing bytes in retained image snapshot"};
                return false;
            }
            return true;
        }
    }
    bool restore_image_payload(
        const asset::ProviderPayload &payload, ImageInput &output, diagnostics::Failure &failure) {
        storage::ImageSnapshot snapshot;
        if (!read_image_snapshot(payload, snapshot, failure)) {
            return false;
        }
        output = {std::move(snapshot.header.bytes),
            std::move(snapshot.streams.bytes),
            std::move(snapshot.resident.bytes),
            std::move(snapshot.source_layout)};
        return true;
    }

    bool retain_image_payload(const asset::SourceReceipt &source,
        ImageInput input,
        asset::ProviderPayload &output,
        diagnostics::Failure &failure) {
        std::string path;
        if (!io::encode_path(source.path, path, failure)) {
            return false;
        }
        const storage::ImageSnapshot snapshot{{std::move(input.header)},
            {std::move(input.streams)},
            {std::move(input.resident)},
            {source.identity.provider_id,
                source.identity.family_id,
                source.identity.format_version,
                source.adapter_revision},
            std::move(path),
            source.input_sha256,
            source.reader_revision,
            source.patched,
            std::move(input.source_layout)};
        std::string wire;
        if (const auto error = glz::write_cbor(snapshot, wire)) {
            failure = {"invalid_image_resource", glz::format_error(error, wire)};
            return false;
        }
        output = {"native", "ff25.material-image", 1, fastfile::Bytes(wire.begin(), wire.end())};
        return true;
    }

    bool read_image_resource(const source::SourceContext &installation,
        const asset::SourceReceipt &source,
        const asset::MaterialImage &image,
        std::uint32_t index,
        const asset::ImageReadOptions &options,
        CdnStore &cdn,
        asset::SourceMaterialImage &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        cache::ICache &indices) try {
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (!source.lease->verify(operation_failure)) {
            return false;
        }

        storage::ImageSnapshot snapshot;
        if (!read_image_snapshot(image.payload, snapshot, operation_failure)) {
            return false;
        }
        const auto &identity = snapshot.identity;
        if (identity.provider != source.identity.provider_id || identity.family != source.identity.family_id ||
            identity.format_version != source.identity.format_version ||
            identity.adapter_revision != source.adapter_revision ||
            snapshot.reader_revision != source.reader_revision || snapshot.input_sha256.empty()) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message(
                    "message.image-resource.image_snapshot_belongs_to_a_different_source_reader")};
            return false;
        }
        ImageInput input{std::move(snapshot.header.bytes),
            std::move(snapshot.streams.bytes),
            std::move(snapshot.resident.bytes),
            std::move(snapshot.source_layout)};
        if (!input.source_slots_are_clear()) {
            operation_failure = diagnostics::Failure{"invalid_image_resource",
                qcodex::localization::message("message.image-resource.retained_image_has_unclean_object_references")};
            return false;
        }
        asset::ImageData metadata;
        if (!describe_image(input, metadata, operation_failure)) {
            return false;
        }
        if (metadata.logical_key != image.description.logical_key) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.image-resource.retained_image_key_differs_from_metadata")};
            return false;
        }
        ImageStreams image_streams(installation, cdn, options.mip, options.stream_progress, stop, &indices);
        asset::ImageData decoded;
        if (!read_image(input,
                options,
                [&](std::uint64_t key, std::size_t size, StreamData &output, diagnostics::Failure &failure) {
            return image_streams.read(key, size, output, failure);
        },
                decoded,
                operation_failure,
                stop)) {
            return false;
        }
        decoded.name = image.description.name;
        decoded.map_mip_streamable = image.description.map_mip_streamable;
        asset::SourceMaterialImage result;
        static_cast<asset::SourceReceipt &>(result) = source;
        result.image_index = index;
        result.image = {std::move(decoded), image.payload, {}, image.source_asset_id};
        if (!image_streams.bind(result, operation_failure)) {
            return false;
        }
        if (!source.lease->verify(operation_failure)) {
            return false;
        }

        if (!result.lease->verify(operation_failure)) {
            return false;
        }

        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        operation_output = std::move(result);
        return true;

    } catch (const std::system_error &e) {
        operation_failure = diagnostics::Failure{"io_error", io::error_message(e.code())};
        return false;
    }
} // namespace qcodex::asset_readers::ff25::native
