#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <cstdint>

namespace qcodex::asset_readers::ff24::native::serialization {
    class SourceState;
    /** @brief 读取kind0的24B physics library头所声明的原始载荷。
     * @param[in,out] source 已进入资产帧及流15的来源状态；共享、typed引用和capture由其维护。
     * @param[in] header 调用者在流1按mask7对齐并读取的固定头逻辑坐标。
     * @param[out] failure 失败时的实际来源、字段或范围诊断；未完成Memory不由本函数发布。
     * @return 所有子载荷读取成功时为true。
     */
    bool read_physics_library(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind1的16B SFX事件头、presence规则图及typed200槽；调用合同同read_physics_library。
    bool read_physics_sfx_event(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind2的16B VFX事件头、presence规则图及typed62槽；调用合同同read_physics_library。
    bool read_physics_vfx_event(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind3的136B头、原始数据、typed事件数组和32B私有表；调用合同同read_physics_library。
    bool read_physics_asset(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief kind4的56B pipeline固定头没有子载荷；保留当前取消检查，调用合同同read_physics_library。
    bool read_physics_pipeline(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind5的88B shape头、原始数据及typed200槽；调用合同同read_physics_library。
    bool read_physics_shape(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind6的312B debug头、内嵌128B表及48B私有记录；调用合同同read_physics_library。
    bool read_physics_debug_data(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
    /// @brief 读取kind140的504B布娃娃配置、物理资源及原始字节；调用合同同本组配置结构。
    bool read_ragdoll_asset(SourceState &source, std::uint64_t header, diagnostics::Failure &failure);
}
