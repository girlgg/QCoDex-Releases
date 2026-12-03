#pragma once

#include "content.hpp"

namespace qcodex::asset_readers::frostbite {
    /** @brief 一段 L32P 流的独立解码状态。块字节与目标 PCM 在该对象寿命内保持有效。 */
    class Layer3Read final {
    public:
        Layer3Read(std::uint32_t channels, std::uint32_t rate, std::span<std::int16_t> output);
        ~Layer3Read();
        bool block(View, std::uint32_t frames, diagnostics::Failure &, std::stop_token);
        bool finish(std::uint32_t &packet_groups, diagnostics::Failure &);

    private:
        struct State;
        std::unique_ptr<State> state;
    };
}
