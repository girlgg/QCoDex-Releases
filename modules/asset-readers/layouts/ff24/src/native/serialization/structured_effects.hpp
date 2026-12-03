#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <cstdint>

namespace qcodex::asset_readers::ff24::native::serialization {
    class SourceState;
    /** @brief 按kind62读取VFX节点、模块变体、typed依赖及尾部私有数组。
     * @param[in,out] source 已进入资产帧与流15的来源状态；逻辑流、共享区、引用及capture由其维护。
     * @param[in] header 已在流1按mask15对齐读取的128B固定头逻辑坐标。
     * @param[out] failure 实际来源、引用或范围诊断；失败时调用者不发布未完成Memory。
     * @return 所有原生分支声明的子载荷读取成功时为true。
     * @note 不求值VFX模块、不创建游戏或GPU对象；未知业务字段保留其原始字节。
     */
    bool read_effects(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /** @brief 读取kind199/205/214/233/234的原始特效槽与声明数组，不求值特效。
     * @note 调用者已读取固定头并进入资产帧/流15；这几类根在流1按mask7对齐。
     */
    bool read_effect_table(
        SourceState &source, std::uint32_t kind, std::uint64_t header, diagnostics::Failure &failure);
}
