#include <algorithm>
#include <cmath>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/preview/audio.hpp>
#include <qcodex/preview/service.hpp>

namespace qcodex::preview {
    bool AudioDocument::prepare(std::shared_ptr<const asset::SourceAudio> source,
        AudioDocument &result,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        if (!source || !source->lease) {
            failure = {"invalid_preview", "Audio source has no stable lease"};
            return false;
        }
        if (!asset::validate_audio(source->data, failure)) {
            return false;
        }
        if (const auto unavailable = std::get_if<asset::AudioUnavailable>(&source->data)) {
            failure = {unavailable->code, unavailable->message};
            return false;
        }
        AudioDocument next;
        next.source = std::move(source);
        next.pcm =
            std::shared_ptr<const audio::Pcm16>(next.source, &std::get<asset::AudioDecoded>(next.source->data).audio);
        audio::Envelope envelope;
        if (!audio::Envelope::open(next.pcm, envelope, failure, stop)) {
            return false;
        }
        next.envelope = std::make_shared<const audio::Envelope>(std::move(envelope));
        if (!verify_source(Source{next.source}, failure)) {
            return false;
        }
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        result = std::move(next);
        return true;
    }
    bool AudioSession::adopt(AudioDocument next, diagnostics::Failure &failure) {
        if (!next.source || !next.pcm || !next.envelope || !next.source->lease ||
            !verify_source(Source{next.source}, failure)) {
            if (failure.code.empty()) {
                failure = {"invalid_preview", "Audio document is incomplete"};
            }
            return false;
        }
        stop();
        prepared = std::move(next);
        return true;
    }
    void AudioSession::clear() {
        stop();
        output.reset();
        prepared = {};
    }
    void AudioSession::refresh() {
        if (cursor && prepared.pcm) {
            position_seconds = double(cursor->frame.load(std::memory_order_acquire)) / prepared.pcm->sample_rate;
            if (transport == AudioTransport::playing && cursor->ended.load(std::memory_order_acquire)) {
                transport = AudioTransport::stopped;
                cursor.reset();
            }
        }
    }
    bool AudioSession::play(double seconds, audio::PlaybackRange range, diagnostics::Failure &failure) {
        if (!prepared.pcm) {
            failure = {"audio_pcm_absent", "Audio document is not prepared"};
            return false;
        }
        const auto data = prepared.pcm->view();
        if (!std::isfinite(seconds) || range.start >= range.end || range.end > data.frames()) {
            failure = {"audio_output_range_invalid", "Audio playback range is invalid"};
            return false;
        }
        if (output && !output->alive()) {
            output.reset();
        }
        if (!output && !audio::Output::open(output, failure)) {
            return false;
        }
        output->set_loop(looping);
        auto first = static_cast<std::size_t>(
            std::floor((std::clamp)(seconds, 0., double(data.frames()) / data.sample_rate) * data.sample_rate));
        if (first < range.start || first >= range.end) {
            first = range.start;
            cursor.reset();
        }
        auto next = std::make_shared<audio::Cursor>();
        if (!output->play(
                prepared.pcm, first, range, next, failure, transport == AudioTransport::paused ? cursor : nullptr)) {
            return false;
        }
        cursor = std::move(next);
        position_seconds = double(first) / data.sample_rate;
        transport = AudioTransport::playing;
        return true;
    }
    void AudioSession::pause() {
        if (transport != AudioTransport::playing) {
            return;
        }
        if (output) {
            output->pause();
        }
        refresh();
        transport = AudioTransport::paused;
    }
    void AudioSession::stop() {
        if (output) {
            output->stop();
        }
        cursor.reset();
        position_seconds = 0;
        transport = AudioTransport::stopped;
    }
    bool AudioSession::seek(double seconds, audio::PlaybackRange range, bool resume, diagnostics::Failure &failure) {
        if (!prepared.pcm || !std::isfinite(seconds)) {
            return false;
        }
        if (output) {
            output->stop();
        }
        cursor.reset();
        position_seconds = (std::clamp)(seconds, 0., double(prepared.pcm->view().frames()) / prepared.pcm->sample_rate);
        transport = AudioTransport::paused;
        return !resume || play(position_seconds, range, failure);
    }
    void AudioSession::set_loop(bool value) {
        looping = value;
        if (output) {
            output->set_loop(value);
        }
    }
    std::optional<diagnostics::Failure> AudioSession::poll_error() {
        if (!output) {
            return {};
        }
        auto failure = output->poll_error();
        if (failure) {
            refresh();
            transport = AudioTransport::paused;
            cursor.reset();
        }
        return failure;
    }
} // namespace qcodex::preview
