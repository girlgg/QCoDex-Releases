#include "assembly_pane.hpp"
#include <qcodex/application/preview.hpp>
#include <qcodex/asset/display_name.hpp>
#include <qcodex/localization/catalog.hpp>
#include <imgui.h>
#include <algorithm>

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
            const std::function<void()> &menu = {}) {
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
            ImGui::SetItemTooltip("%s", name.c_str());
            ImGui::TableSetColumnIndex(1);
            ImGui::AlignTextToFramePadding();
            ImGui::TextDisabled("%s", type.c_str());
            return {branch && open, activate};
        }
    }

    AssemblyPane::AssemblyPane(const Services &services, Publish publish)
        : services(services), publish(std::move(publish)), jobs(services.jobs, jobs::Lane::io) {}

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
        previewing.cancel();
        previewing = {};
        standalone_roster.reset();
        failure = {};
        registration = std::move(source);
        reading = start_read(*registration, ref, is_character(ref));
    }

    jobs::Task<AssemblyPane::Roster> AssemblyPane::start_read(
        const source::Registration &source, const asset::AssetRef &ref, bool character) {
        return jobs.launch("desktop.read-assembly",
            [services = services.workspace, source = source.installation, ref, character](
                jobs::TaskContext &task) -> tasks::Result<Roster> {
            diagnostics::Failure failure;
            const auto stop = task.stop_token();
            if (character) {
                composition::Characters result;
                if (!services.characters.read_asset(source, ref, result, failure, stop)) {
                    return failure;
                }
                asset::SourceDisplayNames names;
                names.sources = result.name_sources;
                names.lookups = result.name_lookups;
                names.sources.push_back(static_cast<const asset::SourceReceipt &>(result));
                for (const auto &entry : result.characters) {
                    names.entries.push_back({entry.asset, entry.names});
                }
                bool changed;
                if (!services.catalog.publish_display_names(source, names, changed, failure, stop)) {
                    return failure;
                }
                return Roster(std::move(result));
            }
            composition::Weapons result;
            if (!services.weapons.read_asset(source, ref, result, failure, stop)) {
                return failure;
            }
            asset::SourceDisplayNames names;
            names.sources = result.sources;
            names.lookups = result.name_lookups;
            for (const auto &entry : result.weapons) {
                names.entries.push_back({entry.asset, entry.names});
            }
            bool changed;
            if (!services.catalog.publish_display_names(source, names, changed, failure, stop)) {
                return failure;
            }
            return Roster(std::move(result));
        });
    }

    void AssemblyPane::prepare(composition::ModelSource selection) {
        previewing.cancel();
        failure = {};
        previewing = start_preview(*registration, std::move(selection));
    }

    void AssemblyPane::prepare_browser(const source::Registration &source, composition::ModelSource selection) {
        browser_preview.cancel();
        browser_error = {};
        browser_preview = start_preview(source, std::move(selection));
    }

    jobs::Task<preview::Session> AssemblyPane::start_preview(
        const source::Registration &source, composition::ModelSource selection) {
        return jobs.launch("desktop.prepare-assembly",
            [services = services.workspace, source, selection = std::move(selection)](
                jobs::TaskContext &task) -> tasks::Result<preview::Session> {
            preview::Request request;
            request.inspect_materials = true;
            request.configuration.values["decode_images"] = true;
            preview::Session session;
            diagnostics::Failure failure;
            if (!application::open_composition(services.previews,
                    services.characters,
                    services.weapons,
                    source.id,
                    source.installation,
                    selection,
                    std::move(request),
                    session,
                    failure,
                    task.stop_token(),
                    true)) {
                return failure;
            }
            return session;
        });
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
        for (auto &[id, root] : browser_rows) {
            if (root.naming.valid() && root.naming.ready()) {
                auto result = root.naming.get();
                root.naming = {};
                if (result && root.roster) {
                    merge_names(*root.roster, result.value());
                } else if (!result) {
                    root.error = result.error();
                }
            }
        }
        poll_preview(previewing, failure);
        poll_preview(browser_preview, browser_error);
    }

    void AssemblyPane::refresh_names(const source::Registration *browser_source) {
        if (standalone_roster && registration && opened_ref && !reading.valid()) {
            naming.cancel();
            naming = start_read(*registration, *opened_ref, is_character(*opened_ref));
        }
        if (browser_source) {
            for (auto &[id, root] : browser_rows) {
                if (root.roster && !root.task.valid()) {
                    root.naming.cancel();
                    root.naming = start_read(*browser_source, root.ref, is_character(root.ref));
                }
            }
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

    void AssemblyPane::poll_preview(jobs::Task<preview::Session> &task, diagnostics::Failure &error) {
        if (task.valid() && task.ready()) {
            auto resolved = task.get();
            task = {};
            if (resolved) {
                publish(std::move(resolved).value());
            } else {
                error = resolved.error();
            }
        }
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
                        prepare(character_selection(roster, entry, skin, pair, kind, name));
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

    void AssemblyPane::BrowserRoot::cancel() const {
        task.cancel();
        naming.cancel();
        for (const auto &[key, read] : attachments) {
            read.task.cancel();
        }
    }

    void AssemblyPane::retain_browser_rows(std::span<const catalog::CatalogEntry> rows) {
        std::erase_if(browser_rows, [&](const auto &item) {
            if (std::ranges::find(rows, item.second.ref, &catalog::CatalogEntry::ref) != rows.end()) {
                return false;
            }
            item.second.cancel();
            return true;
        });
    }

    void AssemblyPane::reset_browser() {
        retain_browser_rows({});
        browser_preview.cancel();
        browser_preview = {};
        browser_error = {};
        browser_selection = 0;
    }

    void AssemblyPane::draw_browser_row(const source::Registration &source,
        const catalog::CatalogEntry &entry,
        std::string_view language,
        float height,
        const std::function<void()> &root_menu,
        const std::function<void(const asset::AssetRef &)> &open_part) {
        const bool character = is_character(entry.ref);
        const auto name = asset::display_name(entry.display_names
                ? asset::preferred_display_name(*entry.display_names, entry.name, language)
                : entry.name);
        const auto type =
            localization::translate(character ? "ui.AssemblyPane.character" : "ui.AssemblyPane.weapon", language);
        ImGui::PushID(entry.ref.asset_id.c_str());
        if (tree_row("##root", name, type, height, browser_selection, true, root_menu).open) {
            auto [found, inserted] = browser_rows.try_emplace(entry.ref.asset_id);
            auto &root = found->second;
            if (inserted) {
                root.ref = entry.ref;
                root.task = start_read(source, root.ref, character);
            }
            if (root.task.valid() && root.task.ready()) {
                auto result = root.task.get();
                root.task = {};
                if (result) {
                    root.roster = std::move(result).value();
                } else {
                    root.error = result.error();
                }
            }
            if (root.task.valid()) {
                tree_row("##loading",
                    localization::translate("ui.AssemblyPane.reading_relationships", language),
                    {},
                    height,
                    browser_selection,
                    false);
            } else if (!root.error.code.empty()) {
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
                        if (pair &&
                            tree_row(id,
                                localization::translate(label, language),
                                model_type,
                                height,
                                browser_selection,
                                false)
                                .activate) {
                            prepare_browser(source, character_selection(roster, entry, skin, *pair, kind, name));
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
                        ImGui::PushID(&part);
                        const auto part_name = asset::display_name(part.name.value_or(
                            part.asset_id.value_or(part.reference ? std::to_string(*part.reference) : part_type)));
                        if (tree_row("##part", part_name, part_type, height, browser_selection, false).activate &&
                            part.asset) {
                            open_part(*part.asset);
                        }
                        ImGui::PopID();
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
                    if (appearance.preview &&
                        tree_row("##model",
                            label,
                            localization::translate("ui.AssemblyPane.model", language),
                            height,
                            browser_selection,
                            false)
                            .activate) {
                        auto selection = *appearance.preview;
                        selection.display_name = caption;
                        prepare_browser(source, std::move(selection));
                    }
                    for (const auto &part : appearance.parts) {
                        ImGui::PushID(&part);
                        const auto name = asset::display_name(part.name.value_or(part.reference));
                        if (tree_row("##part", name, part_type, height, browser_selection, false).activate &&
                            part.asset) {
                            open_part(*part.asset);
                        }
                        ImGui::PopID();
                    }
                    if (appearance.preview) {
                        auto &read = root.attachments[entry.asset.asset_id + "/" + appearance.selection];
                        draw_attachment_slots(appearance, source, read, language, height);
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
        OptionsRead &read,
        std::string_view language,
        float height) {
        if (!read.task.valid() && !read.options && read.error.code.empty()) {
            read.task = jobs.launch("desktop.read-attachments",
                [weapons = &services.workspace.weapons,
                    installation = source.installation,
                    selection = *appearance.preview](
                    jobs::TaskContext &task) -> tasks::Result<composition::WeaponOptions> {
                composition::WeaponOptions options;
                diagnostics::Failure failure;
                if (!weapons->options(installation, selection, options, failure, task.stop_token())) {
                    return failure;
                }
                return options;
            });
        }
        if (read.task.valid() && read.task.ready()) {
            auto result = read.task.get();
            read.task = {};
            if (result) {
                read.options = std::move(result).value();
            } else {
                read.error = result.error();
            }
        }
        if (!read.options) {
            const auto label = read.task.valid()
                ? localization::translate("ui.AssemblyPane.reading_relationships", language)
                : localization::render(read.error.message, language);
            tree_row("##attachments-state", label, {}, height, browser_selection, false);
            return;
        }
        const auto attachment = localization::translate("ui.AssemblyPane.attachment", language);
        const auto selected = localization::translate("ui.AssemblyPane.selected", language);
        for (const auto &slot : read.options->attachment_slots) {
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
                        for (const auto &other : read.options->attachment_slots) {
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
        if (reading.valid() || previewing.valid()) {
            ImGui::TextUnformatted(localization::translate("ui.AssemblyPane.reading_relationships", language).c_str());
            if (ImGui::Button(localization::translate("ui.CharactersPane.cancel", language).c_str())) {
                reading.cancel();
                previewing.cancel();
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
