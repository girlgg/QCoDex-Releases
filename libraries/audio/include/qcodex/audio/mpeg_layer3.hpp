#pragma once

#include <qcodex/diagnostics/failure.hpp>
#include <cstdint>
#include <memory>
#include <span>

namespace qcodex::audio {
    /** @brief 逐帧解码 MPEG-1 Layer III，保持同一声道子流的滤波器和重叠状态。 */
    class MpegLayer3Decoder final {
    public:
        MpegLayer3Decoder();
        ~MpegLayer3Decoder();

        /** @brief 解码正好一个已定界的无填充 free-format 帧，输出交错的 1152 帧 PCM16。 */
        bool decode(std::span<const std::uint8_t> frame,
            std::uint32_t sample_rate,
            std::uint32_t channels,
            std::span<std::int16_t> output,
            diagnostics::Failure &);

    private:
        struct State;
        std::unique_ptr<State> state;
    };
}
