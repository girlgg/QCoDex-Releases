#include <qcodex/localization/message.hpp>
// Physical registry structures; field calls retain the frozen source order.
#include "zone.hpp"
#include "weapons.hpp"

namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    namespace {
        bool rows(Context &c,
            View v,
            std::size_t slot,
            std::size_t count,
            std::size_t stride,
            bool gate,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure,
            const Child &child = {}) {
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> validation;
            return reference_array(c, v, slot, count, stride, gate, rva, child, false, validation, operation_failure);
        }
        bool script(Context &c, View v, std::size_t at, diagnostics::Failure &operation_failure) {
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
        bool nested_raw(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint32_t read_1;
            if (!c.field<std::uint32_t>(v, 8, read_1, operation_failure, 0x1e03820)) {
                return false;
            }
            return rows(c, v, 0, read_1, 8, true, 0x1e03820, operation_failure);
        }
        bool nested_table(Context &c, View v, diagnostics::Failure &operation_failure) {
            std::uint32_t read_1;
            if (!c.field<std::uint32_t>(v, 8, read_1, operation_failure, 0x1e03930)) {
                return false;
            }
            return rows(c, v, 0, read_1, 16, true, 0x1e03930, operation_failure, nested_raw);
        }
        bool shader_row(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!c.asset_pointer(v, 0, 14, 0x1dc1680, operation_failure)) {
                return false;
            }

            std::uint32_t n;
            if (!c.field<std::uint32_t>(v, 24, n, operation_failure, 0x1e5bc00)) {
                return false;
            }
            if (!rows(c,
                    v,
                    8,
                    n,
                    8,
                    true,
                    0x1e5bc00,
                    operation_failure,
                    [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                return c.asset_pointer(v, 0, 10, 0x1dc1420, operation_failure);
            })) {
                return false;
            }

            return rows(c, v, 16, n, 224, true, 0x1e5bc00, operation_failure);
        }
        // Unlike checked rows, these raw extents are read after begin_reference and
        // use the original unsigned 64-bit product, including its wrap.
        bool raw64(Context &c,
            View v,
            std::size_t slot,
            std::size_t at,
            std::uint64_t stride,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure) {
            std::uint64_t key;
            if (!c.field<std::uint64_t>(v, slot, key, operation_failure, rva)) {
                return false;
            }
            if (!key) {
                return true;
            }
            if (!c.reference_slot(v, slot, rva, key, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::Reference ref;
            if (!c.begin_reference(key, 1, false, ref, operation_failure, false)) {
                return false;
            }
            std::uint64_t read_1;
            if (!c.field<std::uint64_t>(v, at, read_1, operation_failure, rva)) {
                return false;
            }
            const auto bytes = read_1 * stride;
            std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_2;
            if (!c.read(bytes, read_2, operation_failure)) {
                return false;
            }
            const auto [data, recurse] = read_2;
            static_cast<void>(recurse);
            if (qcodex::asset_readers::ff25::native::fastfile::zone::View validated_view;
                !c.bind_reference(ref, data, validated_view, operation_failure)) {
                return false;
            }
            return c.finish_reference(ref, operation_failure);
        }
        struct Layout {
            std::uint32_t kind;
            std::size_t size;
        };
        constexpr Layout layouts[] = {
            {98, 152}, {105, 112}, {111, 88}, {259, 48}, {263, 48}, {339, 56}, {342, 56}, {377, 288}};
    } // namespace
    bool registry_structures_supports(std::uint32_t kind) {
        return std::ranges::find(layouts, kind, &Layout::kind) != std::end(layouts);
    }
    bool walk_registry_structures(Context &c, diagnostics::Failure &operation_failure) {
        const auto kind = c.kind;
        const auto it = std::ranges::find(layouts, kind, &Layout::kind);
        if (it == std::end(layouts)) {
            operation_failure = c.failure(0x1f221d0,
                0,
                "migration_pending",
                qcodex::localization::message(
                    "message.registry-structures.registry_structure_reader_has_not_been_migrated"));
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
        if (diagnostics::Failure validation_failure;
            !c.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
            switch (kind) {
            case 98: {
                if (!c.asset_pointer(v, 8, 110, 0x1dc3710, operation_failure)) {
                    return false;
                }

                if (!string_field(c, v, 16, 0x1e9e780, operation_failure)) {
                    return false;
                }

                if (!string_field(c, v, 24, 0x1e9e780, operation_failure)) {
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View read_3;
                if (!c.subview(v, 80, 8, read_3, operation_failure, 0x1e9e780)) {
                    return false;
                }
                if (!c.asset_pointer(read_3, 0, 14, 0x1dc1680, operation_failure)) {
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View read_4;
                if (!c.subview(v, 88, 8, read_4, operation_failure, 0x1e9e780)) {
                    return false;
                }
                if (!c.asset_pointer(read_4, 0, 14, 0x1dc1680, operation_failure)) {
                    return false;
                }

                if (!rows(c, v, 40, 1, 16, false, 0x1e9e780, operation_failure, weapon::body_1ddbe40)) {
                    return false;
                }

                if (!string_field(c, v, 32, 0x1e9e780, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(v, 104, 53, 0x1dc18e0, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(v, 112, 53, 0x1dc18e0, operation_failure)) {
                    return false;
                }

                if (!string_field(c, v, 128, 0x1e9e780, operation_failure)) {
                    return false;
                }

                break;
            }
            case 105: {
                std::uint32_t read_9;
                if (!c.field<std::uint32_t>(v, 96, read_9, operation_failure, 0x1e03d90)) {
                    return false;
                }
                if (!rows(c, v, 8, read_9, 1, false, 0x1e03d90, operation_failure)) {
                    return false;
                }

                std::uint32_t read_10;
                if (!c.field<std::uint32_t>(v, 92, read_10, operation_failure, 0x1e03d90)) {
                    return false;
                }
                if (!rows(c, v, 16, read_10, 16, true, 0x1e03930, operation_failure, nested_table)) {
                    return false;
                }

                if (!string_field(c, v, 40, 0x1e03d90, operation_failure)) {
                    return false;
                }

                std::uint32_t read_11;
                if (!c.field<std::uint32_t>(v, 100, read_11, operation_failure, 0x1e03d90)) {
                    return false;
                }
                if (!rows(c,
                        v,
                        24,
                        read_11,
                        24,
                        true,
                        0x1e041d0,
                        operation_failure,
                        [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                    return string_field(c, v, 8, 0x1e041d0, operation_failure);
                })) {
                    return false;
                }

                std::uint32_t read_12;
                if (!c.field<std::uint32_t>(v, 104, read_12, operation_failure, 0x1e03d90)) {
                    return false;
                }
                if (!rows(c, v, 32, read_12, 32, true, 0x1e03d90, operation_failure)) {
                    return false;
                }

                break;
            }
            case 111: {
                if (!script(c, v, 24, operation_failure)) {
                    return false;
                }

                if (!script(c, v, 28, operation_failure)) {
                    return false;
                }

                std::uint32_t count;
                if (!c.field<std::uint32_t>(v, 48, count, operation_failure, 0x1df1110)) {
                    return false;
                }
                std::uint8_t read_15;
                if (!c.field<std::uint8_t>(v, 72, read_15, operation_failure, 0x1df1110)) {
                    return false;
                }
                const bool recursive = (read_15 & 2) != 0;
                if (!rows(c,
                        v,
                        8,
                        count,
                        24,
                        true,
                        0x1df1110,
                        operation_failure,
                        [&](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                    return c.asset_pointer(
                        v, 0, recursive ? 111 : 6, recursive ? 0x1df0ce0 : 0x1df0a90, operation_failure);
                })) {
                    return false;
                }

                std::uint32_t read_16;
                if (!c.field<std::uint32_t>(v, 52, read_16, operation_failure, 0x1df1110)) {
                    return false;
                }
                if (!rows(c, v, 16, read_16, 4, true, 0x1df1110, operation_failure)) {
                    return false;
                }

                if (!script(c, v, 56, operation_failure)) {
                    return false;
                }

                if (!script(c, v, 80, operation_failure)) {
                    return false;
                }

                break;
            }
            case 259: {
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_19;
                if (!c.subview(v, 16, 16, read_19, operation_failure, 0x1f0d640)) {
                    return false;
                }
                if (!read_buffer(c, read_19, operation_failure)) {
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View d;
                if (!c.subview(v, 32, 16, d, operation_failure, 0x1e41770)) {
                    return false;
                }
                std::uint16_t read_20;
                if (!c.field<std::uint16_t>(d, 2, read_20, operation_failure, 0x1e41770)) {
                    return false;
                }
                if (!rows(c,
                        d,
                        8,
                        read_20,
                        40,
                        false,
                        0x1e41770,
                        operation_failure,
                        [](Context &c, View v, diagnostics::Failure &operation_failure) -> bool {
                    if (!c.asset_pointer(v, 24, 14, 0x1dc1680, operation_failure)) {
                        return false;
                    }

                    return c.asset_pointer(v, 32, 14, 0x1dc1680, operation_failure);
                })) {
                    return false;
                }

                break;
            }
            case 263: {
                if (!c.asset_pointer(v, 8, 10, 0x1dc1420, operation_failure)) {
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View read_22;
                if (!c.subview(v, 16, 32, read_22, operation_failure, 0x1ed2b20)) {
                    return false;
                }
                if (!read_feature_data_array(c, read_22, operation_failure)) {
                    return false;
                }

                break;
            }
            case 339: {
                if (!c.asset_pointer(v, 8, 312, 0x1e50f80, operation_failure)) {
                    return false;
                }

                if (!c.asset_pointer(v, 16, 357, 0x1e511e0, operation_failure)) {
                    return false;
                }

                break;
            }
            case 342: {
                if (!rows(c, v, 8, 1, 32, false, 0x1e5b9a0, operation_failure, shader_row)) {
                    return false;
                }

                if (!raw64(c, v, 24, 16, 424, 0x1e5b9a0, operation_failure)) {
                    return false;
                }

                if (!raw64(c, v, 40, 32, 4, 0x1e5b9a0, operation_failure)) {
                    return false;
                }

                break;
            }
            case 377: {
                if (!raw64(c, v, 16, 8, 8, 0x1e97400, operation_failure)) {
                    return false;
                }

                for (std::size_t at = 24; at < 224; at += 8) {
                    if (!string_field(c, v, at, 0x1e97400, operation_failure)) {
                        return false;
                    }
                }
                for (const auto at : {232, 240, 248, 256, 272}) {
                    if (!string_field(c, v, at, 0x1e97400, operation_failure)) {
                        return false;
                    }
                }
                break;
            }
            default: {
                break;
            }
            }
            return true;
        }, validation_failure)) {
            operation_failure = validation_failure;
            return false;
        }

        return true;
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone
