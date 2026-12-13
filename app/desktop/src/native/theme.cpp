#include "theme.hpp"
#include <imgui_internal.h>
#include <algorithm>
#include <array>
#include <cstring>
#include <cstdint>

namespace qcodex::desktop::ui {
    namespace {
        constexpr ImVec4 color(std::uint32_t rgb, float alpha = 1.0F) {
            return {float((rgb >> 16) & 0xff) / 255.0F,
                float((rgb >> 8) & 0xff) / 255.0F,
                float(rgb & 0xff) / 255.0F,
                alpha};
        }
    }

    ImGuiStyle make_theme(bool dark) {
        ImGuiStyle style;
        if (dark) {
            ImGui::StyleColorsDark(&style);
        } else {
            ImGui::StyleColorsLight(&style);
        }
        const auto background = color(dark ? 0x17191e : 0xf3f4f7);
        const auto panel = color(dark ? 0x1e2026 : 0xfcfcfd);
        const auto raised = color(dark ? 0x262930 : 0xffffff);
        const auto hover = color(dark ? 0x30343d : 0xeef0f5);
        const auto foreground = color(dark ? 0xebeef5 : 0x242936);
        const auto secondary = color(dark ? 0xa6adbd : 0x626b7c);
        const auto border = color(dark ? 0x323640 : 0xe2e5ec);
        const auto accent = color(dark ? 0xa4b5ff : 0x405dce);
        const auto selection = color(dark ? 0x303a59 : 0xe9edff);

        style.FontSizeBase = body_size;
        style.WindowPadding = {12.0F, 8.0F};
        style.FramePadding = {9.0F, (control_height - body_size) / 2.0F};
        style.ItemSpacing = {8.0F, 8.0F};
        style.ItemInnerSpacing = {6.0F, 6.0F};
        style.CellPadding = {8.0F, 6.0F};
        style.SelectableTextAlign = {0.0F, 0.5F};
        style.ScrollbarSize = 12.0F;
        style.FrameRounding = 6.0F;
        style.FrameBorderSize = 1.0F;
        style.PopupRounding = 6.0F;
        style.TabRounding = 0.0F;
        style.TabBarBorderSize = 0.0F;
        style.TabBarOverlineSize = 2.0F;
        style.TabCloseButtonMinWidthUnselected = -1.0F;
        style.DockingSeparatorSize = 4.0F;
        style.WindowMenuButtonPosition = ImGuiDir_None;
        style.DockingNodeHasCloseButton = false;

        auto &colors = style.Colors;
        colors[ImGuiCol_Text] = foreground;
        colors[ImGuiCol_TextDisabled] = secondary;
        colors[ImGuiCol_WindowBg] = panel;
        colors[ImGuiCol_ChildBg] = panel;
        colors[ImGuiCol_PopupBg] = raised;
        colors[ImGuiCol_Border] = border;
        colors[ImGuiCol_BorderShadow] = {};
        colors[ImGuiCol_TitleBg] = background;
        colors[ImGuiCol_TitleBgActive] = background;
        colors[ImGuiCol_TitleBgCollapsed] = background;
        colors[ImGuiCol_MenuBarBg] = panel;
        colors[ImGuiCol_FrameBg] = raised;
        colors[ImGuiCol_FrameBgHovered] = hover;
        colors[ImGuiCol_FrameBgActive] = selection;
        colors[ImGuiCol_Button] = raised;
        colors[ImGuiCol_ButtonHovered] = hover;
        colors[ImGuiCol_ButtonActive] = selection;
        colors[ImGuiCol_Header] = selection;
        colors[ImGuiCol_HeaderHovered] = hover;
        colors[ImGuiCol_HeaderActive] = selection;
        colors[ImGuiCol_CheckMark] = accent;
        colors[ImGuiCol_PlotHistogram] = accent;
        colors[ImGuiCol_SliderGrab] = accent;
        colors[ImGuiCol_SliderGrabActive] = accent;
        colors[ImGuiCol_ScrollbarBg] = panel;
        colors[ImGuiCol_ScrollbarGrab] = border;
        colors[ImGuiCol_ScrollbarGrabHovered] = secondary;
        colors[ImGuiCol_ScrollbarGrabActive] = secondary;
        colors[ImGuiCol_Separator] = border;
        colors[ImGuiCol_SeparatorHovered] = secondary;
        colors[ImGuiCol_SeparatorActive] = accent;
        colors[ImGuiCol_ResizeGrip] = border;
        colors[ImGuiCol_ResizeGripHovered] = selection;
        colors[ImGuiCol_ResizeGripActive] = accent;
        colors[ImGuiCol_InputTextCursor] = accent;
        colors[ImGuiCol_TextSelectedBg] = selection;
        colors[ImGuiCol_NavCursor] = accent;
        colors[ImGuiCol_Tab] = background;
        colors[ImGuiCol_TabHovered] = hover;
        colors[ImGuiCol_TabSelected] = panel;
        colors[ImGuiCol_TabSelectedOverline] = accent;
        colors[ImGuiCol_TabDimmed] = background;
        colors[ImGuiCol_TabDimmedSelected] = panel;
        colors[ImGuiCol_TabDimmedSelectedOverline] = accent;
        colors[ImGuiCol_DockingPreview] = accent;
        colors[ImGuiCol_DockingEmptyBg] = background;
        colors[ImGuiCol_TableHeaderBg] = panel;
        colors[ImGuiCol_TableBorderStrong] = border;
        colors[ImGuiCol_TableBorderLight] = border;
        colors[ImGuiCol_TableRowBg] = panel;
        colors[ImGuiCol_TableRowBgAlt] = panel;
        colors[ImGuiCol_ModalWindowDimBg] = color(dark ? 0x0c0f14 : 0x242936, 0.26F);
        return style;
    }

    void apply_viewport_scale(const ImGuiStyle &base, float scale) {
        auto &context = *ImGui::GetCurrentContext();
        auto scaled = base;
        scaled.ScaleAllSizes(scale);
        scaled.FontScaleDpi = scale;
        std::copy_n(context.Style.Colors, ImGuiCol_COUNT, scaled.Colors);

        // Begin 可以在样式压栈后切换宿主。只重设最外层覆盖的恢复值，其余覆盖继续按原顺序出栈。
        std::array<bool, ImGuiStyleVar_COUNT> rebased{};
        for (auto &override_value : context.StyleVarStack) {
            const auto index = override_value.VarIdx;
            if (rebased[index]) {
                continue;
            }
            rebased[index] = true;
            const auto *info = ImGui::GetStyleVarInfo(index);
            const auto size = ImGui::DataTypeGetInfo(info->DataType)->Size * info->Count;
            auto *destination = info->GetVarPtr(&scaled);
            std::memcpy(override_value.BackupFloat, destination, size);
            std::memcpy(destination, info->GetVarPtr(&context.Style), size);
        }
        context.Style = scaled;
    }

    ImU32 input_outline(bool focused) {
        if (focused) {
            return ImGui::GetColorU32(ImGuiCol_NavCursor);
        }
        const auto &border = ImGui::GetStyleColorVec4(ImGuiCol_Border);
        const auto &ink = ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled);
        return ImGui::GetColorU32(
            {(border.x + ink.x) / 2.0F, (border.y + ink.y) / 2.0F, (border.z + ink.z) / 2.0F, 1.0F});
    }

    ImU32 status_ink(bool failed) {
        const bool dark = ImGui::GetStyleColorVec4(ImGuiCol_WindowBg).x < 0.5F;
        return ImGui::GetColorU32(failed ? color(dark ? 0xf28a8a : 0xbf3639) : color(dark ? 0x6fcf9c : 0x2b9467));
    }
}
