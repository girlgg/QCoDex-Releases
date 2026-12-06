#include <qcodex/measurement/scope.hpp>
#include <qcodex/sources/resource_service.hpp>
#include <qcodex/asset_readers/iw_fastfile/index_memory.hpp>
#include <stdexcept>
#include <qcodex/localization/message.hpp>
#include <array>
#include "record.hpp"
#include "../formats/ff25.hpp"
#include "../name_exchange_rules.hpp"
#include "content_cache.hpp"
#include "geometry_preview.hpp"
#include "../native/fastfile/input_stamp.hpp"
#include "../native/material_preview.hpp"
#include "../native/material_model_source.hpp"
#include "../native/native_export.hpp"
#include <qcodex/asset_readers/ff25/source.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/io/error.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include "../native/fastfile/transport.hpp"
#include "../native/fastfile/asset_directory.hpp"
#include "../native/fastfile/zone/zone.hpp"
#include "../native/fastfile/localization.hpp"
#include "source_types.hpp"
#include "map_names.hpp"
#include "../composition/display_names.hpp"
#include "domains.hpp"
#include "occurrence.hpp"
#include "inspection.hpp"
#include "bounded.hpp"
#include "parse_audit.hpp"
#include "localization.hpp"
#include "../native/fastfile/source_input.hpp"
#include "../native/fastfile/package.hpp"
#include "../native/images.hpp"
#include "../native/image_resource.hpp"
#include "../native/cdn.hpp"
#include "../native/models.hpp"
#include "../native/model_export.hpp"
#include "../native/xanim.hpp"
#include "../native/audio.hpp"
#include "../native/name_labels.hpp"
#include "../native/world.hpp"
#include "../native/material_packet.hpp"
#include "../native/materials.hpp"
#include <algorithm>
#include <format>
#include <map>
#include <set>
#include <charconv>
#include <Windows.h>

namespace qcodex::asset_readers::ff25 {
    namespace {
        namespace ff = native::fastfile;
        /** @brief FF25 尚无显式模型依赖选择；各入口在来源或缓存读取前保持同一明确拒绝。 */
        bool model_dependencies_supported(const asset::ModelReadOptions &options, diagnostics::Failure &failure) {
            if (!options.dependency_selections.empty()) {
                failure = {"unsupported_dependency_selections",
                    "FF25 model reading does not support explicit dependency source selections"};
                return false;
            }
            return true;
        }
        /** @brief 为新读取的普通模型显式冻结工作台参考参数，调用方给出的请求优先。 */
        bool prepare_model_read_options(asset::ModelReadOptions &options, diagnostics::Failure &failure) {
            if (!model_dependencies_supported(options, failure)) {
                return false;
            }
            if (options.native_fields || options.reference_material_request || (!options.shaders && !options.images)) {
                return true;
            }
            asset::ProviderPayload reference;
            if (!native::model_reference_material_request(reference, failure)) {
                return false;
            }
            options.reference_material_request = std::move(reference);
            return true;
        }
        ff::zone::Scope content_scope(std::uint32_t type) {
            // Full consumers validate their selected record and every required slot.
            // Unrelated record failures do not certify, or invalidate, those values.
            return {.mode = ff::zone::Scope::Mode::through, .type_hash = type, .isolate_failures = true};
        }
        bool loaded_record(const ff::zone::Record &record,
            const ff::zone::Record *&operation_output,
            diagnostics::Failure &operation_failure) {
            if (record.diagnostic) {
                operation_failure = diagnostics::Failure{record.diagnostic->code, record.diagnostic->message};
                return false;
            }
            operation_output = &record;
            return true;
        }
        bool name_region(const asset::SourceObject &object,
            native::EmbeddedRegion &operation_output,
            diagnostics::Failure &operation_failure) {
            const auto split = object.key.find(':');
            std::uint64_t key = 0, ordinal = 0;
            if (split == std::string::npos) {
                operation_failure = diagnostics::Failure{"invalid_name_target",
                    qcodex::localization::message("message.source.embedded_fastfile_key_lacks_its_ordinal")};
                return false;
            }
            const auto a = std::from_chars(object.key.data(), object.key.data() + split, key, 16),
                       b = std::from_chars(
                           object.key.data() + split + 1, object.key.data() + object.key.size(), ordinal, 10);
            if (a.ec != std::errc{} || a.ptr != object.key.data() + split || b.ec != std::errc{} ||
                b.ptr != object.key.data() + object.key.size() || ordinal != object.ordinal ||
                object.key != std::format("{:016x}:{}", key, ordinal) || object.format != "ff25-fastfile-iwffa100") {
                operation_failure = diagnostics::Failure{"invalid_name_target",
                    qcodex::localization::message(
                        "message.source.embedded_fastfile_identity_differs_from_its_locator")};
                return false;
            }
            operation_output = native::EmbeddedRegion{object.ordinal, key, object.offset, object.size};
            return true;
        }
        using catalog_detail::occurrence;
        class SourceAdapter final : public asset::ISourceAdapter {
        public:
            SourceAdapter(std::filesystem::path cache,
                std::shared_ptr<cache::ICache> memory,
                std::shared_ptr<const qcodex::material::IProgramInputsResolver> programs,
                std::shared_ptr<const names::IDictionary> dictionary,
                bool containers_only)
                : containers_only(containers_only), programs(std::move(programs)), dictionary(std::move(dictionary)),
                  memory(memory), packages(memory), content(std::move(memory)),
                  cdn(std::move(cache), this->memory->budget()) {
                if (!this->programs || !this->dictionary) {
                    throw std::invalid_argument("Material program and name resolvers are required");
                }
            }
            bool recognizes(const std::filesystem::path &path,
                bool &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop) const override {
                if (this->containers_only) {
                    bool legacy_value;
                    if (!formats::container_adapter()->accepts(path, legacy_value, operation_failure, stop)) {
                        return false;
                    }

                    operation_output = std::move(legacy_value);
                    return true;
                }
                if (native::container_source(path)) {
                    operation_output = true;
                    return true;
                }

                bool format_accepted;
                if (!formats::format_adapter()->accepts(path, format_accepted, operation_failure, stop)) {
                    return false;
                }

                operation_output = std::move(format_accepted);
                return true;
            }
            asset::SourceAdapterDescription descriptor() const override {
                if (this->containers_only) {
                    return ff::container_description();
                }
                auto result = ff::source_description();
                result.name_reader_revision = "ff25-file-names63-native-9";
                result.material_type_ids = {"native:25:d2e4d060"};
                result.asset_source_formats = {"IWffa100"};
                result.asset_object_formats = {"ff25-fastfile-iwffa100"};
                result.localization_encodings = {"r13-legacy", "r13-a6", "mp-2.0.452.46198", "sp-2.0.452.46199"};
                result.display_name_domains = {"map", "assembly"};
                result.display_name_reader_revision = "ff25-display-names-17";
                return result;
            }
            bool display_names(const source::SourceContext &installation,
                std::span<const asset::DisplayNameTarget> targets,
                asset::SourceDisplayNames &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const catalog::IReferences *references) const override {
                if (std::ranges::any_of(targets, [](const auto &t) {
                    return t.asset.type_id == "native:25:fbd4eefd" || t.asset.type_id == "native:25:8b3aa710" ||
                        t.asset.type_id == "native:25:6f332041";
                })) {
                    if (!references) {
                        operation_failure = diagnostics::Failure{"references_required",
                            localization::message("message.source.assembly_names_require_the_same_catalog_snapshot")};
                        return false;
                    }
                    asset::SourceDisplayNames result;
                    if (!composition_display_names(installation,
                            targets,
                            *references,
                            packages,
                            this->memory,
                            result,
                            operation_failure,
                            stop)) {
                        return false;
                    }
                    operation_output = std::move(result);
                    return true;
                }
                return this->map_names.read(
                    installation, targets, operation_output, operation_failure, stop, references);
            }
            bool open_display_names(const source::SourceContext &installation,
                const asset::AssetRef &anchor,
                std::unique_ptr<asset::ISourceDisplayNamesReader> &operation_output,
                diagnostics::Failure &) const override {
                if (anchor.type_id == "native:25:fbd4eefd" || anchor.type_id == "native:25:8b3aa710" ||
                    anchor.type_id == "native:25:6f332041") {
                    operation_output = std::move(open_composition_names(installation, packages, this->memory));
                    return true;
                }
                operation_output = std::move(std::unique_ptr<asset::ISourceDisplayNamesReader>{});
                return true;
            }
            std::vector<asset::DomainDeclaration> domains() const override {
                if (this->containers_only) {
                    return {};
                }
                return catalog_detail::domain_declarations();
            }
            std::vector<asset::SourceTypeCount> declared_types() const override {
                if (this->containers_only) {
                    return {};
                }
                std::vector<asset::SourceTypeCount> result;
                for (const auto &type : source_types) {
                    result.push_back({std::format("native:25:{:08x}", type.hash),
                        std::format("0x{:08x}", type.hash),
                        std::string(type.name),
                        std::string(type.name),
                        0});
                }
                return result;
            }
            bool file_names_needed(const asset::FileNameTarget &target) const override {
                if (this->containers_only) {
                    return false;
                }
                if (target.object) {
                    if (target.object->format != "ff25-fastfile-iwffa100") {
                        return false;
                    }
                } else if (target.source.format != "IWffa100") {
                    return false;
                }
                return std::ranges::find(target.type_ids, "native:25:ddc67364") != target.type_ids.end();
            }
            bool file_names(const source::SourceContext &installation,
                const asset::FileNameTarget &target,
                asset::SourceNames &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token cancel) const override try {
                if (!file_names_needed(target) || target.input_sha256.empty()) {
                    operation_failure = diagnostics::Failure{"source_changed",
                        qcodex::localization::message(
                            "message.source.name_target_lacks_current_fastfile_body_metadata_refresh_its_source")};
                    return false;
                }
                std::optional<native::EmbeddedRegion> region;
                if (target.object) {
                    native::EmbeddedRegion selected_input_value;
                    if (!name_region(*target.object, selected_input_value, operation_failure)) {
                        return false;
                    }
                    auto selected = std::move(selected_input_value);
                    region = selected;
                }
                asset::SourceNames result;
                result.target = target;
                result.name_reader_revision = descriptor().name_reader_revision;
                std::shared_ptr<const ff::RangedSource> prepared;
                if (!packages.inputs().range_source(installation,
                        target.source.path,
                        target.input_sha256,
                        prepared,
                        operation_failure,
                        cancel,
                        {},
                        region)) {
                    return false;
                }
                const auto &input = prepared->input;
                if (input.receipt.input_sha256 != target.input_sha256 ||
                    input.directory.assets.size() != target.declared_slots) {
                    operation_failure = {"source_changed", "Audio name source differs from its catalog target"};
                    return false;
                }
                static_cast<asset::SourceReceipt &>(result) = input.receipt;
                if (std::ranges::find(target.type_ids, "native:25:ddc67364") != target.type_ids.end()) {
                    ff::ModelNames zone;
                    if (!packages.open_names(installation,
                            target.source.path,
                            target.input_sha256,
                            region,
                            zone,
                            operation_failure,
                            cancel)) {
                        return false;
                    }
                    if (zone.source.input_sha256 != target.input_sha256 ||
                        zone.declared_slots != target.declared_slots) {
                        operation_failure = {"source_changed", "Model name source differs from its catalog target"};
                        return false;
                    }
                    result.timings = zone.timings;
                    const auto base = target.ordinal_base;
                    for (auto &record : zone.names) {
                        if (cancel.stop_requested()) {
                            operation_failure = diagnostics::cancellation_failure();
                            return false;
                        }
                        result.names.push_back({base + record.ordinal,
                            std::format("native:25:{:08x}", record.type_hash),
                            std::format("0x{:016x}", record.key),
                            {std::move(record.name),
                                asset::NameKind::direct,
                                "asset",
                                std::format("{:016x}", record.key & 0x7fffffffffffffff),
                                "fnv-layout25:xmodel.name+8:utf8:v2",
                                result.input_sha256}});
                    }
                }
                if (!result.lease->verify(operation_failure)) {
                    return false;
                }

                if ((cancel).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                operation_output = std::move(result);
                return true;

            } catch (const std::system_error &error) {
                operation_failure = diagnostics::Failure{
                    "io_error", io::error_message(error.code()), diagnostics::FailureKind::error, error.code()};
                return false;

            } catch (const std::bad_alloc &) {
                operation_failure = diagnostics::Failure{
                    "resource_limit", qcodex::localization::message("message.source.native_name_allocation_failed")};
                return false;
            }
            bool observe(const source::SourceContext &installation,
                const std::filesystem::path &selected,
                asset::SourceCandidate &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token cancel) const override {
                if ((cancel).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                std::filesystem::path path_input_value;
                if (!ff::checked_source_path(installation, selected, path_input_value, operation_failure)) {
                    return false;
                }
                auto path = std::move(path_input_value);
                io::ReadOnlyFile file;
                if (!io::ReadOnlyFile::open(path, file, operation_failure)) {
                    return false;
                }
                std::vector<std::shared_ptr<const io::ReadOnlyFile>> files;
                files.push_back(std::make_shared<io::ReadOnlyFile>(std::move(file)));
                auto patch = path;
                patch.replace_extension(L".fp");
                if (!native::container_source(path)) {
                    std::filesystem::file_status status;
                    if (!io::query_status(patch, status, operation_failure)) {
                        return false;
                    }
                    if (std::filesystem::exists(status)) {
                        io::ReadOnlyFile fp;
                        if (!io::ReadOnlyFile::open(patch, fp, operation_failure)) {
                            return false;
                        }
                        files.push_back(std::make_shared<io::ReadOnlyFile>(std::move(fp)));
                    }
                }
                std::vector<asset::SourceComponent> components;
                for (const auto &input : files) {
                    if (!input->verify(operation_failure)) {
                        return false;
                    }

                    components.push_back({input->path(),
                        input->opened_observation().size,
                        input->opened_observation().revision_key(),
                        input->opened_observation().modified});
                }
                std::string key;
                if (!io::encode_path(files.front()->path().filename(), key, operation_failure)) {
                    return false;
                }
                for (auto &c : key) {
                    if (c >= 'A' && c <= 'Z') {
                        c += 32;
                    }
                }
                std::string name;
                if (!io::encode_path(path.filename(), name, operation_failure)) {
                    return false;
                }
                std::optional<std::string> observation_input_value;
                if (!ff::input_observation(components, observation_input_value, operation_failure)) {
                    return false;
                }
                auto observation = std::move(observation_input_value);
                asset::SourceCandidate result{
                    path, std::move(key), std::move(name), std::move(observation), std::move(components)};
                if (!native::container_source(path) &&
                    !iw_fastfile::index_memory(*files.front(),
                        ff::patch_payload(files),
                        result.index_memory_bytes,
                        operation_failure,
                        cancel)) {
                    return false;
                }
                operation_output = std::move(result);
                return true;
            }
            bool discover(const source::SourceContext &installation,
                std::vector<asset::SourceCandidate> &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token cancel) const override {
                if (installation.identity != descriptor().identity ||
                    installation.adapter_revision != descriptor().adapter_revision) {
                    operation_failure = diagnostics::Failure{"unsupported_build",
                        qcodex::localization::message("message.source.source_discovery_identity_differs")};
                    return false;
                }
                std::filesystem::file_status input_status;
                if (!io::query_status(installation.input, input_status, operation_failure)) {
                    return false;
                }
                if (std::filesystem::is_regular_file(input_status)) {
                    qcodex::asset::SourceCandidate selected;
                    if (!observe(installation, installation.input, selected, operation_failure, cancel)) {
                        return false;
                    }
                    operation_output = std::move(std::vector<asset::SourceCandidate>{std::move(selected)});
                    return true;
                }
                std::vector<asset::SourceCandidate> result;
                std::vector<std::filesystem::directory_entry> entries;
                if (!sources::files(installation, false, entries, operation_failure, cancel)) {
                    return false;
                }
                for (const auto &file : entries) {
                    if ((cancel).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    std::filesystem::file_status status;
                    if (!io::query_link_status(file.path(), status, operation_failure)) {
                        return false;
                    }
                    if (std::filesystem::is_regular_file(status) && !std::filesystem::is_symlink(status) &&
                        ((!this->containers_only && io::filename_equals(file.path().extension(), L".ff")) ||
                            native::container_source(file.path()))) {
                        if (io::filename_equals(file.path().extension(), L".ff")) {
                            bool supported = true;
                            bool accepted_value;
                            diagnostics::Failure accepted_failure;
                            const bool accepted = formats::format_adapter()->accepts(
                                file.path(), accepted_value, accepted_failure, cancel);
                            if (accepted) {
                                supported = accepted_value;
                            } else if (!accepted_failure.system_error && accepted_failure.code != "source_changed") {
                                operation_failure = accepted_failure;
                                return false;
                            }
                            if (!supported) {
                                continue;
                            }
                        }
                        std::string key;
                        if (!io::encode_path(file.path().filename(), key, operation_failure)) {
                            return false;
                        }
                        for (auto &c : key) {
                            if (c >= 'A' && c <= 'Z') {
                                c += 32;
                            }
                        }
                        std::filesystem::path path;
                        if (!io::resolve_path(file.path(), path, operation_failure)) {
                            return false;
                        }
                        std::string name;
                        if (!io::encode_path(file.path().filename(), name, operation_failure)) {
                            return false;
                        }
                        asset::SourceCandidate observed;
                        if (!observe(installation, path, observed, operation_failure, cancel)) {
                            return false;
                        }
                        result.push_back(std::move(observed));
                    }
                }
                std::ranges::sort(result, [&](const auto &a, const auto &b) {
                    const bool ac = native::container_source(a.path), bc = native::container_source(b.path);
                    return ac != bc ? !ac : a.provider_key < b.provider_key;
                });
                operation_output = std::move(result);
                return true;
            }
            bool index(const source::SourceContext &i,
                const std::filesystem::path &p,
                asset::ISourceIndexSink &sink,
                asset::SourceIndex &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token c,
                const asset::SourceProgressSink &progress) const override {
                asset::SourceInspection result_input_value;
                if (!inspect_with_sink(i, p, result_input_value, operation_failure, c, progress, &sink)) {
                    return false;
                }
                auto result = std::move(result_input_value);
                operation_output = std::move(std::move(static_cast<asset::SourceIndex &>(result)));
                return true;
            }
            bool discover_types(const source::SourceContext &i,
                std::span<const std::string>,
                std::vector<asset::SourceCandidate> &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop) const override {
                std::vector<qcodex::asset::SourceCandidate> result;
                if (!discover(i, result, operation_failure, stop)) {
                    return false;
                }
                std::stable_sort(result.begin(), result.end(), [](const auto &a, const auto &b) {
                    return !native::container_source(a.path) && native::container_source(b.path);
                });
                operation_output = std::move(result);
                return true;
            }
            bool index_types(const source::SourceContext &i,
                const std::filesystem::path &p,
                std::span<const std::string> types,
                asset::ISourceIndexSink &sink,
                asset::SourceIndex &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token c,
                const asset::SourceProgressSink &progress) const override {
                asset::SourceInspection result_input_value;
                if (!inspect_with_sink(i, p, result_input_value, operation_failure, c, progress, &sink, types)) {
                    return false;
                }
                auto result = std::move(result_input_value);
                operation_output = std::move(std::move(static_cast<asset::SourceIndex &>(result)));
                return true;
            }
            bool inspect(const source::SourceContext &i,
                const std::filesystem::path &p,
                asset::SourceInspection &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token c,
                const asset::SourceProgressSink &progress) const override {
                asset::SourceInspection legacy_value_input_value;
                if (!inspect_with_sink(i, p, legacy_value_input_value, operation_failure, c, progress, nullptr)) {
                    return false;
                }
                auto legacy_value = std::move(legacy_value_input_value);
                operation_output = std::move(legacy_value);
                return true;
            }
            bool audit(const source::SourceContext &c,
                const std::filesystem::path &path,
                const asset::ParseAuditOptions &options,
                asset::SourceParseAudit &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const catalog::IReferences *references) const override try {
                if (this->containers_only || native::container_source(path)) {
                    operation_failure = diagnostics::Failure{
                        "unsupported_operation", "Container contents have no complete parsing audit checker"};
                    return false;
                }
                asset::SourceParseAudit legacy_value_input_value;
                if (!catalog_detail::parse_audit(c,
                        path,
                        options,
                        packages,
                        this->cdn,
                        *this->programs,
                        legacy_value_input_value,
                        operation_failure,
                        stop,
                        references)) {
                    return false;
                }
                auto legacy_value = std::move(legacy_value_input_value);
                operation_output = std::move(legacy_value);
                return true;

            } catch (const std::system_error &error) {
                operation_failure = diagnostics::Failure{"io_error", io::error_message(error.code())};
                return false;

            } catch (const std::bad_alloc &) {
                operation_failure =
                    diagnostics::Failure{"resource_limit", "Source preparation exceeded the reader memory budget"};
                return false;
            }
            bool audit_sources(const source::SourceContext &c,
                std::vector<asset::SourceCandidate> &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop) const override {
                std::filesystem::file_status input_status;
                if (!io::query_status(c.input, input_status, operation_failure)) {
                    return false;
                }
                if (std::filesystem::is_regular_file(input_status)) {
                    qcodex::asset::SourceCandidate selected;
                    if (!observe(c, c.input, selected, operation_failure, stop)) {
                        return false;
                    }
                    operation_output = std::move(std::vector<asset::SourceCandidate>{std::move(selected)});
                    return true;
                }
                std::vector<asset::SourceCandidate> result;
                std::error_code directory_error;
                std::filesystem::directory_iterator entries(c.asset_root, directory_error), end;
                if (directory_error) {
                    operation_failure = diagnostics::Failure{"io_error",
                        io::error_message(directory_error),
                        diagnostics::FailureKind::error,
                        directory_error};
                    return false;
                }
                for (; entries != end; entries.increment(directory_error)) {
                    if (directory_error) {
                        operation_failure = diagnostics::Failure{"io_error",
                            io::error_message(directory_error),
                            diagnostics::FailureKind::error,
                            directory_error};
                        return false;
                    }
                    const auto &file = *entries;
                    if ((stop).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    std::filesystem::file_status status;
                    if (!io::query_link_status(file.path(), status, operation_failure)) {
                        return false;
                    }
                    if (std::filesystem::is_regular_file(status) && !std::filesystem::is_symlink(status) &&
                        ((!this->containers_only && io::filename_equals(file.path().extension(), L".ff")) ||
                            native::container_source(file.path()))) {
                        std::filesystem::path path;
                        if (!io::resolve_path(file.path(), path, operation_failure)) {
                            return false;
                        }
                        std::string name;
                        if (!io::encode_path(file.path().filename(), name, operation_failure)) {
                            return false;
                        }
                        result.push_back({std::move(path), name, name, {}});
                    }
                }
                if (directory_error) {
                    operation_failure = diagnostics::Failure{"io_error",
                        io::error_message(directory_error),
                        diagnostics::FailureKind::error,
                        directory_error};
                    return false;
                }
                std::ranges::sort(result, {}, &asset::SourceCandidate::path);
                operation_output = std::move(result);
                return true;
            }
            bool inspect_with_sink(const source::SourceContext &installation,
                const std::filesystem::path &selected,
                asset::SourceInspection &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token cancel,
                const asset::SourceProgressSink &progress,
                asset::ISourceIndexSink *sink,
                std::span<const std::string> types = {}) const {
                asset::SourceInspection validation_value;
                if (!inspect_source(packages.inputs(),
                        installation,
                        selected,
                        validation_value,
                        operation_failure,
                        cancel,
                        progress,
                        sink,
                        types)) {
                    return false;
                }
                operation_output = std::move(validation_value);
                return true;
            }
            bool localize(const source::SourceContext &installation,
                const std::filesystem::path &selected,
                asset::SourceLocalization &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token cancel,
                const asset::SourceProgressSink &progress,
                const asset::LocalizationReadOptions &options) const override try {
                std::shared_ptr<const qcodex::asset_readers::ff25::catalog_detail::LocalizationTable>
                    read_1_input_value;
                if (!catalog_detail::localization_table(installation,
                        selected,
                        packages,
                        this->memory,
                        read_1_input_value,
                        operation_failure,
                        cancel,
                        {},
                        progress,
                        options)) {
                    return false;
                }
                auto read_1 = std::move(read_1_input_value);
                operation_output = std::move(std::move(read_1)->source);
                return true;

            } catch (const std::system_error &error) {
                operation_failure = diagnostics::Failure{"io_error", io::error_message(error.code())};
                return false;

            } catch (const std::bad_alloc &) {
                operation_failure = diagnostics::Failure{"resource_limit",
                    qcodex::localization::message("message.source.native_localization_allocation_failed")};
                return false;
            }
            bool record_available(const asset::AssetRef &ref) const override {
                return catalog_detail::record_available(ref);
            }
            bool references_available(const asset::AssetRef &ref) const override {
                catalog_detail::Occurrence target;
                diagnostics::Failure failure;
                return catalog_detail::occurrence(ref, target, failure) &&
                    catalog_detail::animation_definition_references(target.type);
            }
            bool references(const source::SourceContext &installation,
                const asset::AssetRef &ref,
                asset::SourceReceipt &output,
                diagnostics::Failure &failure,
                std::stop_token stop,
                const catalog::IReferences *references) const override {
                if (!references_available(ref)) {
                    failure = {"unsupported_references",
                        "This asset has no independent animation definition reference reader"};
                    return false;
                }
                asset::SourceRecord result;
                if (!record(installation, ref, result, failure, stop, references)) {
                    return false;
                }
                if (!result.reference_discovery) {
                    failure = {
                        "invalid_references", "The native animation definition has no reference discovery result"};
                    return false;
                }
                output = std::move(static_cast<asset::SourceReceipt &>(result));
                return true;
            }
            bool record(const source::SourceContext &installation,
                const asset::AssetRef &ref,
                asset::SourceRecord &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const catalog::IReferences *references) const override {
                asset::SourceRecord legacy_value_input_value;
                if (!catalog_detail::read_record(
                        installation, ref, packages, legacy_value_input_value, operation_failure, stop, references)) {
                    return false;
                }
                auto legacy_value = std::move(legacy_value_input_value);
                if (legacy_value.sound_bank) {
                    auto &bank = *legacy_value.sound_bank;
                    std::vector<names::IDictionary::LookupKey> keys;
                    std::vector<std::uint64_t> identities;
                    for (const auto &[key, samples] : bank.aliases)
                        if (!bank.alias_names.contains(key)) {
                            keys.push_back({"sound-alias", key & 0x7fffffffffffffff});
                            identities.push_back(key);
                        }
                    const auto alias_count = keys.size();
                    std::vector<std::string> sample_keys;
                    std::set<std::string> unique_samples;
                    for (const auto &[key, samples] : bank.aliases)
                        for (const auto &sample : samples)
                            if (sample && unique_samples.insert(*sample).second) {
                                std::uint64_t value = 0;
                                std::from_chars(sample->data(), sample->data() + sample->size(), value, 16);
                                keys.push_back({"asset", value});
                                sample_keys.push_back(*sample);
                            }
                    names::Snapshot snapshot;
                    if (!dictionary->lookup(keys, snapshot, operation_failure, stop)) return false;
                    if (snapshot.names.size() != keys.size()) {
                        operation_failure = {"name_dictionary_failed", "Sound-alias lookup count differs from its request"};
                        return false;
                    }
                    legacy_value.name_dictionary = static_cast<const names::SnapshotState &>(snapshot);
                    for (std::size_t n = 0; n < alias_count; ++n) {
                        if (snapshot.ready && !snapshot.error && snapshot.names[n] &&
                            (snapshot.names[n]->candidates == 1 || snapshot.names[n]->manual)) {
                            const auto &name = snapshot.names[n]->name;
                            std::uint64_t identity = 0xcbf29ce484222325ull;
                            for (const unsigned char byte : name)
                                identity = (identity ^ (byte >= 'A' && byte <= 'Z' ? byte + 32 : byte)) * 0x100000001b3ull;
                            if (identity == identities[n]) bank.alias_names.emplace(identity, name);
                        }
                    }
                    for (std::size_t n = 0; n < sample_keys.size(); ++n) {
                        const auto &name = snapshot.names[alias_count + n];
                        if (snapshot.ready && !snapshot.error && name && (name->candidates == 1 || name->manual) &&
                            name_exchange::asset_hash(name->name) == keys[alias_count + n].key)
                            bank.sample_names.emplace(sample_keys[n], name->name);
                    }
                }
                operation_output = std::move(legacy_value);
                return true;
            }
            bool text(const source::SourceContext &installation,
                const asset::AssetRef &ref,
                asset::SourceText &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token cancel) const override try {
                qcodex::asset_readers::ff25::native::strings::Codec selected_codec_input_value;
                if (!native::strings::codec(
                        installation.text_encoding, selected_codec_input_value, operation_failure)) {
                    return false;
                }
                auto selected_codec = std::move(selected_codec_input_value);
                qcodex::asset_readers::ff25::catalog_detail::Occurrence target_input_value;
                if (!occurrence(ref, target_input_value, operation_failure)) {
                    return false;
                }
                auto target = std::move(target_input_value);
                if (!catalog_detail::localized_type(target.type)) {
                    operation_failure = diagnostics::Failure{"unsupported_asset",
                        qcodex::localization::message("message.source.this_occurrence_has_no_text_reader")};
                    return false;
                }
                // 有界本地化路径失败后继续完整来源 fallback；先释放该尝试的输入正文和 lease 所有权。
                {
                    qcodex::asset_readers::ff25::catalog_detail::BoundedAsset bounded_input_value;
                    if (!catalog_detail::bounded_asset(
                            installation, ref, packages.inputs(), bounded_input_value, operation_failure, cancel)) {
                        return false;
                    }
                    auto bounded = std::move(bounded_input_value);
                    asset::SourceText result;
                    static_cast<asset::SourceReceipt &>(result) = bounded.receipt;
                    result.asset = ref;
                    asset::LocalizedEntry read_1_input_value;
                    if (!catalog_detail::bounded_localize(bounded.bytes(),
                            bounded.range,
                            ref.ordinal,
                            read_1_input_value,
                            operation_failure,
                            cancel,
                            selected_codec)) {
                        return false;
                    }
                    auto read_1 = std::move(read_1_input_value);
                    result.entry = std::move(read_1);
                    if (!result.lease->verify(operation_failure)) {
                        return false;
                    }

                    if (!result.entry.decode_error ||
                        result.entry.decode_error->code != "unsupported_reference_state") {
                        operation_output = std::move(result);
                        return true;
                    }
                }
                std::shared_ptr<const qcodex::asset_readers::ff25::native::fastfile::PackageGraph> graph_input_value;
                if (!packages.open(installation,
                        ref.source_path,
                        {.mode = ff::zone::Scope::Mode::through_exact,
                            .type_hash = target.type,
                            .isolate_failures = true},
                        false,
                        graph_input_value,
                        operation_failure,
                        cancel,
                        {},
                        target.region)) {
                    return false;
                }
                auto graph = std::move(graph_input_value);
                if (graph->zones()[0].source.input_sha256 != ref.source_revision) {
                    operation_failure = diagnostics::Failure{"source_changed",
                        qcodex::localization::message("message.source.asset_input_changed_refresh_the_catalog")};
                    return false;
                }
                asset::LocalizedEntry entry_input_value;
                if (!ff::localization_record(*graph->zones()[0].session,
                        static_cast<std::size_t>(target.ordinal),
                        entry_input_value,
                        operation_failure,
                        cancel,
                        selected_codec)) {
                    return false;
                }
                auto entry = std::move(entry_input_value);
                if (!entry.registered_key || ref.native_key != std::format("0x{:016x}", *entry.registered_key)) {
                    operation_failure = diagnostics::Failure{"source_changed",
                        qcodex::localization::message("message.source.native_text_occurrence_identity_changed")};
                    return false;
                }
                asset::SourceText result;
                static_cast<asset::SourceReceipt &>(result) = graph->zones()[0].source;
                result.lease = graph->source_lease();
                result.asset = ref;
                result.entry = std::move(entry);
                result.entry.ordinal = ref.ordinal;
                if (!result.lease->verify(operation_failure)) {
                    return false;
                }

                operation_output = std::move(result);
                return true;

            } catch (const std::system_error &error) {
                operation_failure = diagnostics::Failure{"io_error", io::error_message(error.code())};
                return false;

            } catch (const std::bad_alloc &) {
                operation_failure = diagnostics::Failure{
                    "resource_limit", qcodex::localization::message("message.source.native_text_allocation_failed")};
                return false;
            }
            bool image_available(const asset::AssetRef &ref) const override {
                if (!ref.native_key) {
                    return false;
                }
                qcodex::asset_readers::ff25::catalog_detail::Occurrence parsed_value;
                diagnostics::Failure parsed_failure;
                const bool parsed = occurrence(ref, parsed_value, parsed_failure);
                return parsed && parsed_value.type == 0xb35135fa;
            }
            bool image(const source::SourceContext &installation,
                const asset::AssetRef &ref,
                const asset::ImageReadOptions &options,
                asset::SourceImage &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token cancel,
                const catalog::IReferences *references) const override try {
                ff::PackageRequest request(packages, installation, references, cancel);
                qcodex::asset_readers::ff25::catalog_detail::Occurrence target_input_value;
                if (!occurrence(ref, target_input_value, operation_failure)) {
                    return false;
                }
                auto target = std::move(target_input_value);
                if (target.type != 0xb35135fa) {
                    operation_failure = diagnostics::Failure{"unsupported_asset",
                        qcodex::localization::message("message.source.this_occurrence_has_no_image_reader")};
                    return false;
                }
                std::shared_ptr<const qcodex::asset_readers::ff25::native::fastfile::PackageGraph> graph_input_value;
                if (!request.open(ref.source_path,
                        content_scope(0xb35135fa),
                        true,
                        graph_input_value,
                        operation_failure,
                        {},
                        target.region)) {
                    return false;
                }
                auto graph = std::move(graph_input_value);
                if (graph->zones()[0].source.input_sha256 != ref.source_revision) {
                    operation_failure = diagnostics::Failure{"source_changed",
                        qcodex::localization::message("message.source.asset_input_changed_refresh_the_catalog")};
                    return false;
                }
                const auto &records = graph->zones()[0].session->records();
                if (target.ordinal >= records.size()) {
                    operation_failure = diagnostics::Failure{"source_changed",
                        qcodex::localization::message("message.source.image_occurrence_is_absent_from_source")};
                    return false;
                }
                const ff::zone::Record *read_1;
                if (!loaded_record(records[static_cast<std::size_t>(target.ordinal)], read_1, operation_failure)) {
                    return false;
                }

                const auto &record = *std::move(read_1);
                if (record.type_hash != 0xb35135fa || !record.header || !record.name_key ||
                    ref.native_key != std::format("0x{:016x}", *record.name_key)) {
                    operation_failure = diagnostics::Failure{"source_changed",
                        qcodex::localization::message("message.source.native_image_occurrence_identity_changed")};
                    return false;
                }
                qcodex::asset_readers::ff25::native::ImageInput input_input_value;
                if (!native::image_input(*graph, *record.header, input_input_value, operation_failure, cancel)) {
                    return false;
                }
                auto input = std::move(input_input_value);
                native::ImageStreams image_streams(
                    installation, this->cdn, options.mip, options.stream_progress, cancel);
                asset::ImageData decoded_input_value;
                if (!native::read_image(input,
                        options,
                        [&](std::uint64_t key,
                            std::size_t size,
                            native::StreamData &output,
                            diagnostics::Failure &failure) -> bool {
                    return image_streams.read(key, size, output, failure);
                },
                        decoded_input_value,
                        operation_failure,
                        cancel)) {
                    return false;
                }
                auto decoded = std::move(decoded_input_value);
                asset::SourceImage result;
                static_cast<asset::SourceReceipt &>(result) = graph->zones()[0].source;
                result.asset = ref;
                result.image = std::move(decoded);
                result.lease = graph->source_lease();
                image_streams.bind(result);
                if (!result.lease->verify(operation_failure)) {
                    return false;
                }

                if ((cancel).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                if (!native::name_labels(result, *this->dictionary, operation_failure, cancel)) {
                    return false;
                }

                if (!result.lease->verify(operation_failure)) {
                    return false;
                }

                operation_output = std::move(result);
                return true;

            } catch (const std::system_error &error) {
                operation_failure = diagnostics::Failure{"io_error", io::error_message(error.code())};
                return false;

            } catch (const std::bad_alloc &) {
                operation_failure = diagnostics::Failure{
                    "resource_limit", qcodex::localization::message("message.source.native_image_allocation_failed")};
                return false;
            }

        private:
            bool animation_available(const asset::AssetRef &ref) const override {
                if (!ref.native_key) {
                    return false;
                }
                qcodex::asset_readers::ff25::catalog_detail::Occurrence parsed_value;
                diagnostics::Failure parsed_failure;
                const bool parsed = occurrence(ref, parsed_value, parsed_failure);
                return parsed && parsed_value.type == 0x622d3ebe;
            }
            bool animation(const source::SourceContext &installation,
                const asset::AssetRef &ref,
                const asset::AnimationReadOptions &options,
                asset::SourceAnimation &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token cancel,
                const catalog::IReferences *references) const override try {
                qcodex::asset_readers::ff25::catalog_detail::Occurrence target_input_value;
                if (!occurrence(ref, target_input_value, operation_failure)) {
                    return false;
                }
                auto target = std::move(target_input_value);
                if (target.type != 0x622d3ebe) {
                    operation_failure = diagnostics::Failure{"unsupported_asset",
                        qcodex::localization::message("message.source.this_occurrence_has_no_animation_reader")};
                    return false;
                }
                ff::PackageRequest request(packages, installation, references, cancel);
                std::shared_ptr<const qcodex::asset_readers::ff25::native::fastfile::PackageGraph> graph_input_value;
                if (!request.open(ref.source_path,
                        content_scope(0x622d3ebe),
                        true,
                        graph_input_value,
                        operation_failure,
                        {},
                        target.region)) {
                    return false;
                }
                auto graph = std::move(graph_input_value);
                if (graph->zones()[0].source.input_sha256 != ref.source_revision) {
                    operation_failure = diagnostics::Failure{"source_changed",
                        qcodex::localization::message("message.source.animation_input_changed_refresh_catalog")};
                    return false;
                }
                const auto &records = graph->zones()[0].session->records();
                if (target.ordinal >= records.size()) {
                    operation_failure = diagnostics::Failure{"source_changed",
                        qcodex::localization::message("message.source.animation_occurrence_is_absent_from_source")};
                    return false;
                }
                const ff::zone::Record *read_1;
                if (!loaded_record(records[static_cast<std::size_t>(target.ordinal)], read_1, operation_failure)) {
                    return false;
                }

                const auto &record = *std::move(read_1);
                if (record.kind != 6 || !record.header || !record.name_key ||
                    ref.native_key != std::format("0x{:016x}", *record.name_key)) {
                    operation_failure = diagnostics::Failure{"source_changed",
                        qcodex::localization::message("message.source.native_animation_occurrence_identity_changed")};
                    return false;
                }
                std::optional<native::Streams> streams;
                std::vector<std::shared_ptr<const io::ReadOnlyFile>> files;
                const auto extract = [&](std::uint64_t key,
                                         std::size_t size,
                                         native::StreamData &operation_output,
                                         diagnostics::Failure &operation_failure) -> bool {
                    if (!streams) {
                        qcodex::asset_readers::ff25::native::Streams read_1;
                        if (!native::Streams::open(installation, read_1, operation_failure, cancel)) {
                            return false;
                        }
                        streams.emplace(std::move(read_1));
                    }
                    qcodex::asset_readers::ff25::native::StreamData local_value;
                    diagnostics::Failure local_failure;
                    const bool local = streams->read(key, size, local_value, local_failure, cancel);
                    if (local) {
                        operation_output = std::move(local_value);
                        return true;
                    }
                    if (local_failure.code != "missing_stream") {
                        operation_failure = local_failure;
                        return false;
                    }
                    qcodex::asset_readers::ff25::native::CdnData found_input_value;
                    if (!this->cdn.read(installation.asset_root,
                            *streams,
                            key,
                            size,
                            found_input_value,
                            operation_failure,
                            cancel,
                            options.stream_progress)) {
                        return false;
                    }
                    auto found = std::move(found_input_value);
                    files.insert(files.end(), found.leases.begin(), found.leases.end());
                    operation_output = std::move(found.data);
                    return true;
                };
                asset::SourceAnimation result;
                static_cast<asset::SourceReceipt &>(result) = graph->zones()[0].source;
                result.asset = ref;
                asset::AnimationData read_2_input_value;
                if (!native::read_animation(*graph,
                        *record.header,
                        *record.name_key,
                        extract,
                        read_2_input_value,
                        operation_failure,
                        cancel)) {
                    return false;
                }
                auto read_2 = std::move(read_2_input_value);
                result.data = std::move(read_2);
                if (options.discover_references) {
                    native::MaterialReader reader(*graph, cancel, *this->programs);
                    asset::ReferenceDiscovery read_3_input_value;
                    if (!reader.references(
                            ref, ref.ordinal - target.ordinal, "root", false, read_3_input_value, operation_failure)) {
                        return false;
                    }
                    auto read_3 = std::move(read_3_input_value);
                    result.reference_discovery = std::move(read_3);
                }
                if (streams) {
                    const auto local = streams->leases();
                    files.insert(files.end(), local.begin(), local.end());
                }
                for (std::size_t z = 1; z < graph->zones().size(); ++z) {
                    const auto &parts = graph->zones()[z].source.components;
                    result.components.insert(result.components.end(), parts.begin(), parts.end());
                }
                for (const auto &f : files) {
                    result.components.push_back(
                        {f->path(), f->opened_observation().size, f->opened_observation().revision_key()});
                }
                result.lease = ff::source_lease(
                    std::move(files), streams ? streams->bind_lease(graph->source_lease()) : graph->source_lease());
                if (!result.lease->verify(operation_failure)) {
                    return false;
                }

                if ((cancel).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                if (!native::name_labels(result, *this->dictionary, operation_failure, cancel)) {
                    return false;
                }

                if (!result.lease->verify(operation_failure)) {
                    return false;
                }

                operation_output = std::move(result);
                return true;

            } catch (const std::system_error &e) {
                operation_failure = diagnostics::Failure{"io_error", io::error_message(e.code())};
                return false;

            } catch (const std::bad_alloc &) {
                operation_failure = diagnostics::Failure{"resource_limit",
                    qcodex::localization::message("message.source.native_animation_allocation_failed")};
                return false;
            }
            bool audio_available(const asset::AssetRef &ref) const override {
                if (!ref.native_key) {
                    return false;
                }
                qcodex::asset_readers::ff25::catalog_detail::Occurrence parsed_value;
                diagnostics::Failure parsed_failure;
                const bool parsed = occurrence(ref, parsed_value, parsed_failure);
                return parsed && parsed_value.type == 0x91df41b0;
            }
            bool audio(const source::SourceContext &installation,
                const asset::AssetRef &ref,
                asset::SourceAudio &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token cancel,
                const catalog::IReferences * = nullptr,
                const asset::AudioReadOptions &options = {}) const override try {
                if (options.locale || options.variation) {
                    operation_failure = {"unsupported_audio_selection",
                        localization::message("message.media-previewer.audio_selection_not_supported")};
                    return false;
                }
                qcodex::asset_readers::ff25::catalog_detail::Occurrence target_input_value;
                if (!occurrence(ref, target_input_value, operation_failure)) {
                    return false;
                }
                auto target = std::move(target_input_value);
                if (target.type != 0x91df41b0) {
                    operation_failure = diagnostics::Failure{"unsupported_asset",
                        qcodex::localization::message("message.source.this_occurrence_has_no_audio_reader")};
                    return false;
                }
                std::shared_ptr<const qcodex::asset_readers::ff25::native::fastfile::PackageGraph> graph_input_value;
                if (!packages.open(installation,
                        ref.source_path,
                        content_scope(0x91df41b0),
                        true,
                        graph_input_value,
                        operation_failure,
                        cancel,
                        {},
                        target.region)) {
                    return false;
                }
                auto graph = std::move(graph_input_value);
                if (graph->zones()[0].source.input_sha256 != ref.source_revision) {
                    operation_failure = diagnostics::Failure{"source_changed",
                        qcodex::localization::message("message.source.audio_input_changed_refresh_catalog")};
                    return false;
                }
                const auto &records = graph->zones()[0].session->records();
                if (target.ordinal >= records.size()) {
                    operation_failure = diagnostics::Failure{"source_changed",
                        qcodex::localization::message("message.source.audio_occurrence_is_absent_from_source")};
                    return false;
                }
                const ff::zone::Record *read_1;
                if (!loaded_record(records[static_cast<std::size_t>(target.ordinal)], read_1, operation_failure)) {
                    return false;
                }

                const auto &record = *std::move(read_1);
                if (record.kind != 186 || !record.header || !record.name_key ||
                    ref.native_key != std::format("0x{:016x}", *record.name_key)) {
                    operation_failure = diagnostics::Failure{"source_changed",
                        qcodex::localization::message("message.source.native_audio_occurrence_identity_changed")};
                    return false;
                }
                native::AudioInput input;
                if (!native::audio_input(*graph, *record.header, input, operation_failure)) {
                    return false;
                }
                std::optional<native::Streams> streams;
                const auto read = [&](std::uint64_t key,
                                      std::size_t min,
                                      std::size_t max,
                                      bool container,
                                      native::StreamData &operation_output,
                                      diagnostics::Failure &operation_failure) -> bool {
                    if (!streams) {
                        qcodex::asset_readers::ff25::native::Streams read_1;
                        if (!native::Streams::open(installation, read_1, operation_failure, cancel)) {
                            return false;
                        }
                        streams.emplace(std::move(read_1));
                    }
                    qcodex::asset_readers::ff25::native::StreamData read_2;
                    if (!streams->read_audio_object(key, min, max, container, read_2, operation_failure, cancel)) {
                        return false;
                    }
                    operation_output = std::move(read_2);
                    return true;
                };
                asset::SourceAudio result;
                static_cast<asset::SourceReceipt &>(result) = graph->zones()[0].source;
                result.asset = ref;
                asset::AudioData read_2_input_value;
                if (!native::read_audio(input, read, read_2_input_value, operation_failure, cancel)) {
                    return false;
                }
                auto read_2 = std::move(read_2_input_value);
                result.data = std::move(read_2);
                if (auto *decoded = std::get_if<asset::AudioDecoded>(&result.data)) {
                    std::vector<native::AudioNameLanguage> names;
                    names::SnapshotState name_state;
                    diagnostics::Failure language_failure;
                    if (!native::audio_name_languages(
                            *record.name_key, *dictionary, names, name_state, language_failure, cancel)) {
                        if (language_failure.kind == diagnostics::FailureKind::cancelled) {
                            operation_failure = language_failure;
                            return false;
                        }
                        decoded->diagnostics.push_back({"audio_language_unavailable", language_failure.message});
                    } else {
                        result.name_dictionary = std::move(name_state);
                        if (names.size() == 1) {
                            decoded->diagnostics.push_back({"logical_name", names.front().name});
                            decoded->diagnostics.push_back({"logical_language", names.front().language});
                        } else {
                            decoded->diagnostics.push_back(
                                {names.empty() ? "audio_language_unbound" : "audio_language_ambiguous",
                                    "No unique language declaration can be verified for the original sound key"});
                        }
                    }
                }
                if (!asset::validate_audio(result.data, operation_failure)) {
                    return false;
                }

                std::vector<std::shared_ptr<const io::ReadOnlyFile>> files;
                if (streams) {
                    files = streams->leases();
                }
                for (std::size_t z = 1; z < graph->zones().size(); ++z) {
                    const auto &parts = graph->zones()[z].source.components;
                    result.components.insert(result.components.end(), parts.begin(), parts.end());
                }
                for (const auto &f : files) {
                    result.components.push_back(
                        {f->path(), f->opened_observation().size, f->opened_observation().revision_key()});
                }
                result.lease = ff::source_lease(
                    std::move(files), streams ? streams->bind_lease(graph->source_lease()) : graph->source_lease());
                if (!result.lease->verify(operation_failure)) {
                    return false;
                }

                if ((cancel).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                operation_output = std::move(result);
                return true;

            } catch (const std::system_error &e) {
                operation_failure = diagnostics::Failure{"io_error", io::error_message(e.code())};
                return false;

            } catch (const std::bad_alloc &) {
                operation_failure = diagnostics::Failure{
                    "resource_limit", qcodex::localization::message("message.source.native_audio_allocation_failed")};
                return false;
            }
            bool model_available(const asset::AssetRef &ref) const override {
                if (!ref.native_key) {
                    return false;
                }
                qcodex::asset_readers::ff25::catalog_detail::Occurrence parsed_value;
                diagnostics::Failure parsed_failure;
                const bool parsed = occurrence(ref, parsed_value, parsed_failure);
                return parsed && parsed_value.type == 0xddc67364;
            }
            bool skeleton(const source::SourceContext &installation,
                const asset::AssetRef &ref,
                asset::SourceSkeleton &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token cancel,
                const catalog::IReferences *references) const override try {
                ff::PackageRequest request(packages, installation, references, cancel);
                qcodex::asset_readers::ff25::catalog_detail::Occurrence target_input_value;
                if (!occurrence(ref, target_input_value, operation_failure)) {
                    return false;
                }
                auto target = std::move(target_input_value);
                if (target.type != 0xddc67364) {
                    operation_failure = diagnostics::Failure{"unsupported_asset",
                        qcodex::localization::message("message.source.this_occurrence_has_no_skeleton_reader")};
                    return false;
                }
                std::shared_ptr<const qcodex::asset_readers::ff25::native::fastfile::PackageGraph> graph_input_value;
                if (!request.open(ref.source_path,
                        content_scope(0xddc67364),
                        true,
                        graph_input_value,
                        operation_failure,
                        {},
                        target.region)) {
                    return false;
                }
                auto graph = std::move(graph_input_value);
                if (graph->zones()[0].source.input_sha256 != ref.source_revision) {
                    operation_failure = diagnostics::Failure{"source_changed",
                        qcodex::localization::message("message.source.skeleton_input_changed_refresh_catalog")};
                    return false;
                }
                const auto &records = graph->zones()[0].session->records();
                if (target.ordinal >= records.size()) {
                    operation_failure = diagnostics::Failure{"source_changed",
                        qcodex::localization::message("message.source.skeleton_occurrence_is_absent_from_source")};
                    return false;
                }
                const ff::zone::Record *read_1;
                if (!loaded_record(records[static_cast<std::size_t>(target.ordinal)], read_1, operation_failure)) {
                    return false;
                }

                const auto &record = *std::move(read_1);
                if (record.kind != 8 || !record.header || !record.name_key ||
                    ref.native_key != std::format("0x{:016x}", *record.name_key)) {
                    operation_failure = diagnostics::Failure{"source_changed",
                        qcodex::localization::message("message.source.native_skeleton_occurrence_identity_changed")};
                    return false;
                }
                std::vector<std::shared_ptr<const io::ReadOnlyFile>> files;
                asset::SourceSkeleton result;
                static_cast<asset::SourceReceipt &>(result) = graph->zones()[0].source;
                result.asset = ref;
                asset::SkeletonData read_2_input_value;
                if (!native::read_skeleton(*graph, *record.header, read_2_input_value, operation_failure, cancel)) {
                    return false;
                }
                auto read_2 = std::move(read_2_input_value);
                result.skeleton = std::move(read_2);
                std::optional<asset::DeformationRestriction> read_3_input_value;
                if (!native::skeleton_deformation_restriction(
                        *graph, *record.header, read_3_input_value, operation_failure, cancel)) {
                    return false;
                }
                auto read_3 = std::move(read_3_input_value);
                result.reference_pose_only = std::move(read_3);
                for (std::size_t z = 1; z < graph->zones().size(); ++z) {
                    const auto &parts = graph->zones()[z].source.components;
                    result.components.insert(result.components.end(), parts.begin(), parts.end());
                }
                result.lease = ff::source_lease(std::move(files), graph->source_lease());
                if (!result.lease->verify(operation_failure)) {
                    return false;
                }

                if (!native::name_labels(result, *this->dictionary, operation_failure, cancel)) {
                    return false;
                }

                if (!result.lease->verify(operation_failure)) {
                    return false;
                }

                if ((cancel).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                operation_output = std::move(result);
                return true;

            } catch (const std::system_error &e) {
                operation_failure = diagnostics::Failure{"io_error", io::error_message(e.code())};
                return false;

            } catch (const std::bad_alloc &) {
                operation_failure = diagnostics::Failure{"resource_limit",
                    qcodex::localization::message("message.source.native_skeleton_allocation_failed")};
                return false;
            }
            bool geometry_preview(const source::SourceContext &installation,
                const asset::AssetRef &ref,
                const asset::GeometryPreviewOptions &options,
                asset::GeometryPreviewSource &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const catalog::IReferences *references) const override {
                auto prepared_options = options;
                if (auto *model = std::get_if<asset::ModelReadOptions>(&prepared_options);
                    model && !prepare_model_read_options(*model, operation_failure)) {
                    return false;
                }
                asset::GeometryPreviewSource legacy_value_input_value;
                if (!catalog_detail::GeometryPreviewReader(packages, this->cdn, *this->programs, *this->dictionary)
                        .read(installation,
                            ref,
                            prepared_options,
                            legacy_value_input_value,
                            operation_failure,
                            stop,
                            references)) {
                    return false;
                }
                auto legacy_value = std::move(legacy_value_input_value);
                operation_output = std::move(legacy_value);
                return true;
            }
            /** @brief 保持一个物理包的输入、引用请求和 shader 身份缓存；每次只驻留当前逻辑对象。 */
            class ModelMaterialsReader final : public asset::IModelMaterialsReader {
            public:
                ModelMaterialsReader(const SourceAdapter &provider,
                    const source::SourceContext &installation,
                    asset::AssetRef source,
                    const catalog::IReferences *references,
                    std::stop_token stop)
                    : provider(provider), installation(installation), source(std::move(source)),
                      shaders(installation, provider.cdn, streams, stop),
                      request(provider.packages,
                          installation,
                          references,
                          stop,
                          {},
                          ff::PackageRequest::DependencySelection::equal_values) {}
                bool read(std::span<const asset::AssetRef> refs,
                    asset::ModelMaterialBatch &output,
                    diagnostics::Failure &failure,
                    std::stop_token stop) override {
                    if (refs.empty() || refs.front().identity != source.identity ||
                        refs.front().source_path != source.source_path || refs.front().source_id != source.source_id ||
                        refs.front().catalog_id != source.catalog_id ||
                        refs.front().reader_revision != source.reader_revision) {
                        failure = {"invalid_arguments", "Model material reader belongs to a different physical source"};
                        return false;
                    }
                    return provider.read_model_materials(
                        installation, refs, output, failure, stop, request, reuse, shaders, streams);
                }

            private:
                const SourceAdapter &provider;
                const source::SourceContext &installation;
                asset::AssetRef source;
                std::optional<native::Streams> streams;
                native::ShaderReader shaders;
                ff::PackageRequest request;
                ff::PackageReuse reuse;
            };
            bool open_model_materials(const source::SourceContext &installation,
                const asset::AssetRef &ref,
                std::unique_ptr<asset::IModelMaterialsReader> &output,
                diagnostics::Failure &,
                std::stop_token stop,
                const catalog::IReferences *references) const override {
                output = std::make_unique<ModelMaterialsReader>(*this, installation, ref, references, stop);
                return true;
            }
            bool read_model_materials(const source::SourceContext &installation,
                std::span<const asset::AssetRef> refs,
                asset::ModelMaterialBatch &output,
                diagnostics::Failure &failure,
                std::stop_token stop,
                ff::PackageRequest &request,
                ff::PackageReuse &reuse,
                native::ShaderReader &shaders,
                std::optional<native::Streams> &streams) const {
                catalog_detail::Occurrence first;
                if (refs.empty() || !occurrence(refs.front(), first, failure)) {
                    return false;
                }
                std::shared_ptr<const ff::PackageGraph> graph;
                if (!request.open(refs.front().source_path,
                        content_scope(0xddc67364),
                        true,
                        graph,
                        failure,
                        {},
                        first.region,
                        &reuse)) {
                    return false;
                }
                const auto &primary = graph->zones()[0];
                if (primary.source.input_sha256 != refs.front().source_revision) {
                    failure = {"source_changed", "Model material source revision changed"};
                    return false;
                }
                asset::ModelMaterialBatch result;
                static_cast<asset::SourceReceipt &>(result) = primary.source;
                native::MaterialReader reader(*graph, stop, *this->programs);
                std::uint32_t slot = 0;
                for (const auto &ref : refs) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    asset::ModelMaterialDeclaration declaration;
                    declaration.asset = ref;
                    declaration.first_slot = slot;
                    diagnostics::Failure model_failure;
                    const auto read = [&]() -> bool {
                        catalog_detail::Occurrence target;
                        if (!occurrence(ref, target, model_failure)) {
                            return false;
                        }
                        if (target.region != first.region || target.type != 0xddc67364 ||
                            target.ordinal >= primary.session->records().size()) {
                            model_failure = {"source_changed", "Model occurrence differs from source batch"};
                            return false;
                        }
                        const ff::zone::Record *record;
                        if (!loaded_record(primary.session->records()[target.ordinal], record, model_failure)) {
                            return false;
                        }
                        if (record->kind != 8 || !record->header || !record->name_key ||
                            ref.native_key != std::format("0x{:016x}", *record->name_key)) {
                            model_failure = {"source_changed", "Native model identity changed"};
                            return false;
                        }
                        asset::ModelGeometry model;
                        if (!native::read_model_material_declaration(
                                *graph, *record->header, model, model_failure, stop)) {
                            return false;
                        }
                        declaration.lods = model.lods;
                        declaration.slot_count = static_cast<std::uint32_t>(model.material_keys.size());
                        if (declaration.slot_count > UINT32_MAX - slot) {
                            model_failure = {"resource_limit", "Material batch slot count overflows"};
                            return false;
                        }
                        return reader.model(*record->header, model, model_failure, true, slot);
                    };
                    if (!read()) {
                        if (model_failure.code == "source_changed" || stop.stop_requested()) {
                            failure = model_failure;
                            return false;
                        }
                        declaration.error = asset::DataDiagnostic{model_failure.code, model_failure.message};
                        declaration.slot_count = 0;
                    }
                    slot += declaration.slot_count;
                    result.models.push_back(std::move(declaration));
                }
                native::MaterialError material_failure;
                if (!reader.take(result.appearance, material_failure, false)) {
                    failure = native::material_failure(material_failure);
                    return false;
                }
                graph->append_equivalent_dependencies(result.dependencies);
                auto files = shaders.cache_leases();
                if (streams) {
                    const auto local = streams->leases();
                    files.insert(files.end(), local.begin(), local.end());
                }
                for (const auto &file : files) {
                    result.components.push_back(
                        {file->path(), file->opened_observation().size, file->opened_observation().revision_key()});
                }
                result.lease = ff::source_lease(
                    std::move(files), streams ? streams->bind_lease(graph->source_lease()) : graph->source_lease());
                for (std::size_t n = 1; n < graph->zones().size(); ++n) {
                    const auto &components = graph->zones()[n].source.components;
                    result.components.insert(result.components.end(), components.begin(), components.end());
                    const auto &membership = graph->zones()[n].source.membership;
                    result.membership.insert(result.membership.end(), membership.begin(), membership.end());
                }
                if (!result.lease->verify(failure) || stop.stop_requested()) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                    }
                    return false;
                }
                output = std::move(result);
                return true;
            }
            bool model(const source::SourceContext &installation,
                const asset::AssetRef &ref,
                const asset::ModelReadOptions &requested_options,
                asset::SourceModel &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token cancel,
                const catalog::IReferences *references) const override try {
                auto options = requested_options;
                if (!prepare_model_read_options(options, operation_failure)) {
                    return false;
                }
                ff::PackageRequest request(packages, installation, references, cancel);
                qcodex::asset_readers::ff25::catalog_detail::Occurrence target_input_value;
                if (!occurrence(ref, target_input_value, operation_failure)) {
                    return false;
                }
                auto target = std::move(target_input_value);
                if (target.type != 0xddc67364) {
                    operation_failure = diagnostics::Failure{"unsupported_asset",
                        qcodex::localization::message("message.source.this_occurrence_has_no_model_reader")};
                    return false;
                }
                std::shared_ptr<const qcodex::asset_readers::ff25::native::fastfile::PackageGraph> graph_input_value;
                if (!request.open(ref.source_path,
                        content_scope(0xddc67364),
                        true,
                        graph_input_value,
                        operation_failure,
                        {},
                        target.region)) {
                    return false;
                }
                auto graph = std::move(graph_input_value);
                if (graph->zones()[0].source.input_sha256 != ref.source_revision) {
                    operation_failure = diagnostics::Failure{"source_changed",
                        qcodex::localization::message("message.source.asset_input_changed_refresh_the_catalog")};
                    return false;
                }
                const auto &records = graph->zones()[0].session->records();
                if (target.ordinal >= records.size()) {
                    operation_failure = diagnostics::Failure{"source_changed",
                        qcodex::localization::message("message.source.model_occurrence_is_absent_from_source")};
                    return false;
                }
                const ff::zone::Record *read_1;
                if (!loaded_record(records[static_cast<std::size_t>(target.ordinal)], read_1, operation_failure)) {
                    return false;
                }

                const auto &record = *std::move(read_1);
                if (record.kind != 8 || !record.header || !record.name_key ||
                    ref.native_key != std::format("0x{:016x}", *record.name_key)) {
                    operation_failure = diagnostics::Failure{"source_changed",
                        qcodex::localization::message("message.source.native_model_occurrence_identity_changed")};
                    return false;
                }
                std::optional<native::Streams> streams;
                std::vector<std::shared_ptr<const io::ReadOnlyFile>> files;
                native::ImageStreams image_streams(
                    installation, this->cdn, options.image_options.mip, options.stream_progress, cancel);
                const auto image_extract = [&](std::uint64_t key,
                                               std::size_t size,
                                               native::StreamData &output,
                                               diagnostics::Failure &failure) -> bool {
                    return image_streams.read(key, size, output, failure);
                };
                const auto extract = [&](std::uint64_t key,
                                         std::size_t size,
                                         native::StreamData &operation_output,
                                         diagnostics::Failure &operation_failure) -> bool {
                    QCODEX_MEASURE_SCOPE(Model::GeometryIO);
                    if (!streams) {
                        qcodex::asset_readers::ff25::native::Streams read_1;
                        if (!native::Streams::open(installation, read_1, operation_failure, cancel)) {
                            return false;
                        }
                        streams.emplace(std::move(read_1));
                    }
                    qcodex::asset_readers::ff25::native::StreamData local_value;
                    diagnostics::Failure local_failure;
                    const bool local = streams->read(key, size, local_value, local_failure, cancel);
                    if (local) {
                        operation_output = std::move(local_value);
                        return true;
                    }
                    if (local_failure.code != "missing_stream") {
                        operation_failure = local_failure;
                        return false;
                    }
                    qcodex::asset_readers::ff25::native::CdnData found_input_value;
                    if (!this->cdn.read(installation.asset_root,
                            *streams,
                            key,
                            size,
                            found_input_value,
                            operation_failure,
                            cancel,
                            options.stream_progress)) {
                        return false;
                    }
                    auto found = std::move(found_input_value);
                    files.insert(files.end(), found.leases.begin(), found.leases.end());
                    operation_output = std::move(found.data);
                    return true;
                };
                asset::ModelGeometry decoded_input_value;
                const bool allow_unresolved_materials = options.allow_unresolved_preview_materials &&
                    !options.native_fields && (options.materials || options.shaders || options.images);
                if (!native::read_model(*graph,
                        *record.header,
                        options.lod,
                        [&](std::uint64_t key,
                            std::size_t size,
                            ff::Bytes &operation_output,
                            diagnostics::Failure &operation_failure) -> bool {
                    qcodex::asset_readers::ff25::native::StreamData data;
                    if (!extract(key, size, data, operation_failure)) {
                        return false;
                    }
                    operation_output = std::move(data.bytes);
                    return true;
                },
                        decoded_input_value,
                        operation_failure,
                        cancel,
                        native::ModelAssemblyPurpose::model,
                        allow_unresolved_materials)) {
                    return false;
                }
                auto decoded = std::move(decoded_input_value);
                asset::SourceModel result;
                static_cast<asset::SourceReceipt &>(result) = graph->zones()[0].source;
                result.asset = ref;
                result.model = std::move(decoded);
                if (options.native_fields) {
                    std::vector<asset::MaterialSourceData> materials;
                    native::MaterialReader reader(*graph, cancel, *this->programs, nullptr, &materials);
                    if (!reader.model(*record.header, result.model, operation_failure)) {
                        return false;
                    }

                    if (options.images) {
                        if (qcodex::asset_readers::ff25::native::MaterialError operation_checked_failure;
                            !reader.acquire_source_images(
                                options.image_options, image_extract, operation_checked_failure)) {
                            operation_failure =
                                qcodex::asset_readers::ff25::native::material_failure(operation_checked_failure);
                            return false;
                        }
                    }
                    result.appearance = reader.take_native();
                    asset::ModelSourceData read_2_input_value;
                    if (!native::model_export_source(*graph,
                            *record.header,
                            result.model,
                            *result.appearance,
                            std::move(materials),
                            read_2_input_value,
                            operation_failure,
                            cancel)) {
                        return false;
                    }
                    auto read_2 = std::move(read_2_input_value);
                    result.native_export = std::move(read_2);
                    for (std::size_t z = 1; z < graph->zones().size(); ++z) {
                        const auto &components = graph->zones()[z].source.components;
                        result.components.insert(result.components.end(), components.begin(), components.end());
                    }
                } else if (options.materials || options.shaders || options.images || options.discover_references ||
                    options.inspect_materials) {
                    // 原始/native_fields 分支不创建预览实例。只有实际普通模型渲染输入请求才冻结此策略。
                    if ((options.shaders || options.images) &&
                        !native::material_model_source::freeze_eye_preview_context(result.model, operation_failure)) {
                        return false;
                    }
                    native::ShaderReader shaders(installation, this->cdn, streams, cancel);
                    native::MaterialReader reader(
                        *graph, cancel, *this->programs, (options.shaders || options.images) ? &shaders : nullptr);
                    if (!reader.reference_material_request(options.reference_material_request, operation_failure)) {
                        return false;
                    }
                    if (!reader.model(*record.header, result.model, operation_failure)) {
                        return false;
                    }

                    if (options.images) {
                        if (qcodex::asset_readers::ff25::native::MaterialError operation_checked_failure;
                            !reader.acquire_images(
                                image_extract, operation_checked_failure, options.image_options, options.all_images)) {
                            operation_failure =
                                qcodex::asset_readers::ff25::native::material_failure(operation_checked_failure);
                            return false;
                        }
                    }
                    if (qcodex::asset_readers::ff25::native::MaterialError operation_checked_failure;
                        !reader.prepare_preview_geometry(&result.model, operation_checked_failure)) {
                        operation_failure =
                            qcodex::asset_readers::ff25::native::material_failure(operation_checked_failure);
                        return false;
                    }
                    if (options.images) {
                        if (qcodex::asset_readers::ff25::native::MaterialError operation_checked_failure;
                            !reader.prepare_vertices(result.model, operation_checked_failure)) {
                            operation_failure =
                                qcodex::asset_readers::ff25::native::material_failure(operation_checked_failure);
                            return false;
                        }
                    }
                    if (options.discover_references) {
                        asset::ReferenceDiscovery read_3_input_value;
                        if (!reader.references(ref,
                                ref.ordinal - target.ordinal,
                                std::format("lod:{}", result.model.selected_lod),
                                true,
                                read_3_input_value,
                                operation_failure)) {
                            return false;
                        }
                        auto read_3 = std::move(read_3_input_value);
                        result.reference_discovery = std::move(read_3);
                    }
                    qcodex::asset::AppearanceData read_4_input_value;
                    if (qcodex::asset_readers::ff25::native::MaterialError read_4_input_failure;
                        !reader.take(read_4_input_value, read_4_input_failure, options.inspect_materials)) {
                        operation_failure = qcodex::asset_readers::ff25::native::material_failure(read_4_input_failure);
                        return false;
                    }
                    auto read_4 = std::move(read_4_input_value);
                    result.appearance = std::move(read_4);
                    const auto &cache = shaders.cache_leases();
                    files.insert(files.end(), cache.begin(), cache.end());
                }
                if (streams) {
                    const auto local = streams->leases();
                    files.insert(files.end(), local.begin(), local.end());
                }
                for (const auto &f : files) {
                    result.components.push_back(
                        {f->path(), f->opened_observation().size, f->opened_observation().revision_key()});
                }
                result.lease = ff::source_lease(
                    std::move(files), streams ? streams->bind_lease(graph->source_lease()) : graph->source_lease());
                image_streams.bind(result);
                if (!result.lease->verify(operation_failure)) {
                    return false;
                }

                if ((cancel).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                if (!native::name_labels(result, *this->dictionary, operation_failure, cancel)) {
                    return false;
                }

                if (!result.lease->verify(operation_failure)) {
                    return false;
                }

                operation_output = std::move(result);
                return true;

            } catch (const std::system_error &error) {
                operation_failure = diagnostics::Failure{"io_error", io::error_message(error.code())};
                return false;

            } catch (const std::bad_alloc &) {
                operation_failure = diagnostics::Failure{
                    "resource_limit", qcodex::localization::message("message.source.native_model_allocation_failed")};
                return false;
            }
            bool scene_available(const asset::AssetRef &ref) const override {
                if (!ref.native_key) {
                    return false;
                }
                qcodex::asset_readers::ff25::catalog_detail::Occurrence parsed_value;
                diagnostics::Failure parsed_failure;
                const bool parsed = occurrence(ref, parsed_value, parsed_failure);
                return parsed && parsed_value.type == 0x02dbd7a1;
            }
            bool scene(const source::SourceContext &installation,
                const asset::AssetRef &ref,
                const asset::SceneReadOptions &options,
                asset::SourceScene &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token cancel,
                const catalog::IReferences *references) const override try {
                if (options.vehicle_context) {
                    operation_failure = {
                        "scene_vehicle_context_unavailable", "This source has no vehicle context reader"};
                    return false;
                }
                if (options.vehicle_track_phases) {
                    operation_failure = {"scene_track_phase_unavailable", "This source has no track phase binding"};
                    return false;
                }
                if (!options.vehicle_track_motion.empty()) {
                    operation_failure = {"scene_track_motion_unavailable", "This source has no track motion graph"};
                    return false;
                }
                if (options.environment_member) {
                    operation_failure = {"scene_environment_unavailable",
                        "This source has no selectable world environment member table"};
                    return false;
                }
                if (options.mode_ordinal) {
                    operation_failure = {"unsupported_scene_mode",
                        localization::message("message.media-previewer.scene_mode_not_supported")};
                    return false;
                }
                ff::PackageRequest request(packages, installation, references, cancel);
                qcodex::asset_readers::ff25::catalog_detail::Occurrence target_input_value;
                if (!occurrence(ref, target_input_value, operation_failure)) {
                    return false;
                }
                auto target = std::move(target_input_value);
                if (target.type != 0x02dbd7a1) {
                    operation_failure = diagnostics::Failure{"unsupported_asset",
                        qcodex::localization::message("message.source.this_occurrence_has_no_world_scene_reader")};
                    return false;
                }
                std::shared_ptr<const qcodex::asset_readers::ff25::native::fastfile::PackageGraph> graph_input_value;
                if (!request.open(ref.source_path,
                        {.mode = ff::zone::Scope::Mode::complete, .isolate_failures = true},
                        true,
                        graph_input_value,
                        operation_failure,
                        {},
                        target.region)) {
                    return false;
                }
                auto graph = std::move(graph_input_value);
                if (graph->zones()[0].source.input_sha256 != ref.source_revision) {
                    operation_failure = diagnostics::Failure{"source_changed",
                        qcodex::localization::message("message.source.scene_input_changed_refresh_the_catalog")};
                    return false;
                }
                const auto &records = graph->zones()[0].session->records();
                if (target.ordinal >= records.size()) {
                    operation_failure = diagnostics::Failure{"source_changed",
                        qcodex::localization::message("message.source.world_occurrence_is_absent_from_source")};
                    return false;
                }
                const ff::zone::Record *read_1;
                if (!loaded_record(records[static_cast<std::size_t>(target.ordinal)], read_1, operation_failure)) {
                    return false;
                }

                const auto &record = *std::move(read_1);
                if (record.kind != 41 || !record.header || !record.name_key ||
                    ref.native_key != std::format("0x{:016x}", *record.name_key)) {
                    operation_failure = diagnostics::Failure{"source_changed",
                        qcodex::localization::message("message.source.world_occurrence_identity_changed")};
                    return false;
                }
                std::optional<native::Streams> streams;
                std::vector<std::shared_ptr<const io::ReadOnlyFile>> files;
                native::ImageStreams image_streams(
                    installation, this->cdn, options.image_options.mip, options.stream_progress, cancel);
                const auto image_extract = [&](std::uint64_t key,
                                               std::size_t size,
                                               native::StreamData &output,
                                               diagnostics::Failure &failure) -> bool {
                    return image_streams.read(key, size, output, failure);
                };
                const auto extract = [&](std::uint64_t key,
                                         std::size_t size,
                                         native::StreamData &operation_output,
                                         diagnostics::Failure &operation_failure) -> bool {
                    if (!streams) {
                        qcodex::asset_readers::ff25::native::Streams read_1;
                        if (!native::Streams::open(installation, read_1, operation_failure, cancel)) {
                            return false;
                        }
                        streams.emplace(std::move(read_1));
                    }
                    qcodex::asset_readers::ff25::native::StreamData local_value;
                    diagnostics::Failure local_failure;
                    const bool local = streams->read(key, size, local_value, local_failure, cancel);
                    if (local) {
                        operation_output = std::move(local_value);
                        return true;
                    }
                    if (local_failure.code != "missing_stream") {
                        operation_failure = local_failure;
                        return false;
                    }
                    qcodex::asset_readers::ff25::native::CdnData found_input_value;
                    if (!this->cdn.read(installation.asset_root,
                            *streams,
                            key,
                            size,
                            found_input_value,
                            operation_failure,
                            cancel,
                            options.stream_progress)) {
                        return false;
                    }
                    auto found = std::move(found_input_value);
                    files.insert(files.end(), found.leases.begin(), found.leases.end());
                    operation_output = std::move(found.data);
                    return true;
                };
                // Auxiliary-only colour admission consumes strict offline shader identities.
                native::ShaderReader shaders(installation, this->cdn, streams, cancel);
                native::MaterialReader reader(*graph, cancel, *this->programs, &shaders);
                asset::SourceScene result;
                static_cast<asset::SourceReceipt &>(result) = graph->zones()[0].source;
                result.asset = ref;
                native::WorldTransientSources transients(packages, installation, graph, *record.name_key, cancel);
                asset::SceneGeometry read_2_input_value;
                if (!native::read_world(*graph,
                        *record.header,
                        [&](std::uint64_t key,
                            std::size_t size,
                            ff::Bytes &operation_output,
                            diagnostics::Failure &operation_failure) -> bool {
                    qcodex::asset_readers::ff25::native::StreamData data;
                    if (!extract(key, size, data, operation_failure)) {
                        return false;
                    }
                    operation_output = std::move(data.bytes);
                    return true;
                },
                        reader,
                        read_2_input_value,
                        operation_failure,
                        cancel,
                        nullptr,
                        nullptr,
                        [&](std::uint32_t zone,
                            std::optional<qcodex::asset_readers::ff25::native::WorldZoneSource> &operation_output,
                            diagnostics::Failure &operation_failure) -> bool {
                    return transients.read(zone, operation_output, operation_failure);
                })) {
                    return false;
                }
                auto read_2 = std::move(read_2_input_value);
                result.scene = std::move(read_2);
                if (options.images) {
                    if (qcodex::asset_readers::ff25::native::MaterialError operation_checked_failure;
                        !reader.acquire_images(
                            image_extract, operation_checked_failure, options.image_options, options.all_images)) {
                        operation_failure =
                            qcodex::asset_readers::ff25::native::material_failure(operation_checked_failure);
                        return false;
                    }
                }
                if (options.materials || options.shaders || options.images) {
                    if (qcodex::asset_readers::ff25::native::MaterialError operation_checked_failure;
                        !reader.prepare_preview_geometry(nullptr, operation_checked_failure)) {
                        operation_failure =
                            qcodex::asset_readers::ff25::native::material_failure(operation_checked_failure);
                        return false;
                    }
                }
                if (options.images) {
                    if (qcodex::asset_readers::ff25::native::MaterialError operation_checked_failure;
                        !reader.prepare_vertices(result.scene, operation_checked_failure)) {
                        operation_failure =
                            qcodex::asset_readers::ff25::native::material_failure(operation_checked_failure);
                        return false;
                    }
                }
                if (options.discover_references) {
                    asset::ReferenceDiscovery read_3_input_value;
                    if (!reader.references(
                            ref, ref.ordinal - target.ordinal, "root", true, read_3_input_value, operation_failure)) {
                        return false;
                    }
                    auto read_3 = std::move(read_3_input_value);
                    result.reference_discovery = std::move(read_3);
                }
                if (options.materials || options.shaders || options.images || options.discover_references ||
                    options.inspect_materials) {
                    qcodex::asset::AppearanceData read_4_input_value;
                    if (qcodex::asset_readers::ff25::native::MaterialError read_4_input_failure;
                        !reader.take(read_4_input_value, read_4_input_failure, options.inspect_materials)) {
                        operation_failure = qcodex::asset_readers::ff25::native::material_failure(read_4_input_failure);
                        return false;
                    }
                    auto read_4 = std::move(read_4_input_value);
                    result.appearance = std::move(read_4);
                }
                const auto &cache = shaders.cache_leases();
                files.insert(files.end(), cache.begin(), cache.end());
                if (streams) {
                    const auto local = streams->leases();
                    files.insert(files.end(), local.begin(), local.end());
                }
                for (const auto &file : files) {
                    result.components.push_back(
                        {file->path(), file->opened_observation().size, file->opened_observation().revision_key()});
                }
                result.lease = ff::source_lease(
                    std::move(files), streams ? streams->bind_lease(graph->source_lease()) : graph->source_lease());
                image_streams.bind(result);
                transients.bind(result);
                if (!result.lease->verify(operation_failure)) {
                    return false;
                }

                if ((cancel).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                if (!native::name_labels(result, *this->dictionary, operation_failure, cancel)) {
                    return false;
                }

                if (!result.lease->verify(operation_failure)) {
                    return false;
                }

                operation_output = std::move(result);
                return true;

            } catch (const std::system_error &e) {
                operation_failure = diagnostics::Failure{"io_error", io::error_message(e.code())};
                return false;

            } catch (const std::bad_alloc &) {
                operation_failure = diagnostics::Failure{
                    "resource_limit", qcodex::localization::message("message.source.world_scene_allocation_failed")};
                return false;
            }
            bool material_available(const asset::AssetRef &ref) const override {
                if (!ref.native_key) {
                    return false;
                }
                qcodex::asset_readers::ff25::catalog_detail::Occurrence parsed_value;
                diagnostics::Failure parsed_failure;
                const bool parsed = occurrence(ref, parsed_value, parsed_failure);
                return parsed && parsed_value.type == 0xd2e4d060;
            }
            bool native_asset(const source::SourceContext &installation,
                const asset::AssetRef &ref,
                asset::SourceNative &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const catalog::IReferences *references) const override {
                asset::SourceNative legacy_value_input_value;
                if (!native::native_export(installation,
                        ref,
                        packages,
                        this->cdn,
                        legacy_value_input_value,
                        operation_failure,
                        stop,
                        references)) {
                    return false;
                }
                auto legacy_value = std::move(legacy_value_input_value);
                operation_output = std::move(legacy_value);
                return true;
            }
            bool material(const source::SourceContext &installation,
                const asset::AssetRef &ref,
                const asset::MaterialReadOptions &options,
                asset::SourceMaterial &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token cancel,
                const catalog::IReferences *references) const override try {
                if (options.program_source) {
                    operation_failure = {
                        "unsupported_asset", "FF25 materials resolve their program from the native material"};
                    return false;
                }
                const auto dependency_selection = options.preview_instance && !options.native_fields
                    ? ff::PackageRequest::DependencySelection::equal_values
                    : ff::PackageRequest::DependencySelection::unique;
                std::optional<native::Streams> streams;
                native::ShaderReader shaders(installation, this->cdn, streams, cancel);
                const bool read_shaders = !options.native_fields && (options.shaders || options.images);
                ff::PackageRequest request(packages,
                    installation,
                    references,
                    cancel,
                    {},
                    dependency_selection);
                qcodex::asset_readers::ff25::catalog_detail::Occurrence target_input_value;
                if (!occurrence(ref, target_input_value, operation_failure)) {
                    return false;
                }
                auto target = std::move(target_input_value);
                if (target.type != 0xd2e4d060) {
                    operation_failure = diagnostics::Failure{"unsupported_asset",
                        qcodex::localization::message("message.source.this_occurrence_has_no_material_reader")};
                    return false;
                }
                const ff::zone::Scope scope = options.native_fields ? content_scope(target.type)
                                                                    : ff::zone::Scope{ff::zone::Scope::Mode::available,
                                                                          target.type,
                                                                          false,
                                                                          static_cast<std::size_t>(target.ordinal),
                                                                          true};
                std::shared_ptr<const qcodex::asset_readers::ff25::native::fastfile::PackageGraph> graph_input_value;
                if (!request.open(
                        ref.source_path, scope, true, graph_input_value, operation_failure, {}, target.region)) {
                    return false;
                }
                auto graph = std::move(graph_input_value);
                if (graph->zones()[0].source.input_sha256 != ref.source_revision) {
                    operation_failure = diagnostics::Failure{"source_changed",
                        qcodex::localization::message("message.source.material_input_changed_refresh_the_catalog")};
                    return false;
                }
                const auto &records = graph->zones()[0].session->records();
                if (target.ordinal >= records.size()) {
                    operation_failure = diagnostics::Failure{"source_changed",
                        qcodex::localization::message("message.source.material_occurrence_is_absent_from_source")};
                    return false;
                }
                const ff::zone::Record *read_1;
                if (!loaded_record(records[static_cast<std::size_t>(target.ordinal)], read_1, operation_failure)) {
                    return false;
                }

                const auto &record = *std::move(read_1);
                if (record.kind != 10 || !record.header || !record.name_key ||
                    ref.native_key != std::format("0x{:016x}", *record.name_key)) {
                    operation_failure = diagnostics::Failure{"source_changed",
                        qcodex::localization::message("message.source.native_material_occurrence_identity_changed")};
                    return false;
                }
                std::vector<std::shared_ptr<const io::ReadOnlyFile>> files;
                native::ImageStreams image_streams(
                    installation, this->cdn, options.image_options.mip, options.stream_progress, cancel);
                native::MaterialReader reader(*graph, cancel, *this->programs, read_shaders ? &shaders : nullptr);
                asset::SourceMaterial result;
                static_cast<asset::SourceReceipt &>(result) = graph->zones()[0].source;
                result.asset = ref;
                std::uint32_t read_2;
                if (!reader.material(*record.header, read_2, operation_failure)) {
                    return false;
                }

                result.material = std::move(read_2);
                if (options.preview_instance && !options.native_fields &&
                    !reader.set_instance_preview_request(result.material, operation_failure)) {
                    return false;
                }
                const auto extract = [&](std::uint64_t key,
                                         std::size_t size,
                                         native::StreamData &output,
                                         diagnostics::Failure &failure) -> bool {
                    return image_streams.read(key, size, output, failure);
                };
                if (options.images) {
                    if (options.native_fields) {
                        asset::ImageReadOptions image;
                        image.rgba = false;
                        image.native_mips = true;

                        if (qcodex::asset_readers::ff25::native::MaterialError operation_checked_failure;
                            !reader.acquire_source_images(image, extract, operation_checked_failure)) {
                            operation_failure =
                                qcodex::asset_readers::ff25::native::material_failure(operation_checked_failure);
                            return false;
                        }

                    } else {
                        if (qcodex::asset_readers::ff25::native::MaterialError operation_checked_failure;
                            !reader.acquire_images(extract, operation_checked_failure, options.image_options, true)) {
                            operation_failure =
                                qcodex::asset_readers::ff25::native::material_failure(operation_checked_failure);
                            return false;
                        }
                    }
                }
                if (options.native_fields) {
                    result.appearance = reader.take_native();
                } else {
                    if (qcodex::asset_readers::ff25::native::MaterialError operation_checked_failure;
                        !reader.prepare_preview_geometry(nullptr, operation_checked_failure)) {
                        operation_failure =
                            qcodex::asset_readers::ff25::native::material_failure(operation_checked_failure);
                        return false;
                    }
                    std::string read_3_input_value;
                    if (qcodex::asset_readers::ff25::native::MaterialError read_3_input_failure;
                        !reader.inspection(result.material, read_3_input_value, read_3_input_failure)) {
                        operation_failure = qcodex::asset_readers::ff25::native::material_failure(read_3_input_failure);
                        return false;
                    }
                    auto read_3 = std::move(read_3_input_value);
                    result.inspection_json = std::move(read_3);
                    qcodex::asset::AppearanceData read_4_input_value;
                    if (qcodex::asset_readers::ff25::native::MaterialError read_4_input_failure;
                        !reader.take(read_4_input_value, read_4_input_failure)) {
                        operation_failure = qcodex::asset_readers::ff25::native::material_failure(read_4_input_failure);
                        return false;
                    }
                    auto read_4 = std::move(read_4_input_value);
                    result.appearance = std::move(read_4);
                }
                graph->append_equivalent_dependencies(result.dependencies);
                const auto &cache = shaders.cache_leases();
                files.insert(files.end(), cache.begin(), cache.end());
                if (streams) {
                    const auto local = streams->leases();
                    files.insert(files.end(), local.begin(), local.end());
                }
                for (const auto &f : files) {
                    result.components.push_back(
                        {f->path(), f->opened_observation().size, f->opened_observation().revision_key()});
                }
                result.lease = ff::source_lease(
                    std::move(files), streams ? streams->bind_lease(graph->source_lease()) : graph->source_lease());
                image_streams.bind(result);
                if (!result.lease->verify(operation_failure)) {
                    return false;
                }

                if ((cancel).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                if (!native::name_labels(result, *this->dictionary, operation_failure, cancel)) {
                    return false;
                }

                if (!result.lease->verify(operation_failure)) {
                    return false;
                }

                operation_output = std::move(result);
                return true;

            } catch (const std::system_error &error) {
                operation_failure = diagnostics::Failure{"io_error", io::error_message(error.code())};
                return false;

            } catch (const std::bad_alloc &) {
                operation_failure = diagnostics::Failure{"resource_limit",
                    qcodex::localization::message("message.source.native_material_allocation_failed")};
                return false;
            }
            bool record_shared(const source::SourceContext &installation,
                const asset::AssetRef &ref,
                std::shared_ptr<const asset::SourceRecord> &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const catalog::IReferences *references) const override {
                catalog_detail::Occurrence target;
                if (!catalog_detail::occurrence(ref, target, operation_failure)) {
                    return false;
                }
                if (!catalog_detail::data_record_resolves_references(target.type) &&
                    !catalog_detail::animation_definition_references(target.type)) {
                    references = nullptr;
                }
                std::shared_ptr<const asset::SourceRecord> read_1_input_value;
                if (!content.read<asset::SourceRecord>("record",
                        installation,
                        ref,
                        catalog_detail::ContentOptions{},
                        *this->dictionary,
                        read_1_input_value,
                        operation_failure,
                        stop,
                        [&](std::shared_ptr<const ff::InputStamp> &observation,
                            diagnostics::Failure &observation_failure) {
                    return ff::InputStamp::observe(
                        installation, ref.source_path, packages.inputs(), observation, observation_failure, stop);
                },
                        [&](asset::SourceRecord &decode_output, diagnostics::Failure &decode_failure) -> bool {
                    qcodex::asset::SourceRecord validation_value;
                    if (!record(installation, ref, validation_value, decode_failure, stop, references)) {
                        return false;
                    }
                    decode_output = std::move(validation_value);
                    return true;
                },
                        references)) {
                    return false;
                }
                auto read_1 = std::move(read_1_input_value);
                operation_output = std::move(std::move(read_1));
                return true;
            }
            bool image_shared(const source::SourceContext &installation,
                const asset::AssetRef &ref,
                const asset::ImageReadOptions &options,
                std::shared_ptr<const asset::SourceImage> &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const catalog::IReferences *references) const override {
                std::shared_ptr<const asset::SourceImage> read_1_input_value;
                if (!content.read<asset::SourceImage>("image",
                        installation,
                        ref,
                        options,
                        *this->dictionary,
                        read_1_input_value,
                        operation_failure,
                        stop,
                        [&](std::shared_ptr<const ff::InputStamp> &observation,
                            diagnostics::Failure &observation_failure) {
                    return ff::InputStamp::observe(
                        installation, ref.source_path, packages.inputs(), observation, observation_failure, stop);
                },
                        [&](asset::SourceImage &decode_output, diagnostics::Failure &decode_failure) -> bool {
                    qcodex::asset::SourceImage validation_value;
                    if (!image(installation, ref, options, validation_value, decode_failure, stop, references)) {
                        return false;
                    }
                    decode_output = std::move(validation_value);
                    return true;
                },
                        references)) {
                    return false;
                }
                auto read_1 = std::move(read_1_input_value);
                operation_output = std::move(std::move(read_1));
                return true;
            }
            bool model_shared(const source::SourceContext &installation,
                const asset::AssetRef &ref,
                const asset::ModelReadOptions &requested_options,
                std::shared_ptr<const asset::SourceModel> &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const catalog::IReferences *references) const override {
                // 将提供方新声明的参考请求纳入实际模型缓存身份。
                auto options = requested_options;
                if (!prepare_model_read_options(options, operation_failure)) {
                    return false;
                }
                if (options.discover_references) {
                    qcodex::asset::SourceModel value;
                    if (!model(installation, ref, options, value, operation_failure, stop, references)) {
                        return false;
                    }
                    operation_output = std::move(std::make_shared<const asset::SourceModel>(std::move(value)));
                    return true;
                }
                std::shared_ptr<const asset::SourceModel> read_1_input_value;
                if (!content.read<asset::SourceModel>("model",
                        installation,
                        ref,
                        options,
                        *this->dictionary,
                        read_1_input_value,
                        operation_failure,
                        stop,
                        [&](std::shared_ptr<const ff::InputStamp> &observation,
                            diagnostics::Failure &observation_failure) {
                    return ff::InputStamp::observe(
                        installation, ref.source_path, packages.inputs(), observation, observation_failure, stop);
                },
                        [&](asset::SourceModel &decode_output, diagnostics::Failure &decode_failure) -> bool {
                    qcodex::asset::SourceModel validation_value;
                    if (!model(installation, ref, options, validation_value, decode_failure, stop, references)) {
                        return false;
                    }
                    decode_output = std::move(validation_value);
                    return true;
                },
                        references)) {
                    return false;
                }
                auto read_1 = std::move(read_1_input_value);
                operation_output = std::move(std::move(read_1));
                return true;
            }
            bool animation_shared(const source::SourceContext &installation,
                const asset::AssetRef &ref,
                const asset::AnimationReadOptions &options,
                std::shared_ptr<const asset::SourceAnimation> &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const catalog::IReferences *references) const override {
                if (options.discover_references) {
                    qcodex::asset::SourceAnimation read_1;
                    if (!animation(installation, ref, options, read_1, operation_failure, stop, references)) {
                        return false;
                    }
                    operation_output = std::move(std::make_shared<const asset::SourceAnimation>(std::move(read_1)));
                    return true;
                }
                std::shared_ptr<const asset::SourceAnimation> read_2_input_value;
                if (!content.read<asset::SourceAnimation>("animation",
                        installation,
                        ref,
                        options,
                        *this->dictionary,
                        read_2_input_value,
                        operation_failure,
                        stop,
                        [&](std::shared_ptr<const ff::InputStamp> &observation,
                            diagnostics::Failure &observation_failure) {
                    return ff::InputStamp::observe(
                        installation, ref.source_path, packages.inputs(), observation, observation_failure, stop);
                },
                        [&](asset::SourceAnimation &decode_output, diagnostics::Failure &decode_failure) -> bool {
                    qcodex::asset::SourceAnimation validation_value;
                    if (!animation(installation, ref, options, validation_value, decode_failure, stop, references)) {
                        return false;
                    }
                    decode_output = std::move(validation_value);
                    return true;
                })) {
                    return false;
                }
                auto read_2 = std::move(read_2_input_value);
                operation_output = std::move(std::move(read_2));
                return true;
            }
            bool audio_shared(const source::SourceContext &installation,
                const asset::AssetRef &ref,
                std::shared_ptr<const asset::SourceAudio> &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const catalog::IReferences * = nullptr,
                const asset::AudioReadOptions &options = {}) const override {
                if (options.locale || options.variation) {
                    operation_failure = {"unsupported_audio_selection",
                        localization::message("message.media-previewer.audio_selection_not_supported")};
                    return false;
                }
                std::shared_ptr<const asset::SourceAudio> legacy_value_input_value;
                if (!content.read<asset::SourceAudio>("audio",
                        installation,
                        ref,
                        catalog_detail::ContentOptions{},
                        *this->dictionary,
                        legacy_value_input_value,
                        operation_failure,
                        stop,
                        [&](std::shared_ptr<const ff::InputStamp> &observation,
                            diagnostics::Failure &observation_failure) {
                    return ff::InputStamp::observe(
                        installation, ref.source_path, packages.inputs(), observation, observation_failure, stop);
                },
                        [&](asset::SourceAudio &decode_output, diagnostics::Failure &decode_failure) -> bool {
                    qcodex::asset::SourceAudio validation_value;
                    if (!audio(installation, ref, validation_value, decode_failure, stop)) {
                        return false;
                    }
                    decode_output = std::move(validation_value);
                    return true;
                })) {
                    return false;
                }
                auto legacy_value = std::move(legacy_value_input_value);
                operation_output = std::move(legacy_value);
                return true;
            }
            bool scene_shared(const source::SourceContext &installation,
                const asset::AssetRef &ref,
                const asset::SceneReadOptions &options,
                std::shared_ptr<const asset::SourceScene> &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const catalog::IReferences *references) const override {
                if (options.discover_references || options.mode_ordinal || options.environment_member ||
                    options.vehicle_context || options.vehicle_track_phases || !options.vehicle_track_motion.empty()) {
                    qcodex::asset::SourceScene value;
                    if (!scene(installation, ref, options, value, operation_failure, stop, references)) {
                        return false;
                    }
                    operation_output = std::move(std::make_shared<const asset::SourceScene>(std::move(value)));
                    return true;
                }
                std::shared_ptr<const asset::SourceScene> read_1_input_value;
                if (!content.read<asset::SourceScene>("scene",
                        installation,
                        ref,
                        options,
                        *this->dictionary,
                        read_1_input_value,
                        operation_failure,
                        stop,
                        [&](std::shared_ptr<const ff::InputStamp> &observation,
                            diagnostics::Failure &observation_failure) {
                    return ff::InputStamp::observe(
                        installation, ref.source_path, packages.inputs(), observation, observation_failure, stop);
                },
                        [&](asset::SourceScene &decode_output, diagnostics::Failure &decode_failure) -> bool {
                    qcodex::asset::SourceScene validation_value;
                    if (!scene(installation, ref, options, validation_value, decode_failure, stop, references)) {
                        return false;
                    }
                    decode_output = std::move(validation_value);
                    return true;
                },
                        references)) {
                    return false;
                }
                auto read_1 = std::move(read_1_input_value);
                operation_output = std::move(std::move(read_1));
                return true;
            }
            bool material_shared(const source::SourceContext &installation,
                const asset::AssetRef &ref,
                const asset::MaterialReadOptions &options,
                std::shared_ptr<const asset::SourceMaterial> &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const catalog::IReferences *references) const override {
                std::shared_ptr<const asset::SourceMaterial> read_1_input_value;
                if (!content.read<asset::SourceMaterial>("material",
                        installation,
                        ref,
                        options,
                        *this->dictionary,
                        read_1_input_value,
                        operation_failure,
                        stop,
                        [&](std::shared_ptr<const ff::InputStamp> &observation,
                            diagnostics::Failure &observation_failure) {
                    return ff::InputStamp::observe(
                        installation, ref.source_path, packages.inputs(), observation, observation_failure, stop);
                },
                        [&](asset::SourceMaterial &decode_output, diagnostics::Failure &decode_failure) -> bool {
                    qcodex::asset::SourceMaterial validation_value;
                    if (!material(installation, ref, options, validation_value, decode_failure, stop, references)) {
                        return false;
                    }
                    decode_output = std::move(validation_value);
                    return true;
                },
                        references)) {
                    return false;
                }
                auto read_1 = std::move(read_1_input_value);
                operation_output = std::move(std::move(read_1));
                return true;
            }
            bool material_image(const source::SourceContext &installation,
                const asset::SourceReceipt &source,
                const asset::MaterialImage &image,
                std::uint32_t index,
                const asset::ImageReadOptions &options,
                asset::SourceMaterialImage &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const catalog::IReferences *) const override {
                asset::SourceMaterialImage legacy_value_input_value;
                if (!native::read_image_resource(installation,
                        source,
                        image,
                        index,
                        options,
                        this->cdn,
                        legacy_value_input_value,
                        operation_failure,
                        stop)) {
                    return false;
                }
                auto legacy_value = std::move(legacy_value_input_value);
                operation_output = std::move(legacy_value);
                return true;
            }
            bool material_preview(const asset::SourceReceipt &receipt,
                const asset::AppearanceData &appearance,
                std::uint32_t index,
                const qcodex::material::InstanceDesc &authored,
                asset::MaterialPreviewPurpose purpose,
                std::span<const asset::MeshData> meshes,
                const asset::SceneGeometry *scene,
                asset::MaterialPreview &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop) const override {
                qcodex::asset::MaterialPreview legacy_value_input_value;
                if (qcodex::asset_readers::ff25::native::MaterialError legacy_value_input_failure;
                    !native::prepare_material_preview(receipt,
                        appearance,
                        index,
                        authored,
                        purpose,
                        meshes,
                        scene,
                        *this->programs,
                        legacy_value_input_value,
                        legacy_value_input_failure,
                        stop)) {
                    operation_failure =
                        qcodex::asset_readers::ff25::native::material_failure(legacy_value_input_failure);
                    return false;
                }
                auto legacy_value = std::move(legacy_value_input_value);
                operation_output = std::move(legacy_value);
                return true;
            }
            bool containers_only = false;
            std::shared_ptr<const qcodex::material::IProgramInputsResolver> programs;
            std::shared_ptr<const names::IDictionary> dictionary;
            std::shared_ptr<cache::ICache> memory;
            ff::PackageLoader packages;
            catalog_detail::MapNames map_names{packages, this->memory};
            catalog_detail::ContentCache content;
            mutable native::CdnStore cdn;
        };
    } // namespace
    std::unique_ptr<asset::ISourceAdapter> create_source_adapter(std::filesystem::path cache,
        std::shared_ptr<cache::ICache> memory,
        std::shared_ptr<const qcodex::material::IProgramInputsResolver> programs,
        std::shared_ptr<const names::IDictionary> dictionary,
        bool containers_only) {
        return std::make_unique<SourceAdapter>(
            std::move(cache), std::move(memory), std::move(programs), std::move(dictionary), containers_only);
    }
} // namespace qcodex::asset_readers::ff25
