#include <qcodex/localization/message.hpp>
// Remaining physical simple.rs readers. Counts and extents precede begin.
#include "zone.hpp"
#include <type_traits>

namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    namespace {
        bool ref_array(Context &c,
            View v,
            std::size_t slot,
            std::size_t count,
            std::size_t stride,
            bool gate,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure,
            const Child &child = {}) {
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> validation;
            return reference_array(c, v, slot, count, stride, gate, rva, child, true, validation, operation_failure);
        }
        template<class T>
        bool counted(Context &c,
            View v,
            std::size_t slot,
            std::size_t at,
            std::size_t stride,
            bool gate,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure,
            const Child &child = {}) {
            std::uint64_t read_1;
            if (!c.field<std::uint64_t>(v, slot, read_1, operation_failure, rva)) {
                return false;
            }
            if (!read_1) {
                return true;
            }

            T n;
            if (!c.field<T>(v, at, n, operation_failure, rva)) {
                return false;
            }
            if constexpr (std::is_signed_v<T>) {
                if (n < 0) {
                    operation_failure = c.failure(rva,
                        at,
                        "invalid_input",
                        qcodex::localization::message("message.particles.negative_signed_array_count"));
                    return false;
                }
            }
            return ref_array(c, v, slot, static_cast<std::size_t>(n), stride, gate, rva, operation_failure, child);
        }
        bool script_high(Context &c, View, diagnostics::Failure &operation_failure) {
            std::uint32_t read_1;
            if (!c.physical<std::uint32_t>(read_1, operation_failure, 0x24da830, 0)) {
                return false;
            }
            static_cast<void>(read_1);
            return true;
        }
        bool geometry56(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!counted<std::uint16_t>(c, v, 0, 48, 12, false, 0x1e3a520, operation_failure)) {
                return false;
            }

            if (!counted<std::uint16_t>(c, v, 8, 52, 6, false, 0x1e3a520, operation_failure)) {
                return false;
            }

            return counted<std::uint16_t>(c, v, 16, 50, 2, false, 0x1e3a520, operation_failure);
        }
        bool geometry24(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!counted<std::uint32_t>(c, v, 0, 16, 1, true, 0x1e3a2a0, operation_failure)) {
                return false;
            }

            return counted<std::uint16_t>(c, v, 8, 20, 4, true, 0x1e3a2a0, operation_failure);
        }
        bool world_event_row(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!script_high(c, v, operation_failure)) {
                return false;
            }

            return counted<std::uint16_t>(c, v, 8, 4, 12, false, 0x1f0ef60, operation_failure);
        }
        bool camera24(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!string_field(c, v, 0, 0x1f25300, operation_failure)) {
                return false;
            }

            return counted<std::int32_t>(c, v, 16, 8, 28, false, 0x1f25300, operation_failure);
        }
        bool camera40(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!string_field(c, v, 0, 0x1f249f0, operation_failure)) {
                return false;
            }

            return counted<std::int32_t>(c, v, 24, 12, 48, false, 0x1f249f0, operation_failure);
        }
        bool camera_event(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!script_high(c, v, operation_failure)) {
                return false;
            }

            return counted<std::uint8_t>(c,
                v,
                16,
                15,
                16,
                true,
                0x1f1a8b0,
                operation_failure,
                [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                std::int32_t read_2;
                if (!c.field<std::int32_t>(v, 0, read_2, operation_failure, 0x1f1a8b0)) {
                    return false;
                }
                if (read_2 == 1) {
                    qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
                    if (!c.subview(v, 8, 8, read_1, operation_failure, 0x1f1a8b0)) {
                        return false;
                    }
                    if (!script_high(c, read_1, operation_failure)) {
                        return false;
                    }
                }

                return true;
            });
        }
        bool stream_buffer64(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!read_buffer(c, v, operation_failure)) {
                return false;
            }

            std::uint16_t read_1;
            if (!c.field<std::uint16_t>(v, 28, read_1, operation_failure, 0x1ed99b0)) {
                return false;
            }
            std::uint16_t read_2;
            if (!c.field<std::uint16_t>(v, 30, read_2, operation_failure, 0x1ed99b0)) {
                return false;
            }
            const auto a = read_1, b = read_2;
            return ref_array(c, v, 16, std::size_t{a} + b, 8, false, 0x1ed99b0, operation_failure);
        }
        bool stream_buffer32(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!read_buffer(c, v, operation_failure)) {
                return false;
            }

            std::uint16_t read_1;
            if (!c.field<std::uint16_t>(v, 24, read_1, operation_failure, 0x1ed8570)) {
                return false;
            }
            std::uint16_t read_2;
            if (!c.field<std::uint16_t>(v, 26, read_2, operation_failure, 0x1ed8570)) {
                return false;
            }
            const auto a = read_1, b = read_2;
            return ref_array(c, v, 16, std::size_t{a} + b, 8, false, 0x1ed8570, operation_failure);
        }
        bool geometry96(Context &c, View v, std::uint32_t rva, diagnostics::Failure &operation_failure) {
            if (!counted<std::uint32_t>(c, v, 0, 68, 16, false, rva, operation_failure, read_buffer)) {
                return false;
            }

            if (!counted<std::uint32_t>(c,
                    v,
                    8,
                    76,
                    8,
                    false,
                    rva,
                    operation_failure,
                    [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                return c.asset_pointer(v, 0, 10, 0x1dc1420, operation_failure);
            })) {
                return false;
            }

            if (!counted<std::uint32_t>(c,
                    v,
                    16,
                    80,
                    8,
                    false,
                    rva,
                    operation_failure,
                    [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                return c.asset_pointer(v, 0, 14, 0x1dc1680, operation_failure);
            })) {
                return false;
            }

            if (!counted<std::uint32_t>(c,
                    v,
                    24,
                    84,
                    8,
                    false,
                    rva,
                    operation_failure,
                    [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                return c.asset_pointer(v, 0, 8, 0x1ddf480, operation_failure);
            })) {
                return false;
            }

            return counted<std::uint32_t>(c, v, 32, 88, 4, false, rva, operation_failure);
        }
        bool stream_tree104(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!counted<std::uint32_t>(c, v, 0, 24, 64, false, 0x1ed91e0, operation_failure, stream_buffer64)) {
                return false;
            }

            if (!counted<std::uint32_t>(c,
                    v,
                    8,
                    28,
                    8,
                    false,
                    0x1ed91e0,
                    operation_failure,
                    [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                return c.asset_pointer(v, 0, 10, 0x1dc1420, operation_failure);
            })) {
                return false;
            }

            if (!counted<std::uint32_t>(c,
                    v,
                    16,
                    32,
                    8,
                    false,
                    0x1ed91e0,
                    operation_failure,
                    [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                return c.asset_pointer(v, 0, 14, 0x1dc1680, operation_failure);
            })) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
            if (!c.subview(v, 40, 32, read_1, operation_failure, 0x1ed91e0)) {
                return false;
            }
            return stream_buffer32(c, read_1, operation_failure);
        }
        struct Layout {
            std::uint32_t kind;
            std::size_t size;
        };
        constexpr Layout layouts[] = {{30, 40}, {75, 120}, {112, 152}, {369, 312}, {381, 104}};
    } // namespace
    bool simple_inputs_supports(std::uint32_t kind) {
        return std::ranges::find(layouts, kind, &Layout::kind) != std::end(layouts);
    }
    bool read_animation_notify(Context &c, View v, diagnostics::Failure &operation_failure) {
        return camera_event(c, v, operation_failure);
    }
    bool walk_simple_inputs(Context &c, diagnostics::Failure &operation_failure) {
        const auto kind = c.kind;
        const auto it = std::ranges::find(layouts, kind, &Layout::kind);
        if (it == std::end(layouts)) {
            operation_failure = c.failure(0x1f221d0,
                0,
                "migration_pending",
                qcodex::localization::message("message.simple-inputs.simple_input_reader_has_not_been_migrated"));
            return false;
        }
        std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_1;
        if (!c.read(it->size, read_1, operation_failure)) {
            return false;
        }
        const auto [v, recurse] = read_1;
        if (!recurse) {
            return true;
        }
        return c.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
            switch (kind) {
            case 30: {
                if (!counted<std::int16_t>(c, v, 16, 36, 8, false, 0x1f0e890, operation_failure)) {
                    return false;
                }

                if (!counted<std::uint32_t>(c, v, 24, 32, 16, false, 0x1f0e890, operation_failure, world_event_row)) {
                    return false;
                }

                break;
            }
            case 75: {
                std::uint32_t n;
                if (!c.field<std::uint32_t>(v, 104, n, operation_failure, 0x1e23460)) {
                    return false;
                }
                std::uint8_t read_3;
                if (!c.field<std::uint8_t>(v, 114, read_3, operation_failure, 0x1e23460)) {
                    return false;
                }
                std::uint8_t read_4;
                if (!c.field<std::uint8_t>(v, 115, read_4, operation_failure, 0x1e23460)) {
                    return false;
                }
                const auto a = read_3;
                const auto b = read_4;
                if (!c.asset_pointer(v, 48, 10, 0x1e23460, operation_failure)) {
                    return false;
                }

                if (!ref_array(c, v, 8, n, 32, false, 0x1e23460, operation_failure)) {
                    return false;
                }

                if (!ref_array(c, v, 16, a == 1 ? n : 0, 8, false, 0x1e23460, operation_failure)) {
                    return false;
                }

                if (!ref_array(c, v, 24, b == 1 ? n : 0, 2, false, 0x1e23460, operation_failure)) {
                    return false;
                }

                if (!counted<std::uint32_t>(c, v, 32, 64, 8, false, 0x1e23460, operation_failure)) {
                    return false;
                }

                if (!counted<std::uint32_t>(c, v, 40, 100, 16, false, 0x1e23460, operation_failure)) {
                    return false;
                }

                break;
            }
            case 112: {
                if (!string_field(c, v, 8, 0x1f24e40, operation_failure)) {
                    return false;
                }

                if (!ref_array(c, v, 72, 1, 24, false, 0x1f24e40, operation_failure, camera24)) {
                    return false;
                }

                if (!counted<std::int32_t>(c, v, 80, 28, 40, false, 0x1f24e40, operation_failure, camera40)) {
                    return false;
                }

                if (!counted<std::int32_t>(c, v, 88, 32, 16, false, 0x1f24e40, operation_failure)) {
                    return false;
                }

                if (!counted<std::int32_t>(c,
                        v,
                        96,
                        40,
                        16,
                        false,
                        0x1f24e40,
                        operation_failure,
                        [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                    return string_field(c, v, 0, 0x1f24cc0, operation_failure);
                })) {
                    return false;
                }
                if (!counted<std::uint8_t>(c, v, 112, 120, 24, false, 0x1f24e40, operation_failure, camera_event)) {
                    return false;
                }

                if (!c.asset_pointer(v, 104, 106, 0x1dfd4b0, operation_failure)) {
                    return false;
                }

                break;
            }
            case 369: {
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_8;
                if (!c.subview(v, 8, 104, read_8, operation_failure, 0x1ed9090)) {
                    return false;
                }
                if (!stream_tree104(c, read_8, operation_failure)) {
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View read_9;
                if (!c.subview(v, 112, 96, read_9, operation_failure, 0x1ed9090)) {
                    return false;
                }
                if (!geometry96(c, read_9, 0x1e6c540, operation_failure)) {
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View read_10;
                if (!c.subview(v, 208, 96, read_10, operation_failure, 0x1ed9090)) {
                    return false;
                }
                if (!geometry96(c, read_10, 0x1ed9470, operation_failure)) {
                    return false;
                }

                break;
            }
            case 381: {
                if (!counted<std::uint64_t>(c, v, 40, 32, 56, false, 0x1e39f80, operation_failure, geometry56)) {
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View read_12;
                if (!c.subview(v, 48, 24, read_12, operation_failure, 0x1e39f80)) {
                    return false;
                }
                if (!geometry24(c, read_12, operation_failure)) {
                    return false;
                }

                if (!counted<std::uint64_t>(c, v, 80, 72, 56, false, 0x1e39f80, operation_failure, geometry56)) {
                    return false;
                }

                if (!counted<std::uint64_t>(c, v, 96, 88, 4, false, 0x1e39f80, operation_failure)) {
                    return false;
                }

                break;
            }
            default: {
                break;
            }
            }
            return true;
        }, operation_failure);
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone
