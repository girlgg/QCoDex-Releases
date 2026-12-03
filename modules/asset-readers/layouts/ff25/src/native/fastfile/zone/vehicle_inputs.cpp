#include <qcodex/localization/message.hpp>
// Literal vehicle load chain; no runtime behavior or inferred field strides.
#include "zone.hpp"
#include "weapons.hpp"
#include "tables.hpp"
#include <initializer_list>
#include <utility>
namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    namespace {
        struct TypedField {
            std::size_t at;
            std::uint32_t kind, rva;
        };
        bool typed_fields(
            Context &c, View v, std::initializer_list<TypedField> fields, diagnostics::Failure &operation_failure) {
            for (const auto &f : fields) {
                if (!c.asset_pointer(v, f.at, f.kind, f.rva, operation_failure)) {
                    return false;
                }
            }
            return true;
        }
        bool vehicle_array(Context &c,
            View v,
            std::size_t at,
            std::size_t count,
            std::size_t stride,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure,
            const Child &child = {}) {
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> validation;
            return reference_array(c, v, at, count, stride, false, rva, child, false, validation, operation_failure);
        }
        bool u32_array(Context &c,
            View v,
            std::size_t at,
            std::size_t count_at,
            std::size_t stride,
            bool gate,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure,
            const Child &child = {}) {
            std::uint64_t read_1;
            if (!c.field<std::uint64_t>(v, at, read_1, operation_failure, rva)) {
                return false;
            }
            if (!read_1) {
                return true;
            }

            std::uint32_t count;
            if (!c.field<std::uint32_t>(v, count_at, count, operation_failure, rva)) {
                return false;
            }
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> validation;
            return reference_array(c, v, at, count, stride, gate, rva, child, false, validation, operation_failure);
        }
        bool string(Context &c, View v, std::size_t at, std::uint32_t rva, diagnostics::Failure &operation_failure) {
            return string_field(c, v, at, rva, operation_failure);
        }
        bool script(Context &c, View v, std::size_t at, diagnostics::Failure &operation_failure, std::uint32_t rva) {
            std::uint32_t read_1;
            if (!c.field<std::uint32_t>(v, at, read_1, operation_failure, rva)) {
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
        bool vehicle_tag(
            Context &c, View v, std::uint32_t rva, diagnostics::Failure &operation_failure, std::size_t shift = 0) {
            std::uint8_t read_1;
            if (!c.field<std::uint8_t>(v, 0xa40 + shift, read_1, operation_failure, rva)) {
                return false;
            }
            switch (read_1) {
            case 1: {
                if (!c.asset_pointer(v, 0xa48 + shift, 8, 0x1ddf480, operation_failure)) {
                    return false;
                }

                break;
            }
            case 2: {
                if (!c.asset_pointer(v, 0xa48 + shift, 114, 0x1ea3f90, operation_failure)) {
                    return false;
                }

                break;
            }
            default: {
                break;
            }
            }

            return true;
        }
        bool asset_27(Context &ctx, View row, diagnostics::Failure &operation_failure);
        bool body_69(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool vehicle_1eea430(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool vehicle_1eeacf0(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool vehicle_1eeaf80(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool vehicle_1eeb080(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool vehicle_1eeb1e0(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool vehicle_1eeb7b0(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool vehicle_1eeb930(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool vehicle_1eebad0(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool vehicle_1eebd60(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool vehicle_1eec330(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool vehicle_1eec6b0(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool vehicle_1eecc10(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool vehicle_1ef1300(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool vehicle_1ef2400(Context &ctx, View object, diagnostics::Failure &operation_failure);
        bool vehicle_40(Context &ctx, View row, diagnostics::Failure &operation_failure);
        bool asset_27(Context &ctx, View row, diagnostics::Failure &operation_failure) {
            return ctx.asset_pointer(row, 0, 27, 0x1DE6B70, operation_failure);
        }
        bool body_69(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            return ctx.with_stream(15, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
                const bool expanded = object.size != 13488, compact = object.size == 13656;
                const bool root13712 = object.size == 13712;
                const auto rva = expanded ? 0x1f62620u : 0x1EEA930u;
                const std::size_t physics_shift = expanded && !compact ? 16 : 0,
                                  handling_shift = compact ? 8
                    : expanded                             ? 24
                                                           : 0;
                const std::size_t tail_extension = root13712 ? 32 : 0;
                const std::size_t camera_shift = compact ? 128
                    : expanded                           ? 144 + tail_extension
                                                         : 0,
                                  mount_shift = compact ? 128
                    : expanded                          ? 152 + tail_extension
                                                        : 0,
                                  audio_shift = compact ? 144
                    : expanded                          ? 168 + tail_extension
                                                        : 0;
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
                if (!ctx.subview(object, 8, 24, read_1, operation_failure, rva)) {
                    return false;
                }
                ctx.observe_embedded(object, read_1, "text_descriptor");
                if (!vehicle_1eeacf0(ctx, read_1, operation_failure)) {
                    return false;
                }

                if (!script(ctx, object, 0x30, operation_failure, rva)) {
                    return false;
                }

                if (!ctx.asset_pointer(object, 0x40, 236, 0x1EBA900, operation_failure)) {
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View read_2;
                if (!ctx.subview(object, 0x78, 232, read_2, operation_failure, rva)) {
                    return false;
                }
                if (!vehicle_1eeaf80(ctx, read_2, operation_failure)) {
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View read_3;
                if (!ctx.subview(object, 0x160, 224, read_3, operation_failure, rva)) {
                    return false;
                }
                if (!vehicle_1eeb080(ctx, read_3, operation_failure)) {
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View read_4;
                if (!ctx.subview(object, 0x240, expanded && !compact ? 2064 : 2048, read_4, operation_failure, rva)) {
                    return false;
                }
                if (!vehicle_1eeb1e0(ctx, read_4, operation_failure)) {
                    return false;
                }

                if (!vehicle_tag(ctx, object, rva, operation_failure, physics_shift)) {
                    return false;
                }

                if (!typed_fields(ctx,
                        object,
                        {TypedField{0xA50 + physics_shift, 250, 0x1EE94A0},
                            TypedField{0xA58 + physics_shift, 2, 0x1E214D0},
                            TypedField{0xA60 + physics_shift, 159, 0x1E75790}},
                        operation_failure)) {
                    return false;
                }
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_5;
                if (!ctx.subview(object, 0xA68 + physics_shift, 32, read_5, operation_failure, rva)) {
                    return false;
                }
                if (!vehicle_1eeb7b0(ctx, read_5, operation_failure)) {
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View read_6;
                if (!ctx.subview(object, 0xA88 + physics_shift, 1344, read_6, operation_failure, rva)) {
                    return false;
                }
                if (!vehicle_1eeb930(ctx, read_6, operation_failure)) {
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View read_7;
                if (!ctx.subview(object,
                        0xFF0 + handling_shift,
                        expanded ? 3616 + tail_extension : 3496,
                        read_7,
                        operation_failure,
                        rva)) {
                    return false;
                }
                ctx.observe_embedded(object, read_7, "handling_descriptor");
                if (!vehicle_1eebad0(ctx, read_7, operation_failure)) {
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View read_8;
                if (!ctx.subview(object, 0x1D98 + camera_shift, 16, read_8, operation_failure, rva)) {
                    return false;
                }
                if (!weapon::body_1df25e0(ctx, read_8, operation_failure)) {
                    return false;
                }

                for (const auto slot : {0x1DA8, 0x1DB0, 0x1DB8}) {
                    if (!ctx.asset_pointer(object, slot + camera_shift, 83, 0x1DF9040, operation_failure)) {
                        return false;
                    }
                }
                for (const auto slot : {0x1EA8, 0x1F80, 0x2058, 0x2130}) {
                    qcodex::asset_readers::ff25::native::fastfile::zone::View read_9;
                    if (!ctx.subview(object, slot + mount_shift, 216, read_9, operation_failure, rva)) {
                        return false;
                    }
                    if (!vehicle_1ef2400(ctx, read_9, operation_failure)) {
                        return false;
                    }
                }
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_10;
                if (!ctx.subview(object, 0x2218 + mount_shift, 1216, read_10, operation_failure, rva)) {
                    return false;
                }
                if (!vehicle_1eebd60(ctx, read_10, operation_failure)) {
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View read_11;
                if (!ctx.subview(
                        object, 0x26D8 + mount_shift, expanded ? 2872 : 2856, read_11, operation_failure, rva)) {
                    return false;
                }
                if (!vehicle_1eec330(ctx, read_11, operation_failure)) {
                    return false;
                }

                for (const auto slot : {0x3238, 0x3240}) {
                    if (!ctx.asset_pointer(object, slot + audio_shift, 58, 0x1DF1A50, operation_failure)) {
                        return false;
                    }
                }
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_12;
                if (!ctx.subview(object, 0x3248 + audio_shift, 96, read_12, operation_failure, rva)) {
                    return false;
                }
                if (!vehicle_1eec6b0(ctx, read_12, operation_failure)) {
                    return false;
                }

                if (!ctx.asset_pointer(object, 0x32A8 + audio_shift, 262, 0x1DD3BD0, operation_failure)) {
                    return false;
                }

                if (!u32_array(ctx,
                        object,
                        0x32C0 + audio_shift,
                        0x32C8 + audio_shift,
                        2,
                        !root13712,
                        rva,
                        operation_failure,
                        {})) {
                    return false;
                }
                for (const auto slot : {0x32D8, 0x32E0}) {
                    if (!ctx.asset_pointer(object, slot + audio_shift, 69, 0x1EEA6D0, operation_failure)) {
                        return false;
                    }
                }
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_13;
                if (!ctx.subview(object, 0x33B0 + audio_shift, 32, read_13, operation_failure, rva)) {
                    return false;
                }
                if (!read_feature_data_array(ctx, read_13, operation_failure)) {
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View read_14;
                if (!ctx.subview(object, 0x3438 + audio_shift, expanded ? 144 : 120, read_14, operation_failure, rva)) {
                    return false;
                }
                return vehicle_1eecc10(ctx, read_14, operation_failure);
            }, operation_failure);
        }
        bool vehicle_1eea430(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            return u32_array(ctx, object, 0, 8, 16, false, 0x1EEA430, operation_failure, asset_27);
        }
        bool vehicle_1eeacf0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            if (!string(ctx, object, 0, 0x1EEACF0, operation_failure)) {
                return false;
            }

            return string(ctx, object, 8, 0x1EEACF0, operation_failure);
        }
        bool vehicle_1eeaf80(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            if (!string(ctx, object, 0, 0x1EEAF80, operation_failure)) {
                return false;
            }

            return ctx.asset_pointer(object, 8, 138, 0x1DDFEC0, operation_failure);
        }
        bool vehicle_1eeb080(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            return typed_fields(ctx,
                object,
                {TypedField{0x20, 137, 0x1eede40},
                    TypedField{0x28, 137, 0x1eede40},
                    TypedField{0x30, 137, 0x1eede40},
                    TypedField{0x38, 137, 0x1eede40},
                    TypedField{0x40, 137, 0x1eede40},
                    TypedField{0x48, 137, 0x1eede40},
                    TypedField{0x50, 137, 0x1eede40},
                    TypedField{0x58, 137, 0x1eede40},
                    TypedField{0x60, 137, 0x1eede40},
                    TypedField{0x68, 137, 0x1eede40},
                    TypedField{0x70, 137, 0x1eede40},
                    TypedField{0x78, 137, 0x1eede40},
                    TypedField{0x80, 137, 0x1eede40},
                    TypedField{0x88, 137, 0x1eede40}},
                operation_failure);
        }
        bool vehicle_1eeb1e0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            return typed_fields(ctx,
                object,
                {TypedField{0x120, 136, 0x1dd94d0},
                    TypedField{0x130, 136, 0x1dd94d0},
                    TypedField{0x140, 136, 0x1dd94d0},
                    TypedField{0x150, 136, 0x1dd94d0},
                    TypedField{0x158, 304, 0x1ee8a00},
                    TypedField{0x180, 136, 0x1dd94d0},
                    TypedField{0x190, 136, 0x1dd94d0},
                    TypedField{0x1a0, 136, 0x1dd94d0},
                    TypedField{0x1b0, 136, 0x1dd94d0},
                    TypedField{0x1b8, 304, 0x1ee8a00},
                    TypedField{0x1e0, 136, 0x1dd94d0},
                    TypedField{0x1f0, 136, 0x1dd94d0},
                    TypedField{0x200, 136, 0x1dd94d0},
                    TypedField{0x210, 136, 0x1dd94d0},
                    TypedField{0x218, 304, 0x1ee8a00},
                    TypedField{0x240, 136, 0x1dd94d0},
                    TypedField{0x250, 136, 0x1dd94d0},
                    TypedField{0x260, 136, 0x1dd94d0},
                    TypedField{0x270, 136, 0x1dd94d0},
                    TypedField{0x278, 304, 0x1ee8a00},
                    TypedField{0x2a0, 136, 0x1dd94d0},
                    TypedField{0x2b0, 136, 0x1dd94d0},
                    TypedField{0x2c0, 136, 0x1dd94d0},
                    TypedField{0x2d0, 136, 0x1dd94d0},
                    TypedField{0x2d8, 304, 0x1ee8a00},
                    TypedField{0x300, 136, 0x1dd94d0},
                    TypedField{0x310, 136, 0x1dd94d0},
                    TypedField{0x320, 136, 0x1dd94d0},
                    TypedField{0x330, 136, 0x1dd94d0},
                    TypedField{0x338, 304, 0x1ee8a00},
                    TypedField{0x360, 136, 0x1dd94d0},
                    TypedField{0x370, 136, 0x1dd94d0},
                    TypedField{0x380, 136, 0x1dd94d0},
                    TypedField{0x390, 136, 0x1dd94d0},
                    TypedField{0x398, 304, 0x1ee8a00},
                    TypedField{0x3c0, 136, 0x1dd94d0},
                    TypedField{0x3d0, 136, 0x1dd94d0},
                    TypedField{0x3e0, 136, 0x1dd94d0},
                    TypedField{0x3f0, 136, 0x1dd94d0},
                    TypedField{0x3f8, 304, 0x1ee8a00},
                    TypedField{0x420, 136, 0x1dd94d0},
                    TypedField{0x430, 136, 0x1dd94d0},
                    TypedField{0x440, 136, 0x1dd94d0},
                    TypedField{0x450, 136, 0x1dd94d0},
                    TypedField{0x458, 304, 0x1ee8a00},
                    TypedField{0x480, 136, 0x1dd94d0},
                    TypedField{0x490, 136, 0x1dd94d0},
                    TypedField{0x4a0, 136, 0x1dd94d0},
                    TypedField{0x4b0, 136, 0x1dd94d0},
                    TypedField{0x4b8, 304, 0x1ee8a00},
                    TypedField{0x4e0, 136, 0x1dd94d0},
                    TypedField{0x4f0, 136, 0x1dd94d0},
                    TypedField{0x500, 136, 0x1dd94d0},
                    TypedField{0x510, 136, 0x1dd94d0},
                    TypedField{0x518, 304, 0x1ee8a00},
                    TypedField{0x540, 136, 0x1dd94d0},
                    TypedField{0x550, 136, 0x1dd94d0},
                    TypedField{0x560, 136, 0x1dd94d0},
                    TypedField{0x570, 136, 0x1dd94d0},
                    TypedField{0x578, 304, 0x1ee8a00},
                    TypedField{0x5a0, 136, 0x1dd94d0},
                    TypedField{0x5b0, 136, 0x1dd94d0},
                    TypedField{0x5c0, 136, 0x1dd94d0},
                    TypedField{0x5d0, 136, 0x1dd94d0},
                    TypedField{0x5d8, 304, 0x1ee8a00},
                    TypedField{0x780, 106, 0x1dfd4b0},
                    TypedField{0x788, 106, 0x1dfd4b0},
                    TypedField{0x790, 106, 0x1dfd4b0},
                    TypedField{0x798, 106, 0x1dfd4b0},
                    TypedField{0x7a0, 106, 0x1dfd4b0},
                    TypedField{0x7a8, 106, 0x1dfd4b0},
                    TypedField{0x7b0, 106, 0x1dfd4b0},
                    TypedField{0x7b8, 106, 0x1dfd4b0},
                    TypedField{0x7c0, 106, 0x1dfd4b0},
                    TypedField{0x7c8, 106, 0x1dfd4b0},
                    TypedField{0x7d0, 106, 0x1dfd4b0},
                    TypedField{0x7d8, 106, 0x1dfd4b0},
                    TypedField{0x7e0, 106, 0x1dfd4b0},
                    TypedField{0x7e8, 106, 0x1dfd4b0}},
                operation_failure);
        }
        bool vehicle_1eeb7b0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            if (!u32_array(ctx, object, 0, 0x18, 40, true, 0x1EEB7B0, operation_failure, vehicle_40)) {
                return false;
            }

            if (!u32_array(ctx, object, 8, 0x18, 4, false, 0x1EEB7B0, operation_failure, {})) {
                return false;
            }

            return ctx.asset_pointer(object, 0x10, 177, 0x1EB30E0, operation_failure);
        }
        bool vehicle_1eeb930(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            if (!string(ctx, object, 8, 0x1EEB930, operation_failure)) {
                return false;
            }

            for (const auto slot : {
                     0x10,
                     0x18,
                     0x20,
                     0x28,
                     0x30,
                     0x38,
                     0x40,
                     0x48,
                     0x50,
                     0x60,
                     0x78,
                 }) {
                if (!ctx.asset_pointer(object, slot, 136, 0x1DD94D0, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        bool vehicle_1eebad0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            const bool expanded = object.size == 3616 || object.size == 3648;
            const bool paired = object.size == 3648;
            for (const auto [legacy, current] :
                {std::pair{0x150u, 0x168u}, std::pair{0x170u, 0x190u}, std::pair{0x298u, 0x2C0u}}) {
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
                if (!ctx.subview(object, expanded ? current : legacy, 16, read_1, operation_failure, 0x1EEBAD0)) {
                    return false;
                }
                if (!weapon::body_1df25e0(ctx, read_1, operation_failure)) {
                    return false;
                }
            }
            qcodex::asset_readers::ff25::native::fastfile::zone::View read_2;
            if (!ctx.subview(object, expanded ? 0x308 : 0x2E0, 112, read_2, operation_failure, 0x1EEBAD0)) {
                return false;
            }
            if (!vehicle_1ef1300(ctx, read_2, operation_failure)) {
                return false;
            }

            constexpr std::size_t old_slots[] = {0x3d8, 0x430, 0x440, 0x450, 0x460, 0x470, 0x830, 0x840, 0x9f0};
            constexpr std::size_t current_slots[] = {0x400, 0x470, 0x480, 0x490, 0x4a0, 0x4b0, 0x870, 0x880, 0xa30};
            for (auto i = std::size_t{0}; i < std::size(old_slots); ++i) {
                const auto slot = paired ? current_slots[i] : old_slots[i] + (expanded ? 0x28 : 0);
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_3;
                if (!ctx.subview(object, slot, 16, read_3, operation_failure, 0x1EEBAD0)) {
                    return false;
                }
                if (!weapon::body_1df25e0(ctx, read_3, operation_failure)) {
                    return false;
                }
            }
            // The native reader visits this later-addressed reference before the last
            // five remap descriptors. Preserve that physical read order.
            if (expanded) {
                if (!ctx.asset_pointer(
                        object, paired ? 0xc60 : 0xc40, vehicle_fall_behavior_kind, 0x1f65750, operation_failure)) {
                    return false;
                }
            }
            for (const auto slot : {0xA00, 0xA10, 0xA20, 0xA30, 0xA40}) {
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_4;
                if (!ctx.subview(object,
                        slot +
                            (paired ? 0x30
                                    : expanded ? 0x28
                                               : 0),
                        16,
                        read_4,
                        operation_failure,
                        0x1EEBAD0)) {
                    return false;
                }
                if (!weapon::body_1df25e0(ctx, read_4, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        bool vehicle_1eebd60(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            for (const auto slot : {0, 8}) {
                if (!ctx.asset_pointer(object, slot, 58, 0x1DF1A50, operation_failure)) {
                    return false;
                }
            }
            for (const auto slot : {0x10, 0x18}) {
                if (!string(ctx, object, slot, 0x1EEBD60, operation_failure)) {
                    return false;
                }
            }
            for (const auto slot : {0x28, 0x38, 0x48, 0x58, 0x68, 0x78, 0x88, 0x98, 0xA8, 0xB8}) {
                if (!ctx.asset_pointer(object, slot, 58, 0x1DF1A50, operation_failure)) {
                    return false;
                }
            }
            for (const auto slot : {
                     0xC0,
                     0xD8,
                     0x210,
                     0x228,
                     0xF0,
                     0x108,
                     0x120,
                     0x138,
                     0x150,
                     0x168,
                     0x180,
                     0x198,
                     0x1B0,
                     0x1C8,
                     0x1E0,
                     0x1F8,
                 }) {
                if (!ctx.asset_pointer(object, slot, 90, 0x1E20830, operation_failure)) {
                    return false;
                }
            }
            for (const auto slot : {
                     0x248,
                     0x250,
                     0x258,
                     0x268,
                     0x270,
                     0x278,
                     0x288,
                     0x290,
                     0x298,
                     0x2A8,
                     0x2B0,
                     0x2B8,
                     0x2C8,
                     0x2D0,
                     0x2D8,
                     0x2E8,
                     0x2F0,
                     0x2F8,
                     0x308,
                     0x310,
                     0x318,
                     0x328,
                     0x330,
                     0x338,
                     0x388,
                     0x390,
                     0x398,
                     0x3A8,
                     0x3B0,
                     0x3B8,
                     0x348,
                     0x350,
                     0x358,
                     0x368,
                     0x370,
                     0x378,
                     0x3C8,
                     0x3D0,
                 }) {
                if (!ctx.asset_pointer(object, slot, 58, 0x1DF1A50, operation_failure)) {
                    return false;
                }
            }
            if (!ctx.asset_pointer(object, 0x498, 74, 0x1E80FA0, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
            if (!ctx.subview(object, 0x4A0, 16, read_1, operation_failure, 0x1EEBD60)) {
                return false;
            }
            return weapon::body_1df25e0(ctx, read_1, operation_failure);
        }
        bool vehicle_1eec330(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            const auto rva = 0x1EEC330;
            const std::size_t shift = object.size == 2872 ? 16 : 0;
            if (!typed_fields(ctx,
                    object,
                    {TypedField{0x908 + shift, 27, 0x1DE6B70}, TypedField{0x910 + shift, 27, 0x1DE6B70}},
                    operation_failure)) {
                return false;
            }

            if (!vehicle_array(ctx, object, 0x918 + shift, 1, 16, rva, operation_failure, vehicle_1eea430)) {
                return false;
            }

            if (!typed_fields(ctx,
                    object,
                    {TypedField{0x920 + shift, 323, 0x1DE6910},
                        TypedField{0x998 + shift, 308, 0x1EEFA80},
                        TypedField{0x9A0 + shift, 308, 0x1EEFA80}},
                    operation_failure)) {
                return false;
            }

            if (!u32_array(ctx, object, 0x108, 0x11C, 12, true, rva, operation_failure, {})) {
                return false;
            }

            if (!typed_fields(ctx,
                    object,
                    {TypedField{0x900 + shift, 193, 0x1DDF750}, TypedField{0x990 + shift, 366, 0x1DC8240}},
                    operation_failure)) {
                return false;
            }

            for (const auto slot : {0x8F0, 0x8F8}) {
                if (!string(ctx, object, slot + shift, rva, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        bool vehicle_1eec6b0(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            for (std::size_t slot = 0; slot < 0x30; slot += 8) {
                if (!ctx.asset_pointer(object, slot, 14, 0x1DC1680, operation_failure)) {
                    return false;
                }
            }
            for (const auto slot : {0x38, 0x48}) {
                if (!string(ctx, object, slot, 0x1EEC6B0, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        bool vehicle_1eecc10(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            if (!ctx.asset_pointer(object, 0, 57, 0x1de0e50, operation_failure)) {
                return false;
            }

            for (std::size_t slot = 0x18; slot <= (object.size == 144 ? 0x88u : 0x58u); slot += 8) {
                if (!ctx.asset_pointer(object, slot, 6, 0x1df0a90, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        bool vehicle_1ef1300(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            return typed_fields(ctx,
                object,
                {TypedField{0x0, 225, 0x1ef17c0},
                    TypedField{0x8, 225, 0x1ef17c0},
                    TypedField{0x10, 225, 0x1ef17c0},
                    TypedField{0x18, 225, 0x1ef17c0},
                    TypedField{0x20, 225, 0x1ef17c0},
                    TypedField{0x28, 225, 0x1ef17c0},
                    TypedField{0x30, 225, 0x1ef17c0},
                    TypedField{0x38, 225, 0x1ef17c0},
                    TypedField{0x40, 225, 0x1ef17c0},
                    TypedField{0x48, 225, 0x1ef17c0},
                    TypedField{0x50, 225, 0x1ef17c0},
                    TypedField{0x58, 225, 0x1ef17c0},
                    TypedField{0x60, 225, 0x1ef17c0},
                    TypedField{0x68, 225, 0x1ef17c0}},
                operation_failure);
        }
        bool vehicle_1ef2400(Context &ctx, View object, diagnostics::Failure &operation_failure) {
            if (!string(ctx, object, 0, 0x1EF2400, operation_failure)) {
                return false;
            }

            return typed_fields(ctx,
                object,
                {TypedField{8, 57, 0x1DE0E50}, TypedField{0x10, 83, 0x1DF9040}, TypedField{0xC8, 365, 0x1EE5590}},
                operation_failure);
        }
        bool vehicle_40(Context &ctx, View row, diagnostics::Failure &operation_failure) {
            if (!script(ctx, row, 0, operation_failure, 0x1EEE7E0)) {
                return false;
            }

            return typed_fields(ctx,
                row,
                {TypedField{8, 114, 0x1EA3F90},
                    TypedField{0x10, 8, 0x1DDF480},
                    TypedField{0x18, 177, 0x1EB30E0},
                    TypedField{0x20, 254, 0x1EE9860}},
                operation_failure);
        }
    } // namespace
    bool vehicle_inputs_supports(std::uint32_t kind) {
        return kind == 69 || kind == 252;
    }
    bool walk_vehicle_inputs(Context &c, diagnostics::Failure &operation_failure) {
        if (c.kind == 252) {
            std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_1;
            if (!c.read(32, read_1, operation_failure)) {
                return false;
            }
            static_cast<void>(read_1);
            return true;
        }
        if (c.kind != 69) {
            operation_failure = c.failure(0x1f221d0,
                0,
                "migration_pending",
                qcodex::localization::message("message.vehicle-inputs.vehicle_reader_has_not_been_migrated"));
            return false;
        }
        const bool root13712 = c.alternative(WireLayout::vehicle_root13712);
        const bool expanded = !root13712 && c.alternative(WireLayout::vehicle_components);
        // Paired wire records retain the expanded handling/audio fields while
        // removing scalar spans in the physics and camera sections. This choice
        // remains subject to complete record extent, identity and reference checks.
        const bool compact = expanded && c.alternative(WireLayout::vehicle_compact_body);
        std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_2;
        if (!c.read(root13712 ? 13712 : compact ? 13656 : expanded ? 13680 : 13488, read_2, operation_failure)) {
            return false;
        }
        const auto [v, recurse] = read_2;
        if (recurse) {
            if (!body_69(c, v, operation_failure)) {
                return false;
            }
        }

        return true;
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone
