#include <algorithm>
#include <opus.h>
#include <qcodex/audio/codec.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/localization/message.hpp>
#include <vector>

namespace qcodex::audio {
    struct OpusDecoder::Impl {
        ::OpusDecoder *value = nullptr;
        std::uint32_t channels = 0;

        ~Impl() {
            if (value) {
                opus_decoder_destroy(value);
            }
        }
    };

    OpusDecoder::OpusDecoder() noexcept = default;

    OpusDecoder::OpusDecoder(std::unique_ptr<Impl> value) : impl(std::move(value)) {}

    bool OpusDecoder::open(std::uint32_t sample_rate,
        std::uint32_t channels,
        OpusDecoder &operation_output,
        diagnostics::Failure &operation_failure) {
        if ((channels != 1 && channels != 2) ||
            (sample_rate != 8000 && sample_rate != 12000 && sample_rate != 16000 && sample_rate != 24000 &&
                sample_rate != 48000)) {
            operation_failure = {"decode_failed", opus_strerror(OPUS_BAD_ARG)};
            return false;
        }
        auto impl = std::make_unique<Impl>();
        int error = 0;
        impl->channels = channels;
        impl->value = opus_decoder_create(static_cast<opus_int32>(sample_rate), static_cast<int>(channels), &error);
        if (error || !impl->value) {
            operation_failure = diagnostics::Failure{"decode_failed", opus_strerror(error)};
            return false;
        }
        operation_output = std::move(OpusDecoder(std::move(impl)));
        return true;
    }

    OpusDecoder::~OpusDecoder() = default;

    OpusDecoder::OpusDecoder(OpusDecoder &&) noexcept = default;

    OpusDecoder &OpusDecoder::operator=(OpusDecoder &&) noexcept = default;

    bool OpusDecoder::decode(std::span<const std::uint8_t> packet,
        std::span<std::int16_t> output,
        std::size_t &operation_output,
        diagnostics::Failure &operation_failure) {
        if (!this->impl || packet.empty() || packet.size() > INT32_MAX || output.size() % this->impl->channels ||
            output.size() / this->impl->channels == 0 || output.size() / this->impl->channels > INT32_MAX) {
            operation_failure = diagnostics::Failure{
                "decode_failed", qcodex::localization::message("message.codec.invalid_opus_packet_or_output_range")};
            return false;
        }
        const int result = opus_decode(this->impl->value,
            packet.data(),
            static_cast<opus_int32>(packet.size()),
            output.data(),
            static_cast<int>(output.size() / this->impl->channels),
            0);
        if (result < 0) {
            operation_failure = diagnostics::Failure{"decode_failed", opus_strerror(result)};
            return false;
        }
        operation_output = static_cast<std::size_t>(result);
        return true;
    }

} // namespace qcodex::audio
