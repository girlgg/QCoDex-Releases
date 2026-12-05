#include "weapons.hpp"

namespace qcodex::asset_readers::ff25::native::fastfile::zone::weapon {
    namespace {
        bool attachment(Context &c, View v, std::size_t at, diagnostics::Failure &operation_failure) {
            return c.asset_pointer(v, at, 56, 0x1e40f40, operation_failure);
        }
        bool paired_strings(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!string(c, v, 0, 0x1e4f2b0, operation_failure)) {
                return false;
            }

            return string(c, v, 8, 0x1e4f2b0, operation_failure);
        }
        bool attachment_rows(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!attachment(c, v, 8, operation_failure)) {
                return false;
            }

            return attachment(c, v, 16, operation_failure);
        }
        bool raw_indices(Context &c, View v, diagnostics::Failure &operation_failure) {
            return counted(c, v, 8, 0, Width::U32, 8, false, operation_failure, 0x1e4edb0, {});
        }
        bool attachment_descriptor(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!counted(c,
                    v,
                    0,
                    8,
                    Width::U32,
                    8,
                    true,
                    operation_failure,
                    0x1e4ec70,
                    [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                return attachment(c, v, 0, operation_failure);
            })) {
                return false;
            }

            return counted(c, v, 16, 8, Width::U32, 16, true, operation_failure, 0x1e4eb50, raw_indices);
        }
        bool remap_block(Context &c, View v, diagnostics::Failure &operation_failure) {
            for (std::size_t at = 0; at < 0x4c0; at += 32) {
                if (!remap(c, v, at, operation_failure)) {
                    return false;
                }
            }
            return true;
        }
        bool scalar_arrays(Context &c, View v, diagnostics::Failure &operation_failure) {
            for (const auto at : {0x8, 0x48, 0x90, 0xd0, 0x118, 0x158, 0x1a0, 0x1e0}) {
                qcodex::asset_readers::ff25::native::fastfile::zone::View row;
                if (!c.subview(v, at, 64, row, operation_failure, 0x1f7bc10)) {
                    return false;
                }
                if (!counted(c, row, 0, 0x34, Width::U32, 4, true, operation_failure, 0x1f7bc10, {})) {
                    return false;
                }

                if (!counted(c, row, 8, 0x38, Width::U32, 4, true, operation_failure, 0x1f7bc10, {})) {
                    return false;
                }

                if (!counted(c, row, 16, 0x38, Width::U32, 4, true, operation_failure, 0x1f7bc10, {})) {
                    return false;
                }
            }

            return true;
        }
        bool typed_row_references(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!c.asset_pointer(v, 0, 86, 0x1e36960, operation_failure)) {
                return false;
            }

            return c.asset_pointer(v, 8, 136, 0x1e411b0, operation_failure);
        }
        bool typed_row(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!remap(c, v, 0x10, operation_failure)) {
                return false;
            }

            if (!remap(c, v, 0x14, operation_failure)) {
                return false;
            }

            return typed_row_references(c, v, operation_failure);
        }
    } // namespace

    bool body_compact_attachment(Context &c, View root, diagnostics::Failure &operation_failure) {
        const bool root1784 = root.size == 0x6f8;
        const bool compact_root = root1784 || root.size == 0x6f0;
        const bool inline_scalars = root.size == 0x9f8;
        // MP 读取器 0x1db5b10 的 0x6f8 根保留 0x220 字节引用块，字段尾和计数区分别移动。
        // The inline 0x220-byte block replaces an eight-byte reference. The
        // later scalar/count span is independently shorter; it is not padding.
        const auto field = [&](std::size_t at) {
            if (compact_root) {
                if (at >= 0x578) {
                    return at - (root1784 ? 0x110 : 0x100);
                }
                if (at >= 0x310) {
                    return at - 0x108;
                }
                if (at >= 0x1d8 && at <= 0x1e8) {
                    return at - 0x30;
                }
            }
            return inline_scalars && at >= 0x410 ? at + 0x218 : at;
        };
        const auto count_field = [&](std::size_t at) {
            if (compact_root) {
                return at - (root1784 ? 0xf8 : 0xfc);
            }
            return inline_scalars ? at + (at >= 0x7d7 ? 0x20b : 0x20c) : at;
        };
        const auto pointer = [&](std::size_t at,
                                 std::uint32_t kind,
                                 std::uint32_t rva,
                                 diagnostics::Failure &operation_failure) -> bool {
            return c.asset_pointer(root, field(at), kind, rva, operation_failure);
        };
        const auto remapped = [&](std::size_t at, diagnostics::Failure &operation_failure) -> bool {
            return remap(c, root, field(at), operation_failure);
        };
        const auto text = [&](std::size_t at, std::uint32_t rva, diagnostics::Failure &operation_failure) -> bool {
            return string(c, root, field(at), rva, operation_failure);
        };
        const auto elements = [&](std::size_t at,
                                  std::size_t count_at,
                                  Width width,
                                  std::size_t stride,
                                  bool gate,
                                  std::uint32_t rva,
                                  const Child &child,
                                  diagnostics::Failure &operation_failure) -> bool {
            return counted(
                c, root, field(at), count_field(count_at), width, stride, gate, operation_failure, rva, child);
        };
        if (diagnostics::Failure validation_failure;
            !c.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
            if (!string(c, root, field(0x318), 0x1f73860, operation_failure)) {
                return false;
            }

            if (!remapped(0x5ec, operation_failure)) {
                return false;
            }

            if (!remapped(0x5f0, operation_failure)) {
                return false;
            }

            if (!counted(c,
                    root,
                    0x108,
                    0x110,
                    Width::U32,
                    8,
                    true,
                    operation_failure,
                    0x1e4d570,
                    [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                return c.asset_pointer(v, 0, 158, 0x1e4d770, operation_failure);
            })) {
                return false;
            }

            if (!c.asset_pointer(root, field(0x310), 14, 0x1e29540, operation_failure)) {
                return false;
            }

            if (!c.asset_pointer(root, field(0x1d8), 323, 0x1e4f530, operation_failure)) {
                return false;
            }

            if (!c.asset_pointer(root, field(0x1e0), 27, 0x1e4f7a0, operation_failure)) {
                return false;
            }

            if (!c.asset_pointer(root, field(0x1e8), 27, 0x1e4f7a0, operation_failure)) {
                return false;
            }

            for (std::size_t i = 0; i < 3; ++i) {
                if (!elements(0x358 + i * 8, 0x787 + i, Width::U8, 4, true, 0x1f73860, remap_row, operation_failure)) {
                    return false;
                }
            }
            for (std::size_t at = 0x370; at < 0x3c0; at += 4) {
                if (!remap(c, root, field(at), operation_failure)) {
                    return false;
                }
            }
            if (!block(c, root, field(0x3c0), 20, 16, true, 0x1e4f2b0, operation_failure, paired_strings)) {
                return false;
            }

            for (std::size_t i = 0; i < 3; ++i) {
                if (!elements(0x3c8 + i * 8, 0x78c + i, Width::U8, 8, true, 0x1f73860, {}, operation_failure)) {
                    return false;
                }
            }
            for (const auto at : {0x604, 0x608, 0x60c}) {
                if (!remapped(at, operation_failure)) {
                    return false;
                }
            }
            if (!elements(0x578, 0x7e4, Width::U8, 24, true, 0x1f73860, attachment_rows, operation_failure)) {
                return false;
            }

            if (!c.asset_pointer(root, field(0x320), 8, 0x1e47990, operation_failure)) {
                return false;
            }

            if (!c.asset_pointer(root, field(0x328), 8, 0x1e47990, operation_failure)) {
                return false;
            }

            if (!elements(0x3e0,
                    0x780,
                    Width::U16,
                    8,
                    true,
                    0x1f73860,
                    [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                return c.asset_pointer(v, 0, 98, 0x1e4e510, operation_failure);
            },
                    operation_failure)) {
                return false;
            }

            if (!elements(0x3e8,
                    0x782,
                    Width::U16,
                    8,
                    true,
                    0x1f73860,
                    [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                return c.asset_pointer(v, 0, 98, 0x1e4e510, operation_failure);
            },
                    operation_failure)) {
                return false;
            }

            if (!block(c, root, field(0x4e0), 1, 24, false, 0x1e4eb50, operation_failure, attachment_descriptor)) {
                return false;
            }

            for (const auto at : {0x4e8, 0x4f0, 0x4f8, 0x500, 0x508, 0x510}) {
                if (!attachment(c, root, field(at), operation_failure)) {
                    return false;
                }
            }
            if (!c.asset_pointer(root, field(0x3f0), 124, 0x1e30d20, operation_failure)) {
                return false;
            }

            if (!c.asset_pointer(root, field(0x3f8), 124, 0x1e30d20, operation_failure)) {
                return false;
            }

            if (!block(c,
                    root,
                    field(0x400),
                    1,
                    0x4c0,
                    true,
                    0x1f73860,
                    operation_failure,
                    root1784 ? Child{} : Child{remap_block})) {
                return false;
            }

            if (inline_scalars) {
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
                if (!c.subview(root, 0x408, 0x220, read_1, operation_failure, 0x1f73860)) {
                    return false;
                }
                if (!scalar_arrays(c, read_1, operation_failure)) {
                    return false;
                }

            } else if (!block(c, root, field(0x408), 1, 0x220, true, 0x1f73860, operation_failure, scalar_arrays)) {
                return false;
            }
            if (!block(c,
                    root,
                    field(0x410),
                    38,
                    compact_root ? 0x138 : 0x130,
                    true,
                    0x1f73860,
                    operation_failure,
                    root1784 ? typed_row_references : typed_row)) {
                return false;
            }

            if (!pointer(0x418, 399, 0x1e4e2a0, operation_failure)) {
                return false;
            }

            for (const auto at : {0x420, 0x428, 0x430, 0x438}) {
                if (!text(at, 0x2590170, operation_failure)) {
                    return false;
                }
            }
            if (!pointer(0x440, 14, 0x1e29540, operation_failure)) {
                return false;
            }

            if (!pointer(0x448, 14, 0x1e29540, operation_failure)) {
                return false;
            }

            if (!elements(0x450, 0x7bf, Width::U8, 16, true, 0x1f73860, {}, operation_failure)) {
                return false;
            }

            if (!pointer(0x4d8, 110, 0x1e2b270, operation_failure)) {
                return false;
            }

            if (!pointer(0x518, 246, 0x1e4e780, operation_failure)) {
                return false;
            }

            if (!elements(0x590, 0x7d7, Width::U8, 8, true, 0x1f73860, {}, operation_failure)) {
                return false;
            }

            return elements(0x30,
                0x7e1,
                Width::U8,
                16,
                false,
                0x1e4a860,
                [inline_scalars, root1784](Context &c, View v, diagnostics::Failure &failure) {
                if (inline_scalars) {
                    return inline_scalar_attachment_union_row(c, v, failure);
                }
                return compact_attachment_union_row(c, v, root1784, failure);
            },
                operation_failure);
        }, validation_failure)) {
            operation_failure = validation_failure;
            return false;
        }

        return true;
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone::weapon
