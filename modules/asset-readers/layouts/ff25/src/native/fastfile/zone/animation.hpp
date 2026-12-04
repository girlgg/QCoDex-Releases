#pragma once
#include "zone.hpp"
namespace qcodex::asset_readers::ff25::native::fastfile::zone::animation {
    enum class Width {
        U8,
        U16,
        U32,
        I32
    };
    bool water_array(Context &,
        View,
        Width,
        std::size_t,
        std::size_t,
        std::size_t,
        bool,
        std::uint32_t,
        const Child &,
        diagnostics::Failure &operation_failure);
    bool ref_block(Context &,
        View,
        std::size_t,
        std::size_t,
        std::size_t,
        bool,
        std::uint32_t,
        diagnostics::Failure &operation_failure,
        const Child &);
    bool asset_pointer(
        Context &, View, std::size_t, std::uint32_t, std::uint32_t, diagnostics::Failure &operation_failure);
    bool script_remap(Context &, View, diagnostics::Failure &operation_failure);
    bool remap_at(Context &, View, std::size_t, diagnostics::Failure &operation_failure);
    bool embedded(Context &,
        View,
        std::size_t,
        std::size_t,
        std::uint32_t,
        const Child &,
        diagnostics::Failure &operation_failure);
    bool asset267(Context &, View, diagnostics::Failure &operation_failure);
    bool water_union(Context &, View, diagnostics::Failure &operation_failure);
    /// @brief 读取现版 MP 选择项 8、10 的 32 字节事件载荷。
    bool read_xanim_expanded_event_rows(Context &, View, diagnostics::Failure &);
    /// @brief 读取现版 MP 选择项 16 的 96 字节事件载荷。
    bool read_xanim_expanded_event_config(Context &, View, diagnostics::Failure &);
    bool water_1f9c4c0(Context &, View, diagnostics::Failure &operation_failure);
    bool water_1f1e6a0(Context &, View, diagnostics::Failure &operation_failure);
    std::uint32_t event_rva(std::uint32_t);
    bool water_1dc2e10(Context &ctx, View o, diagnostics::Failure &operation_failure);
    bool water_1dd65a0(Context &ctx, View o, diagnostics::Failure &operation_failure);
    bool water_1dd6730(Context &ctx, View o, diagnostics::Failure &operation_failure);
    bool water_1dd6c90(Context &ctx, View o, diagnostics::Failure &operation_failure);
    bool water_1dd70e0(Context &ctx, View o, diagnostics::Failure &operation_failure);
    bool water_1dd7240(Context &ctx, View o, diagnostics::Failure &operation_failure);
    bool water_1e93d20(Context &ctx, View o, diagnostics::Failure &operation_failure);
    bool water_1f1dff0(Context &ctx, View o, diagnostics::Failure &operation_failure);
    bool water_1f1e830(Context &ctx, View o, diagnostics::Failure &operation_failure);
    bool water_1f1eac0(Context &ctx, View o, diagnostics::Failure &operation_failure);
    bool water_1f1ecd0(Context &ctx, View o, diagnostics::Failure &operation_failure);
    bool water_1f1edd0(Context &ctx, View o, diagnostics::Failure &operation_failure);
    bool water_1f1f560(Context &ctx, View o, diagnostics::Failure &operation_failure);
    bool water_1f1f7d0(Context &ctx, View o, diagnostics::Failure &operation_failure);
    bool water_1f20a30(Context &ctx, View o, diagnostics::Failure &operation_failure);
    bool water_1f20bb0(Context &ctx, View o, diagnostics::Failure &operation_failure);
    bool water_1f20d60(Context &ctx, View o, diagnostics::Failure &operation_failure);
    bool water_1f21390(Context &ctx, View o, diagnostics::Failure &operation_failure);
    bool water_1f21a20(Context &ctx, View o, diagnostics::Failure &operation_failure);
    bool water_1f21eb0(Context &ctx, View o, diagnostics::Failure &operation_failure);
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone::animation
