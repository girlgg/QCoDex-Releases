#pragma once
#include <cstddef>
#include <cstdint>

namespace qcodex::materials {
    /**
     * @brief 材质 group 1 的固定 descriptor ABI；槽位即使不使用 sampler 也保留间隔。
     * @note HLSL、实例、执行 schema 与局部 pass 共用；参数内部字节布局仍由 layout() 和 DXC 反射核验。
     */
    struct BindingLayout {
        std::uint32_t first_texture = 1;
        static constexpr std::uint32_t parameters = 0;
        static constexpr std::uint32_t resolve_target(std::size_t target) {
            return static_cast<std::uint32_t>(target);
        }
        static constexpr std::uint32_t resolve_parameters(std::size_t targets) {
            return static_cast<std::uint32_t>(targets);
        }
        constexpr std::uint32_t texture(std::size_t slot) const {
            return first_texture + 2 * static_cast<std::uint32_t>(slot);
        }
        constexpr std::uint32_t sampler(std::size_t slot) const {
            return texture(slot) + 1;
        }
        constexpr std::uint32_t metrics(std::size_t count) const {
            return texture(count);
        }
        constexpr std::uint32_t views(std::size_t count) const {
            return metrics(count) + 1;
        }
        constexpr std::uint32_t availability(std::size_t count, bool has_views) const {
            return views(count) + static_cast<std::uint32_t>(has_views);
        }
        /** @brief resolve 的目标占据前部 binding，随后为可选参数和纹理 / sampler 槽。 */
        static constexpr BindingLayout resolve(std::size_t targets, bool has_parameters) {
            return {static_cast<std::uint32_t>(targets) + static_cast<std::uint32_t>(has_parameters)};
        }
    };
    inline constexpr BindingLayout material_bindings;
} // namespace qcodex::materials
