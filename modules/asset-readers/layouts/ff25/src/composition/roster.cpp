#include <qcodex/composition/roster_cache.hpp>
#include "../parallel_read.hpp"
#include "../read_builds.hpp"
#include <qcodex/database/records.hpp>
#include <qcodex/localization/message.hpp>
#include "characters.hpp"
#include <qcodex/sources/resource_service.hpp>
#include "definition_source.hpp"
#include "display_names.hpp"
#include "../catalog/occurrence.hpp"
#include "../catalog/localization.hpp"
#include "../formats/ff25.hpp"
#include "../native/material_packet.hpp"
#include <qcodex/asset_readers/ff25/composition.hpp>
#include <qcodex/catalog/service.hpp>
#include <format>
#include <map>
#include <mutex>
#include <random>
#include <qcodex/io/path.hpp>

namespace qcodex::asset_readers::ff25 {
    namespace {
        /** @brief 只聚合当前安装明确登记的成员，原生包读取仍按实际来源分派。 */
        bool model_sources(const source::SourceContext &member,
            const catalog::ReadSession &local,
            source::SourceContext &output,
            diagnostics::Failure &failure) {
            if (member.shared_sources.empty() && member.ancestor_sources.empty()) {
                output = member;
                return true;
            }
            std::vector<source::SourceContext> members{member};
            members.insert(members.end(), member.shared_sources.begin(), member.shared_sources.end());
            members.insert(members.end(), member.ancestor_sources.begin(), member.ancestor_sources.end());
            return sources::aggregate_installation(local.installation_root(), std::move(members), {}, output, failure);
        }

        /** @brief 名称只参与展示。保留本成员全部发生项供包注册表解析；缺项按冻结安装顺序取首个同格式发生项。 */
        void select_models(std::vector<catalog::CatalogEntry> &names, const source::SourceContext &member) {
            const auto root = io::path_key(member.asset_root);
            const auto local = [&](const auto &entry) {
                const auto relative = io::path_key(entry.ref.source_path).lexically_relative(root);
                return !relative.empty() && *relative.begin() != L"..";
            };
            std::set<std::string> local_keys, shared;
            for (const auto &entry : names) {
                if (entry.ref.native_key && entry.ref.identity == member.identity && local(entry)) {
                    local_keys.insert(*entry.ref.native_key);
                }
            }
            std::erase_if(names, [&](const auto &entry) {
                if (!entry.ref.native_key || entry.ref.identity != member.identity) {
                    return true;
                }
                const auto &key = *entry.ref.native_key;
                return !local(entry) && (local_keys.contains(key) || !shared.insert(key).second);
            });
        }

        /** @brief 名单容器及引用载荷的近似常驻成本；小项采用每项 512 字节余量。 */
        std::uint64_t relation_cost(const composition::Characters &v) {
            std::uint64_t bytes = sizeof(v) +
                (v.characters.capacity() + v.name_sources.capacity() + v.name_lookups.capacity() +
                    v.blocked.capacity()) *
                    512;
            for (const auto &character : v.characters) {
                bytes += character.asset.payload.bytes.capacity() + character.skins.capacity() * 512;
                for (const auto &skin : character.skins) {
                    bytes += skin.components.capacity() * 512;
                    for (const auto &part : skin.components) {
                        if (part.asset) {
                            bytes += part.asset->payload.bytes.capacity();
                        }
                    }
                }
            }
            return bytes;
        }
        class CharacterLease final : public asset::ISourceLease {
        public:
            std::shared_ptr<const asset::ISourceLease> primary;
            std::vector<asset::SourceReceipt> names;
            bool relation_inputs(asset::RelationInputs &inputs) const override {
            for (const auto &source : names) {
                if (!inputs.collect(source.lease)) {
                    return false;
                }
            }
            return inputs.collect(primary);
        }
        bool verify(diagnostics::Failure &operation_failure) const override {
                if (!primary->verify(operation_failure)) {
                    return false;
                }

                for (const auto &value : names) {
                    if (value.lease) {
                        if (!value.lease->verify(operation_failure)) {
                            return false;
                        }
                    }
                }
                return true;
            }
        };
        class Characters final : public composition::ICharacters {
            mutable std::mutex choice_mutex;
            mutable std::map<std::pair<std::string, std::uint64_t>, std::size_t> previous;
            mutable std::uint32_t random_state = std::random_device{}();

        public:
            Characters(const catalog::Service &catalog,
                const assets::SourceService &sources,
                std::filesystem::path,
                std::shared_ptr<cache::ICache> memory,
                std::shared_ptr<const ModelLayouts> layouts,
                std::shared_ptr<DefinitionSource> preparation = {})
                : catalog(catalog), sources(sources), packages(memory, std::move(layouts)), memory(std::move(memory)),
                  preparation(std::move(preparation)) {}
            /// @brief MP 6A69FC8、6A6A664、6D06850。首次从当前可用行中随机选取，
            /// 头部与附加模型按别名轮换。离线没有游戏世界的随机种子和模式状态。
            composition::CharacterPair next_preview(const asset::AssetRef &root,
                const composition::CharacterSkin &skin,
                const composition::CharacterPair &pair) const override {
                auto selected = pair;
                std::lock_guard lock(choice_mutex);
                const auto choose = [&](std::string &id) {
                    const auto source = std::ranges::find_if(skin.components, [&](const auto &part) {
                        return part.alias_key && part.asset_id == id;
                    });
                    if (source == skin.components.end()) {
                        return;
                    }
                    const auto choices = characters::alias_choices(skin, *source);
                    if (choices.empty()) {
                        return;
                    }
                    const auto key = std::pair{root.catalog_id, *source->alias_key};
                    const auto found = previous.find(key);
                    const bool cycle = source->slot != composition::CharacterSlot::body;
                    std::size_t index;
                    if (cycle && found != previous.end()) {
                        index = (found->second + 1) % choices.size();
                    } else {
                        index = characters::sample_alias(random_state, choices.size());
                    }
                    if (cycle && (found != previous.end() || previous.size() < 64)) {
                        previous[key] = index;
                    }
                    id = *choices[index]->asset_id;
                };
                choose(selected.body_asset_id);
                choose(selected.head_asset_id);
                if (selected.auxiliary_asset_id) {
                    choose(*selected.auxiliary_asset_id);
                }
                return selected;
            }
            source::FormatIdentity identity() const {
                return native::fastfile::source_description().identity;
            }
            bool supports(const source::FormatIdentity &value) const override {
                return value == identity();
            }
            std::vector<std::string> root_types(const source::FormatIdentity &value) const override {
                return supports(value) ? std::vector<std::string>{"native:25:fbd4eefd", "native:25:8b3aa710"}
                                       : std::vector<std::string>{};
            }
            bool read(const source::SourceContext &installation,
                std::string_view root,
                composition::Characters &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const composition::RosterProgressSink &progress) const override {
                catalog::ReadSession view;
                if (!this->catalog.read_session(installation, view, operation_failure, stop)) {
                    return false;
                }
                catalog::CatalogQuery query;
                query.type_ids = root_types(installation.identity);
                query.limit = 500;
                std::vector<asset::AssetRef> roots;
                do {
                    catalog::CatalogPage page;
                    if (!view.query(page, operation_failure, query)) {
                        return false;
                    }
                    for (const auto &entry : page.entries) {
                        bool condition_read_6 = static_cast<bool>(root.empty());
                        if (!condition_read_6) {
                            bool condition_read_5 = static_cast<bool>(entry.ref.source_revision == root);
                            if (!condition_read_5) {
                                bool condition_read_4 = static_cast<bool>(entry.ref.asset_id == root);
                                if (!condition_read_4) {
                                    bool condition_read_3 = static_cast<bool>(entry.ref.source_id == root);
                                    if (!condition_read_3) {
                                        bool condition_read_2 = static_cast<bool>(entry.source_name == root);
                                        if (!condition_read_2) {
                                            std::filesystem::path read_1;
                                            if (!io::decode_path(root, read_1, operation_failure)) {
                                                return false;
                                            }
                                            condition_read_2 = static_cast<bool>(
                                                io::filename_equals(entry.ref.source_path, std::move(read_1).native()));
                                        }
                                        condition_read_3 = static_cast<bool>(condition_read_2);
                                    }
                                    condition_read_4 = static_cast<bool>(condition_read_3);
                                }
                                condition_read_5 = static_cast<bool>(condition_read_4);
                            }
                            condition_read_6 = static_cast<bool>(condition_read_5);
                        }
                        if (condition_read_6) {
                            roots.push_back(entry.ref);
                        }
                    }
                    query.cursor = page.next_cursor;
                } while (query.cursor);
                composition::Characters out;
                auto lease = std::make_shared<CharacterLease>();
                for (const auto &ref : roots) {
                    composition::Characters value;
                    if (!read_asset(installation, ref, value, operation_failure, stop, progress)) {
                        return false;
                    }
                    if (!lease->primary) {
                        static_cast<asset::SourceReceipt &>(out) = value;
                        out.anchor = value.anchor;
                        lease->primary = value.lease;
                    } else {
                        lease->names.push_back(static_cast<const asset::SourceReceipt &>(value));
                    }
                    out.characters.insert(out.characters.end(), value.characters.begin(), value.characters.end());
                    out.name_sources.insert(
                        out.name_sources.end(), value.name_sources.begin(), value.name_sources.end());
                    out.name_lookups.insert(
                        out.name_lookups.end(), value.name_lookups.begin(), value.name_lookups.end());
                }
                if (!lease->primary) {
                    operation_failure = diagnostics::Failure{"roster_root_not_found",
                        qcodex::localization::message("message.roster.no_matching_character_assets_in_the_catalog")};
                    return false;
                }
                out.lease = std::move(lease);
                operation_output = std::move(out);
                return true;
            }
            bool read_asset(const source::SourceContext &installation,
                const asset::AssetRef &ref,
                composition::Characters &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const composition::RosterProgressSink &progress) const override {
                QCODEX_MEASURE_SCOPE(Ff25::ReadCharacterRelations);
                if (!formats::validate_source_context(installation, operation_failure)) {
                    return false;
                }

                if (!supports(installation.identity) ||
                    (ref.type_id != "native:25:fbd4eefd" && ref.type_id != "native:25:8b3aa710")) {
                    operation_failure = diagnostics::Failure{"unsupported_asset",
                        qcodex::localization::message("message.roster.the_asset_cannot_read_character_relationships")};
                    return false;
                }
                catalog::ReadSession local_view;
                auto &view = preparation ? preparation->references : local_view;
                if (!preparation && !this->catalog.read_session(installation, view, operation_failure, stop)) {
                    return false;
                }
                catalog::ReadSession local_models;
                auto &models = preparation ? definition_models : local_models;
                if (!preparation || !definition_view_ready) {
                    source::SourceContext scope;
                    if (!model_sources(installation, view, scope, operation_failure) ||
                        !this->catalog.read_session(scope, models, operation_failure, stop)) {
                        return false;
                    }
                    database::DefinitionInputs root_inputs, model_inputs;
                    std::string revision;
                    if (!view.native_definition_revision(revision, root_inputs, operation_failure) ||
                        !models.native_definition_revision(revision, model_inputs, operation_failure)) {
                        return false;
                    }
                    if (root_inputs.version != model_inputs.version ||
                        root_inputs.catalog_revision != model_inputs.catalog_revision) {
                        operation_failure = {"source_changed", "Character and model catalogs changed during lookup"};
                        return false;
                    }
                    if (preparation) {
                        definition_view_ready = true;
                    }
                }
                catalog::CatalogEntry read_1;
                if (!view.asset(ref.asset_id, read_1, operation_failure)) {
                    return false;
                }
                if (std::move(read_1).ref != ref) {
                    operation_failure = diagnostics::Failure{"source_changed",
                        qcodex::localization::message("message.roster.selected_character_asset_reference_changed")};
                    return false;
                }
                asset::SourceAdapterDescription read_2;
                if (!this->sources.descriptor(installation, read_2, operation_failure)) {
                    return false;
                }
                const auto request_key = "ff25.character-relation/7:" + ref.asset_id + ":" + ref.source_revision + ":" +
                    std::to_string(ref.source_generation) + ":" + std::move(read_2).display_name_reader_revision;
                std::string cache_key;
                if (!reader_cache_key(request_key, installation, ref, cache_key, operation_failure)) {
                    return false;
                }
                const composition::RosterCache persistent(this->catalog,
                    models,
                    ref,
                    preparation ? std::string{} : cache_key,
                    stop,
                    "native:25:ddc67364",
                    "asset");
                std::string catalog_revision;
                database::DefinitionInputs catalog_inputs;
                if (!view.definition_revision(catalog_revision, catalog_inputs, operation_failure)) {
                    return false;
                }
                cache_key += ":catalog:" + catalog_revision;
                if (preparation) {
                    cache_key = preparation->cache_key(cache_key) + (preparation->browsing ? ":browse" : "");
                }
                const auto cache_scope = io::path_scope(installation.dependency_root);
                const auto cache_epoch = this->memory->generation(cache_scope);
                ReadBuilds::Read<composition::Characters> build(builds, cache_key, cache_epoch, stop);
                if (!build.can_read(operation_failure)) {
                    return false;
                }
                auto old = build.value ? build.value : this->memory->get<composition::Characters>(cache_key,cache_scope);
                if (!old && !preparation) {
                    composition::Characters restored;
                    if (persistent.restore(restored)) {
                        auto retained=std::make_shared<const composition::Characters>(std::move(restored));
                        if (!this->memory->manage(retained,relation_cost(*retained),operation_failure)) {
                            return false;
                        }
                        this->memory->retain(cache_key,retained,relation_cost(*retained),cache_epoch,cache_scope);
                        old=std::move(retained);
                    }
                }
                if (old) {
                    if (preparation) {
                        preparation->hold_input(old->lease);
                    } else if (!old->lease->verify(operation_failure)) {
                        return false;
                    }

                    bool read_3;
                    if (!catalog_detail::localization_lookups_current(
                            old->name_lookups, view, read_3, operation_failure)) {
                        return false;
                    }

                    bool current = std::move(read_3);
                    for (const auto &c : old->characters) {
                        for (const auto &skin : c.skins) {
                            for (const auto &part : skin.components) {
                                if (part.asset) {
                                    catalog::CatalogEntry read_4;
                                    if (!models.asset(part.asset->asset_id, read_4, operation_failure)) {
                                        return false;
                                    }
                                    current &= std::move(read_4).ref == *part.asset;
                                }
                                // 未解析部件的诊断随上面的固定目录修订缓存；目录发布后键会变化。
                                // 不因另一皮肤存在缺失部件而重复解析整个角色来源。
                            }
                        }
                    }
                    if (current) {
                        if (stop.stop_requested()) {
                            operation_failure = diagnostics::cancellation_failure();
                            return false;
                        }
                        build.publish(old);
                        operation_output = *old;
                        return true;
                    }
                }
                qcodex::asset_readers::ff25::catalog_detail::Occurrence occurrence_input_value;
                if (!catalog_detail::occurrence(ref, occurrence_input_value, operation_failure)) {
                    return false;
                }
                auto occurrence = std::move(occurrence_input_value);
                if (progress) {
                    progress({"characters.read",
                        qcodex::localization::message(
                            "message.characters-controller.read_selected_character_relationships")});
                }
                const source::SourceContext *read_5;
                if (!this->sources.context(
                        installation, ref.source_path, read_5, operation_failure, ref.reader_revision)) {
                    return false;
                }
                const auto &context = (*read_5);
                native::fastfile::PackageRequest request(packages, context, &view, stop);
                std::shared_ptr<const qcodex::asset_readers::ff25::native::fastfile::PackageGraph> graph_input_value;
                if (preparation) {
                    if (!preparation->open(ref, graph_input_value, operation_failure, stop)) {
                        return false;
                    }
                } else if (!request.open(ref.source_path,
                               {native::fastfile::zone::Scope::Mode::available,
                                   occurrence.type,
                                   false,
                                   static_cast<std::size_t>(occurrence.ordinal),
                                   true},
                               true,
                               graph_input_value,
                               operation_failure,
                               {},
                               occurrence.region)) {
                    return false;
                }
                auto graph = std::move(graph_input_value);
                if (graph->zones()[0].source.input_sha256 != ref.source_revision ||
                    graph->zones()[0].source.reader_revision != ref.reader_revision) {
                    operation_failure = diagnostics::Failure{
                        "source_changed", qcodex::localization::message("message.roster.character_source_changed")};
                    return false;
                }
                const auto &records = graph->zones()[0].session->records();
                if (occurrence.ordinal < records.size() && records[occurrence.ordinal].diagnostic) {
                    const auto &issue = *records[occurrence.ordinal].diagnostic;
                    operation_failure = diagnostics::Failure{issue.code, issue.message};
                    return false;
                }
                if (occurrence.ordinal >= records.size() ||
                    records[occurrence.ordinal].kind != (occurrence.type == 0x8b3aa710u ? 61u : 211u) ||
                    !records[occurrence.ordinal].name_key ||
                    ref.native_key != std::format("0x{:016x}", *records[occurrence.ordinal].name_key)) {
                    operation_failure = diagnostics::Failure{"source_changed",
                        qcodex::localization::message("message.roster.character_record_identity_changed")};
                    return false;
                }
                composition::Characters out;
                static_cast<asset::SourceReceipt &>(out) = graph->zones()[0].source;
                out.anchor = ref;
                out.lease = graph->source_lease();
                roster_names::Tables labels;
                if ((!preparation || preparation->browsing) && occurrence.type != 0x8b3aa710u) {
                    std::vector<std::uint64_t> keys;
                    if (!characters::name_keys(*graph, occurrence.ordinal, keys, operation_failure, stop) ||
                        !roster_names::read(context,
                            ref,
                            view,
                            packages,
                            keys,
                            this->memory,
                            labels,
                            operation_failure,
                            stop,
                            preparation ? preparation->languages.get() : nullptr,
                            preparation ? &preparation->label_queries : nullptr)) {
                        return false;
                    }
                }
                // 定义索引只消费稳定身份、槽及绑定；本来源的显示名称已由独立名称步骤处理。
                out.name_sources = labels.sources;
                out.name_lookups = labels.lookups;
                if (!out.name_sources.empty()) {
                    auto lease = std::make_shared<CharacterLease>();
                    lease->primary = out.lease;
                    lease->names = out.name_sources;
                    out.lease = std::move(lease);
                }
                std::vector<composition::Character> read_6_input_value;
                if (!characters::decode(
                        *graph, labels, read_6_input_value, operation_failure, stop, occurrence.ordinal)) {
                    return false;
                }
                auto read_6 = std::move(read_6_input_value);
                out.characters = std::move(read_6);
                std::set<std::uint64_t> required, aliases;
                for (const auto &c : out.characters) {
                    for (const auto &skin : c.skins) {
                        for (const auto &part : skin.components) {
                            if (part.alias_key) {
                                aliases.insert(*part.alias_key);
                            }
                            if (part.reference) {
                                required.insert(*part.reference);
                            }
                        }
                    }
                }
                std::vector<catalog::CatalogEntry> names;
                std::vector<asset::DisplayNameLookup> candidates;
                // 模型与别名分类型查询，避免同键不同类型进入同一候选集。
                for (const auto *keys : {&required, &aliases}) {
                    const bool alias = keys == &aliases;
                    for (const auto key : *keys) {
                        QCODEX_MEASURE_SCOPE(Ff25::QueryCharacterModelIdentity);
                        if (!alias && preparation && preparation->browsing) {
                            if (auto cached = model_candidates.find(key); cached != model_candidates.end()) {
                                names.insert(names.end(), cached->second.begin(), cached->second.end());
                                continue;
                            }
                        }
                        const auto first = names.size();
                        catalog::CatalogQuery query;
                        query.type_ids = {alias ? "native:25:b5da7e20" : "native:25:ddc67364"};
                        query.name_key = catalog::NameKeyFilter{"asset", std::format("{:016x}", key), 63};
                        query.limit = 500;
                        query.include_summary = false;
                        auto &probe = candidates.emplace_back();
                        probe.type_ids = query.type_ids;
                        probe.domain = query.name_key->domain;
                        probe.key = query.name_key->key;
                        probe.bit_width = query.name_key->bit_width;
                        do {
                            catalog::CatalogPage page;
                            if (!models.query(page, operation_failure, query)) {
                                return false;
                            }
                            out.name_dictionary = page.name_dictionary;
                            for (const auto &entry : page.entries) {
                                probe.matches.push_back(entry.ref);
                                if (alias) {
                                    out.dependencies.push_back(entry.ref);
                                } else {
                                    names.push_back(entry);
                                }
                            }
                            query.cursor = page.next_cursor;
                        } while (query.cursor);
                        if (!alias && preparation && preparation->browsing && model_candidates.size() < 4096 &&
                            names.size() - first <= 16) {
                            model_candidates.try_emplace(key, names.begin() + first, names.end());
                        }
                    }
                }
                if (preparation && preparation->browsing) {
                    // 选择前保存全部发生项，用于成员增删和同键歧义变化后的反向失效。
                    for (const auto &candidate : names) {
                        out.dependencies.push_back(candidate.ref);
                    }
                }
                select_models(names, installation);
                bool operation_checked_value;
                if (!characters::resolve(
                        out.characters, names, *graph, ref, operation_checked_value, operation_failure, stop)) {
                    return false;
                }

                for (const auto key : aliases) {
                    graph->append_selection_dependencies(62, key, out.dependencies);
                }
                for (const auto key : required) {
                    graph->append_selection_dependencies(8, key, out.dependencies);
                }
                for (auto &c : out.characters) {
                    c.asset = ref;
                    c.input_sha256 = out.input_sha256;
                    for (auto &skin : c.skins) {
                        for (auto &part : skin.components) {
                            if (part.asset_id && (!part.asset || part.asset->asset_id != *part.asset_id)) {
                                catalog::CatalogEntry read_7;
                                if (!models.asset(*part.asset_id, read_7, operation_failure)) {
                                    return false;
                                }
                                part.asset = std::move(read_7).ref;
                            }
                        }
                    }
                }
                if (preparation) {
                    preparation->hold_input(out.lease);
                } else if (!out.lease->verify(operation_failure)) {
                    return false;
                }

                if (stop.stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (preparation && preparation->browsing) {
                    operation_output = std::move(out);
                    return true;
                }
                persistent.remember(out,std::move(candidates));
                auto retained = std::make_shared<const composition::Characters>(out);
                if (!this->memory->manage(retained, relation_cost(out), operation_failure)) {
                    return false;
                }
                this->memory->retain(cache_key, retained, relation_cost(out), cache_epoch, cache_scope);
                if (this->memory->generation(cache_scope) == cache_epoch) {
                    build.publish(retained);
                }
                operation_output = std::move(out);
                return true;
            }
            bool preview(const source::SourceContext &installation,
                const composition::CharacterSelection &selection,
                const asset::ModelReadOptions &options,
                composition::ModelDocument &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const composition::RosterProgressSink &progress) const override {
                composition::ModelDocument read_1_input_value;
                if (!prepare(installation,
                        selection,
                        options,
                        read_1_input_value,
                        operation_failure,
                        stop,
                        progress,
                        false)) {
                    return false;
                }
                auto read_1 = std::move(read_1_input_value);
                operation_output = std::move(read_1);
                return true;
            }
            bool geometry_preview(const source::SourceContext &installation,
                const composition::CharacterSelection &selection,
                const asset::ModelReadOptions &options,
                composition::ModelDocument &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const composition::RosterProgressSink &progress) const override {
                composition::ModelDocument read_1_input_value;
                if (!prepare(installation,
                        selection,
                        options,
                        read_1_input_value,
                        operation_failure,
                        stop,
                        progress,
                        true)) {
                    return false;
                }
                auto read_1 = std::move(read_1_input_value);
                operation_output = std::move(read_1);
                return true;
            }
            bool prepare(const source::SourceContext &installation,
                const composition::CharacterSelection &selection,
                const asset::ModelReadOptions &options,
                composition::ModelDocument &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const composition::RosterProgressSink &progress,
                bool available) const {
                if (!selection.validate(operation_failure)) {
                    return false;
                }

                composition::Characters roster;
                if (selection.root) {
                    qcodex::composition::Characters read_1;
                    if (!read_asset(installation, *selection.root, read_1, operation_failure, stop, progress)) {
                        return false;
                    }
                    roster = std::move(read_1);
                } else {
                    qcodex::composition::Characters read_2;
                    if (!read(installation, selection.roster_input_sha256, read_2, operation_failure, stop, progress)) {
                        return false;
                    }
                    roster = std::move(read_2);
                }
                std::size_t matches = 0;
                bool skin_found = false;
                std::string current_input;
                std::string current_pairs;
                for (const auto &character : roster.characters) {
                    if (selection.root && character.asset != *selection.root) {
                        continue;
                    }
                    for (const auto &skin : character.skins) {
                        if (skin.identity == selection.skin_identity) {
                            skin_found = true;
                            current_input = character.input_sha256;
                            const auto &pair = selection.kind == composition::CharacterKind::variant
                                ? skin.previews.variant
                                : skin.previews.standard;
                            current_pairs += pair ? std::format(" head={} body={} auxiliary={}",
                                                        pair->head_asset_id,
                                                        pair->body_asset_id,
                                                        pair->auxiliary_asset_id.value_or("unconfigured"))
                                                  : " unavailable";
                            if (!pair) {
                                for (const auto &part : skin.components) {
                                    if (part.diagnostic && part.reference) {
                                        current_pairs += std::format(" [{} key={:016x}: {}: {}]",
                                            part.provenance,
                                            *part.reference,
                                            part.diagnostic->code,
                                            localization::render(part.diagnostic->message, "en"));
                                    }
                                }
                            }
                            const auto accepts = [&](const std::string &base, const std::string &selected) {
                                if (base == selected) {
                                    return true;
                                }
                                const auto source = std::ranges::find_if(skin.components, [&](const auto &part) {
                                    return part.alias_key && part.asset_id == base;
                                });
                                return source != skin.components.end() &&
                                    std::ranges::any_of(skin.components, [&](const auto &part) {
                                    return part.slot == source->slot && part.alias_key == source->alias_key &&
                                        part.asset && part.asset_id == selected &&
                                        part.status == composition::ComponentStatus::resolved;
                                });
                            };
                            if (pair && accepts(pair->head_asset_id, selection.head_asset_id) &&
                                accepts(pair->body_asset_id, selection.body_asset_id) &&
                                pair->auxiliary_asset_id.has_value() == selection.auxiliary.has_value() &&
                                (!selection.auxiliary ||
                                    accepts(*pair->auxiliary_asset_id, selection.auxiliary->asset_id))) {
                                ++matches;
                            }
                        }
                    }
                }
                if (skin_found && current_input != selection.roster_input_sha256) {
                    operation_failure = {"character_source_changed",
                        std::format("Character input changed: expected={} current={} root={} skin={}",
                            selection.roster_input_sha256,
                            current_input,
                            selection.root ? selection.root->asset_id : roster.anchor.asset_id,
                            selection.skin_identity)};
                    return false;
                }
                if (matches != 1) {
                    operation_failure = {skin_found
                            ? (matches > 1 ? "character_relation_ambiguous" : "character_pair_mismatch")
                            : "character_skin_missing",
                        std::format(
                            "Character relation does not uniquely match: skin={} expected head={} body={} matches={} current={}",
                            selection.skin_identity,
                            selection.head_asset_id,
                            selection.body_asset_id,
                            matches,
                            current_pairs)};
                    return false;
                }
                catalog::ReadSession view;
                if (!this->catalog.read_session(installation, view, operation_failure, stop)) {
                    return false;
                }
                source::SourceContext scope;
                if (!model_sources(installation, view, scope, operation_failure) ||
                    !this->catalog.read_session(scope, view, operation_failure, stop)) {
                    return false;
                }
                auto model_options = options;
                model_options.lod = selection.lod;
                catalog::CatalogEntry read_3;
                if (!view.asset(selection.body_asset_id, read_3, operation_failure)) {
                    return false;
                }
                const auto body_ref = std::move(read_3).ref;
                if (selection.body && *selection.body != body_ref) {
                    operation_failure = {
                        "source_changed", localization::message("message.roster.body_asset_reference_changed")};
                    return false;
                }
                catalog::CatalogEntry head_entry;
                if (!view.asset(selection.head_asset_id, head_entry, operation_failure)) {
                    return false;
                }
                const auto head_ref = head_entry.ref;
                if (selection.head && *selection.head != head_ref) {
                    operation_failure = {
                        "source_changed", localization::message("message.roster.head_asset_reference_changed")};
                    return false;
                }
                std::vector<asset::AssetRef> part_refs{body_ref, head_ref};
                if (selection.auxiliary) {
                    catalog::CatalogEntry auxiliary_entry;
                    if (!view.asset(selection.auxiliary->asset_id, auxiliary_entry, operation_failure)) {
                        return false;
                    }
                    if (auxiliary_entry.ref != *selection.auxiliary) {
                        operation_failure = {"source_changed", "Character auxiliary model source reference changed"};
                        return false;
                    }
                    part_refs.push_back(std::move(auxiliary_entry.ref));
                }
                std::vector<asset::GeometryPreviewSource> prepared_parts(part_refs.size());
                ReadProgress<composition::RosterProgress> parts_progress;
                ReadProgress<asset::StreamProgress> stream_progress;
                std::atomic_size_t completed = 0;
                if (!read_parallel(part_refs.size(),
                        stop,
                        [&](std::size_t index, std::stop_token cancel, diagnostics::Failure &failure) {
                    const auto &ref = part_refs[index];
                    auto part_options = model_options;
                    part_options.stream_progress = [&](const asset::StreamProgress &value) {
                        stream_progress.push(value);
                    };
                    const auto phase = index == 0 ? "character.body"
                        : index == 1              ? "character.head"
                                                  : "character.auxiliary";
                    const auto label = localization::message(index == 0 ? "message.roster.read_character_body"
                            : index == 1                                ? "message.roster.read_character_head"
                                                                        : "message.roster.read_character_auxiliary");
                    parts_progress.push({phase, label, completed.load(), part_refs.size()});
                    const auto read = [&] {
                        if (available) {
                            return this->catalog.geometry_preview(
                                scope, ref, part_options, prepared_parts[index], failure, cancel);
                        }
                        std::shared_ptr<const asset::SourceModel> model;
                        if (!this->catalog.model_shared(scope, ref, model, failure, part_options, cancel)) {
                            return false;
                        }
                        prepared_parts[index] = std::move(model);
                        return true;
                    };
                    bool ready;
                    if (index == 0) {
                        QCODEX_MEASURE_SCOPE(Ff25::ReadCharacterBody);
                        ready = read();
                    } else if (index == 1) {
                        QCODEX_MEASURE_SCOPE(Ff25::ReadCharacterHead);
                        ready = read();
                    } else {
                        QCODEX_MEASURE_SCOPE(Ff25::ReadCharacterAuxiliary);
                        ready = read();
                    }
                    if (ready) {
                        parts_progress.push({phase, label, completed.fetch_add(1) + 1, part_refs.size()});
                    }
                    return ready;
                },
                        [&] {
                    parts_progress.publish(progress);
                    stream_progress.publish(options.stream_progress);
                },
                        operation_failure)) {
                    return false;
                }
                auto body = std::move(prepared_parts[0]);
                auto head = std::move(prepared_parts[1]);
                std::optional<asset::GeometryPreviewSource> auxiliary;
                if (selection.auxiliary) {
                    auxiliary = std::move(prepared_parts[2]);
                }
                composition::ModelDocument result;
                if (available) {
                    composition::ModelDocument read_9;
                    if (!characters::assemble_geometry(selection,
                            std::move(body),
                            std::move(head),
                            std::move(auxiliary),
                            read_9,
                            operation_failure,
                            stop)) {
                        return false;
                    }
                    result = std::move(read_9);
                } else {
                    composition::ModelDocument read_10;
                    if (!characters::assemble(selection,
                            std::get<std::shared_ptr<const asset::SourceModel>>(body),
                            std::get<std::shared_ptr<const asset::SourceModel>>(head),
                            auxiliary ? std::get<std::shared_ptr<const asset::SourceModel>>(*auxiliary) : nullptr,
                            read_10,
                            operation_failure,
                            stop)) {
                        return false;
                    }
                    result = std::move(read_10);
                }
                if (!roster.lease->verify(operation_failure)) {
                    return false;
                }

                result.selection_leases.push_back(roster.lease);
                if (progress) {
                    progress({"character.complete",
                        qcodex::localization::message(selection.auxiliary
                                ? "message.roster.character_assembly_complete"
                                : "message.roster.character_head_body_assembly_complete"),
                        part_refs.size(),
                        part_refs.size()});
                }
                operation_output = std::move(result);
                return true;
            }

        private:
            const catalog::Service &catalog;
            const assets::SourceService &sources;
            native::fastfile::PackageLoader packages;
            mutable ReadBuilds builds;
            std::shared_ptr<cache::ICache> memory;
            std::shared_ptr<DefinitionSource> preparation;
            /// @brief 角色的部件候选和目录身份在同一来源准备期间共享冻结视图。
            mutable catalog::ReadSession definition_models;
            mutable bool definition_view_ready = false;
            mutable std::map<std::uint64_t, std::vector<catalog::CatalogEntry>> model_candidates;
        };
        class SourceDefinitions final : public composition::IDefinitionReader {
        public:
            SourceDefinitions(const catalog::Service &catalog,
                const assets::SourceService &sources,
                std::shared_ptr<cache::ICache> memory,
                std::shared_ptr<DefinitionSource> source)
                : source(std::move(source)),
                  characters(catalog, sources, {}, memory, this->source->packages.model_configuration(), this->source),
                  weapon_reader(make_definition_weapons(catalog, sources, memory, this->source)),
                  name_cache(std::move(memory)) {}
            void begin_browser() override {
                source->browsing = true;
                source->label_queries.verify_on_publish = true;
            }
            std::string_view input_revision() const override {
                return source->revision;
            }
            double preparation_ms() const override {
                return source->preparation_work;
            }
            std::shared_ptr<const asset::ISourceLease> input_lease() const override {
                return source->input_lease();
            }
            void set_progress(const asset::DisplayNameProgressSink &sink) override {
                name_progress = sink;
            }
            bool read(std::span<const asset::DisplayNameTarget> targets,
                asset::SourceDisplayNames &output,
                diagnostics::Failure &failure,
                std::stop_token stop,
                const catalog::IReferences *view) override {
                if (targets.empty()) {
                    output = {};
                    return true;
                }
                if (!names) {
                    std::shared_ptr<const native::fastfile::PackageGraph> graph;
                    if (!source->open(targets.front().asset, graph, failure, stop)) {
                        return false;
                    }
                    names = open_composition_names(
                        source->game, source->packages, name_cache, std::move(graph), source->languages);
                }
                names->set_progress(name_progress);
                return names->read(targets, output, failure, stop, view);
            }
            bool character(const asset::AssetRef &ref,
                composition::Characters &output,
                diagnostics::Failure &failure,
                std::stop_token stop,
                const composition::RosterProgressSink &progress) override {
                if (!characters.read_asset(source->game, ref, output, failure, stop, progress)) {
                    return false;
                }
                source->hold_input(output.lease);
                for (const auto &input : output.name_sources) {
                    source->hold_input(input.lease);
                }
                return true;
            }
            bool weapon(const asset::AssetRef &ref,
                composition::WeaponDefinition &output,
                diagnostics::Failure &failure,
                std::stop_token stop,
                const composition::RosterProgressSink &progress) override {
                if (!weapon_reader->read(ref, output, failure, stop, progress)) {
                    return false;
                }
                source->hold_input(output.source.lease);
                for (const auto &input : output.source.sources) {
                    source->hold_input(input.lease);
                }
                if (output.defaults) {
                    source->hold_input(output.defaults->lease);
                }
                return true;
            }

        private:
            std::shared_ptr<DefinitionSource> source;
            Characters characters;
            std::unique_ptr<WeaponDefinitions> weapon_reader;
            std::shared_ptr<cache::ICache> name_cache;
            std::unique_ptr<asset::ISourceDisplayNamesReader> names;
            asset::DisplayNameProgressSink name_progress;
        };
        class Definitions final : public composition::IDefinitions {
        public:
            Definitions(const catalog::Service &catalog,
                database::AssetRepository &artifacts,
                const assets::SourceService &sources,
                std::shared_ptr<cache::ICache> memory,
                std::shared_ptr<const ModelLayouts> layouts)
                : catalog(catalog), sources(sources), memory(std::move(memory)), layouts(std::move(layouts)),
                  artifacts(artifacts) {}
            bool supports(const source::FormatIdentity &identity) const override {
                return identity == native::fastfile::source_description().identity;
            }
            bool open(const source::SourceContext &game,
                std::span<const asset::AssetRef> targets,
                std::unique_ptr<composition::IDefinitionReader> &output,
                diagnostics::Failure &failure,
                std::stop_token stop) const override {
                if (targets.empty()) {
                    failure = {"invalid_input", "Definition source has no targets"};
                    return false;
                }
                auto source = std::make_shared<DefinitionSource>(game, targets.front(), memory, layouts, artifacts);
                {
                    const std::lock_guard lock(language_mutex);
                    source->languages = active_languages.lock();
                    if (!source->languages) {
                        source->languages =
                            std::make_shared<catalog_detail::LocalizationCache>(memory->budget()->policy(), true);
                        active_languages = source->languages;
                    }
                }
                if (!native::fastfile::InputStamp::observe(
                        game, targets.front().source_path, source->packages.inputs(), source->stamp, failure, stop)) {
                    return false;
                }
                if (!catalog.read_session(game, source->references, failure, stop)) {
                    return false;
                }
                database::DefinitionInputs definition_inputs;
                if (!source->references.native_definition_revision(source->revision, definition_inputs, failure)) {
                    return false;
                }
                source->revision += ":ff25-definitions-4:" + source->stamp->key();
                source->request = std::make_unique<native::fastfile::PackageRequest>(source->packages,
                    game,
                    &source->references,
                    stop,
                    asset::GeometryReadProgressSink{},
                    native::fastfile::PackageRequest::DependencySelection::assembly);
                for (const auto &ref : targets) {
                    catalog_detail::Occurrence target;
                    if (!catalog_detail::occurrence(ref, target, failure)) {
                        return false;
                    }
                    source->types.push_back(target.type);
                }
                std::ranges::sort(source->types);
                source->types.erase(std::unique(source->types.begin(), source->types.end()), source->types.end());
                auto result = std::make_unique<SourceDefinitions>(catalog, sources, memory, std::move(source));
                output = std::move(result);
                return true;
            }

        private:
            const catalog::Service &catalog;
            const assets::SourceService &sources;
            std::shared_ptr<cache::ICache> memory;
            std::shared_ptr<const ModelLayouts> layouts;
            database::AssetRepository &artifacts;
            mutable std::mutex language_mutex;
            mutable std::weak_ptr<catalog_detail::LocalizationCache> active_languages;
        };
    } // namespace
    std::unique_ptr<composition::ICharacters> make_characters(const catalog::Service &catalog,
        const assets::SourceService &sources,
        std::filesystem::path cache,
        std::shared_ptr<cache::ICache> memory,
        std::shared_ptr<const ModelLayouts> layouts) {
        return std::make_unique<Characters>(catalog, sources, std::move(cache), std::move(memory), std::move(layouts));
    }
    std::shared_ptr<const asset::ISourceLease> DefinitionSource::input_lease() const {
        struct Inputs final : asset::ISourceLease {
            std::vector<std::shared_ptr<const asset::ISourceLease>> leases;
            bool verify(diagnostics::Failure &failure) const override {
                for (const auto &lease : leases) {
                    if (!lease->verify(failure)) {
                        return false;
                    }
                }
                return true;
            }
        };
        auto inputs = std::make_shared<Inputs>();
        inputs->leases = held_inputs;
        for (const auto &lease : label_queries.inputs) {
            if (!std::ranges::contains(inputs->leases, lease)) {
                inputs->leases.push_back(lease);
            }
        }
        const std::shared_ptr<const asset::ISourceLease> primary = graph ? graph->source_lease() : stamp;
        if (primary && std::ranges::find(inputs->leases, primary) == inputs->leases.end()) {
            inputs->leases.push_back(primary);
        }
        return inputs;
    }
    bool DefinitionSource::open(const asset::AssetRef &ref,
        std::shared_ptr<const native::fastfile::PackageGraph> &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        QCODEX_MEASURE_SCOPE(Ff25::PrepareDefinitionSource);
        const auto started = std::chrono::steady_clock::now();
        const bool result = prepare(ref, output, failure, stop);
        preparation_work +=
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
        return result;
    }
    bool DefinitionSource::prepare(const asset::AssetRef &ref,
        std::shared_ptr<const native::fastfile::PackageGraph> &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        if (ref.source_id != anchor.source_id || ref.object_key != anchor.object_key ||
            ref.source_revision != anchor.source_revision) {
            failure = {"source_changed", "Definition target belongs to another source"};
            return false;
        }
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        if (!graph) {
            catalog_detail::Occurrence target;
            if (!catalog_detail::occurrence(anchor, target, failure)) {
                return false;
            }
            native::fastfile::zone::Scope scope{native::fastfile::zone::Scope::Mode::available,
                target.type,
                false,
                static_cast<std::size_t>(target.ordinal),
                true};
            scope.additional_types = types;
            if (!request->open(anchor.source_path, scope, true, graph, failure, {}, target.region)) {
                return false;
            }
            if (!stamp->verify(failure)) {
                graph.reset();
                return false;
            }
        }
        output = graph;
        return true;
    }
    std::unique_ptr<composition::IDefinitions> make_definitions(const catalog::Service &catalog,
        database::AssetRepository &artifacts,
        const assets::SourceService &sources,
        std::shared_ptr<cache::ICache> memory,
        std::shared_ptr<const ModelLayouts> layouts) {
        return std::make_unique<Definitions>(catalog, artifacts, sources, std::move(memory), std::move(layouts));
    }

} // namespace qcodex::asset_readers::ff25
