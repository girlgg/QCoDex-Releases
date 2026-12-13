#include "asset_type_filters.hpp"
#include <qcodex/io/path.hpp>
#include <qcodex/localization/catalog.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/preview/service.hpp>
#include <Windows.h>
#include <algorithm>
#include <array>

namespace qcodex::desktop {
    namespace {
        /** @brief 沿用 Qt 的已核验原生名称及翻译 ID，名称缺失时保留提供方原文。 */
        std::string native_label(const asset::SourceTypeCount &type, std::string_view language) {
            static constexpr std::pair<std::string_view, std::string_view> names[] = {
                {"aipaths", "ui.AssetType.aipaths"},
                {"animclass", "ui.AssetType.animclass"},
                {"animpkg", "ui.AssetType.animpkg"},
                {"col_map", "ui.AssetType.col_map"},
                {"computeshader", "ui.AssetType.computeshader"},
                {"domainshader", "ui.AssetType.domainshader"},
                {"fx_map", "ui.AssetType.fx_map"},
                {"gfx_map", "ui.AssetType.gfx_map"},
                {"glass_map", "ui.AssetType.glass_map"},
                {"hullshader", "ui.AssetType.hullshader"},
                {"libshader", "ui.AssetType.libshader"},
                {"localize", "ui.AssetType.localize"},
                {"luafile", "ui.AssetType.luafile"},
                {"map_ents", "ui.AssetType.map_ents"},
                {"navmesh", "ui.AssetType.navmesh"},
                {"netconststrings", "ui.AssetType.netconststrings"},
                {"physicsasset", "ui.AssetType.physics_asset"},
                {"physicsdebugdata", "ui.AssetType.physics_debug_data"},
                {"physicsfxpipeline", "ui.AssetType.physicsfxpipeline"},
                {"physicsfxshape", "ui.AssetType.physics_fx_shape"},
                {"physicslibrary", "ui.AssetType.physics_library"},
                {"physicssfxeventasset", "ui.AssetType.physics_sfx_event"},
                {"physicsvfxeventasset", "ui.AssetType.physics_vfx_event"},
                {"pixelshader", "ui.AssetType.pixelshader"},
                {"rawfile", "ui.AssetType.rawfile"},
                {"serializedshader", "ui.AssetType.serializedshader"},
                {"soundbank", "ui.AssetType.soundbank"},
                {"soundbanklist", "ui.AssetType.soundbanklist"},
                {"soundbankpackage", "ui.AssetType.soundbankpackage"},
                {"soundbanktransient", "ui.AssetType.soundbanktransient"},
                {"soundevent", "ui.AssetType.soundevent"},
                {"stringtable", "ui.AssetType.stringtable"},
                {"techset", "ui.AssetType.techset"},
                {"tileshader", "ui.AssetType.tileshader"},
                {"vertexshader", "ui.AssetType.vertexshader"},
                {"weapon", "ui.AssetType.weapon"},
                {"weaponblueprint", "ui.AssetType.weaponblueprint"},
                {"xmodelsurfs", "ui.AssetType.model_surface_set"},
            };
            if (type.native_name && !type.native_name->empty()) {
                const auto found =
                    std::ranges::find(names, *type.native_name, &std::pair<std::string_view, std::string_view>::first);
                if (found != std::end(names)) {
                    return localization::translate(found->second, language);
                }
                return *type.native_name;
            }
            if (!type.display_name.empty()) {
                return type.display_name;
            }
            return type.native_id.empty() ? type.type_id : type.native_id;
        }

        void append_keywords(AssetTypeChoice &row, const asset::SourceTypeCount &type) {
            row.keywords.push_back(fold_type_search(type.type_id));
            row.keywords.push_back(fold_type_search(type.native_id));
            if (type.native_name) {
                row.keywords.push_back(fold_type_search(*type.native_name));
            }
        }

        void sort_native_types(std::span<AssetTypeChoice> rows, std::string_view language) {
            const auto &languages = localization::languages();
            const auto selected = std::ranges::find(languages, language, &localization::Language::id);
            const auto name = selected != languages.end() && !selected->windows_locales.empty()
                ? std::string_view(selected->windows_locales.front())
                : language;
            std::wstring requested;
            diagnostics::Failure failure;
            std::array<wchar_t, LOCALE_NAME_MAX_LENGTH> locale{};
            const wchar_t *collation = LOCALE_NAME_USER_DEFAULT;
            if (io::decode_utf8(name, requested, failure) &&
                ResolveLocaleName(requested.c_str(), locale.data(), static_cast<int>(locale.size()))) {
                collation = locale.data();
            }
            std::map<std::string, std::wstring, std::less<>> names;
            for (const auto &row : rows) {
                std::wstring wide;
                if (io::decode_utf8(row.label, wide, failure)) {
                    names.emplace(row.label, std::move(wide));
                }
            }
            std::ranges::sort(rows, [&](const auto &a, const auto &b) {
                const auto left = names.find(a.label);
                const auto right = names.find(b.label);
                if (left != names.end() && right != names.end()) {
                    const int order = CompareStringEx(collation,
                        NORM_IGNORECASE,
                        left->second.c_str(),
                        -1,
                        right->second.c_str(),
                        -1,
                        nullptr,
                        nullptr,
                        0);
                    if (order == CSTR_LESS_THAN || order == CSTR_GREATER_THAN) {
                        return order == CSTR_LESS_THAN;
                    }
                    if (order == CSTR_EQUAL) {
                        return a.id < b.id;
                    }
                } else if ((left == names.end()) != (right == names.end())) {
                    return left != names.end();
                }
                if (a.label != b.label) {
                    return a.label < b.label;
                }
                return a.id < b.id;
            });
        }
    }

    std::string fold_type_search(std::string_view value) {
        std::string result(value);
        std::ranges::transform(result, result.begin(), [](char c) {
            return c >= 'A' && c <= 'Z' ? static_cast<char>(c + ('a' - 'A')) : c;
        });
        return result;
    }

    bool AssetTypeChoice::selected(std::span<const std::string> ids) const {
        return std::ranges::any_of(types, [&](const auto &id) {
            return std::ranges::find(ids, id) != ids.end();
        });
    }

    bool AssetTypeChoice::matches(std::string_view folded_query) const {
        return folded_query.empty() || std::ranges::any_of(keywords, [&](const auto &keyword) {
            return keyword.contains(folded_query);
        });
    }

    void AssetTypeFilters::bind(const preview::Service &previews, const source::SourceContext *source) {
        groups.clear();
        supported.clear();
        rows.clear();
        labels.clear();
        browse_native = false;
        if (!source) {
            return;
        }
        static constexpr std::pair<std::string_view, std::string_view> common[] = {
            {"model", "ui.AssemblyPane.model"},
            {"material", "message.catalog-controller.material"},
            {"image", "message.catalog-controller.texture"},
            {"audio", "ui.AudioPane.audio"},
            {"animation", "ui.Main.animation"},
            {"data", "ui.DataPreview.title"},
        };
        const auto formats = source->formats();
        browse_native = std::ranges::any_of(formats, [](const auto &format) {
            return format.family_id == "fastfile";
        });
        for (const auto &[kind, key] : common) {
            if (browse_native && kind == "data") {
                continue;
            }
            Group group{kind, key, previews.native_types(*source, {"qcodex.preview.input." + std::string(kind), 1})};
            std::erase_if(group.types, [&](const auto &id) {
                return std::ranges::find(supported, id) != supported.end();
            });
            if (!group.types.empty()) {
                supported.insert(supported.end(), group.types.begin(), group.types.end());
                groups.push_back(std::move(group));
            }
        }
    }

    void AssetTypeFilters::update(std::span<const asset::SourceTypeCount> inventory, std::string_view language) {
        rows.clear();
        labels.clear();
        std::map<std::string_view, const asset::SourceTypeCount *> available;
        for (const auto &type : inventory) {
            available.emplace(type.type_id, &type);
        }
        for (const auto &group : groups) {
            AssetTypeChoice row{std::string(group.id), localization::translate(group.label_key, language), group.types};
            row.keywords = {fold_type_search(row.label), std::string(group.id)};
            bool present = false;
            for (const auto &id : row.types) {
                labels.emplace(id, row.label);
                if (const auto found = available.find(id); found != available.end()) {
                    append_keywords(row, *found->second);
                    present |= found->second->declared_slots != 0;
                }
            }
            if (present) {
                rows.push_back(std::move(row));
            }
        }
        if (!browse_native) {
            return;
        }
        const auto first_native = rows.size();
        for (const auto &type : inventory) {
            if (type.declared_slots && !labels.contains(type.type_id)) {
                AssetTypeChoice row{type.type_id, native_label(type, language), {type.type_id}};
                row.keywords.push_back(fold_type_search(row.label));
                append_keywords(row, type);
                labels.emplace(type.type_id, row.label);
                rows.push_back(std::move(row));
            }
        }
        sort_native_types(std::span(rows).subspan(first_native), language);
    }

    std::string_view AssetTypeFilters::label(std::string_view type_id, std::string_view fallback) const {
        const auto found = labels.find(type_id);
        return found == labels.end() ? fallback : std::string_view(found->second);
    }

    void AssetTypeFilters::restrict_query(std::vector<std::string> &ids, bool &empty_types) const {
        if (browse_native || empty_types) {
            return;
        }
        if (ids.empty()) {
            ids = supported;
        } else {
            std::erase_if(ids, [&](const auto &id) {
                return std::ranges::find(supported, id) == supported.end();
            });
        }
        empty_types = ids.empty();
    }
}
