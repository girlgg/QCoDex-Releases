#include <qcodex/assets/log.hpp>
#include <qcodex/composition/index.hpp>
#include <qcodex/catalog/service.hpp>
#include <qcodex/database/database.hpp>
#include <qcodex/assets/source_service.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/measurement/scope.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <charconv>
#include <map>
#include <set>
#include <format>
#include <array>
#include <qcodex/crypto/sha256.hpp>
#include <chrono>
#include <mutex>

namespace qcodex::composition {
    namespace {
        bool identity(std::string_view text, std::vector<std::uint8_t> &output, diagnostics::Failure &failure) {
            if (text.size() != 64) {
                failure = {"invalid_asset_id", "Definition reference has no complete identity"};
                return false;
            }
            for (std::size_t at = 0; at < text.size(); at += 2) {
                unsigned value;
                const auto parsed = std::from_chars(text.data() + at, text.data() + at + 2, value, 16);
                if (parsed.ec != std::errc{} || parsed.ptr != text.data() + at + 2) {
                    failure = {"invalid_asset_id", "Definition reference identity is malformed"};
                    return false;
                }
                output.push_back(static_cast<std::uint8_t>(value));
            }
            return true;
        }
        bool stored_asset(database::Database &database,
            const asset::AssetRef &ref,
            database::Asset &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            std::vector<std::uint8_t> key;
            return identity(ref.asset_id, key, failure) && database.assets().asset(key, output, failure, 0, stop);
        }
        /** @brief 只投影定义的稳定节点、原始槽和选择；显示名称由名称视图解析，不参与节点身份。 */
        struct Graph {
            database::Database &database;
            /// @brief 当前来源批次已定位的目录事实；发布仍核验目录修订和每个目标 locator。
            std::map<std::string, database::Asset> &assets;
            database::ReferenceGraph value;
            std::map<std::string, std::size_t> nodes;
            std::stop_token stop;
            diagnostics::Failure &failure;
            /// @brief 首个实际绑定缺口用于本次报告，不参与节点身份。
            std::optional<localization::Text> unavailable_reason;
            bool node(std::string key, std::string kind, const std::optional<asset::AssetRef> &asset = {}) {
                if (nodes.contains(key)) {
                    return true;
                }
                database::ReferenceNode node;
                node.key = std::move(key);
                node.kind = std::move(kind);
                if (asset) {
                    auto found = assets.find(asset->asset_id);
                    if (found == assets.end()) {
                        database::Asset stored;
                        if (!stored_asset(database, *asset, stored, failure, stop)) {
                            return false;
                        }
                        found = assets.emplace(asset->asset_id, std::move(stored)).first;
                    }
                    node.asset = found->second.id;
                    node.expected_locator = found->second.locator;
                }
                nodes.emplace(node.key, value.nodes.size());
                value.nodes.push_back(std::move(node));
                return true;
            }
            bool asset_node(const std::string &key) {
                if (nodes.contains(key)) {
                    return true;
                }
                auto found = assets.find(key);
                if (found == assets.end()) {
                    std::vector<std::uint8_t> identity_bytes;
                    database::Asset stored;
                    if (!identity(key, identity_bytes, failure) ||
                        !database.assets().asset(identity_bytes, stored, failure, 0, stop)) {
                        return false;
                    }
                    found = assets.emplace(key, std::move(stored)).first;
                }
                nodes.emplace(key, value.nodes.size());
                value.nodes.push_back({key, found->second.id, {}, "asset_reference", found->second.locator});
                return true;
            }
            void edge(std::string from, std::string to, std::string field, std::string kind) {
                value.edges.push_back({std::move(from), std::move(to), std::move(field), std::move(kind)});
            }
        };
        const char *slot(CharacterSlot slot) {
            switch (slot) {
            case CharacterSlot::head:
                return "head";
            case CharacterSlot::head_frontend:
                return "head_frontend";
            case CharacterSlot::body:
                return "body";
            case CharacterSlot::body_frontend:
                return "body_frontend";
            case CharacterSlot::viewhands:
                return "viewhands";
            case CharacterSlot::viewlegs:
                return "viewlegs";
            case CharacterSlot::auxiliary:
                return "auxiliary";
            }
            return "unknown";
        }
        const char *status(ComponentStatus status) {
            switch (status) {
            case ComponentStatus::resolved:
                return "resolved";
            case ComponentStatus::unresolved:
                return "unresolved";
            case ComponentStatus::missing_definition:
                return "missing_definition";
            case ComponentStatus::unsupported:
                return "unsupported";
            case ComponentStatus::missing_cdn:
                return "missing_cdn";
            }
            return "unknown";
        }
        bool character_graph(Graph &graph, const Characters &source, const std::string &root) {
            for (const auto &character : source.characters) {
                const auto key = root + "/character/" + character.identity;
                if (!graph.node(key, "character", character.asset)) {
                    return false;
                }
                graph.edge(root, key, "characters", "definition");
                for (const auto &skin : character.skins) {
                    const auto skin_key = key + "/skin/" + skin.identity;
                    if (!graph.node(skin_key, "character_skin")) {
                        return false;
                    }
                    graph.edge(key, skin_key, "skins", skin.default_for_gender ? "default" : "choice");
                    if (character.default_skin && *character.default_skin == skin.identity) {
                        graph.edge(key, skin_key, "default_skin", "default");
                    }
                    for (std::size_t index = 0; index < skin.components.size(); ++index) {
                        const auto &component = skin.components[index];
                        const auto component_key = skin_key + "/" + slot(component.slot) + "/" + std::to_string(index);
                        if (!graph.node(component_key, "character_component", component.asset)) {
                            return false;
                        }
                        graph.edge(skin_key, component_key, slot(component.slot), status(component.status));
                        if (component.diagnostic && !graph.unavailable_reason) {
                            graph.unavailable_reason = component.diagnostic->message;
                        }
                    }
                }
            }
            return true;
        }
        bool appearance_graph(Graph &graph,
            const std::string &root,
            const WeaponAppearance &appearance,
            std::string_view role,
            std::size_t ordinal) {
            const auto key =
                root + "/" + std::string(role) + "/" + std::to_string(ordinal) + "/" + appearance.selection;
            if (!graph.node(key, "weapon_appearance")) {
                return false;
            }
            graph.edge(root, key, std::string(role), role == "default" ? "default" : "choice");
            for (std::size_t index = 0; index < appearance.parts.size(); ++index) {
                const auto &part = appearance.parts[index];
                const auto part_key = key + "/part/" + std::to_string(index) + "/" + part.reference;
                if (!graph.node(part_key, "weapon_component", part.asset)) {
                    return false;
                }
                graph.edge(key,
                    part_key,
                    part.slot == WeaponPartSlot::weapon_right ? "weapon_right" : "attachment",
                    status(part.status));
            }
            return true;
        }
        bool unavailable(const diagnostics::Failure &failure) {
            return asset::isolatable_content_error(failure.code) || failure.code.starts_with("unsupported_") ||
                failure.code == "semantic_unknown" || failure.code == "missing_definition" ||
                failure.code == "input_missing" || failure.code == "missing_cdn";
        }
        bool weapon_graph(Graph &graph, const WeaponDefinition &definition, const asset::AssetRef &ref) {
            const auto &source = definition.source;
            const auto &root = ref.asset_id;
            const auto key = root + "/weapon/" + root;
            if (!graph.node(key, "weapon", ref)) {
                return false;
            }
            graph.edge(root, key, "weapons", "definition");
            if (definition.defaults_failure) {
                if (!unavailable(*definition.defaults_failure)) {
                    graph.failure = *definition.defaults_failure;
                    return false;
                }
                graph.unavailable_reason = definition.defaults_failure->message;
            } else if (definition.defaults) {
                const auto &configuration = *definition.defaults;
                for (const auto &slot : configuration.attachment_slots) {
                    const auto slot_key = key + "/slot/" + slot.id;
                    if (!graph.node(slot_key, "weapon_slot")) {
                        return false;
                    }
                    graph.edge(key, slot_key, "attachment_slots", "slot");
                    if (slot.unavailable && !graph.unavailable_reason) {
                        graph.unavailable_reason = slot.unavailable;
                    }
                    for (const auto &option : slot.options) {
                        const auto option_key = slot_key + "/option/" + option.id;
                        if (!graph.node(option_key, "weapon_option")) {
                            return false;
                        }
                        graph.edge(slot_key, option_key, "options", option.unavailable ? "unavailable" : "choice");
                        if (slot.selected == option.id) {
                            graph.edge(slot_key, option_key, "selected", "default");
                        }
                        if (option.unavailable && !graph.unavailable_reason) {
                            graph.unavailable_reason = option.unavailable;
                        }
                        for (std::size_t model = 0; model < option.model_asset_ids.size(); ++model) {
                            const auto &model_key = option.model_asset_ids[model];
                            if (!graph.asset_node(model_key)) {
                                return false;
                            }
                            graph.edge(option_key, model_key, std::to_string(model), "model");
                        }
                    }
                }
            }
            for (const auto &weapon : source.weapons) {
                if (!weapon.diagnostics.empty() && !graph.unavailable_reason) {
                    graph.unavailable_reason = weapon.diagnostics.front().message;
                }
                if (weapon.default_appearance &&
                    !appearance_graph(graph, key, *weapon.default_appearance, "default", 0)) {
                    return false;
                }
                for (std::size_t n = 0; n < weapon.default_variants.size(); ++n) {
                    if (!appearance_graph(graph, key, weapon.default_variants[n], "default_variant", n)) {
                        return false;
                    }
                }
                for (std::size_t n = 0; n < weapon.blueprints.size(); ++n) {
                    if (!appearance_graph(graph, key, weapon.blueprints[n], "blueprint", n)) {
                        return false;
                    }
                }
            }
            return true;
        }
    }
    IndexService::IndexService(database::Database &database,
        const catalog::Service &catalog,
        const assets::SourceService &sources,
        const ICharacters &characters,
        const IWeapons &weapons,
        const IDefinitions &definitions)
        : database(database), catalog(catalog), sources(sources), characters(characters), weapons(weapons),
          definitions(definitions) {}
    struct IndexService::Plan {
        std::vector<std::vector<catalog::CatalogEntry>> batches;
        /// @brief 规划视图内具备名称能力的唯一资产身份；工作阶段不扩大该集合。
        std::set<std::string> name_targets;
        bool browser = false;
        std::set<std::string> browser_targets;
        asset::DisplayNameCounts counts;
        std::string catalog_revision;
        database::DefinitionInputs read_inputs;
    };
    bool IndexService::plan(const source::SourceContext &context,
        const catalog::SourceSelection &selection,
        bool include_definitions,
        Plan &plan,
        diagnostics::Failure &failure,
        std::stop_token stop) const {
        const auto character_types = characters.root_types(context), weapon_types = weapons.root_types(context);
        std::vector<std::string> map_types, types = character_types;
        for (const auto &type : weapon_types) {
            if (std::ranges::find(types, type) == types.end()) {
                types.push_back(type);
            }
        }
        const auto root_types = types;
        for (const auto &format : context.formats()) {
            const auto metadata = sources.metadata(format);
            if (!metadata) {
                continue;
            }
            for (const auto &domain : metadata->domains) {
                if (domain.id == "map") {
                    for (const auto &type : domain.type_ids) {
                        map_types.push_back(type);
                        if (std::ranges::find(types, type) == types.end()) {
                            types.push_back(type);
                        }
                    }
                }
            }
        }
        if (types.empty()) {
            return true;
        }
        catalog::ReadSession view;
        if (!catalog.read_session(context, view, failure, stop)) {
            return false;
        }
        if ((include_definitions || plan.browser) &&
            !view.native_definition_revision(plan.catalog_revision, plan.read_inputs, failure)) {
            return false;
        }
        // 先核对小型持久成功标记；只有失效来源才物化名称目标和来源准备计划。
        // 名称正文与词库显示视图仍由 ReadSession 按当前词库读取，不冻结旧的显示结果。
        auto pending = selection;
        if (!include_definitions) {
            if (!catalog.pending_display_name_sources(context,
                    types,
                    plan.browser ? std::span<const std::string>(root_types) : std::span<const std::string>{},
                    plan.browser_targets,
                    selection,
                    pending.paths,
                    failure,
                    stop)) {
                return false;
            }
            pending.scope = pending.paths.empty() ? catalog::SourceScope::none : catalog::SourceScope::selected;
        }
        catalog::CatalogQuery query;
        query.type_ids = types;
        query.limit = 1000;
        if (pending.scope == catalog::SourceScope::none ||
            (pending.scope == catalog::SourceScope::selected && pending.paths.empty())) {
            return true;
        }
        if (pending.scope == catalog::SourceScope::selected) {
            query.source_paths = pending.paths;
        }
        auto &batches = plan.batches;
        std::map<std::pair<std::string, std::optional<std::string>>, std::size_t> source_batches;
        do {
            catalog::CatalogPage page;
            if (!view.query(page, failure, query)) {
                return false;
            }
            for (auto &entry : page.entries) {
                const auto &ref = entry.ref;
                const bool assembly = std::ranges::find(character_types, ref.type_id) != character_types.end() ||
                    std::ranges::find(weapon_types, ref.type_id) != weapon_types.end();
                const source::SourceContext *member;
                bool supported;
                if (!sources.context(context, ref, member, failure, stop) ||
                    !catalog.display_names_available(*member, assembly ? "assembly" : "map", supported, failure)) {
                    return false;
                }
                // 来源筛选只缩小查询范围。先按冻结页逐资产排除已结算项，再按来源合批。
                const bool needs_name = supported && !entry.display_names_current;
                if (!include_definitions && !needs_name && !plan.browser_targets.contains(ref.asset_id)) {
                    continue;
                }
                // 皮肤与蓝图名称随根投影保存，仅重建读取修订或依赖失效的根。
                if (needs_name && assembly && plan.browser) {
                    plan.browser_targets.insert(ref.asset_id);
                }
                if (needs_name && plan.name_targets.insert(ref.asset_id).second) {
                    ++(assembly ? plan.counts.assembly_total : plan.counts.map_total);
                }
                const auto [batch, inserted] =
                    source_batches.try_emplace(std::pair(ref.source_id, ref.object_key), batches.size());
                if (inserted) {
                    batches.emplace_back();
                }
                batches[batch->second].push_back(std::move(entry));
            }
            query.cursor = page.next_cursor;
        } while (query.cursor);
        return true;
    }
    /** @brief 一个来源的未完成工作；暂停准入时保留原生状态、冻结视图和已提交边界。 */
    struct IndexService::PreparedSource {
        std::unique_ptr<IDefinitionReader> reader;
        std::vector<asset::AssetRef> browser_roots;
        std::vector<std::shared_ptr<const asset::ISourceLease>> input_leases;
        std::string read_revision;
        std::map<std::string, database::Asset> assets;
        std::array<std::vector<asset::DisplayNameTarget>, 2> name_batches;
        std::vector<database::ReferencePublication> graphs;
        IndexReport report;
        std::size_t next_name_batch = 0, next_root = 0;
        /// @brief 本来源已报告的组装和地图读取数。相同目标因名称视图更新而重试时不重复计数。
        std::array<std::uint64_t, 2> reported_names{};
        std::uint64_t settled_maps = 0;
        std::uint64_t prepared_count = 0;
        bool opened = false, graphs_published = false;
    };
    namespace {
        /** @brief 只累计实际执行段；等待其他来源释放预算不计入工作时间。 */
        struct WorkTimer {
            IndexReport &report;
            const IDefinitionReader *reader;
            bool definitions;
            std::chrono::steady_clock::time_point started = std::chrono::steady_clock::now();
            double preparation_before = reader ? reader->preparation_ms() : 0;
            std::optional<double> preparation_after;
            void detach_reader() {
                if (reader) {
                    preparation_after = reader->preparation_ms();
                    reader = nullptr;
                }
            }
            ~WorkTimer() {
                const auto preparation =
                    (reader ? reader->preparation_ms() : preparation_after.value_or(preparation_before)) -
                    preparation_before;
                if (reader || preparation_after) {
                    report.source_prepare_ms = report.source_prepare_ms.value_or(0) + preparation;
                }
                const auto elapsed =
                    std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count() -
                    preparation;
                (definitions ? report.definitions_ms : report.names_ms) += elapsed;
            }
        };
    }
    bool IndexService::prepare_source(const source::SourceContext &context,
        const Plan &plan,
        std::span<const catalog::CatalogEntry> batch,
        bool include_definitions,
        PreparedSource &prepared,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const RosterProgressSink &progress) const {
        auto &report = prepared.report;
        auto &reader = prepared.reader;
        const auto character_types = characters.root_types(context), weapon_types = weapons.root_types(context);
        if (!prepared.opened) {
            std::vector<asset::AssetRef> targets;
            for (const auto &entry : batch) {
                if (std::ranges::find(character_types, entry.ref.type_id) != character_types.end() ||
                    std::ranges::find(weapon_types, entry.ref.type_id) != weapon_types.end()) {
                    targets.push_back(entry.ref);
                    if (plan.browser_targets.contains(entry.ref.asset_id)) {
                        prepared.browser_roots.push_back(entry.ref);
                    }
                }
            }
            prepared.read_revision = plan.catalog_revision;
            if ((include_definitions || !prepared.browser_roots.empty()) && !targets.empty()) {
                const auto opened = std::chrono::steady_clock::now();
                if (!definitions.open(context, targets, reader, failure, stop)) {
                    return false;
                }
                report.source_prepare_ms = report.source_prepare_ms.value_or(0) +
                    std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - opened).count();
                const auto source_revision = plan.catalog_revision + ":" + std::string(reader->input_revision());
                if (!crypto::sha256(std::as_bytes(std::span(source_revision)), prepared.read_revision, failure, stop)) {
                    return false;
                }
            }
            // 同一页的名称目标共用提供方 reader，复用同来源的原生前缀和本地化输入。
            auto &name_batches = prepared.name_batches;
            for (const auto &entry : batch) {
                const auto &ref = entry.ref;
                const bool assembly = std::ranges::find(character_types, ref.type_id) != character_types.end() ||
                    std::ranges::find(weapon_types, ref.type_id) != weapon_types.end();
                if (plan.name_targets.contains(ref.asset_id)) {
                    name_batches[assembly ? 0 : 1].push_back({ref});
                }
            }
            prepared.opened = true;
        }
        WorkTimer timer{report, reader.get(), false};
        for (; prepared.next_name_batch < prepared.name_batches.size(); ++prepared.next_name_batch) {
            auto &name_targets = prepared.name_batches[prepared.next_name_batch];
            if (!name_targets.empty()) {
                catalog::DisplayNameRefresh names;
                const auto name_progress = [progress](const catalog::CatalogProgress &value) {
                    if (progress) {
                        progress({value.phase, value.current, value.completed, value.total});
                    }
                };
                const auto name_reader = prepared.next_name_batch == 0 ? reader.get() : nullptr;
                const bool refreshed = catalog.refresh_display_names(
                    context, name_targets, names, failure, stop, true, name_progress, false, name_reader);
                if (!refreshed) {
                    report.names_ready = false;
                    if (failure.kind == diagnostics::FailureKind::cancelled) {
                        report.cancelled = true;
                        return false;
                    }
                    assets::log_asset_failure(diagnostics::Severity::warning,
                        "Composition.Names",
                        failure,
                        name_targets.front().asset,
                        "display-name batch read");
                    report.failures.push_back({name_targets.front().asset.source_path, failure});
                    ++report.names_source_failures;
                    names.failed = name_targets.size() - names.read - names.reused;
                } else if (names.failed) {
                    report.names_ready = false;
                    report.failures.push_back(
                        {name_targets.front().asset.source_path, {"unsupported_names", names.error}});
                }
                if (prepared.next_name_batch == 1) {
                    prepared.settled_maps += names.read + names.reused + names.failed;
                }
                report.names_read += names.read;
                report.names_reused += names.reused;
                report.names_failed += names.failed;
            }
        }
        return true;
    }
    std::uint64_t IndexService::source_cost(const std::filesystem::path &path, bool browser) const {
        const auto &policy = catalog.memory_budget()->policy();
        std::error_code error;
        const auto size = std::filesystem::file_size(path, error);
        // 小来源也需为原生图和快照留出工作区。大包按压缩体积的四倍占用并发额度。
        const auto minimum = browser ? std::max(policy.preparation, policy.in_flight / 4) : policy.preparation;
        return std::min(
            policy.in_flight, std::max(minimum, error ? minimum : std::min(size, policy.in_flight / 4) * 4));
    }
    bool IndexService::index_source(const source::SourceContext &context,
        const Plan &plan,
        std::span<const catalog::CatalogEntry> batch,
        bool include_definitions,
        PreparedSource &prepared,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const RosterProgressSink &progress) const {
        QCODEX_MEASURE_SCOPE(Composition::IndexDefinitions);
        auto &report = prepared.report;
        if (!include_definitions) {
            report.ready = !report.failed;
            return true;
        }
        auto &reader = prepared.reader;
        auto &publications = prepared.graphs;
        auto &prepared_count = prepared.prepared_count;
        auto &asset_facts = prepared.assets;
        const auto &read_revision = prepared.read_revision;
        const auto &read_inputs = plan.read_inputs;
        const auto character_types = characters.root_types(context), weapon_types = weapons.root_types(context);
        WorkTimer timer{report, reader.get(), true};
        for (; prepared.next_root < batch.size(); ++prepared.next_root) {
            const auto &entry = batch[prepared.next_root];
            const auto &ref = entry.ref;
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                report.cancelled = true;
                return false;
            }
            report.requested = prepared.next_root + 1;
            const bool is_character = std::ranges::find(character_types, ref.type_id) != character_types.end();
            const bool is_weapon = std::ranges::find(weapon_types, ref.type_id) != weapon_types.end();
            const std::string part = is_character ? "composition.character-definitions/2"
                : is_weapon                       ? "composition.weapon-definitions/2"
                                                  : "map.definition-relations/2";
            database::Asset root;
            if (!stored_asset(database, ref, root, failure, stop)) {
                return false;
            }
            database::ReferenceReadiness ready;
            if (!database.references().readiness(root.id, part, read_revision, ready, failure, stop)) {
                return false;
            }
            if (ready.current) {
                ++report.reused;
                if (!ready.limitation_code.empty()) {
                    ++report.unavailable;
                    report.failures.push_back({ref.source_path, {ready.limitation_code, ready.limitation_message}});
                }
                continue;
            }
            if (progress) {
                progress({"definitions",
                    ref.native_key.value_or(ref.type_id),
                    report.processed + report.reused,
                    report.requested});
            }
            Graph graph{database, asset_facts, {0, root.id, part, "definitions"}, {}, stop, failure};
            if (!graph.node(ref.asset_id, "root", ref)) {
                return false;
            }
            Characters character_source;
            WeaponDefinition weapon_definition;
            asset::SourceRecord map_source;
            const auto prepare = [&] {
                QCODEX_MEASURE_SCOPE(Composition::ReadDefinition);
                if (is_character) {
                    if (!reader->character(ref, character_source, failure, stop, progress) ||
                        !character_graph(graph, character_source, ref.asset_id)) {
                        return false;
                    }
                } else if (is_weapon) {
                    if (!reader->weapon(ref, weapon_definition, failure, stop, progress) ||
                        !weapon_graph(graph, weapon_definition, ref)) {
                        return false;
                    }
                } else {
                    if (!catalog.record(context, ref, map_source, failure, stop)) {
                        return false;
                    }
                    if (map_source.lease &&
                        std::ranges::find(prepared.input_leases, map_source.lease) == prepared.input_leases.end()) {
                        prepared.input_leases.push_back(map_source.lease);
                    }
                    std::optional<asset::DataDiagnostic> diagnostic;
                    if (!catalog.publish_references(context, ref, map_source, diagnostic, failure, stop)) {
                        return false;
                    }
                    if (diagnostic) {
                        failure = {diagnostic->code, diagnostic->message};
                        return false;
                    }
                    for (const auto &dependency : map_source.dependencies) {
                        if (!graph.node(dependency.asset_id, "map_asset", dependency)) {
                            return false;
                        }
                        graph.edge(ref.asset_id, dependency.asset_id, "dependencies", "asset");
                    }
                }
                return true;
            };
            failure = {};
            if (!prepare()) {
                if (failure.kind == diagnostics::FailureKind::cancelled) {
                    report.cancelled = true;
                    return false;
                }
                // 只缓存已核验来源上的内容限制；取消、IO 和来源变化仍须重试。
                if (reader &&
                    (failure.code.starts_with("unsupported_") || asset::isolatable_content_error(failure.code))) {
                    const auto limitation = failure;
                    database::ReferenceGraph blocked;
                    blocked.root = root.id;
                    blocked.part = part;
                    blocked.coverage = "unavailable";
                    blocked.read_revision = read_revision;
                    blocked.expected_inputs = read_inputs;
                    blocked.limitation_code = limitation.code;
                    blocked.limitation_message = localization::render(limitation.message);
                    publications.push_back({std::move(blocked), root.locator});
                    ++prepared_count;
                    failure = limitation;
                }
                assets::log_asset_failure(
                    diagnostics::Severity::warning, "Composition.Definitions", failure, ref, part);
                report.failures.push_back({ref.source_path, failure});
                if (unavailable(failure)) {
                    ++report.unavailable;
                } else {
                    ++report.failed;
                }
                continue;
            }
            if (!graph.unavailable_reason && is_character && !character_source.blocked.empty()) {
                graph.unavailable_reason = character_source.blocked.front().reason;
            }
            if (!graph.unavailable_reason && is_weapon && !weapon_definition.source.blocked.empty()) {
                graph.unavailable_reason = weapon_definition.source.blocked.front().reason;
            }
            if (graph.unavailable_reason) {
                graph.value.coverage = "partial_definitions";
                ++report.unavailable;
                if (graph.unavailable_reason) {
                    diagnostics::Failure limitation{"definition_unavailable", *graph.unavailable_reason};
                    assets::log_asset_failure(
                        diagnostics::Severity::warning, "Composition.Definitions", limitation, ref, part);
                    report.failures.push_back({ref.source_path, limitation});
                }
            }
            graph.value.read_revision = read_revision;
            graph.value.expected_inputs = read_inputs;
            if (graph.unavailable_reason) {
                graph.value.limitation_code = "definition_unavailable";
                graph.value.limitation_message = localization::render(*graph.unavailable_reason);
            }
            publications.push_back({std::move(graph.value), root.locator});
            ++prepared_count;
        }
        if (reader) {
            prepared.input_leases.push_back(reader->input_lease());
            timer.detach_reader();
            reader.reset();
        }
        const auto publish_started = std::chrono::steady_clock::now();
        const auto verification_before_publish = report.verify_ms;
        if (!prepared.graphs_published) {
            const auto verify_started = std::chrono::steady_clock::now();
            for (const auto &lease : prepared.input_leases) {
                if (!lease->verify(failure)) {
                    return false;
                }
            }
            report.verify_ms +=
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - verify_started).count();
            if (!database.references().replace_graphs(publications, failure, stop)) {
                return false;
            }
            report.processed += prepared_count;
            prepared.graphs_published = true;
        }
        report.publish_ms +=
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - publish_started).count() -
            (report.verify_ms - verification_before_publish);
        QCODEX_MEASURE_COUNT(Composition::IndexedDefinitions, report.processed);
        report.ready = !report.failed;
        return true;
    }

    IndexReport IndexService::index(source::SourceContext context,
        catalog::SourceSelection selection,
        bool include_definitions,
        const IndexExecution &execution,
        std::stop_token stop) const {
        Plan inputs;
        inputs.browser = execution.prepare_browser && !include_definitions;
        IndexReport total;
        diagnostics::Failure failure;
        QCODEX_MEASURE_SCOPE(Composition::NamePipeline);
        if (!include_definitions && execution.progress) {
            execution.progress({"display_names_targets", {}, 0, std::nullopt});
        }
        if (!plan(context, selection, include_definitions, inputs, failure, stop)) {
            total.failure = failure;
            total.cancelled = failure.kind == diagnostics::FailureKind::cancelled;
            total.names_ready = false;
            return total;
        }
        if (inputs.batches.empty()) {
            if (stop.stop_requested()) {
                total.cancelled = true;
                total.failure = diagnostics::cancellation_failure();
            } else {
                total.ready = true;
            }
            return total;
        }
        std::size_t next = 0;
        total.names_requested = inputs.name_targets.size();
        std::uint64_t definitions_requested = 0;
        for (const auto &batch : inputs.batches) {
            definitions_requested += batch.size();
        }
        // 名称与定义共用来源准备；定义请求以根目标为主单位，名称子步骤仅提供详情。
        const std::string phase = include_definitions ? "definitions" : "business_names";
        const auto requested = include_definitions ? definitions_requested : total.names_requested;
        std::mutex progress_mutex;
        std::uint64_t settled = 0;
        std::uint64_t browser_done = 0;
        auto counts = include_definitions ? std::nullopt : std::optional{inputs.counts};
        // 只在持有 progress_mutex 时更新全局快照，按来源和名称域分别累计实际增量。
        const auto advance_names = [&](PreparedSource &source, std::size_t domain, std::uint64_t read) {
            auto &previous = source.reported_names[domain];
            if (read > previous) {
                (domain == 0 ? counts->assembly : counts->maps) += read - previous;
                previous = read;
            }
        };
        if (execution.progress) {
            execution.progress({phase, {}, 0, requested, counts});
        }
        const auto merge = [&](const IndexReport &report) {
            total.requested += report.requested;
            total.processed += report.processed;
            total.reused += report.reused;
            total.unavailable += report.unavailable;
            total.failed += report.failed;
            total.names_read += report.names_read;
            total.names_reused += report.names_reused;
            total.names_failed += report.names_failed;
            total.names_source_failures += report.names_source_failures;
            total.names_ms += report.names_ms;
            total.definitions_ms += report.definitions_ms;
            total.publish_ms += report.publish_ms;
            total.verify_ms += report.verify_ms;
            ++total.source_batches;
            if (report.source_prepare_ms) {
                total.source_prepare_ms = total.source_prepare_ms.value_or(0) + *report.source_prepare_ms;
            }
            total.names_ready &= report.names_ready;
            total.cancelled |= report.cancelled;
            total.failures.insert(total.failures.end(), report.failures.begin(), report.failures.end());
        };
        const auto &policy = catalog.memory_budget()->policy();
        SourcePreparations batches;
        batches.byte_limit = policy.in_flight;
        if (!inputs.browser_targets.empty()) {
            std::ranges::stable_sort(inputs.batches, std::greater{}, [](const auto &batch) {
                return batch.size();
            });
        }
        std::vector<std::uint64_t> costs;
        costs.reserve(inputs.batches.size());
        for (const auto &batch : inputs.batches) {
            costs.push_back(source_cost(batch.front().ref.source_path, !inputs.browser_targets.empty()));
        }
        batches.safe_point = execution.safe_point;
        batches.next = [&](std::uint64_t available, SourcePreparation &work) {
            if (!failure.code.empty() || stop.stop_requested() || next == inputs.batches.size()) {
                return PreparationNext::done;
            }
            const auto cost = costs[next];
            if (cost > available) {
                return PreparationNext::blocked;
            }
            const auto batch = next++;
            auto source = std::make_shared<PreparedSource>();
            auto issue = std::make_shared<diagnostics::Failure>();
            work.bytes = cost;
            work.prepare = [&, source, batch, issue](std::stop_token cancel) {
                const auto detail_progress = [&](const RosterProgress &value) {
                    if (!execution.progress) {
                        return;
                    }
                    const std::lock_guard lock(progress_mutex);
                    if (counts && source->next_name_batch < source->name_batches.size()) {
                        advance_names(*source, source->next_name_batch, value.completed);
                        settled = counts->assembly + counts->maps;
                    }
                    execution.progress(
                        {phase, value.phase + " · " + localization::render(value.message), settled, requested, counts});
                };
                if (!prepare_source(context,
                        inputs,
                        inputs.batches[batch],
                        include_definitions,
                        *source,
                        *issue,
                        cancel,
                        detail_progress)) {
                    return;
                }
                *issue = {};
                if (!source->browser_roots.empty()) {
                    const auto browser_progress = [&](const RosterProgress &value) {
                        if (execution.progress) {
                            const std::lock_guard lock(progress_mutex);
                            browser_done += value.completed;
                            execution.progress(
                                {"assembly_rosters", value.message, browser_done, inputs.browser_targets.size()});
                        }
                    };
                    if (!publish_browser(context,
                            inputs.read_inputs,
                            *source->reader,
                            source->browser_roots,
                            browser_progress,
                            *issue,
                            cancel)) {
                        return;
                    }
                }
                if (index_source(context,
                        inputs,
                        inputs.batches[batch],
                        include_definitions,
                        *source,
                        *issue,
                        cancel,
                        detail_progress)) {
                    *issue = {};
                }
            };
            work.complete =
                [&, source, issue, anchor = inputs.batches[batch].front().ref, targets = inputs.batches[batch].size()](
                    const std::optional<diagnostics::Failure> &dispatch_failure, bool) {
                if (dispatch_failure && issue->code.empty()) {
                    *issue = *dispatch_failure;
                }
                if (!issue->code.empty()) {
                    assets::log_asset_failure(diagnostics::Severity::error,
                        "Composition.Source",
                        *issue,
                        anchor,
                        std::format("definition source batch targets={} anchor", targets));
                }
                if (!issue->code.empty() && failure.code.empty()) {
                    failure = *issue;
                }
                merge(source->report);
                const std::lock_guard lock(progress_mutex);
                if (execution.progress) {
                    if (counts) {
                        const auto &report = source->report;
                        const auto done = report.names_read + report.names_reused + report.names_failed;
                        advance_names(*source, 0, done - source->settled_maps);
                        advance_names(*source, 1, source->settled_maps);
                        settled = counts->assembly + counts->maps;
                    } else {
                        settled = total.processed + total.reused;
                    }
                    execution.progress({phase, {}, settled, requested, counts});
                }
            };
            return PreparationNext::ready;
        };
        if (execution.prepare_sources) {
            diagnostics::Failure execution_failure;
            if (!execution.prepare_sources(batches, execution_failure, stop) && failure.code.empty()) {
                failure = std::move(execution_failure);
            }
        } else {
            for (;;) {
                if (stop.stop_requested() || (execution.safe_point && !execution.safe_point())) {
                    failure = diagnostics::cancellation_failure();
                    break;
                }
                SourcePreparation work;
                const auto state = batches.next(batches.byte_limit, work);
                if (state == PreparationNext::done) {
                    break;
                }
                if (state == PreparationNext::blocked) {
                    failure = {"batch_stalled", "Definition source preparation cannot make progress"};
                    break;
                }
                work.prepare(stop);
                work.complete({}, false);
            }
        }
        if (stop.stop_requested() && failure.code.empty()) {
            failure = diagnostics::cancellation_failure();
        }
        if (!failure.code.empty()) {
            total.cancelled |= failure.kind == diagnostics::FailureKind::cancelled;
            total.failure = failure;
            total.names_ready &= total.names_read + total.names_reused == total.names_requested;
        }
        if (include_definitions) {
            total.requested = definitions_requested;
        }
        total.ready = !total.failed && !total.failure && !total.cancelled;
        return total;
    }
}
