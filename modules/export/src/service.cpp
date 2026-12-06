#include <qcodex/assets/log.hpp>
#include <qcodex/io/file_lock.hpp>
#include <qcodex/crypto/file_digest.hpp>
#include <qcodex/diagnostics/crash.hpp>
#include <tuple>
#include <qcodex/localization/message.hpp>
// Freeze metadata, overlap one original read with encoding, and publish in plan order.
#include <qcodex/export/service.hpp>
#include <qcodex/export/png.hpp>
#include <qcodex/export/dds.hpp>
#include <qcodex/catalog/service.hpp>
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/io/atomic_file.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include "codec.hpp"
#include <qcodex/export/naming.hpp>
#include <qcodex/asset/display_name.hpp>
#include "transaction.hpp"
#include <qcodex/database/database.hpp>
#include <algorithm>
#include <array>
#include <cmath>

namespace qcodex::exporting {
    using namespace detail;
    namespace fs = std::filesystem;
    namespace {
        /// @brief 在一次规划、预览或执行中复用当前服务的绑定摘要，空指针表示未绑定。
        class BindingDigests {
        public:
            bool get(const Binding *binding, std::string_view &output, diagnostics::Failure &failure) {
                if (const auto found = values.find(binding); found != values.end()) {
                    output = found->second;
                    return true;
                }

                std::string bytes, digest;
                if (!encode_json_record(
                        binding ? std::optional(binding_record(*binding)) : std::nullopt, bytes, failure) ||
                    !crypto::sha256(std::as_bytes(std::span(bytes)), digest, failure)) {
                    return false;
                }
                output = values.emplace(binding, std::move(digest)).first->second;
                return true;
            }

        private:
            std::map<const Binding *, std::string> values;
        };
        bool valid_id(std::string_view value) {
            return !value.empty() && value.size() <= 128 && std::ranges::all_of(value, [](unsigned char c) {
                return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-';
            });
        }

        bool admits(const source::SourceContext &context, const source::FormatIdentity &identity) {
            return context.identity == identity || std::ranges::any_of(context.members, [&](const auto &member) {
                return admits(member, identity);
            });
        }

        const Binding *match(
            const std::vector<Binding> &bindings, const source::FormatIdentity &identity, std::string_view type) {
            for (const auto &value : bindings) {
                if (value.identity == identity && std::ranges::find(value.type_ids, type) != value.type_ids.end()) {
                    return &value;
                }
            }
            return nullptr;
        }
        bool find_exporter(const std::vector<ExporterInfo> &exporters,
            std::string_view id,
            const ExporterInfo *&operation_output,
            diagnostics::Failure &operation_failure) {
            const auto found = std::ranges::find(exporters, id, &ExporterInfo::id);
            if (found == exporters.end()) {
                operation_failure = invalid(
                    qcodex::localization::message("message.configuration.exporter_not_registered", {std::string(id)}));
                return false;
            }
            operation_output = &*found;
            return true;
        }
        bool read_configuration(std::string_view text, SettingsValue &output, diagnostics::Failure &failure) {
            SettingsValue value;
            if (const auto error = glz::read<serialization::JsonReadOptions{}>(value, text); error) {
                failure = {"invalid_export", glz::format_error(error, text)};
                return false;
            }
            output = std::move(value);
            return true;
        }
        bool read_frozen(std::string_view text, wire::FrozenRow &output, diagnostics::Failure &failure) {
            wire::FrozenRow row;
            if (const auto error = glz::read<serialization::JsonReadOptions{}>(row, text); error) {
                failure = {"invalid_export", glz::format_error(error, text)};
                return false;
            }
            output = std::move(row);
            return true;
        }
        template<class Function>
        bool lines(const io::ReadOnlyFile &file,
            Function &&visit,
            diagnostics::Failure &operation_failure,
            std::stop_token stop = {},
            std::size_t max_rows = SIZE_MAX) {
            std::string pending;
            std::array<std::byte, 65536> bytes{};
            const auto size = file.opened_observation().size;
            std::uint64_t offset = 0;
            std::size_t seen = 0;
            while (offset < size) {
                const auto count = static_cast<std::size_t>((std::min)(std::uint64_t(bytes.size()), size - offset));
                if (!file.read_into(offset, std::span(bytes).first(count), operation_failure, stop)) {
                    return false;
                }

                offset += count;
                const std::string_view text(reinterpret_cast<const char *>(bytes.data()), count);
                std::size_t at = 0;
                while (at < text.size()) {
                    const auto end = text.find('\n', at);
                    if (end == std::string_view::npos) {
                        pending += text.substr(at);
                        break;
                    }
                    pending += text.substr(at, end - at);
                    if (pending.empty()) {
                        operation_failure =
                            invalid(qcodex::localization::message("message.service.frozen_plan_contains_a_blank_line"));
                        return false;
                    }
                    wire::FrozenRow row;
                    if (!read_frozen(pending, row, operation_failure)) {
                        return false;
                    }
                    if (!visit(std::move(row), operation_failure)) {
                        return false;
                    }

                    if (++seen == max_rows) {
                        return file.verify(operation_failure);
                    }
                    pending.clear();
                    at = end + 1;
                }
            }
            if (!pending.empty()) {
                operation_failure =
                    invalid(qcodex::localization::message("message.service.frozen_plan_has_no_complete_final_line"));
                return false;
            }
            return file.verify(operation_failure);
        }
        using Planned = PlannedAsset;
        bool parse_item(const wire::FrozenRow &value,
            const std::vector<Binding> &bindings,
            BindingDigests &binding_digests,
            const std::vector<ExporterInfo> &exporters,
            const Registry &registry,
            Planned &output,
            diagnostics::Failure &failure) {
            Planned result;
            if (!decode_reference_record(value.asset, result.ref, failure)) {
                return false;
            }
            result.name = value.name;
            result.output_name = value.output_name;
            const auto expected = match(bindings, result.ref.identity, result.ref.type_id);
            std::string_view expected_hash;
            if (!binding_digests.get(expected, expected_hash, failure)) {
                return false;
            }
            if (expected_hash != value.binding_sha256) {
                failure = invalid(localization::message("message.service.export_binding_changed_after_planning"));
                return false;
            }
            if (expected) {
                result.binding = *expected;
            }
            if (value.selection) {
                const auto &selected = *value.selection;
                Selection selection;
                selection.binding_id = selected.binding_id;
                selection.exporter_id = selected.exporter_id;
                const ExporterInfo *info;
                if (!find_exporter(exporters, selection.exporter_id, info, failure)) {
                    return false;
                }
                std::unique_ptr<Exporter> instance;
                if (!registry.create(selection.exporter_id, instance, failure)) {
                    return false;
                }
                // 参数值仍由实际格式当前解析器解释；冻结行没有建立兼容 DOM。
                SettingsValue configuration;
                if (!read_configuration(selected.configuration.str, configuration, failure) ||
                    !instance->parse(configuration, selection.configuration, failure, 1) ||
                    !instance->validate(selection.configuration, result.ref, failure)) {
                    return false;
                }
                if (!expected || selection.binding_id != expected->id ||
                    std::ranges::find(expected->exporters, selection.exporter_id) == expected->exporters.end()) {
                    failure =
                        invalid(localization::message("message.service.plan_selection_does_not_belong_to_the_binding"));
                    return false;
                }
                result.selection = std::move(selection);
            } else if (expected) {
                failure = invalid(localization::message("message.service.plan_has_no_registered_export_selection"));
                return false;
            }
            output = std::move(result);
            return true;
        }
        Item outcome(const Planned &value,
            ItemStatus status,
            std::optional<fs::path> output = {},
            std::optional<std::string> code = {},
            std::vector<localization::Text> diagnostics = {},
            std::optional<diagnostics::Failure> failure = {}) {
            return {value.ref,
                value.name,
                value.selection ? std::optional(value.selection->exporter_id) : std::nullopt,
                status,
                std::move(output),
                std::move(code),
                std::move(diagnostics),
                std::move(failure)};
        }

    } // namespace
    struct Plan::Impl {
        PlanInfo info;
        std::unique_ptr<TemporaryFile> file;
        std::unique_ptr<io::ReadOnlyFile> input;
    };
    Plan::Plan(std::unique_ptr<Impl> value) : impl(std::move(value)) {}
    Plan::~Plan() = default;
    Plan::Plan(Plan &&) noexcept = default;
    Plan &Plan::operator=(Plan &&) noexcept = default;
    const PlanInfo &Plan::info() const {
        return this->impl->info;
    }
    Service::Service(fs::path staging,
        fs::path configuration,
        const catalog::Service &catalog,
        jobs::Executor &executor,
        std::vector<Binding> bindings,
        std::vector<ExportFactory> factories)
        : executor(executor), staging(std::move(staging)), configuration_root(std::move(configuration)),
          catalog(catalog), declared_bindings(std::move(bindings)), registry(std::move(factories)),
          exporter_list(registry.descriptors()), tasks(executor, jobs::Lane::io) {
        using DeclarationKey = std::tuple<std::string, std::string, std::string, std::string>;
        std::set<DeclarationKey> ids, types;
        for (const auto &value : declared_bindings) {
            const auto key = [&](const std::string &id) {
                return DeclarationKey{
                    value.identity.provider_id, value.identity.family_id, value.identity.format_version, id};
            };
            if (!valid_id(value.id) || value.name.empty() || value.type_ids.empty() ||
                !ids.insert(key(value.id)).second ||
                std::ranges::find(value.exporters, value.default_exporter) == value.exporters.end()) {
                diagnostics::fatal(
                    localization::render(localization::message("message.service.invalid_export_binding_declaration")));
            }
            std::set<std::string> exporters;
            for (const auto &id : value.exporters) {
                if (std::ranges::none_of(exporter_list, [&](const auto &exporter) {
                    return exporter.id == id && exporter.contract == value.input_contract &&
                        exporter.contract_version == value.input_version;
                })) {
                    diagnostics::fatal(localization::render(
                        localization::message("message.configuration.exporter_not_registered", {id})));
                }
                if (!exporters.insert(id).second) {
                    diagnostics::fatal(
                        localization::render(localization::message("message.service.duplicate_exporter_selection")));
                }
            }
            for (const auto &id : value.type_ids) {
                if (id.empty() || !types.insert(key(id)).second) {
                    diagnostics::fatal(localization::render(
                        localization::message("message.service.an_asset_type_belongs_to_multiple_export_bindings")));
                }
            }
        }
    }
    std::vector<Binding> Service::bindings(const source::FormatIdentity &identity) const {
        std::vector<Binding> result;
        for (const auto &value : declared_bindings) {
            if (value.identity == identity) {
                result.push_back(value);
            }
        }
        return result;
    }
    bool Service::visit(const source::SourceContext &installation,
        const Scope &scope,
        const std::function<bool(const catalog::CatalogEntry &, diagnostics::Failure &)> &visitor,
        std::optional<std::uint64_t> &generation,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        if (!protect(installation, {}, this->staging, operation_failure)) {
            return false;
        }

        std::unique_ptr<qcodex::exporting::detail::TemporaryFile> read_1;
        if (!TemporaryFile::create(this->staging, ".sqlite3", read_1, operation_failure)) {
            return false;
        }
        database::TemporarySet seen;
        if (!database::TemporarySet::open(read_1->path, executor.memory_budget(), seen, operation_failure, stop)) {
            return false;
        }
        catalog::ReadSession session;
        if (!this->catalog.read_session(installation, session, operation_failure, stop)) {
            return false;
        }
        const auto accept = [&](const catalog::CatalogEntry &value, diagnostics::Failure &callback_failure) {
            if ((stop).stop_requested()) {
                callback_failure = diagnostics::cancellation_failure();
                return false;
            }

            bool read_1;
            if (!seen.add(value.ref.asset_id, read_1, callback_failure)) {
                return false;
            }
            if (read_1) {
                if (!visitor(value, callback_failure)) {
                    return false;
                }
            }

            return true;
        };
        if (scope.kind == ScopeKind::assets) {
            if (scope.assets.empty()) {
                operation_failure = invalid(qcodex::localization::message("message.service.no_assets_selected"));
                return false;
            }
            for (const auto &id : scope.assets) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                catalog::CatalogEntry read_2;
                if (!session.asset(id, read_2, operation_failure)) {
                    return false;
                }
                if (!accept(std::move(read_2), operation_failure)) {
                    return false;
                }
            }
        } else if (scope.kind == ScopeKind::references) {
            if (scope.references.empty()) {
                operation_failure =
                    invalid(qcodex::localization::message("message.service.no_source_references_selected"));
                return false;
            }
            for (const auto &ref : scope.references) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                if (!admits(installation, ref.identity)) {
                    operation_failure = invalid(qcodex::localization::message(
                        "message.service.source_reference_belongs_to_a_different_game_identity"));
                    return false;
                }
                catalog::CatalogEntry value;
                if (!session.asset(ref.asset_id, value, operation_failure)) {
                    return false;
                }
                if (value.ref != ref) {
                    operation_failure = diagnostics::Failure{"source_changed",
                        qcodex::localization::message(
                            "message.service.original_asset_reference_or_source_revision_changed")};
                    return false;
                }
                if (!accept(value, operation_failure)) {
                    return false;
                }
            }
        } else if (scope.kind == ScopeKind::filter) {
            auto query = scope.query;
            query.limit = 500;
            query.cursor.reset();
            generation = scope.generation;
            do {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                catalog::CatalogPage page;
                if (!session.query(page, operation_failure, query)) {
                    return false;
                }
                if (generation && *generation != page.status.generation) {
                    operation_failure = diagnostics::Failure{"generation_changed",
                        qcodex::localization::message("message.service.catalog_changed_regenerate_the_plan")};
                    return false;
                }
                generation = page.status.generation;
                for (const auto &value : page.entries) {
                    if (!accept(value, operation_failure)) {
                        return false;
                    }
                }
                query.cursor = std::move(page.next_cursor);
            } while (query.cursor);
        } else {
            operation_failure = invalid(qcodex::localization::message("message.service.invalid_export_scope"));
            return false;
        }
        if (!seen.finish(operation_failure)) {
            return false;
        }

        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        return true;
    }
    bool Service::inspect(const source::SourceContext &installation,
        const Scope &scope,
        Inspection &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        Inspection result;
        std::map<std::string, std::size_t> groups;
        if (!visit(installation, scope, [&](const auto &value, diagnostics::Failure &callback_failure) {
            ++result.total;
            if (scope.kind == ScopeKind::assets) {
                result.selected_references.push_back(value.ref);
            }
            const auto found = match(declared_bindings, value.ref.identity, value.ref.type_id);
            if (!found) {
                ++result.unsupported;
                return true;
            }
            const auto [at, inserted] = groups.emplace(found->id, result.groups.size());
            if (inserted) {
                Group group;
                group.binding = *found;
                group.sample = value.ref;
                group.sample_name = value.name;
                for (const auto &id : found->exporters) {
                    const ExporterInfo *read_1;
                    if (!find_exporter(exporter_list, id, read_1, callback_failure)) {
                        return false;
                    }
                    group.exporters.push_back((*read_1));
                }
                result.groups.push_back(std::move(group));
            }
            ++result.groups[at->second].count;
            return true;
        }, result.generation, operation_failure, stop)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
    bool Service::plan(const Request &request,
        Plan &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        const ProgressSink &progress) const {
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (std::string validated_text; !existing(request.settings.existing, validated_text, operation_failure)) {
            return false;
        }
        std::filesystem::path output;
        if (!resolve(request.output, output, operation_failure)) {
            return false;
        }
        if (!protect(request.installation, {}, output, operation_failure)) {
            return false;
        }

        if (!protect(request.installation, {}, this->staging, operation_failure)) {
            return false;
        }

        auto impl = std::make_unique<Plan::Impl>();
        std::unique_ptr<qcodex::exporting::detail::TemporaryFile> plan_file;
        if (!TemporaryFile::create(this->staging, ".jsonl", plan_file, operation_failure)) {
            return false;
        }
        impl->file = std::move(plan_file);
        impl->info.request = request;
        impl->info.request.output = output;
        std::map<std::string, Selection> selections;
        for (const auto &value : request.selections) {
            const auto found = std::ranges::find_if(declared_bindings, [&](const auto &b) {
                return admits(request.installation, b.identity) && b.id == value.binding_id;
            });
            if (found == declared_bindings.end() ||
                std::ranges::find(found->exporters, value.exporter_id) == found->exporters.end() ||
                !selections.emplace(value.binding_id, value).second) {
                operation_failure = invalid(qcodex::localization::message(
                    "message.service.export_selection_does_not_belong_to_this_identity_binding_or_is_duplicated"));
                return false;
            }
            std::unique_ptr<qcodex::exporting::Exporter> instance;
            if (!registry.create(value.exporter_id, instance, operation_failure)) {
                return false;
            }
            if (!instance->validate(
                    value.configuration, asset::AssetRef{.identity = found->identity}, operation_failure)) {
                return false;
            }
        }
        std::string name_value;
        if (!output_name(request.filename, "asset", 1, false, name_value, operation_failure)) {
            return false;
        }
        (void)std::move(name_value);
        // The temporary file is already exclusively reserved. Open only our own path.
        if (bool validated_value; !file_system([&](std::error_code &error) {
            return fs::remove(impl->file->path, error);
        }, validated_value, operation_failure)) {
            return false;
        }
        std::unique_ptr<qcodex::exporting::detail::NewFile> file_owner;
        if (!NewFile::open(impl->file->path, file_owner, operation_failure)) {
            return false;
        }
        auto &file = *file_owner;
        crypto::Sha256 read_3;
        if (!crypto::Sha256::open(read_3, operation_failure)) {
            return false;
        }
        crypto::Sha256 hash = std::move(read_3);
        BindingDigests binding_digests;
        if (!visit(request.installation,
                request.scope,
                [&](const catalog::CatalogEntry &value, diagnostics::Failure &callback_failure) {
            if (!protect(request.installation, value.ref.source_path, output, callback_failure)) {
                return false;
            }

            const auto found = match(declared_bindings, value.ref.identity, value.ref.type_id);
            std::optional<wire::Selection> selected;
            if (found) {
                const auto choice = selections.find(found->id);
                Options defaults;
                if (!default_settings(found->default_exporter, defaults, callback_failure)) {
                    return false;
                }
                Selection actual = choice == selections.end() ? Selection{found->id, found->default_exporter, defaults}
                                                              : choice->second;
                SettingsValue values;
                if (!settings_values(actual.exporter_id, actual.configuration, values, callback_failure)) {
                    return false;
                }
                Options normalized;
                if (!parse_settings(actual.exporter_id, values, normalized, callback_failure)) {
                    return false;
                }
                actual.configuration = std::move(normalized);
                wire::Selection row;
                if (!selection_record(actual, row, callback_failure)) {
                    return false;
                }
                selected = std::move(row);
            } else {
                ++impl->info.unsupported;
            }
            wire::FrozenRow row;
            std::string_view binding_digest;
            if (!reference_record(value.ref, row.asset, callback_failure) ||
                !binding_digests.get(found, binding_digest, callback_failure)) {
                return false;
            }
            row.binding_sha256 = binding_digest;
            row.name = value.name;
            row.selection = std::move(selected);
            std::string read_5;
            if (!encode_json_record(row, read_5, callback_failure)) {
                return false;
            }
            const auto line = std::move(read_5) + '\n';
            if (!file.write(line, callback_failure)) {
                return false;
            }

            ++impl->info.total;
            if (progress) {
                progress({"plan", value.name, impl->info.total, {}});
            }
            return true;
        },
                impl->info.generation,
                operation_failure,
                stop)) {
            return false;
        }

        if (!impl->info.total) {
            operation_failure = invalid(qcodex::localization::message("message.service.export_scope_is_empty"));
            return false;
        }
        if (!file.sync(operation_failure)) {
            return false;
        }

        if (!file.close(operation_failure)) {
            return false;
        }

        // Names are assigned from the already-frozen metadata, using its actual count.
        // No second catalog/name view is opened to decide whether this is a batch.
        std::unique_ptr<qcodex::exporting::detail::TemporaryFile> named;
        if (!TemporaryFile::create(this->staging, ".jsonl", named, operation_failure)) {
            return false;
        }
        if (bool validated_value; !file_system([&](std::error_code &error) {
            return fs::remove(named->path, error);
        }, validated_value, operation_failure)) {
            return false;
        }
        {
            std::unique_ptr<qcodex::exporting::detail::NewFile> output_file_owner;
            if (!NewFile::open(named->path, output_file_owner, operation_failure)) {
                return false;
            }
            auto &output_file = *output_file_owner;
            io::ReadOnlyFile draft;
            if (!io::ReadOnlyFile::open(impl->file->path, draft, operation_failure)) {
                return false;
            }
            std::uint64_t sequence = 0;
            if (!lines(draft, [&](wire::FrozenRow row, diagnostics::Failure &callback_failure) {
                std::string assigned_name;
                if (!output_name(request.filename,
                        row.name,
                        ++sequence,
                        impl->info.total > 1 &&
                            !(row.selection && (row.selection->exporter_id.starts_with("builtin.animation.") ||
                                row.selection->exporter_id.starts_with("builtin.audio.") ||
                                row.selection->exporter_id == "builtin.soundbank.json")),
                        assigned_name,
                        callback_failure)) {
                    return false;
                }
                row.output_name = std::move(assigned_name);
                std::string read_5;
                if (!encode_json_record(row, read_5, callback_failure)) {
                    return false;
                }
                const auto line = std::move(read_5) + '\n';
                if (!output_file.write(line, callback_failure)) {
                    return false;
                }

                return hash.append(std::as_bytes(std::span(line)), callback_failure, stop);
            }, operation_failure, stop)) {
                return false;
            }

            if (!output_file.sync(operation_failure)) {
                return false;
            }

            if (!output_file.close(operation_failure)) {
                return false;
            }
        }
        std::swap(named->path, impl->file->path);
        if (impl->info.request.scope.kind == ScopeKind::filter) {
            impl->info.request.scope.generation = impl->info.generation;
            impl->info.request.scope.query.cursor.reset();
            impl->info.request.scope.query.limit = 500;
        }
        std::string read_4;
        if (!hash.finish(read_4, operation_failure, stop)) {
            return false;
        }
        impl->info.sha256 = std::move(read_4);
        io::ReadOnlyFile read_5;
        if (!io::ReadOnlyFile::open(impl->file->path, read_5, operation_failure)) {
            return false;
        }
        impl->input = std::make_unique<io::ReadOnlyFile>(std::move(read_5));
        operation_output = Plan(std::move(impl));
        return true;
    }
    bool Service::execute_one(const source::SourceContext &installation,
        const asset::AssetRef &ref,
        std::string name,
        std::string_view id,
        const fs::path &output,
        Options options,
        Exported &operation_output,
        diagnostics::Failure &operation_failure,
        TaskSettings settings,
        std::stop_token stop) const {
        const auto *binding = match(declared_bindings, ref.identity, ref.type_id);
        if (!binding || std::ranges::find(binding->exporters, id) == binding->exporters.end()) {
            operation_failure =
                diagnostics::Failure{"unsupported_export", "Source type is not bound to the selected exporter"};
            return false;
        }
        std::unique_ptr<qcodex::exporting::Exporter> instance;
        if (!registry.create(id, instance, operation_failure)) {
            return false;
        }
        std::filesystem::path path;
        if (!resolve(output, path, operation_failure)) {
            return false;
        }
        std::filesystem::path extension;
        if (!io::decode_path("." + instance->descriptor().format, extension, operation_failure)) {
            return false;
        }
        if (!io::filename_equals(path.extension(), extension.native())) {
            operation_failure = invalid("Output extension does not match the selected exporter");
            return false;
        }
        std::string stem;
        if (!io::encode_path(path.stem(), stem, operation_failure)) {
            return false;
        }
        std::string safe;
        if (!safe_name(stem, safe, operation_failure)) {
            return false;
        }
        if (safe != stem) {
            operation_failure = invalid("Invalid output filename");
            return false;
        }
        SourceData data{catalog, installation, ref, std::move(name)};
        ExecuteRequest request{staging, path.parent_path(), std::move(stem), settings, false, std::move(options)};
        return instance->execute(data, request, operation_output, operation_failure, stop);
    }

    namespace {
        struct PendingExport {
            PlannedAsset value;
            std::unique_ptr<Exporter> exporter;
            SourceData data;
            ExecuteRequest request;
        };
        using PreparedStep = std::variant<Item, PendingExport>;
    } // namespace
    struct Execution::Impl {
        std::shared_ptr<Plan::Impl> plan;
        std::unique_ptr<NewFile> report_file;
        Report report;
        bool stopped = false, finished = false;
        std::uint64_t index = 0, planned_index = 0, offset = 0;
        std::string buffer;
        std::optional<PendingExport> active;
        std::function<bool(const wire::FrozenRow &, PlannedAsset &, diagnostics::Failure &)> parse;
        std::function<bool(PlannedAsset, PreparedStep &, diagnostics::Failure &, std::stop_token, const ProgressSink &)>
            prepare;
        bool line(std::optional<wire::FrozenRow> &operation_output, diagnostics::Failure &operation_failure) {
            const auto &file = *plan->input;
            for (;;) {
                const auto end = buffer.find('\n');
                if (end != std::string::npos) {
                    auto text = buffer.substr(0, end);
                    buffer.erase(0, end + 1);
                    wire::FrozenRow row;
                    if (!read_frozen(text, row, operation_failure)) {
                        return false;
                    }
                    operation_output = std::optional(std::move(row));
                    return true;
                }
                if (offset == file.opened_observation().size) {
                    if (!buffer.empty()) {
                        operation_failure =
                            invalid(localization::message("message.service.frozen_plan_has_no_complete_final_line"));
                        return false;
                    }
                    if (!file.verify(operation_failure)) {
                        return false;
                    }

                    operation_output = std::optional<wire::FrozenRow>{};
                    return true;
                }
                std::array<std::byte, 65536> bytes;
                const auto count =
                    std::size_t(std::min(std::uint64_t(bytes.size()), file.opened_observation().size - offset));
                if (!file.read_into(offset, std::span(bytes).first(count), operation_failure)) {
                    return false;
                }

                offset += count;
                buffer.append(reinterpret_cast<const char *>(bytes.data()), count);
            }
        }
        bool record(Item result, diagnostics::Failure &operation_failure) {
            switch (result.status) {
            case ItemStatus::succeeded:
                ++report.succeeded;
                break;
            case ItemStatus::failed: {
                const auto failure = result.failure.value_or(diagnostics::Failure{
                    result.code.value_or("export_failed"), localization::TextSequence{result.diagnostics}});
                assets::log_asset_failure(diagnostics::Severity::error,
                    "Export",
                    failure,
                    result.asset,
                    std::format("exporter={} report={} item={}",
                        result.exporter_id.value_or(""),
                        diagnostics::path_text(report.report_path),
                        index));
                ++report.failed;
                if (plan->info.request.settings.stop_on_failure) {
                    stopped = true;
                }
                break;
            }
            case ItemStatus::skipped:
                ++report.skipped;
                break;
            case ItemStatus::unsupported:
                assets::log_asset_failure(diagnostics::Severity::warning,
                    "Export",
                    diagnostics::Failure{
                        result.code.value_or("unsupported_export"), localization::TextSequence{result.diagnostics}},
                    result.asset,
                    std::format("exporter={} report={} item={}",
                        result.exporter_id.value_or(""),
                        diagnostics::path_text(report.report_path),
                        index));
                ++report.unsupported;
                break;
            case ItemStatus::cancelled:
                report.cancelled = true;
                ++report.cancelled_items;
                break;
            }
            wire::Item value;
            if (!item_record(result, value, operation_failure)) {
                return false;
            }
            std::string text;
            if (!encode_json_record(value, text, operation_failure)) {
                return false;
            }
            if (!report_file->write(text + '\n', operation_failure)) {
                return false;
            }

            if (report.items.size() < 100) {
                report.items.push_back(std::move(result));
            }
            ++index;
            return true;
        }
        /** @brief 仅在执行入口最终返回失败时记录批次身份；逐项失败仍由 record 单独记录。 */
        void log_batch_failure(const diagnostics::Failure &failure,
            std::source_location location = std::source_location::current()) const {
            diagnostics::log_at(diagnostics::Severity::error,
                location,
                "Export",
                failure,
                "report={} item={}",
                diagnostics::path_text(report.report_path),
                index);
        }
        /// @brief 只推进冻结计划和元数据选择；报告按消费顺序登记，不由预取改写。
        bool take(std::optional<PreparedStep> &output,
            diagnostics::Failure &failure,
            std::stop_token stop,
            const ProgressSink &progress) {
            std::optional<wire::FrozenRow> row;
            if (!line(row, failure)) {
                return false;
            }
            if (!row) {
                output.reset();
                return true;
            }
            PlannedAsset value;
            if (!parse(*row, value, failure)) {
                return false;
            }
            PreparedStep selected;
            diagnostics::Failure selection_failure;
            if (!prepare(value, selected, selection_failure, stop, progress)) {
                selected.emplace<Item>(outcome(value,
                    selection_failure.kind == diagnostics::FailureKind::cancelled ? ItemStatus::cancelled
                                                                                  : ItemStatus::failed,
                    {},
                    selection_failure.code,
                    {selection_failure.message},
                    selection_failure));
            }
            ++planned_index;
            output.emplace(std::move(selected));
            return true;
        }
        bool finish(diagnostics::Failure &operation_failure, const ProgressSink &progress) {
            if (!report_file->sync(operation_failure)) {
                return false;
            }

            if (!report_file->close(operation_failure)) {
                return false;
            }

            if (index != report.total ||
                report.succeeded + report.failed + report.skipped + report.unsupported + report.cancelled_items !=
                    report.total) {
                operation_failure =
                    invalid(localization::message("message.service.export_report_does_not_cover_the_complete_plan"));
                return false;
            }
            finished = true;
            if (progress) {
                progress({"complete", {}, index - report.cancelled_items, report.total});
            }
            return true;
        }
        bool settle(bool succeeded,
            Exported result,
            const diagnostics::Failure &export_failure,
            diagnostics::Failure &operation_failure) {
            auto current = std::move(*active);
            active.reset();
            if (succeeded) {
                if (!record(outcome(current.value,
                                result.skipped ? ItemStatus::skipped : ItemStatus::succeeded,
                                result.output,
                                {},
                                std::move(result.warnings)),
                        operation_failure)) {
                    return false;
                }

            } else {
                const auto &error = export_failure;
                if (!record(outcome(current.value,
                                error.kind == diagnostics::FailureKind::cancelled ? ItemStatus::cancelled
                                                                                  : ItemStatus::failed,
                                {},
                                error.code,
                                {error.message},
                                error),
                        operation_failure)) {
                    return false;
                }
            }
            return true;
        }
    };
    Execution::Execution(std::shared_ptr<Impl> value) : impl(std::move(value)) {}
    Execution::~Execution() = default;
    Execution::Execution(Execution &&) noexcept = default;
    Execution &Execution::operator=(Execution &&) noexcept = default;
    Report Execution::report() const {
        return impl->report;
    }
    bool Execution::step(bool &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        const ProgressSink &progress) {
        if (impl->finished) {
            operation_output = true;
            return true;
        }
        std::optional<PreparedStep> selected;
        if (!impl->take(selected, operation_failure, stop, progress)) {
            impl->log_batch_failure(operation_failure);
            return false;
        }
        if (!selected) {
            operation_output = impl->finish(operation_failure, progress);
            if (!operation_output) {
                impl->log_batch_failure(operation_failure);
            }
            return operation_output;
        }
        operation_output = false;
        if (auto *item = std::get_if<Item>(&*selected)) {
            if (!impl->record(std::move(*item), operation_failure)) {
                impl->log_batch_failure(operation_failure);
                return false;
            }
            return true;
        }
        impl->active.emplace(std::move(std::get<PendingExport>(*selected)));
        auto &pending = *impl->active;
        Exported exported;
        diagnostics::Failure export_failure;
        const bool succeeded = pending.exporter->execute(pending.data, pending.request, exported, export_failure, stop);
        if (!impl->settle(succeeded, std::move(exported), export_failure, operation_failure)) {
            impl->log_batch_failure(operation_failure);
            return false;
        }
        return true;
    }
    jobs::Work<Report> Execution::run_async(
        jobs::Executor *executor, jobs::TaskContext context, std::stop_token stop, ProgressSink progress) {
        /// 只有当前输入和一个预取输入存活；提供方准备仍串行，CPU 编码与下一次读取重叠。
        struct Ready {
            std::optional<PreparedStep> selected;
            std::unique_ptr<PreparedExport> input;
        };
        const auto read = [&](Ready &ready, diagnostics::Failure &failure) {
            if (!impl->take(ready.selected, failure, stop, progress)) {
                return false;
            }
            if (ready.selected) {
                if (auto *pending = std::get_if<PendingExport>(&*ready.selected)) {
                    diagnostics::Failure preparation_failure;
                    if (!pending->exporter->prepare(
                            pending->data, pending->request, ready.input, preparation_failure, stop)) {
                        auto item = outcome(pending->value,
                            preparation_failure.kind == diagnostics::FailureKind::cancelled ? ItemStatus::cancelled
                                                                                            : ItemStatus::failed,
                            {},
                            preparation_failure.code,
                            {preparation_failure.message},
                            preparation_failure);
                        ready.selected->emplace<Item>(std::move(item));
                    }
                }
            }
            return true;
        };
        Ready current;
        diagnostics::Failure failure;
        if (!read(current, failure)) {
            impl->log_batch_failure(failure);
            co_return tasks::Result<Report>::partial(impl->report, std::move(failure));
        }
        while (current.selected) {
            if (auto *item = std::get_if<Item>(&*current.selected)) {
                if (!impl->record(std::move(*item), failure)) {
                    impl->log_batch_failure(failure);
                    co_return tasks::Result<Report>::partial(impl->report, std::move(failure));
                }
                current.selected.reset();
                current.input.reset();
                if (!read(current, failure)) {
                    impl->log_batch_failure(failure);
                    co_return tasks::Result<Report>::partial(impl->report, std::move(failure));
                }
            } else {
                impl->active.emplace(std::move(std::get<PendingExport>(*current.selected)));
                auto input = std::shared_ptr<PreparedExport>(std::move(current.input));
                auto encoding = executor->launch(jobs::Lane::cpu,
                    "export.encode",
                    [input = std::move(input), stop](jobs::TaskContext &encoding_context) -> tasks::Result<Exported> {
                    std::stop_source cancellation;
                    const auto cancel = [&] {
                        cancellation.request_stop();
                    };
                    std::stop_callback root_cancel(stop, cancel);
                    std::stop_callback child_cancel(encoding_context.stop_token(), cancel);
                    Exported exported;
                    diagnostics::Failure failure;
                    if (!input->encode(exported, failure, cancellation.get_token())) {
                        return failure;
                    }
                    return exported;
                });
                encoding.context().parent(context.id());
                // 来源正文只在此 IO 根工作中准备；CPU 工作只读取自己的准备数据并串行发布。
                Ready next;
                diagnostics::Failure read_failure;
                const bool read_ok = read(next, read_failure);
                auto result = co_await encoding;
                const bool succeeded = bool(result);
                Exported exported;
                diagnostics::Failure export_failure;
                if (succeeded) {
                    exported = std::move(result).value();
                } else {
                    export_failure = result.error();
                }
                if (!impl->settle(succeeded, std::move(exported), export_failure, failure)) {
                    impl->log_batch_failure(failure);
                    co_return tasks::Result<Report>::partial(impl->report, std::move(failure));
                }
                if (!read_ok) {
                    impl->log_batch_failure(read_failure);
                    co_return tasks::Result<Report>::partial(impl->report, std::move(read_failure));
                }
                // 预取不授权编码：前一项失败后，stop_on_failure 仍阻止下一项发布。
                if (impl->stopped && !stop.stop_requested() && next.selected) {
                    PlannedAsset value;
                    if (auto *pending = std::get_if<PendingExport>(&*next.selected)) {
                        value = pending->value;
                    } else {
                        // 已完成元数据分支也在实际消费前遵守停止策略。
                        auto &item = std::get<Item>(*next.selected);
                        item.status = ItemStatus::skipped;
                        item.code = "not_attempted";
                        item.output.reset();
                        item.diagnostics = {
                            localization::message("message.service.not_executed_due_to_stop_on_failure_policy")};
                    }
                    if (std::holds_alternative<PendingExport>(*next.selected)) {
                        next.selected->emplace<Item>(outcome(value,
                            ItemStatus::skipped,
                            {},
                            "not_attempted",
                            {localization::message("message.service.not_executed_due_to_stop_on_failure_policy")}));
                    }
                    next.input.reset();
                }
                current.selected.reset();
                if (next.selected) {
                    current.selected.emplace(std::move(*next.selected));
                }
                current.input = std::move(next.input);
            }
            if (progress) {
                progress({"items", {}, impl->index - impl->report.cancelled_items, impl->report.total});
            }
            co_yield std::monostate{};
        }
        if (!impl->finish(failure, progress)) {
            impl->log_batch_failure(failure);
            co_return tasks::Result<Report>::partial(impl->report, std::move(failure));
        }
        co_return impl->report;
    }

    bool Service::begin_execution(const Plan &plan,
        Execution &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        const auto &info = plan.info();
        const auto &request = info.request;
        const auto &file = *plan.impl->input;

        std::string verified_source_digest;
        if (!crypto::sha256_file(file, verified_source_digest, operation_failure)) {
            return false;
        }
        if (std::move(verified_source_digest) != info.sha256) {
            operation_failure = invalid(qcodex::localization::message("message.service.frozen_plan_digest_mismatch"));
            return false;
        }

        if (request.scope.kind == ScopeKind::filter && request.scope.generation) {
            catalog::CatalogQuery metadata;
            metadata.limit = 1;
            metadata.domain = request.scope.query.domain;
            catalog::CatalogPage read_2;
            if (!this->catalog.query(request.installation, read_2, operation_failure, metadata)) {
                return false;
            }
            if (std::move(read_2).status.generation != *request.scope.generation) {
                operation_failure = diagnostics::Failure{"generation_changed",
                    qcodex::localization::message("message.service.catalog_changed_regenerate_the_plan")};
                return false;
            }
        }
        std::filesystem::path root;
        if (!resolve(request.output, root, operation_failure)) {
            return false;
        }
        if (root != request.output) {
            operation_failure =
                invalid(qcodex::localization::message("message.service.output_path_changed_after_planning"));
            return false;
        }
        // Even an already-cancelled plan validates metadata and reports every item.
        std::uint64_t count = 0;
        BindingDigests binding_digests;
        if (!lines(file, [&](const wire::FrozenRow &row, diagnostics::Failure &callback_failure) {
            Planned value;
            if (!parse_item(
                    row, declared_bindings, binding_digests, exporter_list, registry, value, callback_failure)) {
                return false;
            }
            if (!admits(request.installation, value.ref.identity)) {
                callback_failure =
                    invalid(qcodex::localization::message("message.service.plan_asset_identity_mismatch"));
                return false;
            }
            if (!protect(request.installation, value.ref.source_path, request.output, callback_failure)) {
                return false;
            }

            ++count;
            return true;
        }, operation_failure)) {
            return false;
        }

        if (count != info.total) {
            operation_failure =
                invalid(qcodex::localization::message("message.service.frozen_plan_item_count_mismatch"));
            return false;
        }
        if (bool validated_value; !file_system([&](std::error_code &error) {
            return fs::create_directories(root, error);
        }, validated_value, operation_failure)) {
            return false;
        }
        if (std::filesystem::path validated_path; !resolve(root, validated_path, operation_failure)) {
            return false;
        }
        const auto internal = this->staging / L"runs";
        if (bool validated_value; !file_system([&](std::error_code &error) {
            return fs::create_directories(internal, error);
        }, validated_value, operation_failure)) {
            return false;
        }
        auto state = std::make_shared<Execution::Impl>();
        state->plan = plan.impl;
        state->report.total = info.total;
        std::string id;
        if (!random_id(id, operation_failure)) {
            return false;
        }
        std::filesystem::path name;
        if (!io::decode_path("export-report-" + id + ".jsonl", name, operation_failure)) {
            return false;
        }
        state->report.report_path = internal / name;
        std::unique_ptr<qcodex::exporting::detail::NewFile> report_file;
        if (!NewFile::open(state->report.report_path, report_file, operation_failure)) {
            return false;
        }
        state->report_file = std::move(report_file);
        state->parse = [this, binding_digests = std::move(binding_digests)](const wire::FrozenRow &row,
                           PlannedAsset &callback_output,
                           diagnostics::Failure &callback_failure) mutable {
            return parse_item(
                row, declared_bindings, binding_digests, exporter_list, registry, callback_output, callback_failure);
        };
        auto *run = state.get();
        state->prepare = [this, run, root](PlannedAsset value,
                             PreparedStep &callback_output,
                             diagnostics::Failure &callback_failure,
                             std::stop_token stop,
                             const ProgressSink &progress) {
            const auto &info = run->plan->info;
            const auto &request = info.request;
            const auto index = run->planned_index;
            if (stop.stop_requested()) {
                callback_output.emplace<Item>(outcome(value,
                    ItemStatus::cancelled,
                    {},
                    "cancelled",
                    {localization::message("message.transfer-tasks.task_cancelled")}));
                return true;
            }
            if (run->stopped) {
                callback_output.emplace<Item>(outcome(value,
                    ItemStatus::skipped,
                    {},
                    "not_attempted",
                    {localization::message("message.service.not_executed_due_to_stop_on_failure_policy")}));
                return true;
            }
            if (!value.selection) {
                callback_output.emplace<Item>(outcome(value,
                    ItemStatus::unsupported,
                    {},
                    "unsupported_export",
                    {localization::message(
                        "message.service.this_asset_has_no_registered_implemented_export_contract")}));
                return true;
            }
            const auto &selected = *value.selection;
            const ExporterInfo *read_1;
            if (!find_exporter(exporter_list, selected.exporter_id, read_1, callback_failure)) {
                return false;
            }
            const auto &descriptor = (*read_1);
            const bool saluki_output = descriptor.id == "builtin.soundbank.json" || descriptor.id.starts_with("builtin.audio.");
            const bool individual_directory = request.individual_directories && !saluki_output;
            ExecuteRequest target_request;
            target_request.output = root;
            if (descriptor.id == "builtin.soundbank.json") {
                target_request.output /= "sndbanks/json";
            } else if (descriptor.id.starts_with("builtin.audio.")) {
                // Saluki's snd value is relative to sounds and retains the native sample directories.
                std::string name = value.name;
                std::ranges::replace(name, '\\', '/');
                fs::path sample;
                if (!io::decode_path(name, sample, callback_failure)) return false;
                if (sample.is_absolute() || sample.has_root_name()) {
                    callback_failure = invalid("Audio source name must be a relative sample path");
                    return false;
                }
                for (const auto &part : sample) {
                    if (part == ".." || part == ".") {
                        callback_failure = invalid("Audio source name contains a traversal component");
                        return false;
                    }
                }
                target_request.output /= "sounds";
                target_request.output /= sample.parent_path();
            }
            target_request.stem = value.output_name;
            target_request.settings = request.settings;
            target_request.individual_directory = individual_directory;
            OutputTarget selected_target;
            if (!select_target(target_request, descriptor, selected_target, callback_failure)) {
                return false;
            }
            // 最终改名在编码持有输出锁时决定；预检不把临时可用的后缀冻结成新基名。
            auto stem = value.output_name;
            auto parent = target_request.output;
            if (individual_directory) {
                fs::path directory;
                if (!io::decode_path(stem, directory, callback_failure)) {
                    return false;
                }
                parent /= directory;
            }
            const auto &target = selected_target.primary;
            const bool skip = selected_target.skipped;
            if (skip) {
                callback_output.emplace<Item>(outcome(value,
                    ItemStatus::skipped,
                    target,
                    {},
                    {qcodex::localization::message(
                        "message.service.existing_output_skipped_as_configured_its_configuration_is_not_asserted_to_match_this")}));
                return true;
            }

            std::unique_ptr<qcodex::exporting::Exporter> instance;
            if (!registry.create(selected.exporter_id, instance, callback_failure)) {
                return false;
            }
            SourceData data{catalog, request.installation, value.ref, value.name};
            ExecuteRequest execution{staging,
                parent,
                stem,
                request.settings,
                individual_directory,
                selected.configuration,
                progress,
                index,
                info.total};
            callback_output.emplace<PendingExport>(
                PendingExport{std::move(value), std::move(instance), std::move(data), std::move(execution)});
            return true;
        };
        operation_output = Execution(std::move(state));
        return true;
    }
    bool Service::execute(const Plan &plan,
        Report &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        const ProgressSink &progress) const {
        Execution execution;
        if (!begin_execution(plan, execution, operation_failure, stop)) {
            return false;
        }
        for (;;) {
            bool done;
            if (!execution.step(done, operation_failure, stop, progress)) {
                return false;
            }
            if (done) {
                operation_output = execution.report();
                return true;
            }
        }
    }

    bool Service::preview(const Plan &plan,
        std::vector<PlannedAsset> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        std::vector<PlannedAsset> result;
        result.reserve(static_cast<std::size_t>((std::min)(plan.info().total, std::uint64_t{100})));
        BindingDigests binding_digests;
        if (!lines(*plan.impl->input, [&](const wire::FrozenRow &row, diagnostics::Failure &callback_failure) {
            if ((stop).stop_requested()) {
                callback_failure = diagnostics::cancellation_failure();
                return false;
            }

            Planned read_1;
            if (!parse_item(
                    row, declared_bindings, binding_digests, exporter_list, registry, read_1, callback_failure)) {
                return false;
            }
            result.push_back(std::move(read_1));
            return true;
        }, operation_failure, stop, 100)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
    namespace {
        bool planned_record(const PlannedAsset &value, wire::Planned &output, diagnostics::Failure &failure) {
            wire::Planned record;
            if (!reference_record(value.ref, record.asset, failure)) {
                return false;
            }
            record.name = value.name;
            record.output_name = value.output_name;
            if (value.binding) {
                record.binding = binding_record(*value.binding);
            }
            if (value.selection) {
                wire::Selection selected;
                if (!selection_record(*value.selection, selected, failure)) {
                    return false;
                }
                record.selection = std::move(selected);
            }
            output = std::move(record);
            return true;
        }
        bool inspection_record(const Inspection &value, wire::Inspection &output, diagnostics::Failure &failure) {
            wire::Inspection record{value.total, value.unsupported, value.generation};
            for (const auto &group : value.groups) {
                wire::Group row;
                row.binding = binding_record(group.binding);
                if (!reference_record(group.sample, row.sample, failure)) {
                    return false;
                }
                row.sample_name = group.sample_name;
                row.count = group.count;
                for (const auto &info : group.exporters) {
                    wire::Exporter exporter;
                    if (!exporter_record(info, exporter, failure)) {
                        return false;
                    }
                    row.exporters.push_back(std::move(exporter));
                }
                record.groups.push_back(std::move(row));
            }
            output = std::move(record);
            return true;
        }
        bool plan_record(const PlanInfo &value, wire::Plan &output, diagnostics::Failure &failure) {
            wire::Plan record;
            record.total = value.total;
            record.unsupported = value.unsupported;
            record.generation = value.generation;
            if (!io::encode_path(value.request.output, record.output, failure) ||
                !existing(value.request.settings.existing, record.settings.existing, failure)) {
                return false;
            }
            record.filename = value.request.filename;
            record.individual_directories = value.request.individual_directories;

            record.settings.stop_on_failure = value.request.settings.stop_on_failure;
            for (const auto &selected : value.request.selections) {
                wire::Selection row;
                if (!selection_record(selected, row, failure)) {
                    return false;
                }
                record.selections.push_back(std::move(row));
            }
            record.sha256 = value.sha256;
            output = std::move(record);
            return true;
        }
    }
    bool exporter_json(
        const ExporterInfo &value, std::string &output, diagnostics::Failure &failure, const Options *defaults) {
        wire::Exporter record;
        if (!exporter_record(value, record, failure)) {
            return false;
        }
        if (defaults) {
            SettingsValue values;
            if (!defaults->values(values, failure)) {
                return false;
            }
            std::string text;
            if (!json_text(values, text, failure)) {
                return false;
            }
            const auto configuration =
                glz::obj{"version", value.settings.version, "values", glz::raw_json{std::move(text)}};
            return encode_json_record(glz::merge{record, glz::obj{"configuration", configuration}}, output, failure);
        }
        return encode_json_record(record, output, failure);
    }
    bool binding_json(const Binding &value, std::string &output, diagnostics::Failure &failure) {
        return encode_json_record(binding_record(value), output, failure);
    }
    bool planned_json(const PlannedAsset &value, std::string &output, diagnostics::Failure &failure) {
        wire::Planned record;
        if (!planned_record(value, record, failure)) {
            return false;
        }
        return encode_json_record(record, output, failure);
    }
    bool inspection_json(const Inspection &value, std::string &output, diagnostics::Failure &failure) {
        wire::Inspection record;
        if (!inspection_record(value, record, failure)) {
            return false;
        }
        return encode_json_record(record, output, failure);
    }
    bool plan_json(const PlanInfo &value, std::string &output, diagnostics::Failure &failure) {
        wire::Plan record;
        if (!plan_record(value, record, failure)) {
            return false;
        }
        return encode_json_record(record, output, failure);
    }
    bool plan_json(const PlanInfo &value,
        const Inspection &inspection,
        std::span<const PlannedAsset> preview,
        std::string &output,
        diagnostics::Failure &failure) {
        wire::Plan record;
        wire::Inspection inspected;
        if (!plan_record(value, record, failure) || !inspection_record(inspection, inspected, failure)) {
            return false;
        }
        std::vector<wire::Planned> items;
        for (const auto &item : preview) {
            wire::Planned row;
            if (!planned_record(item, row, failure)) {
                return false;
            }
            items.push_back(std::move(row));
        }
        const auto additions =
            glz::obj{"groups", inspected.groups, "items", items, "items_truncated", value.total > preview.size()};
        return encode_json_record(glz::merge{record, additions}, output, failure);
    }
    bool report_json(const Report &value, std::string &operation_output, diagnostics::Failure &operation_failure) {
        wire::Report record;
        record.cancelled = value.cancelled;
        record.cancelled_items = value.cancelled_items;
        record.failed = value.failed;
        record.skipped = value.skipped;
        record.succeeded = value.succeeded;
        record.total = value.total;
        record.unsupported = value.unsupported;
        if (!io::encode_path(value.report_path, record.report_path, operation_failure)) {
            return false;
        }
        for (const auto &item : value.items) {
            wire::Item encoded;
            if (!item_record(item, encoded, operation_failure)) {
                return false;
            }
            record.items.push_back(std::move(encoded));
        }
        return encode_json_record(record, operation_output, operation_failure);
    }

} // namespace qcodex::exporting
