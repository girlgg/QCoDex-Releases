#include "render_pane.hpp"
#include <qcodex/io/path.hpp>
#include <qcodex/localization/catalog.hpp>
#include <imgui.h>

namespace qcodex::desktop {
    namespace {
        constexpr std::array techniques{
            render::Technique::forward, render::Technique::deferred, render::Technique::path_tracing};
    }

    RenderPane::RenderPane(const Services &services) : services(services) {}

    void RenderPane::choose_output(const SceneView &view,
        std::shared_ptr<const sequence::Playback> playback,
        const render::DenoiseOptions &denoise) {
        application::RenderRequest options;
        auto &capture = options.settings;
        capture.width = width > 0 ? static_cast<std::uint32_t>(width) : 0;
        capture.height = height > 0 ? static_cast<std::uint32_t>(height) : 0;
        capture.path_samples = samples > 0 ? static_cast<std::uint32_t>(samples) : 0;
        capture.path_max_depth = depth > 0 ? static_cast<std::uint32_t>(depth) : 0;
        capture.technique = techniques[technique];
        capture.denoise = denoise;
        options.playback = std::move(playback);
        options.first_frame = options.playback ? first : 0;
        options.last_frame = options.playback ? last : 0;
        options.frames_per_second = fps;
        preview::RenderInput frozen;
        if (preview::validate_capture_settings(capture, failure) &&
            view.freeze_render({capture.width, capture.height}, frozen, failure)) {
            options.source = std::move(frozen);
            request = std::move(options);
            folder = FolderDialog::open();
        }
    }

    void RenderPane::poll() {
        if (folder) {
            std::filesystem::path path;
            if (folder->take(path, failure)) {
                folder.reset();
                if (path.empty()) {
                    request.reset();
                } else {
                    request->output = std::move(path);
                    if (application::validate_render_request(*request, failure)) {
                        if (!renderer) {
                            renderer = std::make_unique<application::OfflineRendering>(services.jobs,
                                services.workspace.exports,
                                services.workspace.catalog,
                                *services.materials.compiler,
                                services.materials.shaders);
                        }
                        report.reset();
                        notice = application::NotificationCenter::begin(
                            localization::message("ui.Workspace.offline_render"));
                        task = renderer->start_async(
                            std::move(*request), [notice = notice](const application::NotificationProgress &progress) {
                            notice.update({.progress = progress});
                        });
                        const auto running = task.view();
                        notice.update({.actions = application::NotificationActions{.cancel = [running] {
                            running.cancel();
                        }, .pause = [running] {
                            running.pause();
                        }, .resume = [running] {
                            running.resume();
                        }}});
                    }
                    request.reset();
                }
            }
        }
        if (task.valid()) {
            const auto status = task.view().snapshot();
            notice.update({.activity = application::NotificationActivity{
                               status.state == jobs::State::queued, status.paused, status.pause_requested}});
            if (!task.ready()) {
                return;
            }
            auto completed = task.get();
            task = {};
            if (completed) {
                notice.finish();
            } else if (completed.error().kind == diagnostics::FailureKind::cancelled) {
                notice.finish({.cancelled = true});
            } else {
                failure = completed.error();
                notice.finish({.failure = failure});
            }
            if (completed.has_value()) {
                report = std::move(completed).value();
            }
            notice = {};
        }
    }

    void RenderPane::draw(const SceneView &asset,
        const SceneView &sequence,
        const std::shared_ptr<const sequence::Playback> &playback,
        const render::DenoiseOptions &denoise,
        std::string_view language) {
        const auto text = [&](std::string_view key) {
            return localization::translate(key, language);
        };
        if (!failure.code.empty()) {
            ImGui::TextWrapped("%s", localization::render(failure.message, language).c_str());
        }
        ImGui::BeginDisabled(task.valid() || static_cast<bool>(folder));
        ImGui::Checkbox(text("ui.SequencePane.scene_playback").c_str(), &from_sequence);
        ImGui::InputInt(text("ui.render.width").c_str(), &width);
        ImGui::InputInt(text("ui.render.height").c_str(), &height);
        const auto label = std::string(render::technique_name(techniques[technique]));
        if (ImGui::BeginCombo("##render-technique", label.c_str())) {
            for (std::size_t i = 0; i < techniques.size(); ++i) {
                const auto name = std::string(render::technique_name(techniques[i]));
                if (ImGui::Selectable(name.c_str(), static_cast<int>(i) == technique)) {
                    technique = static_cast<int>(i);
                }
            }
            ImGui::EndCombo();
        }
        if (techniques[technique] == render::Technique::path_tracing) {
            ImGui::InputInt(text("ui.render.samples").c_str(), &samples);
            ImGui::InputInt(text("ui.render.max_depth").c_str(), &depth);
        }
        if (from_sequence) {
            ImGui::InputInt(text("ui.render.first_frame").c_str(), &first);
            ImGui::InputInt(text("ui.render.last_frame").c_str(), &last);
            ImGui::InputDouble("FPS", &fps);
        }
        if (ImGui::Button(text("ui.ExportDialog.select_export_directory").c_str())) {
            choose_output(from_sequence ? sequence : asset, from_sequence ? playback : nullptr, denoise);
        }
        ImGui::EndDisabled();
        if (report) {
            for (const auto &frame : report->frames) {
                std::string path;
                diagnostics::Failure conversion;
                if (io::encode_path(frame.output, path, conversion)) {
                    ImGui::TextUnformatted(path.c_str());
                }
            }
        }
    }
}
