#include <qcodex/assets/log.hpp>
#include <qcodex/io/file_lock.hpp>
#include <qcodex/memory/budget.hpp>
#include <qcodex/crypto/file_digest.hpp>
#include <qcodex/diagnostics/crash.hpp>
#include <tuple>
#include <utility>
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
#include "export_inputs.hpp"
#include <qcodex/composition/description.hpp>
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
        Binding assembly_binding(const asset::AssetRef &root, const std::vector<ExporterInfo> &exporter_list) {
            Binding binding{root.identity,
                "qcodex.composition",
                "Composition",
                {root.type_id},
                "builtin.composition.cast",
                {},
                "qcodex.composition"};
            for (const auto &format : exporter_list) {
                if (format.contract == binding.input_contract && format.contract_version == binding.input_version) {
                    binding.exporters.push_back(format.id);
                }
            }
            return binding;
        }

        /// @brief 冻结图及各成员实际绑定。定义与骨架锚点允许没有独立文件导出器。
        bool assembly_digest(const composition::GraphSnapshot &graph,
            const std::vector<Binding> &bindings,
            std::string &output,
            diagnostics::Failure &failure) {
            std::string description;
            if (!composition::encode_graph(graph, description, failure)) {
                return false;
            }
            crypto::Sha256 hash;
            if (!crypto::Sha256::open(hash, failure) ||
                !hash.append(std::as_bytes(std::span(description)), failure, {})) {
                return false;
            }
            BindingDigests digests;
            for (const auto &ref : graph.resolved_assets) {
                const auto *binding = match(bindings, ref.identity, ref.type_id);
                const bool geometry = std::ranges::any_of(graph.nodes, [&](const auto &node) {
                    return node.role == composition::GraphRole::geometry && node.asset_id == ref.asset_id;
                });
                if (geometry &&
                    (!binding || binding->input_contract != "qcodex.model" || binding->input_version != 1)) {
                    failure = invalid("Composition geometry requires a declared model input");
                    return false;
                }
                std::string_view digest;
                wire::Reference member;
                std::string text;
                if (!digests.get(binding, digest, failure) || !reference_record(ref, member, failure) ||
                    !encode_json_record(member, text, failure) ||
                    !hash.append(std::as_bytes(std::span(text)), failure, {}) ||
                    !hash.append(std::as_bytes(std::span(digest)), failure, {})) {
                    return false;
                }
            }
            for (const auto &source : graph.sources) {
                std::vector<wire::Component> components;
                std::string text;
                if (!component_records(source.components, components, failure) ||
                    !encode_json_record(glz::obj{"sha256",
                                            source.input_sha256,
                                            "revision",
                                            source.reader_revision,
                                            "observation",
                                            source.observation_key,
                                            "components",
                                            components},
                        text,
                        failure) ||
                    !hash.append(std::as_bytes(std::span(text)), failure, {})) {
                    return false;
                }
            }
            return hash.finish(output, failure, {});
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
        bool target_record(const TargetRequest &target, wire::Target &record, diagnostics::Failure &failure) {
            if (!io::encode_path(target.output, record.output, failure) ||
                !existing(target.existing, record.existing, failure)) {
                return false;
            }
            record.filename = target.filename;
            record.individual_directories = target.individual_directories;
            record.live = target.live;
            for (const auto &choice : target.selections) {
                wire::Selection selected;
                if (!selection_record(choice, selected, failure)) {
                    return false;
                }
                record.selections.push_back(std::move(selected));
            }
            return true;
        }
        bool parse_item(const wire::FrozenRow &value,
            std::size_t target_index,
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
            const auto &delivery = value.deliveries[target_index];
            result.input_index = value.input_index;
            result.target_index = target_index;
            result.output_name = delivery.output_name;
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
            if (delivery.selection) {
                const auto &selected = *delivery.selection;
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
                std::move(failure),
                value.input_index,
                value.target_index};
        }

    } // namespace
    struct Plan::Impl {
        PlanInfo info;
        std::vector<Binding> assembly_bindings;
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
    bool Service::inspect_assembly(
        const composition::GraphSnapshot &graph, Inspection &output, diagnostics::Failure &failure) const {
        if (graph.roots.empty() || graph.character_skeleton.has_value() == graph.weapon_skeleton.has_value()) {
            failure = invalid("Composition requires a definition root and one verified skeleton");
            return false;
        }
        Inspection result;
        result.total = 1;
        auto &group = result.groups.emplace_back();
        group.sample = graph.roots.front();
        group.sample_name = graph.display_name.value_or(graph.root);
        group.binding = assembly_binding(group.sample, exporter_list);
        group.count = 1;
        for (const auto &id : group.binding.exporters) {
            const ExporterInfo *format;
            if (!find_exporter(exporter_list, id, format, failure)) {
                return false;
            }
            group.exporters.push_back(*format);
        }
        result.model_output_samples.push_back({group.sample, group.sample_name});
        output = std::move(result);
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
            if (found->input_contract == "qcodex.model" && result.model_output_samples.size() < 12) {
                result.model_output_samples.push_back({value.ref, value.name});
            }
            const auto [at, inserted] = groups.emplace(found->id, result.groups.size());
            if (inserted) {
                Group group;
                group.binding = *found;
                group.sample = value.ref;
                group.sample_name = value.name;
                group.sample_sequence = result.total;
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

        if (result.unsupported || std::ranges::any_of(result.groups, [](const auto &group) {
            return group.binding.input_contract != "qcodex.model";
        })) {
            result.model_output_samples.clear();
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

        if (request.targets.empty()) {
            operation_failure = invalid("At least one export target is required");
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
        auto &frozen = impl->info.request;
        std::optional<std::string> graph_digest;
        if (request.assembly) {
            if (request.assembly->roots.empty() || !request.scope.assets.empty() || !request.scope.references.empty() ||
                request.scope.generation) {
                operation_failure = invalid("Composition must supply its own definition roots and members");
                return false;
            }
            frozen.assembly = std::make_shared<const composition::GraphSnapshot>(*request.assembly);
            const auto &graph = *frozen.assembly;
            const auto &root = graph.roots.front();
            frozen.scope.kind = ScopeKind::references;
            frozen.scope.references = graph.roots;
            frozen.scope.references.insert(
                frozen.scope.references.end(), graph.resolved_assets.begin(), graph.resolved_assets.end());
            if (!assembly_digest(graph, declared_bindings, graph_digest.emplace(), operation_failure)) {
                return false;
            }
            auto binding = assembly_binding(root, exporter_list);
            if (std::ranges::find(binding.exporters, binding.default_exporter) == binding.exporters.end()) {
                operation_failure = invalid("No compatible composition exporter is registered");
                return false;
            }
            impl->assembly_bindings.push_back(std::move(binding));
        }
        const auto &bindings = frozen.assembly ? impl->assembly_bindings : declared_bindings;
        auto &targets = impl->info.request.targets;
        std::vector<wire::Target> policies;
        for (auto &target : targets) {
            fs::path output;
            std::string sample;
            if (!resolve(target.output, output, operation_failure) ||
                !protect(request.installation, {}, output, operation_failure) ||
                !output_name(target.filename, "asset", 1, false, sample, operation_failure)) {
                return false;
            }
            target.output = std::move(output);
            if (target.live &&
                (target.individual_directories || target.existing != ExistingFiles::skip || target.selections.empty() ||
                    std::ranges::any_of(target.selections, [](const auto &choice) {
                return choice.exporter_id != "builtin.model.blender" && choice.exporter_id != "builtin.model.unreal" &&
                    choice.exporter_id != "builtin.composition.blender" &&
                    choice.exporter_id != "builtin.composition.unreal";
            }))) {
                operation_failure =
                    invalid("Live delivery requires an explicit Blender or Unreal target and no file policy");
                return false;
            }
            std::set<std::string> selections;
            for (const auto &value : target.selections) {
                const auto found = std::ranges::find_if(bindings, [&](const auto &b) {
                    return admits(request.installation, b.identity) && b.id == value.binding_id;
                });
                if (found == bindings.end() ||
                    std::ranges::find(found->exporters, value.exporter_id) == found->exporters.end() ||
                    !selections.insert(value.binding_id).second) {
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
            if (!target_record(target, policies.emplace_back(), operation_failure)) {
                return false;
            }
        }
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
                frozen.scope,
                [&](const catalog::CatalogEntry &value, diagnostics::Failure &callback_failure) {
            for (const auto &target : targets) {
                if (!protect(request.installation, value.ref.source_path, target.output, callback_failure)) {
                    return false;
                }
            }
            const auto input_index = impl->info.input_count++;
            if (frozen.assembly && input_index) {
                return true;
            }
            const auto found = match(bindings, value.ref.identity, value.ref.type_id);
            wire::FrozenRow row;
            row.input_index = input_index;
            row.assembly_sha256 = graph_digest;
            if (!row.input_index) {
                row.targets = std::move(policies);
                row.stop_on_failure = request.stop_on_failure;
            }
            for (const auto &target : targets) {
                auto &delivery = row.deliveries.emplace_back();
                if (!found) {
                    ++impl->info.unsupported;
                    continue;
                }
                const auto choice = std::ranges::find(target.selections, found->id, &Selection::binding_id);
                Selection actual;
                if (choice == target.selections.end()) {
                    if (target.live) {
                        callback_failure = invalid("Every live binding must select Blender or Unreal explicitly");
                        return false;
                    }
                    actual.binding_id = found->id;
                    actual.exporter_id = found->default_exporter;
                    if (!default_settings(actual.exporter_id, actual.configuration, callback_failure)) {
                        return false;
                    }
                } else {
                    actual = *choice;
                }
                SettingsValue values;
                if (!settings_values(actual.exporter_id, actual.configuration, values, callback_failure)) {
                    return false;
                }
                Options normalized;
                if (!parse_settings(actual.exporter_id, values, normalized, callback_failure)) {
                    return false;
                }
                actual.configuration = std::move(normalized);
                if (!selection_record(actual, delivery.selection.emplace(), callback_failure)) {
                    return false;
                }
            }
            std::string_view binding_digest;
            if (!reference_record(value.ref, row.asset, callback_failure) ||
                !binding_digests.get(found, binding_digest, callback_failure)) {
                return false;
            }
            row.binding_sha256 = binding_digest;
            row.name = frozen.assembly && frozen.assembly->display_name ? *frozen.assembly->display_name : value.name;
            std::string read_5;
            if (!encode_json_record(row, read_5, callback_failure)) {
                return false;
            }
            const auto line = std::move(read_5) + '\n';
            if (!file.write(line, callback_failure)) {
                return false;
            }

            impl->info.total += targets.size();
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
                ++sequence;
                for (std::size_t index = 0; index < targets.size(); ++index) {
                    if (!output_name(targets[index].filename,
                            row.name,
                            sequence,
                            !frozen.assembly && impl->info.input_count > 1,
                            row.deliveries[index].output_name,
                            callback_failure)) {
                        return false;
                    }
                }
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
            std::unique_ptr<PreparedExport> input;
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
        std::optional<wire::FrozenRow> frozen_input, following;
        /// @brief 独立来源的首个目标，在 IO 工作完成并轮到该行之前不能编码或发布。
        struct NextGroup {
            ExportInputs inputs;
            PreparedStep step;
        };
        std::shared_ptr<NextGroup> prefetched;
        std::size_t target_index = 0;
        ExportInputs inputs;
        std::function<bool(const wire::FrozenRow &, std::size_t, PlannedAsset &, diagnostics::Failure &)> parse;
        std::function<bool(PlannedAsset,
            ExportInputs &,
            std::uint64_t,
            PreparedStep &,
            diagnostics::Failure &,
            std::stop_token,
            const ProgressSink &)>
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
                if (plan->info.request.stop_on_failure) {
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
        void prepare_step(const PlannedAsset &value,
            ExportInputs &working,
            std::uint64_t at,
            PreparedStep &selected,
            std::stop_token stop,
            const ProgressSink &progress) {
            diagnostics::Failure selection_failure;
            if (!prepare(value, working, at, selected, selection_failure, stop, progress)) {
                selected.emplace<Item>(outcome(value,
                    selection_failure.kind == diagnostics::FailureKind::cancelled ? ItemStatus::cancelled
                                                                                  : ItemStatus::failed,
                    {},
                    selection_failure.code,
                    {selection_failure.message},
                    selection_failure));
            }
        }
        /// @brief 串行解码计划行。仅在配置来源边界借出下一行的首个目标，保留原规划顺序。
        bool next_group(std::optional<PlannedAsset> &candidate, diagnostics::Failure &failure) {
            if (prefetched || plan->info.request.stop_on_failure || plan->info.request.assembly ||
                planned_index + 1 >= report.total) {
                return true;
            }
            if (!frozen_input && !line(frozen_input, failure)) {
                return false;
            }
            const auto configuration = [](const wire::Delivery &delivery) {
                return delivery.selection &&
                    (delivery.selection->exporter_id.starts_with("builtin.file.") ||
                        delivery.selection->exporter_id == "builtin.scriptbundle.json" ||
                        delivery.selection->exporter_id == "builtin.stringtable.csv" ||
                        delivery.selection->exporter_id == "builtin.stringtable.json");
            };
            if (!frozen_input || target_index + 1 != frozen_input->deliveries.size() ||
                !configuration(frozen_input->deliveries.back())) {
                return true;
            }
            if (!line(following, failure)) {
                return false;
            }
            if (!following || following->asset.source_id == frozen_input->asset.source_id ||
                following->deliveries.empty() || !configuration(following->deliveries.front())) {
                return true;
            }
            return parse(*following, 0, candidate.emplace(), failure);
        }
        /// @brief 按目标顺序准备同一冻结来源，最后一个目标准备后释放共享引用。预取不提交文件。
        bool take(std::optional<PreparedStep> &output,
            diagnostics::Failure &failure,
            std::stop_token stop,
            const ProgressSink &progress) {
            auto &row = frozen_input;
            if (!row) {
                if (!line(row, failure)) {
                    return false;
                }
                if (!row) {
                    output.reset();
                    return true;
                }
            }
            PreparedStep selected;
            if (prefetched) {
                inputs = std::move(prefetched->inputs);
                selected = std::move(prefetched->step);
                prefetched.reset();
            } else {
                PlannedAsset value;
                if (!parse(*row, target_index, value, failure)) {
                    return false;
                }
                prepare_step(value, inputs, planned_index, selected, stop, progress);
            }
            report.package_builds += std::exchange(inputs.batch.builds, 0);
            report.package_hits += std::exchange(inputs.batch.hits, 0);
            report.opened_groups += std::exchange(inputs.opened_groups, 0);
            report.reused_groups += std::exchange(inputs.reused_groups, 0);
            report.source_reads += std::exchange(inputs.reads, 0);
            report.source_reuses += std::exchange(inputs.reuses, 0);
            if (++target_index == row->deliveries.size()) {
                row = std::exchange(following, std::nullopt);
                target_index = 0;
                auto prepared = std::move(inputs.batch.prepared);
                auto group = std::move(inputs.group);
                inputs = {};
                inputs.group = std::move(group);
                inputs.batch.prepared = std::move(prepared);
            }
            ++planned_index;
            output.emplace(std::move(selected));
            return true;
        }
        bool finish(diagnostics::Failure &operation_failure, const ProgressSink &progress) {
            inputs = {};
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
                auto item = outcome(current.value,
                    result.skipped ? ItemStatus::skipped : ItemStatus::succeeded,
                    result.output,
                    {},
                    std::move(result.warnings));
                if (result.project) {
                    item.output.reset();
                    item.project = std::move(result.project);
                }
                if (!record(std::move(item), operation_failure)) {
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
        const bool succeeded = pending.input->encode(exported, export_failure, stop);
        if (!impl->settle(succeeded, std::move(exported), export_failure, operation_failure)) {
            impl->log_batch_failure(operation_failure);
            return false;
        }
        return true;
    }
    jobs::Work<Report> Execution::run_async(
        jobs::Executor *executor, jobs::TaskContext context, std::stop_token stop, ProgressSink progress) {
        // CPU 串行编码发布。来源切换允许另一条 IO 工作准备下一组，组内仍按原顺序共享输入。
        using Ready = std::optional<PreparedStep>;
        const auto read = [&](Ready &ready, diagnostics::Failure &failure) {
            return impl->take(ready, failure, stop, progress);
        };
        Ready current;
        diagnostics::Failure failure;
        if (!read(current, failure)) {
            impl->log_batch_failure(failure);
            co_return tasks::Result<Report>::partial(impl->report, std::move(failure));
        }
        while (current) {
            if (auto *item = std::get_if<Item>(&*current)) {
                if (!impl->record(std::move(*item), failure)) {
                    impl->log_batch_failure(failure);
                    co_return tasks::Result<Report>::partial(impl->report, std::move(failure));
                }
                current.reset();
                if (!read(current, failure)) {
                    impl->log_batch_failure(failure);
                    co_return tasks::Result<Report>::partial(impl->report, std::move(failure));
                }
            } else {
                impl->active.emplace(std::move(std::get<PendingExport>(*current)));
                auto input = std::shared_ptr<PreparedExport>(std::move(impl->active->input));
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
                Ready next;
                diagnostics::Failure read_failure;
                std::optional<PlannedAsset> candidate;
                bool read_ok = stop.stop_requested() || impl->next_group(candidate, read_failure);
                using Group = std::shared_ptr<Impl::NextGroup>;
                std::optional<jobs::Task<Group>> preparation;
                if (read_ok && candidate) {
                    memory::SystemHeadroom available;
                    const auto &policy = executor->memory_budget()->policy();
                    if (memory::system_headroom(available) &&
                        std::min(available.physical, available.commit) >= policy.in_flight + policy.preparation) {
                        preparation.emplace(executor->launch(jobs::Lane::io,
                            "export.next-source",
                            [state = impl, value = std::move(*candidate), at = impl->planned_index + 1, stop, progress](
                                jobs::TaskContext &child) -> tasks::Result<Group> {
                            std::stop_source cancellation;
                            const auto cancel = [&] {
                                cancellation.request_stop();
                            };
                            std::stop_callback parent_cancel(stop, cancel);
                            std::stop_callback child_cancel(child.stop_token(), cancel);
                            auto group = std::make_shared<Impl::NextGroup>();
                            state->prepare_step(
                                value, group->inputs, at, group->step, cancellation.get_token(), progress);
                            return group;
                        }));
                        preparation->context().parent(context.id());
                    }
                }
                read_ok = read_ok && read(next, read_failure);
                if (preparation) {
                    auto prepared = co_await *preparation;
                    if (prepared && read_ok) {
                        impl->prefetched = std::move(prepared).value();
                    } else if (read_ok) {
                        read_failure = prepared.error();
                        read_ok = false;
                    }
                }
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
                if (impl->stopped && !stop.stop_requested() && next) {
                    PlannedAsset value;
                    if (auto *pending = std::get_if<PendingExport>(&*next)) {
                        value = pending->value;
                    } else {
                        // 已完成元数据分支也在实际消费前遵守停止策略。
                        auto &item = std::get<Item>(*next);
                        item.status = ItemStatus::skipped;
                        item.code = "not_attempted";
                        item.output.reset();
                        item.failure.reset();
                        item.diagnostics = {
                            localization::message("message.service.not_executed_due_to_stop_on_failure_policy")};
                    }
                    if (std::holds_alternative<PendingExport>(*next)) {
                        next->emplace<Item>(outcome(value,
                            ItemStatus::skipped,
                            {},
                            "not_attempted",
                            {localization::message("message.service.not_executed_due_to_stop_on_failure_policy")}));
                    }
                }
                current = std::move(next);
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
        std::optional<std::string> graph_digest;
        if (request.assembly &&
            !assembly_digest(*request.assembly, declared_bindings, graph_digest.emplace(), operation_failure)) {
            return false;
        }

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
        for (const auto &target : request.targets) {
            std::filesystem::path root;
            if (!resolve(target.output, root, operation_failure)) {
                return false;
            }
            if (root != target.output) {
                operation_failure =
                    invalid(qcodex::localization::message("message.service.output_path_changed_after_planning"));
                return false;
            }
        }
        // Even an already-cancelled plan validates metadata and reports every item.
        std::uint64_t count = 0;
        BindingDigests binding_digests;
        if (!lines(file, [&](const wire::FrozenRow &row, diagnostics::Failure &callback_failure) {
            if (row.assembly_sha256 != graph_digest || row.deliveries.size() != request.targets.size() ||
                row.input_index != count / request.targets.size()) {
                callback_failure = invalid("Invalid frozen delivery count or input order");
                return false;
            }
            for (std::size_t index = 0; index < row.deliveries.size(); ++index) {
                Planned value;
                if (!parse_item(row,
                        index,
                        plan.info().request.assembly ? plan.impl->assembly_bindings : declared_bindings,
                        binding_digests,
                        exporter_list,
                        registry,
                        value,
                        callback_failure)) {
                    return false;
                }
                if (!admits(request.installation, value.ref.identity)) {
                    callback_failure =
                        invalid(qcodex::localization::message("message.service.plan_asset_identity_mismatch"));
                    return false;
                }
                if (!protect(
                        request.installation, value.ref.source_path, request.targets[index].output, callback_failure)) {
                    return false;
                }

                ++count;
            }
            return true;
        }, operation_failure)) {
            return false;
        }

        if (count != info.total) {
            operation_failure =
                invalid(qcodex::localization::message("message.service.frozen_plan_item_count_mismatch"));
            return false;
        }
        for (const auto &target : request.targets) {
            const auto &root = target.output;
            if (bool validated_value; !file_system([&](std::error_code &error) {
                return fs::create_directories(root, error);
            }, validated_value, operation_failure)) {
                return false;
            }
            if (std::filesystem::path validated_path; !resolve(root, validated_path, operation_failure)) {
                return false;
            }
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
        state->parse = [this, frozen = plan.impl, binding_digests = std::move(binding_digests)](
                           const wire::FrozenRow &row,
                           std::size_t index,
                           PlannedAsset &callback_output,
                           diagnostics::Failure &callback_failure) mutable {
            return parse_item(row,
                index,
                frozen->info.request.assembly ? frozen->assembly_bindings : declared_bindings,
                binding_digests,
                exporter_list,
                registry,
                callback_output,
                callback_failure);
        };
        auto *run = state.get();
        state->prepare = [this, run](PlannedAsset value,
                             ExportInputs &inputs,
                             std::uint64_t index,
                             PreparedStep &callback_output,
                             diagnostics::Failure &callback_failure,
                             std::stop_token stop,
                             const ProgressSink &progress) {
            const auto &info = run->plan->info;
            const auto &request = info.request;
            const auto &destination = request.targets[value.target_index];
            const auto &root = destination.output;
            TaskSettings settings{destination.existing, request.stop_on_failure, destination.live};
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
            ExecuteRequest target_request;
            target_request.output = root;
            target_request.stem = value.output_name;
            target_request.settings = settings;
            target_request.individual_directory = destination.individual_directories;
            OutputTarget selected_target;
            if (!select_target(target_request, descriptor, selected_target, callback_failure)) {
                return false;
            }
            // 最终改名在编码持有输出锁时决定；预检不把临时可用的后缀冻结成新基名。
            auto stem = value.output_name;
            auto parent = root;
            if (destination.individual_directories) {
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
                settings,
                destination.individual_directories,
                selected.configuration,
                progress,
                index,
                info.total};
            std::unique_ptr<PreparedExport> prepared;
            if (!instance->prepare({data, execution, inputs, request.assembly}, prepared, callback_failure, stop)) {
                return false;
            }
            callback_output.emplace<PendingExport>(PendingExport{std::move(value), std::move(prepared)});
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

            for (std::size_t index = 0; index < row.deliveries.size() && result.size() < 100; ++index) {
                Planned read_1;
                if (!parse_item(row,
                        index,
                        plan.info().request.assembly ? plan.impl->assembly_bindings : declared_bindings,
                        binding_digests,
                        exporter_list,
                        registry,
                        read_1,
                        callback_failure)) {
                    return false;
                }
                result.push_back(std::move(read_1));
            }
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
            record.input_index = value.input_index;
            record.target_index = value.target_index;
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
            record.input_count = value.input_count;
            for (const auto &target : value.request.targets) {
                if (!target_record(target, record.targets.emplace_back(), failure)) {
                    return false;
                }
            }
            // v1 单目标消费者继续读取原有顶层字段。
            if (!record.targets.empty()) {
                const auto &first = record.targets.front();
                record.output = first.output;
                record.filename = first.filename;
                record.individual_directories = first.individual_directories;
                record.settings.existing = first.existing;
                record.selections = first.selections;
            }
            record.settings.stop_on_failure = value.request.stop_on_failure;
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
        record.package_builds = value.package_builds;
        record.package_hits = value.package_hits;
        record.opened_groups = value.opened_groups;
        record.reused_groups = value.reused_groups;
        record.source_reads = value.source_reads;
        record.source_reuses = value.source_reuses;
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
