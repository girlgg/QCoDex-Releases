#include "world_deformation.hpp"
#include "feature_layouts.hpp"
#include "geometry.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/serialization/cbor.hpp>

namespace qcodex::asset_readers::ff25::native {
    namespace spline_source {
        struct SnapshotV3 {
            SnapshotV2 data;
            SplineRecipe recipe;
        };
        bool read(const asset::ProviderPayload &payload, Snapshot &output, diagnostics::Failure &failure) {
            if (payload.provider_id != "native" || payload.format != "ff25.spline_mesh" ||
                (payload.version != 2u && payload.version != 3u)) {
                failure = {"invalid_content", "Spline reference requires its retained native frame source"};
                return false;
            }
            constexpr glz::opts options{.format = glz::CBOR,
                .error_on_unknown_keys = false,
                .skip_null_members = false,
                .error_on_missing_keys = true};
            SnapshotV2 candidate;
            std::optional<SplineRecipe> recipe;
            if (payload.version == 2u) {
                const auto error = glz::read<options>(candidate, payload.bytes);
                if (error || error.count != payload.bytes.size()) {
                    failure = {"invalid_content", "Invalid retained spline reference source"};
                    return false;
                }
            } else {
                SnapshotV3 frozen;
                const auto error = glz::read<options>(frozen, payload.bytes);
                if (error || error.count != payload.bytes.size()) {
                    failure = {"invalid_content", "Invalid retained spline reference source or layout"};
                    return false;
                }
                candidate = std::move(frozen.data);
                recipe = frozen.recipe;
            }
            output = {std::move(candidate), std::move(recipe)};
            return true;
        }
        bool retain(const Snapshot &source, asset::ProviderPayload &output, diagnostics::Failure &failure) {
            fastfile::Bytes wire;
            const auto &stable = static_cast<const SnapshotV2 &>(source);
            const auto error = source.recipe ? glz::write_cbor(SnapshotV3{stable, *source.recipe}, wire)
                                             : glz::write_cbor(stable, wire);
            if (error) {
                failure = {"invalid_content", glz::format_error(error, wire)};
                return false;
            }
            output = {"native", "ff25.spline_mesh", source.recipe ? 3u : 2u, std::move(wire)};
            return true;
        }
    }
    namespace curve_archive {
        /** @brief spline派生网格保留原网格和全部实际消费的量化输入。 */
        struct SplineMesh {
            serialization::Binary source_mesh;
            instance_pose::SplinePlacement source;
        };

        /** @brief 参考曲线的提供方私有证据；source_mesh为原ff25.mesh/1完整CBOR。 */
        struct ProceduralRestMesh {
            serialization::Binary source_mesh;
            instance_pose::ProceduralPlacement source;
        };
    }
    bool curve_material_source(const asset::MeshData &mesh, geometry::MeshSnapshot &output) {
        const auto &payload = mesh.payload;
        if (payload.provider_id != "native") {
            return false;
        }
        diagnostics::Failure failure;
        serialization::Binary original;
        if (payload.version == 1u) {
            constexpr glz::opts options{.format = glz::CBOR,
                .error_on_unknown_keys = false,
                .skip_null_members = false,
                .error_on_missing_keys = true};
            const auto unpack = [&](auto &snapshot) {
                const auto error = glz::read<options>(snapshot, payload.bytes);
                if (error || error.count != payload.bytes.size()) {
                    return false;
                }
                original = std::move(snapshot.source_mesh);
                return true;
            };
            if (payload.format == "ff25.spline_mesh") {
                curve_archive::SplineMesh spline;
                if (!unpack(spline)) {
                    return false;
                }
            } else if (payload.format == "ff25.procedural_rest_mesh") {
                curve_archive::ProceduralRestMesh procedural;
                if (!unpack(procedural)) {
                    return false;
                }
            } else {
                return false;
            }
        } else {
            spline_source::Snapshot spline;
            if (!spline_source::read(payload, spline, failure) ||
                spline.generated_qtangents.size() != mesh.positions.size()) {
                return false;
            }
            original = std::move(spline.source_mesh);
        }
        geometry::MeshSnapshot source;
        if (mesh.base_mesh) {
            if (!original.bytes.empty() || !geometry::read_mesh_snapshot(mesh.base_mesh->payload, source, failure)) {
                return false;
            }
        } else if (!geometry::read_mesh_snapshot(
                       {"native", "ff25.mesh", 1u, std::move(original.bytes)}, source, failure)) {
            return false;
        }
        const auto *indices = std::get_if<geometry::ParsedIndices>(&source.native_indices);
        if (!indices ||
            !geometry::validate_source_indices(*indices, mesh.base_mesh ? *mesh.base_mesh : mesh, failure) ||
            !geometry::validate_native_vertices(
                source.native_vertex_inputs, geometry::index_layout(*indices), mesh.positions.size(), failure)) {
            return false;
        }
        output = std::move(source);
        return true;
    }

    namespace {
        bool unit(asset::Vec3 &v) {
            const auto length = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
            if (!std::isfinite(length) || length <= 0) {
                return false;
            }
            for (auto &lane : v) {
                lane /= length;
            }
            return true;
        }
        using Matrix = std::array<asset::Vec3, 3>;
        asset::Vec3 cross(const asset::Vec3 &a, const asset::Vec3 &b) {
            return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
        }
        asset::Vec3 rotate(const Matrix &m, const asset::Vec3 &v) {
            asset::Vec3 result;
            for (std::size_t a = 0; a < 3; ++a) {
                result[a] = std::fma(v[2], m[a][2], std::fma(v[1], m[a][1], v[0] * m[a][0]));
            }
            return result;
        }
        asset::Vec3 transpose_rotate(const Matrix &m, const asset::Vec3 &v) {
            asset::Vec3 result;
            for (std::size_t a = 0; a < 3; ++a) {
                result[a] = std::fma(v[2], m[2][a], std::fma(v[1], m[1][a], v[0] * m[0][a]));
            }
            return result;
        }
        /** @brief 按原计算的每步 binary32 边界求值；不允许编译器把独立加乘重结合为 FMA。 */
        float spline_add(float a, float b) {
            volatile float value = a + b;
            return value;
        }
        float spline_subtract(float a, float b) {
            volatile float value = a - b;
            return value;
        }
        float spline_multiply(float a, float b) {
            volatile float value = a * b;
            return value;
        }
        float spline_divide(float a, float b) {
            volatile float value = a / b;
            return value;
        }
        /** @brief 原 Rsqrt 的有限 binary32 参考求值；不是原 GPU intrinsic 的逐位观测。 */
        bool spline_inverse_root(float value, float &output, diagnostics::Failure &failure) {
            if (!std::isfinite(value) || value <= 0.f) {
                failure = {"invalid_geometry", "Spline frame leaves its positive finite inverse-root domain"};
                return false;
            }
            const auto root = std::sqrt(value);
            const auto inverse = spline_divide(1.f, root);
            if (!std::isfinite(inverse)) {
                failure = {"invalid_geometry", "Spline frame inverse root is not finite"};
                return false;
            }
            output = inverse;
            return true;
        }
        /** @brief 解原10/10/9 quaternion 字为原 N/T；保留原最大分量、手性和运算次序。 */
        void spline_decode_native_frame(
            std::uint32_t packed, asset::Vec3 &normal, asset::Vec4 &tangent, bool source_compute = false) {
            constexpr auto ten = std::bit_cast<float>(0x3ab53240u);
            constexpr auto nine = std::bit_cast<float>(0x3b355fa3u);
            constexpr auto half_root = std::bit_cast<float>(0x3f3504f3u);
            const auto x = spline_subtract(spline_multiply(float(packed & 1023u), ten), half_root);
            const auto y = spline_subtract(spline_multiply(float((packed >> 10u) & 1023u), ten), half_root);
            const auto z = spline_subtract(spline_multiply(float((packed >> 20u) & 511u), nine), half_root);
            const auto squared =
                spline_add(spline_add(spline_multiply(x, x), spline_multiply(y, y)), spline_multiply(z, z));
            const auto missing = std::sqrt(spline_subtract(1.f, std::clamp(squared, 0.f, 1.f)));
            asset::Vec4 q;
            switch (packed >> 30u) {
            case 0:
                q = {missing, x, y, z};
                break;
            case 1:
                q = {x, missing, y, z};
                break;
            case 2:
                q = {x, y, missing, z};
                break;
            default:
                q = {x, y, z, missing};
                break;
            }
            const auto twice_x = spline_multiply(q[0], 2.f);
            const auto twice_y = spline_multiply(q[1], 2.f);
            const auto tx = spline_subtract(spline_subtract(1.f, spline_multiply(twice_y, q[1])),
                spline_multiply(spline_multiply(q[2], q[2]), 2.f));
            const auto ty = spline_multiply(spline_add(spline_multiply(q[3], q[2]), spline_multiply(q[1], q[0])), 2.f);
            const auto tz = spline_subtract(spline_multiply(q[2], twice_x), spline_multiply(q[3], twice_y));
            const auto nx = spline_multiply(spline_add(spline_multiply(q[3], q[1]), spline_multiply(q[2], q[0])), 2.f);
            const auto ny = spline_subtract(spline_multiply(twice_y, q[2]), spline_multiply(q[3], twice_x));
            const auto nz =
                spline_subtract(spline_subtract(1.f, spline_multiply(twice_x, q[0])), spline_multiply(twice_y, q[1]));
            normal = {nx, ny, nz};
            tangent = {source_compute ? spline_subtract(spline_subtract(1.f, spline_multiply(twice_y, q[1])),
                                            spline_multiply(spline_multiply(q[2], 2.f), q[2]))
                                      : tx,
                ty,
                tz,
                (packed & 0x20000000u) ? -1.f : 1.f};
        }
        /** @brief 38c9原矩阵四分支与截断量化；输入必须是未 normalize 的实际投影 N/T。
         * @note 采用明确的有序 binary32 / scalar sqrt 参考精度，不声明与原 GPU Rsqrt、FMA 或 packed 页逐字相同。
         */
        bool spline_pack_native_frame(const asset::Vec3 &normal,
            const asset::Vec3 &tangent,
            float handedness,
            std::uint32_t &output,
            diagnostics::Failure &failure) {
            if (!std::ranges::all_of(normal,
                    [](float value) {
                return std::isfinite(value);
            }) ||
                !std::ranges::all_of(tangent,
                    [](float value) {
                return std::isfinite(value);
            }) ||
                !std::isfinite(handedness)) {
                failure = {"invalid_geometry", "Spline frame projection is not finite"};
                return false;
            }
            const auto [nx, ny, nz] = normal;
            const auto [tx, ty, tz] = tangent;
            const auto bx = spline_subtract(spline_multiply(tz, ny), spline_multiply(ty, nz));
            const auto by = spline_subtract(spline_multiply(tx, nz), spline_multiply(tz, nx));
            const auto bz = spline_subtract(spline_multiply(ty, nx), spline_multiply(tx, ny));
            const auto trace = spline_add(spline_add(tx, nz), by);
            asset::Vec4 q;
            float radicand;
            if (trace > 0.f) {
                radicand = spline_add(trace, 1.f);
                q = {spline_subtract(bz, ny), spline_subtract(nx, tz), spline_subtract(ty, bx), radicand};
            } else if (tx > by && tx > nz) {
                radicand = spline_subtract(spline_add(spline_subtract(1.f, nz), tx), by);
                q = {radicand, spline_add(bx, ty), spline_add(tz, nx), spline_subtract(bz, ny)};
            } else if (by > nz) {
                radicand = spline_add(spline_subtract(spline_subtract(1.f, nz), tx), by);
                q = {spline_add(bx, ty), radicand, spline_add(bz, ny), spline_subtract(nx, tz)};
            } else {
                radicand = spline_subtract(spline_subtract(spline_add(nz, 1.f), tx), by);
                q = {spline_add(tz, nx), spline_add(bz, ny), radicand, spline_subtract(ty, bx)};
            }
            float inverse;
            if (!spline_inverse_root(radicand, inverse, failure)) {
                return false;
            }
            const auto factor = spline_multiply(inverse, .5f);
            for (auto &component : q) {
                component = spline_multiply(factor, component);
                if (!std::isfinite(component)) {
                    failure = {"invalid_geometry", "Spline frame quaternion is not finite"};
                    return false;
                }
            }
            const auto x = std::abs(q[0]), y = std::abs(q[1]), z = std::abs(q[2]);
            float ordinal;
            if (z < x || z < y) {
                if (y < x) {
                    ordinal = q[0] < 0.f ? 1.f : 0.f;
                } else {
                    ordinal = q[1] < 0.f ? 3.f : 2.f;
                }
            } else {
                ordinal = q[2] < 0.f ? 5.f : 4.f;
            }
            auto largest = static_cast<std::uint32_t>(spline_multiply(ordinal, .5f));
            if (std::abs(q[3]) > std::max(x, std::max(y, z))) {
                largest = 3u;
            }
            const auto a = largest == 0 ? q[1] : q[0];
            const auto b = largest == 0 ? q[2] : q[1];
            const auto c = largest == 0 ? q[3] : q[2];
            const auto d = largest == 0 ? q[0] : q[3];
            const auto second = largest == 1 ? c : b;
            const auto third = largest == 1 ? d : c;
            const auto other = largest == 1 ? b : d;
            const auto last = largest == 2 ? other : third;
            constexpr auto root_two = std::bit_cast<float>(0x3fb504f3u);
            const auto sign = (largest == 2 ? third : other) > 0.f ? root_two : -root_two;
            const auto quantize = [&](float component, float scale) {
                const auto shifted = spline_add(spline_multiply(component, sign), 1.f);
                const auto value = std::clamp(spline_multiply(shifted, .5f), 0.f, 1.f);
                return static_cast<std::uint32_t>(spline_multiply(value, scale));
            };
            output = quantize(a, 1023.f) | (quantize(second, 1023.f) << 10u) | (quantize(last, 511.f) << 20u) |
                (handedness > 0.f ? 0u : 0x20000000u) | (largest << 30u);
            return true;
        }

        /** @brief 原 Dot3 的明确 binary32 参考展开；不声称硬件 dot 的累加精度逐位一致。 */
        float spline_dot3(const asset::Vec3 &a, const asset::Vec3 &b) {
            return spline_add(
                spline_add(spline_multiply(a[0], b[0]), spline_multiply(a[1], b[1])), spline_multiply(a[2], b[2]));
        }
        float spline_dot4(const asset::Vec4 &a, const asset::Vec4 &b) {
            return spline_add(spline_add(spline_add(spline_multiply(a[0], b[0]), spline_multiply(a[1], b[1])),
                                  spline_multiply(a[2], b[2])),
                spline_multiply(a[3], b[3]));
        }
        asset::Vec3 spline_cross(const asset::Vec3 &a, const asset::Vec3 &b) {
            return {spline_subtract(spline_multiply(a[1], b[2]), spline_multiply(a[2], b[1])),
                spline_subtract(spline_multiply(a[2], b[0]), spline_multiply(a[0], b[2])),
                spline_subtract(spline_multiply(a[0], b[1]), spline_multiply(a[1], b[0]))};
        }
        bool spline_unit(asset::Vec3 &value, bool inverse_root, diagnostics::Failure &failure) {
            const auto squared = spline_dot3(value, value);
            float factor;
            if (inverse_root) {
                if (!spline_inverse_root(squared, factor, failure)) {
                    return false;
                }
            } else {
                if (!std::isfinite(squared) || squared <= 0.f) {
                    failure = {"invalid_geometry", "Spline reference cross product is degenerate"};
                    return false;
                }
                factor = spline_divide(1.f, std::sqrt(squared));
            }
            for (auto &component : value) {
                component = spline_multiply(component, factor);
            }
            return true;
        }
        /** @brief 原 orientation 的稀疏三行；保留自身实际两个/三个输入的 FMA 次序。 */
        asset::Vec3 spline_reference_orient(const Matrix &m, const asset::Vec3 &v) {
            return {std::fma(v[2], m[0][2], std::fma(v[1], m[0][1], spline_multiply(v[0], m[0][0]))),
                std::fma(v[1], m[1][1], spline_multiply(v[0], m[1][0])),
                std::fma(v[2], m[2][2], spline_multiply(v[0], m[2][0]))};
        }
        /** @brief 原密集矩阵的三个有序乘加；transpose对应原recipe输出矩阵方向。 */
        asset::Vec3 spline_reference_rotate(const Matrix &m, const asset::Vec3 &v, bool transpose) {
            asset::Vec3 result;
            for (std::size_t axis = 0; axis < 3; ++axis) {
                result[axis] = transpose
                    ? std::fma(v[2], m[2][axis], std::fma(v[1], m[1][axis], spline_multiply(v[0], m[0][axis])))
                    : std::fma(v[2], m[axis][2], std::fma(v[1], m[axis][1], spline_multiply(v[0], m[axis][0])));
            }
            return result;
        }
        /** @brief 原 spline 的独立 quaternion 编码：largest0/1 的后两项次序不能借普通模型编码。 */
        asset::Vec4 spline_reference_quaternion(float a, float b, float c, std::uint32_t largest) {
            const auto squared = spline_dot3({a, b, c}, {a, b, c});
            const auto missing = squared > 1.f ? 0.f : std::sqrt(spline_subtract(1.f, squared));
            switch (largest) {
            case 0:
                return {missing, a, c, b};
            case 1:
                return {a, missing, c, b};
            case 2:
                return {a, b, missing, c};
            default:
                return {a, b, c, missing};
            }
        }
        asset::Vec4 spline_reference_quaternion32(std::uint32_t packed, const SplineRecipe &recipe) {
            constexpr auto root_half = std::bit_cast<float>(0x3f3504f3u);
            const auto lane = [&](std::uint32_t shift) {
                const auto ratio = spline_divide(
                    float((packed >> shift) & recipe.reference_mask), static_cast<float>(recipe.reference_divisor));
                return spline_multiply(spline_subtract(spline_multiply(ratio, 2.f), 1.f), root_half);
            };
            return spline_reference_quaternion(lane(recipe.reference_shifts[0]),
                lane(recipe.reference_shifts[1]),
                lane(recipe.reference_shifts[2]),
                packed & recipe.reference_slot_mask);
        }
        /** @brief 原 segment quaternion 的矩阵各节点，不合并独立乘加。 */
        Matrix spline_reference_matrix(const asset::Vec4 &q) {
            const auto x = spline_multiply(q[0], 2.f);
            const auto y = spline_multiply(q[1], 2.f);
            const auto z = spline_multiply(q[2], 2.f);
            const auto xx = spline_multiply(q[0], x), xy = spline_multiply(q[1], x), xz = spline_multiply(x, q[2]),
                       xw = spline_multiply(x, q[3]);
            const auto yy = spline_multiply(q[1], y), yz = spline_multiply(q[2], y), yw = spline_multiply(y, q[3]);
            const auto zz = spline_multiply(q[2], z), zw = spline_multiply(q[3], z);
            return {{{spline_subtract(1.f, spline_add(yy, zz)), spline_subtract(xy, zw), spline_add(xz, yw)},
                {spline_add(xy, zw), spline_subtract(1.f, spline_add(xx, zz)), spline_subtract(yz, xw)},
                {spline_subtract(xz, yw), spline_add(yz, xw), spline_subtract(1.f, spline_add(xx, yy))}}};
        }

        Matrix quaternion_matrix(const asset::Vec4 &q) {
            const auto [x, y, z, w] = q;
            const auto twice_x = x * 2, twice_y = y * 2, twice_z = z * 2;
            const auto xx = x * twice_x, xy = y * twice_x, xz = z * twice_x, xw = w * twice_x;
            const auto yy = y * twice_y, yz = z * twice_y, yw = w * twice_y;
            const auto zz = z * twice_z, zw = w * twice_z;
            return {{{1 - (yy + zz), xy - zw, xz + yw},
                {xy + zw, 1 - (xx + zz), yz - xw},
                {xz - yw, yz + xw, 1 - (xx + yy)}}};
        }
        asset::Vec4 spline_quaternion(float a, float b, float c, std::uint32_t largest) {
            const auto sum = a * a + b * b + c * c;
            const auto missing = std::sqrt(std::max(0.f, 1 - sum));
            // 此编码的largest=0/1分支交换后两项，不能套用模型qtangent的布局。
            switch (largest) {
            case 0:
                return {missing, a, c, b};
            case 1:
                return {a, missing, c, b};
            case 2:
                return {a, b, missing, c};
            default:
                return {a, b, c, missing};
            }
        }
        asset::Vec4 spline_quaternion32(std::uint32_t packed, const SplineRecipe &recipe) {
            constexpr auto root_half = std::bit_cast<float>(0x3f3504f3u);
            const auto lane = [&](std::uint32_t shift) {
                return (float((packed >> shift) & recipe.reference_mask) /
                               static_cast<float>(recipe.reference_divisor) * 2 -
                           1) *
                    root_half;
            };
            return spline_quaternion(lane(recipe.reference_shifts[0]),
                lane(recipe.reference_shifts[1]),
                lane(recipe.reference_shifts[2]),
                packed & recipe.reference_slot_mask);
        }
        /// @brief 解码归档 v2 时使用的固定样条配方。当前盘面配方由来源配置传入。
        constexpr SplineRecipe legacy_spline_recipe{.placement_size = 20,
            .bounds_size = 24,
            .segment_size = 88,
            .bounds_center = 0,
            .bounds_extent = 12,
            .segment_translation = 48,
            .fixed_angles = {0, 0, 0x80000000},
            .segment_count = {16, 18, 63},
            .orientation = {4, 22, 7},
            .axial_scale = {0, 11, 1048575},
            .axial_offset = {12, 0, 1048575},
            .distance_start = {60, 0, 1048575},
            .distance_length = {4, 0, 1048575},
            .reference_first = {68, 0, UINT32_MAX},
            .reference_last = {72, 0, UINT32_MAX},
            .rotation_slot = {76, 0, 3},
            .center = {{{4, 20, 63},
                {4, 26, 31},
                {8, 19, 31},
                {8, 0, 524287},
                {0, 16, 65535},
                {12, 0, 65535},
                {12, 16, 65535},
                {16, 0, 65535},
                {16, 16, 65535},
                {80, 0, 65535},
                {20, 0, 65535},
                {80, 16, 65535}}},
            .derivative = {{{20, 16, 65535},
                {24, 0, 65535},
                {24, 16, 65535},
                {28, 0, 131071},
                {32, 16, 65535},
                {32, 0, 65535},
                {36, 0, 1048575},
                {40, 0, 1048575},
                {44, 0, 262143}}},
            .twist = {{{64, 0, 65535}, {64, 16, 65535}, {84, 0, 65535}, {84, 16, 65535}}},
            .rotation = {{{76, 2, 32767}, {76, 17, 32767}, {0, 0, 65535}}},
            .rotation_divisors = {32766, 32766, 65534},
            .reference_shifts = {2, 12, 22},
            .reference_mask = 1023,
            .reference_slot_mask = 3,
            .reference_divisor = 1022};

        /// @brief 从一个范围已核验的盘面字提取连续低位。
        bool spline_word(
            fastfile::ByteSpan bytes, SplineBits field, std::uint32_t &output, diagnostics::Failure &failure) {
            if (field.shift >= 32 || !field.mask || field.mask > (UINT32_MAX >> field.shift)) {
                failure = {"invalid_content", "Spline source bit field exceeds a physical word"};
                return false;
            }
            std::uint32_t value;
            if (!geometry::u32(bytes, field.offset, value, failure)) {
                return false;
            }
            output = (value >> field.shift) & field.mask;
            return true;
        }
        /** @brief 单个已解包88B段；系数和方向保持当前原生消费者的独立量化规则。 */
        struct SplineSegment {
            float start = 0, length = 0;
            std::array<asset::Vec3, 4> center;
            std::array<asset::Vec3, 3> derivative;
            std::array<float, 4> twist;
            asset::Vec4 reference_first, reference_last;
            Matrix rotation;
            asset::Vec3 translation;
        };
    }
    bool procedural_rest_geometry(const instance_pose::ProceduralPlacement &source,
        const FeatureRecord &layout,
        asset::MeshData &mesh,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        const auto &original_mesh = mesh.base_mesh ? *mesh.base_mesh : mesh;
        const auto &wire_layout = layout.wire;
        if (source.row.bytes.size() != wire_layout.size || !source.index ||
            original_mesh.payload.provider_id != "native" || original_mesh.payload.format != "ff25.mesh" ||
            original_mesh.payload.version != 1) {
            failure = {"invalid_content", "Procedural reference geometry requires its original row and native mesh"};
            return false;
        }
        std::array<asset::Vec3, 4> points;
        asset::Vec3 up;
        float radius, coefficient;
        const auto controls = wire_layout.at("control_points");
        const auto axis = wire_layout.at("transverse_axis");
        for (std::size_t n = 0; n < 4; ++n) {
            for (std::size_t a = 0; a < 3; ++a) {
                if (!geometry::f32(source.row.bytes,
                        controls + (n * points[n].size() + a) * sizeof(float),
                        points[n][a],
                        failure) ||
                    !std::isfinite(points[n][a])) {
                    failure = {"invalid_content", "Procedural curve control point is not finite"};
                    return false;
                }
            }
        }
        for (std::size_t a = 0; a < 3; ++a) {
            if (!geometry::f32(source.row.bytes, axis + a * sizeof(float), up[a], failure) || !std::isfinite(up[a])) {
                failure = {"invalid_content", "Procedural curve transverse axis is not finite"};
                return false;
            }
        }
        if (!geometry::f32(source.row.bytes, wire_layout.at("radius"), radius, failure) ||
            !geometry::f32(source.row.bytes, wire_layout.at("coefficient"), coefficient, failure) ||
            !std::isfinite(radius) || radius <= 0 || !std::isfinite(coefficient)) {
            failure = {"invalid_content", "Procedural curve radius or coefficient is invalid"};
            return false;
        }
        auto positions = original_mesh.positions;
        std::vector<asset::Vec3> normals;
        normals.reserve(positions.size());
        // MP/SP当前vertex_deform_pass的96B分支：曲线、导数和横截面均来自原始行。
        // 此处取静态参考形状；不把相机投影常量或逐帧风常量伪装成文件内输入。
        for (std::size_t n = 0; n < positions.size(); ++n) {
            if ((n & 1023) == 0 && stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto original = positions[n];
            const auto t = std::clamp(original[0], 0.f, 1.f);
            const auto t2 = t * t;
            const auto t3 = t2 * t;
            const std::array weights{coefficient * (-t + 2 * t2 - t3),
                1 + (coefficient - 3) * t2 + (2 - coefficient) * t3,
                coefficient * t + (3 - 2 * coefficient) * t2 + (coefficient - 2) * t3,
                coefficient * (t3 - t2)};
            const std::array derivatives{coefficient * (-1 + 4 * t - 3 * t2),
                2 * (coefficient - 3) * t + 3 * (2 - coefficient) * t2,
                coefficient + 2 * (3 - 2 * coefficient) * t + 3 * (coefficient - 2) * t2,
                coefficient * (-2 * t + 3 * t2)};
            asset::Vec3 center{}, direction{};
            for (std::size_t i = 0; i < 4; ++i) {
                for (std::size_t a = 0; a < 3; ++a) {
                    center[a] += points[i][a] * weights[i];
                    direction[a] += points[i][a] * derivatives[i];
                }
            }
            if (!unit(direction)) {
                failure = {"invalid_geometry", "Procedural curve has a degenerate derivative"};
                return false;
            }
            const asset::Vec3 side{direction[1] * up[2] - direction[2] * up[1],
                direction[2] * up[0] - direction[0] * up[2],
                direction[0] * up[1] - direction[1] * up[0]};
            asset::Vec3 normal;
            for (std::size_t a = 0; a < 3; ++a) {
                normal[a] = original[1] * up[a] + original[2] * side[a];
                positions[n][a] = center[a] + radius * normal[a];
                if (!std::isfinite(positions[n][a])) {
                    failure = {"invalid_geometry", "Procedural reference position is not finite"};
                    return false;
                }
            }
            if (!unit(normal)) {
                failure = {"invalid_geometry", "Procedural curve has a degenerate transverse normal"};
                return false;
            }
            normals.push_back(normal);
        }
        curve_archive::ProceduralRestMesh snapshot{
            {mesh.base_mesh ? fastfile::Bytes{} : original_mesh.payload.bytes}, source};
        fastfile::Bytes wire;
        if (const auto error = glz::write_cbor(snapshot, wire)) {
            failure = {"invalid_content", glz::format_error(error, wire)};
            return false;
        }
        mesh.positions = std::move(positions);
        mesh.normals = std::move(normals);
        mesh.tangents.reset();
        mesh.payload = {"native", "ff25.procedural_rest_mesh", 1, std::move(wire)};
        return true;
    }
    bool spline_geometry(const instance_pose::SplinePlacement &source,
        asset::MeshData &mesh,
        diagnostics::Failure &failure,
        std::stop_token stop,
        bool packed_frame_reference,
        const SplineRecipe *recipe) {
        const auto &original_mesh = mesh.base_mesh ? *mesh.base_mesh : mesh;
        const auto &layout = recipe ? *recipe : legacy_spline_recipe;
        if (source.row.bytes.size() != layout.placement_size || source.bounds.bytes.size() != layout.bounds_size ||
            source.global_values.bytes.size() != 16 || source.global_coefficients.bytes.size() != 216 ||
            !layout.segment_size || source.segments.bytes.empty() ||
            source.segments.bytes.size() % layout.segment_size || original_mesh.payload.provider_id != "native" ||
            original_mesh.payload.format != "ff25.mesh" || original_mesh.payload.version != 1 ||
            !original_mesh.normals || original_mesh.normals->size() != original_mesh.positions.size()) {
            failure = {"invalid_content", "Spline geometry requires its original declarations and native mesh"};
            return false;
        }
        if (!layout.reference_divisor || layout.reference_slot_mask > 3 || layout.rotation_slot.mask > 3 ||
            !std::ranges::all_of(layout.rotation_divisors,
                [](std::uint32_t value) {
            return value != 0;
        }) ||
            !std::ranges::all_of(layout.reference_shifts, [](std::uint32_t shift) {
            return shift < 32;
        })) {
            failure = {"invalid_content", "Spline source orientation has invalid packing"};
            return false;
        }
        std::uint32_t fixed, segment_count, orientation_kind, scale_word, offset_word;
        if (!spline_word(source.row.bytes, layout.fixed_angles, fixed, failure) ||
            !spline_word(source.row.bytes, layout.segment_count, segment_count, failure) ||
            !spline_word(source.row.bytes, layout.orientation, orientation_kind, failure) ||
            !spline_word(source.row.bytes, layout.axial_scale, scale_word, failure) ||
            !spline_word(source.row.bytes, layout.axial_offset, offset_word, failure)) {
            return false;
        }
        const bool fixed_reference = fixed != 0;
        if (packed_frame_reference && fixed_reference) {
            failure = {"semantic_unknown", "Spline packed-frame reference has not qualified the fixed-angle recipe"};
            return false;
        }
        if (source.reference_angles.bytes.size() != (fixed_reference ? 16 : 0) ||
            source.segments.bytes.size() / layout.segment_size != segment_count) {
            failure = {"invalid_content", "Spline reference branch or segment count differs from its source"};
            return false;
        }
        const auto read_floats = [&](fastfile::ByteSpan bytes, std::span<float> values, std::size_t offset = 0) {
            for (std::size_t n = 0; n < values.size(); ++n) {
                if (!geometry::f32(bytes, offset + n * 4, values[n], failure) || !std::isfinite(values[n])) {
                    failure = {"invalid_content", "Spline input coefficient is not finite"};
                    return false;
                }
            }
            return true;
        };
        std::array<float, 54> globals;
        std::array<float, 4> values;
        std::array<float, 6> bounds;
        if (!read_floats(source.global_coefficients.bytes, globals) ||
            !read_floats(source.global_values.bytes, values) ||
            !read_floats(source.bounds.bytes, std::span(bounds).first<3>(), layout.bounds_center) ||
            !read_floats(source.bounds.bytes, std::span(bounds).last<3>(), layout.bounds_extent)) {
            return false;
        }
        const auto extent = std::max({bounds[3], bounds[4], bounds[5]});
        if (bounds[3] < 0 || bounds[4] < 0 || bounds[5] < 0 || extent <= 0) {
            failure = {"invalid_geometry", "Spline output quantization bounds are invalid"};
            return false;
        }
        const auto inverse_extent = 1.f / extent;
        constexpr auto near_zero = std::bit_cast<float>(0xb33bbd2eu);
        constexpr auto near_zero_twice = std::bit_cast<float>(0xb3bbbd2eu);
        Matrix orientation{{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
        switch (orientation_kind) {
        case 1:
            orientation = {{{-1, near_zero_twice, 0}, {-near_zero_twice, -1, 0}, {0, 0, 1}}};
            break;
        case 2:
            orientation = {{{near_zero, 1, 0}, {-1, near_zero, 0}, {0, 0, 1}}};
            break;
        case 3:
            orientation = {{{near_zero, -1, 0}, {1, near_zero, 0}, {0, 0, 1}}};
            break;
        case 4:
            orientation = {{{near_zero, 0, 1}, {0, 1, 0}, {-1, 0, near_zero}}};
            break;
        case 5:
            orientation = {{{near_zero, 0, -1}, {0, 1, 0}, {1, 0, near_zero}}};
            break;
        default:
            break;
        }
        asset::Vec3 fixed_up{};
        if (fixed_reference) {
            std::array<float, 3> angles;
            if (!read_floats(source.reference_angles.bytes, angles)) {
                return false;
            }
            constexpr auto radians = std::bit_cast<float>(0x3c8efa35u);
            const auto pitch = angles[0] * radians;
            const auto yaw = angles[1] * radians;
            const auto roll = angles[2] * radians;
            fixed_up = {std::cos(yaw) * std::sin(pitch) * std::cos(roll) + std::sin(yaw) * std::sin(roll),
                std::sin(yaw) * std::sin(pitch) * std::cos(roll) - std::cos(yaw) * std::sin(roll),
                std::cos(pitch) * std::cos(roll)};
        }
        std::vector<SplineSegment> segments;
        segments.reserve(segment_count);
        for (std::size_t n = 0; n < segment_count; ++n) {
            const auto raw =
                fastfile::ByteSpan(source.segments.bytes).subspan(n * layout.segment_size, layout.segment_size);
            const auto read_words = [&](const auto &fields, auto &values) {
                for (std::size_t i = 0; i < fields.size(); ++i) {
                    if (!spline_word(raw, fields[i], values[i], failure)) {
                        return false;
                    }
                }
                return true;
            };
            std::array<std::uint32_t, 12> center;
            std::array<std::uint32_t, 9> derivative;
            std::array<std::uint32_t, 4> twist;
            std::array<std::uint32_t, 3> rotation;
            std::uint32_t start, length, reference_first, reference_last, rotation_slot;
            if (!read_words(layout.center, center) || !read_words(layout.derivative, derivative) ||
                !read_words(layout.twist, twist) || !read_words(layout.rotation, rotation) ||
                !spline_word(raw, layout.distance_start, start, failure) ||
                !spline_word(raw, layout.distance_length, length, failure) ||
                !spline_word(raw, layout.reference_first, reference_first, failure) ||
                !spline_word(raw, layout.reference_last, reference_last, failure) ||
                !spline_word(raw, layout.rotation_slot, rotation_slot, failure)) {
                return false;
            }
            const auto parameter = [&](std::uint32_t word, std::uint32_t mask, std::size_t global) {
                if (packed_frame_reference) {
                    const auto value = spline_divide(float(word), float(mask));
                    return spline_add(globals[global], spline_multiply(value, globals[global + 1]));
                }
                const auto value = float(word) / float(mask);
                return globals[global] + value * globals[global + 1];
            };
            SplineSegment segment;
            segment.start = float(start) / float(layout.distance_start.mask) * globals[2];
            segment.length = float(length) / float(layout.distance_length.mask) * globals[3];
            if (packed_frame_reference) {
                segment.start =
                    spline_multiply(spline_divide(float(start), float(layout.distance_start.mask)), globals[2]);
                segment.length =
                    spline_multiply(spline_divide(float(length), float(layout.distance_length.mask)), globals[3]);
            }
            if (!std::isfinite(segment.start) || !std::isfinite(segment.length) || segment.length <= 0) {
                failure = {"invalid_geometry", "Spline segment has an invalid source distance range"};
                return false;
            }
            for (std::size_t i = 0; i < layout.center.size(); ++i) {
                segment.center[i / 3][i % 3] = parameter(center[i], layout.center[i].mask, 4 + i * 2);
            }
            for (std::size_t i = 0; i < layout.derivative.size(); ++i) {
                segment.derivative[i / 3][i % 3] = parameter(derivative[i], layout.derivative[i].mask, 28 + i * 2);
            }
            for (std::size_t i = 0; i < layout.twist.size(); ++i) {
                segment.twist[i] = parameter(twist[i], layout.twist[i].mask, 46 + i * 2);
            }
            segment.reference_first = spline_quaternion32(reference_first, layout);
            segment.reference_last = spline_quaternion32(reference_last, layout);
            constexpr auto root_half = std::bit_cast<float>(0x3f3504f3u);
            const auto rotation_component = [&](std::size_t axis) {
                return (float(rotation[axis]) / float(layout.rotation_divisors[axis]) * 2 - 1) * root_half;
            };
            segment.rotation = quaternion_matrix(
                spline_quaternion(rotation_component(0), rotation_component(1), rotation_component(2), rotation_slot));
            if (packed_frame_reference) {
                segment.reference_first = spline_reference_quaternion32(reference_first, layout);
                segment.reference_last = spline_reference_quaternion32(reference_last, layout);
                const auto native_lane = [&](std::uint32_t word, std::uint32_t divisor) {
                    return spline_multiply(
                        spline_subtract(spline_multiply(spline_divide(float(word), float(divisor)), 2.f), 1.f),
                        root_half);
                };
                segment.rotation = spline_reference_matrix(
                    spline_reference_quaternion(native_lane(rotation[0], layout.rotation_divisors[0]),
                        native_lane(rotation[1], layout.rotation_divisors[1]),
                        native_lane(rotation[2], layout.rotation_divisors[2]),
                        rotation_slot));
            }
            for (std::size_t a = 0; a < 3; ++a) {
                if (!geometry::f32(
                        raw, layout.segment_translation + a * sizeof(float), segment.translation[a], failure) ||
                    !std::isfinite(segment.translation[a])) {
                    failure = {"invalid_content", "Spline segment translation is not finite"};
                    return false;
                }
            }
            segments.push_back(std::move(segment));
        }
        const auto axial_scale = packed_frame_reference
            ? spline_add(globals[0],
                  spline_multiply(spline_divide(float(scale_word), float(layout.axial_scale.mask)), globals[1]))
            : globals[0] + float(scale_word) / float(layout.axial_scale.mask) * globals[1];
        const auto axial_offset = packed_frame_reference
            ? spline_multiply(spline_divide(float(offset_word), float(layout.axial_offset.mask)), globals[2])
            : float(offset_word) / float(layout.axial_offset.mask) * globals[2];
        geometry::MeshSnapshot frame_input;
        asset::Vec3 source_center{}, source_extent{};
        float source_radius = 0.f;
        if (packed_frame_reference) {
            if (!geometry::read_mesh_snapshot(original_mesh.payload, frame_input, failure)) {
                return false;
            }
            const auto *indices = std::get_if<geometry::ParsedIndices>(&frame_input.native_indices);
            const auto &original_frames = frame_input.native_vertex_inputs.packed_primary_qtangents;
            const auto &original_positions = frame_input.native_vertex_inputs.packed_positions;
            if (!indices || !frame_input.static_reference_geometry || original_mesh.skin ||
                original_frames.state != "decoded" || !original_frames.values ||
                original_frames.values->size() != original_mesh.positions.size() || !original_positions ||
                original_positions->state != "decoded" || !original_positions->values ||
                original_positions->values->size() != original_mesh.positions.size()) {
                failure = {"semantic_unknown",
                    "Spline packed-frame reference requires inspected original positions and primary Q without skin"};
                return false;
            }
            const auto &evidence = geometry::index_layout(*indices);
            if (!geometry::validate_source_indices(*indices, original_mesh, failure) ||
                !geometry::validate_native_vertices(
                    frame_input.native_vertex_inputs, evidence, original_mesh.positions.size(), failure)) {
                return false;
            }
            const auto &offsets = geometry::surface_evidence_offsets(evidence);
            float source_scale;
            if (!geometry::f32(indices->surface_header.bytes, offsets.position_scale, source_scale, failure)) {
                return false;
            }
            if (source_scale != -1.f) {
                failure = {"semantic_unknown",
                    "Spline packed-frame reference has no qualified non-bounds original position scale"};
                return false;
            }
            for (std::size_t axis = 0; axis < 3; ++axis) {
                if (!geometry::f32(indices->surface_header.bytes, offsets.center[axis], source_center[axis], failure) ||
                    !geometry::f32(
                        indices->surface_header.bytes, offsets.half_size[axis], source_extent[axis], failure) ||
                    !std::isfinite(source_center[axis]) || !std::isfinite(source_extent[axis]) ||
                    source_extent[axis] < 0.f) {
                    failure = {"invalid_geometry", "Spline original position bounds are not finite"};
                    return false;
                }
            }
            source_radius = std::max({source_extent[0], source_extent[1], source_extent[2]});
        }
        auto positions = original_mesh.positions;
        auto normals = *original_mesh.normals;
        auto tangents = original_mesh.tangents;
        std::vector<std::uint32_t> generated_frames;
        if (packed_frame_reference) {
            tangents.emplace();
            tangents->reserve(original_mesh.positions.size());
            generated_frames.reserve(original_mesh.positions.size());
        }
        for (std::size_t n = 0; n < positions.size(); ++n) {
            if ((n & 1023) == 0 && stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            auto original_position = original_mesh.positions[n];
            if (packed_frame_reference) {
                const auto packed_position = (*frame_input.native_vertex_inputs.packed_positions->values)[n];
                for (std::size_t axis = 0; axis < 3; ++axis) {
                    const auto value = float((packed_position >> (axis * 21u)) & 2097151u);
                    const auto normalized = spline_divide(value, 2097151.f);
                    const auto signed_value = spline_subtract(spline_multiply(normalized, 2.f), 1.f);
                    original_position[axis] =
                        spline_add(source_center[axis], spline_multiply(source_radius, signed_value));
                }
            }
            auto oriented = packed_frame_reference ? spline_reference_orient(orientation, original_position)
                                                   : rotate(orientation, original_position);
            for (auto &a : oriented) {
                a = packed_frame_reference ? spline_multiply(a, values[1]) : a * values[1];
            }
            oriented[1] = packed_frame_reference ? spline_add(oriented[1], values[2]) : oriented[1] + values[2];
            oriented[2] = packed_frame_reference ? spline_add(oriented[2], values[3]) : oriented[2] + values[3];
            const auto distance = packed_frame_reference
                ? spline_add(spline_multiply(spline_subtract(oriented[0], values[0]), axial_scale), axial_offset)
                : (oriented[0] - values[0]) * axial_scale + axial_offset;
            auto selected = segments.size() - 1;
            for (std::size_t i = 1; i < segments.size(); ++i) {
                if (segments[i].start > distance) {
                    selected = i - 1;
                    break;
                }
            }
            const auto &segment = segments[selected];
            const auto parameter = packed_frame_reference
                ? spline_divide(spline_subtract(distance, segment.start), segment.length)
                : (distance - segment.start) / segment.length;
            const auto bounded_parameter = std::min(parameter, 1.f);
            asset::Vec3 direction;
            for (std::size_t a = 0; a < 3; ++a) {
                direction[a] = packed_frame_reference
                    ? spline_add(spline_multiply(segment.derivative[1][a], bounded_parameter),
                          spline_add(segment.derivative[2][a],
                              spline_multiply(
                                  segment.derivative[0][a], spline_multiply(bounded_parameter, bounded_parameter))))
                    : segment.derivative[1][a] * bounded_parameter +
                        (segment.derivative[2][a] + segment.derivative[0][a] * (bounded_parameter * bounded_parameter));
            }
            if (packed_frame_reference ? !spline_unit(direction, true, failure) : !unit(direction)) {
                failure = {"invalid_geometry", "Spline segment derivative is degenerate"};
                return false;
            }
            auto reference_up = fixed_up;
            if (!fixed_reference) {
                float dot = 0;
                for (std::size_t a = 0; a < 4; ++a) {
                    dot += segment.reference_first[a] * segment.reference_last[a];
                }
                if (packed_frame_reference) {
                    dot = spline_dot4(segment.reference_first, segment.reference_last);
                }
                const auto sign = dot >= 0 ? 1.f : -1.f;
                asset::Vec4 q;
                float length_squared = 0;
                for (std::size_t a = 0; a < 4; ++a) {
                    q[a] = packed_frame_reference
                        ? spline_add(segment.reference_first[a],
                              spline_multiply(parameter,
                                  spline_subtract(
                                      spline_multiply(sign, segment.reference_last[a]), segment.reference_first[a])))
                        : segment.reference_first[a] +
                            parameter * (sign * segment.reference_last[a] - segment.reference_first[a]);
                    length_squared += q[a] * q[a];
                }
                if (packed_frame_reference) {
                    length_squared = spline_dot4(q, q);
                }
                if (!std::isfinite(length_squared) || length_squared <= 0) {
                    failure = {"invalid_geometry", "Spline reference orientation is degenerate"};
                    return false;
                }
                float inverse_length;
                if (packed_frame_reference) {
                    if (!spline_inverse_root(length_squared, inverse_length, failure)) {
                        return false;
                    }
                } else {
                    inverse_length = 1.f / std::sqrt(length_squared);
                }
                for (auto &a : q) {
                    a = packed_frame_reference ? spline_multiply(a, inverse_length) : a * inverse_length;
                }
                const auto [x, y, z, w] = q;
                reference_up = {2 * x * z + 2 * y * w, 2 * y * z - 2 * x * w, 1 - (2 * x * x + 2 * y * y)};
                if (packed_frame_reference) {
                    const auto twice_x = spline_multiply(x, 2.f), twice_y = spline_multiply(y, 2.f);
                    reference_up = {spline_add(spline_multiply(z, twice_x), spline_multiply(w, twice_y)),
                        spline_subtract(spline_multiply(z, twice_y), spline_multiply(w, twice_x)),
                        spline_subtract(1.f, spline_add(spline_multiply(x, twice_x), spline_multiply(y, twice_y)))};
                }
            }
            // spline采用reference×direction；procedural的横轴顺序不同，不能共用其配方。
            auto side = packed_frame_reference ? spline_cross(reference_up, direction) : cross(reference_up, direction);
            const auto side_length = packed_frame_reference
                ? std::sqrt(spline_dot3(side, side))
                : std::sqrt(side[0] * side[0] + side[1] * side[1] + side[2] * side[2]);
            if (!(side_length > .01f)) {
                const auto fallback = std::abs(direction[2]) == 1 ? asset::Vec3{0, 1, 0} : asset::Vec3{0, 0, 1};
                side = packed_frame_reference ? spline_cross(fallback, direction) : cross(fallback, direction);
            }
            if (packed_frame_reference ? !spline_unit(side, false, failure) : !unit(side)) {
                failure = {"invalid_geometry", "Spline reference frame is degenerate"};
                return false;
            }
            auto third = packed_frame_reference ? spline_cross(direction, side) : cross(direction, side);
            direction = packed_frame_reference ? spline_reference_rotate(segment.rotation, direction, false)
                                               : rotate(segment.rotation, direction);
            side = packed_frame_reference ? spline_reference_rotate(segment.rotation, side, false)
                                          : rotate(segment.rotation, side);
            third = packed_frame_reference ? spline_reference_rotate(segment.rotation, third, false)
                                           : rotate(segment.rotation, third);
            if (packed_frame_reference) {
                for (std::size_t axis = 0; axis < 3; ++axis) {
                    direction[axis] = std::fma(0.f, third[axis], std::fma(0.f, side[axis], direction[axis]));
                }
            }
            const auto angle = segment.twist[0] +
                bounded_parameter *
                    (segment.twist[1] + bounded_parameter * (segment.twist[2] + bounded_parameter * segment.twist[3]));
            const auto reference_angle = packed_frame_reference
                ? spline_add(segment.twist[0],
                      spline_multiply(bounded_parameter,
                          spline_add(segment.twist[1],
                              spline_multiply(bounded_parameter,
                                  spline_add(segment.twist[2], spline_multiply(bounded_parameter, segment.twist[3]))))))
                : angle;
            const auto cosine = std::cos(reference_angle);
            const auto sine = std::sin(reference_angle);
            asset::Vec3 transverse_y, transverse_z, local;
            for (std::size_t a = 0; a < 3; ++a) {
                transverse_y[a] = std::fma(-sine, third[a], cosine * side[a]);
                transverse_z[a] = std::fma(cosine, third[a], sine * side[a]);
                if (packed_frame_reference) {
                    transverse_y[a] =
                        std::fma(-sine, third[a], std::fma(cosine, side[a], spline_multiply(direction[a], 0.f)));
                    transverse_z[a] =
                        std::fma(cosine, third[a], std::fma(sine, side[a], spline_multiply(direction[a], 0.f)));
                }
                auto center = parameter > 1
                    ? segment.center[0][a] + (segment.center[1][a] + (segment.center[2][a] + segment.center[3][a])) +
                        (parameter - 1) * segment.length * direction[a]
                    : segment.center[0][a] +
                        parameter *
                            (segment.center[1][a] +
                                parameter * (segment.center[2][a] + parameter * segment.center[3][a]));
                if (packed_frame_reference) {
                    center = parameter > 1.f
                        ? spline_add(spline_multiply(spline_multiply(spline_subtract(parameter, 1.f), segment.length),
                                         direction[a]),
                              spline_add(segment.center[0][a],
                                  spline_add(
                                      segment.center[1][a], spline_add(segment.center[2][a], segment.center[3][a]))))
                        : spline_add(segment.center[0][a],
                              spline_multiply(parameter,
                                  spline_add(segment.center[1][a],
                                      spline_multiply(parameter,
                                          spline_add(segment.center[2][a],
                                              spline_multiply(parameter, segment.center[3][a]))))));
                    local[a] = std::fma(1.f,
                        center,
                        std::fma(oriented[2],
                            transverse_z[a],
                            std::fma(oriented[1], transverse_y[a], spline_multiply(direction[a], 0.f))));
                } else {
                    local[a] = center + std::fma(oriented[2], transverse_z[a], oriented[1] * transverse_y[a]);
                }
            }
            const auto deformed = packed_frame_reference ? spline_reference_rotate(segment.rotation, local, true)
                                                         : transpose_rotate(segment.rotation, local);
            for (std::size_t a = 0; a < 3; ++a) {
                const auto position = deformed[a] + segment.translation[a];
                if (!std::isfinite(position)) {
                    failure = {"invalid_geometry", "Spline output position is not finite"};
                    return false;
                }
                // 原生输出先按同一最大半径立方体saturate并截断为21位，再由来源解码还原。
                const auto normalized = std::clamp((position - bounds[a]) * inverse_extent * .5f + .5f, 0.f, 1.f);
                const auto packed = static_cast<std::uint32_t>(normalized * 2097151.f);
                positions[n][a] = float((double(packed) * (2. / 2097151.) - 1) * extent + bounds[a]);
                if (packed_frame_reference) {
                    const auto rounded_position = std::fma(1.f, segment.translation[a], deformed[a]);
                    const auto normalized_reference = std::clamp(
                        spline_add(spline_multiply(spline_multiply(spline_subtract(rounded_position, bounds[a]),
                                                       spline_divide(1.f, extent)),
                                       .5f),
                            .5f),
                        0.f,
                        1.f);
                    const auto packed_reference =
                        static_cast<std::uint32_t>(spline_multiply(normalized_reference, 2097151.f));
                    positions[n][a] = spline_add(bounds[a],
                        spline_multiply(
                            spline_subtract(
                                spline_multiply(spline_divide(float(packed_reference), 2097151.f), 2.f), 1.f),
                            extent));
                }
            }
            const auto project = [&](const asset::Vec3 &v) {
                const auto oriented_vector =
                    packed_frame_reference ? spline_reference_orient(orientation, v) : rotate(orientation, v);
                asset::Vec3 projected;
                for (std::size_t a = 0; a < 3; ++a) {
                    projected[a] = std::fma(oriented_vector[2],
                        transverse_z[a],
                        std::fma(oriented_vector[1],
                            transverse_y[a],
                            packed_frame_reference ? spline_multiply(oriented_vector[0], direction[a])
                                                   : oriented_vector[0] * direction[a]));
                }
                return packed_frame_reference ? spline_reference_rotate(segment.rotation, projected, true)
                                              : transpose_rotate(segment.rotation, projected);
            };
            if (packed_frame_reference) {
                asset::Vec3 original_normal;
                asset::Vec4 original_tangent;
                spline_decode_native_frame((*frame_input.native_vertex_inputs.packed_primary_qtangents.values)[n],
                    original_normal,
                    original_tangent,
                    true);
                // 直接使用原 Q 解出的两列及真实 recipe；不能从已 unit 的旧输出逆算。
                const auto projected_normal = project(original_normal);
                const auto projected_tangent = project({original_tangent[0], original_tangent[1], original_tangent[2]});
                std::uint32_t generated;
                if (!spline_pack_native_frame(
                        projected_normal, projected_tangent, original_tangent[3], generated, failure)) {
                    return false;
                }
                asset::Vec4 decoded_tangent;
                spline_decode_native_frame(generated, normals[n], decoded_tangent);
                generated_frames.push_back(generated);
                tangents->push_back(decoded_tangent);
            } else {
                normals[n] = project((*original_mesh.normals)[n]);
                if (!unit(normals[n])) {
                    failure = {"invalid_geometry", "Spline output normal is degenerate"};
                    return false;
                }
                if (tangents) {
                    const auto &original = (*original_mesh.tangents)[n];
                    auto tangent = project({original[0], original[1], original[2]});
                    if (!unit(tangent)) {
                        failure = {"invalid_geometry", "Spline output tangent is degenerate"};
                        return false;
                    }
                    (*tangents)[n] = {tangent[0], tangent[1], tangent[2], original[3]};
                }
            }
        }
        asset::ProviderPayload payload;
        if (packed_frame_reference) {
            spline_source::Snapshot snapshot{{{mesh.base_mesh ? fastfile::Bytes{} : original_mesh.payload.bytes},
                                                 source,
                                                 std::move(generated_frames),
                                                 {}},
                {}};
            if (layout != legacy_spline_recipe) {
                snapshot.recipe = layout;
            }
            if (!spline_source::retain(snapshot, payload, failure)) {
                return false;
            }
        } else {
            curve_archive::SplineMesh snapshot{
                {mesh.base_mesh ? fastfile::Bytes{} : original_mesh.payload.bytes}, source};
            fastfile::Bytes wire;
            if (const auto error = glz::write_cbor(snapshot, wire)) {
                failure = {"invalid_content", glz::format_error(error, wire)};
                return false;
            }
            payload = {"native", "ff25.spline_mesh", 1u, std::move(wire)};
        }
        mesh.positions = std::move(positions);
        mesh.normals = std::move(normals);
        mesh.tangents = std::move(tangents);
        mesh.payload = std::move(payload);
        return true;
    }
}
