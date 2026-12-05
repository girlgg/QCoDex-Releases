#include "ebx.hpp"
#include "transform.hpp"

#include <qcodex/diagnostics/cancellation.hpp>
#include <format>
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

    bool skeleton_bind_pose(const Ebx &ebx,
        std::size_t object,
        View part_overrides,
        CharacterBindPose &output,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const MeshReferenceTransforms *local_motion) {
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
            asset::SceneTransform world, inverse, local;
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
        std::stop_token stop) {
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
            matrices.push_back(skin);
        }
        inactive_joints = std::move(state_joints);
        output = std::move(matrices);
        return true;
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
