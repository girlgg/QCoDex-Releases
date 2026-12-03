#include "cloth.hpp"
#include "transform.hpp"

#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <bit>
#include <cmath>
#include <utility>

namespace qcodex::asset_readers::frostbite {
    namespace {
        constexpr std::uint8_t cloth_prefix[]{'B', 'N', 'R', 'Y', 0, 0, 0, 2, 'L', 'T', 'L', 'E', 1, 0, 0, 0};

        /** @brief 沿布料记录读取版本和原始范围，在移动游标前核对长度。 */
        class ClothStream {
        public:
            ClothStream(View bytes, diagnostics::Failure &failure) : bytes(bytes), failure(failure) {}

            bool read(std::uint32_t &value) {
                View field;
                if (!take(4, field)) {
                    return false;
                }
                value = little<std::uint32_t>(field, 0);
                return true;
            }

            bool version() {
                std::uint32_t value;
                return read(value) &&
                    (value <= 1 || unavailable_content(failure, "Frostbite cloth member uses an unverified version"));
            }

            bool take(std::uint64_t size, View &output) {
                if (size > bytes.size()) {
                    return invalid_content(failure, "Frostbite cloth member exceeds its source");
                }
                output = bytes.first(static_cast<std::size_t>(size));
                bytes = bytes.subspan(output.size());
                return true;
            }

            bool skip(std::uint64_t size) {
                View ignored;
                return take(size, ignored);
            }

            View remaining() const {
                return bytes;
            }

        private:
            View bytes;
            diagnostics::Failure &failure;
        };

        constexpr std::uint64_t align_eight(std::uint32_t count) {
            return (std::uint64_t{count} + 7) & ~std::uint64_t{7};
        }

        bool point_set(ClothStream &source, View &points) {
            std::uint32_t count;
            return source.version() && source.read(count) && source.skip(4) && source.version() &&
                source.take(std::uint64_t{count} * 16, points);
        }

        bool constraint_set(ClothStream &source) {
            std::uint32_t count;
            return source.version() && source.read(count) && source.skip(4) && source.skip(align_eight(count) * 8);
        }

        /** @brief 读取原始参考粒子和 ClothTriSet，跳过原生计数限定的求解设置。 */
        bool point_triangles(ClothStream &source, View &points, View &triangles, diagnostics::Failure &failure) {
            std::uint32_t schema;
            if (!source.read(schema)) {
                return false;
            }
            if (schema != 48) {
                return unavailable_content(failure, "Frostbite cloth simulation layout is unverified");
            }
            View unused;
            // 原始 ClothDefinition 设置流包含两层版本、171 字节字段和两个 UInt32。
            if (!source.version() || !source.version() || !source.skip(171 + 8) || !point_set(source, points) ||
                !point_set(source, unused)) {
                return false;
            }
            for (unsigned set = 0; set < 3; ++set) {
                if (!constraint_set(source)) {
                    return false;
                }
            }
            for (unsigned set = 0; set < 2; ++set) {
                std::uint32_t count;
                if (!source.version() || !source.read(count) || !source.skip(align_eight(count) * 4)) {
                    return false;
                }
            }
            std::uint32_t constraints, descriptors;
            if (!source.version() || !source.read(constraints)) {
                return false;
            }
            if (constraints > source.remaining().size() / 12) {
                return invalid_content(failure, "Frostbite cloth constraints exceed their source");
            }
            for (std::uint32_t set = 0; set < constraints; ++set) {
                if (!constraint_set(source)) {
                    return false;
                }
            }
            if (!source.version() || !source.read(descriptors)) {
                return false;
            }
            if (descriptors > source.remaining().size() / 13) {
                return invalid_content(failure, "Frostbite cloth constraint descriptors exceed their source");
            }
            for (std::uint32_t record = 0; record < descriptors; ++record) {
                if (!source.version() || !source.skip(9)) {
                    return false;
                }
            }
            std::uint32_t masses;
            View header;
            if (!source.version() || !source.skip(4) || !source.read(masses) ||
                !source.skip(std::uint64_t{masses} * 2) || !source.version() || !source.version() ||
                !source.take(6, header)) {
                return false;
            }
            const auto count = little<std::uint16_t>(header, 0);
            if (little<std::uint32_t>(header, 2) != 8) {
                return unavailable_content(failure, "Frostbite ClothTriSet uses an unverified alignment");
            }
            return source.version() && source.skip(std::uint64_t{count} * 4) && source.version() &&
                source.take(std::uint64_t{count} * 8, triangles) && source.skip(2);
        }

        /** @brief 在已核验的空 BodyInverseBindBones 和空末尾缓冲布局中定位逆绑定矩阵。 */
        bool inverse_bind_source(View remaining, std::uint64_t count, View &matrix, diagnostics::Failure &failure) {
            constexpr std::uint64_t final_fields = 1 + 60;
            const auto extent = count * 64 + 12;
            if (!count || remaining.size() < extent + final_fields) {
                return invalid_content(failure, "Frostbite cloth inverse-bind table exceeds its source");
            }
            const auto tail = remaining.last(final_fields);
            if (tail[0] != 0 || little<std::uint32_t>(tail, 1) != 1 || little<std::uint32_t>(tail, 5) != 0 ||
                little<std::uint32_t>(tail, 9) != 1 || little<std::uint32_t>(tail, 13) != 0 ||
                !std::ranges::all_of(tail.subspan(17), [](auto byte) {
                return byte == 0xff;
            })) {
                return unavailable_content(
                    failure, "Frostbite cloth has an unverified body inverse binding or final stream");
            }
            const auto record = remaining.subspan(
                remaining.size() - static_cast<std::size_t>(extent + final_fields), static_cast<std::size_t>(extent));
            if (little<std::uint32_t>(record, 0) > 1 || little<std::uint32_t>(record, 8) > 1 ||
                little<std::uint32_t>(record, 4) != count) {
                return unavailable_content(
                    failure, "Frostbite cloth triangle and inverse-bind tables have different domains");
            }
            matrix = record.subspan(12);
            return true;
        }

        float value(View bytes, std::size_t at) {
            return std::bit_cast<float>(little<std::uint32_t>(bytes, at));
        }

        asset::Vec3 point_at(View bytes, std::uint16_t index) {
            const auto at = std::size_t{index} * 16;
            return {value(bytes, at), value(bytes, at + 4), value(bytes, at + 8)};
        }

        /** @brief 恢复 ClothComputePointTransforms 的原始三角形框，供点和刚性区域变换复用。 */
        bool point_frame(View points, View triangle, asset::SceneTransform &frame, diagnostics::Failure &failure) {
            const auto a = little<std::uint16_t>(triangle, 0);
            const auto b = little<std::uint16_t>(triangle, 2);
            const auto c = little<std::uint16_t>(triangle, 4);
            if ((std::max)({a, b, c}) >= points.size() / 16) {
                return unavailable_content(
                    failure, "Frostbite wrapping uses a transform outside the cloth point triangles");
            }
            const auto first = point_at(points, a);
            const auto second = point_at(points, b);
            const auto third = point_at(points, c);
            frame = identity;
            for (std::size_t row = 0; row < 3; ++row) {
                frame[row] = second[row] - first[row];
                frame[8 + row] = third[row] - first[row];
                frame[12 + row] = (first[row] + second[row] + third[row]) / 3.0f;
            }
            const asset::Vec3 normal{frame[1] * frame[10] - frame[2] * frame[9],
                frame[2] * frame[8] - frame[0] * frame[10],
                frame[0] * frame[9] - frame[1] * frame[8]};
            const auto scale = std::hypot(frame[0], frame[1], frame[2]) / std::hypot(normal[0], normal[1], normal[2]);
            for (std::size_t row = 0; row < 3; ++row) {
                frame[4 + row] = std::isfinite(scale) ? normal[row] * scale : identity[4 + row];
            }
            return true;
        }

        /** @brief 每个 Vec3 列之前各存放一次原始序列化版本。 */
        bool cloth_affine(View bytes, asset::SceneTransform &matrix, diagnostics::Failure &failure) {
            matrix = identity;
            for (std::size_t col = 0; col < 4; ++col) {
                const auto offset = col * 16;
                if (little<std::uint32_t>(bytes, offset) > 1) {
                    return unavailable_content(failure, "Frostbite cloth matrix has an unverified column layout");
                }
                for (std::size_t row = 0; row < 3; ++row) {
                    matrix[col * 4 + row] = value(bytes, offset + 4 + row * 4);
                }
            }
            return true;
        }

        /** @brief 与原始点变换的普通输出一致，组合三角形框和逆绑定。 */
        bool point_matrix(
            View points, View triangle, View inverse, asset::SceneTransform &matrix, diagnostics::Failure &failure) {
            asset::SceneTransform frame, inverse_matrix;
            if (!point_frame(points, triangle, frame, failure) || !cloth_affine(inverse, inverse_matrix, failure)) {
                return false;
            }
            matrix = compose(frame, inverse_matrix);
            return std::ranges::all_of(matrix,
                       [](float component) {
                return std::isfinite(component);
            }) ||
                invalid_content(failure, "Frostbite cloth reference transform is non-finite");
        }

        /** @brief 同一 LOD 的顶点记录和可选单个刚性区域，均借用原始包装资源。 */
        struct WrappedLod {
            View vertices, region_triangles, region_bind;
        };

        /** @brief 沿两张同序的附加表提取区域的三角形编号和匹配的绑定矩阵。 */
        bool wrapping_regions(ClothStream &source, std::span<WrappedLod> lods, diagnostics::Failure &failure) {
            std::uint32_t count;
            if (!source.version() || !source.read(count)) {
                return false;
            }
            if (count != lods.size()) {
                return unavailable_content(failure, "Frostbite cloth wrapping has unverified rigid-region LODs");
            }
            for (auto &lod : lods) {
                std::uint32_t regions, triangles;
                if (!source.version() || !source.read(regions) || !source.read(triangles)) {
                    return false;
                }
                if (regions > 1 || (regions == 0) != (triangles == 0) || triangles > UINT16_MAX) {
                    return unavailable_content(failure, "Frostbite cloth wrapping has an unverified rigid-region set");
                }
                if (regions) {
                    std::uint32_t region_count;
                    // ClothRigidRegionSet 依次存放 RegionIds、RegionIdCounts 和 m_triangleIds。
                    if (!source.skip(4) || !source.read(region_count)) {
                        return false;
                    }
                    if (region_count != triangles) {
                        return invalid_content(failure, "Frostbite cloth rigid-region triangle counts differ");
                    }
                    if (!source.take(std::uint64_t{triangles} * 4, lod.region_triangles)) {
                        return false;
                    }
                }
            }
            if (!source.version() || !source.read(count)) {
                return false;
            }
            if (count != lods.size()) {
                return unavailable_content(failure, "Frostbite cloth wrapping has unverified region-bind LODs");
            }
            for (auto &lod : lods) {
                std::uint32_t matrices;
                if (!source.version() || !source.read(matrices) || !source.version()) {
                    return false;
                }
                if (matrices != (lod.region_triangles.empty() ? 0u : 1u)) {
                    return invalid_content(
                        failure, "Frostbite cloth rigid region does not match its source bind table");
                }
                if (matrices && !source.take(64, lod.region_bind)) {
                    return false;
                }
            }
            return true;
        }

        /** @brief 读取原始连续权重、骨骼编号和刚性区域绑定。 */
        bool wrapped_vertices(View bytes, std::vector<WrappedLod> &lods, diagnostics::Failure &failure) {
            ClothStream source(bytes, failure);
            std::uint32_t count;
            if (!source.version() || !source.read(count)) {
                return false;
            }
            if (!count || count > source.remaining().size() / 60) {
                return invalid_content(failure, "Frostbite cloth wrapping LOD count exceeds its resource");
            }
            constexpr std::array<std::uint32_t, 11> stream_layout{UINT32_MAX,
                UINT32_MAX,
                8,
                0,
                UINT32_MAX,
                UINT32_MAX,
                UINT32_MAX,
                UINT32_MAX,
                5,
                UINT32_MAX,
                UINT32_MAX};
            lods.reserve(count);
            for (std::uint32_t lod = 0; lod < count; ++lod) {
                std::uint32_t vertices, stride;
                View layout, records;
                if (!source.version() || !source.read(vertices) || !source.version() || !source.read(stride) ||
                    !source.take(44, layout)) {
                    return false;
                }
                if (!vertices || stride != 16) {
                    return unavailable_content(
                        failure, "Frostbite cloth wrapping LOD uses an unverified record layout");
                }
                for (std::size_t field = 0; field < stream_layout.size(); ++field) {
                    if (little<std::uint32_t>(layout, field * 4) != stream_layout[field]) {
                        return unavailable_content(
                            failure, "Frostbite cloth wrapping LOD uses unverified source streams");
                    }
                }
                if (!source.take(std::uint64_t{vertices} * stride, records)) {
                    return false;
                }
                lods.push_back({records, {}, {}});
            }
            if (!wrapping_regions(source, lods, failure)) {
                return false;
            }
            return source.remaining().empty() ||
                invalid_content(failure, "Frostbite cloth wrapping has undeclared trailing bytes");
        }

        /** @brief 按 ClothComputeRigidRegionTransforms 的首轮收敛路径准备区域参考变换。
         * @note 三角形框保留点程序乘逆绑定之前的源空间坐标。
         */
        bool rigid_region_matrix(const WrappedLod &lod,
            View points,
            View triangles,
            std::stop_token stop,
            asset::SceneTransform &matrix,
            diagnostics::Failure &failure) {
            asset::SceneTransform bind;
            if (!cloth_affine(lod.region_bind, bind, failure)) {
                return false;
            }
            asset::SceneTransform mean{};
            const auto count = lod.region_triangles.size() / 4;
            for (std::size_t n = 0; n < count; ++n) {
                if ((n & 4095) == 0 && stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto index = little<std::uint32_t>(lod.region_triangles, 4 * n);
                if (index >= triangles.size() / 8) {
                    return invalid_content(
                        failure, "Frostbite cloth rigid region references an absent source triangle");
                }
                asset::SceneTransform frame;
                if (!point_frame(points, triangles.subspan(std::size_t{index} * 8, 8), frame, failure)) {
                    return false;
                }
                for (std::size_t component = 0; component < mean.size(); ++component) {
                    mean[component] += frame[component];
                }
            }
            const auto reciprocal = 1.f / static_cast<float>(count);
            for (auto &component : mean) {
                component *= reciprocal;
            }
            const auto product = compose(mean, bind);
            const auto column_dot = [&](std::size_t a, std::size_t b) {
                return product[a] * product[b] + product[a + 1] * product[b + 1] + product[a + 2] * product[b + 2];
            };
            const asset::Vec3 diagonal{column_dot(0, 0), column_dot(4, 4), column_dot(8, 8)};
            const asset::Vec3 off_diagonal{column_dot(0, 4), column_dot(0, 8), column_dot(4, 8)};
            const auto squared_length = [](const asset::Vec3 &v) {
                return v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
            };
            constexpr float original_threshold = std::bit_cast<float>(0x293424dcu);
            constexpr float original_eigenvalue_floor = std::bit_cast<float>(0x3c23d70au);
            const auto diagonal_norm = squared_length(diagonal);
            if (!std::isfinite(diagonal_norm) || !(squared_length(off_diagonal) < diagonal_norm * original_threshold)) {
                return unavailable_content(
                    failure, "Frostbite cloth rigid region requires the original iterative solve");
            }
            // 原始首轮退出保持特征向量为单位矩阵，可逐列应用逆平方根。
            matrix = identity;
            for (std::size_t col = 0; col < 3; ++col) {
                const auto scale = 1.f / std::sqrt((std::max)(original_eigenvalue_floor, diagonal[col]));
                for (std::size_t row = 0; row < 3; ++row) {
                    matrix[col * 4 + row] = product[col * 4 + row] * scale;
                }
            }
            for (std::size_t row = 0; row < 3; ++row) {
                matrix[12 + row] =
                    mean[12 + row] - (matrix[row] * bind[12] + matrix[row + 4] * bind[13] + matrix[row + 8] * bind[14]);
            }
            return std::ranges::all_of(matrix,
                       [](float value) {
                return std::isfinite(value);
            }) ||
                invalid_content(failure, "Frostbite cloth rigid-region transform is non-finite");
        }

        /** @brief 按 ClothWrapping blendingMode 0 归一化原始点与刚性区域权重。 */
        bool wrap_lod(View records,
            View points,
            View triangles,
            View inverse,
            std::span<std::optional<asset::SceneTransform>> palette,
            const asset::SceneTransform *rigid,
            std::vector<asset::SceneTransform> *matrices,
            std::stop_token stop,
            diagnostics::Failure &failure) {
            const auto vertices = records.size() / 16;
            if (matrices) {
                matrices->reserve(vertices);
            }
            const auto weights = records.first(vertices * 8);
            const auto bones = records.subspan(vertices * 8);
            for (std::size_t vertex = 0; vertex < vertices; ++vertex) {
                if ((vertex & 4095) == 0 && stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto offset = vertex * 8;
                // 原始 ClothWrapping 模式 0 用第 5 个权重参与归一化。其值为零时，附加变换不影响结果。
                const auto additional = little<std::uint16_t>(weights, offset + 6) & 0x1fff;
                const auto rigid_weight = additional ? weights[offset + 4] : 0u;
                if (rigid_weight && (additional != 1 || !rigid)) {
                    return unavailable_content(
                        failure, "Frostbite cloth wrapping uses an unresolved additional transform");
                }
                unsigned total = rigid_weight;
                asset::SceneTransform blend{};
                for (std::size_t lane = 0; lane < 4; ++lane) {
                    const auto weight = weights[offset + lane];
                    if (!weight) {
                        continue;
                    }
                    const auto bone = little<std::uint16_t>(bones, offset + lane * 2);
                    if (bone >= palette.size()) {
                        return invalid_content(
                            failure, "Frostbite wrapping references a bone outside its simulation source");
                    }
                    auto &matrix = palette[bone];
                    if (!matrix &&
                        !point_matrix(points,
                            triangles.subspan(std::size_t{bone} * 8, 8),
                            inverse.subspan(std::size_t{bone} * 64, 64),
                            matrix.emplace(),
                            failure)) {
                        return false;
                    }
                    total += weight;
                    if (matrices) {
                        for (std::size_t component = 0; component < blend.size(); ++component) {
                            blend[component] += static_cast<float>(weight) * (*matrix)[component];
                        }
                    }
                }
                if (!total) {
                    return invalid_content(failure, "Frostbite cloth wrapping vertex has no source weight");
                }
                if (matrices) {
                    if (rigid_weight) {
                        for (std::size_t component = 0; component < blend.size(); ++component) {
                            blend[component] += static_cast<float>(rigid_weight) * (*rigid)[component];
                        }
                    }
                    for (auto &component : blend) {
                        component /= static_cast<float>(total);
                    }
                    matrices->push_back(blend);
                }
            }
            return true;
        }
    }

    bool cloth_reference(
        View simulation, View wrapping, std::stop_token stop, ClothReference &output, diagnostics::Failure &failure) {
        if (!std::ranges::starts_with(simulation, cloth_prefix) || !std::ranges::starts_with(wrapping, cloth_prefix)) {
            return unavailable_content(failure, "Frostbite cloth resource uses an unverified binary header");
        }
        ClothStream source(simulation.subspan(std::size(cloth_prefix)), failure);
        View points, triangles, inverse;
        std::vector<WrappedLod> lods;
        if (!point_triangles(source, points, triangles, failure) ||
            !inverse_bind_source(source.remaining(), triangles.size() / 8, inverse, failure) ||
            !wrapped_vertices(wrapping.subspan(std::size(cloth_prefix)), lods, failure)) {
            return false;
        }
        ClothReference result;
        std::vector<std::optional<asset::SceneTransform>> palette(triangles.size() / 8);
        for (std::size_t index = 0; index < lods.size(); ++index) {
            const auto &lod = lods[index];
            asset::SceneTransform rigid;
            const auto has_region = !lod.region_triangles.empty();
            if (has_region && !rigid_region_matrix(lod, points, triangles, stop, rigid, failure)) {
                return false;
            }
            if (!wrap_lod(lod.vertices,
                    points,
                    triangles,
                    inverse,
                    palette,
                    has_region ? &rigid : nullptr,
                    index == 0 ? &result.first_lod : nullptr,
                    stop,
                    failure)) {
                return false;
            }
            result.rigid_region_lods += has_region;
            result.lod_vertices.push_back(static_cast<std::uint32_t>(lod.vertices.size() / 16));
        }
        result.used_bones = static_cast<std::size_t>(std::ranges::count_if(palette, [](const auto &matrix) {
            return matrix.has_value();
        }));
        output = std::move(result);
        return true;
    }
}
