#include <qcodex/localization/message.hpp>
#include <qcodex/audio/waveform.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <bit>
#include <cmath>

namespace qcodex::audio {
    namespace {
        constexpr std::size_t base = 256;
    }

    Envelope::Envelope(std::shared_ptr<const Pcm16> audio) : audio(std::move(audio)) {}

    bool Envelope::open(std::shared_ptr<const Pcm16> audio,
        Envelope &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        Envelope result(std::move(audio));
        if (!result.initialize(operation_failure, stop)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }

    bool Envelope::initialize(diagnostics::Failure &operation_failure, std::stop_token stop) {
        if (!this->audio || !this->audio->channels || this->audio->samples.empty() ||
            this->audio->samples.size() % this->audio->channels || !this->audio->sample_rate) {
            operation_failure = diagnostics::Failure{"audio_pcm_invalid",
                qcodex::localization::message("message.waveform.waveform_lacks_complete_pcm_frames")};
            return false;
        }
        frame_count = this->audio->samples.size() / this->audio->channels;
        const auto count = (frame_count + base - 1) / base;
        std::vector<std::vector<Peak>> first(this->audio->channels, std::vector<Peak>(count));
        for (std::size_t n = 0; n < count; ++n) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            const auto start = n * base, end = (std::min)(frame_count, start + base);
            for (std::size_t f = start; f < end; ++f) {
                for (std::size_t c = 0; c < this->audio->channels; ++c) {
                    first[c][n].sample(this->audio->samples[f * this->audio->channels + c]);
                }
            }
        }
        levels.push_back(std::move(first));
        while (levels.back().front().size() > 1) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            const auto &previous = levels.back();
            std::vector<std::vector<Peak>> next;
            for (const auto &channel : previous) {
                std::vector<Peak> peaks;
                peaks.reserve((channel.size() + 1) / 2);
                for (std::size_t n = 0; n < channel.size(); n += 2) {
                    if (n % 2048 == 0) {
                        if ((stop).stop_requested()) {
                            operation_failure = diagnostics::cancellation_failure();
                            return false;
                        }
                    }
                    auto value = channel[n];
                    if (n + 1 < channel.size()) {
                        value.merge(channel[n + 1]);
                    }
                    peaks.push_back(value);
                }
                next.push_back(std::move(peaks));
            }
            levels.push_back(std::move(next));
        }
        return true;
    }

    Envelope::Peak Envelope::peak(std::size_t channel, std::size_t first, std::size_t last) const {
        first = (std::min)(first, frame_count - 1);
        last = (std::min)((std::max)(last, first + 1), frame_count);
        const auto lead = (std::min)(((first + base - 1) / base) * base, last);
        Peak out;
        for (std::size_t f = first; f < lead; ++f) {
            out.sample(this->audio->samples[f * this->audio->channels + channel]);
        }
        if (lead == last) {
            return out;
        }
        auto bin = lead / base;
        const auto end_bin = last / base;
        while (bin < end_bin) {
            const auto available = static_cast<std::size_t>(std::bit_width(end_bin - bin) - 1),
                       aligned = bin ? std::size_t(std::countr_zero(bin)) : available;
            const auto level = (std::min)(available, aligned);
            out.merge(levels[level][channel][bin >> level]);
            bin += std::size_t(1) << level;
        }
        for (std::size_t f = (std::max)(end_bin * base, lead); f < last; ++f) {
            out.sample(this->audio->samples[f * this->audio->channels + channel]);
        }
        return out;
    }

    Envelope::Columns Envelope::columns(int channel, double start, double end, std::size_t column_count) const {
        if (!audio || !frame_count || !column_count || channel < -1 || channel >= static_cast<int>(audio->channels) ||
            !std::isfinite(start) || !std::isfinite(end)) {
            return {};
        }
        const auto duration = double(frame_count) / audio->sample_rate;
        start = (std::clamp)(start, 0., duration);
        end = (std::clamp)(end, start, duration);
        const auto first =
            (std::min)(std::size_t((std::max)(0., std::floor(start * this->audio->sample_rate))), frame_count - 1);
        const auto last =
            (std::min)((std::max)(std::size_t((std::max)(0., std::ceil(end * this->audio->sample_rate))), first + 1),
                frame_count);
        const auto span = last - first;
        Columns out(column_count);
        for (std::size_t n = 0; n < column_count; ++n) {
            const auto a = first + n * span / column_count,
                       b = (std::min)((std::max)(first + (n + 1) * span / column_count, a + 1), frame_count);
            Peak p;
            if (channel >= 0) {
                p.merge(peak(static_cast<std::size_t>(channel), a, b));
            } else {
                for (std::size_t c = 0; c < this->audio->channels; ++c) {
                    p.merge(peak(c, a, b));
                }
            }
            out[n] = {float(p.minimum) / 32768.f, float(p.maximum) / 32768.f};
        }
        return out;
    }
} // namespace qcodex::audio
