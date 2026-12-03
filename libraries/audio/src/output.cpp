#include <qcodex/localization/message.hpp>
// One STA processes only the latest command.
#include <qcodex/audio/output.hpp>
#include <system_error>
#include <algorithm>
#include <cmath>
#include <Windows.h>
#include <audioclient.h>
#include <mmdeviceapi.h>
#include <mmreg.h>
#include <wrl/client.h>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <format>
#include <mutex>
#include <thread>

namespace qcodex::audio {
    namespace {
        using Microsoft::WRL::ComPtr;
        using Clock = std::chrono::steady_clock;

        bool check(HRESULT result, const char *code, diagnostics::Failure &operation_failure) {
            if (FAILED(result)) {
                operation_failure = diagnostics::Failure{code,
                    localization::message("message.output.windows_shared_audio_failed_0x",
                        {std::format("{:08x}", static_cast<std::uint32_t>(result))})};
                return false;
            }
            return true;
        }

        struct Command {
            enum Kind {
                play,
                pause,
                stop
            };

            Kind kind = stop;
            std::uint64_t generation = 0;
            std::shared_ptr<const Pcm16> source;
            std::size_t first = 0;
            PlaybackRange range;
            std::shared_ptr<Cursor> cursor, resume;
        };

        struct State {
            std::mutex mutex;
            std::condition_variable wake;
            std::optional<Command> pending;
            std::optional<std::pair<std::uint64_t, diagnostics::Failure>> failure;
            std::atomic<std::uint64_t> generation{0};
            std::atomic<bool> cancel{false}, alive{true}, looping{false};
            std::atomic<float> gain{1.f};

            bool current(std::uint64_t g) const {
                return !cancel.load(std::memory_order_acquire) && generation.load(std::memory_order_acquire) == g;
            }

            void report(std::uint64_t g, diagnostics::Failure message) {
                std::lock_guard lock(mutex);
                if (!g || current(g)) {
                    failure = std::pair{g, std::move(message)};
                }
            }
        };

        struct Apartment {
            ~Apartment() {
                CoUninitialize();
            }
        };

        struct Endpoint {
            ComPtr<IMMDevice> device;
            std::wstring identity;
        };

        bool endpoint(
            IMMDeviceEnumerator *enumerator, Endpoint &operation_output, diagnostics::Failure &operation_failure) {
            Endpoint out;
            if (!check(enumerator->GetDefaultAudioEndpoint(eRender, eMultimedia, &out.device),
                    "audio_output_unavailable",
                    operation_failure)) {
                return false;
            }
            LPWSTR text = nullptr;
            if (!check(out.device->GetId(&text), "audio_output_identity_failed", operation_failure)) {
                return false;
            }
            std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)> owned(text, CoTaskMemFree);
            out.identity = text;
            operation_output = std::move(out);
            return true;
        }

        struct Session {
            ComPtr<IAudioClient> client;
            ComPtr<IAudioRenderClient> render;
            std::shared_ptr<const Pcm16> source;
            std::shared_ptr<Cursor> cursor;
            std::wstring device;
            std::uint64_t generation = 0, submitted = 0, consumed = 0;
            PlaybackRange range;
            std::size_t initial = 0, next = 0;
            UINT32 capacity = 0;
            bool exhausted = false, recovered = false;
            Clock::time_point device_check = Clock::now(), progress = Clock::now();

            ~Session() {
                if (client) {
                    client->Stop();
                }
            }

            void update(UINT32 padding) {
                const auto current = submitted - padding;
                const auto delta = current > consumed ? current - consumed : 0;
                consumed = current;
                if (delta) {
                    progress = Clock::now();
                }
                const auto span = range.end - initial;
                const auto frame = consumed <= span
                    ? initial + static_cast<std::size_t>(consumed)
                    : range.start + static_cast<std::size_t>((consumed - span) % (range.end - range.start));
                cursor->frame.store(frame, std::memory_order_release);
                cursor->emitted.fetch_add(delta, std::memory_order_release);
            }

            void pause() {
                client->Stop();
                UINT32 padding = 0;
                if (SUCCEEDED(client->GetCurrentPadding(&padding)) && padding <= capacity && padding <= submitted) {
                    update(padding);
                }
            }

            bool fill(UINT32 available, const State &state, diagnostics::Failure &operation_failure) {
                if (!available || !state.current(generation)) {
                    return true;
                }
                const bool loop = state.looping.load(std::memory_order_acquire);
                if (next == range.end) {
                    if (loop) {
                        next = range.start;
                        exhausted = false;
                    } else {
                        exhausted = true;
                        return true;
                    }
                }
                const auto count = loop ? std::size_t(available) : (std::min)(std::size_t(available), range.end - next);
                if (!count) {
                    return true;
                }
                BYTE *output = nullptr;
                if (!check(render->GetBuffer(static_cast<UINT32>(count), &output),
                        "audio_output_buffer_failed",
                        operation_failure)) {
                    return false;
                }
                if (!output) {
                    render->ReleaseBuffer(0, 0);
                    operation_failure = diagnostics::Failure{"audio_output_buffer_invalid",
                        qcodex::localization::message("message.output.windows_returned_an_empty_audio_buffer")};
                    return false;
                }
                std::size_t written = 0;
                const auto gain = state.gain.load(std::memory_order_relaxed);
                while (written < count) {
                    if (next == range.end) {
                        next = range.start;
                    }
                    const auto frames = (std::min)(count - written, range.end - next);
                    const auto *samples = source->samples.data() + next * source->channels;
                    auto *destination = reinterpret_cast<std::int16_t *>(output) + written * source->channels;
                    const auto size = frames * source->channels;
                    if (gain == 1.f) {
                        std::memcpy(destination, samples, size * sizeof(std::int16_t));
                    } else {
                        std::transform(samples, samples + size, destination, [gain](std::int16_t sample) {
                            return static_cast<std::int16_t>(sample * gain);
                        });
                    }
                    next += frames;
                    written += frames;
                }
                if (!check(render->ReleaseBuffer(static_cast<UINT32>(count), 0),
                        "audio_output_buffer_failed",
                        operation_failure)) {
                    return false;
                }
                if (count > UINT64_MAX - submitted) {
                    operation_failure = diagnostics::Failure{"audio_output_position_overflow",
                        qcodex::localization::message("message.output.pcm_playback_position_out_of_range")};
                    return false;
                }
                submitted += count;
                exhausted = !loop && next == range.end;

                return true;
            }

            bool pump(const State &state, bool &operation_output, diagnostics::Failure &operation_failure) {
                UINT32 padding = 0;
                if (!check(client->GetCurrentPadding(&padding), "audio_output_device_failed", operation_failure)) {
                    return false;
                }
                if (padding > capacity || padding > submitted) {
                    operation_failure = diagnostics::Failure{"audio_output_padding_invalid",
                        qcodex::localization::message("message.output.windows_audio_queue_exceeds_buffer_boundaries")};
                    return false;
                }
                update(padding);
                if (exhausted && !state.looping.load(std::memory_order_acquire) && !padding) {
                    cursor->frame.store(range.end, std::memory_order_release);
                    cursor->ended.store(true, std::memory_order_release);
                    operation_output = true;
                    return true;
                }
                if (submitted > consumed && Clock::now() - progress >= std::chrono::seconds(3)) {
                    operation_failure = diagnostics::Failure{"audio_output_stalled",
                        qcodex::localization::message(
                            "message.output.the_system_audio_queue_has_not_consumed_data_for_too_long")};
                    return false;
                }
                if (!fill(capacity - padding, state, operation_failure)) {
                    return false;
                }
                operation_output = false;
                return true;
            }
        };

        bool open(IMMDeviceEnumerator *enumerator,
            const std::shared_ptr<State> &state,
            const Command &command,
            std::size_t first,
            std::unique_ptr<Session> &operation_output,
            diagnostics::Failure &operation_failure) {
            auto out = std::make_unique<Session>();
            out->source = command.source;
            out->cursor = command.cursor;
            out->generation = command.generation;
            out->range = command.range;
            out->initial = out->next = (std::clamp)(first, out->range.start, out->range.end);
            const auto &source = *out->source;
            const auto rate = std::uint64_t(source.sample_rate) * source.channels * 2;
            if (rate > UINT32_MAX) {
                operation_failure = diagnostics::Failure{"audio_output_format_invalid",
                    qcodex::localization::message("message.output.pcm_data_rate_out_of_range")};
                return false;
            }
            WAVEFORMATEX format{};
            format.wFormatTag = WAVE_FORMAT_PCM;
            format.nChannels = static_cast<WORD>(source.channels);
            format.nSamplesPerSec = source.sample_rate;
            format.nAvgBytesPerSec = static_cast<DWORD>(rate);
            format.nBlockAlign = static_cast<WORD>(source.channels * 2);
            format.wBitsPerSample = 16;
            WAVEFORMATEXTENSIBLE extended{};
            extended.Format = format;
            extended.Format.wFormatTag = WAVE_FORMAT_EXTENSIBLE;
            extended.Format.cbSize = 22;
            extended.Samples.wValidBitsPerSample = 16;
            extended.dwChannelMask = 0;
            extended.SubFormat = {1, 0, 0x10, {0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71}};
            const auto stream_format = source.channels > 2 ? &extended.Format : &format;
            Endpoint selected;
            if (!endpoint(enumerator, selected, operation_failure)) {
                return false;
            }
            out->device = std::move(selected.identity);
            if (!check(selected.device->Activate(__uuidof(IAudioClient),
                           CLSCTX_ALL,
                           nullptr,
                           reinterpret_cast<void **>(out->client.GetAddressOf())),
                    "audio_output_activation_failed",
                    operation_failure)) {
                return false;
            }
            if (!state->current(command.generation)) {
                operation_output = std::move(std::unique_ptr<Session>{});
                return true;
            }
            if (!check(out->client->Initialize(AUDCLNT_SHAREMODE_SHARED,
                           AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY,
                           1'000'000,
                           0,
                           stream_format,
                           nullptr),
                    "audio_output_format_failed",
                    operation_failure)) {
                return false;
            }
            if (!check(out->client->GetBufferSize(&out->capacity), "audio_output_buffer_failed", operation_failure)) {
                return false;
            }
            if (!out->capacity || std::uint64_t(out->capacity) * format.nBlockAlign > 8 * 1024 * 1024 ||
                std::uint64_t(out->capacity) > std::uint64_t(source.sample_rate) * 2) {
                operation_failure = diagnostics::Failure{"audio_output_buffer_invalid",
                    qcodex::localization::message("message.output.system_audio_buffer_exceeds_the_original_bounds")};
                return false;
            }
            if (!check(out->client->GetService(
                           __uuidof(IAudioRenderClient), reinterpret_cast<void **>(out->render.GetAddressOf())),
                    "audio_output_render_failed",
                    operation_failure)) {
                return false;
            }
            if (!state->current(command.generation)) {
                operation_output = std::move(std::unique_ptr<Session>{});
                return true;
            }
            out->cursor->frame.store(out->initial, std::memory_order_release);
            out->cursor->ended.store(false, std::memory_order_release);
            if (!out->fill(out->capacity, *state, operation_failure)) {
                return false;
            }
            if (!state->current(command.generation)) {
                operation_output = std::move(std::unique_ptr<Session>{});
                return true;
            }
            if (!check(out->client->Start(), "audio_output_start_failed", operation_failure)) {
                return false;
            }
            operation_output = std::move(out);
            return true;
        }

        void run(const std::shared_ptr<State> &state) {
            if (diagnostics::Failure running_failure; ![&](diagnostics::Failure &operation_failure) -> bool {
                if (!check(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED),
                        "audio_output_com_failed",
                        operation_failure)) {
                    return false;
                }
                Apartment apartment;
                ComPtr<IMMDeviceEnumerator> enumerator;
                if (!check(
                        CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&enumerator)),
                        "audio_output_enumerator_failed",
                        operation_failure)) {
                    return false;
                }
                std::unique_ptr<Session> active;
                while (!state->cancel.load(std::memory_order_acquire)) {
                    std::optional<Command> command;
                    {
                        std::unique_lock lock(state->mutex);
                        state->wake.wait_for(
                            lock, active ? std::chrono::milliseconds(5) : std::chrono::milliseconds(1000), [&] {
                            return state->cancel.load(std::memory_order_acquire) || state->pending.has_value();
                        });
                        command = std::move(state->pending);
                        state->pending.reset();
                    }
                    if (command) {
                        if (active) {
                            active->pause();
                        }
                        active.reset();
                        if (!state->current(command->generation)) {
                            continue;
                        }
                        if (command->kind == Command::play) {
                            auto first = command->first;
                            if (command->resume) {
                                first = command->resume->frame.load(std::memory_order_acquire);
                                if (first < command->range.start || first >= command->range.end) {
                                    first = command->range.start;
                                }
                            }
                            std::unique_ptr<Session> opened_value;
                            diagnostics::Failure opened_failure;
                            const bool opened =
                                open(enumerator.Get(), state, *command, first, opened_value, opened_failure);
                            if (opened) {
                                active = std::move(opened_value);
                            } else {
                                state->report(command->generation, opened_failure);
                            }
                        }
                    }
                    if (state->cancel.load(std::memory_order_acquire)) {
                        break;
                    }
                    if (!active) {
                        continue;
                    }
                    if (!state->current(active->generation)) {
                        active->pause();
                        active.reset();
                        continue;
                    }
                    bool reopen = false, changed = false;
                    std::optional<diagnostics::Failure> fault;
                    bool pumped_value;
                    diagnostics::Failure pumped_failure;
                    const bool pumped = active->pump(*state, pumped_value, pumped_failure);
                    if (pumped) {
                        if (pumped_value) {
                            active.reset();
                            continue;
                        }
                    } else {
                        fault = pumped_failure;
                        reopen = true;
                    }
                    if (fault || Clock::now() - active->device_check >= std::chrono::milliseconds(500)) {
                        active->device_check = Clock::now();
                        Endpoint selected_value;
                        diagnostics::Failure selected_failure;
                        const bool selected = endpoint(enumerator.Get(), selected_value, selected_failure);
                        if (!selected) {
                            reopen = true;
                        } else if (selected_value.identity != active->device) {
                            reopen = changed = true;
                        }
                    }
                    if (fault && active->recovered && !changed) {
                        active->pause();
                        state->report(active->generation, *fault);
                        active.reset();
                        continue;
                    }
                    if (reopen) {
                        active->pause();
                        Command request;
                        request.kind = Command::play;
                        request.generation = active->generation;
                        request.source = active->source;
                        request.cursor = active->cursor;
                        request.range = active->range;
                        const auto first = request.cursor->frame.load(std::memory_order_acquire);
                        const bool recovered = !changed && (active->recovered || fault.has_value());
                        active.reset();
                        std::unique_ptr<Session> opened_value;
                        diagnostics::Failure opened_failure;
                        const bool opened = open(enumerator.Get(), state, request, first, opened_value, opened_failure);
                        if (opened) {
                            active = std::move(opened_value);
                            if (active) {
                                active->recovered = recovered;
                            }
                        } else {
                            state->report(request.generation, opened_failure);
                        }
                    }
                }
                return true;
            }(running_failure)) {
                state->report(0, running_failure);
            }
            state->alive.store(false, std::memory_order_release);
        }
    } // namespace
    struct Output::Impl {
        std::shared_ptr<State> state = std::make_shared<State>();
        std::thread worker;

        ~Impl() {
            state->cancel.store(true, std::memory_order_release);
            state->generation.fetch_add(1, std::memory_order_acq_rel);
            {
                std::lock_guard lock(state->mutex);
                state->pending.reset();
            }
            state->wake.notify_all();
            if (worker.joinable()) {
                if (WaitForSingleObject(worker.native_handle(), 250) == WAIT_OBJECT_0) {
                    worker.join();
                } else {
                    worker.detach();
                }
            }
        }

        bool command(Command request, diagnostics::Failure &operation_failure) {
            if (!state->alive.load(std::memory_order_acquire) || state->cancel.load(std::memory_order_acquire)) {
                operation_failure = diagnostics::Failure{"audio_output_worker_unavailable",
                    qcodex::localization::message("message.output.windows_audio_worker_unavailable")};
                return false;
            }
            {
                std::lock_guard lock(state->mutex);
                request.generation = state->generation.fetch_add(1, std::memory_order_acq_rel) + 1;
                state->pending = std::move(request);
            }
            state->wake.notify_one();
            return true;
        }
    };

    Output::Output(std::unique_ptr<Impl> impl) : impl(std::move(impl)) {}

    Output::~Output() = default;

    bool Output::open(std::unique_ptr<Output> &operation_output, diagnostics::Failure &operation_failure) {
        auto impl = std::make_unique<Impl>();
        try {
            impl->worker = std::thread([shared = impl->state] {
                run(shared);
            });
        } catch (const std::system_error &error) {
            operation_failure = diagnostics::Failure{
                "audio_output_worker_unavailable", error.what(), diagnostics::FailureKind::error, error.code()};
            return false;
        }
        operation_output = std::move(std::unique_ptr<Output>(new Output(std::move(impl))));
        return true;
    }

    bool Output::play(std::shared_ptr<const Pcm16> source,
        std::size_t first,
        PlaybackRange range,
        std::shared_ptr<Cursor> cursor,
        diagnostics::Failure &operation_failure,
        std::shared_ptr<Cursor> resume) {
        if (!source || !source->sample_rate || !source->channels || source->channels > 8 || source->samples.empty() ||
            source->samples.size() % source->channels || range.start >= range.end ||
            range.end > source->samples.size() / source->channels || !cursor) {
            operation_failure = diagnostics::Failure{"audio_output_range_invalid",
                localization::message("message.output.invalid_playback_source_or_clip_range")};
            return false;
        }
        first = (std::clamp)(first, range.start, range.end);
        cursor->frame.store(first, std::memory_order_release);
        cursor->ended.store(false, std::memory_order_release);
        Command command;
        command.kind = Command::play;
        command.source = std::move(source);
        command.first = first;
        command.range = range;
        command.cursor = std::move(cursor);
        command.resume = std::move(resume);
        return this->impl->command(std::move(command), operation_failure);
    }

    void Output::pause() {
        Command command;
        command.kind = Command::pause;
        if (diagnostics::Failure sent_failure; !this->impl->command(std::move(command), sent_failure)) {
            this->impl->state->report(0, sent_failure);
        }
    }

    void Output::stop() {
        Command command;
        command.kind = Command::stop;
        if (diagnostics::Failure sent_failure; !this->impl->command(std::move(command), sent_failure)) {
            this->impl->state->report(0, sent_failure);
        }
    }

    void Output::set_loop(bool value) {
        this->impl->state->looping.store(value, std::memory_order_release);
    }

    void Output::set_gain(float value) {
        if (std::isfinite(value)) {
            this->impl->state->gain.store(std::clamp(value, 0.f, 1.f), std::memory_order_relaxed);
        }
    }

    bool Output::alive() const {
        return this->impl->state->alive.load(std::memory_order_acquire) &&
            !this->impl->state->cancel.load(std::memory_order_acquire);
    }

    std::optional<diagnostics::Failure> Output::poll_error() {
        std::lock_guard lock(this->impl->state->mutex);
        auto error = std::move(this->impl->state->failure);
        this->impl->state->failure.reset();
        if (error && (!error->first || error->first == this->impl->state->generation.load(std::memory_order_acquire))) {
            return std::move(error->second);
        }
        return {};
    }
} // namespace qcodex::audio
