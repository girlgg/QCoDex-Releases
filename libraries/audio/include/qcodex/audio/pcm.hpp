#pragma once
#include <cstdint>
#include <span>
#include <vector>

namespace qcodex::audio {
    /**
     * @brief 借用交错 PCM16 样本，通道顺序由提供方定义，不推断扬声器角色。
     * @note samples 不拥有内存；其所有者必须覆盖读取寿命，sample_rate 单位为 Hz。
     */
    struct Pcm16View {
        /**
         * @brief 交错样本序列；样本个数等于帧数乘通道数。
         */
        std::span<const std::int16_t> samples;
        std::uint32_t sample_rate = 0, channels = 0;
        std::size_t frames() const {
            return channels ? samples.size() / channels : 0;
        }
    };
    /**
     * @brief 拥有 PCM16 样本存储，采样率为 Hz，view() 仅创建借用视图。
     */
    struct Pcm16 {
        std::uint32_t sample_rate = 0, channels = 0;
        std::vector<std::int16_t> samples;
        Pcm16View view() const {
            return {samples, sample_rate, channels};
        }
    };
} // namespace qcodex::audio
