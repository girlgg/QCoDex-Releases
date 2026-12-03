#include "output.hpp"
#include <qcodex/localization/message.hpp>
#include "commands/composition/roster.hpp"
#include <qcodex/sequences/library.hpp>
#include <qcodex/application/catalog.hpp>
#include <qcodex/io/atomic_file.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <format>
#include <ostream>

namespace qcodex::cli {
    CommandLine parse_roster(std::span<const std::string_view> arguments) {
        CommandLine out{Command::roster, {}};
        auto &customization = out.roster();
        for (std::size_t i = 1; i < arguments.size(); i += 2) {
            if (i + 1 == arguments.size()) {
                return CommandLine{
                    Command::invalid, qcodex::localization::message("message.roster.roster_options_require_values")};
            }
            const auto key = arguments[i];
            const auto value = arguments[i + 1];
            if (key == "--asset" && out.asset_id.empty()) {
                out.asset_id = value;
            } else if (key == "--customization-profile" && customization.customization_profile.empty() &&
                !value.empty()) {
                customization.customization_profile = value;
            } else if (key == "--viewhands" && customization.viewhands.empty() && !value.empty()) {
                customization.viewhands = value;
            } else if (key == "--source" && out.location.empty() && !value.empty()) {
                std::filesystem::path read_1;
                if (diagnostics::Failure read_1_input_failure; !io::decode_path(value, read_1, read_1_input_failure)) {
                    return invalid_arguments(read_1_input_failure);
                }
                out.location = std::move(read_1);
            } else if (key == "--resource" && out.resource_id.empty() && !value.empty()) {
                out.resource_id = value;
            } else if (key == "--encoding" && out.text_encoding.empty() && !value.empty()) {
                out.text_encoding = value;
            } else if (key == "--output" && out.output.empty() && !value.empty()) {
                std::filesystem::path read_2;
                if (diagnostics::Failure read_2_input_failure; !io::decode_path(value, read_2, read_2_input_failure)) {
                    return invalid_arguments(read_2_input_failure);
                }
                out.output = std::move(read_2);
            } else if (key == "--search" && out.query.text.empty()) {
                out.query.text = value;
            } else if (key == "--cursor" && !out.query.cursor) {
                out.query.cursor = value;
            } else {
                return CommandLine{Command::invalid,
                    qcodex::localization::message(
                        "message.roster.unknown_or_repeated_roster_option_use_asset_to_expand_one_catalog_occurrence")};
            }
        }
        if (out.location.empty() == out.resource_id.empty()) {
            return CommandLine{Command::invalid,
                qcodex::localization::message("message.roster.roster_requires_exactly_one_of_source_or_resource")};
        }
        if (out.asset_id.empty() &&
            (!customization.customization_profile.empty() || !customization.viewhands.empty())) {
            return {Command::invalid, "Roster customization requires an explicit character --asset"};
        }
        return out;
    }

}
namespace qcodex::cli::roster_records {
    using namespace composition;
    struct Diagnostic {
        std::string code, message;
    };
    /// @brief 显示文本的实际来源与完整条目序号，不作为资产或部件绑定标识。
    struct NameText {
        std::string text, key, source, input_sha256;
        std::uint64_t ordinal = 0;
    };
    struct Names {
        std::string internal_name;
        std::optional<NameText> chinese, english;
        std::optional<Diagnostic> chinese_error, english_error;
        std::vector<NameText> unbound;
    };
    struct Component {
        std::string slot, reference;
        std::optional<std::string> name, asset_id;
        std::string status;
        std::optional<Diagnostic> diagnostic;
        std::string evidence, provenance;
    };
    struct Identity {
        std::string provider, game, build;
    };
    /// @brief 序列模块已核验并完整编码的来源片段，直接嵌入选择信封，不在 CLI 解释私有载荷。
    struct Selection {
        std::string_view schema = "qcodex.preview-selection/1";
        std::string resource_id;
        Identity identity;
        glz::raw_json source;
    };
    struct CharacterSelections {
        std::optional<Selection> standard, variant;
    };
    struct Skin {
        std::string identity;
        std::optional<std::string> name;
        Names display_names;
        std::optional<std::uint32_t> array_index;
        bool default_for_gender = false;
        std::vector<Component> components;
        const CharacterPreviews *previews;
        CharacterSelections preview_selections;
        std::vector<Diagnostic> diagnostics;
    };
    struct CharacterRow {
        std::string identity;
        std::optional<std::string> display_name;
        Names display_names;
        std::optional<std::string> codename, gender;
        std::uint64_t ordinal = 0;
        std::optional<std::string> default_skin;
        std::vector<Skin> skins;
        std::vector<Diagnostic> diagnostics;
        std::string evidence;
    };
    struct PreviewBody {
        std::string resource_id, asset_id;
        std::uint32_t lod = 0;
        std::optional<std::uint32_t> mip;
        std::uint32_t max_edge = 0;
    };
    /// @brief 武器预览的原始模型次序和提供方载荷；借用值只在同步编码期间有效。
    struct WeaponPreview {
        PreviewBody body;
        std::string blueprint_identity, roster_input_sha256;
        const std::vector<std::string> *model_asset_ids, *mount_tags;
        std::string display_name;
        const asset::ProviderPayload *assembly_source;
    };
    struct Appearance {
        std::string selection;
        std::optional<std::string> name;
        std::vector<Component> parts;
        std::nullptr_t provenance = nullptr;
        std::optional<WeaponPreview> preview;
        std::optional<Selection> preview_selection;
        std::string origin;
    };
    struct WeaponRow {
        std::string family;
        std::optional<std::string> display_name;
        Names display_names;
        std::optional<std::string> classification;
        std::optional<Appearance> default_appearance;
        std::vector<Appearance> default_variants, blueprints;
        std::vector<Diagnostic> diagnostics;
        std::string evidence;
    };
    struct Blocked {
        std::string branch, reason, recovery;
    };
    struct Counts {
        std::uint64_t characters = 0, skins = 0, weapons = 0, blueprints = 0, resolved_components = 0,
                      unresolved_components = 0;
    };
    /// @brief 名单输出的固定信封，统计直接取自领域结果，不从编码后的 JSON 读回。
    struct Report {
        std::string_view schema = "qcodex.roster/1", status = "ok";
        std::uint32_t schema_version = 3;
        const std::string *input_sha256;
        std::vector<CharacterRow> characters;
        std::vector<WeaponRow> weapons;
        std::vector<Blocked> blocked;
        Counts counts;
        std::optional<application::AssetReferenceDescription> customization_profile, viewhands;
    };
    struct WriteOptions : serialization::JsonWriteOptions {
        std::uint8_t indentation_width = 2;
        constexpr WriteOptions() {
            prettify = true;
        }
    };
    const char *status(ComponentStatus value) {
        switch (value) {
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
        return "unresolved";
    }
    const char *evidence(RosterEvidence value) {
        return value == RosterEvidence::verified_hash_match ? "verified_hash_match" : "proven_body";
    }
    const char *slot(CharacterSlot value) {
        switch (value) {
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
        return "";
    }
    std::optional<Diagnostic> diagnostic(const std::optional<asset::DataDiagnostic> &value) {
        if (value) {
            return Diagnostic{value->code, localization::render(value->message, "en")};
        }
        return {};
    }
    std::vector<Diagnostic> diagnostics(const std::vector<asset::DataDiagnostic> &values) {
        std::vector<Diagnostic> result;
        for (const auto &value : values) {
            result.push_back({value.code, localization::render(value.message, "en")});
        }
        return result;
    }
    bool name_text(const std::optional<asset::DisplayNameText> &value,
        std::optional<NameText> &output,
        diagnostics::Failure &failure) {
        if (!value) {
            output.reset();
            return true;
        }
        NameText result{value->text, value->key, {}, value->input_sha256, value->ordinal};
        if (!io::encode_path(value->source, result.source, failure)) {
            return false;
        }
        output = std::move(result);
        return true;
    }
    bool names(const asset::DisplayNames &value, Names &output, diagnostics::Failure &failure) {
        Names result;
        result.internal_name = value.internal_name;
        if (!name_text(value.chinese, result.chinese, failure) || !name_text(value.english, result.english, failure)) {
            return false;
        }
        for (const auto &item : value.unbound) {
            std::optional<NameText> record;
            if (!name_text(item, record, failure)) {
                return false;
            }
            result.unbound.push_back(std::move(*record));
        }
        result.chinese_error = diagnostic(value.chinese_error);
        result.english_error = diagnostic(value.english_error);
        output = std::move(result);
        return true;
    }
    Component part(const CharacterComponent &value) {
        return {slot(value.slot),
            value.reference ? std::format("{:016x}", *value.reference) : std::string{},
            localization::render_optional(value.name, "en"),
            value.asset_id,
            status(value.status),
            diagnostic(value.diagnostic),
            evidence(value.evidence),
            value.provenance};
    }
    Component part(const WeaponComponent &value) {
        return {value.slot == WeaponPartSlot::weapon_right ? "weapon_right" : "attachment",
            value.reference,
            localization::render_optional(value.name, "en"),
            value.asset_id,
            status(value.status),
            diagnostic(value.diagnostic),
            evidence(value.evidence),
            value.provenance};
    }
    bool selection(const ModelSource &source,
        std::string_view registration,
        const source::FormatIdentity &identity,
        std::optional<Selection> &output,
        diagnostics::Failure &failure) {
        if (registration.empty()) {
            output.reset();
            return true;
        }
        Selection result;
        result.resource_id = registration;
        result.identity = {identity.provider_id, identity.family_id, identity.format_version};
        if (!sequence::canonical_source(source, result.source.str, failure)) {
            return false;
        }
        output = std::move(result);
        return true;
    }
    bool character_selections(const Character &character,
        const CharacterSkin &skin,
        std::string_view registration,
        const Characters &roster,
        CharacterSelections &output,
        diagnostics::Failure &failure) {
        const auto make = [&](const std::optional<CharacterPair> &pair,
                              CharacterKind kind,
                              std::optional<Selection> &selected) -> bool {
            if (!pair) {
                selected.reset();
                return true;
            }
            CharacterSelection value;
            value.skin_identity = skin.identity;
            value.root = character.asset;
            value.roster_input_sha256 = character.input_sha256;
            for (const auto &component : skin.components) {
                if (component.asset) {
                    if (component.asset_id == pair->head_asset_id) {
                        value.head = component.asset;
                    }
                    if (component.asset_id == pair->body_asset_id) {
                        value.body = component.asset;
                    }
                    if (component.asset_id == pair->auxiliary_asset_id) {
                        value.auxiliary = component.asset;
                    }
                }
            }
            value.head_asset_id = pair->head_asset_id;
            value.body_asset_id = pair->body_asset_id;
            value.kind = kind;
            value.customization = roster.customization;
            value.display_name = character.display_name.value_or(character.codename.value_or(character.identity)) +
                " · " + skin.name.value_or(skin.identity);
            return selection(value, registration, roster.identity, selected, failure);
        };
        CharacterSelections result;
        if (!make(skin.previews.standard, CharacterKind::standard, result.standard) ||
            !make(skin.previews.variant, CharacterKind::variant, result.variant)) {
            return false;
        }
        output = std::move(result);
        return true;
    }
    bool appearance(const WeaponAppearance &value,
        std::string_view registration,
        const source::FormatIdentity &identity,
        Appearance &output,
        diagnostics::Failure &failure) {
        Appearance result;
        result.selection = value.selection;
        result.name = localization::render_optional(value.name, "en");
        switch (value.origin) {
        case WeaponAppearanceOrigin::native_zero:
            result.origin = "native_zero";
            break;
        case WeaponAppearanceOrigin::default_equipment:
            result.origin = "default_equipment";
            break;
        case WeaponAppearanceOrigin::blueprint:
            result.origin = "blueprint";
            break;
        case WeaponAppearanceOrigin::unspecified:
            result.origin = "unspecified";
            break;
        }
        if (value.preview) {
            const auto &preview = *value.preview;
            if (preview.model_asset_ids.empty()) {
                failure = {"invalid_selection", "Weapon preview has no model source"};
                return false;
            }
            result.preview = WeaponPreview{{std::string(registration), preview.model_asset_ids.front(), 0, {}, 0},
                preview.blueprint_identity,
                preview.roster_input_sha256,
                &preview.model_asset_ids,
                &preview.mount_tags,
                preview.display_name,
                &preview.assembly_source};
            if (!selection(preview, registration, identity, result.preview_selection, failure)) {
                return false;
            }
        }
        for (const auto &component : value.parts) {
            result.parts.push_back(part(component));
        }
        output = std::move(result);
        return true;
    }
}
template<> struct glz::meta<qcodex::cli::roster_records::Appearance> {
    using T = qcodex::cli::roster_records::Appearance;
    static constexpr auto value = glz::object("selection",
        &T::selection,
        "name",
        &T::name,
        "parts",
        &T::parts,
        "provenance",
        &T::provenance,
        "preview",
        &T::preview,
        "preview_selection",
        &T::preview_selection,
        "origin",
        &T::origin);
};
template<> struct glz::meta<qcodex::cli::roster_records::WeaponRow> {
    using T = qcodex::cli::roster_records::WeaponRow;
    static constexpr auto value = glz::object("family",
        &T::family,
        "display_name",
        &T::display_name,
        "display_names",
        &T::display_names,
        "class",
        &T::classification,
        "default_appearance",
        &T::default_appearance,
        "default_variants",
        &T::default_variants,
        "blueprints",
        &T::blueprints,
        "diagnostics",
        &T::diagnostics,
        "evidence",
        &T::evidence);
};
namespace qcodex::cli {
    bool write_roster(std::ostream &output,
        const composition::Characters &characters,
        const composition::Weapons &weapons,
        std::string_view game,
        const std::filesystem::path &path,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        return output_result(output, operation_failure, [&](diagnostics::Failure &writer_failure) -> bool {
            namespace record = roster_records;
            record::Report result;
            result.input_sha256 = &characters.input_sha256;
            result.counts.characters = characters.characters.size();
            result.counts.weapons = weapons.weapons.size();
            if (characters.customization.profile) {
                application::AssetReferenceDescription profile;
                if (!application::describe_asset_reference(
                        *characters.customization.profile, profile, writer_failure)) {
                    return false;
                }
                result.customization_profile = std::move(profile);
            }
            if (characters.customization.viewhands) {
                application::AssetReferenceDescription hands;
                if (!application::describe_asset_reference(
                        *characters.customization.viewhands, hands, writer_failure)) {
                    return false;
                }
                result.viewhands = std::move(hands);
            }
            const auto count = [&](const auto &part) {
                if (part.asset_id) {
                    ++result.counts.resolved_components;
                } else {
                    ++result.counts.unresolved_components;
                }
            };
            for (const auto &character : characters.characters) {
                if (stop.stop_requested()) {
                    writer_failure = diagnostics::cancellation_failure();
                    return false;
                }
                record::CharacterRow row;
                row.identity = character.identity;
                row.display_name = character.display_name;
                if (!record::names(character.names, row.display_names, writer_failure)) {
                    return false;
                }
                row.codename = character.codename;
                row.gender = character.gender;
                row.ordinal = character.ordinal;
                row.default_skin = character.default_skin;
                row.diagnostics = record::diagnostics(character.diagnostics);
                row.evidence = record::evidence(character.evidence);
                for (const auto &skin : character.skins) {
                    ++result.counts.skins;
                    record::Skin value;
                    value.identity = skin.identity;
                    value.name = skin.name;
                    if (!record::names(skin.names, value.display_names, writer_failure) ||
                        !record::character_selections(
                            character, skin, game, characters, value.preview_selections, writer_failure)) {
                        return false;
                    }
                    value.array_index = skin.array_index;
                    value.default_for_gender = skin.default_for_gender;
                    value.previews = &skin.previews;
                    value.diagnostics = record::diagnostics(skin.diagnostics);
                    for (const auto &component : skin.components) {
                        count(component);
                        value.components.push_back(record::part(component));
                    }
                    row.skins.push_back(std::move(value));
                }
                result.characters.push_back(std::move(row));
            }
            for (const auto &weapon : weapons.weapons) {
                if (stop.stop_requested()) {
                    writer_failure = diagnostics::cancellation_failure();
                    return false;
                }
                record::WeaponRow row;
                row.family = weapon.family;
                row.display_name = weapon.display_name;
                if (!record::names(weapon.names, row.display_names, writer_failure)) {
                    return false;
                }
                row.classification = weapon.classification;
                row.diagnostics = record::diagnostics(weapon.diagnostics);
                row.evidence = record::evidence(weapon.evidence);
                const auto encode = [&](const auto &value, record::Appearance &encoded) -> bool {
                    for (const auto &part : value.parts) {
                        count(part);
                    }
                    return record::appearance(value, game, weapons.identity, encoded, writer_failure);
                };
                if (weapon.default_appearance) {
                    record::Appearance initial;
                    if (!encode(*weapon.default_appearance, initial)) {
                        return false;
                    }
                    row.default_appearance = std::move(initial);
                }
                for (const auto &variant : weapon.default_variants) {
                    record::Appearance encoded;
                    if (!encode(variant, encoded)) {
                        return false;
                    }
                    row.default_variants.push_back(std::move(encoded));
                }
                for (const auto &blueprint : weapon.blueprints) {
                    ++result.counts.blueprints;
                    record::Appearance encoded;
                    if (!encode(blueprint, encoded)) {
                        return false;
                    }
                    row.blueprints.push_back(std::move(encoded));
                }
                result.weapons.push_back(std::move(row));
            }
            for (const auto *branches : {&characters.blocked, &weapons.blocked}) {
                for (const auto &value : *branches) {
                    result.blocked.push_back({value.branch,
                        localization::render(value.reason, "en"),
                        localization::render(value.recovery, "en")});
                }
            }
            std::string data;
            if (const auto error = glz::write<record::WriteOptions{}>(result, data)) {
                writer_failure = {"invalid_output", glz::format_error(error, data)};
                return false;
            }
            if (const auto error = glz::validate_json(data)) {
                writer_failure = {"invalid_output", glz::format_error(error, data)};
                return false;
            }
            const auto verify = [&](diagnostics::Failure &failure) -> bool {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (characters.lease && !characters.lease->verify(failure)) {
                    return false;
                }
                return weapons.verify(failure);
            };
            if (!path.empty()) {
                if (!io::publish_new_atomically(
                        path, [&](const io::StreamWriter &write, diagnostics::Failure &failure) -> bool {
                    if (!write(std::as_bytes(std::span(data)), failure)) {
                        return false;
                    }
                    return verify(failure);
                }, writer_failure, stop)) {
                    return false;
                }
            }
            if (!verify(writer_failure)) {
                return false;
            }
            output << data << '\n';
            return true;
        });
    }
}
