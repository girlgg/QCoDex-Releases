#include "ebx.hpp"
#include "transform.hpp"

#include <qcodex/diagnostics/cancellation.hpp>
#include <bit>
#include <format>
#include <numbers>
#include <set>

namespace qcodex::asset_readers::frostbite {
    namespace {
        bool nearly_equal(float a, float b) {
            return std::abs(a - b) <= 1.0e-5f * (std::max)({1.0f, std::abs(a), std::abs(b)});
        }

        bool nearly_equal(const asset::SceneTransform &a, const asset::SceneTransform &b) {
            return std::ranges::equal(a, b, [](float left, float right) {
                return nearly_equal(left, right);
            });
        }

        /** @brief 公共骨骼姿态表示刚体变换，转换前核验列基与正向行列式。 */
        bool rigid_pose(
            const asset::SceneTransform &matrix, asset::BoneTransform &pose, diagnostics::Failure &failure) {
            const auto at = [&](std::size_t row, std::size_t column) {
                return matrix[column * 4 + row];
            };
            for (std::size_t left = 0; left < 3; ++left) {
                for (std::size_t right = left; right < 3; ++right) {
                    const auto dot =
                        at(0, left) * at(0, right) + at(1, left) * at(1, right) + at(2, left) * at(2, right);
                    if (!nearly_equal(dot, left == right ? 1.0f : 0.0f)) {
                        return unavailable_content(failure, "Frostbite skeleton includes a nonrigid pose transform");
                    }
                }
            }
            const auto determinant = matrix[0] * (matrix[5] * matrix[10] - matrix[6] * matrix[9]) -
                matrix[4] * (matrix[1] * matrix[10] - matrix[2] * matrix[9]) +
                matrix[8] * (matrix[1] * matrix[6] - matrix[2] * matrix[5]);
            if (!nearly_equal(determinant, 1.0f)) {
                return unavailable_content(failure, "Frostbite skeleton includes a reflected pose transform");
            }
            const auto trace = matrix[0] + matrix[5] + matrix[10];
            asset::BoneTransform result;
            result.translation = {matrix[12], matrix[13], matrix[14]};
            if (trace > 0) {
                const auto divisor = 2.f * std::sqrt(1.f + trace);
                result.rotation = {(matrix[6] - matrix[9]) / divisor,
                    (matrix[8] - matrix[2]) / divisor,
                    (matrix[1] - matrix[4]) / divisor,
                    divisor * .25f};
            } else {
                std::size_t largest = 0;
                for (std::size_t axis = 1; axis < 3; ++axis) {
                    if (at(axis, axis) > at(largest, largest)) {
                        largest = axis;
                    }
                }
                const auto next = (largest + 1) % 3;
                const auto last = (largest + 2) % 3;
                const auto divisor = 2.f * std::sqrt(1.f + at(largest, largest) - at(next, next) - at(last, last));
                result.rotation[largest] = divisor * .25f;
                result.rotation[next] = (at(largest, next) + at(next, largest)) / divisor;
                result.rotation[last] = (at(largest, last) + at(last, largest)) / divisor;
                result.rotation[3] = (at(last, next) - at(next, last)) / divisor;
            }
            if (!result.validate(failure)) {
                return false;
            }
            pose = result;
            return true;
        }

        /** @brief 沿实际 EFIX import 核验目标文件和实例 GUID。 */
        bool referenced_export(ContentRead &read,
            const Body &owner,
            const Ebx &ebx,
            std::size_t field,
            std::string_view type,
            Body &body,
            Ebx &target,
            std::size_t &object,
            diagnostics::Failure &failure) {
            View ids;
            if (!ebx.external(field, ids, failure) ||
                !read.body(owner.ref, type, hex_bytes(ids.first(16)), body, failure) ||
                !target.parse(body.bytes, failure)) {
                return false;
            }
            if (!std::ranges::equal(ids.first(16), target.file_guid)) {
                return invalid_content(failure, "Frostbite graph dependency differs from the imported file GUID");
            }
            return target.export_object(ids.last(16), object, failure);
        }
    }

    bool skeleton_data(const Ebx &ebx,
        std::size_t object,
        asset::SkeletonData &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        if (ebx.type(object) != "83ef3aa41f0c43ee708517f5768a1b34" || ebx.signature(object) != "92dd7fe3") {
            return unavailable_content(failure, "Frostbite SkeletonAsset uses an unverified layout");
        }
        View names, keys, parents, worlds, locals, inverses;
        // 原始父表与三组矩阵的角色分别核验了 parentWorld * local 和 world * inverse。
        if (!ebx.array(object + 56, 8, names, failure) || !ebx.array(object + 64, 4, keys, failure) ||
            !ebx.array(object + 72, 4, parents, failure) || !ebx.array(object + 96, 64, worlds, failure) ||
            !ebx.array(object + 112, 64, locals, failure) || !ebx.array(object + 120, 64, inverses, failure)) {
            return false;
        }
        const auto count = parents.size() / 4;
        if (!count || names.size() / 8 != count || keys.size() / 4 != count || worlds.size() / 64 != count ||
            locals.size() / 64 != count || inverses.size() / 64 != count) {
            return invalid_content(failure, "Frostbite skeleton arrays have different joint counts");
        }
        asset::SkeletonData result;
        result.ordinary_bone_count = static_cast<std::uint32_t>(count);
        result.bones.reserve(count);
        std::vector<asset::SceneTransform> source_worlds;
        source_worlds.reserve(count);
        std::set<std::uint32_t> identifiers;
        for (std::size_t index = 0; index < count; ++index) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto parent = std::bit_cast<std::int32_t>(little<std::uint32_t>(parents, index * 4));
            if (parent < -1 || (parent >= 0 && static_cast<std::size_t>(parent) >= index)) {
                return invalid_content(failure, "Frostbite skeleton parent is outside the source order");
            }
            const auto key = little<std::uint32_t>(keys, index * 4);
            if (!identifiers.insert(key).second) {
                return invalid_content(failure, "Frostbite skeleton declares a repeated joint key");
            }
            std::string_view name;
            asset::SceneTransform local, world, inverse;
            if (!ebx.string(names.data() - ebx.bytes.data() + index * 8, name, failure) ||
                !transform(locals, index * 64, local, failure) || !transform(worlds, index * 64, world, failure) ||
                !transform(inverses, index * 64, inverse, failure)) {
                return false;
            }
            const auto combined = parent < 0 ? local : compose(source_worlds[parent], local);
            if (!nearly_equal(combined, world) || !nearly_equal(compose(world, inverse), identity)) {
                return invalid_content(
                    failure, "Frostbite skeleton bind matrices disagree with their parent or inverse");
            }
            asset::Bone bone;
            bone.identifier = std::format("0x{:08x}", key);
            bone.name = name;
            if (parent >= 0) {
                bone.parent = static_cast<std::uint32_t>(parent);
            } else {
                ++result.root_count;
            }
            if (!rigid_pose(local, bone.local, failure) || !rigid_pose(world, bone.reference_world, failure)) {
                return false;
            }
            source_worlds.push_back(world);
            result.bones.push_back(std::move(bone));
        }
        result.bind_pose_verified = true;
        if (!result.validate(failure)) {
            return false;
        }
        output = std::move(result);
        return true;
    }

    bool face_eye_binding(const Ebx &poses,
        std::size_t set,
        const Ebx &base,
        std::size_t rest,
        const Ebx &bundle,
        std::span<const ModelBundlePart> parts,
        FaceEyeBinding &output,
        diagnostics::Failure &failure) {
        View rows, indices, transforms;
        if (!poses.array(set + 48, 32, rows, failure) || !base.array(rest + 32, 4, indices, failure) ||
            !base.array(rest + 40, 48, transforms, failure)) {
            return false;
        }
        if (!contains(poses.bytes.first(poses.data_end), set, 57) || poses.bytes[set + 56] != 1 ||
            rows.size() != 484 * 32 || indices.size() != 7 * 4 || transforms.size() != 7 * 48) {
            return unavailable_content(failure, "Unverified Frostbite face pose table dimensions");
        }
        FaceEyeBinding result{};
        std::array<asset::Vec3, 2> positions{};
        const auto scalar = [](View data, std::size_t at) {
            return std::bit_cast<float>(little<std::uint32_t>(data, at));
        };
        // 0532DC78..0532E88C 取 43..50。052F6394..052F63B8 使用局部编号加回基础姿态。
        for (std::size_t i = 0; i < result.degrees.size(); ++i) {
            const auto at = rows.data() - poses.bytes.data() + (43 + i) * 32;
            std::string_view name;
            View deltas, local;
            if (!poses.string(at, name, failure) || !poses.array(at + 8, 48, deltas, failure) ||
                !poses.array(at + 16, 4, local, failure)) {
                return false;
            }
            const auto side = i % 2;
            if (little<std::uint64_t>(poses.bytes, at + 24) || deltas.size() != 48 || local.size() != 4 ||
                name != eye_pose_names[i]) {
                return unavailable_content(failure, "Unverified Frostbite eye pose channels");
            }
            const auto index = little<std::uint32_t>(local, 0);
            if (index >= indices.size() / 4) {
                return invalid_content(failure, "Frostbite eye pose references a missing base transform");
            }
            const auto joint = little<std::uint32_t>(indices, index * 4);
            const auto basis = transforms.subspan(index * 48, 48);
            if (i < 2) {
                result.joints[side] = joint;
                for (std::size_t axis = 0; axis < 3; ++axis) {
                    positions[side][axis] = scalar(basis, 32 + axis * 4);
                }
            } else if (joint != result.joints[side]) {
                return unavailable_content(failure, "Frostbite eye pose channels disagree on the target joint");
            }
            std::array<float, 4> rotation{};
            for (std::size_t c = 0; c < 4; ++c) {
                const auto component = 16 + c * 4;
                if (scalar(basis, component) != (c == 3 ? 1.f : 0.f) || scalar(deltas, c * 4) != 0.f ||
                    scalar(deltas, 32 + c * 4) != 0.f) {
                    return unavailable_content(
                        failure, "Frostbite eye channel requires a non-rotational pose or a nonidentity basis");
                }
                result.rotation_deltas[i][c] = scalar(deltas, component);
                rotation[c] = scalar(basis, component) + result.rotation_deltas[i][c];
            }
            const auto axis = i < 4 ? 0u : 2u;
            const auto sine = rotation[axis], cosine = rotation[3];
            if (rotation[1] != 0.f || rotation[2 - axis] != 0.f || !(cosine > 0.f) ||
                !(std::abs(sine * sine + cosine * cosine - 1.f) <= 0.001f)) {
                return unavailable_content(failure, "Frostbite eye pose requires a different rotation decomposition");
            }
            result.degrees[i] = std::atan2(sine, cosine) * (360.f / std::numbers::pi_v<float>);
        }
        // 03B5EAD0 写入的同侧双轴修正只驱动 PSD。核对姿态名以及空的关节增量和编号表。
        constexpr std::array<std::size_t, 8> correctives{300, 301, 406, 407, 408, 409, 410, 411};
        for (std::size_t i = 0; i < correctives.size(); ++i) {
            const auto at = rows.data() - poses.bytes.data() + correctives[i] * 32;
            std::string_view name;
            View deltas, local;
            if (!poses.string(at, name, failure) || !poses.array(at + 8, 48, deltas, failure) ||
                !poses.array(at + 16, 4, local, failure)) {
                return false;
            }
            if (name != eye_pose_names[8 + i] || !deltas.empty() || !local.empty() ||
                little<std::uint64_t>(poses.bytes, at + 24)) {
                return unavailable_content(failure, "Unverified Frostbite eye corrective pose");
            }
        }
        if (result.joints[0] == result.joints[1]) {
            return unavailable_content(failure, "Frostbite eye pose has no distinct joint pair");
        }

        // 面部控制器和携带眼球覆盖的网格可能属于两个不同的部件。
        std::size_t matches = 0;
        for (const auto &part : parts) {
            if (!little<std::uint64_t>(bundle.bytes, part.mesh_field)) {
                continue;
            }
            View overrides;
            if (!model_bundle_skin_overrides(bundle, part, overrides, failure)) {
                return false;
            }
            std::array<unsigned, 2> found{};
            for (std::size_t at = 0; at < overrides.size(); at += bind_override_bytes) {
                const auto joint = little<std::uint32_t>(overrides, at + 80);
                for (std::size_t side = 0; side < 2; ++side) {
                    if (joint != result.joints[side]) {
                        continue;
                    }
                    bool same = true;
                    for (std::size_t axis = 0; axis < 3; ++axis) {
                        const auto value = scalar(overrides, at + 64 + axis * 4);
                        same = same && std::isfinite(value) && std::isfinite(positions[side][axis]) &&
                            nearly_equal(value * 100.f, positions[side][axis]);
                    }
                    found[side] += same;
                }
            }
            if (found[0] == 1 && found[1] == 1) {
                ++matches;
                result.member = part.member;
                result.part = part.part;
            }
        }
        if (matches != 1) {
            return unavailable_content(failure, "Frostbite eye pose has no unique matching skin override pair");
        }
        output = result;
        return true;
    }

    /** @brief 03B63EBE..03B64055 将 LookAt 的四个输出分离为双向姿态权重。
     * 03B5E338..03B5E3F4 交错写入 43..50。左右眼的第一轴符号相反。
     */
    bool face_eye_motion(const FaceEyeBinding &eyes,
        const std::array<float, 4> &channels,
        MeshReferenceTransforms &motion,
        EyeSurfaceWeights &pose_weights,
        diagnostics::Failure &failure) {
        if (!std::ranges::all_of(channels, [](float value) {
            return std::isfinite(value) && value >= -1.f && value <= 1.f;
        })) {
            return unavailable_content(failure, "Frostbite eye channels must be finite and in [-1, 1]");
        }
        const auto [x, y, z, w] = channels;
        const auto positive = [](float value) {
            return std::clamp(value, 0.f, 1.f);
        };
        const std::array weights{positive(x),
            positive(-z),
            1.f - positive(x + 1.f),
            positive(z),
            positive(y),
            positive(w),
            positive(-y),
            positive(-w)};
        MeshReferenceTransforms result;
        for (std::size_t side = 0; side < eyes.joints.size(); ++side) {
            if (eyes.joints[side] >= 0x8000) {
                return unavailable_content(failure, "Frostbite eye joint is outside the primary skeleton");
            }
            // 052EE969、052EF52C..0549：模式 0 以原始顺序累加正权重的四元数增量。
            std::array<float, 4> q{0.f, 0.f, 0.f, 1.f};
            for (std::size_t i = side; i < weights.size(); i += 2) {
                if (weights[i] > 0.f) {
                    for (std::size_t j = 0; j < q.size(); ++j) {
                        q[j] += weights[i] * eyes.rotation_deltas[i][j];
                    }
                }
            }
            // 052EF642、052EF862..08AE。仅接受要求归一化的姿态集。
            const auto norm = (q[0] * q[0] + q[1] * q[1]) + (q[2] * q[2] + q[3] * q[3]);
            if (!std::isfinite(norm) || norm <= 0.f) {
                return invalid_content(failure, "Degenerate Frostbite eye rotation");
            }
            const auto inverse = 1.f / std::sqrt(norm);
            const auto a = q[0] * inverse, c = q[2] * inverse, d = q[3] * inverse;
            // 已核验的单轴输入仅包含 X 或 Z 增量，基础局部旋转为单位四元数。
            asset::SceneTransform rotation{1.f - 2.f * c * c,
                2.f * c * d,
                2.f * a * c,
                0.f,
                -2.f * c * d,
                1.f - 2.f * (a * a + c * c),
                2.f * a * d,
                0.f,
                2.f * a * c,
                -2.f * a * d,
                1.f - 2.f * a * a,
                0.f,
                0.f,
                0.f,
                0.f,
                1.f};
            result.emplace(static_cast<std::uint16_t>(eyes.joints[side]), rotation);
        }
        motion = std::move(result);
        std::ranges::copy(weights, pose_weights.begin());
        // 03B60A55、03B60A79 和 03B61512..158E，垂直权重乘同侧水平权重。
        // 顺序为 61×63、61×64、62×63、62×64，每对左右交替。
        for (std::size_t i = 0; i < 8; ++i) {
            pose_weights[8 + i] = eyes.high_definition ? weights[4 + i % 4] * weights[2 * (i / 4) + i % 2] : 0.f;
        }
        return true;
    }

    bool skeleton_bind_pose(const Ebx &ebx,
        std::size_t object,
        View part_overrides,
        CharacterBindPose &output,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const MeshReferenceTransforms *local_motion,
        std::span<const std::uint32_t> eye_joints) {
        asset::SkeletonData skeleton;
        View worlds, inverses;
        if (!skeleton_data(ebx, object, skeleton, failure, stop) || !ebx.array(object + 96, 64, worlds, failure) ||
            !ebx.array(object + 120, 64, inverses, failure)) {
            return false;
        }
        if (skeleton.bones.size() >= 0x8000) {
            return unavailable_content(failure, "Frostbite skeleton exceeds the native primary joint number space");
        }

        struct BindOverride {
            asset::SceneTransform inverse;
            asset::Vec3 local_translation;
        };
        std::map<std::uint32_t, BindOverride> overrides;
        View locals;
        if ((!part_overrides.empty() || local_motion) && !ebx.array(object + 112, 64, locals, failure)) {
            return false;
        }
        if (!part_overrides.empty()) {
            for (std::size_t at = 0; at < part_overrides.size(); at += bind_override_bytes) {
                const auto source = part_overrides.subspan(at, bind_override_bytes);
                const auto joint = little<std::uint32_t>(source, 80);
                BindOverride record;
                if (!transform(source, 0, record.inverse, failure)) {
                    return false;
                }
                for (std::size_t axis = 0; axis < 3; ++axis) {
                    record.local_translation[axis] = std::bit_cast<float>(little<std::uint32_t>(source, 64 + axis * 4));
                }
                if (joint >= skeleton.bones.size() ||
                    !std::ranges::all_of(record.local_translation,
                        [](float value) {
                    return std::isfinite(value);
                }) ||
                    !overrides.emplace(joint, record).second) {
                    return invalid_content(failure, "Frostbite part has an invalid or duplicate bind override joint");
                }
            }
        }

        CharacterBindPose result;
        result.worlds.reserve(skeleton.bones.size());
        std::vector<bool> moved;
        if (local_motion) {
            result.posed_worlds.reserve(skeleton.bones.size());
            moved.reserve(skeleton.bones.size());
        }
        for (std::size_t n = 0; n < skeleton.bones.size(); ++n) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            asset::SceneTransform world, inverse, local{};
            const auto replacement = overrides.find(static_cast<std::uint32_t>(n));
            const auto parent = skeleton.bones[n].parent;
            if (replacement != overrides.end()) {
                inverse = replacement->second.inverse;
            } else if (!transform(inverses, n * 64, inverse, failure)) {
                return false;
            }
            if (overrides.empty()) {
                if (!transform(worlds, n * 64, world, failure)) {
                    return false;
                }
            } else {
                if (!transform(locals, n * 64, local, failure)) {
                    return false;
                }
                if (replacement != overrides.end()) {
                    std::ranges::copy(replacement->second.local_translation, local.begin() + 12);
                } else if (parent && nearly_equal(local, identity)) {
                    const auto displaced_parent = overrides.find(*parent);
                    if (displaced_parent != overrides.end()) {
                        asset::SceneTransform original_parent_inverse;
                        if (!transform(inverses, std::size_t{*parent} * 64, original_parent_inverse, failure)) {
                            return false;
                        }
                        // 原始下颌与舌头的控制关节和有覆盖项的直接父关节共用绑定坐标。
                        // 只有单位局部矩阵和相同原始逆绑定同时成立时才保留该关系。
                        if (nearly_equal(inverse, original_parent_inverse)) {
                            inverse = displaced_parent->second.inverse;
                        }
                    }
                }
                world = parent ? compose(result.worlds[*parent], local) : local;
            }
            result.worlds.push_back(world);
            auto skin = compose(world, inverse);
            const bool neutral = nearly_equal(skin, identity);
            if (local_motion) {
                const auto rotation = local_motion->find(static_cast<std::uint16_t>(n));
                const bool changed = rotation != local_motion->end() || (parent && moved[*parent]);
                moved.push_back(changed);
                if (changed) {
                    if (overrides.empty() && !transform(locals, n * 64, local, failure)) {
                        return false;
                    }
                    if (rotation != local_motion->end()) {
                        local = compose(local, rotation->second);
                    }
                    world = parent ? compose(result.posed_worlds[*parent], local) : local;
                    skin = compose(world, inverse);
                }
                result.posed_worlds.push_back(world);
            }
            // 眼球、下颌和舌头原始记录中的局部平移按原骨架父链重算，必须与同条记录的逆矩阵吻合。
            // 若父链变化波及未提供相应逆矩阵的其他关节，其蒙皮贡献仍由原生索引路径报告为未解析。
            if (!neutral) {
                if (replacement != overrides.end()) {
                    return unavailable_content(
                        failure, "Frostbite override data does not establish a neutral bind pose");
                }
                continue;
            }
            // 3037 的 047411f6 直接读取原始眼球位置。覆盖逆矩阵核验角色关节中心，
            // 但顶点仍在主骨架绑定空间，须先用主骨架的逆矩阵再接角色当前世界矩阵。
            if (std::ranges::find(eye_joints, n) != eye_joints.end()) {
                if (replacement == overrides.end()) {
                    return unavailable_content(failure, "Missing Frostbite eye joint override");
                }
                if (!transform(inverses, n * 64, inverse, failure)) {
                    return false;
                }
                skin = compose(world, inverse);
            }
            result.palette.emplace(static_cast<std::uint16_t>(n), skin);
        }
        output = std::move(result);
        return true;
    }

    bool render_bones_bind_pose(const Ebx &ebx,
        std::size_t object,
        const CharacterBindPose &primary,
        std::vector<asset::SceneTransform> &output,
        std::vector<std::uint16_t> &inactive_joints,
        diagnostics::Failure &failure,
        std::stop_token stop,
        std::vector<std::uint16_t> *primary_ancestors) {
        constexpr std::size_t stride = 144;
        if (ebx.type(object) != "2642b27776c9ec003189f10653485184" || ebx.signature(object) != "8295103c" ||
            !contains(ebx.bytes.first(ebx.data_end), object, 104) ||
            little<std::uint32_t>(ebx.bytes, object + 32) != 0xe04b84c9) {
            return unavailable_content(failure, "Frostbite mesh uses an unverified Renderbones layout");
        }
        View rows;
        if (!ebx.array(object + 72, stride, rows, failure)) {
            return false;
        }
        const auto count = rows.size() / stride;
        if (rows.empty() || count > 0x8000) {
            return unavailable_content(failure, "Frostbite Renderbones does not declare a supported source palette");
        }
        const auto offset = static_cast<std::size_t>(rows.data() - ebx.bytes.data());
        bool typed = false;
        for (std::size_t at = 0; at < ebx.arrays.size(); at += 16) {
            if (32ull + little<std::uint32_t>(ebx.arrays, at) != offset ||
                little<std::uint32_t>(ebx.arrays, at + 4) != count) {
                continue;
            }
            const auto index = std::size_t{little<std::uint16_t>(ebx.arrays, at + 14)};
            if (little<std::uint32_t>(ebx.arrays, at + 8) != 0xcb970acf ||
                little<std::uint16_t>(ebx.arrays, at + 12) != 72 || !contains(ebx.types, index * 16, 16) ||
                !contains(ebx.signatures, index * 4, 4) ||
                hex_bytes(ebx.types.subspan(index * 16, 16)) != "0ec0458e5b61596326205974018b79ed" ||
                hex_bytes(ebx.signatures.subspan(index * 4, 4)) != "8e9c68e4") {
                return unavailable_content(failure, "Frostbite Renderbones uses an unverified matrix row type");
            }
            typed = true;
        }
        if (!typed) {
            return invalid_content(failure, "Frostbite Renderbones has no typed source matrix rows");
        }
        std::vector<asset::SceneTransform> worlds, posed_worlds, matrices;
        auto state_joints = inactive_joints;
        std::vector<std::uint16_t> ancestors;
        worlds.reserve(count);
        matrices.reserve(count);
        if (!primary.posed_worlds.empty()) {
            posed_worlds.reserve(count);
        }
        for (std::size_t index = 0; index < count; ++index) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto row = rows.subspan(index * stride, stride);
            const auto parent = little<std::uint32_t>(row, 128);
            if (parent >= primary.worlds.size() + index) {
                return unavailable_content(failure, "Frostbite Renderbones parent is outside the reference hierarchy");
            }
            asset::SceneTransform local, bind;
            if (!transform(row, 0, local, failure) || !transform(row, 64, bind, failure)) {
                return false;
            }
            const auto &parent_world =
                parent < primary.worlds.size() ? primary.worlds[parent] : worlds[parent - primary.worlds.size()];
            const auto world = compose(parent_world, local);
            // 原生准备阶段转置绑定基并乘以负绑定平移。当前参考姿态沿原始父链重建。
            auto inverse = identity;
            for (std::size_t col = 0; col < 3; ++col) {
                for (std::size_t axis = 0; axis < 3; ++axis) {
                    inverse[col * 4 + axis] = bind[axis * 4 + col];
                }
            }
            for (std::size_t axis = 0; axis < 3; ++axis) {
                inverse[12 + axis] =
                    -(inverse[axis] * bind[12] + inverse[4 + axis] * bind[13] + inverse[8 + axis] * bind[14]);
            }
            auto skin = compose(world, inverse);
            if (!nearly_equal(world, bind) || !nearly_equal(skin, identity)) {
                return unavailable_content(
                    failure, "Frostbite Renderbones reference parents and bind matrices disagree");
            }
            if (!primary.posed_worlds.empty()) {
                const auto &pose_parent = parent < primary.worlds.size() ? primary.posed_worlds[parent]
                                                                         : posed_worlds[parent - primary.worlds.size()];
                const auto pose_world = compose(pose_parent, local);
                posed_worlds.push_back(pose_world);
                skin = compose(pose_world, inverse);
            }
            if (!state_joints.empty()) {
                const auto parent_index = parent < primary.worlds.size()
                    ? parent
                    : 0x8000u | static_cast<std::uint32_t>(parent - primary.worlds.size());
                if (std::ranges::binary_search(state_joints, parent_index)) {
                    state_joints.push_back(static_cast<std::uint16_t>(0x8000u | index));
                }
            }
            worlds.push_back(world);
            if (primary_ancestors) {
                // 保持原局部绑定时，子骨 world * inverse(bind) 等于其主祖先的姿态增量。
                ancestors.push_back(parent < primary.worlds.size() ? static_cast<std::uint16_t>(parent)
                                                                   : ancestors[parent - primary.worlds.size()]);
            }
            matrices.push_back(skin);
        }
        if (primary_ancestors) {
            *primary_ancestors = std::move(ancestors);
        }
        inactive_joints = std::move(state_joints);
        output = std::move(matrices);
        return true;
    }

    bool mesh_animation_bones(ContentRead &read,
        const Body &mesh,
        const CharacterBindPose &primary,
        std::vector<asset::SceneTransform> &matrices,
        std::vector<std::uint16_t> &ancestors,
        diagnostics::Failure &failure) {
        Ebx source;
        if (!source.parse(mesh.bytes, failure)) {
            return false;
        }
        if (!source.exported_count) {
            return invalid_content(failure, "BF mesh has no exported root");
        }
        const auto root = source.object(0);
        if (source.type(root) != "ece52a9517fd5861e538557f91e125b7" || source.signature(root) != "2f99af0c") {
            return unavailable_content(failure, "BF selected skeleton requires a supported skinned MeshAsset");
        }
        if (!source.registered(source.import_offsets, root + 224)) {
            return true;
        }
        Ebx target;
        Body body;
        size_t obj;
        std::vector<std::uint16_t> inactive;
        return referenced_export(read,
                   mesh,
                   source,
                   root + 224,
                   "native:frostbite:ebx:2642b27776c9ec003189f10653485184",
                   body,
                   target,
                   obj,
                   failure) &&
            render_bones_bind_pose(target, obj, primary, matrices, inactive, failure, read.stop(), &ancestors);
    }

    bool read_skeleton(
        ContentRead &read, const asset::AssetRef &ref, asset::SourceSkeleton &output, diagnostics::Failure &failure) {
        Body body;
        Ebx ebx;
        if (!read.root(ref, body, failure) || !ebx.parse(body.bytes, failure)) {
            return false;
        }
        if (ebx.objects.empty() || ref.native_key != hex_bytes(ebx.file_guid)) {
            return invalid_content(failure, "Frostbite skeleton root identity differs from its catalog occurrence");
        }
        asset::SourceSkeleton result;
        result.asset = ref;
        if (!skeleton_data(ebx, ebx.object(0), result.skeleton, failure, read.stop()) ||
            !read.seal(ref, result, failure)) {
            return false;
        }
        output = std::move(result);
        return true;
    }

    bool mesh_graph_skeleton(
        ContentRead &read, const Body &mesh, asset::ModelGeometry &output, diagnostics::Failure &failure) {
        Ebx mesh_ebx;
        if (!mesh_ebx.parse(mesh.bytes, failure)) {
            return false;
        }
        if (mesh_ebx.objects.empty()) {
            return invalid_content(failure, "Frostbite mesh has no declared root object");
        }
        const auto root = mesh_ebx.object(0);
        const auto graph_field = root + 40;
        if (mesh_ebx.type(root) != "ece52a9517fd5861e538557f91e125b7" || mesh_ebx.signature(root) != "2f99af0c" ||
            !mesh_ebx.registered(mesh_ebx.import_offsets, graph_field)) {
            return true;
        }
        diagnostics::Failure issue;
        Body graph;
        Ebx graph_ebx;
        std::size_t graph_object;
        if (!referenced_export(read,
                mesh,
                mesh_ebx,
                graph_field,
                "native:frostbite:ebx:22f7ac6ff0a330a1bccdaccc45cdc0ca",
                graph,
                graph_ebx,
                graph_object,
                issue)) {
            if (issue.code == "missing_dependency") {
                return true;
            }
            failure = std::move(issue);
            return false;
        }
        if (graph_ebx.type(graph_object) != "22f7ac6ff0a330a1bccdaccc45cdc0ca" ||
            graph_ebx.signature(graph_object) != "45f5f9da") {
            return true;
        }
        View nodes;
        if (!graph_ebx.array(graph_object + 40, 8, nodes, failure)) {
            return false;
        }
        for (std::size_t index = 0; index < nodes.size(); index += 8) {
            const auto field = nodes.data() - graph_ebx.bytes.data() + index;
            if (!graph_ebx.registered(graph_ebx.import_offsets, field)) {
                continue;
            }
            Body node;
            Ebx node_ebx;
            std::size_t node_object;
            if (!referenced_export(read,
                    graph,
                    graph_ebx,
                    field,
                    "native:frostbite:ebx:bd502fe0b99bd522d5780b45626cc4c4",
                    node,
                    node_ebx,
                    node_object,
                    issue)) {
                if (issue.code == "missing_dependency") {
                    continue;
                }
                failure = std::move(issue);
                return false;
            }
            if (node_ebx.type(node_object) != "bd502fe0b99bd522d5780b45626cc4c4" ||
                node_ebx.signature(node_object) != "b6429a35") {
                continue;
            }
            Body skeleton;
            Ebx skeleton_ebx;
            std::size_t skeleton_object;
            if (!referenced_export(read,
                    node,
                    node_ebx,
                    node_object + 56,
                    skeleton_asset_type,
                    skeleton,
                    skeleton_ebx,
                    skeleton_object,
                    issue)) {
                if (issue.code == "missing_dependency") {
                    continue;
                }
                failure = std::move(issue);
                return false;
            }
            asset::SkeletonData result;
            if (!skeleton_data(skeleton_ebx, skeleton_object, result, failure, read.stop())) {
                return false;
            }
            if (output.skeleton) {
                // 多节点会各自绑定骨架，通用模型不能把它们擅自合并成一个。
                output.skeleton.reset();
                return true;
            }
            output.skeleton = std::move(result);
        }
        if (output.skeleton) {
            output.skeleton_diagnostic->message =
                "Source-space vertices and the graph attachment skeleton are available. The skin palette is unresolved.";
        }
        return true;
    }
}
