#pragma once
#include <cstdint>
#include <span>

namespace qcodex::asset_readers::iw_fastfile::strings {
    /** @brief FF24及历史FF25已证相同的字节变换族；marker与长度由格式入口解释。 */
    enum class Family {
        Add,
        Sub,
        Mul,
        Chain
    };

    /** @brief 由格式提供的不可变参数；旋转系数借用静态C++数组。 */
    struct Rule {
        Family kind;
        /// @brief Add/Sub取低八位，Mul保留32位状态及算术右移。
        std::uint32_t seed;
        /// @brief Chain逐位置ROR8系数；其他族为空，不依赖运行时表或哈希。
        std::span<const std::uint8_t> rotations;
    };

    /** @brief 在调用方拥有的字节上应用普通状态算法或固定Chain系数。
     * @param[in,out] bytes 格式入口已确定的实际变换范围，不推断长度头或终止符。
     * @param[in] rule 同一来源码域的参数；Chain系数须覆盖bytes。
     * @retval false 系数范围不足，bytes保持原样。
     */
    bool decode_bytes(std::span<std::uint8_t> bytes, const Rule &rule);

    /** @brief 按已证SplitMix64状态逐字节ROR8，遇首NUL或span末尾停止。
     * @param[in,out] bytes 调用方拥有的正文范围；格式入口决定起点及缓存标记。
     * @param[in] seed 当前明确码域的64位初始状态。
     */
    void decode_splitmix(std::span<std::uint8_t> bytes, std::uint64_t seed);
}
