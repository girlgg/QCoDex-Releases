#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <cstdint>
#include <span>
#include <stop_token>
#include <vector>

namespace qcodex::compression {
    /**
     * @brief 解码一条 zlib 流并核对输入消耗量及预期解压字节数。
     * @note 整条流解码前后检查取消，成功后才发布输出。
     */
    bool decode_zlib(std::span<const std::uint8_t> input,
        std::size_t expected,
        std::vector<std::uint8_t> &output,
        diagnostics::Failure &failure,
        std::stop_token cancel = {});
}
