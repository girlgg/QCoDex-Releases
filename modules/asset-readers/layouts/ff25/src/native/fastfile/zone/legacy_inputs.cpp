#include <qcodex/localization/message.hpp>
// Literal remaining legacy.rs inputs and their VM330 prerequisite.
#include "vm_arrays.hpp"
namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    namespace {
        bool legacy_array(Context &c,
            View v,
            std::size_t at,
            std::size_t n,
            std::size_t stride,
            bool gate,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure,
            const Child &child = {}) {
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> validation;
            return reference_array(c, v, at, n, stride, gate, rva, child, true, validation, operation_failure);
        }
        bool eager_signed(Context &c,
            View v,
            std::size_t at,
            std::size_t count_at,
            std::size_t stride,
            bool gate,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure,
            const Child &child = {}) {
            std::int32_t n;
            if (!c.field<std::int32_t>(v, count_at, n, operation_failure, rva)) {
                return false;
            }
            if (n < 0) {
                operation_failure = c.failure(rva,
                    count_at,
                    "invalid_input",
                    qcodex::localization::message("message.legacy-inputs.negative_serialized_array_count"));
                return false;
            }
            return legacy_array(c, v, at, static_cast<std::size_t>(n), stride, gate, rva, operation_failure, child);
        }
        bool eager_unsigned(Context &c,
            View v,
            std::size_t at,
            std::size_t count_at,
            std::size_t stride,
            bool gate,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure,
            const Child &child = {}) {
            std::uint32_t n;
            if (!c.field<std::uint32_t>(v, count_at, n, operation_failure, rva)) {
                return false;
            }
            return legacy_array(c, v, at, n, stride, gate, rva, operation_failure, child);
        }
        bool legacy_script(Context &c, View v, std::size_t at, diagnostics::Failure &operation_failure) {
            std::uint32_t read_1;
            if (!c.field<std::uint32_t>(v, at, read_1, operation_failure, 0x24da830)) {
                return false;
            }
            static_cast<void>(read_1);
            std::uint32_t read_2;
            if (!c.physical<std::uint32_t>(read_2, operation_failure, 0x24da830, at)) {
                return false;
            }
            static_cast<void>(read_2);
            return true;
        }
        bool asset_pointer(Context &c,
            View v,
            std::size_t at,
            std::uint32_t kind,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure) {
            return c.asset_pointer(v, at, kind, rva, operation_failure);
        }
        bool remap96(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!legacy_script(c, v, 0x50, operation_failure)) {
                return false;
            }

            return legacy_script(c, v, 0x54, operation_failure);
        }
        bool body_1dd2a90(Context &ctx, View header, diagnostics::Failure &operation_failure);
        bool body_1dd32e0(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool body_1dd3560(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool body_1dd37e0(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool body_1e17120(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool body_1e17350(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool body_1ed78e0(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool body_1f03db0(Context &ctx, View header, diagnostics::Failure &operation_failure);
        bool entries_1e17630(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool pointer_pair(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool script_item(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool body_1dd2a90(Context &ctx, View header, diagnostics::Failure &operation_failure) {
            return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                if (!eager_signed(ctx, header, 8, 0x70, 104, false, 0x1DD2A90, operation_failure, body_1dd37e0)) {
                    return false;
                }

                if (!legacy_array(ctx, header, 0x10, 1, 24, false, 0x1DD2A90, operation_failure, body_1dd32e0)) {
                    return false;
                }

                if (!eager_signed(ctx, header, 0x18, 0x74, 40, false, 0x1DD2A90, operation_failure, body_1ed78e0)) {
                    return false;
                }

                if (!eager_signed(ctx, header, 0x20, 0x78, 4, false, 0x1DD2A90, operation_failure, {})) {
                    return false;
                }
                if (!eager_signed(ctx, header, 0x28, 0x7C, 4, false, 0x1DD2A90, operation_failure, {})) {
                    return false;
                }
                if (!eager_signed(ctx, header, 0x30, 0x80, 4, false, 0x1DD2A90, operation_failure, {})) {
                    return false;
                }
                if (!eager_unsigned(ctx, header, 0x38, 0x84, 96, false, 0x1DD2A90, operation_failure, remap96)) {
                    return false;
                }

                if (!eager_unsigned(ctx, header, 0x40, 0x88, 32, false, 0x1DD2A90, operation_failure, body_1dd3560)) {
                    return false;
                }

                if (!eager_unsigned(ctx, header, 0x48, 0x8C, 200, false, 0x1DD2A90, operation_failure, body_1e17120)) {
                    return false;
                }

                if (!eager_unsigned(ctx, header, 0x50, 0x90, 200, false, 0x1DD2A90, operation_failure, body_1e17120)) {
                    return false;
                }

                if (!eager_unsigned(ctx, header, 0x58, 0x94, 112, false, 0x1DD2A90, operation_failure, body_1e17350)) {
                    return false;
                }

                if (!eager_signed(ctx, header, 0x60, 0x98, 12, false, 0x1DD2A90, operation_failure, {})) {
                    return false;
                }
                return eager_signed(ctx, header, 0x68, 0x9C, 16, false, 0x1DD2A90, operation_failure, {});
            }, operation_failure);
        }
        bool body_1dd32e0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            if (!eager_signed(ctx, object, 0, 0x10, 1, true, 0x1DD32E0, operation_failure, {})) {
                return false;
            }

            std::uint16_t count;
            if (!ctx.field<std::uint16_t>(object, 0x14, count, operation_failure, 0x1DD32E0)) {
                return false;
            }
            return legacy_array(ctx, object, 8, count, 4, true, 0x1DD32E0, operation_failure, {});
        }
        bool body_1dd3560(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            return eager_signed(ctx, object, 8, 0x10, 8, false, 0x1DD3560, operation_failure, {});
        }
        bool body_1dd37e0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            if (!legacy_script(ctx, object, 0x48, operation_failure)) {
                return false;
            }

            if (!legacy_script(ctx, object, 0x4C, operation_failure)) {
                return false;
            }

            for (std::size_t i = 0; i < 5; ++i) {
                if (!eager_signed(
                        ctx, object, i * 8, 0x50 + i * 4, 4, false, 0x1DD37E0, operation_failure, script_item)) {
                    return false;
                }
            }
            return asset_pointer(ctx, object, 0x28, 151, 0x1DD0F60, operation_failure);
        }
        bool body_1e17120(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            if (!eager_signed(ctx, object, 0, 0x2C, 8, false, 0x1E17120, operation_failure, {})) {
                return false;
            }

            if (!eager_signed(ctx, object, 8, 0x30, 4, false, 0x1E17120, operation_failure, {})) {
                return false;
            }

            for (const auto at : {
                     0x34,
                     0x38,
                     0x50,
                     0x54,
                     0x58,
                     0x8C,
                     0x90,
                     0x94,
                     0x98,
                     0x9C,
                     0xA0,
                     0xA4,
                     0xA8,
                     0xB0,
                 }) {
                if (!legacy_script(ctx, object, at, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        bool body_1e17350(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            if (!eager_signed(ctx, object, 8, 0x28, 24, false, 0x1E17350, operation_failure, entries_1e17630)) {
                return false;
            }

            if (!eager_unsigned(ctx, object, 0x10, 0x40, 4, true, 0x1E17350, operation_failure, {})) {
                return false;
            }

            if (!legacy_script(ctx, object, 0x48, operation_failure)) {
                return false;
            }

            if (!legacy_script(ctx, object, 0x4C, operation_failure)) {
                return false;
            }

            if (!legacy_script(ctx, object, 0x50, operation_failure)) {
                return false;
            }

            if (!eager_unsigned(ctx, object, 0x18, 0x54, 4, true, 0x1E17350, operation_failure, {})) {
                return false;
            }

            if (!eager_signed(ctx, object, 0x20, 0x58, 4, true, 0x1E17350, operation_failure, {})) {
                return false;
            }

            return eager_signed(ctx, object, 0x68, 0x44, 8, false, 0x1E17350, operation_failure, {});
        }
        bool body_1ed78e0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            if (!eager_signed(ctx, object, 0, 0x10, 24, false, 0x1ED78E0, operation_failure, entries_1e17630)) {
                return false;
            }

            return eager_signed(ctx, object, 8, 0x14, 4, false, 0x1ED78E0, operation_failure, script_item);
        }
        bool body_1f03db0(Context &ctx, View header, diagnostics::Failure &operation_failure) {
            return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                if (!eager_unsigned(ctx, header, 8, 0x18, 16, false, 0x1F03DB0, operation_failure, pointer_pair)) {
                    return false;
                }

                return eager_unsigned(ctx, header, 0x10, 0x18, 8, false, 0x1F03DB0, operation_failure, {});
            }, operation_failure);
        }
        bool entries_1e17630(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            return eager_signed(ctx, object, 0, 8, 16, false, 0x1E17630, operation_failure, {});
        }
        bool pointer_pair(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            if (!asset_pointer(ctx, object, 0, 330, 0x1F040C0, operation_failure)) {
                return false;
            }

            return asset_pointer(ctx, object, 8, 330, 0x1F040C0, operation_failure);
        }
        bool script_item(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            return legacy_script(ctx, object, 0, operation_failure);
        }
        bool vm_array(Context &c,
            View v,
            std::size_t at,
            std::size_t n,
            std::size_t stride,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure,
            const Child &child = {}) {
            return vm::ref_array(c, v, at, n, stride, false, rva, operation_failure, child);
        }
        bool resource40(Context &c, View v, diagnostics::Failure &operation_failure) {
            return c.asset_pointer(v, 0x10, 252, 0x1eb9720, operation_failure);
        }
        bool resource_table(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint32_t n;
            if (![&](std::uint32_t &operation_output, diagnostics::Failure &operation_failure) -> bool {
                if (c.alternative(WireLayout::vm_composite)) {
                    std::uint32_t value;
                    if (!c.field<std::uint32_t>(v, 8, value, operation_failure, 0x1f7e1b0)) {
                        return false;
                    }
                    operation_output = value;
                    return true;
                }
                std::uint8_t value;
                if (!c.field<std::uint8_t>(v, 8, value, operation_failure, 0x1f04940)) {
                    return false;
                }
                operation_output = value;
                return true;
            }(n, operation_failure)) {
                return false;
            }

            return vm_array(c, v, 0, n, 40, 0x1f04940, operation_failure, resource40);
        }
        bool composite330(Context &c, View v, diagnostics::Failure &operation_failure) {
            return c.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                const bool expanded = v.size == 304;
                bool shifted_counts = false;
                if (expanded) {
                    bool distinguishable_counts = false;
                    for (const auto [owner_at, count_at] :
                        {std::pair{0x88, 0x114}, {0x90, 0x118}, {0x98, 0x11c}, {0xa0, 0x11c}}) {
                        std::uint64_t owner;
                        std::uint32_t old_count, current_count;
                        if (!c.field(v, owner_at, owner, operation_failure, 0x1d90f70) ||
                            !c.field(v, count_at, old_count, operation_failure, 0x1d90f70) ||
                            !c.field(v, count_at + 4, current_count, operation_failure, 0x1d90f70)) {
                            return false;
                        }
                        distinguishable_counts |= owner != 0 && old_count != current_count;
                    }
                    shifted_counts = distinguishable_counts && c.alternative(WireLayout::vm_composite_counts118);
                }
                if (!c.asset_pointer(v, 8, 27, 0x1de6b70, operation_failure)) {
                    return false;
                }

                std::uint32_t read_1;
                if (![&](std::uint32_t &operation_output, diagnostics::Failure &operation_failure) -> bool {
                    if (expanded) {
                        std::uint32_t value;
                        if (!c.field<std::uint32_t>(
                                v, shifted_counts ? 0x118 : 0x114, value, operation_failure, 0x1f7db80)) {
                            return false;
                        }
                        operation_output = value;
                        return true;
                    }
                    std::uint8_t value;
                    if (!c.field<std::uint8_t>(v, 0x117, value, operation_failure, 0x1f04320)) {
                        return false;
                    }
                    operation_output = value;
                    return true;
                }(read_1, operation_failure)) {
                    return false;
                }

                std::uint32_t read_2;
                if (![&](std::uint32_t &operation_output, diagnostics::Failure &operation_failure) -> bool {
                    if (expanded) {
                        std::uint32_t value;
                        if (!c.field<std::uint32_t>(
                                v, shifted_counts ? 0x11c : 0x118, value, operation_failure, 0x1f7db80)) {
                            return false;
                        }
                        operation_output = value;
                        return true;
                    }
                    std::uint8_t value;
                    if (!c.field<std::uint8_t>(v, 0x118, value, operation_failure, 0x1f04320)) {
                        return false;
                    }
                    operation_output = value;
                    return true;
                }(read_2, operation_failure)) {
                    return false;
                }

                std::uint32_t read_3;
                if (![&](std::uint32_t &operation_output, diagnostics::Failure &operation_failure) -> bool {
                    if (expanded) {
                        std::uint32_t value;
                        if (!c.field<std::uint32_t>(
                                v, shifted_counts ? 0x120 : 0x11c, value, operation_failure, 0x1f7db80)) {
                            return false;
                        }
                        operation_output = value;
                        return true;
                    }
                    std::uint8_t value;
                    if (!c.field<std::uint8_t>(v, 0x119, value, operation_failure, 0x1f04320)) {
                        return false;
                    }
                    operation_output = value;
                    return true;
                }(read_3, operation_failure)) {
                    return false;
                }

                const auto a = read_1, b = read_2, d = read_3;
                if (!vm_array(c, v, 0x88, a, 40, 0x1f04320, operation_failure, resource40)) {
                    return false;
                }

                if (!vm_array(c, v, 0x90, b, 40, 0x1f04320, operation_failure, resource40)) {
                    return false;
                }

                if (!vm_array(c, v, 0x98, d, 16, 0x1f04320, operation_failure, resource_table)) {
                    return false;
                }

                if (!vm_array(c, v, 0xa0, d, 8, 0x1f04320, operation_failure)) {
                    return false;
                }

                for (std::size_t at = 0xa8; at <= 0xd0; at += 8) {
                    if (!c.asset_pointer(v, at, 252, 0x1eb9720, operation_failure)) {
                        return false;
                    }
                }

                return true;
            }, operation_failure);
        }
    } // namespace
    bool legacy_inputs_supports(std::uint32_t kind) {
        return kind == 148 || kind == 329 || kind == 330;
    }
    bool walk_legacy_inputs(Context &c, diagnostics::Failure &operation_failure) {
        std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_1;
        if (!c.read(c.kind == 148                             ? 160
                    : c.kind == 329                           ? 40
                    : c.alternative(WireLayout::vm_composite) ? 304
                                                              : 288,
                read_1,
                operation_failure)) {
            return false;
        }
        const auto [v, recurse] = read_1;
        if (!recurse) {
            return true;
        }
        if (c.kind == 148) {
            return body_1dd2a90(c, v, operation_failure);
        }
        if (c.kind == 329) {
            return body_1f03db0(c, v, operation_failure);
        }
        return composite330(c, v, operation_failure);
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone
