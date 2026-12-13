#include "tool_window.hpp"
#include "native_desktop.hpp"
#include "widgets.hpp"
#include <algorithm>
#include <cmath>
#include <utility>

namespace qcodex::desktop {
    ToolWindow::ToolWindow(std::string window_id) : id(std::move(window_id)) {}

    void ToolWindow::show() {
        opened = true;
        focus_requested = true;
    }

    void ToolWindow::hide() {
        opened = false;
        host.reset();
        previous_height = 0.0F;
    }

    std::optional<std::uint32_t> ToolWindow::viewport() const {
        return host;
    }

    bool ToolWindow::begin(NativeDesktop &desktop, std::string_view title, std::string_view close_label, float width) {
        if (!opened) {
            return false;
        }
        const auto *main = ImGui::GetMainViewport();
        const auto *viewport = host ? ImGui::FindViewportByID(*host) : main;
        if (!viewport) {
            viewport = main;
        }
        const ImVec2 center{viewport->Pos.x + viewport->Size.x / 2.0F, viewport->Pos.y + viewport->Size.y / 2.0F};
        const auto &monitors = ImGui::GetPlatformIO().Monitors;
        const auto *monitor = std::find_if(monitors.begin(), monitors.end(), [&](const auto &candidate) {
            return center.x >= candidate.MainPos.x && center.x < candidate.MainPos.x + candidate.MainSize.x &&
                center.y >= candidate.MainPos.y && center.y < candidate.MainPos.y + candidate.MainSize.y;
        });
        const float scale = viewport->DpiScale;
        const auto bounds = monitor != monitors.end() ? monitor->WorkSize : main->WorkSize;
        const auto work_origin = monitor != monitors.end() ? monitor->WorkPos : main->WorkPos;
        const float pixel_width = std::max(1.0F, std::min(width * scale, bounds.x - 32.0F * scale));
        const float maximum_height = std::max(1.0F, bounds.y - 48.0F * scale);
        const ImVec2 initial_center{
            main->WorkPos.x + main->WorkSize.x / 2.0F, main->WorkPos.y + main->WorkSize.y / 2.0F};
        ImGui::SetNextWindowPos(initial_center, ImGuiCond_Appearing, {0.5F, 0.5F});
        ImGui::SetNextWindowSizeConstraints({pixel_width, 0.0F}, {pixel_width, maximum_height});
        if (std::exchange(focus_requested, false)) {
            if (host && *host != desktop.main_viewport()) {
                desktop.raise_window(*host);
            }
            ImGui::SetNextWindowFocus();
        }
        ImGuiWindowClass window_class;
        window_class.ParentViewportId = main->ID;
        window_class.ViewportFlagsOverrideSet =
            ImGuiViewportFlags_NoAutoMerge | ImGuiViewportFlags_NoDecoration | ImGuiViewportFlags_NoTaskBarIcon;
        ImGui::SetNextWindowClass(&window_class);
        constexpr ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoDocking |
            ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize;
        const auto name = std::string(title) + id;
        const bool drawable = ImGui::Begin(name.c_str(), &opened, flags);
        if (!opened) {
            hide();
        }
        if (!drawable || !opened) {
            ImGui::End();
            return false;
        }
        host = ImGui::GetWindowViewport()->ID;
        const float height = ImGui::GetWindowHeight();
        if (previous_height > 0.0F && height > previous_height) {
            const auto position = ImGui::GetWindowPos();
            const float maximum_y = work_origin.y + std::max(0.0F, bounds.y - height);
            if (position.y > maximum_y) {
                ImGui::SetWindowPos({position.x, maximum_y});
            }
        }
        previous_height = height;
        const float button_size = ImGui::GetFrameHeight();
        const float close_x = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - button_size;
        const float header_bottom = ImGui::GetCursorPosY() + button_size;
        ImGui::AlignTextToFramePadding();
        ui::heading(std::string(title).c_str(), 17.0F);
        ImGui::SameLine(close_x);
        const bool close = ui::tool_button("##close-tool-window", ui::Icon::close, std::string(close_label).c_str());
        desktop.set_tool_title_bar(
            *host, static_cast<int>(std::floor(close_x)), static_cast<int>(std::ceil(header_bottom)));
        if (close ||
            (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && ImGui::Shortcut(ImGuiKey_Escape))) {
            hide();
            ImGui::End();
            return false;
        }
        ImGui::Separator();
        return true;
    }

    void ToolWindow::end() {
        ImGui::End();
    }
}
