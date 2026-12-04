// Environment inputs from the frozen names/environment.rs dispatcher.
#include "variant_buffers.hpp"
#include "animation.hpp"
#include "auxiliary.hpp"
#include <array>
namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    namespace {
        struct EnvironmentLayout {
            std::uint32_t kind;
            std::size_t size;
            std::uint32_t rva;
        };
        constexpr EnvironmentLayout layouts[] = {{129, 192, 0x1ef4f20},
            {140, 184, 0x1ef4d10},
            {161, 56, 0x1ee25a0},
            {187, 24, 0x1e3d2e0},
            {302, 160, 0x1e579a0},
            {360, 32, 0x1ecdfc0},
            {372, 1176, 0x1f0abd0},
            {390, 64, 0x1ef3330},
            {407, 8, 0x1e07b90}};
        bool environment_array(Context &c,
            View v,
            std::size_t at,
            std::size_t n,
            std::size_t stride,
            std::uint32_t rva,
            diagnostics::Failure &operation_failure,
            const Child &child = {}) {
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> validation;
            return reference_array(c, v, at, n, stride, false, rva, child, false, validation, operation_failure);
        }
        bool image(Context &c, View row, diagnostics::Failure &operation_failure) {
            return c.asset_pointer(row, 0, 14, 0x1dc1680, operation_failure);
        }
        bool spatial_animation(Context &c, View row, diagnostics::Failure &operation_failure) {
            return c.asset_pointer(row, 0, 171, 0x1dfd150, operation_failure);
        }
        bool read_timelapse_markers(Context &c,
            View root,
            std::size_t slot,
            std::size_t count_offset,
            std::uint32_t rva,
            diagnostics::Failure &failure) {
            return auxiliary::counted(c, root, slot, count_offset, 12, false, rva, failure,
                [](Context &c, View row, diagnostics::Failure &failure) {
                return animation::remap_at(c, row, 4, failure);
            });
        }
        /// @brief 读取现版 MP 01D9B390 的采样记录、标识表和双图像表。
        bool read_current_timelapse(Context &c, View root, std::uint32_t samples, diagnostics::Failure &failure) {
            constexpr auto root_rva = 0x1d9b390;
            constexpr auto image_table_rva = 0x1d9b6f0;
            if (!environment_array(c, root, 0x18, samples, 16, root_rva, failure) ||
                !read_timelapse_markers(c, root, 0x28, 0x20, root_rva, failure) ||
                !environment_array(c, root, 0x30, samples, 8, image_table_rva, failure, image) ||
                !environment_array(c, root, 0x38, samples, 8, image_table_rva, failure, image)) {
                return false;
            }
            c.describe_field(root, 8, "sample_count");
            c.describe_field(root, 0x18, "sample_records", "sample_count");
            c.describe_field(root, 0x30, "image_table_0", "sample_count");
            c.describe_field(root, 0x38, "image_table_1", "sample_count");
            for (const auto slot : {0x18u, 0x30u, 0x38u}) {
                c.set_array_count_source(root, slot, 8, 4, 0);
            }
            c.edit(c.data.reordered_timelapse_roots, root) = true;
            return true;
        }

    } // namespace
    bool environment_inputs_supports(std::uint32_t kind) {
        return std::ranges::find(layouts, kind, &EnvironmentLayout::kind) != std::end(layouts);
    }
    bool walk_environment_inputs(Context &c, diagnostics::Failure &operation_failure) {
        const auto layout = std::ranges::find(layouts, c.kind, &EnvironmentLayout::kind);
        auto size = layout->size;
        if (c.kind == 372) {
            size = c.alternative(WireLayout::weatherlayer_root1448) ? 1448
                : c.alternative(WireLayout::environment_tail)       ? 1256
                                                                    : 1176;
        }
        if (c.kind == 129 && c.alternative(WireLayout::volumetric_heightmap)) {
            size = 200;
        }
        if (c.kind == 161) {
            size = c.alternative(WireLayout::timelapse_root64) ? 64
                : c.alternative(WireLayout::timelapse_sky)     ? 72
                                                               : 56;
        }
        std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_1;
        if (!c.read(size, read_1, operation_failure)) {
            return false;
        }
        const auto [v, recurse] = read_1;
        if (!recurse) {
            return true;
        }
        const auto rva = layout->rva;
        return c.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
            switch (c.kind) {
            case 129: {
            }
            case 140: {
                for (const auto at : {8, 16, 24}) {
                    if (!c.asset_pointer(v, at, 14, 0x1dc1680, operation_failure)) {
                        return false;
                    }
                }
                if (c.kind == 140) {
                    if (!c.asset_pointer(v, 32, 14, 0x1dc1680, operation_failure)) {
                        return false;
                    }
                }
                break;
            }
            case 161: {
                std::uint32_t n;
                if (!c.field<std::uint32_t>(v, 8, n, operation_failure, rva)) {
                    return false;
                }
                if (v.size == 72) {
                    bool has_tables = false;
                    for (const auto slot : {0x18, 0x20, 0x28, 0x30, 0x38}) {
                        std::uint64_t value;
                        if (!c.field<std::uint64_t>(v, slot, value, operation_failure, rva)) {
                            return false;
                        }
                        has_tables |= value != 0;
                    }
                    if (has_tables && c.alternative(WireLayout::timelapse_tables_reordered)) {
                        return read_current_timelapse(c, v, n, operation_failure);
                    }
                }
                if (!environment_array(c, v, 24, n, 8, rva, operation_failure, image)) {
                    return false;
                }

                if (!environment_array(c, v, 32, n, 8, rva, operation_failure, image)) {
                    return false;
                }

                if (!environment_array(c, v, 40, n, 16, rva, operation_failure)) {
                    return false;
                }

                c.describe_field(v, 8, "sample_count");
                c.describe_field(v, 24, "image_table_0", "sample_count");
                c.describe_field(v, 32, "image_table_1", "sample_count");
                c.describe_field(v, 40, "sample_records", "sample_count");
                for (const auto slot : {24u, 32u, 40u}) {
                    c.set_array_count_source(v, slot, 8, 4, 0);
                }

                if (v.size >= 64 && !read_timelapse_markers(c, v, 56, 48, 0x1f59ab0, operation_failure)) {
                    return false;
                }
                break;
            }
            case 187: {
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_2;
                if (!c.subview(v, 8, 16, read_2, operation_failure, 0x1e07020)) {
                    return false;
                }
                if (!read_buffer(c, read_2, operation_failure)) {
                    return false;
                }

                break;
            }
            case 302: {
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_5;
                if (!c.subview(v, 96, 40, read_5, operation_failure, 0x1e2d0c0)) {
                    return false;
                }
                if (!read_variant_buffer(c, read_5, operation_failure)) {
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View read_6;
                if (!c.subview(v, 136, 16, read_6, operation_failure, 0x1e07020)) {
                    return false;
                }
                if (!read_buffer(c, read_6, operation_failure)) {
                    return false;
                }

                std::uint16_t n;
                if (!c.field<std::uint16_t>(v, 88, n, operation_failure, rva)) {
                    return false;
                }
                if (!environment_array(c, v, 152, n, 2, rva, operation_failure)) {
                    return false;
                }

                break;
            }
            case 360: {
                if (!environment_array(c, v, 8, 1, 24, rva, operation_failure, auxiliary::body_1e01ca0)) {
                    return false;
                }

                std::uint32_t n;
                if (!c.field<std::uint32_t>(v, 24, n, operation_failure, rva)) {
                    return false;
                }
                if (!environment_array(c, v, 16, n, 40, rva, operation_failure, spatial_animation)) {
                    return false;
                }

                break;
            }
            case 372: {
                // 372 的不同原生根同时改变 image 引用位置，不能只扩展根尾。
                // 当前 MP 1448B: root 1D97D40；SP 1256B: root 1EB1060。
                // 仅恢复实际 image14 CALL，不解释其余标量或贴图用途。
                const std::array<std::size_t, 9> image_bases = size == 1448
                    ? std::array<std::size_t, 9>{0x10, 0x48, 0xb8, 0x128, 0x198, 0x208, 0x278, 0x2e8, 0x358}
                    : size == 1256
                    ? std::array<std::size_t, 9>{0x10, 0x48, 0xa0, 0xf8, 0x150, 0x1a8, 0x200, 0x258, 0x2b0}
                    : std::array<std::size_t, 9>{16, 72, 160, 248, 336, 424, 512, 600, 688};
                for (const auto base : image_bases) {
                    for (const auto field : {0, 8, 16, 24}) {
                        if (!c.asset_pointer(v, base + field, 14, 0x1dc1680, operation_failure)) {
                            return false;
                        }
                    }
                }
                break;
            }
            case 390: {
                if (!c.with_stream(3, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                    std::uint32_t n;
                    if (!c.field<std::uint32_t>(v, 24, n, operation_failure, rva)) {
                        return false;
                    }
                    return environment_array(c, v, 32, n, 2, rva, operation_failure);
                }, operation_failure)) {
                    return false;
                }

                if (!c.with_stream(3, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                    std::uint32_t n;
                    if (!c.field<std::uint32_t>(v, 44, n, operation_failure, rva)) {
                        return false;
                    }
                    return environment_array(c, v, 48, n, 4, rva, operation_failure);
                }, operation_failure)) {
                    return false;
                }

                break;
            }
            case 407: {
                break;
            }
            }
            return true;
        }, operation_failure);
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone
