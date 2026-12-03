#include <qcodex/audio/mpeg_layer3.hpp>

#include <algorithm>

#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#define MINIMP3_IMPLEMENTATION
#define MINIMP3_ONLY_MP3
#include <minimp3.h>
#ifdef _MSC_VER
#pragma warning(pop)
#endif

namespace qcodex::audio {
    struct MpegLayer3Decoder::State {
        mp3dec_t decoder{};
    };

    MpegLayer3Decoder::MpegLayer3Decoder() : state(std::make_unique<State>()) {}

    MpegLayer3Decoder::~MpegLayer3Decoder() = default;

    bool MpegLayer3Decoder::decode(std::span<const std::uint8_t> frame,
        std::uint32_t sample_rate,
        std::uint32_t channels,
        std::span<std::int16_t> output,
        diagnostics::Failure &failure) {
        if (frame.size() < 36 || frame.size() > 2304 || (channels != 1 && channels != 2) ||
            output.size() != 1152 * channels || frame[0] != 0xff || frame[1] != 0xfb || (frame[2] & 0xf2)) {
            failure = {"invalid_mpeg_frame", "Expected one bounded free-format MPEG-1 Layer III frame"};
            return false;
        }
        // 帧长度由调用者从已核验的媒体边界给出，避免扫描后续帧来探测 free-format 长度。
        auto &decoder = state->decoder;
        std::copy_n(frame.begin(), sizeof decoder.header, decoder.header);
        decoder.free_format_bytes = static_cast<int>(frame.size());
        mp3dec_frame_info_t info{};
        const auto decoded =
            mp3dec_decode_frame(&decoder, frame.data(), decoder.free_format_bytes, output.data(), &info);
        if (decoded != 1152 || info.frame_offset != 0 || info.frame_bytes != static_cast<int>(frame.size()) ||
            info.hz != static_cast<int>(sample_rate) || info.channels != static_cast<int>(channels) ||
            info.layer != 3) {
            failure = {"invalid_mpeg_frame", "MPEG-1 Layer III decoder rejected the supplied frame or layout"};
            return false;
        }
        return true;
    }
}
