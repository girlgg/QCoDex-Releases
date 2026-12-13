#include <qcodex/localization/message.hpp>
// 原生成员与参考帧共同定义可移植蒙皮；额外程序、物理和表面输出保持各自限制。
#include "model_geometry.hpp"
#include "model_skeleton.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <numeric>
#include <format>
namespace qcodex::asset_readers::ff24::native::model_geometry {
    namespace {
        using D3 = std::array<double, 3>;
        using D4 = std::array<double, 4>;

        D3 cross(D3 a, D3 b) {
            return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
        }
        D3 rotate(D4 q, D3 v, double factor) {
            const D3 xyz = {q[0], q[1], q[2]};
            auto inner = cross(xyz, v);
            for (std::size_t a = 0; a < 3; ++a) {
                inner[a] += q[3] * v[a];
            }
            const auto outer = cross(xyz, inner);
            for (std::size_t a = 0; a < 3; ++a) {
                v[a] += factor * outer[a];
            }
            return v;
        }
        // 保留 5426f00 每条 scalar f32 指令的舍入节点，不让优化器融合为 FMA。
        float native_product(float a, float b) {
            volatile float value = a * b;
            return value;
        }
        float native_sum(float a, float b) {
            volatile float value = a + b;
            return value;
        }
        float native_difference(float a, float b) {
            volatile float value = a - b;
            return value;
        }
        struct NativeInverseFrame {
            std::array<D3, 3> columns;
            D3 translation;
        };
        /** @brief 按 5426f00 原 f32 运算顺序生成已存原 q/p/factor 的逆帧。
         * @note 此处核的是原生矩阵与公共单位刚体逆帧的表示差，不用最坏舍入预算代替实际系数。
         */
        NativeInverseFrame native_inverse_frame(D4 q, D3 p, double factor) {
            const auto x = float(q[0]), y = float(q[1]), z = float(q[2]), w = float(q[3]);
            const auto fx = native_product(float(factor), x);
            const auto fy = native_product(float(factor), y);
            const auto fz = native_product(float(factor), z);
            const auto xw = native_product(fx, w);
            const auto yw = native_product(fy, w);
            const auto zw = native_product(fz, w);
            const auto xy = native_product(y, fx);
            const auto xz = native_product(z, fx);
            const auto yz = native_product(z, fy);
            const auto xx = native_product(fx, x);
            const auto yy = native_product(fy, y);
            const auto zz = native_product(fz, z);
            NativeInverseFrame result;
            result.columns[0] = {
                native_difference(1, native_sum(zz, yy)), native_difference(xy, zw), native_sum(xz, yw)};
            result.columns[1] = {
                native_sum(zw, xy), native_difference(1, native_sum(zz, xx)), native_difference(yz, xw)};
            result.columns[2] = {
                native_difference(xz, yw), native_sum(yz, xw), native_difference(1, native_sum(yy, xx))};
            for (std::size_t a = 0; a < 3; ++a) {
                const auto first = native_product(float(result.columns[1][a]), float(p[1]));
                const auto second = native_product(float(result.columns[0][a]), float(p[0]));
                const auto third = native_product(float(result.columns[2][a]), float(p[2]));
                result.translation[a] = -native_sum(native_sum(first, second), third);
            }
            return result;
        }
        bool frame(const asset::SkeletonData &skeleton,
            std::span<const asset::MeshData> meshes,
            std::span<const asset::SkinWeights> skins,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            const auto &payload = skeleton.payload;
            if (payload.provider_id != "native" || payload.format != "ff24.reference-skeleton" ||
                payload.version != 1) {
                operation_failure = diagnostics::Failure{"semantic_unknown",
                    qcodex::localization::message(
                        "message.model-reference-skin.iw_ff24_native_reference_rows_are_unavailable")};
                return false;
            }
            ReferenceSkeletonSnapshot snapshot;
            if (!decode_reference_skeleton(payload.bytes, snapshot, operation_failure)) {
                return false;
            }
            const auto &h = snapshot.header;
            const auto &rows = snapshot.reference;
            const auto layout = snapshot.source_layout.value_or(ReferenceSkeletonCoordinates{});
            std::uint64_t parent_pointer = 0;
            if (h.size() != layout.header_size || layout.ordinary >= h.size() || layout.roots >= h.size() ||
                !layout.matrix_stride || !u64(h, layout.parent_slot, parent_pointer, operation_failure)) {
                operation_failure = {"invalid_content", "FF24 reference skeleton layout differs from its source bytes"};
                return false;
            }
            const bool client_roots = !h[layout.ordinary] && !h[layout.roots] && !parent_pointer &&
                skeleton.root_count == skeleton.bones.size();
            if (skeleton.bones.empty() || rows.size() / layout.matrix_stride != skeleton.bones.size() ||
                rows.size() % layout.matrix_stride || h[layout.ordinary] != skeleton.ordinary_bone_count ||
                (!client_roots && h[layout.roots] != skeleton.root_count)) {
                operation_failure = {"invalid_content",
                    localization::message("message.model-reference-skin.iw_ff24_reference_source_counts_differ")};
                return false;
            }
            std::uint16_t additional;
            if (!u16(h, layout.extra, additional, operation_failure)) {
                return false;
            }
            if (std::size_t(h[layout.ordinary]) + additional != skeleton.bones.size()) {
                operation_failure = {"invalid_content",
                    localization::message("message.model-reference-skin.iw_ff24_reference_source_counts_differ")};
                return false;
            }

            // complex 输出还会逆变换到所选首根框架；当前参考几何仅核验恒等首根域。
            const auto &root = skeleton.bones.at(0).reference_world;
            if (!meshes.empty() &&
                (root.translation != asset::Vec3{} ||
                    (root.rotation != asset::Vec4{0, 0, 0, 1} && root.rotation != asset::Vec4{0, 0, 0, -1}))) {
                operation_failure = diagnostics::Failure{"semantic_unknown",
                    qcodex::localization::message(
                        "message.model-reference-skin.iw_ff24_nonidentity_reference_root_quantization_is_not_recovered_retain_static_geometry")};
                return false;
            }
            struct MemberBounds {
                D3 lower{};
                D3 upper{};
                std::size_t members = 0;
            };
            std::vector<MemberBounds> bounds(skeleton.bones.size());
            for (std::size_t m = 0; m < meshes.size(); ++m) {
                const auto &mesh = meshes[m];
                const auto &skin = skins[m];
                for (std::size_t v = 0; v < mesh.positions.size(); ++v) {
                    if (!(v % 1024) && stop.stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    for (std::size_t i = 0; i < skin.weights[v].size(); ++i) {
                        if (skin.weights[v][i] <= 0) {
                            continue;
                        }
                        auto &bound = bounds[skin.joints[v][i]];
                        for (std::size_t a = 0; a < 3; ++a) {
                            const double value = mesh.positions[v][a];
                            if (!bound.members) {
                                bound.lower[a] = value;
                                bound.upper[a] = value;
                            } else {
                                bound.lower[a] = std::min(bound.lower[a], value);
                                bound.upper[a] = std::max(bound.upper[a], value);
                            }
                        }
                        ++bound.members;
                    }
                }
            }
            for (std::size_t n = 0; n < skeleton.bones.size(); ++n) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                D4 q{};
                D3 p{};
                double norm2 = 0;
                for (std::size_t a = 0; a < 4; ++a) {
                    float read_7;
                    if (!f32(rows, n * layout.matrix_stride + layout.rotation[a], read_7, operation_failure)) {
                        return false;
                    }
                    q[a] = read_7;
                    norm2 += q[a] * q[a];
                }
                for (std::size_t a = 0; a < 3; ++a) {
                    float read_8;
                    if (!f32(rows, n * layout.matrix_stride + layout.translation[a], read_8, operation_failure)) {
                        return false;
                    }
                    p[a] = read_8;
                }
                float read_9;
                if (!f32(rows, n * layout.matrix_stride + layout.factor, read_9, operation_failure)) {
                    return false;
                }
                const double factor = read_9;
                if (!std::isfinite(norm2) || std::abs(norm2 - 1) > 1e-6 || !std::isfinite(factor) ||
                    std::abs(factor - 2) > 1e-6) {
                    operation_failure = diagnostics::Failure{"semantic_unknown",
                        qcodex::localization::message(
                            "message.model-reference-skin.iw_ff24_native_reference_row_exceeds_default_unit_palette_domain")};
                    return false;
                }
                const auto &bone = skeleton.bones[n];
                for (std::size_t a = 0; a < 3; ++a) {
                    if (p[a] != double(bone.reference_world.translation[a])) {
                        operation_failure = diagnostics::Failure{"semantic_unknown",
                            qcodex::localization::message(
                                "message.model-reference-skin.iw_ff24_native_reference_translation_differs")};
                        return false;
                    }
                }
                D4 current{};
                double current_norm2 = 0;
                for (std::size_t a = 0; a < 4; ++a) {
                    current[a] = bone.reference_world.rotation[a];
                    current_norm2 += current[a] * current[a];
                }
                if (!std::isfinite(current_norm2) || std::abs(current_norm2 - 1) > 1e-6) {
                    operation_failure = diagnostics::Failure{"semantic_unknown",
                        qcodex::localization::message(
                            "message.model-reference-skin.iw_ff24_native_reference_row_exceeds_default_unit_palette_domain")};
                    return false;
                }
                const auto &bound = bounds[n];
                if (!bound.members) {
                    continue;
                }
                const auto native_inverse = native_inverse_frame(q, p, factor);
                const double current_norm = std::sqrt(current_norm2);
                const D4 portable_inverse = {-current[0] / current_norm,
                    -current[1] / current_norm,
                    -current[2] / current_norm,
                    current[3] / current_norm};
                // 5426f00 按原 q/factor 生成 native 逆帧；标准 skin 使用单位刚体逆帧。
                // 原矩阵的平移舍入另以实际 t+R*p 保留。两者在点 (v-p) 上的差为仿射函数；
                // 范数的最大值位于成员 AABB 的某个角。
                // 仅核验该骨真实正权重成员域，避免将无关几何半径或 f32 最坏预算当成实际误差。
                // L2 界经任意单位当前姿态旋转保持，原生非负且总和为一的权重不会放大此界。
                std::array<D3, 3> inverse_difference{};
                auto translation_difference = native_inverse.translation;
                for (std::size_t axis = 0; axis < 3; ++axis) {
                    D3 basis{};
                    basis[axis] = 1;
                    const auto portable_column = rotate(portable_inverse, basis, 2);
                    for (std::size_t a = 0; a < 3; ++a) {
                        inverse_difference[axis][a] = native_inverse.columns[axis][a] - portable_column[a];
                        translation_difference[a] += native_inverse.columns[axis][a] * p[axis];
                    }
                }
                double error2 = 0;
                for (unsigned corner = 0; corner < 8; ++corner) {
                    auto difference = translation_difference;
                    for (std::size_t axis = 0; axis < 3; ++axis) {
                        const double component =
                            ((corner & (1u << axis)) ? bound.upper[axis] : bound.lower[axis]) - p[axis];
                        for (std::size_t a = 0; a < 3; ++a) {
                            difference[a] += inverse_difference[axis][a] * component;
                        }
                    }
                    double corner_error2 = 0;
                    for (const auto component : difference) {
                        corner_error2 += component * component;
                    }
                    error2 = std::max(error2, corner_error2);
                }
                const double error = std::sqrt(error2);
                if (!std::isfinite(error) || error >= 1.0 / 4096.0) {
                    operation_failure = diagnostics::Failure{"semantic_unknown",
                        qcodex::localization::message(
                            "message.model-reference-skin.iw_ff24_reference_inverse_error_exceeds_one_native_fixed_point_quantum") +
                            localization::Text(
                                std::format(" (bone {} id={}: member_box_l2_bound={}, quantum={}, positive_members={}, "
                                            "native_norm2={}, portable_norm2={}, factor={})",
                                    n,
                                    bone.identifier,
                                    error,
                                    1.0 / 4096.0,
                                    bound.members,
                                    norm2,
                                    current_norm2,
                                    factor))};
                    return false;
                }
            }

            return true;
        }
        bool weights(const asset::MeshData &mesh,
            std::size_t bones,
            asset::SkinWeights &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            SurfaceSnapshot record;
            if (!mesh_record(mesh, record, operation_failure)) {
                return false;
            }
            const auto &h = record.header;
            const auto &layout = snapshot_layout(record);
            const auto &rigid = record.rigid;
            const auto &complex = record.influences;
            std::uint16_t flags;
            if (!u16(h, layout.flags, flags, operation_failure)) {
                return false;
            }
            // 0551f92e..0551f96d 的 0x80 分支为每顶点另预留 16B 输出；
            // 0551f970..0551f9e1 与 0568c206..0568c320 仍按同一八桶生成影响记录索引。
            // 0x282 保留该附加输出的原始声明，仅公开参考姿态成员，不据此允许辅助变形。
            // 0x40 不改变上述 bit1 成员分支；0x42 仍按完整八桶核验复杂影响记录。
            std::array<std::size_t, 8> counts{};
            for (std::size_t i = 0; i < 8; ++i) {
                std::uint16_t read_1;
                if (!u16(h, layout.skin_counts[i], read_1, operation_failure)) {
                    return false;
                }
                counts[i] = read_1;
            }
            const auto vertices = mesh.positions.size();
            asset::SkinWeights skin;
            if (!validate_surface_skin_layout(flags, operation_failure)) {
                return false;
            }
            skin.joints.resize(vertices);
            skin.weights.resize(vertices);
            if (!(flags & 2)) {
                if (rigid.empty() || !complex.empty() || std::ranges::any_of(counts, [](auto n) {
                    return n != 0;
                })) {
                    operation_failure = diagnostics::Failure{"semantic_unknown",
                        qcodex::localization::message(
                            "message.model-reference-skin.iw_ff24_surface_has_no_complete_rigid_membership")};
                    return false;
                }
                std::size_t base = 0;
                for (std::size_t at = 0; at < rigid.size(); at += layout.rigid_size) {
                    if ((stop).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    std::uint16_t joint;
                    if (!u16(rigid, at + layout.rigid_joint, joint, operation_failure)) {
                        return false;
                    }
                    std::uint16_t read_2;
                    if (!u16(rigid, at + layout.rigid_vertices, read_2, operation_failure)) {
                        return false;
                    }
                    const auto end = base + read_2;
                    if (joint >= bones || end > vertices) {
                        operation_failure = diagnostics::Failure{"invalid_content",
                            qcodex::localization::message(
                                "message.model-reference-skin.iw_ff24_rigid_joint_vertex_run_is_out_of_range")};
                        return false;
                    }
                    for (std::size_t v = base; v < end; ++v) {
                        skin.joints[v][0] = joint;
                        skin.weights[v][0] = 1.f;
                    }
                    base = end;
                }
                if (base != vertices) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message(
                            "message.model-reference-skin.iw_ff24_rigid_runs_do_not_cover_vertices")};
                    return false;
                }
            } else {
                if (std::accumulate(counts.begin(), counts.end(), std::size_t(0)) != vertices || !rigid.empty()) {
                    operation_failure = diagnostics::Failure{"semantic_unknown",
                        qcodex::localization::message(
                            "message.model-reference-skin.iw_ff24_mixed_partial_rigid_complex_dispatch_is_not_recovered")};
                    return false;
                }
                float read_3;
                if (!f32(h, layout.position_scale, read_3, operation_failure)) {
                    return false;
                }
                if (read_3 <= 0) {
                    operation_failure = diagnostics::Failure{"semantic_unknown",
                        qcodex::localization::message(
                            "message.model-reference-skin.iw_ff24_complex_skin_nonpositive_quantization_path_is_unverified")};
                    return false;
                }

                std::size_t vb = 0, rb = 0;
                for (std::size_t bucket = 0; bucket < 8; ++bucket) {
                    const auto count = counts[bucket];
                    for (std::size_t v = 0; v < count; ++v) {
                        if (!(v % 1024)) {
                            if ((stop).stop_requested()) {
                                operation_failure = diagnostics::cancellation_failure();
                                return false;
                            }
                        }
                        std::uint32_t explicit_sum = 0;
                        for (std::size_t influence = 0; influence <= bucket; ++influence) {
                            std::uint32_t word;
                            if (!u32(complex, rb + (influence * count + v) * 4, word, operation_failure)) {
                                return false;
                            }
                            const auto joint = std::uint16_t(word);
                            if (joint >= bones) {
                                operation_failure = diagnostics::Failure{"invalid_content",
                                    qcodex::localization::message(
                                        "message.model-reference-skin.iw_ff24_complex_influence_joint_exceeds_skeleton")};
                                return false;
                            }
                            skin.joints[vb + v][influence] = joint;
                            if (influence) {
                                explicit_sum += word >> 16;
                                skin.weights[vb + v][influence] = float(word >> 16) / 65536.f;
                            }
                        }
                        if (explicit_sum > 65536) {
                            operation_failure = diagnostics::Failure{"invalid_content",
                                qcodex::localization::message(
                                    "message.model-reference-skin.iw_ff24_complex_explicit_weights_exceed_one")};
                            return false;
                        }
                        skin.weights[vb + v][0] = float(65536 - explicit_sum) / 65536.f;
                    }
                    vb += count;
                    rb += count * (bucket + 1) * 4;
                }
                if (rb != complex.size()) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message(
                            "message.model-reference-skin.iw_ff24_influence_major_records_are_not_completely_consumed")};
                    return false;
                }
            }
            if (!skin.validate(vertices, bones, operation_failure)) {
                return false;
            }

            operation_output = std::move(skin);
            return true;
        }
    } // namespace
    bool validate_surface_skin_layout(std::uint16_t flags, diagnostics::Failure &failure) {
        // 551f870与568bc90的实际skinned成员分派只读bit1和同一八桶；
        // 已实读0x242仍完整消费原影响记录，bit40/200不改变该成员表。
        constexpr std::array<std::uint16_t, 12> supported = {
            0, 1, 2, 3, 0x40, 0x42, 0x200, 0x201, 0x202, 0x203, 0x242, 0x282};
        if (std::ranges::find(supported, flags) == supported.end()) {
            failure = {"semantic_unknown",
                std::format("FF24 surface flags 0x{:04x} have no recovered skin deformation route", flags)};
            return false;
        }
        return true;
    }
    bool bind_reference(asset::ModelGeometry &model, diagnostics::Failure &operation_failure, std::stop_token stop) {
        if (!model.skeleton) {
            return true;
        }
        std::vector<asset::SkinWeights> skins;
        skins.reserve(model.meshes.size());
        for (const auto &mesh : model.meshes) {
            asset::SkinWeights read_1;
            if (!weights(mesh, model.skeleton->bones.size(), read_1, operation_failure, stop)) {
                return false;
            }
            skins.push_back(std::move(read_1));
        }
        if (!frame(*model.skeleton, model.meshes, skins, operation_failure, stop)) {
            return false;
        }
        for (std::size_t i = 0; i < skins.size(); ++i) {
            model.meshes[i].skin = std::move(skins[i]);
        }
        model.skeleton->bind_pose_verified = true;

        return true;
    }
} // namespace qcodex::asset_readers::ff24::native::model_geometry
