#pragma once
#include <qcodex/asset/source.hpp>
#include <qcodex/audio/output.hpp>
#include <qcodex/audio/waveform.hpp>

namespace qcodex::preview {
    /**
     * @brief 保留来源、PCM 别名共享所有权和峰值索引的不可变音频文档。
     * @note 与其他预览媒体并列准备；PCM 使用别名共享所有权保留来源及既有内存计账，不为波形或播放复制。
     */
    struct AudioDocument {
        std::shared_ptr<const asset::SourceAudio> source;
        std::shared_ptr<const audio::Pcm16> pcm;
        std::shared_ptr<const audio::Envelope> envelope;
        static bool prepare(
            std::shared_ptr<const asset::SourceAudio>, AudioDocument &, diagnostics::Failure &, std::stop_token);
    };
    /**
     * @brief 音频会话停止、播放或暂停的实际传输状态。
     */
    enum class AudioTransport {
        stopped,
        playing,
        paused
    };
    /**
     * @brief 拥有播放、定位、循环与设备输出状态的音频预览会话。
     */
    class AudioSession final {
    public:
        bool adopt(AudioDocument, diagnostics::Failure &);
        void clear();
        bool play(double seconds, audio::PlaybackRange, diagnostics::Failure &);
        void pause();
        void stop();
        bool seek(double seconds, audio::PlaybackRange, bool resume, diagnostics::Failure &);
        void set_loop(bool);
        void refresh();
        std::optional<diagnostics::Failure> poll_error();
        double position() const {
            return position_seconds;
        }
        AudioTransport state() const {
            return transport;
        }
        const AudioDocument &document() const {
            return prepared;
        }

    private:
        AudioDocument prepared;
        std::unique_ptr<audio::Output> output;
        std::shared_ptr<audio::Cursor> cursor;
        AudioTransport transport = AudioTransport::stopped;
        double position_seconds = 0;
        bool looping = false;
    };
} // namespace qcodex::preview
