#pragma once
#include "native_desktop.hpp"
#include <qcodex/jobs/executor.hpp>
#include <qcodex/preview/audio.hpp>

namespace qcodex::desktop {
    /** @brief 独立音频查看面板，来源和播放会话跨停靠保留。 */
    class MediaPane final {
    public:
        MediaPane(jobs::Executor &, std::string language);
        ~MediaPane();
        void set_language(std::string value) {
            language = std::move(value);
        }
        void set_audio(std::shared_ptr<const asset::SourceAudio>);
        void draw_audio();
        void poll();

    private:
        std::string language;
        preview::AudioSession audio;
        jobs::TaskScope jobs;
        jobs::Task<preview::AudioDocument> audio_load;
        diagnostics::Failure audio_failure;
    };
}
