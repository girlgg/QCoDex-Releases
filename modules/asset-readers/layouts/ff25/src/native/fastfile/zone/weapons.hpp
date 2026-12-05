#pragma once
#include "zone.hpp"

namespace qcodex::asset_readers::ff25::native::fastfile::zone::weapon {
    enum class Width {
        U8,
        U16,
        U32,
        I32
    };
    bool block(Context &,
        View,
        std::size_t,
        std::size_t,
        std::size_t,
        bool,
        std::uint32_t,
        diagnostics::Failure &operation_failure,
        const Child &);
    bool counted(Context &,
        View,
        std::size_t,
        std::size_t,
        Width,
        std::size_t,
        bool,
        diagnostics::Failure &operation_failure,
        std::uint32_t,
        const Child &);
    bool string(Context &, View, std::size_t, std::uint32_t, diagnostics::Failure &operation_failure);
    bool remap(Context &, View, std::size_t, diagnostics::Failure &operation_failure);
    bool remap_row(Context &, View, diagnostics::Failure &operation_failure);
    bool asset_56(Context &, View, diagnostics::Failure &operation_failure);
    bool attachment_variant(Context &, View, diagnostics::Failure &operation_failure);
    bool properties(Context &, View, diagnostics::Failure &operation_failure);
    bool weapon_union_row(Context &, View, diagnostics::Failure &operation_failure);
    bool body_inline_metadata(Context &, View, diagnostics::Failure &operation_failure);
    bool body_compact_attachment(Context &, View, diagnostics::Failure &operation_failure);
    bool compact_attachment_union_row(Context &, View, bool root1784, diagnostics::Failure &operation_failure);
    bool inline_scalar_attachment_union_row(Context &, View, diagnostics::Failure &operation_failure);
    bool body_blueprint_attachment_arrays(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1dc1290(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1dd9180(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1dd9bb0(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1dda890(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1ddb450(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1ddc0f0(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1ddd4a0(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1dddb20(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1dde1b0(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1ddf310(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1ddfe00(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1de06e0(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1de0b10(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1de0db0(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1de12f0(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1de39a0(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1de3bf0(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1de3ca0(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1de4010(Context &, View, diagnostics::Failure &operation_failure);
    bool asset_14(Context &, View, diagnostics::Failure &operation_failure);
    bool asset_54(Context &, View, diagnostics::Failure &operation_failure);
    bool asset_157(Context &, View, diagnostics::Failure &operation_failure);
    bool asset_158(Context &, View, diagnostics::Failure &operation_failure);
    bool asset_340(Context &, View, diagnostics::Failure &operation_failure);
    bool asset_98(Context &, View, diagnostics::Failure &operation_failure);
    bool asset_58(Context &, View, diagnostics::Failure &operation_failure);
    bool quad_136(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1ddbe40(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1de60a0(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1e29510(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1ee5080(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1efbdc0(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1de4a00(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1e78130(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1e78380(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1de66b0(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1f024e0(Context &, View, diagnostics::Failure &operation_failure);
    bool row_1dd5f10(Context &, View, diagnostics::Failure &operation_failure);
    bool row_1de61d0(Context &, View, diagnostics::Failure &operation_failure);
    bool row_1f05620(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1dd5de0(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1e9fc90(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1ede9b0(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1ee75b0(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1de5f90(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1decde0(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1de3a70(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1e4a840(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1df25e0(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1f054f0(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1eff6d0(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1ddbc30(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1ddca00(Context &, View, diagnostics::Failure &operation_failure);
    bool row_script32(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1e09c70(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1efd650(Context &, View, diagnostics::Failure &operation_failure);
    bool row_1efa450_pair(Context &, View, diagnostics::Failure &operation_failure);
    bool row_1efa450_block(Context &, View, diagnostics::Failure &operation_failure);
    bool row_remap32(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1efa450(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1efc910(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1efc210(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1de4e50(Context &, View, diagnostics::Failure &operation_failure);
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone::weapon
