#include "render_pane.hpp"
#include "export_form.hpp"
#include <qcodex/io/path.hpp>
#include <qcodex/localization/catalog.hpp>
#include <imgui.h>

namespace qcodex::desktop {
    namespace {
        constexpr std::array techniques{
            render::Technique::forward, render::Technique::deferred, render::Technique::path_tracing};
    }

    RenderPane::RenderPane(const Services &services) : services(services) {}

    void RenderPane::submit(const SceneView &view,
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
        failure = {};
        options.filename = filename;
        if (!io::decode_path(destination, options.output, failure)) {
            return;
        }
        start(view, std::move(options));
    }
    bool RenderPane::submit_frame(const SceneView &view,
        std::string_view output,
        VkExtent2D extent,
        const render::DenoiseOptions &denoise,
        diagnostics::Failure &error) {
        if (task.valid() || folder) {
            error = {"render_busy", "Wait for the current offline render or directory selection"};
            return false;
        }
        application::RenderRequest options;
        if (output.empty() || !extent.width || !extent.height) {
            error = {"invalid_parameters", "Specify output, width and height"};
            return false;
        }
        if (!io::decode_path(output, options.output, error)) {
            return false;
        }
        options.settings.width = extent.width;
        options.settings.height = extent.height;
        options.settings.denoise = denoise;
        options.filename = "frame_{frame}";
        start(view, std::move(options));
        if (!failure.code.empty()) {
            error = failure;
            return false;
        }
        return true;
    }
    void RenderPane::start(const SceneView &view, application::RenderRequest options) {
        failure = {};
        preview::RenderInput frozen;
        auto &capture = options.settings;
        if (!view.freeze_render({capture.width, capture.height}, frozen, failure)) {
            return;
        }
        options.backend = frozen.geometry.scene->pipeline;
        capture.automatic_pipeline = false;
        capture.pipeline_kind = options.backend->kind();
        capture.renderer = view.renderer_choice();
        if (capture.pipeline_kind == pipeline::Kind::bf) {
            capture.bf_temporal_motion_divisor = view.temporal_motion_divisor();
            capture.bf_motion_shutter = view.motion_shutter();
            capture.bf_circular_dof = view.circular_dof();
        }
        if (!application::validate_render_request(options, failure)) {
            return;
        }
        options.source = std::move(frozen);
        if (!renderer) {
            renderer = std::make_unique<application::OfflineRendering>(
                services.jobs, services.workspace.exports, services.workspace.catalog, services.materials.shaders);
        }
        report.reset();
        notice = application::NotificationCenter::begin(localization::message("ui.Workspace.offline_render"));
        task = renderer->start_async(
            std::move(options), [notice = notice](const application::NotificationProgress &progress) {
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
    void RenderPane::poll() {
        if (folder) {
            std::filesystem::path path;
            if (folder->take(path, failure)) {
                folder.reset();
                if (!path.empty()) {
                    io::encode_path(path, destination, failure);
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

    bool RenderPane::draw(const SceneView &asset,
        const SceneView &sequence,
        const std::shared_ptr<const sequence::Playback> &playback,
        const render::DenoiseOptions &denoise,
        std::string_view language) {
        const auto text = [&](std::string_view key) {
            return localization::translate(key, language);
        };
        const bool busy = task.valid() || folder;
        ImGui::BeginDisabled(busy);
        if (format_button(text("ui.ExportDialog.single_frame").c_str(), !from_sequence)) {
            from_sequence = false;
        }
        ImGui::SameLine();
        if (format_button(text("ui.SequencePane.scene_playback").c_str(), from_sequence)) {
            from_sequence = true;
        }
        const float lines = 6.0F + (from_sequence ? 3.0F : 0.0F) +
            (techniques[technique] == render::Technique::path_tracing ? 2.0F : 0.0F);
        const float height_pixels = ImGui::GetFrameHeightWithSpacing() * lines;
        if (ImGui::BeginChild("##render-settings",
                {ImGui::GetContentRegionAvail().x * 0.46F, height_pixels},
                ImGuiChildFlags_Borders)) {
            ImGui::SeparatorText(text("ui.render.technique").c_str());
            constexpr std::array labels{"ui.render.forward", "ui.render.deferred", "ui.render.path_tracing"};
            for (int i = 0; i < 3; ++i) {
                if (i) {
                    ImGui::SameLine();
                }
                if (format_button(text(labels[i]).c_str(), technique == i)) {
                    technique = i;
                }
            }
            ImGui::SeparatorText(text("ui.ExportDialog.export_parameters").c_str());
            const auto number = [&](const char *key, int &value) {
                ImGui::PushID(key);
                option_label(text(key));
                ImGui::InputInt("##number", &value);
                ImGui::PopID();
            };
            number("ui.render.width", width);
            number("ui.render.height", height);
            if (techniques[technique] == render::Technique::path_tracing) {
                number("ui.render.samples", samples);
                number("ui.render.max_depth", depth);
            }
            if (from_sequence) {
                number("ui.render.first_frame", first);
                number("ui.render.last_frame", last);
                option_label("FPS");
                ImGui::InputDouble("##fps", &fps);
            }
        }
        ImGui::EndChild();
        ImGui::EndDisabled();
        ImGui::SameLine();
        const bool missing = from_sequence && !playback;
        const bool invalid_range = from_sequence &&
            (first < 0 || last < first || (last > first && filename.find("{frame}") == std::string::npos));
        if (ImGui::BeginChild("##render-preview", {0, height_pixels}, ImGuiChildFlags_Borders)) {
            ImGui::SeparatorText(text("ui.ModelExport.output").c_str());
            ImGui::TextDisabled("PNG   %d × %d", width, height);
            if (missing || invalid_range) {
                ImGui::TextWrapped(
                    "%s", text(missing ? "ui.ExportDialog.no_sequence" : "ui.ExportDialog.frame_hint").c_str());
            } else {
                const auto draw_frame = [&](int frame) {
                    ImGui::TextWrapped("%s.png", application::render_frame_stem(filename, frame).c_str());
                };
                draw_frame(from_sequence ? first : 0);
                if (from_sequence && first < last) {
                    if (last - first > 1) {
                        ImGui::TextDisabled("…");
                    }
                    draw_frame(last);
                }
            }
            if (task.valid()) {
                ImGui::TextWrapped("%s", text("ui.ModelExport.running").c_str());
            } else if (!failure.code.empty()) {
                ImGui::TextWrapped("%s", localization::render(failure.message, language).c_str());
            }
            if (report) {
                const auto summary =
                    localization::message("ui.ExportDialog.render_result", {report->published, report->skipped});
                ImGui::Separator();
                ImGui::TextWrapped("%s", localization::render(summary, language).c_str());
                for (const auto &frame : report->frames) {
                    std::string path;
                    diagnostics::Failure conversion;
                    if (io::encode_path(frame.output, path, conversion)) {
                        ImGui::TextWrapped("%s", path.c_str());
                    }
                }
            }
        }
        ImGui::EndChild();
        const auto action = draw_output_bar(destination, filename, busy, !missing && !invalid_range, language);
        if (action == OutputAction::browse) {
            folder = FolderDialog::open();
        } else if (action == OutputAction::submit) {
            submit(from_sequence ? sequence : asset, from_sequence ? playback : nullptr, denoise);
        }
        return action == OutputAction::close;
    }
}
