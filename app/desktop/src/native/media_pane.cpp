#include "media_pane.hpp"
#include "widgets.hpp"
#include <qcodex/localization/catalog.hpp>
#include <imgui.h>
#include <algorithm>

namespace qcodex::desktop {
    MediaPane::MediaPane(jobs::Executor &executor, std::string language)
        : language(std::move(language)), jobs(executor, jobs::Lane::cpu) {}

    MediaPane::~MediaPane() = default;

    void MediaPane::set_audio(std::shared_ptr<const asset::SourceAudio> source) {
        audio_load.cancel();
        audio.clear();
        audio_failure = {};
        audio_load = jobs.launch("desktop.audio-envelope",
            [source = std::move(source)](jobs::TaskContext &task) -> tasks::Result<preview::AudioDocument> {
            preview::AudioDocument document;
            diagnostics::Failure failure;
            if (!preview::AudioDocument::prepare(source, document, failure, task.stop_token())) {
                return failure;
            }
            return document;
        });
    }

    void MediaPane::poll() {
        audio.refresh();
        if (auto error = audio.poll_error()) {
            audio_failure = std::move(*error);
        }
        if (audio_load.valid() && audio_load.ready()) {
            auto result = audio_load.get();
            audio_load = {};
            if (result) {
                audio.adopt(std::move(result).value(), audio_failure);
            } else {
                audio_failure = result.error();
            }
        }
    }

    void MediaPane::draw_audio() {
        if (!audio_failure.code.empty()) {
            ImGui::TextWrapped("%s", localization::render(audio_failure.message, language).c_str());
        }
        const auto &document = audio.document();
        if (!document.envelope) {
            return;
        }
        const auto frames = document.envelope->frames();
        const auto duration = static_cast<double>(frames) / document.envelope->sample_rate();
        const bool playing = audio.state() == preview::AudioTransport::playing;
        const auto action =
            localization::translate(playing ? "ui.AnimationTimeline.pause" : "ui.AnimationTimeline.play", language);
        if (ui::tool_button("##audio-transport", playing ? ui::Icon::pause : ui::Icon::play, action.c_str())) {
            if (playing) {
                audio.pause();
            } else {
                audio.play(audio.position(), {0, frames}, audio_failure);
            }
        }
        float position = static_cast<float>(audio.position());
        if (ImGui::SliderFloat("##audio-time", &position, 0, static_cast<float>(duration), "%.3f s")) {
            audio.seek(position, {0, frames}, playing, audio_failure);
        }
        const auto width = ImGui::GetContentRegionAvail().x;
        if (width < 4) {
            return;
        }
        const auto origin = ImGui::GetCursorScreenPos();
        const auto levels = document.envelope->columns(-1, 0, duration, static_cast<std::size_t>(width));
        auto *draw = ImGui::GetWindowDrawList();
        const auto color = ImGui::GetColorU32(ImGuiCol_Text);
        constexpr float half_height = 42.0F;
        for (std::size_t x = 0; x < levels.size(); ++x) {
            const auto column = origin.x + static_cast<float>(x);
            draw->AddLine({column, origin.y + half_height * (1 - levels[x][1])},
                {column, origin.y + half_height * (1 - levels[x][0])},
                color);
        }
        ImGui::Dummy({width, half_height * 2});
    }
}
