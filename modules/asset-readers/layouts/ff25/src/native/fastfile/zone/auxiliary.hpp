#pragma once
#include "zone.hpp"
namespace qcodex::asset_readers::ff25::native::fastfile::zone::auxiliary {
    using ExtentValue = std::pair<std::size_t, std::size_t>;
    using Extent = std::function<bool(Context &, ExtentValue &, diagnostics::Failure &)>;
    using Visit = std::function<bool(Context &, View, std::size_t, std::size_t, diagnostics::Failure &)>;
    bool deferred_visit(Context &,
        View,
        std::size_t,
        bool,
        std::uint32_t,
        const Extent &,
        const Visit &,
        diagnostics::Failure &operation_failure,
        ReferenceEffects effects = ReferenceEffects::nested);
    bool deferred_array(Context &,
        View,
        std::size_t,
        bool,
        std::uint32_t,
        const Extent &,
        const Child &,
        diagnostics::Failure &operation_failure);
    bool variant_body(Context &,
        View,
        std::size_t,
        std::size_t,
        std::size_t,
        WireLayout,
        std::uint32_t,
        const Child &,
        diagnostics::Failure &operation_failure);
    bool counted(Context &,
        View,
        std::size_t,
        std::size_t,
        std::size_t,
        bool,
        std::uint32_t,
        diagnostics::Failure &operation_failure,
        const Child &);
    bool signed32(Context &,
        View,
        std::size_t,
        std::size_t,
        std::size_t,
        std::uint32_t,
        const Child &,
        diagnostics::Failure &operation_failure);
    bool signed16(Context &,
        View,
        std::size_t,
        std::size_t,
        std::size_t,
        std::uint32_t,
        const Child &,
        diagnostics::Failure &operation_failure);
    bool signed_list(Context &,
        View,
        std::size_t,
        std::size_t,
        std::size_t,
        std::uint32_t,
        const Child &,
        diagnostics::Failure &operation_failure);
    bool signed_raw(
        Context &, View, std::size_t, std::size_t, std::size_t, std::uint32_t, diagnostics::Failure &operation_failure);
    bool string(Context &, View, std::size_t, std::uint32_t, diagnostics::Failure &operation_failure);
    bool untyped_target(
        Context &, View, std::size_t, std::uint32_t, View &operation_output, diagnostics::Failure &operation_failure);
    bool row_1e15990(Context &, View, diagnostics::Failure &operation_failure);
    bool body_1dd5200(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1deda20(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1dedf10(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1dee3a0(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1dee830(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1df8890(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1dfd710(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1dfdf90(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1dfe6c0(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1dfec90(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1e00450(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1e01ca0(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1e6cf80(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1e04650(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1e048f0(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1e04d90(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1e05310(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1e0ce60(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1e0d240(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1e0d820(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1e0ddb0(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1e15520(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1e15da0(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1e18380(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1e18760(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1e19460(Context &ctx, View object, View root, diagnostics::Failure &operation_failure);
    bool body_1e19fd0(Context &ctx, View object, View root, diagnostics::Failure &operation_failure);
    bool body_1e1cc10(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1e1d4f0(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1e1e4f0(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1e1e9b0(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1e1ec80(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1e1f1a0(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1e1f3c0(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1e20830(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1e343e0(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1e4b510(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1e4cb80(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1e55f80(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1e5a570(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1e9ddb0(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1ea0740(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1ea0ee0(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1ea1040(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1ea1460(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1ea16d0(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1eb7950(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1eb7c20(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1eb9e00(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1eba090(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1ebf3b0(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1ec9c00(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1edbce0(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1edc0f0(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1edfaa0(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1f05020(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool body_1f29df0(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool pointer_110(Context &ctx, View row, diagnostics::Failure &operation_failure);
    bool pointer_145(Context &ctx, View row, diagnostics::Failure &operation_failure);
    bool pointer_27(Context &ctx, View row, diagnostics::Failure &operation_failure);
    bool pointer_281(Context &ctx, View row, diagnostics::Failure &operation_failure);
    bool pointer_297(Context &ctx, View row, diagnostics::Failure &operation_failure);
    bool pointer_54(Context &ctx, View row, diagnostics::Failure &operation_failure);
    bool pointer_6(Context &ctx, View row, diagnostics::Failure &operation_failure);
    bool row_1dfe840(Context &ctx, View row, diagnostics::Failure &operation_failure);
    bool row_1dff810(Context &ctx, View row, diagnostics::Failure &operation_failure);
    bool row_1e69a80(Context &ctx, View row, diagnostics::Failure &operation_failure);
    bool row_1e17d50(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool row_1e18030(Context &ctx, View object, View root, diagnostics::Failure &operation_failure);
    bool row_1e19040(Context &ctx, View object, diagnostics::Failure &operation_failure);
    bool row_1e19140(Context &ctx, View object, View root, diagnostics::Failure &operation_failure);
    bool signed_three(Context &ctx, View object, std::uint32_t rva, diagnostics::Failure &operation_failure);
    bool string_row_1e07a10(Context &ctx, View row, diagnostics::Failure &operation_failure);
    bool string_row_1e0dcb0(Context &ctx, View row, diagnostics::Failure &operation_failure);
    bool two_110(Context &ctx, View row, diagnostics::Failure &operation_failure);
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone::auxiliary
