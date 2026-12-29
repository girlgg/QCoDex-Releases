#include "scriptable_scene.hpp"
#include "geometry.hpp"
#include "instance_pose.hpp"
#include "model_record.hpp"
#include <algorithm>
#include <cmath>
#include <format>
#include <numbers>

namespace qcodex::asset_readers::ff25::native {
    namespace {
        using namespace geometry;
        using asset::SceneTransform;
        using fastfile::PackageGraph;
        using fastfile::zone::View;

        bool child(const PackageGraph &graph,
            View parent,
            std::size_t slot,
            std::size_t size,
            View &out,
            diagnostics::Failure &failure) {
            std::optional<View> value;
            if (!graph.resolve(parent, slot, value, failure)) {
                return false;
            }
            if (!value || value->size < size) {
                failure = {"input_missing", std::format("FF25 record +0x{:x} requires {} bytes", slot, size)};
                return false;
            }
            return graph.subview(*value, 0, size, out, failure);
        }

        SceneTransform compose(const SceneTransform &parent, const SceneTransform &local) {
            SceneTransform result{};
            for (std::size_t col = 0; col < 4; ++col) {
                for (std::size_t row = 0; row < 4; ++row) {
                    for (std::size_t k = 0; k < 4; ++k) {
                        result[col * 4 + row] += parent[k * 4 + row] * local[col * 4 + k];
                    }
                }
            }
            return result;
        }

        bool vector3(ByteSpan bytes, std::size_t at, asset::Vec3 &out, diagnostics::Failure &failure) {
            for (std::size_t i = 0; i < 3; ++i) {
                if (!f32(bytes, at + 4 * i, out[i], failure)) {
                    return false;
                }
            }
            return true;
        }

        // MP 0xab5ba03 → 0xac3c7c0，位置与角度均为三分量，角度顺序 pitch、yaw、roll。
        bool placement_transform(ByteSpan row, SceneTransform &out, diagnostics::Failure &failure) {
            asset::Vec3 xyz, angles;
            if (!vector3(row, 8, xyz, failure) || !vector3(row, 0x14, angles, failure)) {
                return false;
            }
            const auto [pitch, yaw, roll] = angles;
            constexpr float half_degree = std::numbers::pi_v<float> / 360.f;
            const float sp = std::sin(pitch * half_degree), cp = std::cos(pitch * half_degree);
            const float sy = std::sin(yaw * half_degree), cy = std::cos(yaw * half_degree);
            const float sr = std::sin(roll * half_degree), cr = std::cos(roll * half_degree);
            return instance_pose::rigid_transform(xyz,
                {sr * cp * cy - cr * sp * sy,
                    cr * sp * cy + sr * cp * sy,
                    cr * cp * sy - sr * sp * cy,
                    cr * cp * cy + sr * sp * sy},
                out,
                failure);
        }

        /// @brief 显式挂点只用父骨架原始标识和参考姿态，不依赖词库显示名。
        bool attachment(const PackageGraph &graph,
            View model,
            std::uint64_t tag,
            SceneTransform &transform,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            asset::SkeletonData skeleton;
            if (!read_skeleton(graph, model, skeleton, failure, stop)) {
                return false;
            }
            const auto found = std::ranges::find(skeleton.bones, std::format("{:016x}", tag), &asset::Bone::identifier);
            if (found == skeleton.bones.end()) {
                failure = {
                    "missing_dependency", std::format("Composite attachment {:016x} has no reference bone", tag)};
                return false;
            }
            return instance_pose::rigid_transform(
                found->reference_world.translation, found->reference_world.rotation, transform, failure);
        }
    }

    bool composite_parts(const PackageGraph &graph,
        View root,
        std::vector<ScenePart> &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        // MP 0x3610e50、0x3610980 直接消费展开表，原始表与十个嵌套槽无需重复提交。
        ByteSpan header;
        std::uint16_t count;
        if (!graph.bytes(root, header, failure) || !u16(header, 0x32, count, failure)) {
            return false;
        }
        if (header.size() != 56 || !count) {
            failure = {"input_missing", "XCompositeModel has no verified expanded model table"};
            return false;
        }
        View rows;
        if (!child(graph, root, 0x18, std::size_t(count) * 56, rows, failure)) {
            return false;
        }
        std::vector<ScenePart> parts;
        parts.reserve(count);
        for (std::uint32_t index = 0; index < count; ++index) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            View row;
            ByteSpan bytes;
            std::optional<View> model;
            std::uint64_t tag;
            std::uint32_t parent;
            asset::Vec3 xyz;
            asset::Vec4 q;
            if (!graph.subview(rows, index * 56, 56, row, failure) || !graph.bytes(row, bytes, failure) ||
                !graph.asset_field(row, 0, 8, model, failure) || !u64(bytes, 8, tag, failure) ||
                !u32(bytes, 16, parent, failure) || !vector3(bytes, 20, xyz, failure)) {
                return false;
            }
            if (!model || (parent != UINT32_MAX && parent >= index)) {
                failure = {"invalid_content", std::format("Invalid composite model or parent at row {}", index)};
                return false;
            }
            float norm = 0;
            for (std::size_t i = 0; i < 4; ++i) {
                if (!f32(bytes, 32 + i * 4, q[i], failure)) {
                    return false;
                }
                norm += q[i] * q[i];
            }
            if (!std::isfinite(norm) || std::abs(norm - 1.f) > 0.01f) {
                failure = {"invalid_content", "Invalid composite rotation"};
                return false;
            }
            SceneTransform local;
            if (!instance_pose::rigid_transform(xyz, q, local, failure)) {
                return false;
            }
            // 0xba0a88a、0xb8abed7：共享骨架分支不将特殊键当作父骨骼名。
            if (parent != UINT32_MAX) {
                auto base = parts[parent].transform;
                if (!bytes[0x31] && tag) {
                    SceneTransform bone;
                    if (!attachment(graph, parts[parent].model, tag, bone, failure, stop)) {
                        return false;
                    }
                    base = compose(base, bone);
                }
                local = compose(base, local);
            }
            parts.push_back({*model, local, index, std::format("composite_part:{}", index)});
        }
        output = std::move(parts);
        return true;
    }

    namespace {
        /// @brief 只消费状态零开头直接执行的模型设置；其他事件可能受分支或延迟影响。
        bool initial_model(const PackageGraph &graph,
            View definition,
            std::optional<View> &selected,
            bool &composite,
            diagnostics::Failure &failure) {
            ByteSpan header;
            if (!graph.bytes(definition, header, failure)) {
                return false;
            }
            if (header.size() != 216 && header.size() != 224 && header.size() != 232) {
                failure = {"invalid_content", "Unsupported Scriptable definition size"};
                return false;
            }
            const auto count = header[0x64];
            if (!count) {
                return true;
            }
            View parts;
            if (!child(graph, definition, 0x30, std::size_t(count) * 112, parts, failure)) {
                return false;
            }
            for (std::size_t i = 0; i < count; ++i) {
                View part, state, event, payload;
                ByteSpan bytes;
                std::uint32_t states, events;
                std::uint16_t tag;
                if (!graph.subview(parts, i * 112, 112, part, failure) || !graph.bytes(part, bytes, failure) ||
                    !u32(bytes, 0x30, states, failure)) {
                    return false;
                }
                if (!states) {
                    continue;
                }
                if (!child(graph, part, 0x38, 48, state, failure) || !graph.bytes(state, bytes, failure) ||
                    !u32(bytes, 16, events, failure)) {
                    return false;
                }
                if (!events) {
                    continue;
                }
                if (!child(graph, state, 24, 24, event, failure) || !graph.bytes(event, bytes, failure) ||
                    !u16(bytes, 12, tag, failure)) {
                    return false;
                }
                if (tag != 7) {
                    continue;
                }
                // MP 0xacc7b0f → 0xacc82b0，选择值 1/2 使用不同的类型空间。
                if (!child(graph, event, 16, 32, payload, failure) || !graph.bytes(payload, bytes, failure)) {
                    return false;
                }
                if (bytes[0] != 1 && bytes[0] != 2) {
                    failure = {"semantic_unknown", "Unknown Scriptable model selector"};
                    return false;
                }
                std::optional<View> model;
                const bool group = bytes[0] == 2;
                if (!graph.asset_field(payload, 8, group ? 114u : 8u, model, failure)) {
                    return false;
                }
                if (selected && (selected != model || composite != group)) {
                    failure = {"semantic_unknown", "Multiple initial Scriptable model assignments"};
                    return false;
                }
                selected = model;
                composite = group;
            }
            return true;
        }

        bool map_rows(const PackageGraph &graph,
            std::uint64_t key,
            View &rows,
            std::uint32_t &count,
            diagnostics::Failure &failure) {
            std::optional<View> entities;
            if (!graph.assets_by_name(37, key & fastfile::zone::name_mask, entities, failure)) {
                return false;
            }
            if (!entities) {
                return true;
            }
            std::uint32_t build;
            const auto *layouts = graph.model_layouts(*entities, failure, &build);
            if (!layouts) {
                return false;
            }
            const auto &roots = layouts->features.roots;
            const auto root = roots.find(37);
            const auto *record = root == roots.end() ? nullptr : &root->second.for_build(build);
            if (record && record->wire.size != entities->size) {
                record = layouts->features.root_for_extent(37, entities->size);
            }
            const auto *body = record ? record->child("feature_body") : nullptr;
            if (!body || !body->element || !body->element->child("rows_70")) {
                failure = {"unsupported_layout", "MapEnts Scriptable layout is unavailable"};
                return false;
            }
            ByteSpan header;
            if (!graph.bytes(*entities, header, failure) || !u32(header, body->offset, count, failure)) {
                return false;
            }
            return !count ||
                child(graph,
                    *entities,
                    body->offset + body->element->child("rows_70")->offset,
                    std::size_t(count) * 96,
                    rows,
                    failure);
        }
    }

    bool scriptable_parts(const PackageGraph &graph,
        std::uint64_t key,
        std::vector<ScenePart> &output,
        std::vector<asset::DataDiagnostic> &issues,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        View rows;
        std::uint32_t count = 0;
        diagnostics::Failure lookup;
        if (!map_rows(graph, key, rows, count, lookup)) {
            // Scriptable 是附加摆件。缺失其目录定义时保留诊断，已核验的世界与放置仍可独立读取。
            if (!asset::isolatable_content_error(lookup.code) && lookup.code != "dependency_index_incomplete") {
                failure = std::move(lookup);
                return false;
            }
            issues.push_back({lookup.code, lookup.message});
            return true;
        }
        // 定义仅存对已成功组装的模型的引用，失败结果不进入缓存。
        std::map<View, const std::vector<ScenePart> *> definitions;
        std::map<View, std::vector<ScenePart>> models;
        for (std::uint32_t i = 0; i < count; ++i) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            diagnostics::Failure problem;
            const auto place = [&]() -> bool {
                View row;
                ByteSpan bytes;
                std::optional<View> definition;
                if (!graph.subview(rows, i * 96, 96, row, problem) || !graph.bytes(row, bytes, problem) ||
                    !graph.asset_field(row, 0, 73, definition, problem)) {
                    return false;
                }
                if (!definition) {
                    return true;
                }
                auto entry = definitions.find(*definition);
                if (entry == definitions.end()) {
                    std::optional<View> model;
                    bool composite = false;
                    if (!initial_model(graph, *definition, model, composite, problem)) {
                        return false;
                    }
                    if (!model) {
                        definitions.emplace(*definition, nullptr);
                        return true;
                    }
                    auto found = models.find(*model);
                    if (found == models.end()) {
                        std::vector<ScenePart> parts;
                        if (composite) {
                            if (!composite_parts(graph, *model, parts, problem, stop)) {
                                return false;
                            }
                        } else {
                            constexpr SceneTransform identity = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
                            parts.push_back({*model, identity, 0, "model"});
                        }
                        found = models.emplace(*model, std::move(parts)).first;
                    }
                    entry = definitions.emplace(*definition, &found->second).first;
                }
                if (!entry->second) {
                    return true;
                }
                SceneTransform world;
                if (!placement_transform(bytes, world, problem)) {
                    return false;
                }
                for (const auto &part : *entry->second) {
                    output.push_back({part.model,
                        compose(world, part.transform),
                        i,
                        std::format("scriptable:{}/{}", i, part.label)});
                }
                return true;
            };
            if (!place()) {
                if (!asset::isolatable_content_error(problem.code)) {
                    failure = std::move(problem);
                    return false;
                }
                issues.push_back(
                    {problem.code, localization::message("message.world.scriptable_instance", {i, problem.message})});
            }
        }
        return true;
    }
} // namespace qcodex::asset_readers::ff25::native
