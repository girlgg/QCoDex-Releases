#include "gltf_document.hpp"
#include <qcodex/asset/display_name.hpp>
#include <qcodex/export/naming.hpp>
#include <qcodex/localization/message.hpp>
// glTF 2.0 model export with external buffers.
#include "gltf.hpp"
#include "../model.hpp"
#include "../geometry.hpp"
#include "../transaction.hpp"
#include "../animation.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/io/path.hpp>
#include <bit>
#include <format>
#include <limits>
#include <numbers>

namespace qcodex::exporting::detail {
    namespace {
        namespace format = gltf_document;
        void u32(std::vector<std::uint8_t> &bytes, std::uint32_t v) {
            for (unsigned n = 0; n < 4; ++n) {
                bytes.push_back(static_cast<std::uint8_t>(v >> (8 * n)));
            }
        }
        void u16(std::vector<std::uint8_t> &bytes, std::uint16_t v) {
            bytes.push_back(static_cast<std::uint8_t>(v));
            bytes.push_back(static_cast<std::uint8_t>(v >> 8));
        }
        class Scene {
        public:
            format::Document root;
            std::vector<std::uint8_t> bytes;
            std::stop_token stop;
            template<class T> std::size_t push(std::vector<T> &list, T value) {
                const auto index = list.size();
                list.push_back(std::move(value));
                return index;
            }
            bool accessor(std::span<const std::uint8_t> data,
                std::size_t count,
                const char *type,
                unsigned component,
                std::size_t &operation_output,
                diagnostics::Failure &operation_failure,
                std::optional<unsigned> target = {},
                std::optional<std::vector<float>> minimum = {},
                std::optional<std::vector<float>> maximum = {}) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                while (bytes.size() % 4) {
                    bytes.push_back(0);
                }
                const auto index = push(root.bufferViews, format::BufferView{0, bytes.size(), data.size(), target});
                bytes.insert(bytes.end(), data.begin(), data.end());
                operation_output = push(root.accessors,
                    format::Accessor{index, count, component, type, std::move(minimum), std::move(maximum)});
                return true;
            }
            template<std::size_t N>
            bool floats(std::span<const std::array<float, N>> values,
                const char *type,
                std::size_t &operation_output,
                diagnostics::Failure &operation_failure,
                float scale = 1,
                bool position = false,
                bool converted = false,
                std::optional<unsigned> target = 34962,
                const composition::GraphNode *part = nullptr) {
                std::vector<std::uint8_t> data;
                data.reserve(values.size() * N * 4);
                std::array<float, N> lo, hi;
                lo.fill(std::numeric_limits<float>::infinity());
                hi.fill(-std::numeric_limits<float>::infinity());
                for (std::size_t i = 0; i < values.size(); ++i) {
                    if (i % 4096 == 0) {
                        if ((stop).stop_requested()) {
                            operation_failure = diagnostics::cancellation_failure();
                            return false;
                        }
                    }
                    auto value = values[i];
                    if constexpr (N >= 3) {
                        if (part) {
                            place_vector(value, *part->placement, position);
                        }
                        if (converted) {
                            const auto y = value[1];
                            value[1] = value[2];
                            value[2] = -y;
                        }
                    }
                    for (std::size_t n = 0; n < N; ++n) {
                        const auto v = value[n] * scale;
                        if (!std::isfinite(v)) {
                            operation_failure = diagnostics::Failure{"export_failed",
                                qcodex::localization::message(
                                    "message.gltf.gltf_numeric_scaling_exceeds_the_finite_range")};
                            return false;
                        }
                        u32(data, std::bit_cast<std::uint32_t>(v));
                        lo[n] = (std::min)(lo[n], v);
                        hi[n] = (std::max)(hi[n], v);
                    }
                }
                std::size_t read_1;
                if (!accessor(data,
                        values.size(),
                        type,
                        5126,
                        read_1,
                        operation_failure,
                        target,
                        position ? std::optional(std::vector<float>(lo.begin(), lo.end())) : std::nullopt,
                        position ? std::optional(std::vector<float>(hi.begin(), hi.end())) : std::nullopt)) {
                    return false;
                }
                operation_output = read_1;
                return true;
            }
        };
        std::array<float, 16> inverse_bind(const Matrix &source) {
            Matrix m = source;
            for (std::size_t c = 0; c < 4; ++c) {
                m[1][c] = source[2][c];
                m[2][c] = -source[1][c];
            }
            Matrix inverse{};
            for (std::size_t r = 0; r < 3; ++r) {
                for (std::size_t c = 0; c < 3; ++c) {
                    inverse[r][c] = m[c][r];
                }
                for (std::size_t k = 0; k < 3; ++k) {
                    inverse[r][3] -= inverse[r][k] * m[k][3];
                }
            }
            inverse[3][3] = 1;
            std::array<float, 16> values{};
            for (std::size_t i = 0; i < 16; ++i) {
                values[i] = static_cast<float>(inverse[i % 4][i / 4]);
            }
            return values;
        }
        format::Transform transform(const asset::BoneTransform &t, float scale) {
            auto position = t.translation;
            for (auto &p : position) {
                p *= scale;
            }
            return {position, t.rotation};
        }
        format::Node bone_node(const asset::BoneTransform &local, float scale) {
            const auto value = transform(local, scale);
            format::Node node;
            node.translation = value.translation;
            node.rotation = value.rotation;
            return node;
        }
        format::Payload payload(const asset::ProviderPayload &p) {
            return {p.provider_id, p.format, p.version, {p.bytes.begin(), p.bytes.end()}};
        }
        gltf_document::Skinning skin_summary(const ModelExport &prepared, std::size_t first) {
            std::size_t meshes = 0, vertices = 0, influences = 0;
            for (std::size_t n = first; n < first + prepared.parts(); ++n) {
                const auto count = prepared.instances(n).size();
                for (const auto &mesh : prepared.documents[n]->model.meshes) {
                    if (export_supported_skin(mesh)) {
                        meshes += count;
                        vertices += count * mesh.skin->weights.size();
                        for (const auto &weights : mesh.skin->weights) {
                            influences = (std::max)(influences,
                                static_cast<std::size_t>(std::ranges::count_if(weights, [](float v) {
                                return v > 0;
                            })));
                        }
                    }
                }
            }
            if (!meshes) {
                return "unavailable";
            }
            return gltf_document::SkinSummary{"exported", "linear_blend", influences, 8, meshes, vertices};
        }
    } // namespace
    bool write_gltf(const std::filesystem::path &path,
        const ModelExport &prepared,
        std::size_t first,
        float scale,
        std::span<const std::vector<std::optional<std::string>>> paths,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        const auto *rig = prepared.rig(first);
        Scene scene;
        scene.stop = stop;
        scene.root.nodes.emplace_back();
        std::vector<std::size_t> children;
        std::vector<std::size_t> roots{0};
        std::vector<std::size_t> skeleton_roots;
        const auto skinning = skin_summary(prepared, first);
        bool dds = false;
        for (std::size_t n = first; n < first + prepared.parts(); ++n) {
            const auto &image_paths = paths[n];
            const auto &appearance = *prepared.documents[n]->appearance;
            if (image_paths.size() != appearance.images.size()) {
                operation_failure = invalid(
                    qcodex::localization::message("message.gltf.gltf_image_path_count_does_not_match_the_source"));
                return false;
            }
            std::vector<std::optional<std::size_t>> image_textures(image_paths.size());
            for (std::size_t i = 0; i < image_paths.size(); ++i) {
                if (image_paths[i]) {
                    if ((stop).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    auto uri = *image_paths[i];
                    std::ranges::replace(uri, '\\', '/');
                    const auto &image = appearance.images[i].description;
                    const auto source = scene.push(scene.root.images,
                        format::Image{asset::display_name(image.name.value_or(image.logical_key)), uri});
                    format::Texture texture;
                    std::filesystem::path decoded;
                    if (!io::decode_path(uri, decoded, operation_failure)) {
                        return false;
                    }
                    if (decoded.extension() == L".dds") {
                        texture.extensions = format::TextureExtensions{{source}};
                        dds = true;
                    } else {
                        texture.source = source;
                    }
                    image_textures[i] = scene.push(scene.root.textures, std::move(texture));
                }
            }
            for (const auto &material : appearance.materials) {
                format::MetallicRoughness pbr;
                if (material.base_color) {
                    if (*material.base_color >= image_textures.size()) {
                        operation_failure = invalid(
                            qcodex::localization::message("message.gltf.gltf_base_color_image_index_out_of_range"));
                        return false;
                    }
                    if (image_textures[*material.base_color]) {
                        pbr.baseColorTexture = format::TextureInfo{*image_textures[*material.base_color], 0};
                    }
                }
                scene.push(scene.root.materials,
                    format::Material{
                        asset::display_name(material.name.value_or(material.logical_key)), std::move(pbr)});
            }
        }
        std::optional<std::size_t> skin_index;
        if (rig) {
            const auto &skeleton = *rig;
            const auto base = scene.root.nodes.size();
            std::vector<std::vector<std::size_t>> bone_children(skeleton.bones.size());
            std::vector<std::size_t> bone_roots;
            std::vector<std::size_t> joints;
            for (std::size_t i = 0; i < skeleton.bones.size(); ++i) {
                if (skeleton.bones[i].parent) {
                    bone_children[*skeleton.bones[i].parent].push_back(base + i);
                } else {
                    bone_roots.push_back(base + i);
                }
                joints.push_back(base + i);
            }
            for (std::size_t i = 0; i < skeleton.bones.size(); ++i) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                const auto &b = skeleton.bones[i];
                auto node = bone_node(reference_local(skeleton, i), scale);
                node.name = b.name.value_or(b.identifier);
                if (!bone_children[i].empty()) {
                    node.children = std::move(bone_children[i]);
                }
                node.extras = format::BoneExtras{"reference_bone",
                    b.identifier,
                    b.name,
                    transform(b.local, scale),
                    transform(b.reference_world, scale),
                    "reference",
                    skeleton.bind_pose_verified,
                    payload(skeleton.payload),
                    skinning,
                    scale};
                scene.push(scene.root.nodes, std::move(node));
            }
            if (std::holds_alternative<format::SkinSummary>(skinning)) {
                std::vector<std::array<float, 16>> matrices;
                for (const auto &global : bind_globals(skeleton, scale)) {
                    matrices.push_back(inverse_bind(global));
                }
                std::size_t accessor;
                if (!scene.floats<16>(matrices, "MAT4", accessor, operation_failure, 1, false, false, {})) {
                    return false;
                }
                format::Skin skin{"reference_pose", joints, accessor};
                if (!bone_roots.empty()) {
                    skin.skeleton = bone_roots.size() == 1 ? bone_roots.front() : 0;
                }
                skin_index = scene.push(scene.root.skins, std::move(skin));
            }
            skeleton_roots = std::move(bone_roots);
        }
        std::size_t offset = 0;
        for (std::size_t doc = first; doc < first + prepared.parts(); ++doc) {
            const auto &document = *prepared.documents[doc];
            const auto &appearance = *document.appearance;
            for (const auto *part : prepared.instances(doc)) {
                for (std::size_t m = 0; m < document.model.meshes.size(); ++m) {
                    const auto &mesh = document.model.meshes[m];
                    if ((stop).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    const bool skinned = skin_index && export_supported_skin(mesh);
                    std::size_t read_2;
                    if (!scene.floats<3>(
                            mesh.positions, "VEC3", read_2, operation_failure, scale, true, skinned, 34962, part)) {
                        return false;
                    }
                    std::map<std::string, std::size_t, std::less<>> attributes{{"POSITION", read_2}};
                    if (mesh.normals) {
                        std::size_t read_3;
                        if (!scene.floats<3>(
                                *mesh.normals, "VEC3", read_3, operation_failure, 1, false, skinned, 34962, part)) {
                            return false;
                        }
                        attributes["NORMAL"] = read_3;
                    }
                    if (mesh.tangents) {
                        std::size_t read_4;
                        if (!scene.floats<4>(
                                *mesh.tangents, "VEC4", read_4, operation_failure, 1, false, skinned, 34962, part)) {
                            return false;
                        }
                        attributes["TANGENT"] = read_4;
                    }
                    std::size_t uv_index = 0;
                    for (const auto &layer : mesh.texture_coordinates()) {
                        if (layer.empty()) {
                            continue;
                        }
                        std::size_t accessor;
                        if (!scene.floats<2>(layer, "VEC2", accessor, operation_failure)) {
                            return false;
                        }
                        attributes["TEXCOORD_" + std::to_string(uv_index++)] = accessor;
                    }
                    std::size_t color_index = 0;
                    for (const auto &layer : mesh.vertex_colors()) {
                        std::vector<std::uint8_t> packed;
                        packed.reserve(layer.size() * 4);
                        for (const auto word : layer) {
                            u32(packed, word);
                        }
                        std::size_t accessor;
                        if (!scene.accessor(packed, layer.size(), "VEC4", 5121, accessor, operation_failure, 34962)) {
                            return false;
                        }
                        scene.root.accessors[accessor].normalized = true;
                        attributes["COLOR_" + std::to_string(color_index++)] = accessor;
                    }
                    std::vector<std::uint8_t> indices;
                    indices.reserve(mesh.faces().size() * 12);
                    for (std::size_t n = 0; n < mesh.faces().size(); ++n) {
                        if (n % 4096 == 0) {
                            if ((stop).stop_requested()) {
                                operation_failure = diagnostics::cancellation_failure();
                                return false;
                            }
                        }
                        for (const auto value : mesh.faces()[n]) {
                            u32(indices, value);
                        }
                    }
                    std::size_t index;
                    if (!scene.accessor(
                            indices, mesh.faces().size() * 3, "SCALAR", 5125, index, operation_failure, 34963)) {
                        return false;
                    }
                    if (skinned) {
                        const auto &skin = *mesh.skin;
                        const auto sets = std::ranges::any_of(skin.weights,
                                              [](const auto &w) {
                            return std::ranges::any_of(w.begin() + 4, w.end(), [](float v) {
                                return v > 0;
                            });
                        })
                            ? 2u
                            : 1u;
                        for (unsigned set = 0; set < sets; ++set) {
                            std::vector<std::uint8_t> joints;
                            std::vector<std::array<float, 4>> weights;
                            weights.reserve(skin.weights.size());
                            joints.reserve(skin.joints.size() * 8);
                            for (std::size_t i = 0; i < skin.weights.size(); ++i) {
                                if (i % 4096 == 0) {
                                    if ((stop).stop_requested()) {
                                        operation_failure = diagnostics::cancellation_failure();
                                        return false;
                                    }
                                }
                                std::array<float, 4> values;
                                for (unsigned n = 0; n < 4; ++n) {
                                    const auto slot = set * 4 + n;
                                    values[n] = skin.weights[i][slot];
                                    u16(joints, values[n] > 0 ? mapped_joint(part, skin.joints[i][slot]) : 0);
                                }
                                weights.push_back(values);
                            }
                            std::size_t read_6;
                            if (!scene.accessor(
                                    joints, skin.joints.size(), "VEC4", 5123, read_6, operation_failure, 34962)) {
                                return false;
                            }
                            attributes["JOINTS_" + std::to_string(set)] = read_6;
                            std::size_t read_7;
                            if (!scene.floats<4>(weights, "VEC4", read_7, operation_failure)) {
                                return false;
                            }
                            attributes["WEIGHTS_" + std::to_string(set)] = read_7;
                        }
                    }
                    const auto label = part ? std::format("node_{}_mesh_{}", part->id, m)
                                            : std::format("surface_{}_slot_{}", mesh.surface_index, mesh.material_slot);
                    format::Primitive primitive{std::move(attributes), index, 4};
                    const auto &binding = appearance.model_slots.at(mesh.material_slot);
                    if (binding.material) {
                        if (*binding.material >= appearance.materials.size()) {
                            operation_failure = invalid(
                                qcodex::localization::message("message.gltf.gltf_material_slot_index_out_of_range"));
                            return false;
                        }
                        primitive.material = offset + *binding.material;
                    }
                    const auto mesh_index = scene.push(scene.root.meshes, format::Mesh{label, {std::move(primitive)}});
                    format::Node node;
                    node.name = label;
                    node.mesh = mesh_index;
                    if (skinned) {
                        node.skin = *skin_index;
                    }
                    const auto node_index = scene.push(scene.root.nodes, std::move(node));
                    if (skinned) {
                        roots.push_back(node_index);
                    } else {
                        children.push_back(node_index);
                    }
                }
            }
            offset += appearance.materials.size();
        }
        for (const auto &bone : skeleton_roots) {
            children.push_back(bone);
        }
        const format::SceneExtras metadata{"Z", "reference", rig && rig->bind_pose_verified, skinning, scale};
        const auto q = std::numbers::sqrt2_v<float> / 2;
        scene.root.nodes[0].name = "SourceZUpToGltfYUp";
        scene.root.nodes[0].rotation = asset::Vec4{-q, 0, 0, q};
        scene.root.nodes[0].extras = metadata;
        scene.root.nodes[0].children = std::move(children);
        scene.root.asset.extras = metadata;
        scene.root.scenes.push_back({std::move(roots)});
        if (dds) {
            scene.root.extensionsUsed = {"MSFT_texture_dds"};
            scene.root.extensionsRequired = scene.root.extensionsUsed;
        }
        auto bin_path = path;
        bin_path.replace_extension(L".bin");
        std::string read_8;
        if (!io::encode_path(bin_path.filename(), read_8, operation_failure)) {
            return false;
        }
        scene.push(scene.root.buffers, format::Buffer{scene.bytes.size(), std::move(read_8)});
        std::unique_ptr<qcodex::exporting::detail::NewFile> bin_owner;
        if (!NewFile::open(bin_path, bin_owner, operation_failure)) {
            return false;
        }
        auto &bin = *bin_owner;
        if (!bin.write(std::string_view(reinterpret_cast<const char *>(scene.bytes.data()), scene.bytes.size()),
                operation_failure)) {
            return false;
        }

        if (!bin.sync(operation_failure)) {
            return false;
        }

        if (!bin.close(operation_failure)) {
            return false;
        }

        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        std::unique_ptr<qcodex::exporting::detail::NewFile> json_owner;
        if (!NewFile::open(path, json_owner, operation_failure)) {
            return false;
        }
        auto &json = *json_owner;
        std::string read_9;
        if (!encode_json_record<format::WriteOptions{}>(scene.root, read_9, operation_failure)) {
            return false;
        }
        if (!json.write(std::move(read_9), operation_failure)) {
            return false;
        }

        if (!json.sync(operation_failure)) {
            return false;
        }

        return json.close(operation_failure);
    }
    bool write_animation_gltf(const std::filesystem::path &path,
        const AnimationExport &prepared,
        float scale,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        const auto &skeleton = prepared.bound->skeleton;
        Scene scene;
        scene.stop = stop;
        scene.root.nodes.emplace_back();
        const auto base = scene.root.nodes.size();
        std::vector<std::vector<std::size_t>> children(skeleton.bones.size());
        std::vector<std::size_t> roots;
        for (std::size_t i = 0; i < skeleton.bones.size(); ++i) {
            if (skeleton.bones[i].parent) {
                children[*skeleton.bones[i].parent].push_back(base + i);
            } else {
                roots.push_back(base + i);
            }
        }
        for (std::size_t i = 0; i < skeleton.bones.size(); ++i) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            const auto &b = skeleton.bones[i];
            auto node = bone_node(reference_local(skeleton, i), scale);
            node.name = b.name.value_or(b.identifier);
            if (!children[i].empty()) {
                node.children = std::move(children[i]);
            }
            node.extras = format::BoneExtras{"reference_bone",
                b.identifier,
                b.name,
                transform(b.local, scale),
                transform(b.reference_world, scale),
                "reference",
                skeleton.bind_pose_verified,
                payload(skeleton.payload),
                "unavailable",
                scale};
            scene.push(scene.root.nodes, std::move(node));
        }
        const float fps = prepared.source->data.animation.framerate;
        std::vector<std::uint8_t> times;
        for (std::size_t frame = 0; frame < prepared.frames.size(); ++frame) {
            u32(times, std::bit_cast<std::uint32_t>(float(frame) / fps));
        }
        std::size_t input;
        if (!scene.accessor(times,
                prepared.frames.size(),
                "SCALAR",
                5126,
                input,
                operation_failure,
                {},
                std::vector<float>{0.f},
                std::vector<float>{float(prepared.frames.size() - 1) / fps})) {
            return false;
        }

        std::vector<format::AnimationSampler> samplers;
        std::vector<format::AnimationChannel> channels;
        const auto channel = [&](std::size_t bone, std::size_t output, const char *property) {
            samplers.push_back({input, output, "LINEAR"});
            channels.push_back({samplers.size() - 1, {base + bone, property}});
        };
        for (std::size_t bone = 0; bone < skeleton.bones.size(); ++bone) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            const auto &bind = skeleton.bones[bone].local;
            if (std::ranges::any_of(prepared.frames, [&](const auto &f) {
                return f[bone].translation != bind.translation;
            })) {
                std::vector<asset::Vec3> values;
                for (const auto &f : prepared.frames) {
                    values.push_back(f[bone].translation);
                }
                std::size_t read_1;
                if (!scene.floats<3>(values, "VEC3", read_1, operation_failure, scale, false, false, {})) {
                    return false;
                }

                channel(bone, std::move(read_1), "translation");
            }
            const auto rotation = animation::normalize_rotation(bind.rotation);
            if (std::ranges::any_of(prepared.frames, [&](const auto &f) {
                return f[bone].rotation != rotation;
            })) {
                std::vector<asset::Vec4> values;
                for (const auto &f : prepared.frames) {
                    values.push_back(f[bone].rotation);
                }
                std::size_t read_2;
                if (!scene.floats<4>(values, "VEC4", read_2, operation_failure, 1, false, false, {})) {
                    return false;
                }

                channel(bone, std::move(read_2), "rotation");
            }
        }
        if (channels.empty()) {
            operation_failure = diagnostics::Failure{"export_failed",
                qcodex::localization::message(
                    "message.gltf.the_animation_has_no_bound_pose_changing_bone_channels_gltf_animation_export_is")};
            return false;
        }
        const auto name = asset::display_name(prepared.source->data.name.value_or(prepared.source->data.logical_key));
        scene.push(scene.root.animations,
            format::Animation{name,
                std::move(channels),
                std::move(samplers),
                {localization::render(
                     localization::message("message.gltf.every_frame_0_numframes_1_input_seconds_frame_framerate"),
                     "en"),
                    "lerp_to_target",
                    fps}});
        const format::SceneExtras metadata{"Z",
            "reference",
            skeleton.bind_pose_verified,
            "unavailable",
            scale,
            format::AnimationInfo{name, prepared.frames.size(), fps}};
        const float q = std::numbers::sqrt2_v<float> / 2;
        scene.root.nodes[0].name = "SourceZUpToGltfYUp";
        scene.root.nodes[0].children = std::move(roots);
        scene.root.nodes[0].rotation = asset::Vec4{-q, 0, 0, q};
        scene.root.nodes[0].extras = metadata;
        scene.root.asset.extras = metadata;
        scene.root.scenes.push_back({{0}});
        auto bin_path = path;
        bin_path.replace_extension(L".bin");
        std::string read_3;
        if (!io::encode_path(bin_path.filename(), read_3, operation_failure)) {
            return false;
        }
        scene.push(scene.root.buffers, format::Buffer{scene.bytes.size(), std::move(read_3)});
        std::unique_ptr<qcodex::exporting::detail::NewFile> bin_owner;
        if (!NewFile::open(bin_path, bin_owner, operation_failure)) {
            return false;
        }
        auto &bin = *bin_owner;
        if (!bin.write(std::string_view(reinterpret_cast<const char *>(scene.bytes.data()), scene.bytes.size()),
                operation_failure)) {
            return false;
        }

        if (!bin.sync(operation_failure)) {
            return false;
        }

        if (!bin.close(operation_failure)) {
            return false;
        }

        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        std::unique_ptr<qcodex::exporting::detail::NewFile> json_owner;
        if (!NewFile::open(path, json_owner, operation_failure)) {
            return false;
        }
        auto &json = *json_owner;
        std::string read_4;
        if (!encode_json_record<format::WriteOptions{}>(scene.root, read_4, operation_failure)) {
            return false;
        }
        if (!json.write(std::move(read_4), operation_failure)) {
            return false;
        }

        if (!json.sync(operation_failure)) {
            return false;
        }

        return json.close(operation_failure);
    }
} // namespace qcodex::exporting::detail

#include "../source_exporter.hpp"
namespace qcodex::exporting::detail {
    bool encode_gltf_model(ModelExport &prepared,
        const ModelConfiguration &config,
        Transaction &transaction,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        qcodex::exporting::detail::ModelImages images;
        if (!prepare_model_attachments(prepared, config, transaction, images, operation_failure, stop)) {
            return false;
        }
        for (std::size_t n = 0; n < prepared.documents.size(); n += prepared.parts()) {
            const auto &source = *prepared.documents[n];
            std::filesystem::path file;
            if (!transaction.primary("gltf",
                    file,
                    operation_failure,
                    model_lod_suffix(source.model.selected_lod, prepared.documents.size() / prepared.parts()))) {
                return false;
            }
            auto buffer = file;
            buffer.replace_extension(L".bin");
            std::filesystem::path path;
            if (!transaction.reserve(file, path, operation_failure)) {
                return false;
            }
            if (std::filesystem::path validated_path; !transaction.reserve(buffer, validated_path, operation_failure)) {
                return false;
            }
            if (!write_gltf(path, prepared, n, config.scale, images, operation_failure, stop)) {
                return false;
            }

            if (!transaction.record(file, "primary", operation_failure, glz::obj{"lod", source.model.selected_lod})) {
                return false;
            }

            if (!transaction.record(buffer, "buffer", operation_failure)) {
                return false;
            }
        }
        return record_composition(prepared, transaction, operation_failure) && prepared.verify(operation_failure);
    }
    bool encode_gltf_animation(AnimationExport &prepared,
        const AnimationConfiguration &config,
        Transaction &transaction,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        std::filesystem::path file;
        if (!transaction.primary("gltf", file, operation_failure)) {
            return false;
        }
        std::filesystem::path path;
        if (!transaction.reserve(file, path, operation_failure)) {
            return false;
        }
        if (!prepared.bound) {
            operation_failure =
                invalid(localization::message("message.animation.gltf_animation_requires_a_binding_model"));
            return false;
        }
        std::filesystem::path buffer;
        if (!transaction.primary("bin", buffer, operation_failure)) {
            return false;
        }
        if (std::filesystem::path validated_path; !transaction.reserve(buffer, validated_path, operation_failure)) {
            return false;
        }
        if (!write_animation_gltf(path, prepared, config.scale, operation_failure, stop)) {
            return false;
        }

        if (!record_animation(prepared, transaction, file, operation_failure)) {
            return false;
        }

        return transaction.record(buffer, "buffer", operation_failure);
    }
    void register_gltf(std::vector<ExportFactory> &factories) {
        factories.push_back(
            source_factory<ModelConfiguration, ModelExport>({"builtin.model.gltf",
                                                                localization::message("message.service.gltf_model"),
                                                                "qcodex.model",
                                                                "gltf",
                                                                1,
                                                                1,
                                                                {},
                                                                true},
                prepare_supported_model,
                encode_gltf_model));
        factories.push_back(source_factory<ModelConfiguration, CompositionExport>(
            {"builtin.composition.gltf", "Composition glTF", "qcodex.composition", "gltf", 1, 1, {}, true},
            prepare_supported_composition,
            encode_gltf_model));
        factories.push_back(source_factory<BoundAnimationOptions, AnimationExport>(
            {"builtin.animation.gltf",
                localization::message("message.service.gltf_animation"),
                "qcodex.animation",
                "gltf"},
            prepare_animation,
            encode_gltf_animation));
    }
} // namespace qcodex::exporting::detail
