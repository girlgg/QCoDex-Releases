// GlassMap physical input order from frozen names/glass.rs.
#include "auxiliary.hpp"
namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    namespace {
        bool glass_row(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!string_field(c, v, 0, 0x1e24820, operation_failure)) {
                return false;
            }

            std::uint32_t read_1;
            if (!c.field<std::uint32_t>(v, 8, read_1, operation_failure, 0x24da830)) {
                return false;
            }
            static_cast<void>(read_1);
            std::uint32_t read_2;
            if (!c.physical<std::uint32_t>(read_2, operation_failure, 0x24da830, 8)) {
                return false;
            }
            static_cast<void>(read_2);
            return auxiliary::deferred_array(c,
                v,
                16,
                false,
                0x1e24820,
                [&](Context &c,
                    auxiliary::ExtentValue &operation_output,
                    diagnostics::Failure &operation_failure) -> bool {
                std::uint16_t read_1;
                if (!c.field<std::uint16_t>(v, 12, read_1, operation_failure, 0x1e24820)) {
                    return false;
                }
                operation_output = auxiliary::ExtentValue{read_1, 2};
                return true;
            },
                {},
                operation_failure);
        }
        bool glass_data(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!auxiliary::deferred_array(c,
                    v,
                    0,
                    false,
                    0x1e24530,
                    [&](Context &c, auxiliary::ExtentValue &operation_output, diagnostics::Failure &operation_failure)
                        -> bool {
                std::uint32_t read_1;
                if (!c.field<std::uint32_t>(v, 8, read_1, operation_failure, 0x1e24530)) {
                    return false;
                }
                operation_output = auxiliary::ExtentValue{read_1, 12};
                return true;
            },
                    {},
                    operation_failure)) {
                return false;
            }

            if (!auxiliary::deferred_array(c,
                    v,
                    24,
                    false,
                    0x1e24530,
                    [&](Context &c, auxiliary::ExtentValue &operation_output, diagnostics::Failure &operation_failure)
                        -> bool {
                std::uint32_t read_1;
                if (!c.field<std::uint32_t>(v, 16, read_1, operation_failure, 0x1e24530)) {
                    return false;
                }
                operation_output = auxiliary::ExtentValue{read_1, 24};
                return true;
            },
                    glass_row,
                    operation_failure)) {
                return false;
            }

            return auxiliary::deferred_array(c,
                v,
                32,
                false,
                0x1e24530,
                [](Context &,
                    auxiliary::ExtentValue &operation_output,
                    diagnostics::Failure &operation_failure) -> bool {
                operation_output = auxiliary::ExtentValue{1, 24};
                return true;
            },
                auxiliary::body_1e01ca0,
                operation_failure);
        }
    } // namespace
    bool walk_glass(Context &c, diagnostics::Failure &operation_failure) {
        std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_1;
        if (!c.read(16, read_1, operation_failure)) {
            return false;
        }
        const auto [v, recurse] = read_1;
        if (recurse) {
            if (!c.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                return auxiliary::deferred_array(c,
                    v,
                    8,
                    false,
                    0x1e4a110,
                    [](Context &,
                        auxiliary::ExtentValue &operation_output,
                        diagnostics::Failure &operation_failure) -> bool {
                    operation_output = auxiliary::ExtentValue{1, 40};
                    return true;
                },
                    glass_data,
                    operation_failure);
            }, operation_failure)) {
                return false;
            }
        }
        return true;
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone
