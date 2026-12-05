#include <qcodex/cache/contracts.hpp>
#include <qcodex/localization/message.hpp>
#include "images.hpp"
#include "dependencies.hpp"
#include "content_lease.hpp"
#include "../native/images.hpp"
#include <qcodex/io/error.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
namespace qcodex::asset_readers::ff24::catalog_detail {
    bool image_available(const asset::AssetRef &ref) {
        qcodex::asset_readers::ff24::catalog_detail::Occurrence parsed_value;
        diagnostics::Failure parsed_failure;
        const bool parsed = occurrence(ref, parsed_value, parsed_failure);
        return parsed && parsed_value.kind == 21;
    }
    bool read_image_data(const native::ImageInput &snapshot,
        const source::SourceContext &installation,
        const asset::ImageReadOptions &options,
        const native::CdnStore &cdn,
        const compression::Oodle &decoder,
        ContentLease &lease,
        asset::ImageData &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        // 一个预览读取内共享冻结 XSUB 目录。仅在成功解码后发布该图实际读到的缓存句柄。
        std::vector<std::shared_ptr<const io::ReadOnlyFile>> read_caches;
        asset::ImageData pixels;
        if (!native::read_image(snapshot,
                options,
                [&](std::uint64_t key,
                    std::size_t size,
                    native::StreamData &operation_output,
                    diagnostics::Failure &operation_failure) -> bool {
            if (!lease.streams) {
                qcodex::asset_readers::ff24::native::Streams value;
                if (!native::Streams::open(installation.dependency_root, value, operation_failure, cancel)) {
                    return false;
                }
                lease.streams = std::make_shared<native::Streams>(std::move(value));
            }
            qcodex::asset_readers::ff24::native::StreamData local_value;
            diagnostics::Failure local_failure;
            const bool local = lease.streams->read(key, size, decoder, local_value, local_failure, cancel);
            if (local) {
                operation_output = std::move(local_value);
                return true;
            }
            if (local_failure.code != "missing_stream" && local_failure.code != "missing_cdn") {
                operation_failure = local_failure;
                return false;
            }
            qcodex::asset_readers::ff24::native::CdnData data_input_value;
            const auto lookup = options.mip ? &native::CdnStore::read : &native::CdnStore::read_available_image;
            if (!(cdn.*lookup)(*lease.streams,
                    installation.dependency_root,
                    key,
                    size,
                    decoder,
                    data_input_value,
                    operation_failure,
                    cancel,
                    options.stream_progress)) {
                return false;
            }
            auto data = std::move(data_input_value);
            if (data.lease) {
                read_caches.push_back(data.lease);
            }
            operation_output = std::move(data.data);
            return true;
        },
                pixels,
                operation_failure,
                cancel)) {
            return false;
        }
        lease.caches.insert(lease.caches.end(), read_caches.begin(), read_caches.end());
        operation_output = std::move(pixels);
        return true;
    }
    bool image(const std::shared_ptr<cache::ICache> &cpu_cache,
        const source::SourceContext &installation,
        const asset::AssetRef &ref,
        const asset::ImageReadOptions &options,
        const native::CdnStore &cdn,
        asset::SourceImage &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        const catalog::IReferences *references,
        ContentLease *batch_lease) try {
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        qcodex::asset_readers::ff24::catalog_detail::Occurrence selected;
        if (!occurrence(ref, selected, operation_failure)) {
            return false;
        }
        if (selected.kind != 21) {
            operation_failure = diagnostics::Failure{"unsupported_asset",
                qcodex::localization::message("message.images.iw_ff24_occurrence_is_not_an_image")};
            return false;
        }
        qcodex::compression::Oodle decoder;
        if (!compression::Oodle::open(decoder, operation_failure, cancel)) {
            return false;
        }
        std::shared_ptr<const qcodex::asset_readers::ff24::catalog_detail::LoadedSource> root;
        if (!load_records(cpu_cache, installation, ref, decoder, root, operation_failure, cancel, selected.ordinal)) {
            return false;
        }
        std::size_t at;
        if (!root->header(ref, at, operation_failure)) {
            return false;
        }
        asset::SourceImage result;
        static_cast<asset::SourceReceipt &>(result) = root->receipt;
        result.asset = ref;
        auto lease = std::make_shared<ContentLease>();
        lease->sources.push_back(root->receipt.lease);
        Dependencies dependencies(cpu_cache, installation, references, decoder, cancel);
        native::ImageInput snapshot;
        if (selected.key >> 63) {
            qcodex::asset_readers::ff24::catalog_detail::ResolvedRecord definition;
            if (!dependencies.resolve(21, selected.key, definition, operation_failure)) {
                return false;
            }
            qcodex::asset_readers::ff24::native::ImageInput read_1;
            if (!native::image_input(definition.source->records, definition.header, read_1, operation_failure)) {
                return false;
            }
            snapshot = std::move(read_1);
        } else {
            qcodex::asset_readers::ff24::native::ImageInput read_2;
            if (!native::image_input(root->records, at, read_2, operation_failure)) {
                return false;
            }
            snapshot = std::move(read_2);
        }
        // Snapshots own their bytes. Publication keeps physical guards, not arenas.
        root.reset();
        for (const auto &[id, observation] : dependencies.observations()) {
            result.dependencies.push_back(observation.ref);
            if (!source_components(result, observation.receipt, operation_failure)) {
                return false;
            }

            lease->sources.push_back(observation.receipt.lease);
        }
        if (batch_lease) {
            lease->streams = batch_lease->streams;
        }
        const bool decoded = read_image_data(
            snapshot, installation, options, cdn, decoder, *lease, result.image, operation_failure, cancel);
        if (batch_lease) {
            // 单图仍核验 FastFile 和实际读取的 CDN 缓存。流包由同一次组成读取持有并核验。
            batch_lease->streams = std::move(lease->streams);
        }
        if (!decoded) {
            return false;
        }
        result.lease = lease;
        if (!stream_components(result, *lease, operation_failure)) {
            return false;
        }

        if (!lease->verify(operation_failure)) {
            return false;
        }

        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        operation_output = std::move(result);
        return true;

    } catch (const std::bad_alloc &) {
        operation_failure = diagnostics::Failure{
            "resource_limit", qcodex::localization::message("message.images.iw_ff24_image_allocation_failed")};
        return false;
    }
} // namespace qcodex::asset_readers::ff24::catalog_detail
