#include "catalog_pane.hpp"
#include <qcodex/asset/display_name.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <imgui.h>
#include <algorithm>
#include <set>

namespace qcodex::desktop {
    namespace {
        // 仅用于浏览器分组与子串匹配。原始名称、键与来源引用始终保留在目录记录中。
        std::string path_key(std::string_view value) {
            std::string key(value);
            for (auto &ch : key) {
                if (ch == '\\') {
                    ch = '/';
                } else if (ch >= 'A' && ch <= 'Z') {
                    ch += 32;
                }
            }
            return key;
        }

        // 真实目录前缀总以斜杠结尾，未解析组不占用脚本的虚拟路径。
        constexpr std::string_view unresolved = ":unresolved";
    }

    /** @brief 在一个读视图内分批读取 UI 分类元数据。按原生记录保留同键多来源，切换名称或来源后不发布旧列表。 */
    bool CatalogPane::load_lua_files(const catalog::Service &service,
        const source::SourceContext &installation,
        catalog::CatalogQuery query,
        catalog::CatalogPage &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        catalog::ReadSession session;
        if (!service.read_session(installation, session, failure, stop)) {
            return false;
        }
        query.limit = 1000;
        catalog::CatalogPage result;
        if (!session.query(result, failure, query)) {
            return false;
        }
        while (result.next_cursor) {
            query.cursor = std::move(result.next_cursor);
            catalog::CatalogPage batch;
            if (!session.query(batch, failure, query)) {
                return false;
            }
            result.entries.insert(result.entries.end(),
                std::make_move_iterator(batch.entries.begin()),
                std::make_move_iterator(batch.entries.end()));
            result.next_cursor = std::move(batch.next_cursor);
        }
        session = {};
        query.limit = 1;
        query.cursor.reset();
        query.references_only = true;
        catalog::CatalogPage latest;
        if (!service.query(installation, latest, failure, query, stop)) {
            return false;
        }
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        if (result.status.catalog_id != latest.status.catalog_id ||
            result.status.generation != latest.status.generation) {
            failure = {"stale_cursor", "Catalog or names changed during LuaFile loading"};
            return false;
        }
        output = std::move(result);
        return true;
    }

    void CatalogPane::set_lua_page(Results &results, std::uint32_t number) {
        auto &page = results.page;
        page.page_size = results.page_limit;
        const auto last = lua_rows.empty() ? 1 : 1 + (lua_rows.size() - 1) / page.page_size;
        page.page_number = std::clamp(number, 1u, static_cast<std::uint32_t>(last));
        results.scroll_to_top = true;
        results.pager.reset();
    }

    /** @brief 空搜索聚合同层子目录；非空搜索直接返回当前前缀内的文件行。 */
    void CatalogPane::refresh_lua_rows(Results &results, std::uint32_t number, float scroll) {
        const auto needle = path_key(results.search_text);
        auto &page = results.page;
        lua_rows.clear();
        std::set<std::string> seen;
        const auto &prefix = lua_path.back().prefix;
        for (std::size_t index = 0; index < page.entries.size(); ++index) {
            const auto &entry = page.entries[index];
            const auto &raw = entry.ref.native_key;
            const bool unknown = entry.name.empty() || (raw ? entry.name == *raw : entry.name_evidence.empty());
            const std::string name = path_key(entry.name);
            if (unknown) {
                if (!prefix.empty() && prefix != unresolved) {
                    continue;
                }
                if (prefix.empty() && needle.empty()) {
                    if (seen.emplace(unresolved).second) {
                        lua_rows.push_back({{}, std::string(unresolved), {}});
                    }
                    continue;
                }
            } else {
                if (prefix == unresolved || !name.starts_with(prefix)) {
                    continue;
                }
                const auto split = name.find('/', prefix.size());
                if (needle.empty() && split != std::string::npos && split > prefix.size()) {
                    const auto child = name.substr(0, split + 1);
                    if (seen.insert(child).second) {
                        lua_rows.push_back({entry.name.substr(prefix.size(), split - prefix.size()), child, {}});
                    }
                    continue;
                }
            }
            if (!needle.empty() && !name.contains(needle) && !(raw && path_key(*raw).contains(needle))) {
                continue;
            }
            lua_rows.push_back({{}, path_key(asset::display_name(entry.name)), index});
        }
        std::ranges::stable_sort(lua_rows, [](const LuaRow &a, const LuaRow &b) {
            if (a.file.has_value() != b.file.has_value()) {
                return !a.file;
            }
            if (!a.file && (a.key == unresolved || b.key == unresolved)) {
                return b.key == unresolved && a.key != unresolved;
            }
            return a.key < b.key;
        });
        page.matched = lua_rows.size();
        page.matched_exact = true;
        set_lua_page(results, number);
        lua_restore = scroll;
    }

    void CatalogPane::ascend_lua(Results &results, std::size_t depth) {
        lua_path.resize(depth);
        results.search_text.clear();
        results.filter.fill(0);
        results.selection.clear();
        const auto &here = lua_path.back();
        refresh_lua_rows(results, here.page, here.scroll);
    }

    void CatalogPane::draw_lua_path(Results &results) {
        const auto active = lua_path.size() - 1;
        if (lua_path.back().prefix == unresolved) {
            lua_path.back().name = text("ui.AssetPane.lua_unknown");
        }
        const auto height = ImGui::GetFrameHeight();
        std::size_t target = active;
        if (ui::tool_button("##lua-up", ui::Icon::chevron_up, text("ui.AssetPane.lua_up").c_str())) {
            target = active - 1;
        }
        ImGui::SameLine();
        const auto spacing = ImGui::GetStyle().ItemSpacing.x;
        const auto pad = ImGui::GetStyle().FramePadding.x * 2;
        const float separator = ImGui::CalcTextSize("/").x + 2 * spacing;
        const auto more = ImGui::CalcTextSize("...").x + pad + spacing;
        float available = ImGui::GetContentRegionAvail().x;
        std::size_t first = active;
        float used = ImGui::CalcTextSize(lua_path[active].name.c_str()).x + pad;
        while (first > 1) {
            const auto extra = ImGui::CalcTextSize(lua_path[first - 1].name.c_str()).x + pad + separator;
            if (used + extra + (first > 2 ? more : 0.0F) > available) {
                break;
            }
            used += extra;
            --first;
        }
        if (first > 1) {
            if (ImGui::Button("...")) {
                ImGui::OpenPopup("##lua-ancestors");
            }
            if (ImGui::BeginPopup("##lua-ancestors")) {
                for (std::size_t i = 0; i < first; ++i) {
                    ImGui::PushID(static_cast<int>(i));
                    if (ImGui::MenuItem(i ? lua_path[i].name.c_str() : text("ui.AssetPane.lua_root").c_str())) {
                        target = i;
                    }
                    ImGui::PopID();
                }
                ImGui::EndPopup();
            }
            ImGui::SameLine();
        }
        for (std::size_t i = first; i <= active; ++i) {
            if (i > first) {
                ImGui::SameLine();
                ImGui::TextDisabled("/");
                ImGui::SameLine();
            }
            const auto &part = lua_path[i];
            ImGui::PushID(static_cast<int>(i));
            const float width = std::max(
                1.0F, std::min(ImGui::GetContentRegionAvail().x, ImGui::CalcTextSize(part.name.c_str()).x + pad));
            if (ImGui::Button(part.name.c_str(), {width, height})) {
                target = i;
            }
            if (ImGui::CalcTextSize(part.name.c_str()).x + pad > width) {
                ImGui::SetItemTooltip("%s", part.name.c_str());
            }
            ImGui::PopID();
        }
        if (target < active) {
            ascend_lua(results, target + 1);
        }
    }

    void CatalogPane::draw_lua_rows(Results &results, float height) {
        if (lua_restore) {
            ImGui::SetScrollY(*lua_restore);
            lua_restore.reset();
        }
        lua_scroll = ImGui::GetScrollY();
        if (lua_path.size() > 1 && ImGui::IsWindowFocused() && !ImGui::GetIO().WantTextInput &&
            !ImGui::IsAnyItemActive() && ImGui::IsKeyPressed(ImGuiKey_Backspace, false)) {
            ascend_lua(results, lua_path.size() - 1);
            return;
        }
        auto &here = lua_path.back();
        const auto start = std::size_t(results.page.page_number - 1) * results.page.page_size;
        const auto end = std::min(lua_rows.size(), start + results.page.page_size);
        for (auto i = start; i < end; ++i) {
            const auto &row = lua_rows[i];
            if (row.file) {
                draw_asset_row(View::ui, results.page.entries[*row.file], height);
                continue;
            }
            ImGui::PushID(row.key.c_str());
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            const auto origin = ImGui::GetCursorScreenPos();
            const auto clicked = ui::selectable_row("##directory",
                here.selected_child == row.key,
                ImGuiSelectableFlags_AllowDoubleClick | ImGuiSelectableFlags_SpanAllColumns,
                height);
            const auto name = row.key == unresolved ? text("ui.AssetPane.lua_unknown") : row.name;
            if (ImGui::CalcTextSize(name.c_str()).x + ui::body_size + ImGui::GetStyle().ItemSpacing.x >
                ImGui::GetContentRegionAvail().x) {
                ImGui::SetItemTooltip("%s", name.c_str());
            }
            ImGui::SetCursorScreenPos({origin.x, origin.y + (height - ImGui::GetFontSize()) * 0.5F});
            ui::icon(ui::Icon::folder, ui::body_size);
            ImGui::SameLine();
            ImGui::TextUnformatted(name.c_str());
            ImGui::PopID();
            if (clicked) {
                here.selected_child = row.key;
                results.selection.clear();
                if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                    here.page = results.page.page_number;
                    here.scroll = lua_scroll;
                    lua_path.push_back({name, row.key});
                    refresh_lua_rows(results, 1, 0);
                    return;
                }
            }
        }
    }
}
