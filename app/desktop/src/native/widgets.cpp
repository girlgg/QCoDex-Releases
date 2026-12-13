#include "widgets.hpp"
#include <qcodex/localization/catalog.hpp>
#include <charconv>
#include <string>
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <format>
#include <numbers>

namespace qcodex::desktop::ui {
    namespace {
        void draw_icon(ImDrawList &draw, Icon icon, ImVec2 center, float scale, ImU32 ink) {
            const auto point = [center, scale](float x, float y) -> ImVec2 {
                return {center.x + x * scale, center.y + y * scale};
            };
            const float stroke = 1.45F * scale;
            switch (icon) {
            case Icon::folder: {
                const ImVec2 path[]{
                    point(-7, -5), point(-2, -5), point(0, -3), point(7, -3), point(7, 5), point(-7, 5)};
                draw.AddPolyline(path, 6, ink, stroke, ImDrawFlags_Closed);
                draw.AddLine(point(-7, -1), point(7, -1), ink, stroke);
                break;
            }
            case Icon::eye:
            case Icon::eye_off: {
                draw.PathLineTo(point(-7, 0));
                draw.PathBezierCubicCurveTo(point(-3, -6), point(3, -6), point(7, 0));
                draw.PathBezierCubicCurveTo(point(3, 6), point(-3, 6), point(-7, 0));
                draw.PathStroke(ink, stroke, ImDrawFlags_Closed);
                if (icon == Icon::eye_off) {
                    draw.AddLine(point(-6, -6), point(6, 6), ink, stroke);
                } else {
                    draw.AddCircle(center, 2.0F * scale, ink, 0, stroke);
                }
                break;
            }
            case Icon::isolate: {
                for (float x : {-1.0F, 1.0F}) {
                    for (float y : {-1.0F, 1.0F}) {
                        const ImVec2 path[]{point(2.5F * x, 6 * y), point(6 * x, 6 * y), point(6 * x, 2.5F * y)};
                        draw.AddPolyline(path, 3, ink, stroke, ImDrawFlags_None);
                    }
                }
                draw.AddCircleFilled(center, 1.4F * scale, ink);
                break;
            }
            case Icon::highlighter: {
                const ImVec2 path[]{point(-6, 3), point(2, -5), point(5, -2), point(-3, 6)};
                draw.AddPolyline(path, 4, ink, stroke, ImDrawFlags_Closed);
                draw.AddLine(point(-5, 3), point(-3, 5), ink, stroke);
                draw.AddLine(point(-6, 7), point(1, 7), ink, stroke);
                break;
            }
            case Icon::previous:
            case Icon::next: {
                const float direction = icon == Icon::previous ? -1.0F : 1.0F;
                const ImVec2 path[]{point(-direction * 2, -5), point(direction * 3, 0), point(-direction * 2, 5)};
                draw.AddPolyline(path, 3, ink, stroke, ImDrawFlags_None);
                break;
            }
            case Icon::chevron_up:
            case Icon::chevron_down: {
                const float direction = icon == Icon::chevron_up ? -1.0F : 1.0F;
                const ImVec2 path[]{point(-5, -direction * 2), point(0, direction * 3), point(5, -direction * 2)};
                draw.AddPolyline(path, 3, ink, stroke, ImDrawFlags_None);
                break;
            }
            case Icon::refresh:
                draw.PathArcTo(center, 6 * scale, -2.7F, -0.35F);
                draw.PathStroke(ink, stroke);
                draw.PathArcTo(center, 6 * scale, 0.44F, 2.79F);
                draw.PathStroke(ink, stroke);
                draw.AddLine(point(6, -2), point(6, -6), ink, stroke);
                draw.AddLine(point(6, -2), point(2, -2), ink, stroke);
                draw.AddLine(point(-6, 2), point(-6, 6), ink, stroke);
                draw.AddLine(point(-6, 2), point(-2, 2), ink, stroke);
                break;
            case Icon::play:
                draw.AddTriangle(point(-4, -6), point(5, 0), point(-4, 6), ink, stroke);
                break;
            case Icon::pause:
                draw.AddLine(point(-3, -5), point(-3, 5), ink, stroke);
                draw.AddLine(point(3, -5), point(3, 5), ink, stroke);
                break;
            case Icon::sun: {
                constexpr float diagonal = 0.7071F;
                constexpr ImVec2 rays[]{{1, 0},
                    {diagonal, diagonal},
                    {0, 1},
                    {-diagonal, diagonal},
                    {-1, 0},
                    {-diagonal, -diagonal},
                    {0, -1},
                    {diagonal, -diagonal}};
                draw.AddCircle(center, 3.2F * scale, ink, 0, stroke);
                for (const auto &ray : rays) {
                    draw.AddLine(point(ray.x * 5.3F, ray.y * 5.3F), point(ray.x * 7.2F, ray.y * 7.2F), ink, stroke);
                }
                break;
            }
            case Icon::moon:
                draw.PathLineTo(point(0, -7));
                draw.PathBezierQuadraticCurveTo(point(-6.5F, -6), point(-6.5F, 0));
                draw.PathBezierQuadraticCurveTo(point(-6.5F, 7), point(0, 7));
                draw.PathBezierQuadraticCurveTo(point(5, 7), point(7, 2));
                draw.PathBezierQuadraticCurveTo(point(-2.5F, 4), point(0, -7));
                draw.PathStroke(ink, stroke);
                break;
            case Icon::minimize:
                draw.AddLine(point(-6, 0), point(6, 0), ink, stroke);
                break;
            case Icon::maximize:
                draw.AddRect(point(-5.5F, -5.5F), point(5.5F, 5.5F), ink, 0.0F, stroke);
                break;
            case Icon::restore: {
                draw.AddRect(point(-6, -3), point(3, 6), ink, 0.0F, stroke);
                const ImVec2 path[]{point(-3, -3), point(-3, -6), point(6, -6), point(6, 3), point(3, 3)};
                draw.AddPolyline(path, 5, ink, stroke);
                break;
            }
            case Icon::close:
                draw.AddLine(point(-5, -5), point(5, 5), ink, stroke);
                draw.AddLine(point(5, -5), point(-5, 5), ink, stroke);
                break;
            case Icon::display_mode: {
                draw.AddCircle(center, 7.0F * scale, ink, 0, stroke);
                draw.PathArcTo(center, 6.4F * scale, -1.5708F, 1.5708F);
                draw.PathFillConvex(ink);
                break;
            }
            case Icon::camera:
                draw.AddRect(point(-8, -4), point(8, 6), ink, 2.0F * scale, stroke);
                draw.AddLine(point(-3, -6), point(2, -6), ink, stroke);
                draw.AddCircle(point(0, 1), 2.5F * scale, ink, 0, stroke);
                break;
            case Icon::layers: {
                const ImVec2 diamond[]{point(-8, -2), point(0, -7), point(8, -2), point(0, 3)};
                draw.AddPolyline(diamond, 4, ink, stroke, ImDrawFlags_Closed);
                const ImVec2 lower[]{point(-8, 2), point(0, 7), point(8, 2)};
                draw.AddPolyline(lower, 3, ink, stroke);
                break;
            }
            case Icon::frame:
                for (const float x : {-1.0F, 1.0F}) {
                    for (const float y : {-1.0F, 1.0F}) {
                        draw.AddLine(point(6 * x, 3 * y), point(6 * x, 6 * y), ink, stroke);
                        draw.AddLine(point(6 * x, 6 * y), point(3 * x, 6 * y), ink, stroke);
                    }
                }
                draw.AddCircleFilled(center, 1.0F * scale, ink);
                break;
            case Icon::timeline:
                draw.AddLine(point(-8, 4), point(8, 4), ink, stroke);
                draw.AddLine(point(0, -6), point(0, 7), ink, stroke);
                for (const float x : {-7.0F, -3.5F, 3.5F, 7.0F}) {
                    draw.AddLine(point(x, 1), point(x, 4), ink, stroke);
                }
                break;
            case Icon::game:
                draw.AddRect(point(-8, -4), point(8, 5), ink, 3.0F * scale, stroke);
                draw.AddLine(point(-5, 0), point(-1, 0), ink, stroke);
                draw.AddLine(point(-3, -2), point(-3, 2), ink, stroke);
                draw.AddCircleFilled(point(3, 1), scale, ink);
                draw.AddCircleFilled(point(6, -1), scale, ink);
                break;
            case Icon::download: {
                const ImVec2 box[]{point(-6, 0), point(-6, 6), point(6, 6), point(6, 0)};
                const ImVec2 arrow[]{point(-3, -2), point(0, 1), point(3, -2)};
                draw.AddPolyline(box, 4, ink, stroke);
                draw.AddPolyline(arrow, 3, ink, stroke);
                draw.AddLine(point(0, -7), point(0, 1), ink, stroke);
                break;
            }
            case Icon::names:
                draw.AddRect(point(-6, -6), point(6, 6), ink, 0.0F, stroke);
                draw.AddLine(point(0, -6), point(0, 6), ink, stroke);
                draw.AddLine(point(-4, -2), point(-2, -2), ink, stroke);
                draw.AddLine(point(2, -2), point(4, -2), ink, stroke);
                draw.AddLine(point(-4, 2), point(-2, 2), ink, stroke);
                draw.AddLine(point(2, 2), point(4, 2), ink, stroke);
                break;
            case Icon::settings: {
                const ImVec2 gear[]{point(-2, -7),
                    point(2, -7),
                    point(3, -5),
                    point(6, -5),
                    point(7, -2),
                    point(5, 0),
                    point(7, 2),
                    point(6, 5),
                    point(3, 5),
                    point(2, 7),
                    point(-2, 7),
                    point(-3, 5),
                    point(-6, 5),
                    point(-7, 2),
                    point(-5, 0),
                    point(-7, -2),
                    point(-6, -5),
                    point(-3, -5)};
                draw.AddPolyline(gear, 18, ink, stroke, ImDrawFlags_Closed);
                draw.AddCircle(center, 2.7F * scale, ink, 0, stroke);
                break;
            }
            case Icon::bell: {
                const ImVec2 outline[]{point(-7, 4),
                    point(-5, 1),
                    point(-5, -3),
                    point(-3, -6),
                    point(0, -7),
                    point(3, -6),
                    point(5, -3),
                    point(5, 1),
                    point(7, 4)};
                draw.AddPolyline(outline, 9, ink, stroke, ImDrawFlags_Closed);
                draw.AddLine(point(-1.5F, 7), point(1.5F, 7), ink, stroke);
                break;
            }
            case Icon::list:
            case Icon::tasks:
                for (const float y : {-5.0F, 0.0F, 5.0F}) {
                    if (icon == Icon::tasks) {
                        const ImVec2 check[]{point(-8, y), point(-6, y + 2), point(-3, y - 2)};
                        draw.AddPolyline(check, 3, ink, stroke);
                    } else {
                        draw.AddCircleFilled(point(-6, y), scale, ink);
                    }
                    draw.AddLine(point(-1, y), point(7, y), ink, stroke);
                }
                break;
            case Icon::assembly:
                draw.AddRect(point(-3, -7), point(3, -2), ink, scale, stroke);
                draw.AddRect(point(-8, 3), point(-2, 7), ink, scale, stroke);
                draw.AddRect(point(2, 3), point(8, 7), ink, scale, stroke);
                draw.AddLine(point(0, -2), point(0, 1), ink, stroke);
                draw.AddLine(point(-5, 1), point(5, 1), ink, stroke);
                break;
            case Icon::map: {
                const ImVec2 paper[]{point(-8, -5),
                    point(-3, -7),
                    point(3, -5),
                    point(8, -7),
                    point(8, 5),
                    point(3, 7),
                    point(-3, 5),
                    point(-8, 7)};
                draw.AddPolyline(paper, 8, ink, stroke, ImDrawFlags_Closed);
                draw.AddLine(point(-3, -7), point(-3, 5), ink, stroke);
                draw.AddLine(point(3, -5), point(3, 7), ink, stroke);
                break;
            }
            case Icon::more:
                draw.AddCircleFilled(point(-5, 0), scale, ink);
                draw.AddCircleFilled(center, scale, ink);
                draw.AddCircleFilled(point(5, 0), scale, ink);
                break;
            case Icon::filter:
                draw.AddLine(point(-7, -4), point(7, -4), ink, stroke);
                draw.AddLine(point(-5, 0), point(5, 0), ink, stroke);
                draw.AddLine(point(-2, 4), point(2, 4), ink, stroke);
                break;
            }
        }
    }

    bool search_field(const char *id, const char *hint, std::span<char> text, float height, float width) {
        const float font = ImGui::GetFontSize();
        const float scale = font / body_size;
        ImGui::SetNextItemWidth(width > 0 ? width : -FLT_MIN);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {27.0F * scale, (height - body_size) * scale / 2.0F});
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0F);
        const bool submitted =
            ImGui::InputTextWithHint(id, hint, text.data(), text.size(), ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::PopStyleVar(2);
        if (ImGui::IsItemVisible()) {
            const auto min = ImGui::GetItemRectMin();
            const auto max = ImGui::GetItemRectMax();
            const bool focused = ImGui::IsItemActive() || ImGui::IsItemFocused();
            auto &draw = *ImGui::GetWindowDrawList();
            draw.AddRect(min, max, input_outline(focused), ImGui::GetStyle().FrameRounding);
            const auto ink = ImGui::GetColorU32(ImGuiCol_TextDisabled);
            const ImVec2 lens{min.x + 13.0F * scale, (min.y + max.y) / 2.0F - scale};
            draw.PushClipRect(min, max, true);
            draw.AddCircle(lens, 4.0F * scale, ink, 0, 1.35F * scale);
            draw.AddLine({lens.x + 3.0F * scale, lens.y + 3.0F * scale},
                {lens.x + 6.0F * scale, lens.y + 6.0F * scale},
                ink,
                1.35F * scale);
            draw.PopClipRect();
        }
        return submitted;
    }

    PageEditor::Layout PageEditor::measure(
        std::uint32_t current, std::optional<std::uint64_t> total, std::string_view language) {
        const auto width = std::max(1.0F, ImGui::GetContentRegionAvail().x);
        const auto spacing = ImGui::GetStyle().ItemSpacing;
        const auto button = ImGui::GetFrameHeight();
        const auto digit_width = ImGui::CalcTextSize("0").x;
        const auto largest = std::min<std::uint64_t>(total.value_or(current), UINT32_MAX);
        const auto input_width =
            std::min(digit_width * static_cast<float>(std::max<std::size_t>(5, std::to_string(largest).size())) +
                    2.0F * ImGui::GetStyle().FramePadding.x,
                width);
        auto digits = total ? std::to_string(*total) : "—";
        for (auto position = total ? digits.size() : 0; position > 3;) {
            position -= 3;
            digits.insert(position, 1, ',');
        }
        auto total_text = localization::render(localization::message("ui.AssetPane.page_total", {digits}), language);
        const auto total_size = ImGui::CalcTextSize(total_text.c_str(), nullptr, false, width);
        const auto centered_width = width - 2.0F * (button + spacing.x);
        const bool separate_arrows = input_width > centered_width;
        const auto number_width = separate_arrows ? width : centered_width;
        const bool separate_total =
            input_width + spacing.x + total_size.x > number_width || total_size.y > ImGui::GetTextLineHeight();
        const auto height =
            button + (separate_arrows ? button + spacing.y : 0.0F) + (separate_total ? total_size.y + spacing.y : 0.0F);
        return {std::move(total_text), width, input_width, total_size.x, height, separate_arrows, separate_total};
    }

    void PageEditor::reset() {
        draft.fill(0);
        submit_after = 0;
        invalid = false;
        active = false;
    }

    std::optional<std::uint32_t> PageEditor::draw(const Layout &layout,
        std::uint32_t current,
        std::optional<std::uint64_t> total,
        std::optional<std::uint32_t> requested,
        bool has_previous,
        bool has_next,
        bool enabled,
        std::string_view language) {
        const auto start = ImGui::GetCursorPosX();
        const auto spacing = ImGui::GetStyle().ItemSpacing.x;
        const auto button = ImGui::GetFrameHeight();
        const auto center = [&](float item_width) {
            return start + std::max(0.0F, (layout.width - item_width) * 0.5F);
        };
        std::optional<std::uint32_t> target;
        const auto draw_next = [&] {
            ImGui::SameLine(start + std::max(button, layout.width - button));
            ImGui::BeginDisabled(!enabled || !has_next);
            if (tool_button(
                    "##next", Icon::next, localization::translate("ui.AssemblyPane.next_page", language).c_str())) {
                target = current + 1;
            }
            ImGui::EndDisabled();
        };
        ImGui::PushID("catalog-pager");
        ImGui::BeginDisabled(!enabled || !has_previous);
        if (tool_button("##previous",
                Icon::previous,
                localization::translate("ui.AssemblyPane.previous_page", language).c_str())) {
            target = current - 1;
        }
        ImGui::EndDisabled();
        const auto number_width = layout.input_width + (layout.separate_total ? 0.0F : spacing + layout.total_width);
        if (layout.separate_arrows) {
            draw_next();
            ImGui::SetCursorPosX(center(number_width));
        } else {
            ImGui::SameLine(center(number_width));
        }

        if (total == 0) {
            reset();
        } else if (!active && submit_after == 0) {
            const auto [end, ec] =
                std::to_chars(draft.data(), draft.data() + draft.size() - 1, requested.value_or(current));
            if (ec == std::errc{}) {
                *end = '\0';
            }
            invalid = false;
        }
        ImGui::BeginDisabled(!enabled || total == 0 || total == 1);
        if (invalid) {
            ImGui::PushStyleColor(ImGuiCol_Border, status_ink(true));
        }
        ImGui::SetNextItemWidth(layout.input_width);
        const bool submitted = ImGui::InputTextWithHint("##page",
            total == 0 ? "—" : "",
            draft.data(),
            draft.size(),
            ImGuiInputTextFlags_CharsDecimal | ImGuiInputTextFlags_AutoSelectAll |
                ImGuiInputTextFlags_EnterReturnsTrue);
        if (invalid) {
            ImGui::PopStyleColor();
        }
        active = ImGui::IsItemActive();
        if (ImGui::IsItemEdited()) {
            submit_after = ImGui::GetTime() + 0.7;
            invalid = false;
        }
        if (submitted || ImGui::IsItemDeactivatedAfterEdit() ||
            (submit_after > 0 && ImGui::GetTime() >= submit_after)) {
            submit_after = 0;
            const std::string_view value(draft.data());
            std::uint32_t page = 0;
            const auto [end, ec] = std::from_chars(value.data(), value.data() + value.size(), page);
            invalid = ec != std::errc{} || end != value.data() + value.size() || !page || (total && page > *total);
            if (!invalid && page != requested.value_or(current) && !target) {
                target = page;
            }
        }
        if (invalid) {
            const auto message = localization::translate(
                "message.catalog-controller.the_page_number_is_outside_the_current_results", language);
            ImGui::SetItemTooltip("%s", message.c_str());
        } else {
            ImGui::SetItemTooltip("%s",
                localization::translate("ui.AssetPane.page_number_enter_a_value_to_jump_automatically", language)
                    .c_str());
        }
        ImGui::EndDisabled();
        if (!layout.separate_total) {
            ImGui::SameLine();
            ImGui::AlignTextToFramePadding();
            ImGui::TextDisabled("%s", layout.total_text.c_str());
        }
        if (!layout.separate_arrows) {
            draw_next();
        }
        if (layout.separate_total) {
            ImGui::SetCursorPosX(center(layout.total_width));
            ImGui::PushTextWrapPos(start + layout.width);
            ImGui::TextDisabled("%s", layout.total_text.c_str());
            ImGui::PopTextWrapPos();
        }
        ImGui::PopID();
        return target;
    }

    bool tool_button(const char *id, Icon icon, const char *hint, float icon_scale, bool selected, ImVec2 size) {
        ImGui::PushStyleColor(ImGuiCol_Button, selected ? ImGui::GetStyleColorVec4(ImGuiCol_HeaderActive) : ImVec4{});
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0F);
        if (size.x <= 0.0F || size.y <= 0.0F) {
            size = {ImGui::GetFrameHeight(), ImGui::GetFrameHeight()};
        }
        const bool activated = ImGui::Button(id, size);
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
        if (ImGui::IsItemVisible()) {
            const auto min = ImGui::GetItemRectMin();
            const auto max = ImGui::GetItemRectMax();
            const auto ink =
                ImGui::GetColorU32(selected || ImGui::IsItemHovered() ? ImGuiCol_Text : ImGuiCol_TextDisabled);
            draw_icon(*ImGui::GetWindowDrawList(),
                icon,
                {(min.x + max.x) / 2.0F, (min.y + max.y) / 2.0F},
                ImGui::GetFontSize() / body_size * icon_scale,
                ink);
        }
        ImGui::SetItemTooltip("%s", hint);
        return activated;
    }

    void viewport_feedback(ImVec2 origin, ImVec2 size, const ViewportFeedback &feedback) {
        if (feedback.phase.empty()) {
            return;
        }
        const float scale = ImGui::GetWindowViewport()->DpiScale;
        const float width = std::min(274.0F * scale, size.x - 54.0F * scale);
        if (width < 84.0F * scale || size.y < 65.0F * scale) {
            return;
        }
        const float inset = 10.0F * scale;
        const float gap = 6.0F * scale;
        const float wrap = width - 2.0F * inset;
        const float line = ImGui::GetTextLineHeight();
        const float phase_height = ImGui::CalcTextSize(feedback.phase.c_str(), nullptr, false, wrap).y;
        const float detail_height =
            feedback.detail.empty() ? 0.0F : gap + ImGui::CalcTextSize(feedback.detail.c_str(), nullptr, false, wrap).y;
        const float spinner_height = feedback.busy ? 20.0F * scale + gap : 0.0F;
        const float meter_height = feedback.percent ? line + gap : 0.0F;
        const float height =
            std::min(size.y, inset * 2.0F + spinner_height + phase_height + meter_height + detail_height);
        const float center = origin.x + size.x * 0.5F;
        const ImVec2 min{center - width * 0.5F, origin.y + (size.y - height) * 0.5F};
        const ImVec2 max{min.x + width, min.y + height};
        auto &draw = *ImGui::GetWindowDrawList();
        constexpr auto track = IM_COL32(75, 89, 114, 255);
        constexpr auto accent = IM_COL32(163, 183, 252, 255);
        draw.PushClipRect(min, max, true);
        float y = min.y + inset;
        if (feedback.busy) {
            const ImVec2 middle{center, y + 10.0F * scale};
            constexpr float turn = 2.0F * std::numbers::pi_v<float>;
            const float phase = static_cast<float>(std::fmod(ImGui::GetTime(), 0.85) / 0.85) * turn;
            draw.AddCircle(middle, 9.0F * scale, track, 0, 2.0F * scale);
            draw.PathArcTo(middle, 9.0F * scale, phase, phase + 0.26F * turn, 12);
            draw.PathStroke(accent, 2.0F * scale);
            y += spinner_height;
        }
        const auto caption = [&](const std::string &label, ImU32 color) {
            const float text_width = ImGui::CalcTextSize(label.c_str(), nullptr, false, wrap).x;
            draw.AddText(nullptr, 0.0F, {center - text_width * 0.5F, y}, color, label.c_str(), nullptr, wrap);
        };
        const auto ink = ImGui::GetColorU32(viewport_foreground);
        caption(feedback.phase, ink);
        y += phase_height;
        if (feedback.percent) {
            y += gap;
            const auto label = std::to_string(*feedback.percent) + "%";
            const float meter_left = min.x + inset;
            const float meter_width = wrap - ImGui::CalcTextSize(label.c_str()).x - gap;
            const float meter_y = y + line * 0.5F;
            draw.AddRectFilled({meter_left, meter_y - 2.0F * scale},
                {meter_left + meter_width, meter_y + 2.0F * scale},
                track,
                2.0F * scale);
            draw.AddRectFilled({meter_left, meter_y - 2.0F * scale},
                {meter_left + meter_width * *feedback.percent / 100.0F, meter_y + 2.0F * scale},
                accent,
                2.0F * scale);
            draw.AddText({meter_left + meter_width + gap, y}, ink, label.c_str());
            y += line;
        }
        if (detail_height > 0.0F) {
            y += gap;
            caption(feedback.detail, IM_COL32(180, 193, 215, 255));
        }
        draw.PopClipRect();
    }

    std::string format_bytes(std::uint64_t bytes) {
        constexpr std::uint64_t mib = 1024 * 1024;
        if (bytes >= mib) {
            return std::format("{:.1f} MiB", static_cast<double>(bytes) / mib);
        }
        if (bytes >= 1024) {
            return std::format("{:.1f} KiB", static_cast<double>(bytes) / 1024);
        }
        return std::format("{} B", bytes);
    }

    std::string progress_count(
        std::uint64_t completed, std::optional<std::uint64_t> total, std::string_view unit, std::string_view language) {
        if (unit == "bytes") {
            if (total && *total > 0) {
                return format_bytes(completed) + " / " + format_bytes(*total);
            }
            return completed > 0 ? format_bytes(completed) : std::string{};
        }
        if (total && *total > 0) {
            return std::format("{} / {}", completed, *total);
        }
        return completed > 0
            ? localization::render(localization::message("ui.Notifications.processed", {completed}), language)
            : std::string{};
    }

    float toolbar_button_width(const char *label) {
        return ImGui::CalcTextSize(label, nullptr, true).x + 2.5F * ImGui::GetFontSize();
    }

    bool toolbar_button(Icon glyph, const char *label, bool selected) {
        const float font = ImGui::GetFontSize();
        const auto ink = ImGui::GetStyleColorVec4(selected ? ImGuiCol_NavCursor : ImGuiCol_TextDisabled);
        ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, {1.0F, 0.5F});
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0F);
        ImGui::PushStyleColor(ImGuiCol_Button, selected ? ImGui::GetStyleColorVec4(ImGuiCol_Header) : ImVec4{});
        ImGui::PushStyleColor(ImGuiCol_Text, ink);
        const bool activated = ImGui::Button(label, {toolbar_button_width(label), 0.0F});
        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar(2);
        if (ImGui::IsItemVisible()) {
            const auto min = ImGui::GetItemRectMin();
            const auto max = ImGui::GetItemRectMax();
            draw_icon(*ImGui::GetWindowDrawList(),
                glyph,
                {min.x + font, (min.y + max.y) / 2.0F},
                font / body_size,
                ImGui::GetColorU32(ink));
        }
        return activated;
    }

    bool selectable_row(const char *label, bool selected, ImGuiSelectableFlags flags, float height) {
        ImGui::PushStyleColor(
            ImGuiCol_HeaderHovered, ImGui::GetStyleColorVec4(selected ? ImGuiCol_Header : ImGuiCol_HeaderHovered));
        const bool activated = ImGui::Selectable(label, selected, flags, {0.0F, height});
        ImGui::PopStyleColor();
        return activated;
    }

    void icon(Icon glyph, float size) {
        const float scale = ImGui::GetFontSize() / body_size;
        const float extent = size * scale;
        const auto pos = ImGui::GetCursorScreenPos();
        ImGui::Dummy({extent, extent});
        draw_icon(*ImGui::GetWindowDrawList(),
            glyph,
            {pos.x + extent / 2.0F, pos.y + extent / 2.0F},
            extent / 20.0F,
            ImGui::GetColorU32(ImGuiCol_TextDisabled));
    }

    bool navigation_item(const char *id, Icon glyph, const char *label, bool selected, bool stacked) {
        const float scale = ImGui::GetFontSize() / body_size;
        const float height = (stacked ? 46.0F : 38.0F) * scale;
        const auto selection = ImGui::GetStyleColorVec4(ImGuiCol_Header);
        ImGui::PushStyleColor(ImGuiCol_Button, selected ? selection : ImVec4{});
        ImGui::PushStyleColor(
            ImGuiCol_ButtonHovered, selected ? selection : ImGui::GetStyleColorVec4(ImGuiCol_ButtonHovered));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0F);
        const bool activated = ImGui::Button(id, {-FLT_MIN, height});
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(2);
        if (ImGui::IsItemVisible()) {
            const auto min = ImGui::GetItemRectMin();
            const auto max = ImGui::GetItemRectMax();
            const auto mid = (min.y + max.y) / 2.0F;
            const auto ink = ImGui::GetColorU32(selected ? ImGuiCol_NavCursor : ImGuiCol_TextDisabled);
            auto &draw = *ImGui::GetWindowDrawList();
            draw.PushClipRect(min, max, true);
            if (stacked) {
                const auto center = (min.x + max.x) / 2.0F;
                draw_icon(draw, glyph, {center, mid - 7.0F * scale}, scale, ink);
                const float width = std::max(1.0F, ImGui::CalcTextSize(label).x);
                const float font_size = std::min(10.0F, body_size * (max.x - min.x - 2.0F * scale) / width);
                ImGui::PushFont(nullptr, font_size);
                draw.AddText({center - ImGui::CalcTextSize(label).x / 2.0F, mid + 4.0F * scale}, ink, label);
                ImGui::PopFont();
            } else {
                draw_icon(draw, glyph, {min.x + 18.0F * scale, mid}, scale, ink);
                draw.AddText({min.x + 36.0F * scale, mid - ImGui::GetTextLineHeight() / 2.0F}, ink, label);
            }
            draw.PopClipRect();
        }
        if (stacked) {
            ImGui::SetItemTooltip("%s", label);
        }
        return activated;
    }

    void heading(const char *label, float size) {
        ImGui::PushFont(nullptr, size);
        ImGui::TextUnformatted(label);
        ImGui::PopFont();
    }

    void detail(const char *label) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        ImGui::TextWrapped("%s", label);
        ImGui::PopStyleColor();
    }

    void field_label(const char *label) {
        ImGui::TextUnformatted(label);
        const float scale = ImGui::GetFontSize() / body_size;
        ImGui::SetNextItemWidth(std::min(360.0F * scale, ImGui::GetContentRegionAvail().x));
    }

    bool checkbox(const char *label, bool &value) {
        const float scale = ImGui::GetFontSize() / body_size;
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {ImGui::GetStyle().FramePadding.x, 2.0F * scale});
        const bool changed = ImGui::Checkbox(label, &value);
        ImGui::PopStyleVar();
        return changed;
    }

    bool primary_button(const char *label) {
        const auto fill = ImGui::GetStyleColorVec4(ImGuiCol_NavCursor);
        const auto ink = ImGui::GetStyleColorVec4(ImGuiCol_WindowBg);
        ImGui::PushStyleColor(ImGuiCol_Button, fill);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, {fill.x * 0.91F, fill.y * 0.91F, fill.z * 0.91F, fill.w});
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, {fill.x * 0.82F, fill.y * 0.82F, fill.z * 0.82F, fill.w});
        ImGui::PushStyleColor(ImGuiCol_Text, ink);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0F);
        const bool pressed = ImGui::Button(label);
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(4);
        return pressed;
    }
}
