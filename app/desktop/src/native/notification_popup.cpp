#include "notification_popup.hpp"
#include "widgets.hpp"
#include <qcodex/localization/catalog.hpp>
#include <algorithm>
#include <utility>

namespace qcodex::desktop {
    namespace {
        using application::NotificationAction;
        using application::NotificationCenter;
        using application::NotificationSnapshot;
        using application::NotificationState;

        const char *status_label(const NotificationSnapshot &task) {
            switch (task.state) {
            case NotificationState::active:
                if (task.cancel_requested) {
                    return "ui.Main.cancelling";
                }
                if (task.activity.paused) {
                    return "ui.TaskList.paused";
                }
                if (task.activity.pause_requested) {
                    return "ui.TaskList.pausing";
                }
                return task.activity.waiting ? "message.transfer-tasks.waiting" : "message.transfer-tasks.processing";
            case NotificationState::succeeded:
                return "ui.TransferTasksPane.completed";
            case NotificationState::failed:
                return "ui.TransferTasksPane.failed";
            case NotificationState::cancelled:
                return "message.transfer-tasks.cancelled";
            case NotificationState::information:
                return "ui.Notifications.information";
            case NotificationState::warning:
                return "ui.Notifications.warning";
            }
            return "";
        }

        ImU32 status_color(NotificationState state) {
            switch (state) {
            case NotificationState::active:
                return ImGui::GetColorU32(ImGuiCol_NavCursor);
            case NotificationState::succeeded:
                return ui::status_ink(false);
            case NotificationState::failed:
            case NotificationState::warning:
                return ui::status_ink(true);
            default:
                return ImGui::GetColorU32(ImGuiCol_TextDisabled);
            }
        }

        void draw_symbol(NotificationState state, float scale) {
            const auto start = ImGui::GetCursorScreenPos();
            ImGui::Dummy({22.0F * scale, 22.0F * scale});
            const ImVec2 center{start.x + 11.0F * scale, start.y + 11.0F * scale};
            auto &draw = *ImGui::GetWindowDrawList();
            const auto ink = status_color(state);
            draw.AddCircleFilled(center, 10.0F * scale, (ink & ~IM_COL32_A_MASK) | (30u << IM_COL32_A_SHIFT));
            const auto p = [center, scale](float x, float y) {
                return ImVec2{center.x + x * scale, center.y + y * scale};
            };
            switch (state) {
            case NotificationState::succeeded:
                draw.AddLine(p(-4, 0), p(-1, 3), ink, 1.4F * scale);
                draw.AddLine(p(-1, 3), p(4, -3), ink, 1.4F * scale);
                break;
            case NotificationState::failed:
            case NotificationState::warning:
                draw.AddLine(p(0, -4), p(0, 0.5F), ink, 1.5F * scale);
                draw.AddCircleFilled(p(0, 3.5F), scale, ink);
                break;
            case NotificationState::cancelled:
                draw.AddLine(p(-3, 0), p(3, 0), ink, 1.5F * scale);
                break;
            case NotificationState::information:
                draw.AddCircleFilled(p(0, -3.5F), scale, ink);
                draw.AddLine(p(0, -0.5F), p(0, 4), ink, 1.5F * scale);
                break;
            case NotificationState::active:
                draw.AddCircle(center, 4.5F * scale, ink, 0, 1.25F * scale);
                draw.AddCircleFilled(center, 1.25F * scale, ink);
                break;
            }
        }

        bool text_action(const std::string &label) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4{});
            ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0F);
            const bool clicked = ImGui::Button(label.c_str());
            ImGui::PopStyleVar();
            ImGui::PopStyleColor();
            return clicked;
        }

        float button_width(const std::string &label) {
            return ImGui::CalcTextSize(label.c_str(), nullptr, true).x + 2 * ImGui::GetStyle().FramePadding.x;
        }

        void draw_caption(const std::string &label, const std::string &value, ImU32 value_ink) {
            const float width = ImGui::GetContentRegionAvail().x;
            const float left = ImGui::GetCursorPosX();
            const float value_width = ImGui::CalcTextSize(value.c_str()).x;
            if (!label.empty()) {
                ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetColorU32(ImGuiCol_TextDisabled));
                ImGui::TextWrapped("%s", label.c_str());
                ImGui::PopStyleColor();
            }
            if (value.empty()) {
                return;
            }
            const float inset = std::max(0.0F, width - value_width);
            if (label.empty()) {
                ImGui::SetCursorPosX(left + inset);
            } else if (ImGui::CalcTextSize(label.c_str()).x + ImGui::GetStyle().ItemSpacing.x <= inset) {
                ImGui::SameLine();
                ImGui::SetCursorPosX(left + inset);
            }
            ImGui::PushStyleColor(ImGuiCol_Text, value_ink);
            if (value_width <= width) {
                ImGui::TextUnformatted(value.c_str());
            } else {
                ImGui::TextWrapped("%s", value.c_str());
            }
            ImGui::PopStyleColor();
        }

        void draw_row(const NotificationSnapshot &task, std::string_view language, float scale) {
            const auto text = [language](std::string_view id) {
                return localization::translate(id, language);
            };
            const auto id = std::to_string(task.id);
            ImGui::PushID(id.c_str());
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            draw_symbol(task.state, scale);

            ImGui::TableSetColumnIndex(1);
            ImGui::TextWrapped("%s", localization::render(task.title, language).c_str());
            const auto estimated = task.progress.estimated_percent;
            const auto total = task.progress.total.value_or(0);
            auto detail = localization::render(task.progress.detail, language);
            std::string count;
            if (task.active() || task.state == NotificationState::cancelled ||
                task.state == NotificationState::failed) {
                if (task.progress.unit == "indexes" && total > task.progress.completed) {
                    count = localization::render(
                        localization::message("ui.Notifications.index_position", {task.progress.completed + 1, total}),
                        language);
                } else {
                    count =
                        ui::progress_count(task.progress.completed, task.progress.total, task.progress.unit, language);
                }
                if (task.active() && task.progress.stage_started && !task.cancel_requested) {
                    const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(
                        std::chrono::steady_clock::now() - *task.progress.stage_started)
                                             .count();
                    if (!total || seconds >= 5) {
                        if (!count.empty()) {
                            count += " · ";
                        }
                        count += localization::render(
                            localization::message("ui.Notifications.stage_elapsed", {seconds}), language);
                    }
                }
                if (estimated) {
                    const auto percent = std::to_string(*estimated) + "%";
                    count = count.empty() ? percent : percent + " · " + count;
                }
            }
            if (task.active()) {
                if (detail.empty() || task.cancel_requested || task.activity.paused || task.activity.pause_requested ||
                    task.activity.waiting) {
                    detail = text(status_label(task));
                }
                draw_caption(detail, count, ImGui::GetColorU32(ImGuiCol_TextDisabled));
                if (estimated || total > 0) {
                    const float progress = estimated
                        ? static_cast<float>(*estimated) / 100.0F
                        : static_cast<float>(static_cast<double>(task.progress.completed) / total);
                    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 2.0F * scale);
                    ImGui::ProgressBar(
                        std::clamp(progress, 0.0F, 1.0F), {ImGui::GetContentRegionAvail().x, 4.0F * scale}, "");
                    ImGui::PopStyleVar();
                }
            } else {
                if (task.failure) {
                    const auto failure = localization::render(task.failure->message, language);
                    if (detail.empty()) {
                        detail = failure;
                    } else if (!failure.empty() && detail != failure) {
                        detail += " · " + failure;
                    }
                }
                const auto status = text(status_label(task));
                if (!count.empty()) {
                    detail = detail.empty() ? count : detail + " · " + count;
                }
                draw_caption(detail, status, status_color(task.state));
            }

            ImGui::TableSetColumnIndex(2);
            const float right = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
            if (task.active()) {
                const bool can_pause = task.activity.paused ? task.resumable : task.pausable;
                const auto pause = text(task.activity.paused ? "ui.TaskList.resume"
                        : task.activity.pause_requested      ? "ui.TaskList.pausing"
                                                             : "ui.TaskList.pause");
                const auto cancel = text("ui.CharactersPane.cancel");
                if (can_pause || task.cancellable) {
                    const float width = (can_pause ? button_width(pause) : 0.0F) +
                        (task.cancellable ? button_width(cancel) : 0.0F) +
                        (can_pause && task.cancellable ? ImGui::GetStyle().ItemSpacing.x : 0.0F);
                    ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), right - width));
                }
                if (can_pause) {
                    ImGui::BeginDisabled(
                        task.cancel_requested || (!task.activity.paused && task.activity.pause_requested));
                    if (text_action(pause)) {
                        NotificationCenter::request(
                            task.id, task.activity.paused ? NotificationAction::resume : NotificationAction::pause);
                    }
                    ImGui::EndDisabled();
                    if (task.cancellable) {
                        ImGui::SameLine();
                    }
                }
                if (task.cancellable) {
                    ImGui::BeginDisabled(task.cancel_requested);
                    if (text_action(cancel)) {
                        NotificationCenter::request(task.id, NotificationAction::cancel);
                    }
                    ImGui::EndDisabled();
                }
            } else {
                ImGui::SetCursorPosX(right - ImGui::GetFrameHeight());
                if (ui::tool_button("##dismiss", ui::Icon::close, text("ui.Notifications.dismiss").c_str(), 0.72F)) {
                    NotificationCenter::dismiss(task.id);
                }
            }
            ImGui::PopID();
        }
    }

    NotificationView::NotificationView()
        : subscription(NotificationCenter::OnChanged().Subscribe([pending = std::weak_ptr(dirty)](std::uint64_t) {
              if (const auto signal = pending.lock()) {
                  signal->store(true);
              }
          })) {}

    const NotificationViewSnapshot &NotificationView::refresh() {
        if (dirty->exchange(false)) {
            displayed.entries = NotificationCenter::snapshots();
            displayed.active_count = std::ranges::count_if(displayed.entries, &NotificationSnapshot::active);
        }
        return displayed;
    }

    void NotificationPopup::request_visible(bool visible) {
        requested = visible;
    }

    void NotificationPopup::draw(
        ImVec2 anchor, bool toggle, const NotificationViewSnapshot &view, std::string_view language) {
        constexpr const char *popup_id = "##notification-popup";
        const bool open = ImGui::IsPopupOpen(popup_id);
        const bool want_open = std::exchange(requested, std::nullopt).value_or(toggle ? !open : open);
        if (want_open && !open) {
            ImGui::OpenPopup(popup_id, ImGuiPopupFlags_NoOpenOverExistingPopup);
        }
        shown = false;
        if (!ImGui::IsPopupOpen(popup_id)) {
            return;
        }

        const auto *viewport = ImGui::GetMainViewport();
        const float scale = viewport->DpiScale;
        const float width = std::max(1.0F, std::min(448.0F * scale, anchor.x - viewport->WorkPos.x - 12.0F * scale));
        const auto history_count = view.entries.size() - view.active_count;
        const bool empty = history ? history_count == 0 : view.active_count == 0;
        const float ideal_height = empty ? 121.0F : std::clamp(content_heights[history], 142.0F, 440.0F);
        const float height =
            std::max(1.0F, std::min(ideal_height * scale, anchor.y - viewport->WorkPos.y - 20.0F * scale));
        ImGui::SetNextWindowViewport(viewport->ID);
        ImGui::SetNextWindowPos({anchor.x, anchor.y - 8.0F * scale}, ImGuiCond_Always, {1.0F, 1.0F});
        ImGui::SetNextWindowSize({width, height}, ImGuiCond_Always);
        ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 10.0F * scale);
        const float padding_y = 8.0F * scale;
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {12.0F * scale, padding_y});
        constexpr ImGuiWindowFlags flags = ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
        const bool draw_popup = ImGui::BeginPopup(popup_id, flags);
        ImGui::PopStyleVar(2);
        if (!draw_popup) {
            return;
        }

        const auto text = [language](std::string_view id) {
            return localization::translate(id, language);
        };
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {6.0F * scale, 3.0F * scale});
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {7.0F * scale, 4.0F * scale});
        const float right = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
        const float header_y = ImGui::GetCursorPosY();
        const float header_height = ImGui::GetFrameHeight();
        ImGui::SetCursorPosY(header_y + (header_height - 16.0F * scale) * 0.5F);
        ui::icon(ui::Icon::bell, 16.0F);
        ImGui::SameLine();
        ImGui::SetCursorPosY(header_y);
        ImGui::AlignTextToFramePadding();
        ui::heading(text("ui.Main.background_tasks").c_str(), ui::body_size);
        ImGui::SameLine(right - header_height);
        ImGui::SetCursorPosY(header_y);
        if (ui::tool_button(
                "##close-notifications", ui::Icon::close, text("ui.Main.close_background_tasks").c_str(), 0.82F) ||
            !want_open) {
            ImGui::CloseCurrentPopup();
            ImGui::PopStyleVar(2);
            ImGui::EndPopup();
            return;
        }
        shown = true;

        const auto active_label =
            localization::render(localization::message("ui.Notifications.active_tab", {view.active_count}), language) +
            "###active";
        const auto history_label = text("ui.Notifications.history_tab") + "###history";
        const bool show_clear = history && history_count > 0;
        const auto clear = text("ui.Main.clear_finished");
        const bool clear_inline = show_clear &&
            button_width(active_label) + button_width(history_label) + button_width(clear) +
                    2.0F * ImGui::GetStyle().ItemSpacing.x <=
                ImGui::GetContentRegionAvail().x;
        const auto tab_y = ImGui::GetCursorPosY();
        if (text_action(active_label)) {
            history = false;
        }
        const auto active_min = ImGui::GetItemRectMin();
        const auto active_max = ImGui::GetItemRectMax();
        ImGui::SameLine();
        if (text_action(history_label)) {
            history = true;
        }
        const auto selected_min = history ? ImGui::GetItemRectMin() : active_min;
        const auto selected_max = history ? ImGui::GetItemRectMax() : active_max;
        bool cleared = false;
        if (history && show_clear) {
            if (clear_inline) {
                ImGui::SameLine(right - button_width(clear));
                ImGui::SetCursorPosY(tab_y);
            }
            if (text_action(clear)) {
                NotificationCenter::clear_finished();
                cleared = true;
            }
        }
        ImGui::Separator();
        ImGui::GetWindowDrawList()->AddLine({selected_min.x + 5.0F * scale, selected_max.y + scale},
            {selected_max.x - 5.0F * scale, selected_max.y + scale},
            ImGui::GetColorU32(ImGuiCol_NavCursor),
            2.0F * scale);

        if (history ? history_count == 0 || cleared : view.active_count == 0) {
            const auto label = text(history ? "ui.Notifications.empty_history" : "ui.Notifications.empty_active");
            const auto available = ImGui::GetContentRegionAvail();
            const auto cursor = ImGui::GetCursorPos();
            const auto size = ImGui::CalcTextSize(label.c_str());
            ImGui::SetCursorPos({cursor.x + std::max(0.0F, (available.x - size.x) / 2.0F),
                cursor.y + std::max(0.0F, (available.y - size.y) / 2.0F)});
            ImGui::TextDisabled("%s", label.c_str());
        } else {
            const float chrome_height = ImGui::GetCursorPosY() + padding_y;
            const auto list_id = history ? "##history-list" : "##active-list";
            if (ImGui::BeginChild(list_id)) {
                const float start = ImGui::GetCursorPosY();
                const auto action_width = [&](const NotificationSnapshot &task) {
                    const bool toggle_pause = task.activity.paused ? task.resumable : task.pausable;
                    const auto pause = text(task.activity.paused ? "ui.TaskList.resume"
                            : task.activity.pause_requested      ? "ui.TaskList.pausing"
                                                                 : "ui.TaskList.pause");
                    return (toggle_pause ? button_width(pause) : 0.0F) +
                        (task.cancellable ? button_width(text("ui.CharactersPane.cancel")) : 0.0F) +
                        (toggle_pause && task.cancellable ? ImGui::GetStyle().ItemSpacing.x : 0.0F);
                };
                float actions_width = history ? ImGui::GetFrameHeight() : 1.0F;
                if (!history) {
                    for (const auto &entry : view.entries) {
                        if (entry.active()) {
                            actions_width = std::max(actions_width, action_width(entry));
                        }
                    }
                }
                ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, {3.0F * scale, 6.0F * scale});
                constexpr ImGuiTableFlags table_flags = ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_BordersInnerH |
                    ImGuiTableFlags_NoPadOuterX | ImGuiTableFlags_NoSavedSettings;
                if (ImGui::BeginTable("##notification-rows", 3, table_flags)) {
                    ImGui::TableSetupColumn("##symbol", ImGuiTableColumnFlags_WidthFixed, 24.0F * scale);
                    ImGui::TableSetupColumn("##message", ImGuiTableColumnFlags_WidthStretch);
                    ImGui::TableSetupColumn("##actions", ImGuiTableColumnFlags_WidthFixed, actions_width);
                    for (const auto &entry : view.entries) {
                        if (entry.active() != history) {
                            draw_row(entry, language, scale);
                        }
                    }
                    ImGui::EndTable();
                }
                ImGui::PopStyleVar();
                content_heights[history] = (chrome_height + ImGui::GetCursorPosY() - start) / scale;
            }
            ImGui::EndChild();
        }
        ImGui::PopStyleVar(2);
        ImGui::EndPopup();
    }
}
