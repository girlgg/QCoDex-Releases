#include "assembly_pane.hpp"
#include <qcodex/application/preview.hpp>
#include <qcodex/asset/display_name.hpp>
#include <qcodex/localization/catalog.hpp>
#include <imgui.h>
#include <algorithm>
#include <format>
#include <qcodex/application/notification.hpp>

namespace qcodex::desktop {
    namespace {
        bool matches(std::vector<std::string> types, const asset::AssetRef &ref) {
            return std::ranges::find(types, ref.type_id) != types.end();
        }

        composition::CharacterSelection character_selection(const composition::Characters &roster,
            const composition::Character &entry,
            const composition::CharacterSkin &skin,
            const composition::CharacterPair &pair,
            composition::CharacterKind kind,
            std::string_view name) {
            composition::CharacterSelection result;
            result.skin_identity = skin.identity;
            result.roster_input_sha256 = entry.input_sha256;
            result.head_asset_id = pair.head_asset_id;
            result.body_asset_id = pair.body_asset_id;
            result.display_name = name;
            result.kind = kind;
            result.root = entry.asset;
            result.customization = roster.customization;
            for (const auto &part : skin.components) {
                if (part.asset_id == pair.head_asset_id) {
                    result.head = part.asset;
                } else if (part.asset_id == pair.body_asset_id) {
                    result.body = part.asset;
                } else if (pair.auxiliary_asset_id && part.asset_id == pair.auxiliary_asset_id) {
                    result.auxiliary = part.asset;
                }
            }
            return result;
        }

        bool export_menu(std::string_view language) {
            if (!ImGui::BeginPopupContextItem()) {
                return false;
            }
            const bool chosen = ImGui::MenuItem(localization::translate("ui.ModelExport.submit", language).c_str());
            ImGui::EndPopup();
            return chosen;
        }

        struct TreeRow {
            bool open = false;
            bool activate = false;
        };

        TreeRow tree_row(const char *id,
            const std::string &name,
            const std::string &type,
            float height,
            unsigned &selected,
            bool branch,
            const std::function<void()> &menu = {},
            const std::string &detail = {}) {
            ImGui::TableNextRow(ImGuiTableRowFlags_None, height);
            ImGui::TableSetColumnIndex(0);
            ImGui::AlignTextToFramePadding();
            const auto key = ImGui::GetID(id);
            auto flags = ImGuiTreeNodeFlags_SpanAvailWidth |
                (selected == key ? ImGuiTreeNodeFlags_Selected : ImGuiTreeNodeFlags_None);
            flags |= branch ? (ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick)
                            : (ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen);
            const bool open = ImGui::TreeNodeEx(id, flags, "%s", name.c_str());
            if (ImGui::IsItemClicked()) {
                selected = key;
            }
            const bool activate = !branch &&
                ((ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) ||
                    (ImGui::IsItemFocused() && ImGui::IsKeyPressed(ImGuiKey_Enter)));
            if (menu) {
                menu();
            }
            ImGui::SetItemTooltip("%s", detail.empty() ? name.c_str() : detail.c_str());
            ImGui::TableSetColumnIndex(1);
            ImGui::AlignTextToFramePadding();
            ImGui::TextDisabled("%s", type.c_str());
            return {branch && open, activate};
        }

        /// @brief 仅显示原生配置的部件。名称只用于显示，打开时始终传递完整的冻结资产引用。
        void draw_part(const auto &part,
            std::string key,
            const std::string &type,
            std::string_view language,
            float height,
            unsigned &selected,
            const std::function<void(const asset::AssetRef &)> &open) {
            if (key.empty() && part.asset) {
                key = part.asset->native_key.value_or("");
            }
            if (!part.asset && (key.empty() || key == "0000000000000000" || key == "0x0000000000000000")) {
                return;
            }
            const auto label = asset::display_name(part.name && !part.name->empty() ? *part.name : key);
            const auto issue = part.asset ? localization::Text{}
                : part.diagnostic         ? part.diagnostic->message
                                          : localization::message("ui.AssemblyPane.unresolved_part");
            const auto detail = part.asset ? std::string{} : label + "\n" + localization::render(issue, language);
            ImGui::PushID(&part);
            const auto row = tree_row("##part", label, type, height, selected, false, {}, detail);
            ImGui::PopID();
            if (row.activate) {
                if (part.asset) {
                    open(*part.asset);
                } else {
                    application::NotificationCenter::post(application::NotificationLevel::error, issue);
                }
            }
        }
    }

    AssemblyPane::AssemblyPane(const Services &services, Publish publish, Export export_model)
        : services(services), publish(std::move(publish)), export_model(std::move(export_model)),
          jobs(services.jobs, jobs::Lane::io) {}

    bool AssemblyPane::supports(const asset::AssetRef &ref) const {
        return is_character(ref) || matches(services.workspace.weapons.root_types(ref.identity), ref);
    }

    bool AssemblyPane::is_character(const asset::AssetRef &ref) const {
        return matches(services.workspace.characters.root_types(ref.identity), ref);
    }

    void AssemblyPane::open(source::Registration source, asset::AssetRef ref) {
        reading.cancel();
        naming.cancel();
        naming = {};
        opened_ref = ref;
        standalone_roster.reset();
        failure = {};
        registration = std::move(source);
        reading = start_read(*registration, ref, is_character(ref));
    }

    jobs::Task<AssemblyPane::Roster> AssemblyPane::start_read(
        const source::Registration &source, const asset::AssetRef &ref, bool character) {
        return jobs.launch("desktop.read-assembly",
            [catalog = &services.workspace.catalog, source = source.installation, ref, character](
                jobs::TaskContext &task) -> tasks::Result<Roster> {
            diagnostics::Failure failure;
            composition::BrowserPage page;
            if (!composition::read_browser_page(
                    *catalog, source, std::span(&ref, 1), page, failure, task.stop_token())) {
                return failure;
            }
            if (page.empty()) {
                return diagnostics::Failure{
                    "assembly_pending", localization::message("message.catalog-controller.preparing_assembly_rosters")};
            }
            auto &item = page.front();
            if (!item.error_code.empty()) {
                return diagnostics::Failure{item.error_code, item.error};
            }
            if (character) {
                composition::Characters value;
                value.characters = std::move(item.characters);
                value.customization = std::move(item.customization);
                return Roster(std::move(value));
            }
            composition::Weapons value;
            value.weapons = std::move(item.weapons);
            return Roster(std::move(value));
        });
    }

    void AssemblyPane::prepare(composition::ModelSource selection) {
        failure = {};
        publish(*registration, std::move(selection), failure);
    }

    void AssemblyPane::prepare_browser(const source::Registration &source, composition::ModelSource selection) {
        diagnostics::Failure issue;
        publish(source, std::move(selection), issue);
        if (!issue.code.empty() && issue.kind != diagnostics::FailureKind::cancelled) {
            application::NotificationCenter::post(application::NotificationLevel::error, issue.message);
        }
    }

    void AssemblyPane::poll() {
        if (reading.valid() && reading.ready()) {
            auto resolved = reading.get();
            reading = {};
            if (resolved) {
                standalone_roster = std::move(resolved).value();
            } else {
                failure = resolved.error();
            }
        }
        if (naming.valid() && naming.ready()) {
            auto result = naming.get();
            naming = {};
            if (result && standalone_roster) {
                merge_names(*standalone_roster, result.value());
            } else if (!result) {
                failure = result.error();
            }
        }
    }

    void AssemblyPane::refresh_names(const source::Registration *) {
        if (standalone_roster && registration && opened_ref && !reading.valid()) {
            naming.cancel();
            naming = start_read(*registration, *opened_ref, is_character(*opened_ref));
        }
    }

    void AssemblyPane::merge_names(Roster &target, const Roster &source) {
        std::visit([&](auto &previous) {
            using T = std::remove_cvref_t<decltype(previous)>;
            const auto *current = std::get_if<T>(&source);
            if (!current) {
                return;
            }
            const auto merge_parts = [](auto &parts, const auto &named_parts) {
                for (auto &part : parts) {
                    const auto named = std::ranges::find_if(named_parts, [&](const auto &value) {
                        return value.slot == part.slot && value.reference == part.reference &&
                            value.asset == part.asset;
                    });
                    if (named != named_parts.end()) {
                        part.name = named->name;
                    }
                }
            };
            if constexpr (std::same_as<T, composition::Characters>) {
                for (auto &entry : previous.characters) {
                    const auto named =
                        std::ranges::find(current->characters, entry.asset, &composition::Character::asset);
                    if (named == current->characters.end()) {
                        continue;
                    }
                    entry.names = named->names;
                    entry.display_name = named->display_name;
                    for (auto &skin : entry.skins) {
                        const auto label =
                            std::ranges::find(named->skins, skin.identity, &composition::CharacterSkin::identity);
                        if (label != named->skins.end()) {
                            skin.names = label->names;
                            skin.name = label->name;
                            merge_parts(skin.components, label->components);
                        }
                    }
                }
                previous.name_sources = current->name_sources;
            } else {
                const auto merge_appearance = [&](auto &appearance, const auto &named) {
                    if (appearance.selection == named.selection) {
                        appearance.name = named.name;
                        merge_parts(appearance.parts, named.parts);
                    }
                };
                const auto merge_appearances = [&](auto &appearances, const auto &named) {
                    for (auto &appearance : appearances) {
                        const auto label =
                            std::ranges::find(named, appearance.selection, &composition::WeaponAppearance::selection);
                        if (label != named.end()) {
                            merge_appearance(appearance, *label);
                        }
                    }
                };
                for (auto &entry : previous.weapons) {
                    const auto named = std::ranges::find(current->weapons, entry.asset, &composition::Weapon::asset);
                    if (named == current->weapons.end()) {
                        continue;
                    }
                    entry.names = named->names;
                    entry.display_name = named->display_name;
                    if (entry.default_appearance && named->default_appearance) {
                        merge_appearance(*entry.default_appearance, *named->default_appearance);
                    }
                    merge_appearances(entry.default_variants, named->default_variants);
                    merge_appearances(entry.blueprints, named->blueprints);
                }
            }
            previous.name_dictionary = current->name_dictionary;
            previous.name_lookups = current->name_lookups;
        }, target);
    }

    void AssemblyPane::draw_characters(const composition::Characters &roster, std::string_view language) {
        for (const auto &entry : roster.characters) {
            const auto caption =
                asset::preferred_display_name(entry.names, entry.display_name.value_or(entry.identity), language);
            ImGui::PushID(entry.identity.c_str());
            if (ImGui::TreeNode("##character", "%s", caption.c_str())) {
                for (const auto &skin : entry.skins) {
                    ImGui::PushID(skin.identity.c_str());
                    const auto name =
                        asset::preferred_display_name(skin.names, skin.name.value_or(skin.identity), language);
                    ImGui::TextUnformatted(name.c_str());
                    const auto choose = [&](const composition::CharacterPair &pair, composition::CharacterKind kind) {
                        const auto chosen = services.workspace.characters.next_preview(entry.asset, skin, pair);
                        prepare(character_selection(roster, entry, skin, chosen, kind, name));
                    };
                    if (skin.previews.standard) {
                        if (ImGui::SmallButton(
                                localization::translate("ui.AssemblyPane.full_character", language).c_str())) {
                            choose(*skin.previews.standard, composition::CharacterKind::standard);
                        }
                    }
                    if (skin.previews.variant) {
                        if (skin.previews.standard) {
                            ImGui::SameLine();
                        }
                        if (ImGui::SmallButton(
                                localization::translate("ui.Workspace.variant_assembly", language).c_str())) {
                            choose(*skin.previews.variant, composition::CharacterKind::variant);
                        }
                    }
                    ImGui::PopID();
                }
                ImGui::TreePop();
            }
            ImGui::PopID();
        }
    }

    void AssemblyPane::draw_weapons(const composition::Weapons &roster, std::string_view language) {
        for (const auto &weapon : roster.weapons) {
            const auto caption =
                asset::preferred_display_name(weapon.names, weapon.display_name.value_or(weapon.family), language);
            ImGui::PushID(weapon.asset.asset_id.c_str());
            if (ImGui::TreeNode("##weapon", "%s", caption.c_str())) {
                const auto draw = [&](const composition::WeaponAppearance &appearance) {
                    const auto label =
                        appearance.name ? localization::render(*appearance.name, language) : appearance.selection;
                    ImGui::BeginDisabled(!appearance.preview);
                    if (ImGui::Selectable(label.c_str()) && appearance.preview) {
                        auto selection = *appearance.preview;
                        selection.display_name = caption;
                        prepare(std::move(selection));
                    }
                    ImGui::EndDisabled();
                };
                if (weapon.default_appearance) {
                    draw(*weapon.default_appearance);
                }
                for (const auto &variant : weapon.default_variants) {
                    draw(variant);
                }
                for (const auto &blueprint : weapon.blueprints) {
                    draw(blueprint);
                }
                ImGui::TreePop();
            }
            ImGui::PopID();
        }
    }

    void AssemblyPane::set_browser_rows(composition::BrowserPage rows, std::string_view language) {
        browser_rows.clear();
        for (auto &item : rows) {
            auto &root = browser_rows[item.root.asset_id];
            if (!item.error_code.empty() && item.characters.empty() && item.weapons.empty()) {
                root.error = {item.error_code, std::move(item.error)};
            } else if (is_character(item.root)) {
                composition::Characters value;
                value.characters = std::move(item.characters);
                for (auto &character : value.characters) {
                    std::stable_partition(character.skins.begin(), character.skins.end(), [&](const auto &skin) {
                        const auto label =
                            asset::preferred_display_name(skin.names, skin.name.value_or(skin.identity), language);
                        return !label.empty() && label != skin.identity;
                    });
                }
                value.customization = std::move(item.customization);
                root.roster = std::move(value);
            } else {
                composition::Weapons value;
                value.weapons = std::move(item.weapons);
                for (auto &weapon : value.weapons) {
                    const auto named = [&](const composition::WeaponAppearance &appearance) {
                        if (!appearance.name) {
                            return false;
                        }
                        const auto label = localization::render(*appearance.name, language);
                        return !label.empty() && label != appearance.selection;
                    };
                    std::stable_partition(weapon.default_variants.begin(), weapon.default_variants.end(), named);
                    std::stable_partition(weapon.blueprints.begin(), weapon.blueprints.end(), named);
                }
                root.roster = std::move(value);
                for (auto &slots : item.appearances) {
                    root.attachments.emplace(slots.selection, std::move(slots));
                }
            }
        }
    }

    void AssemblyPane::reset_browser() {
        browser_rows.clear();
        browser_selection = 0;
    }

    void AssemblyPane::draw_browser_row(const source::Registration &source,
        const catalog::CatalogEntry &entry,
        std::string_view language,
        float height,
        const std::function<void()> &root_menu,
        const std::function<void(const asset::AssetRef &)> &open_part) {
        const bool character = is_character(entry.ref);
        const auto name = asset::display_name(composition::browser_name(entry, language));
        const auto type =
            localization::translate(character ? "ui.AssemblyPane.character" : "ui.AssemblyPane.weapon", language);
        ImGui::PushID(entry.ref.asset_id.c_str());
        if (tree_row("##root", name, type, height, browser_selection, true, root_menu).open) {
            const auto found = browser_rows.find(entry.ref.asset_id);
            if (found == browser_rows.end()) {
                tree_row("##incomplete",
                    localization::translate("ui.AssemblyPane.index_incomplete", language),
                    {},
                    height,
                    browser_selection,
                    false);
                ImGui::TreePop();
                ImGui::PopID();
                return;
            }
            auto &root = found->second;
            if (!root.error.code.empty()) {
                tree_row("##error",
                    localization::render(root.error.message, language),
                    {},
                    height,
                    browser_selection,
                    false);
            } else if (root.roster) {
                std::visit([&](const auto &value) {
                    bool empty = false;
                    if constexpr (std::same_as<std::remove_cvref_t<decltype(value)>, composition::Characters>) {
                        empty = std::ranges::all_of(value.characters, [](const auto &character) {
                            return character.skins.empty();
                        });
                        draw_browser_characters(value, source, language, height, open_part);
                        for (const auto &id : entry.assembly_sources) {
                            const auto other = browser_rows.find(id);
                            if (other == browser_rows.end() || !other->second.roster) {
                                continue;
                            }
                            const auto *additional = std::get_if<composition::Characters>(&*other->second.roster);
                            if (additional) {
                                ImGui::PushID(id.c_str());
                                draw_browser_characters(*additional, source, language, height, open_part);
                                ImGui::PopID();
                            }
                        }
                    } else {
                        empty = std::ranges::all_of(value.weapons, [](const auto &weapon) {
                            return !weapon.default_appearance && weapon.default_variants.empty() &&
                                weapon.blueprints.empty();
                        });
                        draw_browser_weapons(value, source, root, language, height, open_part);
                    }
                    if (empty && value.blocked.empty()) {
                        tree_row("##empty",
                            localization::translate(
                                "ui.AssemblyPane.this_asset_has_no_available_assembly_relationships", language),
                            {},
                            height,
                            browser_selection,
                            false);
                    }
                    for (const auto &blocked : value.blocked) {
                        ImGui::PushID(&blocked);
                        tree_row("##blocked",
                            localization::render(blocked.reason, language),
                            {},
                            height,
                            browser_selection,
                            false);
                        ImGui::PopID();
                    }
                }, *root.roster);
            }
            ImGui::TreePop();
        }
        ImGui::PopID();
    }

    void AssemblyPane::draw_browser_characters(const composition::Characters &roster,
        const source::Registration &source,
        std::string_view language,
        float height,
        const std::function<void(const asset::AssetRef &)> &open_part) {
        const auto skin_type = localization::translate("ui.AssemblyPane.skin", language);
        const auto model_type = localization::translate("ui.AssemblyPane.model", language);
        const auto part_type = localization::translate("ui.AssemblyPane.part", language);
        for (const auto &entry : roster.characters) {
            ImGui::PushID(entry.identity.c_str());
            for (const auto &skin : entry.skins) {
                ImGui::PushID(skin.identity.c_str());
                const auto name =
                    asset::preferred_display_name(skin.names, skin.name.value_or(skin.identity), language);
                if (tree_row("##skin", name, skin_type, height, browser_selection, true).open) {
                    const auto draw_pair =
                        [&](const char *id, const char *label, const auto &pair, composition::CharacterKind kind) {
                        if (!pair) {
                            return;
                        }
                        const auto title = localization::translate(label, language);
                        bool exporting = false;
                        const auto row = tree_row(id, title, model_type, height, browser_selection, false, [&] {
                            exporting = export_menu(language);
                        });
                        if (exporting || row.activate) {
                            const auto chosen = exporting
                                ? *pair
                                : services.workspace.characters.next_preview(entry.asset, skin, *pair);
                            auto selection = character_selection(roster, entry, skin, chosen, kind, name);
                            if (exporting) {
                                application::AssemblySelection item{entry.asset, {}, name + "_" + title};
                                auto &request = item.request;
                                request.resource_id = source.id;
                                request.root = entry.asset.asset_id;
                                request.require_assembly = true;
                                request.operator_ref = entry.identity;
                                request.skin = skin.identity;
                                request.character_kind = kind;
                                request.character_head = selection.head;
                                request.character_body = selection.body;
                                request.character_customization = selection.customization;
                                export_model(source.installation, std::move(item));
                            } else {
                                prepare_browser(source, std::move(selection));
                            }
                        }
                    };
                    draw_pair("##standard",
                        "ui.AssemblyPane.full_character",
                        skin.previews.standard,
                        composition::CharacterKind::standard);
                    draw_pair("##variant",
                        "ui.Workspace.variant_assembly",
                        skin.previews.variant,
                        composition::CharacterKind::variant);
                    for (const auto &part : skin.components) {
                        if (!part.asset) {
                            continue;
                        }
                        draw_part(part,
                            part.reference ? std::format("{:016x}", *part.reference) : std::string{},
                            part_type,
                            language,
                            height,
                            browser_selection,
                            open_part);
                    }
                    ImGui::TreePop();
                }
                ImGui::PopID();
            }
            ImGui::PopID();
        }
    }

    void AssemblyPane::draw_browser_weapons(const composition::Weapons &roster,
        const source::Registration &source,
        BrowserRoot &root,
        std::string_view language,
        float height,
        const std::function<void(const asset::AssetRef &)> &open_part) {
        const auto appearance_type = localization::translate("ui.AssemblyPane.composition", language);
        const auto part_type = localization::translate("ui.AssemblyPane.part", language);
        for (const auto &entry : roster.weapons) {
            const auto caption =
                asset::preferred_display_name(entry.names, entry.display_name.value_or(entry.family), language);
            ImGui::PushID(entry.asset.asset_id.c_str());
            const auto draw_appearance = [&](const composition::WeaponAppearance &appearance) {
                ImGui::PushID(appearance.selection.c_str());
                const auto label =
                    appearance.name ? localization::render(*appearance.name, language) : appearance.selection;
                const bool has_children = appearance.preview || !appearance.parts.empty();
                if (tree_row("##appearance", label, appearance_type, height, browser_selection, has_children).open) {
                    if (appearance.preview) {
                        bool exporting = false;
                        const auto row = tree_row("##model",
                            label,
                            localization::translate("ui.AssemblyPane.model", language),
                            height,
                            browser_selection,
                            false,
                            [&] {
                            exporting = export_menu(language);
                        });
                        if (exporting) {
                            application::AssemblySelection item{entry.asset, {}, caption + "_" + label};
                            auto &request = item.request;
                            request.resource_id = source.id;
                            request.root = entry.asset.asset_id;
                            request.require_assembly = true;
                            request.weapon = entry.family;
                            request.blueprint = composition::BlueprintRequest{{}, appearance.selection};
                            request.weapon_models = appearance.preview->model_references;
                            export_model(source.installation, std::move(item));
                        } else if (row.activate) {
                            auto selection = *appearance.preview;
                            selection.display_name = caption;
                            prepare_browser(source, std::move(selection));
                        }
                    }
                    for (const auto &part : appearance.parts) {
                        draw_part(part, part.reference, part_type, language, height, browser_selection, open_part);
                    }
                    if (appearance.preview) {
                        const auto slots = root.attachments.find(appearance.selection);
                        if (slots != root.attachments.end()) {
                            draw_attachment_slots(appearance, source, slots->second, language, height);
                        }
                    }
                    ImGui::TreePop();
                }
                ImGui::PopID();
            };
            if (entry.default_appearance) {
                draw_appearance(*entry.default_appearance);
            }
            for (const auto &variant : entry.default_variants) {
                draw_appearance(variant);
            }
            for (const auto &blueprint : entry.blueprints) {
                draw_appearance(blueprint);
            }
            ImGui::PopID();
        }
    }

    void AssemblyPane::draw_attachment_slots(const composition::WeaponAppearance &appearance,
        const source::Registration &source,
        const composition::AppearanceSlots &read,
        std::string_view language,
        float height) {
        if (!read.error_code.empty()) {
            tree_row("##attachments-state",
                localization::render(read.error, language),
                {},
                height,
                browser_selection,
                false);
            return;
        }
        const auto attachment = localization::translate("ui.AssemblyPane.attachment", language);
        const auto selected = localization::translate("ui.AssemblyPane.selected", language);
        for (const auto &slot : read.slots) {
            ImGui::PushID(slot.id.c_str());
            if (tree_row("##slot",
                    localization::render(slot.label, language),
                    attachment,
                    height,
                    browser_selection,
                    !slot.options.empty())
                    .open) {
                for (const auto &option : slot.options) {
                    if (tree_row(option.id.c_str(),
                            localization::render(option.label, language),
                            option.id == slot.selected ? selected : attachment,
                            height,
                            browser_selection,
                            false)
                            .activate &&
                        !slot.unavailable && !option.unavailable) {
                        composition::WeaponConfiguration selection;
                        selection.base = *appearance.preview;
                        for (const auto &other : read.slots) {
                            selection.selections.push_back(
                                {other.id, other.id == slot.id ? option.id : other.selected});
                        }
                        prepare_browser(source, std::move(selection));
                    }
                }
                ImGui::TreePop();
            }
            ImGui::PopID();
        }
    }

    void AssemblyPane::draw(std::string_view language) {
        if (!failure.code.empty()) {
            ImGui::TextWrapped("%s", localization::render(failure.message, language).c_str());
        }
        if (reading.valid()) {
            ImGui::TextUnformatted(localization::translate("ui.AssemblyPane.reading_relationships", language).c_str());
            if (ImGui::Button(localization::translate("ui.CharactersPane.cancel", language).c_str())) {
                reading.cancel();
            }
        }
        if (standalone_roster) {
            std::visit([&](const auto &entries) {
                for (const auto &blocked : entries.blocked) {
                    ImGui::TextWrapped("%s", localization::render(blocked.reason, language).c_str());
                    ImGui::TextWrapped("%s", localization::render(blocked.recovery, language).c_str());
                }
                if constexpr (std::same_as<std::remove_cvref_t<decltype(entries)>, composition::Characters>) {
                    draw_characters(entries, language);
                } else {
                    draw_weapons(entries, language);
                }
            }, *standalone_roster);
        }
    }
}
