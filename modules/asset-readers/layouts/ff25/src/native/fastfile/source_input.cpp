#include <qcodex/localization/message.hpp>
#include <qcodex/measurement/scope.hpp>
#include "source_input.hpp"
#include "patch.hpp"
#include "zone/zone.hpp"
#include "../oodle.hpp"
#include <qcodex/io/path.hpp>
#include <qcodex/io/error.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/io/fields.hpp>
#include <format>
#include <chrono>
#include <algorithm>

namespace qcodex::asset_readers::ff25::native::fastfile {
    namespace {
        constexpr std::string_view file_observation_schema = "qcodex.source-file-metadata/1";

        bool observe_source(const std::filesystem::path &path,
            bool allow_patch,
            std::vector<std::shared_ptr<const io::ReadOnlyFile>> &observations,
            std::optional<std::string> &observed,
            diagnostics::Failure &failure) {
            io::ReadOnlyFile ff_file;
            if (!io::ReadOnlyFile::open(path, ff_file, failure)) {
                return false;
            }
            observations.push_back(std::make_shared<io::ReadOnlyFile>(std::move(ff_file)));
            auto patch = path;
            patch.replace_extension(L".fp");
            if (allow_patch) {
                std::filesystem::file_status status;
                if (!io::query_status(patch, status, failure)) {
                    return false;
                }
                if (std::filesystem::exists(status)) {
                    io::ReadOnlyFile patch_file;
                    if (!io::ReadOnlyFile::open(patch, patch_file, failure)) {
                        return false;
                    }
                    observations.push_back(std::make_shared<io::ReadOnlyFile>(std::move(patch_file)));
                }
            }
            std::vector<asset::SourceComponent> components;
            for (const auto &observed_file : observations) {
                components.push_back({observed_file->path(),
                    observed_file->opened_observation().size,
                    observed_file->opened_observation().revision_key(),
                    observed_file->opened_observation().modified});
            }
            if (!input_observation(components, observed, failure)) {
                return false;
            }
            return true;
        }
        class Lease final : public asset::ISourceLease {
        public:
            explicit Lease(std::vector<std::shared_ptr<const io::ReadOnlyFile>> sources,
                std::shared_ptr<const asset::ISourceLease> parent = {})
                : sources(std::move(sources)), parent(std::move(parent)) {}
            bool relation_inputs(asset::RelationInputs &inputs) const override {
            for (const auto &source : sources) {
                inputs.files.insert(source->path());
            }
            return !parent || inputs.collect(parent);
        }
        bool verify(diagnostics::Failure &operation_failure) const override {
                if (this->parent) {
                    if (!this->parent->verify(operation_failure)) {
                        return false;
                    }
                }
                for (const auto &source : this->sources) {
                    if (!source->verify(operation_failure)) {
                        return false;
                    }
                }
                return true;
            }

        private:
            std::vector<std::shared_ptr<const io::ReadOnlyFile>> sources;
            std::shared_ptr<const asset::ISourceLease> parent;
        };
        class DecoderLease final : public asset::ISourceLease {
        public:
            DecoderLease(std::shared_ptr<const asset::ISourceLease> inputs, std::shared_ptr<const Oodle> decoder)
                : inputs(std::move(inputs)), decoder(std::move(decoder)) {}
            bool relation_inputs(asset::RelationInputs &inputs) const override {
            inputs.decoder = true;
            return inputs.collect(this->inputs);
        }
        bool verify(diagnostics::Failure &operation_failure) const override {
                if (!this->inputs->verify(operation_failure)) {
                    return false;
                }

                return this->decoder->verify(operation_failure);
            }

        private:
            std::shared_ptr<const asset::ISourceLease> inputs;
            std::shared_ptr<const Oodle> decoder;
        };
        class MembershipLease final : public asset::ISourceLease {
        public:
            std::shared_ptr<const asset::ISourceLease> parent;
            std::vector<asset::SourcePathState> paths;
            bool relation_inputs(asset::RelationInputs &inputs) const override {
            for (const auto &state : paths) {
                if (!state.exists) {
                    inputs.absent.insert(state.path);
                } else {
                    inputs.files.insert(state.path);
                }
            }
            return inputs.collect(parent);
        }
        bool verify(diagnostics::Failure &operation_failure) const override {
                if (!parent->verify(operation_failure)) {
                    return false;
                }

                for (const auto &state : paths) {
                    std::filesystem::file_status status;
                    if (!io::query_status(state.path, status, operation_failure)) {
                        return false;
                    }
                    if (std::filesystem::exists(status) != state.exists) {
                        operation_failure = diagnostics::Failure{"source_changed",
                            localization::message(
                                "message.map-names.map_patch_membership_changed_before_name_publication")};
                        return false;
                    }
                }
                return true;
            }
        };
    } // namespace
    const io::ReadOnlyFile *patch_payload(std::span<const std::shared_ptr<const io::ReadOnlyFile>> files) {
        if (files.size() == 2 && files[1]->opened_observation().size != 0) {
            return files[1].get();
        }
        return nullptr;
    }
    std::shared_ptr<const asset::ISourceLease> source_lease(
        std::vector<std::shared_ptr<const io::ReadOnlyFile>> files, std::shared_ptr<const asset::ISourceLease> parent) {
        return std::make_shared<Lease>(std::move(files), std::move(parent));
    }
    asset::SourceAdapterDescription source_description() {
        return {{"native", "fastfile", "25"},
            "fastfile25-source-1",
            "ff25-native-directory-3",
            "fastfiles-and-stream-packages"};
    }
    asset::SourceAdapterDescription container_description() {
        return {{"native", "stream-package", "23"},
            "stream-package23-source-1",
            "kapi23-objects-1",
            "stream-package-objects"};
    }
    bool checked_source_path(const source::SourceContext &installation,
        const std::filesystem::path &selected,
        std::filesystem::path &operation_output,
        diagnostics::Failure &operation_failure) {
        const bool container = installation.identity == container_description().identity;
        const auto desc = container ? container_description() : source_description();
        if (installation.identity != desc.identity || installation.adapter_revision != desc.adapter_revision) {
            operation_failure = diagnostics::Failure{"unsupported_build",
                qcodex::localization::message(
                    "message.source-input.iw_ff25_source_reader_identity_differs_from_installation")};
            return false;
        }
        std::filesystem::file_status selected_status;
        if (!io::query_link_status(selected, selected_status, operation_failure)) {
            return false;
        }
        if (!selected.is_absolute() || !std::filesystem::is_regular_file(selected_status) ||
            std::filesystem::is_symlink(selected_status)) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message(
                    "message.source-input.source_must_be_a_direct_regular_file_in_the_registered_asset_root")};
            return false;
        }
        std::filesystem::path path;
        if (!io::resolve_path(selected, path, operation_failure)) {
            return false;
        }
        std::filesystem::path root;
        if (!io::resolve_path(installation.asset_root, root, operation_failure)) {
            return false;
        }
        bool inside;
        if (!io::same_file(path.parent_path(), root, inside, operation_failure)) {
            return false;
        }
        if (!inside || (!container_source(path) && (container || !io::filename_equals(path.extension(), L".ff")))) {
            operation_failure = diagnostics::Failure{"unsupported_source",
                qcodex::localization::message(
                    "message.source-input.source_requires_a_direct_supported_resource_of_the_registered_asset_root")};
            return false;
        }
        operation_output = std::move(path);
        return true;
    }
    bool input_observation(const std::vector<asset::SourceComponent> &components,
        std::optional<std::string> &operation_output,
        diagnostics::Failure &operation_failure) {
        io::FieldWriter fields;
        fields.text(file_observation_schema);
        for (const auto &component : components) {
            std::string path;
            if (!io::encode_path(io::path_key(component.path), path, operation_failure)) {
                return false;
            }
            fields.text(path);
            fields.optional(component.revision);
        }
        operation_output = fields.token();
        return true;
    }

    bool input_observation_matches(std::string_view token, std::string_view source_path) {
        diagnostics::Failure failure;
        std::vector<std::uint8_t> bytes;
        std::filesystem::path source;
        if (!io::decode_field_token(token, bytes, failure) || !io::decode_path(source_path, source, failure)) {
            return false;
        }
        io::FieldReader fields(bytes);
        std::string schema, observed_path, expected_path;
        std::optional<std::string> revision;
        auto path = io::path_key(source);
        if (!fields.text(schema, failure) || schema != file_observation_schema ||
            !io::encode_path(path, expected_path, failure) || !fields.text(observed_path, failure) ||
            observed_path != expected_path || !fields.optional(revision, failure) || !revision || revision->empty()) {
            return false;
        }
        if (fields.finish(failure)) {
            return true;
        }
        path.replace_extension(L".fp");
        return io::encode_path(path, expected_path, failure) && fields.text(observed_path, failure) &&
            observed_path == expected_path && fields.optional(revision, failure) && revision && !revision->empty() &&
            fields.finish(failure);
    }

    bool indexed_input_revision(const source::SourceContext &installation,
        const asset::SourceAdapterDescription &descriptor,
        std::span<const std::shared_ptr<const io::ReadOnlyFile>> files,
        std::stop_token stop,
        std::optional<std::string> &output,
        diagnostics::Failure &failure) {
        if (!installation.indexed_revision) {
            output.reset();
            return true;
        }
        std::vector<source::ObservedFile> observed;
        for (const auto &file : files) {
            const auto &metadata = file->opened_observation();
            observed.push_back({file->path(), metadata.size, metadata.modified});
        }
        return (*installation.indexed_revision)(descriptor.identity,
            descriptor.adapter_revision,
            descriptor.reader_revision,
            observed,
            stop,
            output,
            failure);
    }

    bool SourceInputLoader::decoder(std::shared_ptr<const Oodle> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) const {
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        const std::lock_guard lock(mutex);
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (!input_decoder) {
            qcodex::compression::Oodle decoder;
            if (!Oodle::open(decoder, operation_failure, cancel)) {
                return false;
            }
            input_decoder = std::make_shared<const Oodle>(std::move(decoder));
        }
        if (!input_decoder->verify(operation_failure)) {
            return false;
        }

        operation_output = input_decoder;
        return true;
    }
    bool SourceInputLoader::observe_inputs(const source::SourceContext &installation,
        const std::filesystem::path &selected,
        std::shared_ptr<const PhysicalInputs> &output,
        diagnostics::Failure &failure,
        std::stop_token stop) const {
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        std::filesystem::path path;
        if (!checked_source_path(installation, selected, path, failure)) {
            return false;
        }
        io::FieldWriter fields;
        if (!append_reader_context(fields, installation, failure)) {
            return false;
        }
        fields.text("ff25.physical-inputs/1");
        std::string encoded;
        if (!io::encode_path(io::path_key(path), encoded, failure)) {
            return false;
        }
        fields.text(encoded);
        const std::string key(fields.bytes.begin(), fields.bytes.end());
        const auto scope = iw_fastfile::input_scope(installation.dependency_root);
        const auto epoch = cache->generation(scope);
        ReadBuilds::Read<PhysicalInputs> build(builds, key, epoch, stop);
        if (!build.can_read(failure)) {
            return false;
        }
        if (auto value = build.value ? build.value : cache->get<PhysicalInputs>(key, scope)) {
            diagnostics::Failure changed;
            if (value->lease->verify(changed)) {
                QCODEX_MEASURE_COUNT(Ff25::PhysicalInputsReused, 1);
                output = std::move(value);
                build.publish(output);
                return true;
            }
        }
        auto value = std::make_shared<PhysicalInputs>();
        value->path = path;
        const bool allow_patch = !container_source(path);
        if (!observe_source(path, allow_patch, value->files, value->observation, failure)) {
            return false;
        }
        QCODEX_MEASURE_COUNT(Ff25::PhysicalInputsOpened, value->files.size());
        value->lease = source_lease(value->files);
        if (allow_patch) {
            auto patch = path;
            patch.replace_extension(L".fp");
            auto membership = std::make_shared<MembershipLease>();
            membership->parent = value->lease;
            membership->paths.push_back({patch, value->files.size() == 2});
            value->lease = std::move(membership);
        }
        const auto descriptor =
            installation.identity == container_description().identity ? container_description() : source_description();
        if (!indexed_input_revision(installation, descriptor, value->files, stop, value->indexed_revision, failure)) {
            return false;
        }
        if (!value->lease->verify(failure) || !cache->manage(value, 1024, failure)) {
            return false;
        }
        cache->retain(key, value, 1024, epoch, scope);
        output = std::move(value);
        build.publish(output);
        return true;
    }
    struct SourceInputLoader::PhysicalSource {
        std::filesystem::path path;
        std::vector<std::shared_ptr<const io::ReadOnlyFile>> files;
        std::optional<EmbeddedRegion> embedded;
        std::optional<std::string> observation, indexed_revision;
        std::shared_ptr<const asset::ISourceLease> lease;
        Region base;
        std::optional<Region> patch;
    };

    namespace {
        std::size_t range_cost(const RangedSource &source) {
            return sizeof(RangedSource) + 4096 + (source.blocks ? sizeof(iw_fastfile::Blocks) + 65536 : 0);
        }

        /// @brief 范围目录只依赖实际 FF/FP 与嵌入区，不使用整个调用图的输入戳。
        bool range_key(const source::SourceContext &installation,
            const std::filesystem::path &path,
            const std::string &revision,
            const std::optional<EmbeddedRegion> &embedded,
            std::string &key,
            diagnostics::Failure &failure) {
            std::string encoded;
            io::FieldWriter fields;
            if (!append_reader_context(fields, installation, failure) ||
                !io::encode_path(io::path_key(path), encoded, failure)) {
                return false;
            }
            fields.text("ff25.range-source/4");
            fields.text(revision);
            fields.text(encoded);
            fields.flag(embedded.has_value());
            if (embedded) {
                fields.number(embedded->ordinal);
                fields.number(embedded->key);
                fields.number(embedded->offset);
                fields.number(embedded->size);
            }
            key.assign(fields.bytes.begin(), fields.bytes.end());
            return true;
        }

        std::uint64_t retention_cost(const RangedSource &value) {
            return range_cost(value) + (value.blocks ? 256 * 1024 : 0) + value.input.payload.header.capacity() +
                value.input.payload.metadata.capacity() + value.input.payload.body.capacity() +
                value.input.directory_memory.bytes();
        }

        bool reserve_directory(SourceInput &input, diagnostics::Failure &failure) {
            const auto &cpu = input.payload.cpu;
            return !cpu ||
                cpu->grow(input.directory_memory, input.payload.metadata.size() * 4 + cpu->policy().batch, failure);
        }
        bool settle_directory(SourceInput &input, diagnostics::Failure &failure) {
            const auto &cpu = input.payload.cpu;
            if (!cpu) {
                return true;
            }
            const auto bytes = input.directory.assets.capacity() * sizeof(AssetRange) +
                (input.prepared_directory ? input.prepared_directory->bytes : 0);
            if (bytes > input.directory_memory.bytes() && !cpu->grow(input.directory_memory, bytes, failure)) {
                return false;
            }
            input.directory_memory.observe(bytes);
            input.directory_memory.shrink(bytes);
            input.directory_memory.retain();
            return true;
        }
    }

    bool SourceInputLoader::freeze(const source::SourceContext &installation,
        const std::filesystem::path &selected,
        std::optional<EmbeddedRegion> embedded,
        PhysicalSource &output,
        diagnostics::Failure &failure,
        std::stop_token stop) const {
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        PhysicalSource result;
        result.embedded = embedded;
        std::shared_ptr<const PhysicalInputs> physical;
        if (!observe_inputs(installation, selected, physical, failure, stop)) {
            return false;
        }
        result.path = physical->path;
        result.files = physical->files;
        result.observation = physical->observation;
        result.indexed_revision = physical->indexed_revision;
        result.lease = physical->lease;
        if (embedded) {
            ContainerDirectory directory;
            if (!ContainerDirectory::open(physical->files.front(), directory, failure, stop) ||
                !directory.verify_region(*embedded, failure, stop)) {
                return false;
            }
        } else if (!io::filename_equals(result.path.extension(), L".ff")) {
            failure = {"unsupported_source",
                localization::message("message.source-input.a_stream_package_requires_an_embedded_fastfile_locator")};
            return false;
        }
        const auto &file = result.files.front();
        result.base = {file,
            embedded ? embedded->offset : 0,
            embedded ? embedded->size : file->opened_observation().size,
            true,
            {}};
        if (const auto *patch = patch_payload(result.files)) {
            result.patch = Region{result.files[1], 0, patch->opened_observation().size, true, {}};
        }
        output = std::move(result);
        return true;
    }

    bool SourceInputLoader::complete(SourceInput &input,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const asset::SourceProgressSink &progress) const {
        if (progress) {
            progress({asset::SourcePhase::transport, 0, 0});
        }
        const auto started = std::chrono::steady_clock::now();
        auto prefix_length = input.body_source.size;
        for (const auto &entry : input.directory.assets) {
            if (entry.size > prefix_length) {
                prefix_length = 0;
                break;
            }
            prefix_length -= entry.size;
        }
        std::shared_ptr<const Oodle> retained_decoder;
        if (!decoder(retained_decoder, failure, stop) ||
            !complete_body(input.body_source,
                [retained_decoder, stop](ByteSpan packed, std::span<std::uint8_t> out, diagnostics::Failure &error) {
            return retained_decoder->decompress(packed, out, error, stop);
        },
                input.payload,
                failure,
                stop,
                prefix_length)) {
            return false;
        }
        input.timings.transport_ms +=
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
        if (progress) {
            progress({asset::SourcePhase::directory, 0, 0});
        }
        const auto directory_started = std::chrono::steady_clock::now();
        if (!prepare_asset_directory(input.payload, input.directory, input.prepared_directory, failure, stop) ||
            !settle_directory(input, failure)) {
            return false;
        }
        input.timings.directory_ms +=
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - directory_started).count();
        input.receipt.lease = std::make_shared<DecoderLease>(input.receipt.lease, std::move(retained_decoder));
        return input.receipt.lease->verify(failure);
    }

    bool SourceInputLoader::load(const PhysicalSource &source,
        SourceInput &output,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const asset::SourceProgressSink &progress,
        LoadMode mode) const {
        const bool directory_only = mode != LoadMode::complete;
        const bool budgeted = mode != LoadMode::directory;
        SourceInput result;
        result.embedded = source.embedded;
        auto region = source.base;
        auto patch = source.patch;
        if (budgeted) {
            region.cpu = cache->budget();
            if (patch) {
                patch->cpu = region.cpu;
            }
        }
        if (progress) {
            progress({asset::SourcePhase::transport, 0, 0});
        }
        const auto started = std::chrono::steady_clock::now();
        NativePayload raw;
        if (!read_transport(region, patch, raw, result.body_source, failure, stop)) {
            return false;
        }
        result.timings.transport_ms =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
        const auto desc = source_description();
        result.receipt.identity = desc.identity;
        result.receipt.adapter_revision = desc.adapter_revision;
        result.receipt.reader_revision = desc.reader_revision;
        result.receipt.path = source.path;
        result.receipt.format = "IWffa100";
        result.receipt.patched = raw.patch.has_value();
        if (progress) {
            progress({asset::SourcePhase::patch, 0, 0});
        }
        std::string stem;
        if (!io::encode_path(source.path.stem(), stem, failure)) {
            return false;
        }
        const auto patch_started = std::chrono::steady_clock::now();
        if (!apply_metadata_patch(std::move(raw),
                source.embedded ? std::format("{:016x}:{}", source.embedded->key, source.embedded->ordinal) : stem,
                result.payload,
                failure,
                stop)) {
            return false;
        }
        result.payload.settle();
        result.timings.patch_ms =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - patch_started).count();
        for (const auto &file : source.files) {
            result.receipt.components.push_back(
                {file->path(), file->opened_observation().size, file->opened_observation().revision_key()});
        }
        result.receipt.observation_key = source.observation;
        if (!source.observation) {
            failure = {"source_changed", "Physical inputs have no stable observation"};
            return false;
        }
        result.receipt.input_sha256 = source.indexed_revision ? *source.indexed_revision : *source.observation;
        result.payload.leases.clear();
        result.receipt.lease = source.lease ? source.lease : source_lease(source.files);
        if (!source.embedded) {
            auto patch_path = source.path;
            patch_path.replace_extension(L".fp");
            result.receipt.membership.push_back({patch_path, source.files.size() == 2});
            if (!source.lease) {
                auto membership = std::make_shared<MembershipLease>();
                membership->parent = result.receipt.lease;
                membership->paths = result.receipt.membership;
                result.receipt.lease = std::move(membership);
            }
        }
        const auto directory_started = std::chrono::steady_clock::now();
        if (!reserve_directory(result, failure) || !asset_directory(result.payload, result.directory, failure, stop)) {
            return false;
        }
        result.timings.directory_ms =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - directory_started).count();
        if (!directory_only && !complete(result, failure, stop, progress)) {
            return false;
        }
        // 范围调用继续沿用本次目录准备额度，完成原生前缀后再结算；完整调用已在complete中结算。
        if (!result.receipt.lease->verify(failure)) {
            return false;
        }
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        output = std::move(result);
        return true;
    }

    bool SourceInputLoader::open(const source::SourceContext &installation,
        const std::filesystem::path &selected,
        SourceInput &output,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const asset::SourceProgressSink &progress,
        std::optional<EmbeddedRegion> embedded,
        bool directory_only) const {
        PhysicalSource source;
        return freeze(installation, selected, embedded, source, failure, stop) &&
            load(source, output, failure, stop, progress, directory_only ? LoadMode::directory : LoadMode::complete);
    }

    bool SourceInputLoader::open_embedded(const EmbeddedInput &embedded,
        const std::string &indexed_revision,
        SourceInput &output,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const asset::SourceProgressSink &progress) const {
        PhysicalSource source;
        if (!embedded.file()) {
            failure = {"invalid_argument", "An owned container input is required"};
            return false;
        }
        source.path = embedded.file()->path();
        source.embedded = embedded.region();
        source.indexed_revision = indexed_revision;
        source.files.push_back(embedded.file());
        source.base = {embedded.file(), embedded.region().offset, embedded.region().size, true, {}};
        const auto &file = embedded.file();
        if (!input_observation(
                {{file->path(), file->opened_observation().size, file->opened_observation().revision_key()}},
                source.observation,
                failure)) {
            return false;
        }
        return load(source, output, failure, stop, progress, LoadMode::directory);
    }

    bool ranged_wire(std::shared_ptr<const RangedSource> source, WireInput &output, diagnostics::Failure &failure) {
        WireInput result(source->input.payload);
        result.extent = static_cast<std::size_t>(source->body_size);
        result.source_blocks = source->blocks;
        if (!SparseBody::create(source->blocks, result.extent, source->region.cpu, result.sparse, failure)) {
            return false;
        }
        result.owner = std::move(source);
        output = std::move(result);
        return true;
    }

    bool SourceInputLoader::index_input(const source::SourceContext &installation,
        const std::filesystem::path &path,
        std::shared_ptr<const RangedSource> &output,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const asset::SourceProgressSink &progress) const {
        const auto scope = iw_fastfile::input_scope(installation.dependency_root);
        const auto epoch = cache->generation(scope);
        PhysicalSource physical;
        auto value = std::make_shared<RangedSource>();
        if (!freeze(installation, path, {}, physical, failure, stop) ||
            !load(physical, value->input, failure, stop, progress, LoadMode::ranged)) {
            return false;
        }
        // 目录扫描始终读取本次输入。只有后续需要原生字段的来源才保留前缀及块索引。
        const auto &assets = value->input.directory.assets;
        if (std::ranges::any_of(assets, [](const auto &entry) {
            return entry.type_hash == 0xddc67364u || entry.type_hash == 0x29c39002u || entry.type_hash == 0x8b3aa710u ||
                entry.type_hash == 0xfbd4eefdu || entry.type_hash == 0x6f332041u || entry.type_hash == 0x2f640f0au ||
                entry.type_hash == 0xad8ae19du || entry.type_hash == 0x02dbd7a1u;
        })) {
            if (!prepare_range(value, failure, stop)) {
                return false;
            }
            if (physical.observation) {
                std::string key;
                if (!range_key(installation, physical.path, *physical.observation, {}, key, failure)) {
                    return false;
                }
                cache->retain(key, value, retention_cost(*value), epoch, scope);
                QCODEX_MEASURE_COUNT(Ff25::IndexedRangePrepared, 1);
            }
        }
        output = std::move(value);
        return true;
    }

    bool SourceInputLoader::prepare_range(
        std::shared_ptr<RangedSource> &value, diagnostics::Failure &failure, std::stop_token stop) const {
        const auto cpu = cache->budget();
        value->region = value->input.body_source.base;
        if (!u64(value->input.payload.header, 0x38, value->body_size, failure)) {
            return false;
        }
        // BODY delta也保留有效metadata及物理描述；后续read只完成尚未读取的正文。
        if (!value->input.body_source.delta_size) {
            auto &input = value->input;
            std::uint64_t serialized = 0;
            for (const auto &entry : input.directory.assets) {
                if (serialized > value->body_size || entry.size > value->body_size - serialized) {
                    failure = {"invalid_asset_metadata", "Asset lengths exceed the declared body"};
                    return false;
                }
                serialized += entry.size;
            }
            const auto prefix_size = value->body_size - serialized;
            const auto body_started = std::chrono::steady_clock::now();
            if (!input.payload.charge(prefix_size, failure) || !decoder(value->decoder, failure, stop)) {
                return false;
            }
            const auto decode = [retained = value->decoder](
                                    ByteSpan packed, std::span<std::uint8_t> decoded, diagnostics::Failure &error) {
                return retained->decompress(packed, decoded, error, {});
            };
            value->blocks = block_input(value->region, input.body_source.first, value->body_size, decode);
            if (!value->blocks->read(0, static_cast<std::size_t>(prefix_size), input.payload.body, failure, stop)) {
                return false;
            }
            input.timings.transport_ms +=
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - body_started).count();
            const auto directory_started = std::chrono::steady_clock::now();
            if (!zone::prepare_directory(
                    input.payload.body, input.directory, input.prepared_directory, failure, stop)) {
                return false;
            }
            std::uint32_t scriptstrings;
            if (!u32(input.payload.body, 0, scriptstrings, failure)) {
                return false;
            }
            input.directory.scriptstrings = scriptstrings;
            input.timings.directory_ms +=
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - directory_started).count();
            if (input.directory.directory_end != prefix_size) {
                failure = {"unsupported_layout", "Declared content lengths do not close the source-derived directory"};
                return false;
            }
            auto offset = prefix_size;
            for (auto &entry : input.directory.assets) {
                entry.offset = offset;
                offset += entry.size;
            }
            input.receipt.lease = std::make_shared<DecoderLease>(input.receipt.lease, value->decoder);
            value->available = true;
        }
        const auto cost = range_cost(*value);
        if (!settle_directory(value->input, failure) || !value->input.receipt.lease->verify(failure) ||
            !cpu->manage(value, cost, failure)) {
            return false;
        }
        return true;
    }

    bool SourceInputLoader::range_source(const source::SourceContext &installation,
        const std::filesystem::path &selected,
        const std::string &input_identity,
        std::shared_ptr<const RangedSource> &output,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const asset::SourceProgressSink &progress,
        std::optional<EmbeddedRegion> embedded,
        bool *reused) const {
        if (reused) {
            *reused = false;
        }
        std::filesystem::path path;
        if (!checked_source_path(installation, selected, path, failure)) {
            return false;
        }
        const auto scope = iw_fastfile::input_scope(installation.dependency_root);
        const auto epoch = cache->generation(scope);
        PhysicalSource physical;
        if (input_identity.empty() && !freeze(installation, path, embedded, physical, failure, stop)) {
            return false;
        }
        if (input_identity.empty() && !physical.observation) {
            failure = {"source_changed", "Physical inputs have no stable observation"};
            return false;
        }
        std::string key;
        if (!range_key(installation,
                path,
                input_identity.empty() ? *physical.observation : input_identity,
                embedded,
                key,
                failure)) {
            return false;
        }
        ReadBuilds::Read<RangedSource> build(builds, key, epoch, stop, true);
        if (!build.can_read(failure)) {
            return false;
        }
        if (auto cached = build.value ? build.value : cache->get<RangedSource>(key, scope)) {
            if (!cached->input.receipt.lease->verify(failure)) {
                return false;
            }
            QCODEX_MEASURE_COUNT(Ff25::RangeSourceReused, 1);
            output = std::move(cached);
            if (reused) {
                *reused = true;
            }
            build.publish(output);
            return true;
        }
        if (physical.files.empty() && !freeze(installation, path, embedded, physical, failure, stop)) {
            return false;
        }
        auto value = std::make_shared<RangedSource>();
        if (!load(physical, value->input, failure, stop, progress, LoadMode::ranged)) {
            return false;
        }
        if (!prepare_range(value, failure, stop)) {
            return false;
        }
        cache->retain(key, value, retention_cost(*value), epoch, scope);
        output = std::move(value);
        build.publish(output);
        return true;
    }

    bool SourceInputLoader::read(const source::SourceContext &installation,
        const std::filesystem::path &selected,
        std::shared_ptr<const SourceInput> &output,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const asset::SourceProgressSink &progress,
        std::optional<EmbeddedRegion> embedded,
        bool *reused,
        std::shared_ptr<const RangedSource> prepared) const {
        if (reused) {
            *reused = false;
        }
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        const auto scope = iw_fastfile::input_scope(installation.dependency_root);
        const auto epoch = cache->generation(scope);
        PhysicalSource physical;
        std::filesystem::path path;
        std::optional<std::string> observed;
        bool patched;
        if (prepared) {
            if (!checked_source_path(installation, selected, path, failure)) {
                return false;
            }
            if (prepared->input.receipt.path != path || prepared->input.embedded != embedded) {
                failure = {"invalid_argument", "Prepared source differs from the requested physical source"};
                return false;
            }
            if (!prepared->input.receipt.lease->verify(failure)) {
                return false;
            }
            observed = prepared->input.receipt.observation_key;
            patched = prepared->input.receipt.patched;
        } else {
            if (!freeze(installation, selected, embedded, physical, failure, stop)) {
                return false;
            }
            path = physical.path;
            observed = physical.observation;
            patched = physical.patch.has_value();
        }
        if (!observed) {
            failure = {"source_changed", "Physical inputs have no stable observation"};
            return false;
        }
        std::string asset_root;
        if (!io::encode_path(installation.asset_root, asset_root, failure)) {
            return false;
        }
        io::FieldWriter fields;
        if (!append_reader_context(fields, installation, failure)) {
            return false;
        }
        fields.text(std::format("ff25.full-source/2:{}:{}:{}:{}:{}",
            *observed,
            installation.adapter_revision,
            asset_root,
            patched,
            embedded ? std::format("{}:{}:{}:{}", embedded->ordinal, embedded->key, embedded->offset, embedded->size)
                     : ""));
        const std::string key(fields.bytes.begin(), fields.bytes.end());
        const auto verify = [&](const auto &value) {
            if (!value->receipt.lease->verify(failure)) {
                return false;
            }
            for (const auto &file : physical.files) {
                if (!file->verify(failure)) {
                    return false;
                }
            }
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            return true;
        };
        ReadBuilds::Read<SourceInput> build(builds, key, epoch, stop);
        if (!build.can_read(failure)) {
            return false;
        }
        if (auto value = build.value ? build.value : cache->get<SourceInput>(key, scope)) {
            if (!verify(value)) {
                return false;
            }
            if (reused) {
                *reused = true;
            }
            build.publish(value);
            output = std::move(value);
            return true;
        }
        // 后续完整正文读取也消费首次扫描留下的范围目录。缓存未命中才重新载入物理封装。
        if (!prepared && !embedded) {
            std::string indexed_key;
            if (!range_key(installation, path, *observed, embedded, indexed_key, failure)) {
                return false;
            }
            if (auto indexed = cache->get<RangedSource>(indexed_key, scope)) {
                if (indexed->input.receipt.path != path || indexed->input.receipt.observation_key != observed ||
                    indexed->input.embedded != embedded || indexed->input.receipt.patched != patched) {
                    failure = {"source_changed", "Indexed range differs from the current physical input"};
                    return false;
                }
                if (!indexed->input.receipt.lease->verify(failure)) {
                    return false;
                }
                prepared = std::move(indexed);
                QCODEX_MEASURE_COUNT(Ff25::IndexedDirectoryReused, 1);
            }
        }
        auto value = std::make_shared<SourceInput>();
        if (prepared) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            QCODEX_MEASURE_COUNT(Ff25::BodyPreparationReused, 1);
            const auto &input = prepared->input;
            value->receipt = input.receipt;
            value->body_source = input.body_source;
            value->embedded = input.embedded;
            value->timings = input.timings;
            value->payload.cpu = cache->budget();
            // 完整结果独立拥有有效封装，不修改已共享的范围结果；这里只复制已核验字节和目录值。
            if (!value->payload.charge(input.payload.header.size() + input.payload.metadata.size(), failure)) {
                return false;
            }
            value->payload.header = input.payload.header;
            value->payload.metadata = input.payload.metadata;
            value->payload.metadata_blob_offset = input.payload.metadata_blob_offset;
            value->payload.source_changelist = input.payload.source_changelist;
            value->payload.body_delta_size = input.payload.body_delta_size;
            if (!reserve_directory(*value, failure)) {
                return false;
            }
            value->directory = input.directory;
            if (!complete(*value, failure, stop, progress)) {
                return false;
            }
        } else if (!load(physical, *value, failure, stop, progress, LoadMode::complete)) {
            return false;
        }
        if (!verify(value) || !cache->manage(value, sizeof(SourceInput) + 4096, failure)) {
            return false;
        }
        const auto bytes = sizeof(SourceInput) + 4096 + value->payload.header.capacity() +
            value->payload.metadata.capacity() + value->payload.body.capacity() + value->directory_memory.bytes();
        cache->retain(key, value, bytes, epoch, scope);
        if (cache->generation(scope) == epoch) {
            build.publish(value);
        }
        output = std::move(value);
        return true;
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile
