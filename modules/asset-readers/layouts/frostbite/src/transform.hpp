#pragma once

#include "content.hpp"

#include <algorithm>
#include <bit>
#include <cmath>

namespace qcodex::asset_readers::frostbite {
    inline constexpr asset::SceneTransform identity{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

    /** @brief 读取原始四列 Vec3，第四个存储字属于其各自的源声明。 */
    inline bool transform(View bytes, std::size_t at, asset::SceneTransform &output, diagnostics::Failure &failure) {
        if (!contains(bytes, at, 64)) {
            return invalid_content(failure, "Frostbite affine transform exceeds its typed source");
        }
        output = identity;
        for (std::size_t column = 0; column < 4; ++column) {
            for (std::size_t row = 0; row < 3; ++row) {
                output[column * 4 + row] =
                    std::bit_cast<float>(little<std::uint32_t>(bytes, at + column * 16 + row * 4));
            }
        }
        return std::ranges::all_of(output,
                   [](float value) {
            return std::isfinite(value);
        }) ||
            invalid_content(failure, "Frostbite affine transform contains non-finite coordinates");
    }

    /** @brief 按该来源的列向量约定组合父矩阵和局部矩阵。 */
    inline asset::SceneTransform compose(const asset::SceneTransform &parent, const asset::SceneTransform &local) {
        asset::SceneTransform result{};
        for (std::size_t column = 0; column < 4; ++column) {
            for (std::size_t row = 0; row < 4; ++row) {
                for (std::size_t index = 0; index < 4; ++index) {
                    result[column * 4 + row] += parent[index * 4 + row] * local[column * 4 + index];
                }
            }
        }
        return result;
    }

    /** @brief 沿类型已核验的 Frostbite 创建矩阵字段计算缺省放置。原平移填充字可指示绝对变换。 */
    inline bool creation_transform(View bytes,
        std::size_t at,
        const asset::SceneTransform &parent,
        asset::SceneTransform &output,
        diagnostics::Failure &failure) {
        asset::SceneTransform local;
        if (!transform(bytes, at, local, failure)) {
            return false;
        }
        constexpr std::uint32_t absolute_mask = 0x0f0f0f0f;
        output =
            (little<std::uint32_t>(bytes, at + 60) & absolute_mask) == absolute_mask ? local : compose(parent, local);
        return true;
    }
}
