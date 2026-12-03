#include <qcodex/cli/application.hpp>
#include "commands/composition/composition_graph.hpp"
#include <qcodex/io/path.hpp>
#include <qcodex/io/atomic_file.hpp>
#include <iostream>
#include <sstream>
#include "dispatch.hpp"
#include <qcodex/diagnostics/crash.hpp>

namespace qcodex::cli {

    int run_composition(Services &services,
        const CommandLine &request,
        std::ostream &output,
        std::ostream &errors,
        std::stop_token stop) {
        switch (request.command) {
        case Command::compose: {
            return qcodex::cli::run_composition_graph(errors, services, request, output, stop);
        }
        case Command::vm_sequence: {
            source::Registration registration_input_value;
            if (diagnostics::Failure registration_input_failure; !services.resource_library.inspect(
                    request.resource_id, registration_input_value, registration_input_failure, stop)) {
                return report_failure(errors, registration_input_failure);
            }
            auto registration = std::move(registration_input_value);
            qcodex::composition::VmSequence result_input_value;
            if (diagnostics::Failure result_input_failure; !services.offline_sequence.evaluate(
                    registration.installation, request.vm(), result_input_value, result_input_failure, stop)) {
                return report_failure(errors, result_input_failure);
            }
            auto result = std::move(result_input_value);
            if (diagnostics::Failure checked_failure;
                !qcodex::cli::write_offline_sequence(output, result, request.output, checked_failure, stop)) {
                return report_failure(errors, checked_failure);
            }
            return 0;
        }
        case Command::roster: {

            source::SourceContext installation;
            if (diagnostics::Failure installation_input_failure; !services.resolve_installation(request.location,
                    request.resource_id,
                    installation,
                    installation_input_failure,
                    stop,
                    request.text_encoding)) {
                return report_failure(errors, installation_input_failure);
            }
            const auto characters_types = services.characters.root_types(installation);
            const auto weapons_types = services.weapons.root_types(installation);
            if (request.asset_id.empty()) {
                auto query = request.query;
                query.type_ids = characters_types;
                query.type_ids.insert(query.type_ids.end(), weapons_types.begin(), weapons_types.end());
                if (query.type_ids.empty()) {
                    return report_failure(errors,
                        diagnostics::Failure{"unsupported_roster_build",
                            qcodex::localization::message(
                                "message.main.this_source_has_no_character_or_weapon_relationship_types")});
                }
                catalog::CatalogPage page_input_value;
                if (diagnostics::Failure page_input_failure;
                    !services.catalog.query(installation, page_input_value, page_input_failure, query, stop)) {
                    return report_failure(errors, page_input_failure);
                }
                auto page = std::move(page_input_value);
                std::ostringstream text;
                if (diagnostics::Failure checked_failure; !qcodex::cli::write_catalog(text, page, checked_failure)) {
                    return report_failure(errors, checked_failure);
                }
                const auto bytes = text.str();
                if (!request.output.empty()) {
                    if (diagnostics::Failure checked_failure; !qcodex::io::publish_new_atomically(request.output,
                            [&](const qcodex::io::StreamWriter &write, diagnostics::Failure &stream_failure) -> bool {
                        return write(std::as_bytes(std::span(bytes)), stream_failure);
                    },
                            checked_failure,
                            stop)) {
                        return report_failure(errors, checked_failure);
                    }
                }
                output << bytes;
                return 0;
            }
            catalog::CatalogEntry read_1_input_value;
            if (diagnostics::Failure read_1_input_failure; !services.catalog.asset(
                    installation, request.asset_id, read_1_input_value, read_1_input_failure, stop)) {
                return report_failure(errors, read_1_input_failure);
            }
            auto read_1 = std::move(read_1_input_value);
            const auto ref = std::move(read_1).ref;
            qcodex::composition::Characters characters;
            qcodex::composition::Weapons weapons;
            qcodex::asset::SourceDisplayNames names;
            if (std::ranges::find(characters_types, ref.type_id) != characters_types.end()) {
                composition::CharacterCustomization customization;
                for (const auto &[id, target] :
                    {std::pair{&request.roster().customization_profile, &customization.profile},
                        std::pair{&request.roster().viewhands, &customization.viewhands}}) {
                    if (id->empty()) {
                        continue;
                    }
                    catalog::CatalogEntry entry;
                    diagnostics::Failure failure;
                    if (!services.catalog.asset(installation, *id, entry, failure, stop)) {
                        return report_failure(errors, failure);
                    }
                    *target = std::move(entry.ref);
                }
                qcodex::composition::Characters read_2_input_value;
                if (diagnostics::Failure read_2_input_failure; !services.characters.read_asset(
                        installation, ref, customization, read_2_input_value, read_2_input_failure, stop)) {
                    return report_failure(errors, read_2_input_failure);
                }
                auto read_2 = std::move(read_2_input_value);
                characters = std::move(read_2);
                names.sources = characters.name_sources;
                names.lookups = characters.name_lookups;
                names.sources.push_back(static_cast<const qcodex::asset::SourceReceipt &>(characters));
                for (const auto &c : characters.characters) {
                    names.entries.push_back({c.asset, c.names});
                }
            } else if (std::ranges::find(weapons_types, ref.type_id) != weapons_types.end()) {
                if (!request.roster().customization_profile.empty() || !request.roster().viewhands.empty()) {
                    return report_failure(
                        errors, {"invalid_selection", "Character customization options require a character root"});
                }
                qcodex::composition::Weapons read_3_input_value;
                if (diagnostics::Failure read_3_input_failure;
                    !services.weapons.read_asset(installation, ref, read_3_input_value, read_3_input_failure, stop)) {
                    return report_failure(errors, read_3_input_failure);
                }
                auto read_3 = std::move(read_3_input_value);
                weapons = std::move(read_3);
                names.sources = weapons.sources;
                names.lookups = weapons.name_lookups;
                for (const auto &row : weapons.weapons) {
                    names.entries.push_back({row.asset, row.names});
                }
            } else {
                return report_failure(errors,
                    diagnostics::Failure{"unsupported_asset",
                        qcodex::localization::message(
                            "message.main.the_selected_asset_has_no_character_or_weapon_assembly_relationships")});
            }

            bool names_changed;
            if (diagnostics::Failure checked_failure;
                !services.catalog.publish_display_names(installation, names, names_changed, checked_failure, stop)) {
                return report_failure(errors, checked_failure);
            }

            if (diagnostics::Failure checked_failure; !qcodex::cli::write_roster(
                    output, characters, weapons, request.resource_id, request.output, checked_failure, stop)) {
                return report_failure(errors, checked_failure);
            }
            return 0;
        }
        default:
            diagnostics::fatal("Command routed to the wrong CLI group");
        }
    }

} // namespace qcodex::cli
