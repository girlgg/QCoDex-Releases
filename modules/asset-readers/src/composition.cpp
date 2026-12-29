#include <qcodex/localization/message.hpp>
#include <qcodex/asset_readers/composition.hpp>
#include <qcodex/asset_readers/ff24/composition.hpp>
#include <qcodex/asset_readers/ff25/composition.hpp>
#include <algorithm>
#include <qcodex/assets/source_service.hpp>
namespace qcodex::asset_readers {
    namespace {
        template<class T>
        bool select(const std::vector<std::unique_ptr<T>> &providers,
            const source::FormatIdentity &identity,
            const T *&selected,
            diagnostics::Failure &failure) {
            for (const auto &provider : providers) {
                if (provider->supports(identity)) {
                    selected = provider.get();
                    return true;
                }
            }
            failure = diagnostics::Failure{"unsupported_roster_build",
                qcodex::localization::message("message.composition.the_current_game_build_has_no_composition_service")};
            return false;
        }
        class Definitions final : public composition::IDefinitions {
        public:
            Definitions(const catalog::Service &catalog,
                database::AssetRepository &artifacts,
                const assets::SourceService &sources,
                std::shared_ptr<cache::ICache> memory,
                std::shared_ptr<const ff25::ModelLayouts> layouts)
                : sources(sources), ff24(ff24::make_definitions(catalog, memory)),
                  ff25(ff25::make_definitions(catalog, artifacts, sources, std::move(memory), std::move(layouts))) {}
            bool supports(const source::FormatIdentity &identity) const override {
                return ff24->supports(identity) || ff25->supports(identity);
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
                const source::SourceContext *member;
                if (!sources.context(game, targets.front(), member, failure, stop)) {
                    return false;
                }
                const auto &ref = targets.front();
                for (const auto &target : targets) {
                    if (target.identity != ref.identity || target.source_id != ref.source_id ||
                        target.object_key != ref.object_key) {
                        failure = {"invalid_input", "Definition batch contains multiple sources"};
                        return false;
                    }
                }
                if (ff24->supports(member->identity)) {
                    return ff24->open(*member, targets, output, failure, stop);
                }
                if (ff25->supports(member->identity)) {
                    return ff25->open(*member, targets, output, failure, stop);
                }
                failure = {"unsupported_roster_build", "This source has no definition reader"};
                return false;
            }

        private:
            const assets::SourceService &sources;
            std::unique_ptr<composition::IDefinitions> ff24, ff25;
        };
        class Characters final : public composition::ICharacters {
        public:
            Characters(const catalog::Service &catalog,
                const assets::SourceService &sources,
                const std::filesystem::path &cache,
                std::shared_ptr<cache::ICache> memory,
                std::shared_ptr<const ff25::ModelLayouts> layouts)
                : sources(sources) {
                const auto ff24_cache = memory;
                this->providers.push_back(asset_readers::ff25::make_characters(
                    catalog, sources, cache / L"native" / L"rosters", std::move(memory), std::move(layouts)));
                this->providers.push_back(
                    asset_readers::ff24::make_characters(catalog, sources, cache / L"native" / L"rosters", ff24_cache));
            }
            bool supports(const source::FormatIdentity &identity) const override {
                return std::ranges::any_of(this->providers, [&](const auto &provider) {
                    return provider->supports(identity);
                });
            }
            std::vector<std::string> root_types(const source::FormatIdentity &identity) const override {
                for (const auto &provider : this->providers) {
                    if (provider->supports(identity)) {
                        return provider->root_types(identity);
                    }
                }
                return {};
            }
            composition::CharacterPair next_preview(const asset::AssetRef &root,
                const composition::CharacterSkin &skin,
                const composition::CharacterPair &pair) const override {
                for (const auto &provider : providers) {
                    if (provider->supports(root.identity)) {
                        return provider->next_preview(root, skin, pair);
                    }
                }
                return pair;
            }
            bool read_asset(const source::SourceContext &game,
                const asset::AssetRef &ref,
                composition::Characters &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const composition::RosterProgressSink &progress) const override {
                const source::SourceContext *member;
                if (!sources.context(game, ref, member, operation_failure, stop)) {
                    return false;
                }
                const composition::ICharacters *read_1;
                if (!select(this->providers, member->identity, read_1, operation_failure)) {
                    return false;
                }
                return (*read_1).read_asset(*member, ref, operation_output, operation_failure, stop, progress);
            }
            bool read_asset(const source::SourceContext &game,
                const asset::AssetRef &ref,
                const composition::CharacterCustomization &customization,
                composition::Characters &output,
                diagnostics::Failure &failure,
                std::stop_token stop,
                const composition::RosterProgressSink &progress) const override {
                const source::SourceContext *member;
                if (!sources.context(game, ref, member, failure, stop)) {
                    return false;
                }
                const composition::ICharacters *provider;
                if (!select(providers, member->identity, provider, failure)) {
                    return false;
                }
                return provider->read_asset(*member, ref, customization, output, failure, stop, progress);
            }
            bool read(const source::SourceContext &game,
                std::string_view root,
                composition::Characters &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const composition::RosterProgressSink &progress) const override {
                const composition::ICharacters *read_1;
                if (!select(this->providers, game.identity, read_1, operation_failure)) {
                    return false;
                }
                return (*read_1).read(game, root, operation_output, operation_failure, stop, progress);
            }
            bool preview(const source::SourceContext &game,
                const composition::CharacterSelection &selection,
                const asset::ModelReadOptions &options,
                composition::ModelDocument &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const composition::RosterProgressSink &progress) const override {
                const source::SourceContext *member = &game;
                if (selection.root && !sources.context(game, *selection.root, member, operation_failure, stop)) {
                    return false;
                }
                const composition::ICharacters *read_1;
                if (!select(this->providers, member->identity, read_1, operation_failure)) {
                    return false;
                }
                return (*read_1).preview(
                    *member, selection, options, operation_output, operation_failure, stop, progress);
            }
            bool geometry_preview(const source::SourceContext &game,
                const composition::CharacterSelection &selection,
                const asset::ModelReadOptions &options,
                composition::ModelDocument &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const composition::RosterProgressSink &progress) const override {
                const source::SourceContext *member = &game;
                if (selection.root && !sources.context(game, *selection.root, member, operation_failure, stop)) {
                    return false;
                }
                const composition::ICharacters *read_1;
                if (!select(this->providers, member->identity, read_1, operation_failure)) {
                    return false;
                }
                return (*read_1).geometry_preview(
                    *member, selection, options, operation_output, operation_failure, stop, progress);
            }

        private:
            const assets::SourceService &sources;
            std::vector<std::unique_ptr<composition::ICharacters>> providers;
        };
        class Weapons final : public composition::IWeapons {
        public:
            Weapons(const catalog::Service &catalog,
                const assets::SourceService &sources,
                const std::filesystem::path &cache,
                std::shared_ptr<cache::ICache> memory,
                std::shared_ptr<const ff25::ModelLayouts> layouts)
                : sources(sources) {
                const auto ff24_cache = memory;
                this->providers.push_back(asset_readers::ff25::make_weapons(
                    catalog, sources, cache / L"native" / L"rosters", std::move(memory), std::move(layouts)));
                this->providers.push_back(
                    asset_readers::ff24::make_weapons(catalog, sources, cache / L"native" / L"rosters", ff24_cache));
            }
            bool supports(const source::FormatIdentity &identity) const override {
                return std::ranges::any_of(this->providers, [&](const auto &provider) {
                    return provider->supports(identity);
                });
            }
            std::vector<std::string> root_types(const source::FormatIdentity &identity) const override {
                for (const auto &provider : this->providers) {
                    if (provider->supports(identity)) {
                        return provider->root_types(identity);
                    }
                }
                return {};
            }
            bool read_asset(const source::SourceContext &game,
                const asset::AssetRef &ref,
                composition::Weapons &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const composition::RosterProgressSink &progress) const override {
                const source::SourceContext *member;
                if (!sources.context(game, ref, member, operation_failure, stop)) {
                    return false;
                }
                const composition::IWeapons *read_1;
                if (!select(this->providers, member->identity, read_1, operation_failure)) {
                    return false;
                }
                return (*read_1).read_asset(*member, ref, operation_output, operation_failure, stop, progress);
            }
            bool read(const source::SourceContext &game,
                composition::Weapons &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const composition::RosterProgressSink &progress) const override {
                const composition::IWeapons *read_1;
                if (!select(this->providers, game.identity, read_1, operation_failure)) {
                    return false;
                }
                return (*read_1).read(game, operation_output, operation_failure, stop, progress);
            }
            bool preview(const source::SourceContext &game,
                const composition::WeaponSelection &selection,
                const asset::ModelReadOptions &options,
                composition::ModelDocument &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const composition::RosterProgressSink &progress) const override {
                const source::SourceContext *member = &game;
                if (selection.root && !sources.context(game, *selection.root, member, operation_failure, stop)) {
                    return false;
                }
                const composition::IWeapons *read_1;
                if (!select(this->providers, member->identity, read_1, operation_failure)) {
                    return false;
                }
                return (*read_1).preview(
                    *member, selection, options, operation_output, operation_failure, stop, progress);
            }
            bool geometry_preview(const source::SourceContext &game,
                const composition::WeaponSelection &selection,
                const asset::ModelReadOptions &options,
                composition::ModelDocument &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const composition::RosterProgressSink &progress) const override {
                const source::SourceContext *member = &game;
                if (selection.root && !sources.context(game, *selection.root, member, operation_failure, stop)) {
                    return false;
                }
                const composition::IWeapons *read_1;
                if (!select(this->providers, member->identity, read_1, operation_failure)) {
                    return false;
                }
                return (*read_1).geometry_preview(
                    *member, selection, options, operation_output, operation_failure, stop, progress);
            }

            bool options(const source::SourceContext &game,
                const composition::WeaponSelection &selection,
                composition::WeaponOptions &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const composition::RosterProgressSink &progress) const override {
                const source::SourceContext *member = &game;
                if (selection.root && !sources.context(game, *selection.root, member, operation_failure, stop)) {
                    return false;
                }
                const composition::IWeapons *read_1;
                if (!select(this->providers, member->identity, read_1, operation_failure)) {
                    return false;
                }
                return (*read_1).options(*member, selection, operation_output, operation_failure, stop, progress);
            }
            bool preview_configuration(const source::SourceContext &game,
                const composition::WeaponConfiguration &selection,
                const asset::ModelReadOptions &options,
                composition::ModelDocument &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const composition::RosterProgressSink &progress) const override {
                const source::SourceContext *member = &game;
                if (selection.base.root &&
                    !sources.context(game, *selection.base.root, member, operation_failure, stop)) {
                    return false;
                }
                const composition::IWeapons *read_1;
                if (!select(this->providers, member->identity, read_1, operation_failure)) {
                    return false;
                }
                return (*read_1).preview_configuration(
                    *member, selection, options, operation_output, operation_failure, stop, progress);
            }
            bool geometry_preview_configuration(const source::SourceContext &game,
                const composition::WeaponConfiguration &selection,
                const asset::ModelReadOptions &options,
                composition::ModelDocument &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const composition::RosterProgressSink &progress) const override {
                const source::SourceContext *member = &game;
                if (selection.base.root &&
                    !sources.context(game, *selection.base.root, member, operation_failure, stop)) {
                    return false;
                }
                const composition::IWeapons *read_1;
                if (!select(this->providers, member->identity, read_1, operation_failure)) {
                    return false;
                }
                return (*read_1).geometry_preview_configuration(
                    *member, selection, options, operation_output, operation_failure, stop, progress);
            }

        private:
            const assets::SourceService &sources;
            std::vector<std::unique_ptr<composition::IWeapons>> providers;
        };
        class Graph final : public composition::ICompositionGraph {
        public:
            Graph(const catalog::Service &catalog,
                const composition::ICharacters &characters,
                const composition::IWeapons &weapons,
                std::shared_ptr<cache::ICache> cpu_cache) {
                this->providers.push_back(asset_readers::ff25::make_composition_graph(catalog, characters, weapons));
                this->providers.push_back(asset_readers::ff24::make_composition_graph(catalog, std::move(cpu_cache)));
            }
            bool supports(const source::FormatIdentity &identity) const override {
                return std::ranges::any_of(this->providers, [&](const auto &provider) {
                    return provider->supports(identity);
                });
            }
            bool compose(const source::SourceContext &game,
                const composition::GraphRequest &request,
                composition::GraphSnapshot &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop) const override {
                const composition::ICompositionGraph *read_1;
                if (!select(this->providers, game.identity, read_1, operation_failure)) {
                    return false;
                }
                return (*read_1).compose(game, request, operation_output, operation_failure, stop);
            }

        private:
            std::vector<std::unique_ptr<composition::ICompositionGraph>> providers;
        };
    } // namespace
    std::unique_ptr<composition::ICharacters> make_characters(const catalog::Service &catalog,
        const assets::SourceService &sources,
        std::filesystem::path cache,
        std::shared_ptr<cache::ICache> memory,
        std::shared_ptr<const ff25::ModelLayouts> layouts) {
        return std::make_unique<Characters>(catalog, sources, cache, std::move(memory), std::move(layouts));
    }
    std::unique_ptr<composition::IWeapons> make_weapons(const catalog::Service &catalog,
        const assets::SourceService &sources,
        std::filesystem::path cache,
        std::shared_ptr<cache::ICache> memory,
        std::shared_ptr<const ff25::ModelLayouts> layouts) {
        return std::make_unique<Weapons>(catalog, sources, cache, std::move(memory), std::move(layouts));
    }
    std::unique_ptr<composition::ICompositionGraph> make_composition_graph(const catalog::Service &catalog,
        const composition::ICharacters &characters,
        const composition::IWeapons &weapons,
        std::shared_ptr<cache::ICache> cpu_cache) {
        return std::make_unique<Graph>(catalog, characters, weapons, std::move(cpu_cache));
    }
    std::unique_ptr<composition::IOfflineSequence> make_offline_sequence(const catalog::Service &c) {
        return ff25::make_offline_sequence(c);
    }
    std::unique_ptr<composition::IDefinitions> make_definitions(const catalog::Service &catalog,
        database::AssetRepository &artifacts,
        const assets::SourceService &sources,
        std::shared_ptr<cache::ICache> memory,
        std::shared_ptr<const ff25::ModelLayouts> layouts) {
        return std::make_unique<Definitions>(catalog, artifacts, sources, std::move(memory), std::move(layouts));
    }

} // namespace qcodex::asset_readers
