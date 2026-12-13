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
        diagnostics::Failure &operation_failure,
        bool value_rows = false);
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
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone::auxiliary
