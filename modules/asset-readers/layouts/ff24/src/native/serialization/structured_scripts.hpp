#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <cstdint>

namespace qcodex::asset_readers::ff24::native::serialization {
    class SourceState;
    /// @brief 读取父记录中已有的32B脚本对象及其子值，复用bundle与AI类型的相同原生字段规则。
    bool read_script_object(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /** @brief 读取kind115的48B头内对象及其原生tag分支；不解释脚本业务值。
     * @param[in,out] source 已进入本资产帧及逻辑流15的来源状态。
     * @param[in] header 已读取的48B头逻辑坐标。
     * @param[out] failure 读取失败的实际范围、引用或取消诊断。
     */
    bool read_script_bundle(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
}
