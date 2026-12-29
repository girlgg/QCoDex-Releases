#include <qcodex/asset_readers/iw_fastfile/read_builds.hpp>
#include <qcodex/database/records.hpp>
#include <qcodex/composition/roster_cache.hpp>
#include <qcodex/cache/contracts.hpp>
#include <qcodex/localization/message.hpp>
#include "roster.hpp"
#include "../catalog/models.hpp"
#include "../formats/ff24.hpp"
#include <qcodex/asset_readers/ff24/composition.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <chrono>
#include <array>
#include <format>
#include <qcodex/measurement/scope.hpp>
namespace qcodex::asset_readers::ff24 {
    namespace {
        using namespace composition;
        bool validate(
            const source::SourceContext &installation, diagnostics::Failure &operation_failure, std::stop_token stop) {
            if (!formats::validate_source_context(installation, operation_failure)) {
                return false;
            }

            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            return true;
        }
        class SourceDefinitions final : public IDefinitionReader {
        public:
            SourceDefinitions(std::shared_ptr<cache::ICache> cpu_cache,
                source::SourceContext game,
                asset::AssetRef anchor,
                catalog::ReadSession view,
                catalog_detail::SourceLease lease,
                std::string revision)
                : cpu_cache(std::move(cpu_cache)), game(std::move(game)), anchor(std::move(anchor)),
                  view(std::move(view)), lease(std::move(lease)), revision(std::move(revision)) {}
            void begin_browser() override {
                browsing = true;
            }
            std::string_view input_revision() const override {
                return revision;
            }
            double preparation_ms() const override {
                return preparation_work;
            }
            std::shared_ptr<const asset::ISourceLease> input_lease() const override {
                struct Inputs final : asset::ISourceLease {
                    catalog_detail::SourceLease primary;
                    std::shared_ptr<const asset::ISourceLease> records;
                    bool verify(diagnostics::Failure &failure) const override {
                        return primary.verify(failure) && (!records || records->verify(failure));
                    }
                };
                auto inputs = std::make_shared<Inputs>();
                inputs->primary = lease;
                if (prepared.records) {
                    inputs->records = prepared.records->receipt.lease;
                }
                return inputs;
            }
            bool verify(diagnostics::Failure &failure) const {
                return lease.verify(failure) && (!prepared.records || prepared.records->receipt.lease->verify(failure));
            }
            bool read(std::span<const asset::DisplayNameTarget> targets,
                asset::SourceDisplayNames &output,
                diagnostics::Failure &failure,
                std::stop_token stop,
                const catalog::IReferences *) override {
                if (targets.empty()) {
                    output = {};
                    return true;
                }
                if (!prepare(targets.front().asset, failure, stop)) {
                    return false;
                }
                std::vector<std::uint64_t> keys;
                for (const auto &target : targets) {
                    std::uint64_t key;
                    if (!roster::localization_key(*prepared.records, target.asset, key, failure)) {
                        return false;
                    }
                    keys.push_back(key);
                }
                roster_names::Tables labels;
                if (!roster_names::read(
                        cpu_cache, game, targets.front().asset, view, keys, labels, failure, stop, language_cache) ||
                    !roster::display_names(*prepared.records, targets, labels, output, failure, stop)) {
                    return false;
                }
                output.sources.insert(output.sources.end(), labels.sources.begin(), labels.sources.end());
                output.lookups.insert(output.lookups.end(), labels.lookups.begin(), labels.lookups.end());
                return true;
            }
            bool character(const asset::AssetRef &ref,
                composition::Characters &output,
                diagnostics::Failure &failure,
                std::stop_token stop,
                const RosterProgressSink &progress) override {
                if (!prepare(ref, failure, stop)) {
                    return false;
                }
                return roster::characters(
                    cpu_cache, game, view, {}, output, failure, stop, progress, &ref, {}, &prepared);
            }
            bool weapon(const asset::AssetRef &ref,
                WeaponDefinition &output,
                diagnostics::Failure &failure,
                std::stop_token stop,
                const RosterProgressSink &progress) override {
                if (!prepare(ref, failure, stop)) {
                    return false;
                }
                WeaponDefinition result;
                if (!roster::weapons(cpu_cache, game, view, result.source, failure, stop, progress, &ref, &prepared)) {
                    return false;
                }
                if (browsing) {
                    const auto collect =
                        [&](const WeaponAppearance &value, WeaponOptions &slots, diagnostics::Failure &issue) {
                        WeaponAppearance appearance;
                        return roster::weapon_configuration(
                            *prepared.records, view, *value.preview, {}, appearance, slots, issue, stop);
                    };
                    if (!collect_appearance_slots(result, collect, failure, stop)) {
                        return false;
                    }
                    output = std::move(result);
                    return true;
                }
                if (!result.source.weapons.empty() && result.source.weapons.front().default_appearance &&
                    result.source.weapons.front().default_appearance->preview) {
                    WeaponAppearance appearance;
                    WeaponOptions defaults;
                    diagnostics::Failure defaults_failure;
                    if (roster::weapon_configuration(*prepared.records,
                            view,
                            *result.source.weapons.front().default_appearance->preview,
                            {},
                            appearance,
                            defaults,
                            defaults_failure,
                            stop)) {
                        result.defaults = std::move(defaults);
                    } else if (defaults_failure.kind == diagnostics::FailureKind::cancelled ||
                        defaults_failure.code == "source_changed") {
                        failure = std::move(defaults_failure);
                        return false;
                    } else {
                        result.defaults_failure = std::move(defaults_failure);
                    }
                }
                output = std::move(result);
                return true;
            }

        private:
            bool browsing = false;
            bool prepare(const asset::AssetRef &ref, diagnostics::Failure &failure, std::stop_token stop) {
                QCODEX_MEASURE_SCOPE(Ff24::PrepareDefinitionSource);
                const auto started = std::chrono::steady_clock::now();
                const bool prepared = prepare_source(ref, failure, stop);
                preparation_work +=
                    std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
                return prepared;
            }
            bool prepare_source(const asset::AssetRef &ref, diagnostics::Failure &failure, std::stop_token stop) {
                catalog::CatalogEntry entry;
                if (!view.asset(ref.asset_id, entry, failure)) {
                    return false;
                }
                if (entry.ref != ref || ref.source_id != anchor.source_id || ref.object_key != anchor.object_key) {
                    failure = {"source_changed", "Definition reference no longer belongs to this source"};
                    return false;
                }
                if (!prepared.records) {
                    compression::Oodle decoder;
                    if (!compression::Oodle::open(decoder, failure, stop) ||
                        !catalog_detail::load_records(
                            cpu_cache, game, anchor, decoder, prepared.records, failure, stop)) {
                        return false;
                    }
                }
                if (!bindings_ready) {
                    if (!roster::Names::open(prepared.records->records, prepared.names, failure, stop) ||
                        !roster::Models::open(view, prepared.models, failure, stop, true)) {
                        return false;
                    }
                    bindings_ready = true;
                }
                std::size_t header;
                return prepared.records->header(ref, header, failure) && verify(failure);
            }
            std::shared_ptr<cache::ICache> cpu_cache;
            source::SourceContext game;
            asset::AssetRef anchor;
            catalog::ReadSession view;
            catalog_detail::SourceLease lease;
            std::string revision;
            roster::PreparedSource prepared;
            roster_names::Cache language_cache;
            bool bindings_ready = false;
            double preparation_work = 0;
        };
        class Definitions final : public IDefinitions {
        public:
            Definitions(const catalog::Service &catalog, std::shared_ptr<cache::ICache> cpu_cache)
                : catalog(catalog), cpu_cache(std::move(cpu_cache)) {}
            bool supports(const source::FormatIdentity &identity) const override {
                return identity == formats::format_descriptor().identity;
            }
            bool open(const source::SourceContext &game,
                std::span<const asset::AssetRef> targets,
                std::unique_ptr<IDefinitionReader> &output,
                diagnostics::Failure &failure,
                std::stop_token stop) const override {
                if (targets.empty() || !validate(game, failure, stop)) {
                    return false;
                }
                catalog::ReadSession view;
                catalog_detail::SourceLease lease;
                std::string revision;
                if (!catalog.read_session(game, view, failure, stop) ||
                    !catalog_detail::SourceLease::open(targets.front().source_path, lease, failure, &game, stop) ||
                    !lease.bind_indexed_revision(game, failure, stop) ||
                    !lease.verified_observation_key(revision, failure, stop)) {
                    return false;
                }
                output = std::make_unique<SourceDefinitions>(
                    cpu_cache, game, targets.front(), std::move(view), std::move(lease), std::move(revision));
                return true;
            }

        private:
            const catalog::Service &catalog;
            std::shared_ptr<cache::ICache> cpu_cache;
        };
        class Characters final : public ICharacters {
        public:
            Characters(const catalog::Service &catalog, std::shared_ptr<cache::ICache> cpu_cache)
                : catalog(catalog), cpu_cache(std::move(cpu_cache)) {}
            bool supports(const source::FormatIdentity &identity) const override {
                return identity == formats::format_descriptor().identity;
            }
            std::vector<std::string> root_types(const source::FormatIdentity &identity) const override {
                return supports(identity) ? std::vector<std::string>{"native:24:000000dd"} : std::vector<std::string>{};
            }
            bool read_asset(const source::SourceContext &installation,
                const asset::AssetRef &ref,
                composition::Characters &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const RosterProgressSink &progress) const override {
                return read_asset(installation, ref, {}, operation_output, operation_failure, stop, progress);
            }
            bool read_asset(const source::SourceContext &installation,
                const asset::AssetRef &ref,
                const CharacterCustomization &customization,
                composition::Characters &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const RosterProgressSink &progress) const override {
                if (!validate(installation, operation_failure, stop)) {
                    return false;
                }

                if (ref.type_id != "native:24:000000dd") {
                    operation_failure = diagnostics::Failure{"unsupported_asset",
                        qcodex::localization::message(
                            "message.service.the_asset_has_no_corresponding_assembly_relationships")};
                    return false;
                }
                catalog::ReadSession view;
                if (!this->catalog.read_session(installation, view, operation_failure, stop)) {
                    return false;
                }
                const composition::RosterCache persistent(this->catalog,view,ref,customization.profile?std::string{}:"ff24.Characters/1:"+installation.text_encoding,stop,"native:24:00000009","native:24:asset");
                if (persistent.restore(operation_output)) {
                    return true;
                }
                composition::Characters result_input_value;
                if (!roster::characters(cpu_cache,
                        installation,
                        view,
                        {},
                        result_input_value,
                        operation_failure,
                        stop,
                        progress,
                        &ref,
                        {},
                        nullptr,
                        customization)) {
                    return false;
                }
                auto result = std::move(result_input_value);
                for (auto &c : result.characters) {
                    c.names.internal_name = c.display_name.value_or(c.identity);
                    for (auto &skin : c.skins) {
                        skin.names.internal_name = skin.name.value_or(skin.identity);
                    }
                }
                persistent.remember(result);
                operation_output = std::move(result);
                return true;
            }
            bool read(const source::SourceContext &installation,
                std::string_view root,
                composition::Characters &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const RosterProgressSink &progress) const override {
                if (!validate(installation, operation_failure, stop)) {
                    return false;
                }

                catalog::ReadSession view;
                if (!this->catalog.read_session(installation, view, operation_failure, stop)) {
                    return false;
                }
                composition::Characters read_1_input_value;
                if (!roster::characters(
                        cpu_cache, installation, view, root, read_1_input_value, operation_failure, stop, progress)) {
                    return false;
                }
                auto read_1 = std::move(read_1_input_value);
                operation_output = std::move(read_1);
                return true;
            }
            bool preview(const source::SourceContext &installation,
                const CharacterSelection &selection,
                const asset::ModelReadOptions &requested,
                ModelDocument &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const RosterProgressSink &progress) const override {
                if (!selection.validate(operation_failure)) {
                    return false;
                }
                if (selection.auxiliary) {
                    operation_failure = {
                        "character_selection_invalid", "FF24 character relations do not declare an auxiliary model"};
                    return false;
                }

                if (!validate(installation, operation_failure, stop)) {
                    return false;
                }

                catalog::ReadSession view;
                if (!this->catalog.read_session(installation, view, operation_failure, stop)) {
                    return false;
                }
                composition::Characters source;
                asset::AssetRef body_ref, head_ref;
                if (!selection_source(
                        installation, view, selection, source, body_ref, head_ref, operation_failure, stop, progress)) {
                    return false;
                }
                auto options = requested;
                options.lod = selection.lod;
                if (progress) {
                    progress({"characters.body", qcodex::localization::message("message.roster.read_character_body")});
                }
                asset::SourceModel read_3;
                if (!this->catalog.model(installation, body_ref, read_3, operation_failure, options, stop)) {
                    return false;
                }
                auto body = std::make_shared<const asset::SourceModel>(std::move(read_3));
                if (progress) {
                    progress({"characters.head", qcodex::localization::message("message.roster.read_character_head")});
                }
                asset::SourceModel read_4;
                if (!this->catalog.model(installation, head_ref, read_4, operation_failure, options, stop)) {
                    return false;
                }
                auto head = std::make_shared<const asset::SourceModel>(std::move(read_4));
                if (progress) {
                    progress({"characters.assemble",
                        qcodex::localization::message("message.service.verify_head_body_reference_skeletons")});
                }
                composition::ModelDocument result_input_value;
                if (!roster::assemble_character(
                        selection, std::move(body), std::move(head), result_input_value, operation_failure, stop)) {
                    return false;
                }
                auto result = std::move(result_input_value);
                result.selection_leases.push_back(source.lease);
                if (!result.verify(operation_failure)) {
                    return false;
                }

                operation_output = std::move(result);
                return true;
            }

        private:
            /** @brief 名单选择与轻量骨架共用重准备；显式组件身份仍须匹配皮肤原始模型键。 */
            bool selection_source(const source::SourceContext &installation,
                const catalog::ReadSession &view,
                const CharacterSelection &selection,
                composition::Characters &output,
                asset::AssetRef &body,
                asset::AssetRef &head,
                diagnostics::Failure &failure,
                std::stop_token stop,
                const RosterProgressSink &progress = {}) const {
                if (selection.root && selection.root->type_id != "native:24:000000dd") {
                    failure = {"unsupported_character_root", "FF24 character selection requires an Operator221 root"};
                    return false;
                }
                catalog::CatalogEntry body_entry, head_entry;
                if (!view.asset(selection.body_asset_id, body_entry, failure) ||
                    !view.asset(selection.head_asset_id, head_entry, failure)) {
                    return false;
                }
                if (selection.body && *selection.body != body_entry.ref ||
                    selection.head && *selection.head != head_entry.ref) {
                    failure = {"source_changed", "Character component full references differ from the frozen catalog"};
                    return false;
                }
                composition::Characters prepared_characters;
                const bool restored=selection.root && !selection.customization.profile &&
                    composition::RosterCache(this->catalog,view,*selection.root,"ff24.Characters/1:"+installation.text_encoding,stop,"native:24:00000009","native:24:asset").restore(prepared_characters);
                if (!restored && !roster::characters(cpu_cache,
                        installation,
                        view,
                        {},
                        prepared_characters,
                        failure,
                        stop,
                        progress,
                        selection.root ? &*selection.root : nullptr,
                        selection.skin_identity,
                        nullptr,
                        selection.customization,
                        &head_entry.ref,
                        &body_entry.ref)) {
                    return false;
                }
                std::size_t matches = 0;
                std::string current_input;
                for (const auto &character : prepared_characters.characters) {
                    if (selection.root && character.asset != *selection.root) {
                        continue;
                    }
                    for (const auto &skin : character.skins) {
                        if (skin.identity != selection.skin_identity) {
                            continue;
                        }
                        current_input = character.input_sha256;
                        const auto &pair =
                            selection.kind == CharacterKind::standard ? skin.previews.standard : skin.previews.variant;
                        if (pair && pair->head_asset_id == selection.head_asset_id &&
                            pair->body_asset_id == selection.body_asset_id) {
                            ++matches;
                        }
                    }
                }
                if (!current_input.empty() && current_input != selection.roster_input_sha256) {
                    failure = {
                        "character_source_changed", "Character definition input differs from the frozen selection"};
                    return false;
                }
                if (matches != 1) {
                    failure = {matches > 1 ? "character_relation_ambiguous" : "character_pair_mismatch",
                        std::format("Character relation does not uniquely match: skin={} head={} body={} matches={}",
                            selection.skin_identity,
                            selection.head_asset_id,
                            selection.body_asset_id,
                            matches)};
                    return false;
                }
                body = std::move(body_entry.ref);
                head = std::move(head_entry.ref);
                output = std::move(prepared_characters);
                return true;
            }
            const catalog::Service &catalog;
            std::shared_ptr<cache::ICache> cpu_cache;
        };
        class Weapons final : public IWeapons {
            /** @brief 附件树与默认预览共享已经原生核验的配置及模型类别顺序。 */
            struct BaseConfiguration {
                WeaponSelection selection;
                WeaponAppearance appearance;
                WeaponOptions options;
                roster::WeaponConfigurationDetails details;
            };
            mutable iw_fastfile::ReadBuilds configurations;

        public:
            Weapons(const catalog::Service &catalog, std::shared_ptr<cache::ICache> cpu_cache)
                : catalog(catalog), cpu_cache(std::move(cpu_cache)) {}
            bool supports(const source::FormatIdentity &identity) const override {
                return identity == formats::format_descriptor().identity;
            }
            std::vector<std::string> root_types(const source::FormatIdentity &identity) const override {
                return supports(identity) ? std::vector<std::string>{"native:24:0000003d"} : std::vector<std::string>{};
            }
            bool read_asset(const source::SourceContext &installation,
                const asset::AssetRef &ref,
                composition::Weapons &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const RosterProgressSink &progress) const override {
                if (!validate(installation, operation_failure, stop)) {
                    return false;
                }

                if (ref.type_id != "native:24:0000003d") {
                    operation_failure = diagnostics::Failure{"unsupported_asset",
                        qcodex::localization::message(
                            "message.service.the_asset_has_no_corresponding_assembly_relationships")};
                    return false;
                }
                catalog::ReadSession view;
                if (!this->catalog.read_session(installation, view, operation_failure, stop)) {
                    return false;
                }
                const composition::RosterCache persistent(this->catalog,view,ref,"ff24.Weapons/1:"+installation.text_encoding,stop,"native:24:00000009","native:24:asset");
                if (persistent.restore(operation_output)) {
                    return true;
                }
                composition::Weapons result_input_value;
                if (!roster::weapons(
                        cpu_cache, installation, view, result_input_value, operation_failure, stop, progress, &ref)) {
                    return false;
                }
                auto result = std::move(result_input_value);
                for (auto &row : result.weapons) {
                    row.names.internal_name = row.display_name.value_or(row.family);
                }
                persistent.remember(result);
                operation_output = std::move(result);
                return true;
            }
            bool read(const source::SourceContext &installation,
                composition::Weapons &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const RosterProgressSink &progress) const override {
                if (!validate(installation, operation_failure, stop)) {
                    return false;
                }

                catalog::ReadSession view;
                if (!this->catalog.read_session(installation, view, operation_failure, stop)) {
                    return false;
                }
                composition::Weapons read_1_input_value;
                if (!roster::weapons(
                        cpu_cache, installation, view, read_1_input_value, operation_failure, stop, progress)) {
                    return false;
                }
                auto read_1 = std::move(read_1_input_value);
                operation_output = std::move(read_1);
                return true;
            }
            bool preview(const source::SourceContext &installation,
                const WeaponSelection &selection,
                const asset::ModelReadOptions &requested,
                ModelDocument &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const RosterProgressSink &progress) const override {
                if (!selection.validate(operation_failure)) {
                    return false;
                }

                if (selection.model_asset_ids.size() > 128) {
                    operation_failure = diagnostics::Failure{"invalid_selection",
                        qcodex::localization::message("message.service.weapon_component_count_limit_exceeded")};
                    return false;
                }
                if (selection.root) {
                    ModelDocument result;
                    if (!preview_configuration(installation,
                            WeaponConfiguration{selection, {}},
                            requested,
                            result,
                            operation_failure,
                            stop,
                            progress)) {
                        return false;
                    }
                    result.selection = selection;
                    operation_output = std::move(result);
                    return true;
                }
                composition::Weapons source;
                if (!read(installation, source, operation_failure, stop, progress)) {
                    return false;
                }
                const WeaponSelection *matched = nullptr;
                std::size_t matches = 0;
                for (const auto &weapon : source.weapons) {
                    if (selection.root && weapon.asset != *selection.root) {
                        continue;
                    }
                    const auto check = [&](const WeaponAppearance &appearance) {
                        if (appearance.selection == selection.blueprint_identity && appearance.preview) {
                            ++matches;
                            matched = &*appearance.preview;
                        }
                    };
                    if (weapon.default_appearance) {
                        check(*weapon.default_appearance);
                    }
                    for (const auto &variant : weapon.default_variants) {
                        check(variant);
                    }
                    for (const auto &bp : weapon.blueprints) {
                        check(bp);
                    }
                }
                if (matches == 1 && matched->roster_input_sha256 != selection.roster_input_sha256) {
                    operation_failure = {"weapon_source_changed",
                        std::format("Weapon input changed: blueprint={} expected={} current={}",
                            selection.blueprint_identity,
                            selection.roster_input_sha256,
                            matched->roster_input_sha256)};
                    return false;
                }
                if (matches != 1 || !matched || matched->model_asset_ids != selection.model_asset_ids ||
                    matched->mount_tags != selection.mount_tags ||
                    matched->assembly_source != selection.assembly_source) {
                    operation_failure = {matches > 1 ? "weapon_relation_ambiguous" : "weapon_relation_mismatch",
                        std::format("Weapon relation does not uniquely match: blueprint={} matches={}",
                            selection.blueprint_identity,
                            matches)};
                    return false;
                }
                if (!matched->root) {
                    operation_failure = {
                        "weapon_relation_mismatch", "Selected native weapon appearance has no definition root"};
                    return false;
                }
                auto rooted = selection;
                rooted.root = matched->root;
                ModelDocument result;
                if (!preview_configuration(installation,
                        WeaponConfiguration{std::move(rooted), {}},
                        requested,
                        result,
                        operation_failure,
                        stop,
                        progress)) {
                    return false;
                }
                result.selection = selection;
                operation_output = std::move(result);
                return true;
            }

            bool options(const source::SourceContext &installation,
                const WeaponSelection &selection,
                WeaponOptions &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const RosterProgressSink &) const override {
                WeaponAppearance appearance;
                return configuration(
                    installation, selection, {}, appearance, operation_output, operation_failure, stop);
            }
            bool preview_configuration(const source::SourceContext &installation,
                const WeaponConfiguration &selection,
                const asset::ModelReadOptions &options,
                ModelDocument &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const RosterProgressSink &progress) const override {
                if (selection.viewmodel || selection.dual_wield) {
                    operation_failure = {"first_person_models_unavailable", "没有已核验的第一人称武器模型字段"};
                    return false;
                }
                WeaponAppearance appearance;
                WeaponOptions available;
                roster::WeaponConfigurationDetails details;
                if (!selection.validate(operation_failure) ||
                    !configuration(installation,
                        selection.base,
                        selection.selections,
                        appearance,
                        available,
                        operation_failure,
                        stop,
                        nullptr,
                        &details)) {
                    return false;
                }
                if (!appearance.preview) {
                    operation_failure = {
                        "weapon_preview_unresolved", "FF24 selected attachment models are not all available"};
                    return false;
                }
                composition::Weapons source;
                source.lease = available.lease;
                std::vector<std::size_t> native_order;
                if (!roster::weapon_model_order(details, {}, native_order, operation_failure)) {
                    return false;
                }
                return load_models(installation,
                    *appearance.preview,
                    selection,
                    source,
                    options,
                    operation_output,
                    operation_failure,
                    stop,
                    native_order,progress);
            }

        private:
            bool configuration(const source::SourceContext &installation,
                const WeaponSelection &base,
                std::span<const WeaponSlotSelection> selections,
                WeaponAppearance &appearance,
                WeaponOptions &options,
                diagnostics::Failure &failure,
                std::stop_token stop,
                std::shared_ptr<const catalog_detail::LoadedSource> *native_input = nullptr,
                roster::WeaponConfigurationDetails *details = nullptr) const {
                if (!validate(installation, failure, stop) || !base.validate(failure)) {
                    return false;
                }
                if (!base.root) {
                    failure = {"weapon_selection_invalid",
                        "FF24 attachment configuration requires a complete weapon root reference"};
                    return false;
                }
                catalog::ReadSession view;
                catalog::CatalogEntry entry;
                if (!catalog.read_session(installation, view, failure, stop) ||
                    !view.asset(base.root->asset_id, entry, failure)) {
                    return false;
                }
                if (entry.ref != *base.root) {
                    failure = {"source_changed", "FF24 weapon root reference changed"};
                    return false;
                }
                std::string revision;
                database::DefinitionInputs inputs;
                if (!view.definition_revision(revision,inputs,failure)) {
                    return false;
                }
                auto frozen=base;
                frozen.display_name.clear();
                const auto key="ff24.weapon-options/1:"+revision+":"+base.root->asset_id+":"+base.blueprint_identity;
                const auto scope=io::path_scope(installation.dependency_root);
                const auto epoch=cpu_cache->generation(scope);
                std::optional<iw_fastfile::ReadBuilds::Read<BaseConfiguration>> build;
                if (!native_input && selections.empty()) {
                    build.emplace(configurations,key,epoch,stop);
                    if (!build->can_read(failure)) {
                        return false;
                    }
                    auto cached=build->value?build->value:cpu_cache->get<BaseConfiguration>(key,scope);
                    if (cached && cached->selection==frozen && cached->options.lease) {
                        if (!cached->options.lease->verify(failure)) {
                            return false;
                        }
                        appearance=cached->appearance;
                        options=cached->options;
                        if (details) {
                            *details=cached->details;
                        }
                        build->publish(cached);
                        return true;
                    }
                }
                compression::Oodle decoder;
                std::shared_ptr<const catalog_detail::LoadedSource> loaded;
                if (!compression::Oodle::open(decoder, failure, stop) ||
                    !catalog_detail::load_records(
                        cpu_cache, installation, *base.root, decoder, loaded, failure, stop)) {
                    return false;
                }
                WeaponAppearance original;
                WeaponOptions original_options;
                roster::WeaponConfigurationDetails original_details;
                if (!roster::weapon_configuration(*loaded,
                        view,
                        base,
                        {},
                        original,
                        original_options,
                        failure,
                        stop,
                        &original_details)) {
                    return false;
                }
                if (!original.preview) {
                    const auto blocked = std::ranges::find_if(original.parts, [](const auto &part) {
                        return part.diagnostic.has_value();
                    });
                    failure = blocked != original.parts.end()
                        ? diagnostics::Failure{blocked->diagnostic->code, blocked->diagnostic->message}
                        : diagnostics::Failure{"weapon_preview_unresolved",
                              "FF24 base selection has no complete native model configuration"};
                    return false;
                }
                if (original.preview->model_asset_ids != base.model_asset_ids ||
                    original.preview->mount_tags != base.mount_tags ||
                    (!base.model_references.empty() && original.preview->model_references != base.model_references) ||
                    original.preview->assembly_source != base.assembly_source) {
                    failure = {"weapon_relation_mismatch",
                        "FF24 base selection differs from its native weapon-owned relationship"};
                    return false;
                }
                if (selections.empty()) {
                    if (build && !stop.stop_requested()) {
                        auto cached=std::make_shared<const BaseConfiguration>(BaseConfiguration{std::move(frozen),original,original_options,original_details});
                        std::uint64_t cost=sizeof(BaseConfiguration)+original.parts.size()*1024;
                        for (const auto &slot:original_options.attachment_slots) {
                            cost+=sizeof(WeaponSlot)+slot.options.size()*512;
                        }
                        cpu_cache->retain(key,cached,cost,epoch,scope);
                        build->publish(cached);
                    }
                    appearance = std::move(original);
                    options = std::move(original_options);
                    if (native_input) {
                        *native_input = loaded;
                    }
                    if (details) {
                        *details = std::move(original_details);
                    }
                    return true;
                }
                if (!roster::weapon_configuration(
                        *loaded, view, base, selections, appearance, options, failure, stop, details)) {
                    return false;
                }
                if (native_input) {
                    *native_input = loaded;
                }
                return true;
            }
            bool load_models(const source::SourceContext &installation,
                const WeaponSelection &selection,
                ModelSource document_selection,
                const composition::Weapons &source,
                const asset::ModelReadOptions &requested,
                ModelDocument &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                std::span<const std::size_t> native_order, const RosterProgressSink &progress) const {
                catalog::ReadSession view;
                if (!this->catalog.read_session(installation, view, operation_failure, stop)) {
                    return false;
                }
                auto options = requested;
                options.lod = 0;
                std::vector<std::shared_ptr<const asset::SourceModel>> documents;
                for (std::size_t i = 0; i < selection.model_asset_ids.size(); ++i) {
                    if ((stop).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    catalog::CatalogEntry read_3;
                    if (!view.asset(selection.model_asset_ids[i], read_3, operation_failure)) {
                        return false;
                    }
                    const auto ref = std::move(read_3).ref;
                    if (!selection.model_references.empty() && selection.model_references[i] != ref) {
                        operation_failure = diagnostics::Failure{"source_changed",
                            qcodex::localization::message(
                                "message.weapon-service.weapon_part_source_reference_changed")};
                        return false;
                    }
                    if (progress) {
                        progress({"weapon.model",localization::message("message.weapon-service.read_weapon_model_parts"),i,selection.model_asset_ids.size()});
                    }
                    asset::SourceModel read_4;
                    if (!this->catalog.model(installation, ref, read_4, operation_failure, options, stop)) {
                        return false;
                    }
                    documents.push_back(std::make_shared<const asset::SourceModel>(std::move(read_4)));
                }
                composition::ModelDocument result_input_value;
                if (!roster::assemble_weapon(document_selection,
                        std::move(documents),
                        selection.mount_tags,
                        selection.display_name,
                        result_input_value,
                        operation_failure,
                        stop,
                        native_order)) {
                    return false;
                }
                auto result = std::move(result_input_value);
                for (const auto &receipt : source.sources) {
                    result.selection_leases.push_back(receipt.lease);
                }
                if (source.lease) {
                    result.selection_leases.push_back(source.lease);
                }
                if (!result.verify(operation_failure)) {
                    return false;
                }

                operation_output = std::move(result);
                return true;
            }
            const catalog::Service &catalog;
            std::shared_ptr<cache::ICache> cpu_cache;
        };
    } // namespace
    std::unique_ptr<composition::ICharacters> make_characters(const catalog::Service &catalog,
        const assets::SourceService &,
        std::filesystem::path,
        std::shared_ptr<cache::ICache> cpu_cache) {
        return std::make_unique<Characters>(catalog, std::move(cpu_cache));
    }
    std::unique_ptr<composition::IWeapons> make_weapons(const catalog::Service &catalog,
        const assets::SourceService &,
        std::filesystem::path,
        std::shared_ptr<cache::ICache> cpu_cache) {
        return std::make_unique<Weapons>(catalog, std::move(cpu_cache));
    }
    std::unique_ptr<composition::IDefinitions> make_definitions(
        const catalog::Service &catalog, std::shared_ptr<cache::ICache> cpu_cache) {
        return std::make_unique<Definitions>(catalog, std::move(cpu_cache));
    }

} // namespace qcodex::asset_readers::ff24
