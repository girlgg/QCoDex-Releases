#include <qcodex/localization/message.hpp>
// Literal Mayhem physical animation inputs from the frozen IW FF25 reader.
#include "zone.hpp"
#include "field_arrays.hpp"
#include <limits>

namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    namespace {
        using Length = std::function<bool(Context &, std::size_t &, diagnostics::Failure &)>;
        bool reference(Context &c,
            View v,
            std::size_t at,
            bool gate,
            std::uint32_t rva,
            const Length &length,
            diagnostics::Failure &operation_failure,
            const Child &body = {}) {
            std::uint64_t key;
            if (!c.field<std::uint64_t>(v, at, key, operation_failure, rva)) {
                return false;
            }
            if (!key) {
                return true;
            }
            if (!c.reference_slot(v, at, rva, key, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::Reference ref;
            if (!c.begin_reference(key, 1, gate, ref, operation_failure, gate)) {
                return false;
            }
            if (gate && !ref.inline_data) {
                return true;
            }
            std::size_t size;
            if (!length(c, size, operation_failure)) {
                return false;
            }

            std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_1;
            if (!c.read(size, read_1, operation_failure)) {
                return false;
            }
            const auto [data, recurse] = read_1;
            qcodex::asset_readers::ff25::native::fastfile::zone::View target;
            if (!c.bind_reference(ref, data, target, operation_failure)) {
                return false;
            }
            if (recurse && body) {
                if (!body(c, target, operation_failure)) {
                    return false;
                }
            }
            return c.finish_reference(ref, operation_failure);
        }
        bool raw(Context &c,
            View v,
            std::size_t at,
            std::uint32_t rva,
            const Length &length,
            diagnostics::Failure &operation_failure) {
            return reference(c, v, at, true, rva, length, operation_failure);
        }
        bool product32(Context &c,
            std::uint32_t a,
            std::uint32_t b,
            std::uint32_t rva,
            std::size_t at,
            std::uint32_t &operation_output,
            diagnostics::Failure &operation_failure) {
            const auto value = std::uint64_t{a} * b;
            if (value > std::numeric_limits<std::uint32_t>::max()) {
                operation_failure = c.failure(rva,
                    at,
                    "invalid_input",
                    qcodex::localization::message("message.mayhem.mayhem_buffer_count_overflows_u32"));
                return false;
            }
            operation_output = static_cast<std::uint32_t>(value);
            return true;
        }
        bool field_product(Context &c,
            View a,
            std::size_t a_at,
            View b,
            std::size_t b_at,
            std::uint32_t rva,
            std::size_t at,
            std::size_t &operation_output,
            diagnostics::Failure &operation_failure) {
            std::uint32_t read_1;
            if (!c.field<std::uint32_t>(a, a_at, read_1, operation_failure, rva)) {
                return false;
            }
            std::uint32_t read_2;
            if (!c.field<std::uint32_t>(b, b_at, read_2, operation_failure, rva)) {
                return false;
            }
            const auto first = read_1, second = read_2;
            std::uint32_t read_3;
            if (!product32(c, first, second, rva, at, read_3, operation_failure)) {
                return false;
            }
            operation_output = read_3;
            return true;
        }
        bool curve_bytes(Context &c,
            View animation,
            std::uint32_t rva,
            std::size_t at,
            std::size_t &operation_output,
            diagnostics::Failure &operation_failure) {
            std::uint8_t curves;
            if (!c.field<std::uint8_t>(animation, 0x23, curves, operation_failure, rva)) {
                return false;
            }
            std::uint32_t bones;
            if (!c.field<std::uint32_t>(animation, 8, bones, operation_failure, rva)) {
                return false;
            }
            std::uint32_t read_1;
            if (!product32(c, curves, bones, rva, at, read_1, operation_failure)) {
                return false;
            }
            std::size_t read_2;
            if (!c.checked_size(read_1, 24, read_2, operation_failure, rva, at)) {
                return false;
            }
            operation_output = read_2;
            return true;
        }
        bool compressed_bones(Context &c, View v, View animation, diagnostics::Failure &operation_failure) {
            constexpr std::uint32_t rva = 0x1e6e8f0;
            if (!raw(c,
                    v,
                    0x10,
                    rva,
                    [&](Context &c, std::size_t &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::size_t read_1;
                if (!field_product(c, v, 8, v, 0, rva, 0x10, read_1, operation_failure)) {
                    return false;
                }
                operation_output = read_1;
                return true;
            },
                    operation_failure)) {
                return false;
            }

            if (!raw(c,
                    v,
                    0x18,
                    rva,
                    [&](Context &c, std::size_t &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::size_t read_1;
                if (!field_product(c, v, 12, v, 4, rva, 0x18, read_1, operation_failure)) {
                    return false;
                }
                operation_output = read_1;
                return true;
            },
                    operation_failure)) {
                return false;
            }

            for (const auto [at, count_at] : {std::pair{0x20, 8}, std::pair{0x28, 12}}) {
                if (!raw(c,
                        v,
                        at,
                        rva,
                        [&](Context &c, std::size_t &operation_output, diagnostics::Failure &operation_failure)
                            -> bool {
                    std::uint32_t read_1;
                    if (!c.field<std::uint32_t>(v, count_at, read_1, operation_failure, rva)) {
                        return false;
                    }
                    operation_output = read_1 / 3 * 2;
                    return true;
                },
                        operation_failure)) {
                    return false;
                }
            }
            for (const auto at : {0x30, 0x38}) {
                if (!raw(c,
                        v,
                        at,
                        rva,
                        [&](Context &c, std::size_t &operation_output, diagnostics::Failure &operation_failure)
                            -> bool {
                    std::uint32_t read_1;
                    if (!c.field<std::uint32_t>(animation, 8, read_1, operation_failure, rva)) {
                        return false;
                    }
                    std::size_t read_2;
                    if (!c.checked_size(read_1, 2, read_2, operation_failure, rva, at)) {
                        return false;
                    }
                    operation_output = read_2;
                    return true;
                },
                        operation_failure)) {
                    return false;
                }
            }
            return raw(c,
                v,
                0x40,
                rva,
                [&](Context &c, std::size_t &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::size_t read_1;
                if (!curve_bytes(c, animation, rva, 0x40, read_1, operation_failure)) {
                    return false;
                }
                operation_output = read_1;
                return true;
            },
                operation_failure);
        }
        bool uncompressed_bones(Context &c, View v, View animation, diagnostics::Failure &operation_failure) {
            constexpr std::uint32_t rva = 0x1e6eda0;
            if (!raw(c,
                    v,
                    8,
                    rva,
                    [&](Context &c, std::size_t &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::size_t read_1;
                if (!field_product(c, animation, 12, v, 0, rva, 8, read_1, operation_failure)) {
                    return false;
                }
                operation_output = read_1;
                return true;
            },
                    operation_failure)) {
                return false;
            }

            if (!raw(c,
                    v,
                    0x10,
                    rva,
                    [&](Context &c, std::size_t &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::size_t read_1;
                if (!field_product(c, animation, 12, v, 4, rva, 0x10, read_1, operation_failure)) {
                    return false;
                }
                operation_output = read_1;
                return true;
            },
                    operation_failure)) {
                return false;
            }

            return raw(c,
                v,
                0x18,
                rva,
                [&](Context &c, std::size_t &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::size_t read_1;
                if (!curve_bytes(c, animation, rva, 0x18, read_1, operation_failure)) {
                    return false;
                }
                operation_output = read_1;
                return true;
            },
                operation_failure);
        }
        bool compressed_channels(Context &c, View v, diagnostics::Failure &operation_failure) {
            constexpr std::uint32_t rva = 0x1e6f5e0;
            if (!raw(c,
                    v,
                    0,
                    rva,
                    [&](Context &c, std::size_t &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::size_t read_1;
                if (!field_product(c, v, 0x18, v, 0x20, rva, 0, read_1, operation_failure)) {
                    return false;
                }
                operation_output = read_1;
                return true;
            },
                    operation_failure)) {
                return false;
            }

            if (!raw(c,
                    v,
                    8,
                    rva,
                    [&](Context &c, std::size_t &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint32_t read_1;
                if (!c.field<std::uint32_t>(v, 0x1c, read_1, operation_failure, rva)) {
                    return false;
                }
                std::size_t read_2;
                if (!c.checked_size(read_1, 2, read_2, operation_failure, rva, 8)) {
                    return false;
                }
                operation_output = read_2;
                return true;
            },
                    operation_failure)) {
                return false;
            }

            return raw(c,
                v,
                0x10,
                rva,
                [&](Context &c, std::size_t &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint32_t read_1;
                if (!c.field<std::uint32_t>(v, 0x18, read_1, operation_failure, rva)) {
                    return false;
                }
                operation_output = read_1 / 3 * 2;
                return true;
            },
                operation_failure);
        }
        bool uncompressed_channels(Context &c, View v, View animation, diagnostics::Failure &operation_failure) {
            constexpr std::uint32_t rva = 0x1e6f7e0;
            return raw(c,
                v,
                0,
                rva,
                [&](Context &c, std::size_t &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint32_t read_1;
                if (!c.field<std::uint32_t>(v, 8, read_1, operation_failure, rva)) {
                    return false;
                }
                std::uint32_t read_2;
                if (!c.field<std::uint32_t>(v, 12, read_2, operation_failure, rva)) {
                    return false;
                }
                std::uint32_t read_3;
                if (!c.field<std::uint32_t>(animation, 12, read_3, operation_failure, rva)) {
                    return false;
                }
                const auto a = read_1, b = read_2, frames = read_3;
                std::uint32_t read_4;
                if (!product32(c, a, b, rva, 0, read_4, operation_failure)) {
                    return false;
                }
                std::uint32_t read_5;
                if (!product32(c, read_4, frames, rva, 0, read_5, operation_failure)) {
                    return false;
                }
                operation_output = read_5;
                return true;
            },
                operation_failure);
        }
        bool animation(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint8_t read_1;
            if (!c.field<std::uint8_t>(v, 0x21, read_1, operation_failure, 0x1e6f180)) {
                return false;
            }
            const auto compressed = read_1 == 1;
            if (!reference(c,
                    v,
                    0,
                    true,
                    0x1e6f180,
                    [&](Context &, std::size_t &operation_output, diagnostics::Failure &operation_failure) -> bool {
                operation_output = compressed ? 72 : 32;
                return true;
            },
                    operation_failure,
                    [&](Context &c, View data, diagnostics::Failure &operation_failure) -> bool {
                if (compressed) {
                    return compressed_bones(c, data, v, operation_failure);
                }
                return uncompressed_bones(c, data, v, operation_failure);
            })) {
                return false;
            }

            if (!reference(c,
                    v,
                    0x28,
                    false,
                    0x1e6f020,
                    [&](Context &c, std::size_t &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint32_t read_1;
                if (!c.field<std::uint32_t>(v, 0x18, read_1, operation_failure, 0x1e6f020)) {
                    return false;
                }
                std::size_t read_2;
                if (!c.checked_size(read_1, 24, read_2, operation_failure, 0x1e6f020, 0x28)) {
                    return false;
                }
                operation_output = read_2;
                return true;
            },
                    operation_failure,
                    [&](Context &c, View notifies, diagnostics::Failure &operation_failure) -> bool {
                std::uint32_t count;
                if (!c.field<std::uint32_t>(v, 0x18, count, operation_failure, 0x1e6f020)) {
                    return false;
                }
                for (std::size_t i = 0; i < count; ++i) {
                    if (!c.check(operation_failure)) {
                        return false;
                    }

                    qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
                    if (!c.subview(notifies, i * 24, 24, read_1, operation_failure, 0x1e6f020)) {
                        return false;
                    }
                    if (!read_animation_notify(c, read_1, operation_failure)) {
                        return false;
                    }
                }

                return true;
            })) {
                return false;
            }

            return reference(c,
                v,
                0x30,
                true,
                0x1e6f310,
                [&](Context &, std::size_t &operation_output, diagnostics::Failure &operation_failure) -> bool {
                operation_output = compressed ? 40 : 24;
                return true;
            },
                operation_failure,
                [&](Context &c, View data, diagnostics::Failure &operation_failure) -> bool {
                if (compressed) {
                    return compressed_channels(c, data, operation_failure);
                }
                return uncompressed_channels(c, data, v, operation_failure);
            });
        }
        /// @brief 读取 MP 01D20066–01D2023E 的三组 Mayhem 尾表及其原生数据缓冲。
        bool read_current_tables(Context &c, View root, diagnostics::Failure &failure) {
            using field_arrays::Count;
            using field_arrays::field_array;
            constexpr auto root_rva = 0x1d1fe00;
            return field_array(c, root, 0x58, Count::U32(0x50), 40, false, root_rva, failure,
                       [](Context &c, View row, diagnostics::Failure &failure) {
                constexpr auto row_rva = 0x1d208b0;
                return field_array(c, row, 0x10, Count::U16(0x0c), 24, true, row_rva, failure) &&
                    c.with_stream(3, [&](Context &buffer, diagnostics::Failure &issue) {
                    return field_array(buffer, row, 0x18, Count::U32(8), 1, true, row_rva, issue);
                }, failure);
            }) &&
                field_array(c, root, 0x68, Count::U32(0x60), 56, false, root_rva, failure,
                    [](Context &c, View row, diagnostics::Failure &failure) {
                return c.with_stream(3, [&](Context &buffer, diagnostics::Failure &issue) {
                    return field_array(buffer, row, 0x28, Count::U32(0x24), 1, true, 0x1d206d0, issue);
                }, failure);
            }) &&
                field_array(c, root, 0x78, Count::U32(0x70), 32, false, root_rva, failure,
                    [](Context &c, View row, diagnostics::Failure &failure) {
                return c.with_stream(3, [&](Context &buffer, diagnostics::Failure &issue) {
                    return field_array(buffer, row, 0x10, Count::U32(0x0c), 1, true, 0x1d20c40, issue);
                }, failure);
            });
        }
    } // namespace
    bool walk_mayhem(Context &c, diagnostics::Failure &operation_failure) {
        const bool current_mp = c.alternative(WireLayout::mayhem_root128);
        std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_1;
        if (!c.read(current_mp ? 128 : 80, read_1, operation_failure)) {
            return false;
        }
        const auto [v, recurse] = read_1;
        if (!recurse) {
            return true;
        }
        constexpr std::uint32_t rva = 0x1e6fd50;
        if (diagnostics::Failure validation_failure;
            !c.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
            if (!c.asset_pointer(v, 8, 8, 0x1ddf480, operation_failure)) {
                return false;
            }

            if (!c.asset_pointer(v, 0x10, 8, 0x1ddf480, operation_failure)) {
                return false;
            }

            if (!reference(c,
                    v,
                    0x20,
                    true,
                    rva,
                    [&](Context &c, std::size_t &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint32_t read_1;
                if (!c.field<std::uint32_t>(v, 0x18, read_1, operation_failure, rva)) {
                    return false;
                }
                std::size_t read_2;
                if (!c.checked_size(read_1, 8, read_2, operation_failure, rva, 0x20)) {
                    return false;
                }
                operation_output = read_2;
                return true;
            },
                    operation_failure,
                    [&](Context &c, View models, diagnostics::Failure &operation_failure) -> bool {
                std::uint32_t count;
                if (!c.field<std::uint32_t>(v, 0x18, count, operation_failure, rva)) {
                    return false;
                }
                for (std::size_t i = 0; i < count; ++i) {
                    if (!c.check(operation_failure)) {
                        return false;
                    }
                    if (!c.asset_pointer(models, i * 8, 8, 0x1ddf480, operation_failure)) {
                        return false;
                    }
                }

                return true;
            })) {
                return false;
            }

            if (!reference(c,
                    v,
                    0x30,
                    true,
                    rva,
                    [&](Context &c, std::size_t &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint32_t read_1;
                if (!c.field<std::uint32_t>(v, 0x28, read_1, operation_failure, rva)) {
                    return false;
                }
                std::size_t read_2;
                if (!c.checked_size(read_1, 56, read_2, operation_failure, rva, 0x30)) {
                    return false;
                }
                operation_output = read_2;
                return true;
            },
                    operation_failure,
                    [&](Context &c, View animations, diagnostics::Failure &operation_failure) -> bool {
                std::uint32_t count;
                if (!c.field<std::uint32_t>(v, 0x28, count, operation_failure, rva)) {
                    return false;
                }
                for (std::size_t i = 0; i < count; ++i) {
                    if (!c.check(operation_failure)) {
                        return false;
                    }

                    qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
                    if (!c.subview(animations, i * 56, 56, read_1, operation_failure, rva)) {
                        return false;
                    }
                    if (!animation(c, read_1, operation_failure)) {
                        return false;
                    }
                }

                return true;
            })) {
                return false;
            }

            if (!raw(c,
                v,
                0x40,
                rva,
                [&](Context &c, std::size_t &operation_output, diagnostics::Failure &operation_failure) -> bool {
                std::uint32_t read_1;
                if (!c.field<std::uint32_t>(v, 0x38, read_1, operation_failure, rva)) {
                    return false;
                }
                std::size_t read_2;
                if (!c.checked_size(read_1, 8, read_2, operation_failure, rva, 0x40)) {
                    return false;
                }
                operation_output = read_2;
                return true;
            },
                operation_failure)) {
                return false;
            }
            return !current_mp || read_current_tables(c, v, operation_failure);
        }, validation_failure)) {
            operation_failure = validation_failure;
            return false;
        }

        return true;
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone
