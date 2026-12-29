#include <qcodex/composition/roster_cache.hpp>
#include "../parallel_read.hpp"
#include <qcodex/measurement/scope.hpp>
#include "../read_builds.hpp"
#include <qcodex/database/records.hpp>
#include <qcodex/localization/message.hpp>
#include "weapons.hpp"
#include "definition_source.hpp"
#include "../catalog/occurrence.hpp"
#include "../catalog/localization.hpp"
#include "../formats/ff25.hpp"
#include "../native/material_packet.hpp"
#include <qcodex/asset_readers/ff25/composition.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/crypto/sha256.hpp>
#include <format>
#include <glaze/reflection/to_tuple.hpp>
#include <type_traits>
#include <utility>

namespace qcodex::asset_readers::ff25 {
    namespace {
        namespace w = weapons;
        using namespace composition;
        template<class T> std::uint64_t snapshot_storage_cost(const T &value) {
            if constexpr (std::same_as<T, std::filesystem::path>) {
                return value.native().capacity() * sizeof(std::filesystem::path::value_type);
            } else if constexpr (std::same_as<T, std::string>) {
                return value.capacity();
            } else if constexpr (requires {
                                     value.capacity();
                                     typename T::value_type;
                                 }) {
                std::uint64_t bytes = value.capacity() * sizeof(typename T::value_type);
                for (const auto &child : value) {
                    bytes += snapshot_storage_cost(child);
                }
                return bytes;
            } else if constexpr (requires { value.has_value(); }) {
                return value ? snapshot_storage_cost(*value) : 0;
            } else if constexpr (glz::reflectable<T>) {
                const auto members = glz::to_tie(value);
                std::uint64_t bytes = 0;
                [&]<std::size_t... Index>(std::index_sequence<Index...>) {
                    ((bytes += snapshot_storage_cost(glz::get<Index>(members))), ...);
                }(std::make_index_sequence<glz::reflect<T>::size>{});
                return bytes;
            } else {
                return 0;
            }
        }
        std::uint64_t record_projection_cost(const w::WeaponRecord &value) {
            return sizeof(value) + 512 + snapshot_storage_cost(value);
        }
        /** @brief 原始快照的实际容器容量，加每条注册记录 512 字节余量；不通过编码长度计量。 */
        std::uint64_t snapshot_cost(const w::SnapshotData &value) {
            return sizeof(w::Snapshot) + 512 + value.records.capacity() * 512 + snapshot_storage_cost(value);
        }
        /** @brief 武器名单容器及原始引用的近似常驻成本，小项采用 512 字节余量。 */
        std::uint64_t relation_cost(const Weapons &v) {
            std::uint64_t bytes = sizeof(v) +
                (v.weapons.capacity() + v.sources.capacity() + v.name_lookups.capacity() + v.blocked.capacity()) * 512;
            const auto appearance_bytes = [](const WeaponAppearance &appearance) {
                std::uint64_t size = 512 + appearance.parts.capacity() * 512;
                for (const auto &part : appearance.parts) {
                    if (part.asset) {
                        size += part.asset->payload.bytes.capacity();
                    }
                }
                return size;
            };
            for (const auto &weapon : v.weapons) {
                bytes += weapon.asset.payload.bytes.capacity();
                if (weapon.default_appearance) {
                    bytes += appearance_bytes(*weapon.default_appearance);
                }
                for (const auto &appearance : weapon.default_variants) {
                    bytes += appearance_bytes(appearance);
                }
                for (const auto &appearance : weapon.blueprints) {
                    bytes += appearance_bytes(appearance);
                }
            }
            return bytes;
        }
        class WeaponRoster final : public IWeapons {
            using PreparedGraph = std::shared_ptr<const native::fastfile::PackageGraph>;
            /** @brief 从共享来源准备投影武器定义和默认选择。 */
            class Definitions final : public WeaponDefinitions {
            public:
                Definitions(std::unique_ptr<WeaponRoster> owner, source::SourceContext game)
                    : owner(std::move(owner)), game(std::move(game)) {}
                bool read(const asset::AssetRef &ref,
                    WeaponDefinition &output,
                    diagnostics::Failure &failure,
                    std::stop_token stop,
                    const RosterProgressSink &progress) override {
                    WeaponDefinition result;
                    w::Snapshot snapshot;
                    const bool browsing = owner->preparation->browsing;
                    if (!owner->read_asset_impl(game,
                            ref,
                            browsing,
                            result.source,
                            failure,
                            stop,
                            progress,
                            browsing ? &snapshot : nullptr)) {
                        return false;
                    }
                    if (browsing) {
                        w::OptionCache options_cache;
                        assess(snapshot, result);
                        const auto collect = [&](const WeaponAppearance &appearance,
                                                 WeaponOptions &options,
                                                 diagnostics::Failure &issue) {
                            w::Edited edited;
                            if (!w::edit(snapshot,
                                    owner->definition_view,
                                    appearance.preview->assembly_source,
                                    {},
                                    false,
                                    edited,
                                    issue,
                                    stop,
                                    false,
                                    false,
                                    {},
                                    &options_cache)) {
                                return false;
                            }
                            options = std::move(edited.options);
                            return true;
                        };
                        if (!collect_appearance_slots(result, collect, failure, stop)) {
                            return false;
                        }
                        output = std::move(result);
                        return true;
                    }
                    WeaponOptions defaults;
                    diagnostics::Failure options_failure;
                    if (owner->read_default_options(game, ref, defaults, options_failure, stop)) {
                        result.defaults = std::move(defaults);
                    } else {
                        if (options_failure.kind == diagnostics::FailureKind::cancelled) {
                            failure = std::move(options_failure);
                            return false;
                        }
                        result.defaults_failure = std::move(options_failure);
                    }
                    output = std::move(result);
                    return true;
                }

            private:
                /// @brief 只对未生成外观的根核对原生字段，不用显示名推断资产类型。
                static void assess(const w::Snapshot &snapshot, WeaponDefinition &result) {
                    if (!result.source.weapons.empty()) {
                        return;
                    }
                    auto &e = result.evidence;
                    const auto root = std::ranges::find(snapshot.data.records, 57u, &w::WeaponRecord::kind);
                    if (root == snapshot.data.records.end() || !root->weapon) {
                        e.reason = "missing_weapon";
                        return;
                    }
                    const auto &weapon = *root->weapon;
                    e.metadata = weapon.metadata.has_value();
                    if (weapon.metadata) {
                        for (const auto &model : weapon.metadata->model_references) {
                            auto key = w::raw(model.raw);
                            if (!key || model.resolution_error) {
                                ++e.invalid;
                            }
                            if (key) {
                                *key &= w::mask;
                            }
                            if (key.value_or(0) || model.resolution_error) {
                                e.fields.push_back(std::format("model[{}]={} key={} candidates={} {}",
                                    model.offset,
                                    model.source_raw.value_or(model.raw.value_or("?")),
                                    model.raw.value_or("?"),
                                    model.catalog_candidates.size(),
                                    model.resolution_error ? model.resolution_error->code : ""));
                            }
                            if (model.usage == "base") {
                                e.base = key;
                            } else if (model.usage == "viewmodel") {
                                e.viewmodel = key;
                            } else if (key.value_or(0)) {
                                ++e.other_models;
                            }
                        }
                    }
                    const auto check = [&](std::string_view kind, const w::SlotReference &slot) {
                        if (slot.error) {
                            ++e.invalid;
                            e.fields.push_back(std::format("{}[{},{}]={} {} {}",
                                kind,
                                slot.slot.value_or(0),
                                slot.index.value_or(0),
                                slot.raw.value_or("?"),
                                slot.error->code,
                                slot.error->message));
                        }
                    };
                    for (const auto &slot : weapon.default_attachments) {
                        e.fixed += !w::zero(slot.raw);
                        check("fixed", slot);
                    }
                    for (const auto &group : weapon.attachment_arrays) {
                        if (group.error || (group.count && w::zero(group.reference))) {
                            ++e.invalid;
                            e.fields.push_back(std::format("group[{}] count={} {}",
                                group.slot,
                                group.count,
                                group.error ? group.error->code : "missing_array"));
                        }
                        for (const auto &slot : group.entries) {
                            e.candidates += !w::zero(slot.raw);
                            check("candidate", slot);
                        }
                    }
                    if (weapon.blueprints.error || (weapon.blueprints.count && w::zero(weapon.blueprints.reference))) {
                        ++e.invalid;
                        e.fields.push_back(std::format("blueprints count={} {}",
                            weapon.blueprints.count,
                            weapon.blueprints.error ? weapon.blueprints.error->code : "missing_array"));
                    }
                    for (const auto &slot : weapon.blueprints.entries) {
                        e.blueprints += !w::zero(slot.raw);
                        check("blueprint", slot);
                    }
                    if (e.invalid || !result.source.blocked.empty()) {
                        e.reason = "invalid_reference";
                    } else if (e.blueprints || e.fixed || e.base.value_or(0)) {
                        e.reason = "unresolved_configuration";
                    } else if (e.viewmodel.value_or(0)) {
                        e.reason = "viewmodel_only";
                    } else if (e.other_models) {
                        e.reason = "other_model_slots";
                    } else if (e.candidates) {
                        e.reason = "candidates_only";
                    } else if (!e.metadata) {
                        e.reason = "absent_metadata";
                    } else {
                        e.reason = e.base ? "zero_model_keys" : "missing_base_field";
                    }
                }
                std::unique_ptr<WeaponRoster> owner;
                source::SourceContext game;
            };

        public:
            WeaponRoster(const catalog::Service &catalog,
                const assets::SourceService &sources,
                std::filesystem::path,
                std::shared_ptr<cache::ICache> memory,
                std::shared_ptr<const ModelLayouts> layouts,
                std::shared_ptr<DefinitionSource> preparation = {})
                : catalog(catalog), sources(sources), packages(memory, std::move(layouts)), memory(std::move(memory)),
                  preparation(std::move(preparation)) {}
            source::FormatIdentity identity() const {
                return native::fastfile::source_description().identity;
            }
            bool supports(const source::FormatIdentity &value) const override {
                return value == identity();
            }
            std::vector<std::string> root_types(const source::FormatIdentity &value) const override {
                return supports(value) ? std::vector<std::string>{"native:25:6f332041"} : std::vector<std::string>{};
            }
            bool read(const source::SourceContext &installation,
                Weapons &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const RosterProgressSink &progress) const override {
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
                        roots.push_back(entry.ref);
                    }
                    query.cursor = page.next_cursor;
                } while (query.cursor);
                Weapons out;
                out.identity = installation.identity;
                for (const auto &ref : roots) {
                    if (diagnostics::Failure read_attempt_1_failure; ![&]() -> bool {
                        qcodex::composition::Weapons value;
                        if (!read_asset(installation, ref, value, read_attempt_1_failure, stop, progress)) {
                            return false;
                        }
                        out.weapons.insert(out.weapons.end(), value.weapons.begin(), value.weapons.end());
                        out.sources.insert(out.sources.end(), value.sources.begin(), value.sources.end());
                        out.name_lookups.insert(
                            out.name_lookups.end(), value.name_lookups.begin(), value.name_lookups.end());
                        return true;
                    }()) {
                        const auto &error = read_attempt_1_failure;
                        if (error.kind == diagnostics::FailureKind::cancelled || error.code == "source_changed") {
                            operation_failure = error;
                            return false;
                        }
                        if (error.code == "cancelled" || error.code == "source_changed") {
                            operation_failure = error;
                            return false;
                        }
                        out.blocked.push_back({"weapon",
                            ref.asset_id + ": " + error.code + ": " + error.message,
                            qcodex::localization::message(
                                "message.weapon-service.this_asset_retains_its_actual_unavailability_reason")});
                    }
                }
                if (!out.verify(operation_failure)) {
                    return false;
                }

                operation_output = std::move(out);
                return true;
            }
            bool read_asset(const source::SourceContext &installation,
                const asset::AssetRef &ref,
                Weapons &output,
                diagnostics::Failure &failure,
                std::stop_token stop,
                const RosterProgressSink &progress) const override {
                return read_asset_impl(installation, ref, true, output, failure, stop, progress);
            }
            bool read_asset_impl(const source::SourceContext &installation,
                const asset::AssetRef &ref,
                bool resolve_names,
                Weapons &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const RosterProgressSink &progress,
                w::Snapshot *browser_snapshot = nullptr) const {
                QCODEX_MEASURE_SCOPE(Ff25::ReadWeaponRelations);
                if (!formats::validate_source_context(installation, operation_failure)) {
                    return false;
                }

                if (!supports(installation.identity) || ref.type_id != "native:25:6f332041") {
                    operation_failure = diagnostics::Failure{"unsupported_asset",
                        qcodex::localization::message(
                            "message.weapon-service.the_asset_cannot_read_weapon_relationships")};
                    return false;
                }
                catalog::ReadSession local_view;
                auto &view = preparation ? definition_view : local_view;
                if ((!preparation || !definition_view_ready) &&
                    !this->catalog.read_session(installation, view, operation_failure, stop)) {
                    return false;
                }
                if (preparation) {
                    definition_view_ready = true;
                }

                catalog::CatalogEntry current_weapon_entry;
                if (!view.asset(ref.asset_id, current_weapon_entry, operation_failure)) {
                    return false;
                }
                if (std::move(current_weapon_entry).ref != ref) {
                    operation_failure = diagnostics::Failure{"source_changed",
                        qcodex::localization::message(
                            "message.weapon-service.selected_weapon_asset_reference_changed")};
                    return false;
                }

                asset::SourceAdapterDescription read_2;
                if (!this->sources.descriptor(installation, read_2, operation_failure)) {
                    return false;
                }
                const auto request_key = "ff25.weapon-relation/2:" + ref.asset_id + ":" + ref.source_revision + ":" +
                    std::to_string(ref.source_generation) + ":" + std::move(read_2).display_name_reader_revision +
                    (resolve_names ? ":names" : ":definitions");
                std::string cache_key;
                if (!reader_cache_key(request_key, installation, ref, cache_key, operation_failure)) {
                    return false;
                }
                const composition::RosterCache persistent(this->catalog,
                    view,
                    ref,
                    preparation || !resolve_names ? std::string{} : cache_key,
                    stop,
                    "native:25:ddc67364",
                    "asset");
                std::string catalog_revision;
                database::DefinitionInputs catalog_inputs;
                if (!view.definition_revision(catalog_revision,catalog_inputs,operation_failure)) {
                    return false;
                }
                cache_key += ":catalog:" + catalog_revision;
                if (preparation) {
                    cache_key = preparation->cache_key(cache_key);
                }
                const auto cache_scope = io::path_scope(installation.dependency_root);
                const auto cache_epoch = this->memory->generation(cache_scope);
                ReadBuilds::Read<Weapons> build(builds, cache_key, cache_epoch, stop);
                if (!build.can_read(operation_failure)) {
                    return false;
                }
                auto old = build.value ? build.value : this->memory->get<Weapons>(cache_key,cache_scope);
                if (!old && !preparation && resolve_names) {
                    Weapons restored;
                    if (persistent.restore(restored)) {
                        auto retained=std::make_shared<const Weapons>(std::move(restored));
                        if (!this->memory->manage(retained,relation_cost(*retained),operation_failure)) {
                            return false;
                        }
                        this->memory->retain(cache_key,retained,relation_cost(*retained),cache_epoch,cache_scope);
                        old=std::move(retained);
                    }
                }
                if (old && !browser_snapshot) {
                    if (preparation) {
                        preparation->hold_input(old->lease);
                        for (const auto &source : old->sources) {
                            preparation->hold_input(source.lease);
                        }
                    } else if (!old->verify(operation_failure)) {
                        return false;
                    }

                    bool read_3;
                    if (!catalog_detail::localization_lookups_current(
                            old->name_lookups, view, read_3, operation_failure)) {
                        return false;
                    }

                    bool current = std::move(read_3);
                    const auto check = [&](const WeaponAppearance &value,
                                           diagnostics::Failure &operation_failure) -> bool {
                        if (value.preview) {
                            for (const auto &model : value.preview->model_references) {
                                catalog::CatalogEntry read_1;
                                if (!view.asset(model.asset_id, read_1, operation_failure)) {
                                    return false;
                                }
                                current &= std::move(read_1).ref == model;
                            }
                        }
                        return true;
                    };
                    for (const auto &row : old->weapons) {
                        if (row.default_appearance) {
                            if (!check(*row.default_appearance, operation_failure)) {
                                return false;
                            }
                        }
                        for (const auto &value : row.default_variants) {
                            if (!check(value, operation_failure)) {
                                return false;
                            }
                        }
                        for (const auto &value : row.blueprints) {
                            if (!check(value, operation_failure)) {
                                return false;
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
                if (progress) {
                    progress({"weapon.read",
                        qcodex::localization::message(
                            "message.weapons-controller.read_selected_weapon_relationships")});
                }
                w::Snapshot snapshot_input_value;
                if (!read_snapshot(installation, view, ref, snapshot_input_value, operation_failure, stop)) {
                    return false;
                }
                auto snapshot = std::move(snapshot_input_value);
                std::vector<std::uint64_t> keys;
                for (const auto &record : snapshot.data.records) {
                    if (record.kind == 57 && record.weapon) {
                        const auto &data = *record.weapon;
                        // 只有可产生默认外观或蓝图的定义会消费译名。空定义仍按原生记录完整诊断。
                        const auto visible = !browser_snapshot || !data.blueprints.entries.empty() ||
                            std::ranges::any_of(data.default_attachments,
                                [](const auto &slot) {
                            return !w::zero(slot.raw);
                        }) ||
                            (data.metadata &&
                                std::ranges::any_of(data.metadata->model_references, [](const auto &model) {
                            return model.usage == "base" && (w::raw(model.raw).value_or(0) & w::mask);
                        }));
                        if (const auto key = w::raw(data.name_key); visible && key) {
                            keys.push_back(*key);
                        }
                    }
                }
                const source::SourceContext *read_5;
                if (!this->sources.context(
                        installation, ref.source_path, read_5, operation_failure, ref.reader_revision)) {
                    return false;
                }
                roster_names::Tables labels;
                if (resolve_names &&
                    !roster_names::read((*read_5),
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
                std::map<std::string, std::optional<std::uint64_t>> label_keys;
                composition::Weapons out_input_value;
                if (!w::roster(
                        snapshot, view, labels, label_keys, out_input_value, operation_failure, stop, progress)) {
                    return false;
                }
                auto out = std::move(out_input_value);
                out.identity = installation.identity;
                out.input_sha256 = snapshot.source.input_sha256;
                out.sources = labels.sources;
                out.name_lookups = labels.lookups;
                out.sources.push_back(snapshot.source);
                out.lease = snapshot.source.lease;
                std::map<std::string, asset::AssetRef> bound;
                for (auto &row : out.weapons) {
                    row.asset = ref;
                    const auto bind = [&](WeaponAppearance &appearance,
                                          diagnostics::Failure &operation_failure) -> bool {
                        if (!appearance.preview) {
                            return true;
                        }
                        auto &selection = *appearance.preview;
                        selection.root = ref;
                        selection.roster_input_sha256 = out.input_sha256;
                        selection.model_references.clear();
                        for (const auto &id : selection.model_asset_ids) {
                            const auto [position, inserted] = bound.try_emplace(id);
                            if (inserted) {
                                catalog::CatalogEntry model;
                                if (!view.asset(id, model, operation_failure)) {
                                    return false;
                                }
                                position->second = std::move(model.ref);
                            }
                            selection.model_references.push_back(position->second);
                        }
                        return true;
                    };
                    if (row.default_appearance) {
                        if (!bind(*row.default_appearance, operation_failure)) {
                            return false;
                        }
                    }
                    for (auto &value : row.default_variants) {
                        if (!bind(value, operation_failure)) {
                            return false;
                        }
                    }
                    for (auto &value : row.blueprints) {
                        if (!bind(value, operation_failure)) {
                            return false;
                        }
                    }
                }
                if (preparation) {
                    preparation->hold_input(out.lease);
                    for (const auto &source : out.sources) {
                        preparation->hold_input(source.lease);
                    }
                } else if (!out.verify(operation_failure)) {
                    return false;
                }

                if (stop.stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (browser_snapshot) {
                    *browser_snapshot = std::move(snapshot);
                    operation_output = std::move(out);
                    return true;
                }
                persistent.remember(out);
                auto retained = std::make_shared<const Weapons>(out);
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
                const WeaponSelection &selection,
                const asset::ModelReadOptions &options,
                ModelDocument &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const RosterProgressSink &progress) const override {
                ModelDocument read_1_input_value;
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
                const WeaponSelection &selection,
                const asset::ModelReadOptions &options,
                ModelDocument &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const RosterProgressSink &progress) const override {
                ModelDocument read_1_input_value;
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
                const WeaponSelection &selection,
                const asset::ModelReadOptions &options,
                ModelDocument &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const RosterProgressSink &progress,
                bool available) const {
                Weapons roster;
                if (!verified(installation, selection, roster, operation_failure, stop, progress)) {
                    return false;
                }
                ModelDocument result;
                if (!load(installation,
                        selection,
                        selection.model_asset_ids,
                        selection.mount_tags,
                        selection.display_name,
                        options,
                        result,
                        operation_failure,
                        stop,
                        progress,
                        available)) {
                    return false;
                }
                for (const auto &source : roster.sources) {
                    result.selection_leases.push_back(source.lease);
                }
                if (!result.verify(operation_failure)) {
                    return false;
                }

                operation_output = std::move(result);
                return true;
            }
            static std::unique_ptr<WeaponDefinitions> definitions(const catalog::Service &catalog,
                const assets::SourceService &sources,
                std::shared_ptr<cache::ICache> memory,
                std::shared_ptr<DefinitionSource> preparation) {
                auto owner = std::make_unique<WeaponRoster>(catalog,
                    sources,
                    std::filesystem::path{},
                    std::move(memory),
                    preparation->packages.model_configuration(),
                    preparation);
                return std::make_unique<Definitions>(std::move(owner), preparation->game);
            }

            bool read_default_options(const source::SourceContext &installation,
                const asset::AssetRef &ref,
                WeaponOptions &output,
                diagnostics::Failure &failure,
                std::stop_token stop) const {
                if (!formats::validate_source_context(installation, failure)) {
                    return false;
                }
                if (!supports(installation.identity) || ref.type_id != "native:25:6f332041") {
                    failure = {"unsupported_asset",
                        localization::message("message.weapon-service.the_asset_cannot_read_weapon_relationships")};
                    return false;
                }
                catalog::ReadSession local_view;
                auto &view = preparation ? definition_view : local_view;
                if ((!preparation || !definition_view_ready) &&
                    !this->catalog.read_session(installation, view, failure, stop)) {
                    return false;
                }
                if (preparation) {
                    definition_view_ready = true;
                }
                w::Snapshot snapshot;
                catalog_detail::Occurrence occurrence;
                if (!catalog_detail::occurrence(ref, occurrence, failure) ||
                    !read_snapshot(installation, view, ref, snapshot, failure, stop)) {
                    return false;
                }
                const auto selection =
                    snapshot.data.source_id + ":57:" + std::to_string(occurrence.ordinal) + ":default";
                std::string bytes;
                if (!w::encode_record(
                        w::AssemblySource{
                            snapshot.data.input_sha256, selection, snapshot.data.source, ref.native_key->substr(2)},
                        bytes,
                        failure)) {
                    return false;
                }
                const asset::ProviderPayload source{
                    "native", "ff25.weapon-assembly-source", 1, std::vector<std::uint8_t>(bytes.begin(), bytes.end())};
                w::Edited edited;
                if (!w::edit(snapshot, view, source, {}, false, edited, failure, stop, !preparation)) {
                    return false;
                }
                output = std::move(edited.options);
                return true;
            }
            bool options(const source::SourceContext &installation,
                const WeaponSelection &selection,
                WeaponOptions &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const RosterProgressSink &progress) const override {
                Weapons roster_input_value;
                if (!verified(installation, selection, roster_input_value, operation_failure, stop, progress)) {
                    return false;
                }
                auto roster = std::move(roster_input_value);
                catalog::ReadSession view;
                if (!this->catalog.read_session(installation, view, operation_failure, stop)) {
                    return false;
                }
                asset::AssetRef read_2_input_value;
                if (!root(installation, view, selection, read_2_input_value, operation_failure, stop)) {
                    return false;
                }
                auto read_2 = std::move(read_2_input_value);
                w::Snapshot snapshot_input_value;
                if (!read_snapshot(
                        installation, view, std::move(read_2), snapshot_input_value, operation_failure, stop)) {
                    return false;
                }
                auto snapshot = std::move(snapshot_input_value);
                qcodex::asset_readers::ff25::weapons::Edited read_1_input_value;
                if (!w::edit(snapshot,
                        view,
                        selection.assembly_source,
                        {},
                        false,
                        read_1_input_value,
                        operation_failure,
                        stop)) {
                    return false;
                }
                auto read_1 = std::move(read_1_input_value);
                auto result = std::move(read_1).options;
                if (!roster.verify(operation_failure)) {
                    return false;
                }

                operation_output = std::move(result);
                return true;
            }
            bool preview_configuration(const source::SourceContext &installation,
                const WeaponConfiguration &configuration,
                const asset::ModelReadOptions &options,
                ModelDocument &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const RosterProgressSink &progress) const override {
                ModelDocument read_1_input_value;
                if (!prepare_configuration(installation,
                        configuration,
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
            bool geometry_preview_configuration(const source::SourceContext &installation,
                const WeaponConfiguration &configuration,
                const asset::ModelReadOptions &options,
                ModelDocument &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const RosterProgressSink &progress) const override {
                ModelDocument read_1_input_value;
                if (!prepare_configuration(installation,
                        configuration,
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
            bool prepare_configuration(const source::SourceContext &installation,
                const WeaponConfiguration &configuration,
                const asset::ModelReadOptions &options,
                ModelDocument &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const RosterProgressSink &progress,
                bool available) const {
                if (!configuration.validate(operation_failure)) {
                    return false;
                }

                Weapons roster;
                if (!verified(installation, configuration.base, roster, operation_failure, stop, progress)) {
                    return false;
                }
                catalog::ReadSession view;
                if (!this->catalog.read_session(installation, view, operation_failure, stop)) {
                    return false;
                }
                asset::AssetRef read_1;
                if (!root(installation, view, configuration.base, read_1, operation_failure, stop)) {
                    return false;
                }
                w::Snapshot snapshot;
                if (!read_snapshot(installation, view, std::move(read_1), snapshot, operation_failure, stop)) {
                    return false;
                }
                qcodex::asset_readers::ff25::weapons::Edited edited;
                if (!w::edit(snapshot,
                        view,
                        configuration.base.assembly_source,
                        configuration.viewmodel && configuration.selections.empty()
                            ? std::nullopt
                            : std::optional{configuration.selections},
                        true,
                        edited,
                        operation_failure,
                        stop,
                        true,
                        configuration.viewmodel,
                        configuration.dual_wield)) {
                    return false;
                }
                ModelDocument result;
                if (!load(installation,
                        configuration,
                        edited.parts.ids,
                        edited.parts.tags,
                        std::format("{} · Custom", configuration.base.display_name),
                        options,
                        result,
                        operation_failure,
                        stop,
                        progress,
                        available)) {
                    return false;
                }
                for (const auto &source : roster.sources) {
                    result.selection_leases.push_back(source.lease);
                }
                result.dual_wield = edited.dual_wield;
                result.dual_wield_animations = std::move(edited.hand_animations);
                result.selection_leases.push_back(snapshot.source.lease);
                if (!result.verify(operation_failure)) {
                    return false;
                }

                operation_output = std::move(result);
                return true;
            }

        private:
            bool root(const source::SourceContext &,
                const catalog::ReadSession &view,
                const WeaponSelection &selection,
                asset::AssetRef &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop) const {
                if (selection.root) {
                    catalog::CatalogEntry read_1;
                    if (!view.asset(selection.root->asset_id, read_1, operation_failure)) {
                        return false;
                    }
                    if (std::move(read_1).ref != *selection.root) {
                        operation_failure = diagnostics::Failure{"source_changed",
                            qcodex::localization::message(
                                "message.weapon-service.weapon_root_asset_reference_changed")};
                        return false;
                    }
                    operation_output = *selection.root;
                    return true;
                }
                const auto &payload = selection.assembly_source;
                if (payload.provider_id != "native" || payload.format != "ff25.weapon-assembly-source" ||
                    payload.version != 1) {
                    operation_failure = diagnostics::Failure{"invalid_input",
                        qcodex::localization::message("message.weapon-editor.invalid_weapon_slot_source_version")};
                    return false;
                }
                w::AssemblySource value;
                if (!w::read_assembly_source(payload.bytes, value, operation_failure)) {
                    return false;
                }
                catalog::CatalogQuery query;
                query.type_ids = {"native:25:6f332041"};
                query.limit = 500;
                std::optional<asset::AssetRef> result;
                do {
                    catalog::CatalogPage page;
                    if (!view.query(page, operation_failure, query)) {
                        return false;
                    }
                    for (const auto &entry : page.entries) {
                        if ((stop).stop_requested()) {
                            operation_failure = diagnostics::cancellation_failure();
                            return false;
                        }

                        const bool condition_read_4 =
                            entry.source_name == value.source && entry.ref.native_key == "0x" + value.weapon_key;
                        if (condition_read_4) {
                            if (result) {
                                operation_failure = diagnostics::Failure{"ambiguous_asset",
                                    qcodex::localization::message(
                                        "message.weapon-service.previous_weapon_selection_matches_multiple_assets")};
                                return false;
                            }
                            result = entry.ref;
                        }
                    }
                    query.cursor = page.next_cursor;
                } while (query.cursor);
                if (!result) {
                    operation_failure = diagnostics::Failure{"input_missing",
                        qcodex::localization::message("message.weapon-service.weapon_root_asset_not_registered")};
                    return false;
                }
                operation_output = *result;
                return true;
            }
            bool read_snapshot(const source::SourceContext &installation,
                catalog::ReadSession &view,
                const asset::AssetRef &ref,
                w::Snapshot &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop) const {
                catalog::CatalogEntry read_1;
                if (!view.asset(ref.asset_id, read_1, operation_failure)) {
                    return false;
                }
                if (std::move(read_1).ref != ref) {
                    operation_failure = diagnostics::Failure{"source_changed",
                        qcodex::localization::message("message.weapon-service.weapon_root_asset_reference_changed")};
                    return false;
                }
                const auto request_key = "ff25.weapon-snapshot/2:" + ref.asset_id + ":" + ref.source_revision + ":" +
                    std::to_string(ref.source_generation);
                std::string cache_key;
                if (!reader_cache_key(request_key, installation, ref, cache_key, operation_failure)) {
                    return false;
                }
                std::string catalog_revision;
                database::DefinitionInputs catalog_inputs;
                if (!view.definition_revision(catalog_revision, catalog_inputs, operation_failure)) {
                    return false;
                }
                cache_key += ":catalog:" + catalog_revision;
                if (preparation) {
                    cache_key = preparation->cache_key(cache_key);
                }
                const auto cache_scope = io::path_scope(installation.dependency_root);
                const auto cache_epoch = this->memory->generation(cache_scope);
                ReadBuilds::Read<w::Snapshot> build(builds, cache_key, cache_epoch, stop);
                if (!build.can_read(operation_failure)) {
                    return false;
                }
                if (const auto old =
                        build.value ? build.value : this->memory->get<w::Snapshot>(cache_key, cache_scope)) {
                    if (preparation) {
                        preparation->hold_input(old->source.lease);
                    } else if (!old->source.lease->verify(operation_failure)) {
                        return false;
                    }

                    if (stop.stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    build.publish(old);
                    operation_output = *old;
                    return true;
                }
                qcodex::asset_readers::ff25::catalog_detail::Occurrence locator;
                if (!catalog_detail::occurrence(ref, locator, operation_failure)) {
                    return false;
                }
                const source::SourceContext *read_2;
                if (!this->sources.context(
                        installation, ref.source_path, read_2, operation_failure, ref.reader_revision)) {
                    return false;
                }
                w::ff::PackageRequest request(packages, *read_2, &view, stop);
                PreparedGraph graph;
                if (preparation) {
                    if (!preparation->open(ref, graph, operation_failure, stop)) {
                        return false;
                    }
                } else {
                    if (!request.open(ref.source_path,
                            {w::ff::zone::Scope::Mode::available,
                                0x6f332041,
                                false,
                                static_cast<std::size_t>(locator.ordinal),
                                true},
                            true,
                            graph,
                            operation_failure,
                            {},
                            locator.region)) {
                        return false;
                    }
                }
                if (graph->zones()[0].source.input_sha256 != ref.source_revision ||
                    graph->zones()[0].source.reader_revision != ref.reader_revision) {
                    operation_failure = diagnostics::Failure{"source_changed",
                        qcodex::localization::message("message.weapon-service.weapon_source_or_reader_changed")};
                    return false;
                }
                const auto &records = graph->zones()[0].session->records();
                if (locator.ordinal < records.size() && records[locator.ordinal].diagnostic) {
                    const auto &issue = *records[locator.ordinal].diagnostic;
                    operation_failure = diagnostics::Failure{issue.code, issue.message};
                    return false;
                }
                if (locator.ordinal >= records.size() || records[locator.ordinal].kind != 57 ||
                    !records[locator.ordinal].name_key ||
                    ref.native_key != std::format("0x{:016x}", *records[locator.ordinal].name_key)) {
                    operation_failure = diagnostics::Failure{"source_changed",
                        qcodex::localization::message("message.weapon-service.weapon_record_identity_changed")};
                    return false;
                }
                catalog::CatalogEntry read_3;
                if (!view.asset(ref.asset_id, read_3, operation_failure)) {
                    return false;
                }
                qcodex::asset_readers::ff25::weapons::Snapshot result;
                if (preparation && !snapshot_index) {
                    auto index = std::make_shared<w::SnapshotIndex>();
                    w::index_snapshot(*graph, *index);
                    index->budget = memory->budget();
                    if (!index->budget->reserve(0, index->projection_charge, operation_failure)) {
                        return false;
                    }
                    const auto bytes = sizeof(w::SnapshotIndex) +
                        index->records.capacity() * sizeof(w::SnapshotIndex::Record) + index->by_header.size() * 128 +
                        index->weapons.size() * 80 + index->model_origins.size() * 96;
                    if (!memory->budget()->manage(index, bytes, operation_failure)) {
                        return false;
                    }
                    snapshot_index = std::move(index);
                }
                if (!w::snapshot(*graph,
                        std::move(read_3),
                        {},
                        result,
                        operation_failure,
                        stop,
                        &view,
                        true,
                        snapshot_index.get())) {
                    return false;
                }
                if (stop.stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (preparation && preparation->browsing) {
                    operation_output = std::move(result);
                    return true;
                }
                auto retained = std::make_shared<const w::Snapshot>(result);
                if (!this->memory->manage(retained, snapshot_cost(result.data), operation_failure)) {
                    return false;
                }
                this->memory->retain(cache_key, retained, snapshot_cost(result.data), cache_epoch, cache_scope);
                if (this->memory->generation(cache_scope) == cache_epoch) {
                    build.publish(retained);
                }
                operation_output = std::move(result);
                return true;
            }
            bool verified(const source::SourceContext &installation,
                const WeaponSelection &selection,
                Weapons &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const RosterProgressSink &progress) const {
                if (!selection.validate(operation_failure)) {
                    return false;
                }

                catalog::ReadSession view;
                if (!this->catalog.read_session(installation, view, operation_failure, stop)) {
                    return false;
                }
                asset::AssetRef read_2;
                if (!root(installation, view, selection, read_2, operation_failure, stop)) {
                    return false;
                }
                qcodex::composition::Weapons current;
                if (!read_asset(installation, std::move(read_2), current, operation_failure, stop, progress)) {
                    return false;
                }
                std::size_t matches = 0;
                const auto match = [&](const WeaponAppearance &value) {
                    if (value.preview) {
                        const auto &p = *value.preview;
                        if (p.blueprint_identity == selection.blueprint_identity &&
                            p.model_asset_ids == selection.model_asset_ids && p.mount_tags == selection.mount_tags &&
                            p.assembly_source == selection.assembly_source) {
                            ++matches;
                        }
                    }
                };
                for (const auto &row : current.weapons) {
                    if (row.default_appearance) {
                        match(*row.default_appearance);
                    }
                    for (const auto &value : row.default_variants) {
                        match(value);
                    }
                    for (const auto &value : row.blueprints) {
                        match(value);
                    }
                }
                for (const auto &ref : selection.model_references) {
                    catalog::CatalogEntry read_1;
                    if (!view.asset(ref.asset_id, read_1, operation_failure)) {
                        return false;
                    }
                    if (std::move(read_1).ref != ref) {
                        operation_failure = diagnostics::Failure{"source_changed",
                            qcodex::localization::message(
                                "message.weapon-service.weapon_part_source_reference_changed")};
                        return false;
                    }
                }
                if (current.input_sha256 != selection.roster_input_sha256) {
                    operation_failure = {"weapon_source_changed",
                        std::format("Weapon input changed: expected={} current={} blueprint={}",
                            selection.roster_input_sha256,
                            current.input_sha256,
                            selection.blueprint_identity)};
                    return false;
                }
                if (matches != 1) {
                    operation_failure = {matches > 1 ? "weapon_relation_ambiguous" : "weapon_relation_mismatch",
                        std::format(
                            "Weapon relation no longer matches frozen components: blueprint={} models={} tags={}",
                            selection.blueprint_identity,
                            selection.model_asset_ids.size(),
                            selection.mount_tags.size())};
                    return false;
                }
                operation_output = std::move(current);
                return true;
            }
            bool load(const source::SourceContext &installation,
                ModelSource selection,
                std::span<const std::string> ids,
                std::span<const std::string> tags,
                std::string name,
                const asset::ModelReadOptions &input,
                ModelDocument &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const RosterProgressSink &progress,
                bool available) const {
                auto options = input;
                options.lod = 0;
                if (!options.native_fields) {
                    asset::ProviderPayload request;
                    // 工作台武器参考没有原生逐实例材质上下文；明确选择已证 NULL 分支，
                    // 不表示当前游戏武器无 Camo，也不生成 Source8/76 运行记录。
                    if (!native::weapon_reference_material_request(request, operation_failure)) {
                        return false;
                    }
                    options.reference_material_request = std::move(request);
                } else {
                    options.reference_material_request.reset();
                }
                std::vector<asset::GeometryPreviewSource> projections;
                std::vector<std::shared_ptr<const asset::SourceModel>> documents;
                catalog::ReadSession view;
                if (!this->catalog.read_session(installation, view, operation_failure, stop)) {
                    return false;
                }
                std::vector<asset::AssetRef> references;
                for (std::size_t i = 0; i < ids.size(); ++i) {
                    catalog::CatalogEntry read_1;
                    if (!view.asset(ids[i], read_1, operation_failure)) {
                        return false;
                    }
                    const auto ref = std::move(read_1).ref;
                    const auto &base = std::holds_alternative<WeaponSelection>(selection)
                        ? std::get<WeaponSelection>(selection)
                        : std::get<WeaponConfiguration>(selection).base;
                    if (std::holds_alternative<WeaponSelection>(selection) && !base.model_references.empty() &&
                        (base.model_references.size() != ids.size() || base.model_references[i] != ref)) {
                        operation_failure = diagnostics::Failure{"source_changed",
                            qcodex::localization::message(
                                "message.weapon-service.weapon_part_s_complete_source_reference_changed")};
                        return false;
                    }
                    references.push_back(ref);
                }
                projections.resize(available ? ids.size() : 0);
                documents.resize(available ? 0 : ids.size());
                if (progress) {
                    progress({"weapon.model",localization::message("message.weapon-service.read_weapon_model_parts"),0,references.size()});
                }
                ReadProgress<RosterProgress> parts_progress;
                ReadProgress<asset::StreamProgress> stream_progress;
                std::atomic_size_t completed = 0;
                if (!read_parallel(references.size(),
                        stop,
                        [&](std::size_t index, std::stop_token cancel, diagnostics::Failure &failure) {
                    QCODEX_MEASURE_SCOPE(Ff25::ReadWeaponPart);
                    auto part_options = options;
                    part_options.stream_progress = [&](const asset::StreamProgress &value) {
                        stream_progress.push(value);
                    };
                    const auto label = localization::message("message.weapon-service.read_weapon_model_parts");
                    parts_progress.push({"weapon.model", label, completed.load(), references.size()});
                    const bool ready = available
                        ? this->catalog.geometry_preview(
                              installation, references[index], part_options, projections[index], failure, cancel)
                        : this->catalog.model_shared(
                              installation, references[index], documents[index], failure, part_options, cancel);
                    if (ready) {
                        parts_progress.push({"weapon.model", label, completed.fetch_add(1) + 1, references.size()});
                    }
                    return ready;
                },
                        [&] {
                    parts_progress.publish(progress);
                    stream_progress.publish(input.stream_progress);
                },
                        operation_failure)) {
                    return false;
                }
                if (available) {
                    composition::ModelDocument read_4;
                    if (!w::assemble_geometry(std::move(selection),
                            std::move(projections),
                            tags,
                            std::move(name),
                            read_4,
                            operation_failure,
                            stop)) {
                        return false;
                    }
                    operation_output = std::move(read_4);
                    return true;
                }
                composition::ModelDocument read_5;
                if (!w::assemble(std::move(selection),
                        std::move(documents),
                        tags,
                        std::move(name),
                        read_5,
                        operation_failure,
                        stop)) {
                    return false;
                }
                operation_output = std::move(read_5);
                return true;
            }
            const catalog::Service &catalog;
            const assets::SourceService &sources;
            w::ff::PackageLoader packages;
            mutable ReadBuilds builds;
            std::shared_ptr<cache::ICache> memory;
            std::shared_ptr<DefinitionSource> preparation;
            mutable std::shared_ptr<const w::SnapshotIndex> snapshot_index;
            mutable catalog::ReadSession definition_view;
            mutable bool definition_view_ready = false;
        };
    } // namespace
    std::uint64_t weapons::candidate_cost(const std::vector<ModelCandidate> &values) {
        auto bytes = snapshot_storage_cost(values) + 80;
        for (const auto &item : values) {
            if (item.reference) {
                bytes += sizeof(asset::AssetRef) + 32 + snapshot_storage_cost(*item.reference);
            }
        }
        return bytes;
    }
    std::uint64_t weapons::projection_cost(const weapons::WeaponRecord &value) {
        return record_projection_cost(value);
    }
    std::unique_ptr<composition::IWeapons> make_weapons(const catalog::Service &catalog,
        const assets::SourceService &sources,
        std::filesystem::path cache,
        std::shared_ptr<cache::ICache> memory,
        std::shared_ptr<const ModelLayouts> layouts) {
        return std::make_unique<WeaponRoster>(
            catalog, sources, std::move(cache), std::move(memory), std::move(layouts));
    }
    std::unique_ptr<WeaponDefinitions> make_definition_weapons(const catalog::Service &catalog,
        const assets::SourceService &sources,
        std::shared_ptr<cache::ICache> memory,
        std::shared_ptr<DefinitionSource> preparation) {
        return WeaponRoster::definitions(catalog, sources, std::move(memory), std::move(preparation));
    }

} // namespace qcodex::asset_readers::ff25
