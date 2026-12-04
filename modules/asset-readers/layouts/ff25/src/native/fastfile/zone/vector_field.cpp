#include <qcodex/localization/message.hpp>
#include "auxiliary.hpp"

namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    namespace {
        // auxiliary.rs evaluates its extent only after null and inline checks. Image
        // dependent counts must observe the asset at this exact pointer-loader event.
        template<class Extent>
        bool reference(Context &c,
            View v,
            std::size_t at,
            bool gate,
            std::uint32_t rva,
            Extent &&extent,
            diagnostics::Failure &operation_failure,
            const Child &child = {}) {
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
            auxiliary::ExtentValue read_1;
            if (!extent(c, read_1, operation_failure)) {
                return false;
            }
            const auto [count, stride] = read_1;
            std::size_t read_2;
            if (!c.checked_size(count, stride, read_2, operation_failure, rva, at)) {
                return false;
            }
            std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_3;
            if (!c.read(read_2, read_3, operation_failure)) {
                return false;
            }
            const auto [data, recurse] = read_3;
            qcodex::asset_readers::ff25::native::fastfile::zone::View target;
            if (!c.bind_reference(ref, data, target, operation_failure)) {
                return false;
            }
            if (recurse && child) {
                for (std::size_t i = 0; i < count; ++i) {
                    if (!c.check(operation_failure)) {
                        return false;
                    }

                    qcodex::asset_readers::ff25::native::fastfile::zone::View read_4;
                    if (!c.subview(target, i * stride, stride, read_4, operation_failure, rva)) {
                        return false;
                    }
                    if (!child(c, read_4, operation_failure)) {
                        return false;
                    }
                }
            }
            return c.finish_reference(ref, operation_failure);
        }
        bool voxels(Context &c, View v, diagnostics::Failure &operation_failure) {
            return c.with_stream(13, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                return reference(c,
                    v,
                    0,
                    true,
                    0x1ee8730,
                    [v](const Context &c,
                        auxiliary::ExtentValue &operation_output,
                        diagnostics::Failure &operation_failure) -> bool {
                    std::uint32_t read_1;
                    if (!c.field<std::uint32_t>(v, 52, read_1, operation_failure, 0x1ee8730)) {
                        return false;
                    }
                    std::uint32_t read_2;
                    if (!c.field<std::uint32_t>(v, 48, read_2, operation_failure, 0x1ee8730)) {
                        return false;
                    }
                    std::uint32_t read_3;
                    if (!c.field<std::uint32_t>(v, 56, read_3, operation_failure, 0x1ee8730)) {
                        return false;
                    }
                    const std::uint32_t count = read_1 * read_2 * read_3;
                    operation_output = std::pair{static_cast<std::size_t>(count), std::size_t{16}};
                    return true;
                },
                    operation_failure);
            }, operation_failure);
        }
        bool image_field(Context &c, View v, diagnostics::Failure &operation_failure) {
            if (!c.asset_pointer(v, 0, 14, 0x1dc1680, operation_failure)) {
                return false;
            }

            return reference(c,
                v,
                8,
                false,
                0x1ee8450,
                [v](const Context &c,
                    auxiliary::ExtentValue &operation_output,
                    diagnostics::Failure &operation_failure) -> bool {
                ByteSpan image;
                if (!c.asset_header(v, 0, 14, 0x1ee8450, image, operation_failure)) {
                    return false;
                }
                if (image.size() < 40) {
                    operation_failure = diagnostics::Failure{"input_missing",
                        qcodex::localization::message(
                            "message.vector-field.vector_field_image_header_is_unavailable_at_its_loader_event")};
                    return false;
                }
                const auto read_1 = decode<std::uint16_t>(image.subspan(38, 2));
                operation_output = std::pair{static_cast<std::size_t>(read_1), std::size_t{4}};
                return true;
            },
                operation_failure);
        }
    } // namespace
    bool walk_vector_field(Context &c, diagnostics::Failure &operation_failure) {
        std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_1;
        if (!c.read(144, read_1, operation_failure)) {
            return false;
        }
        const auto [v, recurse] = read_1;
        if (!recurse) {
            return true;
        }
        return c.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
            std::uint8_t branch;
            if (!c.field<std::uint8_t>(v, 8, branch, operation_failure, 0x1ee7cc0)) {
                return false;
            }
            if (branch > 1) {
                return true;
            }

            // 当前 MP 0x1da1180 和 0x2131690 将两个联合分支的入口都前移了 8 字节。
            const std::size_t compact_offset = branch == 0 ? 0x28 : 0x80;
            const std::size_t legacy_offset = compact_offset + 8;
            std::uint64_t compact_slot, legacy_slot;
            if (!c.field<std::uint64_t>(v, compact_offset, compact_slot, operation_failure, 0x1da1180) ||
                !c.field<std::uint64_t>(v, legacy_offset, legacy_slot, operation_failure, 0x1ee7cc0)) {
                return false;
            }
            if (!compact_slot && !legacy_slot) {
                return true;
            }

            const auto offset = c.alternative(WireLayout::vector_field_payload_offsets) ? compact_offset : legacy_offset;
            if (branch == 1) {
                return reference(c,
                    v,
                    offset,
                    false,
                    0x1ee7cc0,
                    [](const Context &, auxiliary::ExtentValue &extent, diagnostics::Failure &) {
                    extent = std::pair{std::size_t{1}, std::size_t{32}};
                    return true;
                },
                    operation_failure,
                    image_field);
            }

            View field;
            if (!c.subview(v, offset, 16, field, operation_failure, 0x1ee7cc0)) {
                return false;
            }
            return reference(c,
                field,
                0,
                true,
                0x1ee7990,
                [field](const Context &source, auxiliary::ExtentValue &extent, diagnostics::Failure &failure) {
                std::uint32_t count;
                if (!source.field<std::uint32_t>(field, 8, count, failure, 0x1ee7990)) {
                    return false;
                }
                extent = std::pair{static_cast<std::size_t>(count), std::size_t{64}};
                return true;
            },
                operation_failure,
                voxels);
        }, operation_failure);
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone
