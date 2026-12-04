#pragma once
#include <cstddef>

namespace qcodex::asset_readers::ff25::native {
    /** @brief 原生材质根的字节布局；读取与字段呈现共用已核验的实际根长度。 */
    struct MaterialLayout {
        std::size_t root_size;
        /// @brief technique 判别值及后续字段相对历史布局前移的实际字节数。
        std::size_t field_shift;

        /// @brief 从 120 字节布局映射已核验字段；紧凑根从 technique 判别值起前移 8 字节。
        constexpr std::size_t offset(std::size_t legacy_offset) const {
            return legacy_offset < 0x18 ? legacy_offset : legacy_offset - field_shift;
        }
    };

    inline constexpr MaterialLayout material_root120{0x78, 0};
    inline constexpr MaterialLayout material_root112{0x70, 8};

    /// @brief 由已通过原生读取核验的根长度取得布局；其他长度返回空。
    constexpr const MaterialLayout *material_layout(std::size_t root_size) {
        if (root_size == material_root112.root_size) {
            return &material_root112;
        }
        if (root_size == material_root120.root_size) {
            return &material_root120;
        }
        return nullptr;
    }
} // namespace qcodex::asset_readers::ff25::native
