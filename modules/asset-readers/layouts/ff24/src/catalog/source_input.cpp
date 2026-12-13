#include <qcodex/io/fields.hpp>
#include <qcodex/localization/message.hpp>
#include "source_input.hpp"
#include "../formats/ff24.hpp"
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/io/error.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <format>
#include <qcodex/io/fields.hpp>
#include <qcodex/measurement/scope.hpp>
#include <qcodex/asset_readers/iw_fastfile/read_builds.hpp>
namespace qcodex::asset_readers::ff24::catalog_detail {
    asset::SourceAdapterDescription description() {
        return {formats::format_descriptor().identity,
            "fastfile24-source-1",
            "ff24-native-zone-4",
            "direct-fastfiles",
            "ff24-file-names63-1"};
    }
    bool checked_path(const source::SourceContext &installation,
        const std::filesystem::path &path,
        std::filesystem::path &operation_output,
        diagnostics::Failure &operation_failure) {
        if (!formats::validate_source_context(installation, operation_failure)) {
            return false;
        }

        std::filesystem::file_status type;
        if (!io::query_link_status(path, type, operation_failure)) {
            return false;
        }
        std::filesystem::file_status root_type;
        if (!io::query_link_status(installation.asset_root, root_type, operation_failure)) {
            return false;
        }
        if (!path.is_absolute() || !std::filesystem::is_regular_file(type) || std::filesystem::is_symlink(type) ||
            !std::filesystem::is_directory(root_type) || std::filesystem::is_symlink(root_type)) {
            operation_failure = diagnostics::Failure{"unsupported_source",
                qcodex::localization::message(
                    "message.source-input.iw_ff24_source_requires_a_direct_ordinary_ff_inside_its_registered_root")};
            return false;
        }
        std::filesystem::path canonical;
        if (!io::resolve_path(path, canonical, operation_failure)) {
            return false;
        }
        bool inside;
        if (!io::same_file(canonical.parent_path(), installation.asset_root, inside, operation_failure)) {
            return false;
        }
        if (!io::filename_equals(canonical.extension(), L".ff") || !inside) {
            operation_failure = diagnostics::Failure{"unsupported_source",
                qcodex::localization::message(
                    "message.source-input.iw_ff24_source_is_outside_the_direct_ff_discovery_scope")};
            return false;
        }
        operation_output = std::move(canonical);
        return true;
    }
    bool paired_patch(const std::filesystem::path &ff,
        std::optional<std::filesystem::path> &operation_output,
        diagnostics::Failure &operation_failure) {
        auto path = ff;
        path.replace_extension(L".fp");
        std::error_code error;
        const auto type = std::filesystem::symlink_status(path, error);
        if (error == std::errc::no_such_file_or_directory || (!error && !std::filesystem::exists(type))) {
            operation_output = std::optional<std::filesystem::path>{};
            return true;
        }
        if (error) {
            operation_failure =
                diagnostics::Failure{"io_error", io::error_message(error), diagnostics::FailureKind::error, error};
            return false;
        }
        if (!std::filesystem::is_regular_file(type) || std::filesystem::is_symlink(type)) {
            operation_failure = diagnostics::Failure{"invalid_patch",
                localization::message("message.source-input.iw_ff24_fp_must_be_an_ordinary_non_symlink_file")};
            return false;
        }
        operation_output = std::optional(path);
        return true;
    }
    bool prepare_source(const std::shared_ptr<cache::ICache> &cache,
        const source::SourceContext &game,
        const std::filesystem::path &selected,
        const compression::Oodle &decoder,
        std::shared_ptr<const PreparedSource> &output,
        diagnostics::Failure &failure,
        std::stop_token stop,
        bool directory_input,
        bool *reused) {
        if (reused) {
            *reused = false;
        }
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        const auto layouts = std::dynamic_pointer_cast<const RootLayouts>(game.format_layout);
        if (!layouts) {
            failure = {"missing_ff24_root_layout", "FF24 source has no bound root layout"};
            return false;
        }
        if (!layouts->failure.code.empty()) {
            failure = layouts->failure;
            return false;
        }
        std::filesystem::path path;
        if (!checked_path(game, selected, path, failure) || !decoder.verify(failure)) {
            return false;
        }
        io::FieldWriter fields;
        for (const auto &value : {game.identity.provider_id,
                 game.identity.family_id,
                 game.identity.format_version,
                 game.adapter_revision,
                 description().reader_revision}) {
            fields.text(value);
        }
        for (const auto &value : {game.input, game.dependency_root, game.asset_root, path}) {
            std::string encoded;
            if (!io::encode_path(io::path_key(value), encoded, failure)) {
                return false;
            }
            fields.text(encoded);
        }
        fields.text("ff24.prepared-input/1");
        fields.text(layouts->revision);
        const std::string key(fields.bytes.begin(), fields.bytes.end());
        const auto scope = iw_fastfile::input_scope(game.dependency_root);
        const auto epoch = cache->generation(scope);
        // 仅保存活动构建票据；缓存实例身份隔离各运行时，完成即移除，不保留解析状态。
        static iw_fastfile::ReadBuilds builds;
        iw_fastfile::ReadBuilds::Read<PreparedSource> build(
            builds, std::format("{}:{}", static_cast<const void *>(cache.get()), key), epoch, stop);
        if (!build.can_read(failure)) {
            return false;
        }
        if (auto cached = build.value ? build.value : cache->get<PreparedSource>(key, scope)) {
            diagnostics::Failure changed;
            if (cached->lease->verify(changed)) {
                QCODEX_MEASURE_COUNT(Ff24::SourcePreparationsReused, 1);
                output = std::move(cached);
                if (reused) {
                    *reused = true;
                }
                build.publish(output);
                return true;
            }
        }
        auto lease = std::make_shared<SourceLease>();
        if (!SourceLease::open(path, *lease, failure, &game, stop) ||
            !lease->bind_indexed_revision(game, failure, stop)) {
            return false;
        }
        QCODEX_MEASURE_COUNT(Ff24::PhysicalInputsOpened, lease->patch ? 2 : 1);
        native::Reader reader(lease->file, lease->patch, decoder, cache->budget(), stop, directory_input, {}, layouts);
        native::Directory directory;
        if (!reader.initialize(failure) || !reader.directory(directory, failure) || !lease->verify(failure)) {
            return false;
        }
        auto value = std::make_shared<PreparedSource>();
        value->lease = std::move(lease);
        value->input = reader.prepared_input(directory);
        value->statistics = reader.statistics();
        auto cost = sizeof(PreparedSource) + sizeof(native::Reader::Input) + sizeof(native::Directory) +
            directory.entries.capacity() * sizeof(native::DirectoryEntry) +
            directory.scriptstrings.capacity() * sizeof(std::optional<std::string>) +
            directory.scriptstring_slots.capacity() * sizeof(native::ScriptStringSlot) + 1024;
        for (const auto &text : directory.scriptstrings) {
            cost += text ? text->capacity() : 0;
        }
        if (!cache->manage(value, cost, failure)) {
            return false;
        }
        // 索引成本另包含来源共享的物理窗口上界，不重复登记其真实存储租约。
        auto retained = cost;
        if (value->input->blocks) {
            retained += std::min<std::uint64_t>(value->input->size, 8 * 1024 * 1024) + 256 * 1024 +
                (value->input->size / 65536 + 1) * 64;
        }
        if (value->input->patched_body) {
            retained += value->input->patched_body->capacity();
        }
        if (value->input->prefix) {
            retained += value->input->prefix->capacity();
        }
        value->retained_memory_bytes = retained;
        cache->retain(key, value, retained, epoch, scope);
        QCODEX_MEASURE_COUNT(Ff24::SourcePreparations, 1);
        output = std::move(value);
        build.publish(output);
        return true;
    }
    bool SourceLease::open(const std::filesystem::path &path,
        SourceLease &operation_output,
        diagnostics::Failure &operation_failure,
        const source::SourceContext *installation,
        std::stop_token cancel,
        std::shared_ptr<const io::ReadOnlyFile> opened_file) {
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        SourceLease result;
        if (opened_file) {
            if (io::path_key(opened_file->path()) != io::path_key(path)) {
                operation_failure = {"source_changed", "Observed FastFile differs from its requested path"};
                return false;
            }
            result.file = std::move(opened_file);
        } else {
            io::ReadOnlyFile file;
            if (!io::ReadOnlyFile::open(path, file, operation_failure)) {
                return false;
            }
            result.file = std::make_shared<io::ReadOnlyFile>(std::move(file));
        }
        std::optional<std::filesystem::path> fp;
        if (!paired_patch(path, fp, operation_failure)) {
            return false;
        }
        if (fp) {
            io::ReadOnlyFile patch;
            if (!io::ReadOnlyFile::open(*fp, patch, operation_failure)) {
                return false;
            }
            result.patch = std::make_shared<io::ReadOnlyFile>(std::move(patch));
        }
        if (installation) {
            if (!formats::validate_source_context(*installation, operation_failure)) {
                return false;
            }
        }
        if (!result.verify(operation_failure)) {
            return false;
        }

        io::FieldWriter fields;
        fields.text("qcodex.source-file-metadata/1");
        for (const auto &file : {result.file, result.patch}) {
            if (!file) {
                continue;
            }
            std::string path;
            if (!io::encode_path(io::path_key(file->path()), path, operation_failure)) {
                return false;
            }
            const auto &metadata = file->opened_observation();
            fields.text(path);
            fields.text(*metadata.revision_key());
        }
        result.observation = fields.token();
        operation_output = std::move(result);
        return true;
    }

    bool SourceLease::bind_indexed_revision(
        const source::SourceContext &game, diagnostics::Failure &failure, std::stop_token stop) {
        if (!game.indexed_revision) {
            return true;
        }
        std::vector<source::ObservedFile> observed;
        for (const auto &input : {file, patch}) {
            if (input) {
                const auto &metadata = input->opened_observation();
                observed.push_back({input->path(), metadata.size, metadata.modified});
            }
        }
        const auto desc = description();
        return (*game.indexed_revision)(
            desc.identity, desc.adapter_revision, desc.reader_revision, observed, stop, indexed_revision, failure);
    }

    bool SourceLease::verify(diagnostics::Failure &operation_failure) const {
        if (!file->verify(operation_failure)) {
            return false;
        }

        if (patch) {
            if (!patch->verify(operation_failure)) {
                return false;
            }
        }
        std::optional<std::filesystem::path> current_input_value;
        if (!paired_patch(file->path(), current_input_value, operation_failure)) {
            return false;
        }
        auto current = std::move(current_input_value);
        if (bool(current) != bool(patch)) {
            operation_failure = diagnostics::Failure{
                "source_changed", localization::message("message.source-input.iw_ff24_paired_fp_membership_changed")};
            return false;
        }
        return true;
    }
    std::vector<asset::SourceComponent> SourceLease::components() const {
        std::vector<asset::SourceComponent> result;
        for (const auto &f : {file, patch}) {
            if (f) {
                result.push_back({f->path(),
                    f->opened_observation().size,
                    f->opened_observation().revision_key(),
                    f->opened_observation().modified});
            }
        }
        return result;
    }
    bool SourceLease::observation_key(std::optional<std::string> &operation_output, diagnostics::Failure &) const {
        operation_output = observation;
        return true;
    }
    bool SourceLease::verified_observation_key(
        std::string &operation_output, diagnostics::Failure &operation_failure, std::stop_token cancel) const {
        if (!verify(operation_failure)) {
            return false;
        }

        if (cancel.stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }
        operation_output = indexed_revision ? *indexed_revision : *observation;
        return true;
    }
} // namespace qcodex::asset_readers::ff24::catalog_detail
