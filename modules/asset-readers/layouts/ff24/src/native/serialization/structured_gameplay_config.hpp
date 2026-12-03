#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <cstdint>

namespace qcodex::asset_readers::ff24::native::serialization {
    class SourceState;
    /** @brief 读取游戏配置的实际原生字段、数组和资产引用。
     * @param[in,out] source 已进入资产帧、读取根固定头并切到流15的唯一来源状态。
     * @param[in] kind 本文件支持的54、55、58、64、73、81、82、88、90、98、99、105、109、111、112、116、118。
     * @param[in] header 根固定头的逻辑来源坐标；根包装使用流1、mask7。
     * @param[out] failure 实际来源、范围或引用诊断；失败时不发布部分Memory。
     * @return 所有声明的子字段读取成功时为true；未归属的kind明确失败。
     * @note 字段内脚本字符串索引保留原值；本层不解密或替换scriptstrings。
     */
    bool read_gameplay_config(
        SourceState &source, std::uint32_t kind, std::uint64_t header, diagnostics::Failure &failure);
}
