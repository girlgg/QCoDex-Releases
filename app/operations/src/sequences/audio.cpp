#include <qcodex/application/sequences.hpp>
#include <qcodex/sequences/timeline.hpp>
#include <algorithm>
#include <cmath>
#include <tuple>

namespace qcodex::application {
    bool SequenceAudio::verify(diagnostics::Failure &failure) const {
        for (const auto &[id, bank] : banks) {
            if (!bank->lease->verify(failure)) {
                return false;
            }
        }
        for (const auto &[id, sample] : samples) {
            if (!sample->lease->verify(failure)) {
                return false;
            }
        }
        return true;
    }

    namespace {
        using BankKey = std::tuple<std::string, std::string, std::filesystem::path, std::filesystem::path>;

        bool unique_entry(const catalog::ReadSession &session,
            const catalog::CatalogQuery &request,
            catalog::CatalogEntry &entry,
            diagnostics::Failure &failure) {
            catalog::CatalogPage page;
            if (!session.query(page, failure, request)) {
                return false;
            }
            if (page.entries.size() > 1 || page.next_cursor) {
                failure = {"ambiguous_dependency", "Audio key matches several catalog entries"};
                return false;
            }
            if (page.entries.empty()) {
                failure = {"dependency_unresolved", "Audio key is absent from the selected catalog scope"};
                return false;
            }
            entry = std::move(page.entries.front());
            return true;
        }

        /// @brief 优先查询动画所在原生来源，其次查询提供方给出的同组来源；全局只认可唯一候选。
        bool find_bank(const catalog::ReadSession &session,
            const BankKey &key,
            catalog::CatalogEntry &entry,
            diagnostics::Failure &failure) {
            const auto &[type, name, source, companion] = key;
            catalog::CatalogQuery request;
            request.type_ids = {type};
            request.name_key = catalog::NameKeyFilter{"asset", name, 63};
            request.limit = 2;
            request.source_paths = {source};
            if (unique_entry(session, request, entry, failure)) {
                return true;
            }
            if (failure.code != "dependency_unresolved") {
                return false;
            }
            failure = {};
            if (!companion.empty()) {
                request.source_paths = {source.parent_path() / companion};
                if (unique_entry(session, request, entry, failure)) {
                    return true;
                }
                if (failure.code != "dependency_unresolved") {
                    return false;
                }
                failure = {};
            }
            request.source_paths.clear();
            return unique_entry(session, request, entry, failure);
        }

        bool find_sample(const catalog::ReadSession &session,
            const asset::SourceRecord &bank,
            std::uint64_t alias,
            catalog::CatalogEntry &entry,
            diagnostics::Failure &failure) {
            if (!bank.sound_bank) {
                failure = {"bank_unavailable", "The native sound bank could not be read"};
                return false;
            }
            const auto &data = *bank.sound_bank;
            const auto found = data.aliases.find(alias);
            if (found == data.aliases.end() || found->second.empty() || !found->second.front()) {
                failure = {"alias_unresolved", "The native sound bank has no usable sample for this alias"};
                return false;
            }
            if (std::ranges::any_of(found->second, [&](const auto &key) {
                return key != found->second.front();
            })) {
                failure = {"ambiguous_dependency", "This alias has multiple native sample variants"};
                return false;
            }
            catalog::CatalogQuery request;
            request.type_ids = {data.sample_type};
            request.name_key = catalog::NameKeyFilter{"asset", *found->second.front(), 63};
            request.source_paths = {bank.asset.source_path};
            request.limit = 2;
            return unique_entry(session, request, entry, failure);
        }

        /// @brief 音效使用片段静音、Solo 和所属轨道静音，不消费姿态的骨骼遮罩与混合权重。
        bool audible(const sequence::Clip &clip, const std::map<std::uint64_t, bool> &tracks) {
            return !clip.muted && (!clip.track || (tracks.contains(clip.track) && tracks.at(clip.track)));
        }

        struct Cue {
            sequence::EventPlacement placement;
            audio::Pcm16View sound;
        };

        void mix_cues(std::span<const Cue> cues, double duration, SequenceAudio &result, std::stop_token stop) {
            constexpr std::uint32_t rate = 48000;
            constexpr std::size_t channels = 2;
            constexpr std::size_t budget = 128 * 1024 * 1024;
            constexpr std::size_t frame_bytes = channels * (sizeof(float) + sizeof(std::int16_t));
            if (cues.empty()) {
                return;
            }
            if (duration * rate > budget / frame_bytes) {
                result.issue = "The sequence exceeds the preview audio buffer limit";
                return;
            }
            const auto frames = std::size_t(std::llround(duration * rate));
            std::vector<float> sum(frames * channels);
            std::size_t occurrences = 0;
            auto remaining_work = budget / sizeof(float);
            for (const auto &[placement, sound] : cues) {
                const auto end = std::min(placement.end, duration);
                const auto sound_frames = sound.frames();
                const auto step = double(sound.sample_rate) / rate;
                const auto length = std::size_t(std::ceil(sound_frames / step));
                for (std::size_t repeat = 0;; ++repeat) {
                    if (stop.stop_requested()) {
                        return;
                    }
                    const auto time = placement.first + repeat * placement.period;
                    if (time > end + .5 / rate) {
                        break;
                    }
                    const auto first = std::size_t(std::llround(time * rate));
                    if (first >= frames || first > std::size_t(std::llround(end * rate))) {
                        break;
                    }
                    const auto samples = std::min(length, frames - first);
                    if (samples > remaining_work) {
                        result.issue = "The event repetitions exceed the preview audio mixing budget";
                        return;
                    }
                    remaining_work -= samples;
                    ++occurrences;
                    for (std::size_t index = 0; index < samples; ++index) {
                        if ((index & 4095) == 0 && stop.stop_requested()) {
                            return;
                        }
                        const auto position = index * step;
                        const auto left = std::min(std::size_t(position), sound_frames - 1);
                        const auto right = std::min(left + 1, sound_frames - 1);
                        for (std::size_t channel = 0; channel < channels; ++channel) {
                            const auto input_channel = sound.channels == 1 ? 0 : channel;
                            const auto a = float(sound.samples[left * sound.channels + input_channel]);
                            const auto b = float(sound.samples[right * sound.channels + input_channel]);
                            sum[(first + index) * channels + channel] += std::lerp(a, b, float(position - left));
                        }
                    }
                    if (placement.period <= 0) {
                        break;
                    }
                }
            }
            if (occurrences == 0) {
                return;
            }
            float peak = 32767.f;
            for (auto sample : sum) {
                peak = std::max(peak, std::abs(sample));
            }
            const auto gain = 32767.f / peak;
            auto pcm = std::make_shared<audio::Pcm16>();
            pcm->sample_rate = rate;
            pcm->channels = channels;
            pcm->samples.resize(sum.size());
            std::ranges::transform(sum, pcm->samples.begin(), [gain](float sample) {
                return std::int16_t(std::lround(sample * gain));
            });
            result.mix = std::move(pcm);
            result.occurrences = occurrences;
        }
    }

    SequenceAudio prepare_sequence_audio(const catalog::Service &catalog,
        const source::SourceContext &installation,
        const sequence::Playback &playback,
        const SequenceAudio *previous,
        std::stop_token stop) {
        SequenceAudio result;
        std::map<std::uint64_t, bool> tracks;
        std::vector<std::pair<std::size_t, bool>> branches;
        for (auto index : playback.branch_roots) {
            branches.emplace_back(index, true);
        }
        while (!branches.empty()) {
            const auto [index, parent] = branches.back();
            branches.pop_back();
            const auto &branch = playback.branches[index];
            const bool enabled = parent && !branch.muted;
            tracks.emplace(branch.id, enabled);
            for (auto child : branch.children) {
                branches.emplace_back(child, enabled);
            }
        }
        std::set<std::uint64_t> solos;
        for (const auto &bound : playback.clips) {
            if (bound.clip.solo && audible(bound.clip, tracks)) {
                solos.insert(bound.clip.object);
            }
        }
        std::optional<catalog::ReadSession> session;
        std::map<BankKey, std::pair<catalog::CatalogEntry, diagnostics::Failure>> bank_entries;
        std::vector<Cue> cues;
        for (const auto &bound : playback.clips) {
            const auto &clip = bound.clip;
            const auto &anim = bound.source->data.animation;
            const bool enabled =
                audible(clip, tracks) && (clip.solo || (!solos.contains(0) && !solos.contains(clip.object)));
            for (std::size_t index = 0; index < anim.events.size(); ++index) {
                if (stop.stop_requested()) {
                    return result;
                }
                const auto &event = anim.events[index];
                if (!event.audio) {
                    continue;
                }
                const auto placement = sequence::place_event(clip, event.seconds, anim.duration_secs());
                if (!placement) {
                    continue;
                }
                const auto &native = *event.audio;
                auto &row = result.events[{clip.id, index}];
                row.alias = native.alias;
                const auto override = clip.event_audio.find(std::uint32_t(index));
                row.overridden = override != clip.event_audio.end();
                catalog::CatalogEntry sample;
                diagnostics::Failure failure;
                if (!session) {
                    catalog::ReadSession read;
                    if (!catalog.read_session(installation, read, failure, stop)) {
                        row.issue = failure.message;
                        continue;
                    }
                    session = std::move(read);
                }
                if (row.overridden) {
                    if (!session->asset(override->second, sample, failure)) {
                        row.issue = failure.message;
                        continue;
                    }
                } else {
                    if (native.bank_name_key.empty()) {
                        row.issue = "No verified native sound bank is known for this alias";
                        continue;
                    }
                    const BankKey key{native.bank_type,
                        native.bank_name_key,
                        bound.source->asset.source_path,
                        native.companion_bank_source};
                    auto [cached, inserted] = bank_entries.try_emplace(key);
                    auto &[entry, lookup_failure] = cached->second;
                    if (inserted) {
                        find_bank(*session, key, entry, lookup_failure);
                    }
                    if (!lookup_failure.code.empty()) {
                        row.issue = lookup_failure.message;
                        continue;
                    }
                    row.bank = entry.ref;
                    const auto &id = entry.ref.asset_id;
                    auto bank = result.banks.find(id);
                    if (bank == result.banks.end()) {
                        std::shared_ptr<const asset::SourceRecord> source;
                        if (previous && previous->banks.contains(id) && previous->banks.at(id)->asset == entry.ref &&
                            previous->banks.at(id)->lease->verify(failure)) {
                            source = previous->banks.at(id);
                        } else if (!catalog.record_shared(installation, entry.ref, source, failure, stop)) {
                            row.issue = failure.message;
                            continue;
                        }
                        bank = result.banks.emplace(id, std::move(source)).first;
                    }
                    if (!find_sample(*session, *bank->second, native.alias_key, sample, failure)) {
                        row.issue = failure.message;
                        continue;
                    }
                }
                row.name = sample.name.empty() ? sample.ref.native_key.value_or(sample.ref.asset_id) : sample.name;
                const auto &id = sample.ref.asset_id;
                auto audio = result.samples.find(id);
                if (audio == result.samples.end()) {
                    std::shared_ptr<const asset::SourceAudio> source;
                    if (previous && previous->samples.contains(id) && previous->samples.at(id)->asset == sample.ref &&
                        previous->samples.at(id)->lease->verify(failure)) {
                        source = previous->samples.at(id);
                    } else if (!catalog.audio_shared(installation, sample.ref, source, failure, stop)) {
                        row.issue = failure.message;
                        continue;
                    }
                    audio = result.samples.emplace(id, std::move(source)).first;
                }
                row.source = audio->second;
                if (const auto *unavailable = std::get_if<asset::AudioUnavailable>(&row.source->data)) {
                    row.issue = unavailable->message;
                    continue;
                }
                const auto pcm = std::get<asset::AudioDecoded>(row.source->data).audio.view();
                if (pcm.frames() == 0 || (pcm.channels != 1 && pcm.channels != 2)) {
                    row.issue = "Timeline mixing requires nonempty mono or stereo PCM";
                    continue;
                }
                if (enabled) {
                    cues.push_back({*placement, pcm});
                }
            }
        }
        if (!stop.stop_requested()) {
            mix_cues(cues, playback.duration, result, stop);
        }
        return result;
    }
}
