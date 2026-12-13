#include "update_pane.hpp"
#include "widgets.hpp"
#include <qcodex/localization/catalog.hpp>
#include <imgui.h>
#include <SDL3/SDL.h>
#include <algorithm>
#include <format>

namespace qcodex::desktop {
    UpdatePane::UpdatePane(jobs::Executor &jobs, std::filesystem::path data_root, std::string version)
        : data_root(std::move(data_root)), current(std::move(version)), requests(jobs, jobs::Lane::io) {}

    void UpdatePane::check_on_first_open() {
        if (phase == Phase::idle) {
            start({}, false);
        }
    }

    void UpdatePane::start(std::filesystem::path local, bool download) {
        failure = {};
        phase = download ? Phase::downloading : local.empty() || releases.empty() ? Phase::checking : Phase::preparing;
        if (download || !local.empty()) {
            notice = application::NotificationCenter::begin(localization::message("ui.UpdateDialog.update"));
            notice.update({.detail = localization::Text(localization::message(phase_text(phase)))});
        }
        task = requests.launch("desktop.portable-update",
            [layout = layout,
                current = current,
                known = releases,
                selected = selected,
                local = std::move(local),
                download,
                notice = notice](jobs::TaskContext &context) mutable -> tasks::Result<Report> {
            Report report;
            diagnostics::Failure failure;
            const auto stop = context.stop_token();
            const auto progress = [&](jobs::Progress status) {
                if (notice) {
                    notice.update({.progress = application::NotificationProgress{status.stage_id,
                                       localization::message(status.stage_id),
                                       status.unit,
                                       status.completed,
                                       status.total}});
                }
                context.report(std::move(status));
            };
            if (!download && (local.empty() || known.empty()) &&
                !application::newer_releases(current, known, report.missing_package, failure, stop)) {
                return failure;
            }
            report.releases = std::move(known);
            if (!download && local.empty()) {
                if (!report.releases.empty() && !layout.root.empty()) {
                    const auto &release = report.releases.front();
                    if (update::package_prepared(layout, release.version, release.sha256)) {
                        report.prepared = release;
                    }
                }
                return report;
            }
            if (!download) {
                application::ReleasePackage match;
                if (!application::match_release_archive(local, report.releases, match, failure, stop)) {
                    return failure;
                }
                selected = std::move(match);
            }
            std::error_code error;
            std::filesystem::create_directories(layout.state(), error);
            if (error) {
                return diagnostics::Failure{"update_staging", error.message()};
            }
            if (download) {
                local = layout.state() / (selected->version + "-" + selected->sha256 + ".zip");
                if (!application::download_release(*selected, local, [&](auto done, auto total) {
                    progress({"ui.UpdateDialog.downloading", {}, "bytes", done, total});
                }, failure, stop)) {
                    return failure;
                }
            }
            progress({"ui.UpdateDialog.preparing", {}});
            if (!update::prepare_package(
                    layout, selected->version, local, selected->size, selected->sha256, [&](auto done, auto total) {
                progress({"ui.UpdateDialog.preparing", {}, "files", done, total});
            }, failure, stop)) {
                return failure;
            }
            if (download) {
                std::filesystem::remove(local, error);
            }
            report.prepared = std::move(selected);
            return report;
        });
        if (notice) {
            notice.update({.actions = application::NotificationActions{.cancel = [work = task.view()] {
                work.cancel();
            }}});
        }
    }

    void UpdatePane::poll() {
        if (archive) {
            std::filesystem::path path;
            diagnostics::Failure picker_failure;
            if (archive->take(path, picker_failure)) {
                archive.reset();
                if (!picker_failure.code.empty()) {
                    failure = std::move(picker_failure);
                    phase = Phase::failed;
                } else if (!path.empty()) {
                    start(std::move(path), false);
                }
            }
        }
        if (!task.valid() || !task.ready()) {
            return;
        }
        auto result = task.get();
        task = {};
        if (!result) {
            failure = result.error();
            const bool cancelled = failure.kind == diagnostics::FailureKind::cancelled || failure.code == "cancelled";
            phase = cancelled ? Phase::cancelled : Phase::failed;
            if (notice) {
                if (cancelled) {
                    notice.finish({.cancelled = true});
                } else {
                    notice.finish({.failure = failure});
                }
                notice = {};
            }
            return;
        }
        auto report = std::move(result).value();
        releases = std::move(report.releases);
        const bool prepared = report.prepared.has_value();
        selected = prepared    ? std::move(report.prepared)
            : releases.empty() ? std::nullopt
                               : std::optional{releases.front()};
        phase = prepared             ? Phase::ready
            : selected               ? Phase::available
            : report.missing_package ? Phase::no_package
                                     : Phase::current;
        if (notice) {
            notice.finish({.detail = localization::message(phase_text(phase))});
            notice = {};
        }
    }

    void UpdatePane::cancel_install() {
        armed = false;
    }

    bool UpdatePane::commit_close(bool chinese, diagnostics::Failure &error) {
        if (!armed) {
            return true;
        }
        update::Handle updater;
        return update::start_updater(layout, selected->version, data_root, chinese, updater, error);
    }

    const char *UpdatePane::phase_text(Phase phase) {
        switch (phase) {
        case Phase::idle:
            return "ui.UpdateDialog.idle";
        case Phase::checking:
            return "ui.UpdateDialog.checking";
        case Phase::downloading:
            return "ui.UpdateDialog.downloading";
        case Phase::preparing:
            return "ui.UpdateDialog.preparing";
        case Phase::current:
            return "ui.UpdateDialog.current";
        case Phase::available:
            return "ui.UpdateDialog.available";
        case Phase::no_package:
            return "ui.UpdateDialog.no_package";
        case Phase::ready:
            return "ui.UpdateDialog.ready";
        case Phase::failed:
            return "ui.UpdateDialog.failed";
        case Phase::cancelled:
            return "ui.UpdateDialog.cancelled";
        }
        return "ui.UpdateDialog.idle";
    }

    bool UpdatePane::draw(std::string_view language) {
        const auto text = [&](std::string_view key) {
            return localization::translate(key, language);
        };
        const auto summary = selected
            ? localization::message("ui.UpdateDialog.version_pair", {current, selected->version})
            : localization::message("ui.AboutDialog.version", {current});
        ui::heading(localization::render(summary, language).c_str());
        if (selected) {
            auto package = ui::format_bytes(selected->size);
            if (selected->preview) {
                package += " · " + text("ui.UpdateDialog.preview");
            }
            ui::detail(package.c_str());
        }

        const auto work = task.view().snapshot();
        const bool busy = task.valid();
        const auto &reported_stage = work.progress.stage_id;
        const bool update_stage =
            reported_stage == "ui.UpdateDialog.downloading" || reported_stage == "ui.UpdateDialog.preparing";
        ImGui::Spacing();
        const auto status = text(work.cancel_requested ? "ui.Main.cancelling"
                : update_stage                         ? reported_stage
                                                       : phase_text(phase));
        ImGui::TextWrapped("%s", status.c_str());
        if (busy) {
            const auto &progress = work.progress;
            const bool determinate = progress.total && *progress.total;
            const float fraction = determinate
                ? static_cast<float>(static_cast<double>(progress.completed) / *progress.total)
                : -static_cast<float>(ImGui::GetTime());
            ImGui::ProgressBar(fraction, {-1.0F, 0.0F}, "");
            if (determinate) {
                const auto counts = progress.unit == "bytes"
                    ? ui::format_bytes(progress.completed) + " / " + ui::format_bytes(*progress.total)
                    : std::to_string(progress.completed) + " / " + std::to_string(*progress.total);
                ui::detail(counts.c_str());
            }
        }
        if (phase == Phase::failed && !failure.code.empty()) {
            ui::detail(localization::render(failure.message, language).c_str());
        }

        ImGui::Spacing();
        ImGui::Separator();
        const bool can_install = phase == Phase::ready;
        const bool can_download = selected && !layout.root.empty();
        const char *action = "ui.UpdateDialog.check";
        if (busy) {
            action = "ui.CharactersPane.cancel";
        } else if (can_install) {
            action = "ui.UpdateDialog.install";
        } else if (can_download) {
            action = "ui.UpdateDialog.download";
        } else if (selected) {
            action = "ui.UpdateDialog.release_page";
        }

        ImGui::BeginDisabled(static_cast<bool>(archive) || armed || work.cancel_requested);
        const float right = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
        bool has_secondary = false;
        const auto button_width = [](const std::string &label) {
            return ImGui::CalcTextSize(label.c_str()).x + 2.0F * ImGui::GetStyle().FramePadding.x;
        };
        const auto next_button_x = [] {
            return ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x + ImGui::GetStyle().ItemSpacing.x;
        };
        const auto secondary = [&](const std::string &label) {
            if (has_secondary && next_button_x() + button_width(label) <= right) {
                ImGui::SameLine(next_button_x());
            }
            has_secondary = true;
            return ImGui::SmallButton(label.c_str());
        };
        const auto put_action = [&](float x) {
            if (has_secondary && x >= next_button_x()) {
                ImGui::SameLine(x);
            } else {
                ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), x));
            }
        };
        const bool recheck = !busy && !can_install && selected && secondary(text("ui.UpdateDialog.check"));
        if (!busy && !can_install && !layout.root.empty() && secondary(text("ui.UpdateDialog.choose"))) {
            archive = FolderDialog::open_zip();
        }
        if (!busy && (can_install || can_download) && secondary(text("ui.UpdateDialog.release_page"))) {
            SDL_OpenURL(selected->page_url.c_str());
        }
        const auto label = text(action);
        put_action(right - button_width(label));
        const bool clicked = ui::primary_button(label.c_str());
        ImGui::EndDisabled();
        if (recheck) {
            start({}, false);
        }
        if (clicked) {
            if (busy) {
                notice.update({.cancelling = true});
                task.cancel();
            } else if (can_install) {
                armed = true;
                return true;
            } else if (can_download) {
                start({}, true);
            } else if (selected) {
                SDL_OpenURL(selected->page_url.c_str());
            } else {
                start({}, false);
            }
        }
        return false;
    }

}
