// Literal physical bodies from the frozen IW FF25 auxiliary load chain.
#include "auxiliary.hpp"
#include "weapons.hpp"
#include <tuple>

namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    bool read_feature_data_array(Context &, View, diagnostics::Failure &operation_failure);
}
namespace qcodex::asset_readers::ff25::native::fastfile::zone::auxiliary {
    bool body_1dd5200(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
            return signed_list(ctx, object, 8, 0x10, 8, 0x1DD5200, pointer_110, operation_failure);
        }, operation_failure);
    }
    bool body_1deda20(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
            return signed_list(ctx, object, 8, 0x10, 32, 0x1DEDA20, body_1e9ddb0, operation_failure);
        }, operation_failure);
    }
    bool body_1dedf10(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
            return signed_list(ctx, object, 8, 0x10, 8, 0x1DEDF10, pointer_110, operation_failure);
        }, operation_failure);
    }
    bool body_1dee3a0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
            return signed_list(ctx, object, 8, 0x10, 8, 0x1DEE3A0, pointer_110, operation_failure);
        }, operation_failure);
    }
    bool body_1dee830(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
            return signed_list(ctx, object, 8, 0x10, 8, 0x1DEE830, pointer_110, operation_failure);
        }, operation_failure);
    }
    bool body_1df8890(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
            return counted(ctx, object, 8, 0x10, 8, true, 0x1DF8890, operation_failure, pointer_145);
        }, operation_failure);
    }
    bool body_1dfd710(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
            for (const auto slot : {8, 0x48, 0xB8, 0xF8, 0x168, 0x1A8}) {
                if (!ctx.asset_pointer(object, slot, 86, 0x1DCE540, operation_failure)) {
                    return false;
                }
            }
            qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
            if (!ctx.subview(object,
                    object.size == 1400       ? 0x530
                        : object.size == 1336 ? 0x4f0
                        : object.size == 1328 ? 0x4e8
                                              : 0x4a8,
                    16,
                    read_1,
                    operation_failure,
                    0x1DFD710)) {
                return false;
            }
            if (!weapon::body_1df25e0(ctx, read_1, operation_failure)) {
                return false;
            }

            return ctx.asset_pointer(object,
                object.size == 1400       ? 0x558
                    : object.size == 1336 ? 0x518
                    : object.size == 1328 ? 0x510
                    : object.size == 1264 ? 0x4d0
                                          : 0x4c8,
                318,
                0x1DFD9E0,
                operation_failure);
        }, operation_failure);
    }
    bool body_1dfdf90(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
            if (!counted(ctx, object, 8, 0x10, 32, true, 0x1DFDF90, operation_failure, {})) {
                return false;
            }
            if (!counted(ctx, object, 0x18, 0x38, 56, true, 0x1DFDF90, operation_failure, body_1dfe6c0)) {
                return false;
            }

            if (!counted(ctx, object, 0x20, 0x3C, 40, true, 0x1DFDF90, operation_failure, body_1dfec90)) {
                return false;
            }

            if (!deferred_array(ctx,
                    object,
                    0x28,
                    true,
                    0x1DFDF90,
                    [&](Context &ctx, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint32_t read_1;
                if (!ctx.field<std::uint32_t>(object, 0x3C, read_1, operation_failure, 0x1DFDF90)) {
                    return false;
                }
                operation_output = ExtentValue{static_cast<std::uint32_t>(read_1 + std::uint32_t{1}), 4};
                return true;
            },
                    {},
                    operation_failure)) {
                return false;
            }
            return counted(ctx, object, 0x30, 0x40, 24, true, 0x1DFDF90, operation_failure, body_1eb7c20);
        }, operation_failure);
    }
    bool body_1dfe6c0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        if (!counted(ctx, object, 0x10, 0x18, 32, true, 0x1DFE6C0, operation_failure, {})) {
            return false;
        }

        return counted(ctx, object, 0x20, 0x28, 8, true, 0x1DFE6C0, operation_failure, row_1dfe840);
    }
    bool body_1dfec90(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        if (!counted(ctx, object, 8, 0x10, 32, true, 0x1DFEC90, operation_failure, {})) {
            return false;
        }

        return counted(ctx, object, 0x18, 0x20, 8, true, 0x1DFEC90, operation_failure, row_1dfe840);
    }
    bool body_1e00450(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        for (const auto [slot, count_at, stride] :
            {std::tuple{0, 0x18, 12}, std::tuple{8, 0x1C, 32}, std::tuple{0x10, 0x20, 20}}) {
            if (!counted(ctx, object, slot, count_at, stride, true, 0x1E00450, operation_failure, {})) {
                return false;
            }
        }

        return true;
    }
    bool body_1e01ca0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        if (!counted(ctx, object, 0, 0x10, 1, true, 0x1E01CA0, operation_failure, {})) {
            return false;
        }

        return deferred_array(ctx,
            object,
            8,
            true,
            0x1E01CA0,
            [&](Context &ctx, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
            std::uint16_t read_1;
            if (!ctx.field<std::uint16_t>(object, 0x14, read_1, operation_failure, 0x1E01CA0)) {
                return false;
            }
            operation_output = ExtentValue{read_1, 4};
            return true;
        },
            {},
            operation_failure);
    }
    bool body_1e6cf80(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        const bool expanded = object.size == 272;
        const auto rva = expanded ? 0x1E6CF80 : 0x1E02970;
        qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
        if (!ctx.subview(object, 0, 40, read_1, operation_failure, rva)) {
            return false;
        }
        if (!body_1e00450(ctx, read_1, operation_failure)) {
            return false;
        }

        if (!counted(ctx, object, 0x30, 0x28, 1, false, rva, operation_failure, {})) {
            return false;
        }

        for (const auto [slot, stride] :
            {std::pair{0x38, 2}, std::pair{0x40, 4}, std::pair{0x48, 12}, std::pair{0x50, 4}, std::pair{0x58, 4}}) {
            if (!counted(ctx, object, slot, 0x18, stride, false, rva, operation_failure, {})) {
                return false;
            }
        }
        if (!deferred_array(ctx,
                object,
                0x60,
                false,
                rva,
                [&](Context &ctx, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
            std::uint32_t read_1;
            if (!ctx.field<std::uint32_t>(object, 0x18, read_1, operation_failure, rva)) {
                return false;
            }
            const auto count = static_cast<std::uint32_t>(read_1 + std::uint32_t{7}) >> 3;
            operation_output = ExtentValue{count, 1};
            return true;
        },
                {},
                operation_failure)) {
            return false;
        }

        for (const auto [slot, stride] : {std::pair{0x68, 2},
                 std::pair{0x70, expanded ? 2 : 4},
                 std::pair{0x78, expanded ? 4 : 2},
                 std::pair{0x80, 2}}) {
            if (!counted(ctx, object, slot, 0x18, stride, false, rva, operation_failure, {})) {
                return false;
            }
        }
        if (expanded) {
            if (!counted(ctx, object, 0x88, 0x18, 2, false, rva, operation_failure, {})) {
                return false;
            }
        }
        const std::size_t shift = expanded ? 8 : 0;
        if (!counted(ctx, object, 0x88 + shift, 0x18, 8, false, rva, operation_failure, pointer_27)) {
            return false;
        }

        if (!counted(ctx, object, 0x90 + shift, 0x18, 24, false, rva, operation_failure, {})) {
            return false;
        }

        if (!counted(ctx, object, 0xA0 + shift, 0x98 + shift, 8, false, rva, operation_failure, {})) {
            return false;
        }

        if (!counted(ctx, object, 0xA8 + shift, 0x18, 8, false, rva, operation_failure, pointer_297)) {
            return false;
        }

        if (!counted(ctx, object, 0xB0 + shift, 0x18, 1, false, rva, operation_failure, {})) {
            return false;
        }

        if (!counted(ctx, object, 0xC0 + shift, 0xB8 + shift, 8, false, rva, operation_failure, pointer_281)) {
            return false;
        }

        if (!counted(ctx, object, 0xC8 + shift, 0x18, 2, false, rva, operation_failure, {})) {
            return false;
        }

        if (!counted(ctx, object, 0xD8 + shift, 0xD0 + shift, 16, false, rva, operation_failure, {})) {
            return false;
        }

        if (!counted(ctx, object, 0xE0 + shift, 0x18, 2, false, rva, operation_failure, {})) {
            return false;
        }

        if (!counted(ctx,
                object,
                0xE8 + shift,
                0x18,
                8,
                false,
                rva,
                operation_failure,
                expanded ? row_1e69a80 : row_1dff810)) {
            return false;
        }

        if (!deferred_array(ctx,
                object,
                0xF0 + shift,
                false,
                rva,
                [&](Context &, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
            operation_output = ExtentValue{1, 24};
            return true;
        },
                body_1e01ca0,
                operation_failure)) {
            return false;
        }

        if (!counted(ctx, object, 0xF8 + shift, 0x18, 2, false, rva, operation_failure, {})) {
            return false;
        }

        return counted(ctx, object, 0x100 + shift, 0x18, 4, false, rva, operation_failure, {});
    }
    bool body_1e04650(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
            if (!counted(ctx, object, 0x10, 8, 16, false, 0x1E04650, operation_failure, body_1e04d90)) {
                return false;
            }

            return ctx.asset_pointer(object, object.size == 64 ? 0x30 : 0x38, 110, 0x1e2b270, operation_failure);
        }, operation_failure);
    }
    bool body_1e048f0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
            qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
            if (!ctx.subview(object, 8, 32, read_1, operation_failure, 0x1E048F0)) {
                return false;
            }
            return read_feature_data_array(ctx, read_1, operation_failure);
        }, operation_failure);
    }
    bool body_1e04d90(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        if (!string(ctx, object, 0, 0x1E04D90, operation_failure)) {
            return false;
        }

        return string(ctx, object, 8, 0x1E04D90, operation_failure);
    }
    bool body_1e05310(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
            for (const auto slot : {8, 0x10, 0x18}) {
                if (!ctx.asset_pointer(object, slot, 14, 0x1DC1680, operation_failure)) {
                    return false;
                }
            }

            return true;
        }, operation_failure);
    }
    bool body_1e0ce60(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        return ctx.with_recursion(0x1E0CE60, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
            if (!string(ctx, object, 8, 0x1E0CE60, operation_failure)) {
                return false;
            }

            if (!signed32(ctx, object, 0x20, 0x40, 56, 0x1E0CE60, body_1e0ddb0, operation_failure)) {
                return false;
            }

            if (!signed16(ctx, object, 0x28, 0x44, 40, 0x1E0CE60, body_1e0d240, operation_failure)) {
                return false;
            }

            return deferred_array(ctx,
                object,
                0x30,
                false,
                0x1E0CE60,
                [&](Context &, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                operation_output = ExtentValue{1, 88};
                return true;
            },
                body_1e0ce60,
                operation_failure);
        }, operation_failure);
    }
    bool body_1e0d240(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        if (!string(ctx, object, 0, 0x1E0D240, operation_failure)) {
            return false;
        }

        if (!signed32(ctx, object, 8, 0x10, 16, 0x1E0D240, {}, operation_failure)) {
            return false;
        }

        return signed16(ctx, object, 0x18, 0x20, 8, 0x1E0D240, string_row_1e07a10, operation_failure);
    }
    bool body_1e0d820(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
            return deferred_array(ctx,
                object,
                8,
                false,
                0x1E0D820,
                [&](Context &, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                operation_output = ExtentValue{1, 88};
                return true;
            },
                body_1e0ce60,
                operation_failure);
        }, operation_failure);
    }
    bool body_1e0ddb0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        if (!string(ctx, object, 0, 0x1E0DDB0, operation_failure)) {
            return false;
        }

        if (!signed32(ctx, object, 0x10, 0xC, 40, 0x1E0DDB0, string_row_1e0dcb0, operation_failure)) {
            return false;
        }

        if (!signed32(ctx, object, 0x18, 0x20, 16, 0x1E0DDB0, {}, operation_failure)) {
            return false;
        }

        return signed32(ctx, object, 0x28, 0x30, 16, 0x1E0DDB0, {}, operation_failure);
    }
    bool body_1e15520(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
            return deferred_array(ctx,
                object,
                0x10,
                false,
                0x1E15520,
                [&](Context &ctx, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint64_t read_1;
                if (!ctx.field<std::uint64_t>(object, 8, read_1, operation_failure, 0x1E15520)) {
                    return false;
                }
                operation_output = ExtentValue{read_1, 40};
                return true;
            },
                body_1e15da0,
                operation_failure);
        }, operation_failure);
    }
    bool body_1e15da0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        return ctx.with_recursion(0x1E15DA0, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
            if (!deferred_array(ctx,
                    object,
                    0x10,
                    false,
                    0x1E15DA0,
                    [&](Context &ctx, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint64_t read_1;
                if (!ctx.field<std::uint64_t>(object, 8, read_1, operation_failure, 0x1E15DA0)) {
                    return false;
                }
                operation_output = ExtentValue{read_1, 24};
                return true;
            },
                    row_1e15990,
                    operation_failure)) {
                return false;
            }
            return deferred_array(ctx,
                object,
                0x20,
                false,
                0x1E15DA0,
                [&](Context &ctx, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint64_t read_1;
                if (!ctx.field<std::uint64_t>(object, 0x18, read_1, operation_failure, 0x1E15DA0)) {
                    return false;
                }
                operation_output = ExtentValue{read_1, 40};
                return true;
            },
                body_1e15da0,
                operation_failure);
        }, operation_failure);
    }
    bool body_1e18380(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        if (!string(ctx, object, 0, 0x1E18380, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 8, 27, 0x1DE6B70, operation_failure)) {
            return false;
        }

        return ctx.asset_pointer(object, 0x10, 27, 0x1DE6B70, operation_failure);
    }
    bool body_1e18760(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        if (diagnostics::Failure validation_failure;
            !ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
            if (!deferred_visit(ctx,
                    object,
                    0x1B8,
                    true,
                    0x1E18760,
                    [&](Context &, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                operation_output = ExtentValue{5, 104};
                return true;
            },
                    [&](Context &ctx,
                        View data,
                        std::size_t count,
                        std::size_t stride,
                        diagnostics::Failure &operation_failure) -> bool {
                for (std::size_t index = 0; index < count; ++index) {
                    if (!ctx.check(operation_failure)) {
                        return false;
                    }
                    qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
                    if (!ctx.subview(data, index * stride, stride, read_1, operation_failure, 0x1E19460)) {
                        return false;
                    }
                    if (!body_1e19460(ctx, read_1, object, operation_failure)) {
                        return false;
                    }
                }

                return true;
            },
                    operation_failure)) {
                return false;
            }

            if (!counted(ctx, object, 0x1C0, 0x260, 16, true, 0x1E18760, operation_failure, row_1e19040)) {
                return false;
            }

            for (const auto slot : {0x1D0, 0x1D8, 0x1E0}) {
                if (!deferred_visit(ctx,
                        object,
                        slot,
                        true,
                        0x1E18760,
                        [&](Context &ctx, ExtentValue &operation_output, diagnostics::Failure &operation_failure)
                            -> bool {
                    qcodex::asset_readers::ff25::native::fastfile::zone::View target;
                    if (!untyped_target(ctx, object, 0x1B8, 0x1E18760, target, operation_failure)) {
                        return false;
                    }
                    std::uint32_t read_1;
                    if (!ctx.field<std::uint32_t>(target, 0x60, read_1, operation_failure, 0x1E18760)) {
                        return false;
                    }
                    operation_output = ExtentValue{read_1, 16};
                    return true;
                },
                        [&](Context &ctx,
                            View data,
                            std::size_t count,
                            std::size_t stride,
                            diagnostics::Failure &operation_failure) -> bool {
                    for (std::size_t index = 0; index < count; ++index) {
                        if (!ctx.check(operation_failure)) {
                            return false;
                        }

                        qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
                        if (!ctx.subview(data, index * stride, stride, read_1, operation_failure, 0x1E18030)) {
                            return false;
                        }
                        if (!row_1e18030(ctx, read_1, object, operation_failure)) {
                            return false;
                        }
                    }

                    return true;
                },
                        operation_failure)) {
                    return false;
                }
            }
            if (!deferred_visit(ctx,
                    object,
                    0x1C8,
                    true,
                    0x1E18760,
                    [&](Context &ctx, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint32_t read_1;
                if (!ctx.field<std::uint32_t>(object, 0x260, read_1, operation_failure, 0x1E18760)) {
                    return false;
                }
                operation_output = ExtentValue{read_1, 8};
                return true;
            },
                    [&](Context &ctx,
                        View data,
                        std::size_t count,
                        std::size_t stride,
                        diagnostics::Failure &operation_failure) -> bool {
                for (std::size_t index = 0; index < count; ++index) {
                    if (!ctx.check(operation_failure)) {
                        return false;
                    }

                    qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
                    if (!ctx.subview(data, index * stride, stride, read_1, operation_failure, 0x1E19140)) {
                        return false;
                    }
                    if (!row_1e19140(ctx, read_1, object, operation_failure)) {
                        return false;
                    }
                }

                return true;
            },
                    operation_failure)) {
                return false;
            }

            for (const auto [slot, count_at] : {
                     std::pair{0x1E8, 0x264},
                     std::pair{0x1F0, 0x1F8},
                     std::pair{0x200, 0x208},
                     std::pair{0x210, 0x218},
                     std::pair{0x220, 0x228},
                     std::pair{0x230, 0x238},
                     std::pair{0x240, 0x248},
                     std::pair{0x250, 0x258},
                 }) {
                if (!counted(ctx, object, slot, count_at, 24, true, 0x1E18760, operation_failure, {})) {
                    return false;
                }
            }

            return true;
        }, validation_failure)) {
            operation_failure = validation_failure;
            return false;
        }

        return true;
    }
    bool body_1e19460(Context &ctx, View object, View root, diagnostics::Failure &operation_failure) {
        if (!counted(ctx, object, 0x50, 0x60, 24, true, 0x1E19460, operation_failure, body_1e18380)) {
            return false;
        }

        if (!deferred_visit(ctx,
                object,
                0,
                true,
                0x1E19460,
                [&](Context &ctx, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
            std::uint32_t read_1;
            if (!ctx.field<std::uint32_t>(object, 0x60, read_1, operation_failure, 0x1E19460)) {
                return false;
            }
            operation_output = ExtentValue{read_1, 16};
            return true;
        },
                [&](Context &ctx,
                    View data,
                    std::size_t count,
                    std::size_t stride,
                    diagnostics::Failure &operation_failure) -> bool {
            for (std::size_t index = 0; index < count; ++index) {
                if (!ctx.check(operation_failure)) {
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
                if (!ctx.subview(data, index * stride, stride, read_1, operation_failure, 0x1E19FD0)) {
                    return false;
                }
                if (!body_1e19fd0(ctx, read_1, root, operation_failure)) {
                    return false;
                }
            }

            return true;
        },
                operation_failure)) {
            return false;
        }

        for (const auto [slot, stride] : {
                 std::pair{8, 0x930},
                 std::pair{0x10, 0x2D0},
                 std::pair{0x18, 0xEC40},
                 std::pair{0x20, 0x21C0},
                 std::pair{0x28, 0xEC40},
                 std::pair{0x30, 0x21C0},
                 std::pair{0x38, 0xEC40},
                 std::pair{0x40, 0x21C0},
                 std::pair{0x48, 0x30},
             }) {
            if (!counted(ctx, object, slot, 0x60, stride, true, 0x1E19460, operation_failure, {})) {
                return false;
            }
        }
        return counted(ctx, object, 0x58, 0x64, 16, true, 0x1E19460, operation_failure, row_1e17d50);
    }
    bool body_1e19fd0(Context &ctx, View object, View root, diagnostics::Failure &operation_failure) {
        for (const auto slot : {0, 8}) {
            if (!deferred_array(ctx,
                    object,
                    slot,
                    true,
                    0x1E19FD0,
                    [&](Context &ctx, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint32_t read_1;
                if (!ctx.field<std::uint32_t>(root, 0x264, read_1, operation_failure, 0x1E19FD0)) {
                    return false;
                }
                operation_output = ExtentValue{read_1, 24};
                return true;
            },
                    {},
                    operation_failure)) {
                return false;
            }
        }

        return true;
    }
    bool body_1e1cc10(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        const std::size_t shift = object.size == 104 ? 24 : 0;
        return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
            for (std::size_t slot = 8; slot < (shift ? 56u : 32u); slot += 8) {
                if (!ctx.asset_pointer(object, slot, 363, 0x1E1CDB0, operation_failure)) {
                    return false;
                }
            }
            for (const auto slot : {0x20, 0x28, 0x30}) {
                if (!ctx.asset_pointer(object, slot + shift, 364, 0x1E1D080, operation_failure)) {
                    return false;
                }
            }
            for (const auto slot : {0x38, 0x40, 0x48}) {
                if (!ctx.asset_pointer(object, slot + shift, 193, 0x1DDF750, operation_failure)) {
                    return false;
                }
            }

            return true;
        }, operation_failure);
    }
    bool body_1e1d4f0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
            for (std::size_t slot = 8; slot < object.size; slot += 8) {
                if (!ctx.asset_pointer(object, slot, 58, 0x1DF1A50, operation_failure)) {
                    return false;
                }
            }

            return true;
        }, operation_failure);
    }
    bool body_1e1e4f0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
            if (object.size == 6680) {
                for (std::size_t row = 0x18; row < object.size; row += 0x68) {
                    for (const auto group : {0x8, 0x28, 0x48}) {
                        const auto slot = row + group;
                        if (!ctx.asset_pointer(object, slot, 10, 0x1c661d0, operation_failure) ||
                            !ctx.asset_pointer(object, slot + 8, 10, 0x1c661d0, operation_failure) ||
                            !ctx.asset_pointer(object, slot + 16, 58, 0x1c97b50, operation_failure) ||
                            !ctx.asset_pointer(object, slot + 24, 58, 0x1c97b50, operation_failure)) {
                            return false;
                        }
                    }
                }
                return true;
            }
            for (std::size_t start = 0; start < 0xE00; start += 0x38) {
                for (const auto field : {0x20, 0x28, 0x30, 0x38, 0x40, 0x48}) {
                    if (!ctx.asset_pointer(object, start + field, 10, 0x1DC1420, operation_failure)) {
                        return false;
                    }
                }
            }

            return true;
        }, operation_failure);
    }
    bool body_1e1e9b0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        for (const auto [slot, count_at] : {std::pair{0, 0x14}, std::pair{8, 0x16}}) {
            if (!deferred_array(ctx,
                    object,
                    slot,
                    false,
                    0x1E1E9B0,
                    [&](Context &ctx, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint16_t read_1;
                if (!ctx.field<std::uint16_t>(object, count_at, read_1, operation_failure, 0x1E1E9B0)) {
                    return false;
                }
                operation_output = ExtentValue{read_1, 8};
                return true;
            },
                    {},
                    operation_failure)) {
                return false;
            }
        }

        return true;
    }
    bool body_1e1ec80(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        for (std::size_t slot = 0; slot < object.size; slot += 8) {
            if (!deferred_array(ctx,
                    object,
                    slot,
                    false,
                    0x1E1EC80,
                    [&](Context &, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                operation_output = ExtentValue{1, 160};
                return true;
            },
                    body_1e1f1a0,
                    operation_failure)) {
                return false;
            }
        }

        return true;
    }
    bool body_1e1f1a0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        for (std::size_t slot = 0; slot < 0xA0; slot += 8) {
            if (!ctx.asset_pointer(object, slot, 193, 0x1DDF750, operation_failure)) {
                return false;
            }
        }

        return true;
    }
    bool body_1e1f3c0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        return ctx.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
            for (const auto slot : {8, 0x10, 0x18, 0x20}) {
                std::uint64_t key;
                if (!c.field<std::uint64_t>(object, slot, key, operation_failure, 0x1e1f3c0)) {
                    return false;
                }
                if (!key) {
                    continue;
                }
                if (!c.reference_slot(object, slot, 0x1e1f3c0, key, operation_failure)) {
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::Reference ref;
                if (!c.begin_reference(key, 1, false, ref, operation_failure, false, ReferenceEffects::nested)) {
                    return false;
                }
                // Both group shapes have native readers. A cached object supplies
                // its established extent; it cannot select a serialized variant.
                const auto size = ref.inline_data ? (c.alternative(WireLayout::footstep_sound_groups) ? 32u : 24u)
                    : ref.materialized            ? ref.materialized->size
                                                  : 24u;
                std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_1;
                if (!c.read(size, read_1, operation_failure)) {
                    return false;
                }
                const auto [data, recurse] = read_1;
                qcodex::asset_readers::ff25::native::fastfile::zone::View target;
                if (!c.bind_reference(ref, data, target, operation_failure)) {
                    return false;
                }
                if (recurse) {
                    if (!body_1e1ec80(c, target, operation_failure)) {
                        return false;
                    }
                }
                if (!c.finish_reference(ref, operation_failure)) {
                    return false;
                }
            }

            return true;
        }, operation_failure);
    }

    bool body_1e20830(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
            for (const auto start : {8, 0x208}) {
                for (std::size_t slot = start; slot < start + 0x200; slot += 8) {
                    if (!ctx.asset_pointer(object, slot, 58, 0x1DF1A50, operation_failure)) {
                        return false;
                    }
                }
            }

            return true;
        }, operation_failure);
    }
    bool body_1e343e0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
            return ctx.asset_pointer(object, 8, 14, 0x1DC1680, operation_failure);
        }, operation_failure);
    }
    bool body_1e4b510(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
            if (!signed_raw(ctx, object, 0x10, 0x20, 16, 0x1E4B510, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
            if (!ctx.subview(object, 0x30, 56, read_1, operation_failure, 0x1E4B510)) {
                return false;
            }
            if (!signed_three(ctx, read_1, 0x1DC50F0, operation_failure)) {
                return false;
            }

            if (!signed_raw(ctx, object, 0x68, 0x78, 16, 0x1E4B510, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_2;
            if (!ctx.subview(object, 0x88, 56, read_2, operation_failure, 0x1E4B510)) {
                return false;
            }
            return signed_three(ctx, read_2, 0x1DC4B80, operation_failure);
        }, operation_failure);
    }
    bool body_1e4cb80(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
            for (const auto slot : {8, 0x10, 0x18, 0x20, 0x28, 0x30}) {
                if (!ctx.asset_pointer(object, slot, 193, 0x1DDF750, operation_failure)) {
                    return false;
                }
            }

            return true;
        }, operation_failure);
    }
    bool body_1e55f80(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
            for (const auto slot : {0x88, 0x90, 0xB0}) {
                if (!ctx.asset_pointer(object, slot, 136, 0x1DD94D0, operation_failure)) {
                    return false;
                }
            }
            if (!ctx.asset_pointer(object, 0xB8, 408, 0x1E563B0, operation_failure)) {
                return false;
            }

            for (const auto slot : {0x1A8, 0x1B0, 0x1C0, 0x1C8}) {
                if (!ctx.asset_pointer(object, slot, 136, 0x1DD94D0, operation_failure)) {
                    return false;
                }
            }
            if (!ctx.asset_pointer(object, 0x1D0, 408, 0x1E563B0, operation_failure)) {
                return false;
            }

            for (const auto slot : {0x2C0, 0x2C8, 0x2D8, 0x2E0}) {
                if (!ctx.asset_pointer(object, slot, 136, 0x1DD94D0, operation_failure)) {
                    return false;
                }
            }
            if (!ctx.asset_pointer(object, 0x2E8, 408, 0x1E563B0, operation_failure)) {
                return false;
            }

            if (!ctx.asset_pointer(object, 0x2F8, 85, 0x1DDB5C0, operation_failure)) {
                return false;
            }

            return ctx.asset_pointer(object, 0x300, 193, 0x1DDF750, operation_failure);
        }, operation_failure);
    }
    bool body_1e5a570(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        if (!string(ctx, object, 0, 0x1E5A570, operation_failure)) {
            return false;
        }

        return string(ctx, object, 8, 0x1E5A570, operation_failure);
    }
    bool body_1e9ddb0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        return signed_list(ctx, object, 0x10, 0x18, 16, 0x1E9DDB0, two_110, operation_failure);
    }
    bool body_1ea0740(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
            if (!counted(ctx, object, 0x20, 8, 272, false, 0x1EA0740, operation_failure, body_1ea16d0)) {
                return false;
            }

            if (!counted(ctx, object, 0x28, 0xC, 88, false, 0x1EA0740, operation_failure, body_1ea1040)) {
                return false;
            }

            if (!counted(ctx, object, 0x30, 0x10, 16, false, 0x1EA0740, operation_failure, {})) {
                return false;
            }
            if (!counted(ctx, object, 0x38, 0x14, 56, true, 0x1EA0740, operation_failure, body_1ea0ee0)) {
                return false;
            }

            return counted(ctx, object, 0x40, 0x18, 24, true, 0x1EA0740, operation_failure, body_1ea1460);
        }, operation_failure);
    }
    bool body_1ea0ee0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        if (!string(ctx, object, 8, 0x1EA0EE0, operation_failure)) {
            return false;
        }

        return string(ctx, object, 0x18, 0x1EA0EE0, operation_failure);
    }
    bool body_1ea1040(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        if (!string(ctx, object, 8, 0x1EA1040, operation_failure)) {
            return false;
        }

        if (!string(ctx, object, 0x10, 0x1EA1040, operation_failure)) {
            return false;
        }

        if (!counted(ctx, object, 0x20, 0x18, 8, false, 0x1EA1040, operation_failure, {})) {
            return false;
        }

        if (!string(ctx, object, 0x28, 0x1EA1040, operation_failure)) {
            return false;
        }

        for (const auto [slot, count_at, stride] : {std::tuple{0x38, 0x30, 8}, std::tuple{0x48, 0x40, 4}}) {
            if (!deferred_array(ctx,
                    object,
                    slot,
                    false,
                    0x1EA1040,
                    [&](Context &ctx, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint64_t read_1;
                if (!ctx.field<std::uint64_t>(object, count_at, read_1, operation_failure, 0x1EA1040)) {
                    return false;
                }
                operation_output = ExtentValue{read_1, stride};
                return true;
            },
                    {},
                    operation_failure)) {
                return false;
            }
        }

        return true;
    }
    bool body_1ea1460(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        return counted(ctx, object, 0x10, 8, 16, true, 0x1EA1460, operation_failure, body_1e5a570);
    }
    bool body_1ea16d0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        for (const auto slot : {8, 0x20, 0x28}) {
            if (!string(ctx, object, slot, 0x1EA16D0, operation_failure)) {
                return false;
            }
        }

        return true;
    }
    bool body_1eb7950(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        if (!string(ctx, object, 8, 0x1EB7950, operation_failure)) {
            return false;
        }

        return counted(ctx, object, 0x18, 0x20, 32, true, 0x1EB7950, operation_failure, {});
    }
    bool body_1eb7c20(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        return deferred_array(ctx,
            object,
            0,
            true,
            0x1EB7C20,
            [&](Context &ctx, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
            std::uint8_t read_1;
            if (!ctx.field<std::uint8_t>(object, 8, read_1, operation_failure, 0x1EB7C20)) {
                return false;
            }
            operation_output = ExtentValue{read_1, 80};
            return true;
        },
            body_1eb7950,
            operation_failure);
    }
    bool body_1eb9e00(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
            return counted(ctx, object, 8, 0x10, 80, false, 0x1EB9E00, operation_failure, body_1eba090);
        }, operation_failure);
    }
    bool body_1eba090(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        for (const auto slot : {0, 8, 0x10, 0x18, 0x20, 0x28}) {
            if (!ctx.asset_pointer(object, slot, 252, 0x1EB9720, operation_failure)) {
                return false;
            }
        }
        return string(ctx, object, 0x30, 0x1EBA090, operation_failure);
    }
    bool body_1ebf3b0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
            qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
            if (!ctx.subview(object, 0x10, 16, read_1, operation_failure, 0x1EBF3B0)) {
                return false;
            }
            return weapon::body_1df25e0(ctx, read_1, operation_failure);
        }, operation_failure);
    }
    bool body_1ec9c00(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
            return counted(ctx, object, 8, 0x10, 304, false, 0x1EC9C00, operation_failure, body_1f29df0);
        }, operation_failure);
    }
    bool body_1edbce0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
            if (!deferred_array(ctx,
                    object,
                    8,
                    true,
                    0x1EDBCE0,
                    [&](Context &, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                operation_output = ExtentValue{8, 1200};
                return true;
            },
                    body_1edc0f0,
                    operation_failure)) {
                return false;
            }
            for (const auto slot : {0x10, 0x18, 0x20, 0x28, 0x30}) {
                if (!ctx.asset_pointer(object, slot, 54, 0x1DCCD90, operation_failure)) {
                    return false;
                }
            }

            return true;
        }, operation_failure);
    }
    bool body_1edc0f0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        const auto rva = 0x1EDC0F0;
        if (!counted(ctx, object, 0, 0x440, 24, true, rva, operation_failure, pointer_6)) {
            return false;
        }

        if (!counted(ctx, object, 8, 0x448, 8, true, rva, operation_failure, pointer_54)) {
            return false;
        }

        if (!counted(ctx, object, 0x10, 0x448, 1, true, rva, operation_failure, {})) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x18, 106, 0x1DFD4B0, operation_failure)) {
            return false;
        }

        if (!ctx.asset_pointer(object, 0x20, 121, 0x1E1A7F0, operation_failure)) {
            return false;
        }

        for (std::size_t slot = 0x28; slot <= 0x1C0; slot += 24) {
            qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
            if (!ctx.subview(object, slot, 24, read_1, operation_failure, rva)) {
                return false;
            }
            if (!body_1e1e9b0(ctx, read_1, operation_failure)) {
                return false;
            }
        }
        for (const auto start : {0x1D8, 0x288}) {
            for (std::size_t slot = start; slot < start + 0xB0; slot += 16) {
                if (!deferred_array(ctx,
                        object,
                        slot,
                        false,
                        rva,
                        [&](Context &ctx, ExtentValue &operation_output, diagnostics::Failure &operation_failure)
                            -> bool {
                    std::uint16_t read_1;
                    if (!ctx.field<std::uint16_t>(object, slot + 0xC, read_1, operation_failure, rva)) {
                        return false;
                    }
                    operation_output = ExtentValue{read_1, 8};
                    return true;
                },
                        {},
                        operation_failure)) {
                    return false;
                }
            }
        }
        for (std::size_t slot = 0x338; slot <= 0x428; slot += 24) {
            qcodex::asset_readers::ff25::native::fastfile::zone::View read_2;
            if (!ctx.subview(object, slot, 24, read_2, operation_failure, rva)) {
                return false;
            }
            if (!body_1e1e9b0(ctx, read_2, operation_failure)) {
                return false;
            }
        }
        for (const auto slot : {0x498, 0x4A0, 0x4A8}) {
            if (!ctx.asset_pointer(object, slot, 136, 0x1DD94D0, operation_failure)) {
                return false;
            }
        }

        return true;
    }
    bool body_1edfaa0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
            return deferred_array(ctx,
                object,
                0x10,
                false,
                0x1EDFAA0,
                [&](Context &ctx, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::int32_t read_1;
                if (!ctx.field<std::int32_t>(object, 8, read_1, operation_failure, 0x1EDFAA0)) {
                    return false;
                }
                const auto count = std::int64_t(read_1) + 1;
                operation_output = ExtentValue{count, 1};
                return true;
            },
                {},
                operation_failure);
        }, operation_failure);
    }
    bool body_1f05020(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
            if (!ctx.asset_pointer(object, 8, 85, 0x1DDB5C0, operation_failure)) {
                return false;
            }

            return ctx.asset_pointer(object, 0x10, 85, 0x1DDB5C0, operation_failure);
        }, operation_failure);
    }
    bool body_1f29df0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        for (std::size_t slot = 0x98; slot <= 0xD0; slot += 8) {
            if (!ctx.asset_pointer(object, slot, 292, 0x1EBBFA0, operation_failure)) {
                return false;
            }
        }
        for (const auto [slot, kind, rva] : {
                 std::tuple{0xD8, 261, 0x1EC91C0},
                 std::tuple{0xE0, 264, 0x1EC8440},
                 std::tuple{0xE8, 235, 0x1EC0130},
                 std::tuple{0xF0, 253, 0x1E25140},
                 std::tuple{0xF8, 294, 0x1EC0800},
                 std::tuple{0x100, 307, 0x1ECBA00},
                 std::tuple{0x108, 329, 0x1E021B0},
             }) {
            if (!ctx.asset_pointer(object, slot, kind, rva, operation_failure)) {
                return false;
            }
        }

        return true;
    }
    bool pointer_110(Context &ctx, View row, diagnostics::Failure &operation_failure) {
        return ctx.asset_pointer(row, 0, 110, 0x1DC3710, operation_failure);
    }
    bool pointer_145(Context &ctx, View row, diagnostics::Failure &operation_failure) {
        return ctx.asset_pointer(row, 0, 145, 0x1DC92A0, operation_failure);
    }
    bool pointer_27(Context &ctx, View row, diagnostics::Failure &operation_failure) {
        return ctx.asset_pointer(row, 0, 27, 0x1DE6B70, operation_failure);
    }
    bool pointer_281(Context &ctx, View row, diagnostics::Failure &operation_failure) {
        return ctx.asset_pointer(row, 0, 281, 0x1F09220, operation_failure);
    }
    bool pointer_297(Context &ctx, View row, diagnostics::Failure &operation_failure) {
        return ctx.asset_pointer(row, 0, 297, 0x1E1F6D0, operation_failure);
    }
    bool pointer_54(Context &ctx, View row, diagnostics::Failure &operation_failure) {
        return ctx.asset_pointer(row, 0, 54, 0x1DCCD90, operation_failure);
    }
    bool pointer_6(Context &ctx, View row, diagnostics::Failure &operation_failure) {
        return ctx.asset_pointer(row, 0, 6, 0x1DF0A90, operation_failure);
    }
    bool row_1dfe840(Context &ctx, View row, diagnostics::Failure &operation_failure) {
        return deferred_array(ctx,
            row,
            0,
            true,
            0x1DFE840,
            [&](Context &, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
            operation_output = ExtentValue{1, 24};
            return true;
        },
            body_1eb7c20,
            operation_failure);
    }
    bool row_1dff810(Context &ctx, View row, diagnostics::Failure &operation_failure) {
        return deferred_array(ctx,
            row,
            0,
            true,
            0x1DFF810,
            [&](Context &, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
            operation_output = ExtentValue{1, 28};
            return true;
        },
            {},
            operation_failure);
    }
    bool row_1e69a80(Context &ctx, View row, diagnostics::Failure &operation_failure) {
        // Native1e69a80 admits a gated reference to a 28-byte raw structure,
        // not a typed asset of kind28. Preserve its pool registration and bytes.
        return row_1dff810(ctx, row, operation_failure);
    }
    bool row_1e17d50(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        return counted(ctx, object, 0, 8, 24, true, 0x1E17D50, operation_failure, {});
    }
    bool row_1e18030(Context &ctx, View object, View root, diagnostics::Failure &operation_failure) {
        return deferred_array(ctx,
            object,
            0,
            true,
            0x1E18030,
            [&](Context &ctx, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
            std::uint32_t read_1;
            if (!ctx.field<std::uint32_t>(root, 0x260, read_1, operation_failure, 0x1E18030)) {
                return false;
            }
            operation_output = ExtentValue{read_1, 0x70};
            return true;
        },
            {},
            operation_failure);
    }
    bool row_1e19040(Context &ctx, View object, diagnostics::Failure &operation_failure) {
        return string(ctx, object, 0, 0x1E19040, operation_failure);
    }
    bool row_1e19140(Context &ctx, View object, View root, diagnostics::Failure &operation_failure) {
        return deferred_array(ctx,
            object,
            0,
            true,
            0x1E19140,
            [&](Context &ctx, ExtentValue &operation_output, diagnostics::Failure &operation_failure) -> bool {
            std::uint32_t read_1;
            if (!ctx.field<std::uint32_t>(root, 0x264, read_1, operation_failure, 0x1E19140)) {
                return false;
            }
            operation_output = ExtentValue{read_1, 24};
            return true;
        },
            {},
            operation_failure);
    }
    bool signed_three(Context &ctx, View object, std::uint32_t rva, diagnostics::Failure &operation_failure) {
        if (!signed_raw(ctx, object, 0, 0x10, 16, rva, operation_failure)) {
            return false;
        }

        if (!signed_raw(ctx, object, 0x18, 0x2C, 8, rva, operation_failure)) {
            return false;
        }

        return signed_raw(ctx, object, 0x20, 0x30, 8, rva, operation_failure);
    }
    bool string_row_1e07a10(Context &ctx, View row, diagnostics::Failure &operation_failure) {
        return string(ctx, row, 0, 0x1E07A10, operation_failure);
    }
    bool string_row_1e0dcb0(Context &ctx, View row, diagnostics::Failure &operation_failure) {
        return string(ctx, row, 0, 0x1E0DCB0, operation_failure);
    }
    bool two_110(Context &ctx, View row, diagnostics::Failure &operation_failure) {
        if (!ctx.asset_pointer(row, 0, 110, 0x1DC3710, operation_failure)) {
            return false;
        }

        return ctx.asset_pointer(row, 8, 110, 0x1DC3710, operation_failure);
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone::auxiliary
