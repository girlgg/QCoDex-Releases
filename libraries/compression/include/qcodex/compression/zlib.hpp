#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <cstdint>
#include <span>
#include <stop_token>
#include <vector>

namespace qcodex::compression {
    /** @brief 解码未声明原始长度的单条 zlib 流。输出不超过 limit 字节，完整消耗输入后才发布。 */
    bool decode_zlib_bounded(std::span<const std::uint8_t> input,
        std::size_t limit,
        std::vector<std::uint8_t> &output,
        diagnostics::Failure &failure,
        std::stop_token cancel = {});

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
