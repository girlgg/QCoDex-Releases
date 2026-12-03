#include <qcodex/application/sequences.hpp>
#include <qcodex/localization/message.hpp>
namespace qcodex::application {
    bool prepare_sequence_source(const sources::Library &games,
        const catalog::Service &catalog,
        const composition::ICharacters &characters,
        const composition::IWeapons &weapons,
        const SequenceSourceRequest &input,
        SequenceSource &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        SequenceSource prepared;
        auto *result = &prepared;
        source::Registration registered;
        if (!games.inspect(input.registration.id, registered, operation_failure, stop)) {
            return false;
        }
        if (registered.installation.identity != input.registration.installation.identity) {
            operation_failure = diagnostics::Failure{"identity_mismatch",
                qcodex::localization::message(
                    "message.additions.the_registered_build_for_the_addition_request_changed")};
            return false;
        }
        if (input.native) {
            catalog::CatalogEntry read_1;
            if (!catalog.asset(registered.installation, input.native->asset_id, read_1, operation_failure, stop)) {
                return false;
            }
            const auto ref = std::move(read_1).ref;
            if (ref != *input.native) {
                operation_failure = diagnostics::Failure{"source_changed",
                    qcodex::localization::message("message.additions.the_source_to_add_changed_select_it_again")};
                return false;
            }
            if (input.animation) {
                std::shared_ptr<const asset::SourceAnimation> read_2;
                if (!catalog.animation_shared(registered.installation, ref, read_2, operation_failure, {}, stop)) {
                    return false;
                }
                result->animation = std::move(read_2);
                result->label = result->animation->data.name.value_or(result->animation->data.animation.logical_key);
            } else {
                asset::ModelReadOptions options;
                options.lod = static_cast<std::uint32_t>(input.lod);
                std::shared_ptr<const asset::SourceModel> value;
                if (!catalog.model_shared(registered.installation, ref, value, operation_failure, options, stop)) {
                    return false;
                }
                result->model = std::move(value);
                result->label = result->model->model.name.value_or(result->model->model.logical_key);
            }
        } else {
            asset::ModelReadOptions options;
            composition::ModelDocument document;
            if (!std::visit([&](const auto &selection) -> bool {
                using T = std::decay_t<decltype(selection)>;
                if constexpr (std::is_same_v<T, composition::CharacterSelection>) {
                    options.lod = selection.lod;
                    qcodex::composition::ModelDocument read_1;
                    if (!characters.preview(
                            registered.installation, selection, options, read_1, operation_failure, stop)) {
                        return false;
                    }
                    document = std::move(read_1);
                    return true;

                } else if constexpr (std::is_same_v<T, composition::WeaponSelection>) {
                    qcodex::composition::ModelDocument read_2;
                    if (!weapons.preview(
                            registered.installation, selection, options, read_2, operation_failure, stop)) {
                        return false;
                    }
                    document = std::move(read_2);
                    return true;

                } else if constexpr (std::is_same_v<T, composition::WeaponConfiguration>) {
                    qcodex::composition::ModelDocument read_3;
                    if (!weapons.preview_configuration(
                            registered.installation, selection, options, read_3, operation_failure, stop)) {
                        return false;
                    }
                    document = std::move(read_3);
                    return true;

                } else {
                    options.lod = selection.lod;
                    catalog::CatalogEntry read_4;
                    if (!catalog.asset(registered.installation, selection.asset_id, read_4, operation_failure, stop)) {
                        return false;
                    }
                    const auto ref = std::move(read_4).ref;
                    std::shared_ptr<const asset::SourceModel> source;
                    if (!catalog.model_shared(registered.installation, ref, source, operation_failure, options, stop)) {
                        return false;
                    }
                    composition::ModelDocument value;
                    value.identity = source->identity;
                    value.selection = selection;
                    value.name = source->model.name.value_or(source->model.logical_key);
                    value.logical_key = source->model.logical_key;
                    value.parts.push_back({source, {}, {}});
                    document = std::move(value);
                    return true;
                }
            }, *input.composition)) {
                return false;
            }
            if (!document.verify(operation_failure)) {
                return false;
            }

            if (document.identity != registered.installation.identity) {
                operation_failure = diagnostics::Failure{"identity_mismatch",
                    qcodex::localization::message(
                        "message.additions.composition_sources_have_different_game_identities")};
                return false;
            }
            result->composition = std::make_shared<const composition::ModelDocument>(std::move(document));
            result->label = result->composition->name;
        }
        operation_output = std::move(prepared);
        return true;
    }
} // namespace qcodex::application
