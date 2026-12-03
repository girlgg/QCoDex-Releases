#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <cstdint>
#include <memory>
#include <span>

namespace qcodex::audio {
    /**
     * @brief 可移动的有状态 Opus 包解码器；同一连续流按包序使用。
     */
    class OpusDecoder final {
    public:
        OpusDecoder() noexcept;

        /**
         * @brief 按 sample_rate（Hz）与 channels 创建解码器，成功后替换输出对象。
         */
        static bool open(std::uint32_t sample_rate,
            std::uint32_t channels,
            OpusDecoder &operation_output,
            diagnostics::Failure &operation_failure);

        ~OpusDecoder();

        OpusDecoder(OpusDecoder &&) noexcept;

        OpusDecoder &operator=(OpusDecoder &&) noexcept;

        /**
         * @brief 解码一个包到调用方 PCM16 缓冲区，成功时返回本包每通道帧数；缓冲区按总样本数提供。
         */
        bool decode(std::span<const std::uint8_t>,
            std::span<std::int16_t> output,
            std::size_t &operation_output,
            diagnostics::Failure &operation_failure);

    private:
        struct Impl;
        std::unique_ptr<Impl> impl;

        explicit OpusDecoder(std::unique_ptr<Impl>);
    };

} // namespace qcodex::audio
