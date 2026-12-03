#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <cstdint>

namespace qcodex::asset_readers::ff24::native::serialization {
    class SourceState;
    /** @brief 读取 kind20 的 technique 指针表、168B私有记录及其中四个88B shader记录。
     * @param[in,out] source 已进入本资产帧及逻辑流15的来源状态；字段上下文、共享区及capture由其维护。
     * @param[in] header 已读取的48B techset固定头逻辑坐标。
     * @param[out] failure 实际字段、引用或范围诊断；失败时调用者不发布未完成的Memory。
     * @return 所有实际声明的子载荷读取成功时为true。
     */
    bool read_technique_set(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);

    /** @brief 读取 kind12 的compute shader名称、80B私有变体及原始字节码。
     * @param[in,out] source 已进入本资产帧及逻辑流15的来源状态。
     * @param[in] header 已读取的48B固定头逻辑坐标。
     * @param[out] failure 实际来源或范围诊断。
     * @return 所有实际声明的子载荷读取成功时为true。
     */
    bool read_compute_shader(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);

    /** @brief 读取 kind14 的library shader名称、原始字节码及72B私有记录。
     * @param[in,out] source 已进入本资产帧及逻辑流15的来源状态。
     * @param[in] header 已读取的80B固定头逻辑坐标。
     * @param[out] failure 实际来源或范围诊断。
     * @return 所有实际声明的子载荷读取成功时为true。
     */
    bool read_library_shader(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
}
