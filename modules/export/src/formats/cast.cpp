#include <glaze/csv.hpp>
#include "../generic.hpp"
#include "../image_attachments.hpp"
#include <set>
#include <format>
#include <qcodex/asset/display_name.hpp>
#include <qcodex/localization/message.hpp>
// CAST v1 source model export.
#include "cast.hpp"
#include "../model.hpp"
#include "../geometry.hpp"
#include "../transaction.hpp"
#include "../animation.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <bit>
#include <map>
#include <set>

namespace qcodex::exporting::detail {
    namespace {
        using Bytes = std::vector<std::uint8_t>;
        template<class T> void number(Bytes &out, T value) {
            if constexpr (std::is_floating_point_v<T>) {
                if constexpr (sizeof(T) == 4) {
                    number(out, std::bit_cast<std::uint32_t>(value));
                } else {
                    number(out, std::bit_cast<std::uint64_t>(value));
                }
            } else {
                using U = std::make_unsigned_t<T>;
                const auto bits = static_cast<U>(value);
                for (std::size_t n = 0; n < sizeof(T); ++n) {
                    out.push_back(static_cast<std::uint8_t>(bits >> (n * 8)));
                }
            }
        }
        struct Node {
            std::string tag;
            std::uint64_t id;
            std::vector<Bytes> properties;
            std::vector<Node> children;
            std::set<std::string> names;
            bool prop(std::string name,
                std::array<char, 2> kind,
                std::size_t count,
                std::span<const std::uint8_t> data,
                diagnostics::Failure &operation_failure) {
                if (name.empty() || name.size() > UINT16_MAX || count > UINT32_MAX || !names.insert(name).second) {
                    operation_failure = invalid(qcodex::localization::message(
                        "message.cast.cast_native_fields_conflict_with_existing_fields_or_exceed_format_limits",
                        {name}));
                    return false;
                }
                Bytes bytes{static_cast<std::uint8_t>(kind[0]), static_cast<std::uint8_t>(kind[1])};
                number(bytes, static_cast<std::uint16_t>(name.size()));
                number(bytes, static_cast<std::uint32_t>(count));
                bytes.insert(bytes.end(), name.begin(), name.end());
                bytes.insert(bytes.end(), data.begin(), data.end());
                properties.push_back(std::move(bytes));

                return true;
            }
            bool text(std::string name, std::string_view value, diagnostics::Failure &operation_failure) {
                Bytes bytes(value.begin(), value.end());
                bytes.push_back(0);
                return prop(std::move(name), {'s', 0}, 1, bytes, operation_failure);
            }
            bool integer(std::string name, std::int32_t value, diagnostics::Failure &operation_failure) {
                Bytes bytes;
                number(bytes, value);
                return prop(std::move(name), {'i', 0}, 1, bytes, operation_failure);
            }
            bool floating(std::string name, float value, diagnostics::Failure &operation_failure) {
                Bytes bytes;
                number(bytes, value);
                return prop(std::move(name), {'f', 0}, 1, bytes, operation_failure);
            }
            bool boolean(std::string name, bool value, diagnostics::Failure &operation_failure) {
                Bytes bytes{static_cast<std::uint8_t>(value)};
                return prop(std::move(name), {'b', 0}, 1, bytes, operation_failure);
            }
            bool reference(std::string name, std::uint64_t value, diagnostics::Failure &operation_failure) {
                Bytes bytes;
                number(bytes, value);
                return prop(std::move(name), {'l', 0}, 1, bytes, operation_failure);
            }
            template<std::size_t N>
            bool vectors(std::string name,
                std::span<const std::array<float, N>> values,
                diagnostics::Failure &operation_failure,
                float scale = 1,
                const asset::BoneTransform *placement = nullptr,
                bool position = false) {
                Bytes bytes;
                bytes.reserve(values.size() * N * 4);
                for (auto row : values) {
                    if constexpr (N >= 3) {
                        if (placement) {
                            place_vector(row, *placement, position);
                        }
                    }
                    for (auto value : row) {
                        value *= scale;
                        if (!std::isfinite(value)) {
                            operation_failure = invalid(qcodex::localization::message(
                                "message.cast.cast_coordinate_scaling_exceeds_the_finite_range"));
                            return false;
                        }
                        number(bytes, value);
                    }
                }
                return prop(
                    std::move(name), {static_cast<char>('0' + N), 'v'}, values.size(), bytes, operation_failure);
            }
            bool source(const std::vector<asset::SourceProperty> &fields,
                diagnostics::Failure &operation_failure,
                const std::string &prefix = {}) {
                if (!asset::SourceProperty::validate_all(fields, operation_failure)) {
                    return false;
                }

                for (const auto &property : fields) {
                    if (!std::visit([&](const auto &value) {
                        using T = std::decay_t<decltype(value)>;
                        if constexpr (std::is_same_v<T, std::string>) {
                            if (!text(prefix + property.name, value, operation_failure)) {
                                return false;
                            }

                        } else {
                            using E = typename T::value_type;
                            if constexpr (std::is_same_v<E, asset::Vec2>) {
                                if (!vectors<2>(prefix + property.name, value, operation_failure)) {
                                    return false;
                                }

                            } else if constexpr (std::is_same_v<E, asset::Vec3>) {
                                if (!vectors<3>(prefix + property.name, value, operation_failure)) {
                                    return false;
                                }

                            } else if constexpr (std::is_same_v<E, asset::Vec4>) {
                                if (!vectors<4>(prefix + property.name, value, operation_failure)) {
                                    return false;
                                }

                            } else {
                                constexpr char kind = std::is_same_v<E, std::uint8_t> ? 'b'
                                    : std::is_same_v<E, std::uint16_t>                ? 'h'
                                    : std::is_same_v<E, std::uint32_t>                ? 'i'
                                    : std::is_same_v<E, std::uint64_t>                ? 'l'
                                    : std::is_same_v<E, float>                        ? 'f'
                                                                                      : 'd';
                                Bytes bytes;
                                bytes.reserve(value.size() * sizeof(E));
                                for (auto item : value) {
                                    number(bytes, item);
                                }
                                if (!prop(prefix + property.name, {kind, 0}, value.size(), bytes, operation_failure)) {
                                    return false;
                                }
                            }
                        }
                        return true;
                    }, property.value)) {
                        return false;
                    }
                }

                return true;
            }
            bool bytes(Bytes &operation_output, diagnostics::Failure &operation_failure, std::stop_token stop) const {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                Bytes body;
                for (const auto &p : properties) {
                    body.insert(body.end(), p.begin(), p.end());
                }
                for (const auto &child : children) {
                    Bytes data;
                    if (!child.bytes(data, operation_failure, stop)) {
                        return false;
                    }
                    body.insert(body.end(), data.begin(), data.end());
                }
                if (body.size() > UINT32_MAX - 24) {
                    operation_failure = diagnostics::Failure{
                        "resource_limit", qcodex::localization::message("message.cast.cast_node_exceeds_4_gib")};
                    return false;
                }
                Bytes result(tag.begin(), tag.end());
                number(result, static_cast<std::uint32_t>(body.size() + 24));
                number(result, id);
                number(result, static_cast<std::uint32_t>(properties.size()));
                number(result, static_cast<std::uint32_t>(children.size()));
                result.insert(result.end(), body.begin(), body.end());
                operation_output = std::move(result);
                return true;
            }
        };
    } // namespace
    bool write_cast(const std::filesystem::path &path,
        const ModelExport &prepared,
        std::span<const CastTexturePaths> all_textures,
        float scale,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        const auto &documents = prepared.documents;
        const auto &assembly = prepared.assembly;
        if (documents.empty() || documents.size() != all_textures.size()) {
            operation_failure =
                invalid(localization::message("message.cast.cast_material_texture_path_count_mismatch"));
            return false;
        }
        std::uint64_t next = 1;
        const auto node = [&](std::string tag) {
            return Node{std::move(tag), next++, {}, {}, {}};
        };
        auto root = node("root");
        auto meta = node("meta");
        if (!meta.text("up", "z", operation_failure)) {
            return false;
        }

        root.children.push_back(std::move(meta));
        for (std::size_t document_index = 0; document_index < documents.size(); ++document_index) {
            const auto part_index = document_index % prepared.parts();
            const auto &document = *documents[document_index];
            const auto &textures = all_textures[document_index];

            const auto &data = document.model;
            const auto &appearance = *document.appearance;
            if (textures.size() != appearance.materials.size()) {
                operation_failure =
                    invalid(localization::message("message.cast.cast_material_texture_path_count_mismatch"));
                return false;
            }
            if (!part_index) {
                root.children.push_back(node("modl"));
            }
            auto &model = root.children.back();
            const auto prefix = assembly ? std::format("part_{}_", part_index) : std::string{};
            if (!part_index) {
                auto name =
                    assembly ? assembly->graph->root : asset::display_name(data.name.value_or(data.logical_key));
                if (documents.size() > prepared.parts()) {
                    name += "_lod" + std::to_string(data.selected_lod);
                }
                if (!model.text("n", name, operation_failure) ||
                    !model.integer("lod", static_cast<std::int32_t>(data.selected_lod), operation_failure)) {
                    return false;
                }
            }
            if (!model.source(data.source_properties, operation_failure, prefix)) {
                return false;
            }
            if (assembly) {
                if ((!part_index && !model.floating("assembly_scale", scale, operation_failure)) ||
                    !model.text(prefix + "asset_id", document.asset.asset_id, operation_failure) ||
                    !model.floating(prefix + "units_per_meter", data.source_units_per_meter, operation_failure)) {
                    return false;
                }
                if (data.skeleton) {
                    if (!model.source(data.skeleton->source_properties, operation_failure, prefix + "skeleton_")) {
                        return false;
                    }
                    for (std::size_t i = 0; i < data.skeleton->bones.size(); ++i) {
                        const auto &bone = data.skeleton->bones[i];
                        const auto key = prefix + std::format("bone_{}_", i);
                        if (!model.text(key + "identifier", bone.identifier, operation_failure) ||
                            !model.integer(key + "parent",
                                bone.parent ? static_cast<std::int32_t>(*bone.parent) : -1,
                                operation_failure) ||
                            !model.vectors<3>(key + "lp", std::span(&bone.local.translation, 1), operation_failure) ||
                            !model.vectors<4>(key + "lr", std::span(&bone.local.rotation, 1), operation_failure) ||
                            !model.vectors<3>(
                                key + "wp", std::span(&bone.reference_world.translation, 1), operation_failure) ||
                            !model.vectors<4>(
                                key + "wr", std::span(&bone.reference_world.rotation, 1), operation_failure) ||
                            !model.source(bone.source_properties, operation_failure, key + "source_")) {
                            return false;
                        }
                    }
                }
            }
            const auto *rig = part_index ? nullptr : prepared.rig(document_index);
            if (rig) {
                auto skeleton = node("skel");
                if (!skeleton.source(rig->source_properties, operation_failure)) {
                    return false;
                }
                for (std::size_t i = 0; i < rig->bones.size(); ++i) {
                    if ((stop).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    const auto &b = rig->bones[i];
                    const auto local = reference_local(*rig, i);
                    auto bone = node("bone");
                    if (!bone.text("n", b.name.value_or(b.identifier), operation_failure)) {
                        return false;
                    }

                    if (!bone.integer("p", b.parent ? static_cast<std::int32_t>(*b.parent) : -1, operation_failure)) {
                        return false;
                    }

                    if (!bone.vectors<3>("lp", std::span(&local.translation, 1), operation_failure, scale)) {
                        return false;
                    }

                    if (!bone.vectors<4>("lr", std::span(&local.rotation, 1), operation_failure)) {
                        return false;
                    }

                    if (!bone.vectors<3>(
                            "wp", std::span(&b.reference_world.translation, 1), operation_failure, scale)) {
                        return false;
                    }

                    if (!bone.vectors<4>("wr", std::span(&b.reference_world.rotation, 1), operation_failure)) {
                        return false;
                    }

                    const asset::Vec3 unit = {1, 1, 1};
                    if (!bone.vectors<3>("s", std::span(&unit, 1), operation_failure)) {
                        return false;
                    }

                    if ((assembly && !bone.text("identifier", b.identifier, operation_failure)) ||
                        !bone.source(b.source_properties, operation_failure)) {
                        return false;
                    }

                    skeleton.children.push_back(std::move(bone));
                }
                model.children.push_back(std::move(skeleton));
            }
            std::vector<std::uint64_t> materials;
            for (std::size_t i = 0; i < appearance.materials.size(); ++i) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                const auto &material = appearance.materials[i];
                if (textures[i].size() != material.texture_slots.size()) {
                    operation_failure = invalid(
                        qcodex::localization::message("message.cast.cast_native_material_slot_path_count_mismatch"));
                    return false;
                }
                auto mat = node("matl");
                materials.push_back(mat.id);
                if (!mat.text(
                        "n", asset::display_name(material.name.value_or(material.logical_key)), operation_failure)) {
                    return false;
                }

                if (!mat.text("t", "pbr", operation_failure)) {
                    return false;
                }

                std::set<std::string> occupied;
                std::map<std::string, std::uint64_t> files;
                for (std::size_t s = 0; s < material.texture_slots.size(); ++s) {
                    if (!textures[i][s]) {
                        continue;
                    }
                    const auto &file_path = *textures[i][s];
                    std::uint64_t file_id;
                    const auto found = files.find(file_path);
                    if (found != files.end()) {
                        file_id = found->second;
                    } else {
                        auto file = node("file");
                        file_id = file.id;
                        if (!file.text("p", file_path, operation_failure)) {
                            return false;
                        }

                        mat.children.push_back(std::move(file));
                        files.emplace(file_path, file_id);
                    }
                    const auto &slot = material.texture_slots[s];
                    const auto name = "extra" + std::to_string(slot.index);
                    if (!occupied.insert(name).second) {
                        operation_failure =
                            invalid(qcodex::localization::message("message.cast.duplicate_cast_native_material_slot"));
                        return false;
                    }
                    if (!mat.reference(name, file_id, operation_failure)) {
                        return false;
                    }
                }
                model.children.push_back(std::move(mat));
            }
            // 模型来源及材质只写一次。每次放置独立生成几何，原始通道保持只读。
            for (const auto *part : prepared.instances(document_index)) {
                const auto *placement = part ? &*part->placement : nullptr;
                for (std::size_t i = 0; i < data.meshes.size(); ++i) {
                    if ((stop).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    const auto &mesh_data = data.meshes[i];
                    auto mesh = node("mesh");
                    if (part &&
                        (!mesh.text("n", std::format("node_{}_mesh_{}", part->id, i), operation_failure) ||
                            !mesh.integer("node_id", static_cast<std::int32_t>(part->id), operation_failure) ||
                            !mesh.integer("part_index", static_cast<std::int32_t>(part_index), operation_failure))) {
                        return false;
                    }
                    if (!mesh.vectors<3>("vp", mesh_data.positions, operation_failure, scale, placement, true)) {
                        return false;
                    }

                    if (mesh_data.normals) {
                        if (!mesh.vectors<3>("vn", *mesh_data.normals, operation_failure, 1, placement)) {
                            return false;
                        }
                    }
                    if (mesh_data.tangents) {
                        std::vector<asset::Vec3> xyz;
                        xyz.reserve(mesh_data.tangents->size());
                        for (const auto &t : *mesh_data.tangents) {
                            xyz.push_back({t[0], t[1], t[2]});
                        }
                        if (!mesh.vectors<3>("vt", xyz, operation_failure, 1, placement)) {
                            return false;
                        }
                    }
                    std::int32_t layers = 0;
                    for (const auto &uv : mesh_data.texture_coordinates()) {
                        if (uv.empty()) {
                            continue;
                        }
                        if (!mesh.vectors<2>("u" + std::to_string(layers++), uv, operation_failure)) {
                            return false;
                        }
                    }
                    if (layers) {
                        if (!mesh.integer("ul", layers, operation_failure)) {
                            return false;
                        }
                    }
                    for (std::size_t n = 0; n < mesh_data.vertex_colors().size(); ++n) {
                        Bytes colors;
                        for (auto c : mesh_data.vertex_colors()[n]) {
                            number(colors, c);
                        }
                        if (!mesh.prop("c" + std::to_string(n),
                                {'i', 0},
                                mesh_data.vertex_colors()[n].size(),
                                colors,
                                operation_failure)) {
                            return false;
                        }
                    }
                    if (!mesh_data.vertex_colors().empty()) {
                        if (!mesh.integer(
                                "cl", static_cast<std::int32_t>(mesh_data.vertex_colors().size()), operation_failure)) {
                            return false;
                        }
                    }
                    Bytes indices;
                    for (const auto &triangle : mesh_data.faces()) {
                        for (auto index : triangle) {
                            number(indices, index);
                        }
                    }
                    if (!mesh.prop("f", {'i', 0}, mesh_data.faces().size() * 3, indices, operation_failure)) {
                        return false;
                    }

                    if (const auto material = appearance.model_slots.at(mesh_data.material_slot).material) {
                        if (!mesh.reference("m", materials.at(*material), operation_failure)) {
                            return false;
                        }
                    }
                    if (mesh_data.skin) {
                        // 官方 Blender CAST 插件将 sm=linear 映射到普通 Armature 蒙皮。
                        // 原生混合参数仍保留在来源元数据；导出报告按曲面记录近似。
                        if (!mesh.text("sm", "linear", operation_failure)) {
                            return false;
                        }
                        const auto &skin = *mesh_data.skin;
                        Bytes source_joints;
                        std::size_t maximum = 1;
                        for (const auto &weights : skin.weights) {
                            maximum = (std::max)(maximum,
                                static_cast<std::size_t>(std::ranges::count_if(weights, [](float w) {
                                return w > 0;
                            })));
                        }
                        Bytes joints, weights;
                        for (std::size_t v = 0; v < skin.weights.size(); ++v) {
                            if (v % 4096 == 0) {
                                if ((stop).stop_requested()) {
                                    operation_failure = diagnostics::cancellation_failure();
                                    return false;
                                }
                            }
                            std::size_t count = 0;
                            for (std::size_t n = 0; n < 8; ++n) {
                                if (skin.weights[v][n] > 0) {
                                    auto joint = skin.joints[v][n];
                                    if (part) {
                                        number(source_joints, joint);
                                    }
                                    number(joints, mapped_joint(part, joint));
                                    number(weights, skin.weights[v][n]);
                                    ++count;
                                }
                            }
                            while (count++ < maximum) {
                                if (part) {
                                    number(source_joints, std::uint16_t(0));
                                }
                                number(joints, std::uint16_t(0));
                                number(weights, 0.f);
                            }
                        }
                        if (!mesh.integer("mi", static_cast<std::int32_t>(maximum), operation_failure)) {
                            return false;
                        }

                        if (part &&
                            !mesh.prop("source_joints",
                                {'h', 0},
                                skin.weights.size() * maximum,
                                source_joints,
                                operation_failure)) {
                            return false;
                        }
                        if (!mesh.prop("wb", {'h', 0}, skin.weights.size() * maximum, joints, operation_failure)) {
                            return false;
                        }

                        if (!mesh.prop("wv", {'f', 0}, skin.weights.size() * maximum, weights, operation_failure)) {
                            return false;
                        }
                    }
                    if ((mesh_data.tangents &&
                            !mesh.vectors<4>("tangents", *mesh_data.tangents, operation_failure, 1, placement)) ||
                        !mesh.source(mesh_data.source_properties, operation_failure)) {
                        return false;
                    }

                    model.children.push_back(std::move(mesh));
                }
            }
        }
        Bytes bytes;
        if (!root.bytes(bytes, operation_failure, stop)) {
            return false;
        }
        std::unique_ptr<qcodex::exporting::detail::NewFile> file_owner;
        if (!NewFile::open(path, file_owner, operation_failure)) {
            return false;
        }
        auto &file = *file_owner;
        if (!file.write("cast", operation_failure)) {
            return false;
        }

        Bytes header;
        for (auto value : {1u, 1u, 0u}) {
            number(header, value);
        }
        if (!file.write(
                std::string_view(reinterpret_cast<const char *>(header.data()), header.size()), operation_failure)) {
            return false;
        }

        if (!file.write(
                std::string_view(reinterpret_cast<const char *>(bytes.data()), bytes.size()), operation_failure)) {
            return false;
        }

        if (!file.sync(operation_failure)) {
            return false;
        }

        return file.close(operation_failure);
    }
    bool write_animation_cast(const std::filesystem::path &path,
        AnimationExport &prepared,
        float scale,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        const auto &document = prepared.source->data.animation;
        std::uint64_t next = 1;
        const auto node = [&](std::string tag) {
            return Node{std::move(tag), next++, {}, {}, {}};
        };
        auto root = node("root");
        auto meta = node("meta");
        auto anim = node("anim");
        if (!meta.text("s", "QCoDex", operation_failure)) {
            return false;
        }

        if (!meta.text("up", "z", operation_failure)) {
            return false;
        }

        if (!meta.text("pose", "reference", operation_failure)) {
            return false;
        }

        if (!meta.floating("scale", scale, operation_failure)) {
            return false;
        }

        root.children.push_back(std::move(meta));
        if (!anim.text("n",
                asset::display_name(prepared.source->data.name.value_or(prepared.source->data.logical_key)),
                operation_failure)) {
            return false;
        }

        if (!anim.floating("fr", document.framerate, operation_failure)) {
            return false;
        }

        if (prepared.bound) {
            const auto &skeleton = prepared.bound->skeleton;
            auto skel = node("skel");
            if (!skel.text("pose", "reference", operation_failure)) {
                return false;
            }

            if (!skel.boolean("bpv", skeleton.bind_pose_verified, operation_failure)) {
                return false;
            }

            if (!skel.text("skin", "unavailable", operation_failure)) {
                return false;
            }

            const auto &p = skeleton.payload;
            std::string read_1;
            if (!encode_json_record(
                    glz::obj{"provider_id", p.provider_id, "format", p.format, "version", p.version, "bytes", p.bytes},
                    read_1,
                    operation_failure)) {
                return false;
            }
            if (!skel.text("pp", std::move(read_1), operation_failure)) {
                return false;
            }

            for (std::size_t i = 0; i < skeleton.bones.size(); ++i) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                const auto &b = skeleton.bones[i];
                const auto local = reference_local(skeleton, i);
                auto bone = node("bone");
                if (!bone.text("n", b.name.value_or(b.identifier), operation_failure)) {
                    return false;
                }

                if (!bone.integer("p", b.parent ? static_cast<std::int32_t>(*b.parent) : -1, operation_failure)) {
                    return false;
                }

                if (!bone.vectors<3>("lp", std::span(&local.translation, 1), operation_failure, scale)) {
                    return false;
                }

                if (!bone.vectors<4>("lr", std::span(&local.rotation, 1), operation_failure)) {
                    return false;
                }

                if (!bone.vectors<3>("wp", std::span(&b.reference_world.translation, 1), operation_failure, scale)) {
                    return false;
                }

                if (!bone.vectors<4>("wr", std::span(&b.reference_world.rotation, 1), operation_failure)) {
                    return false;
                }

                const asset::Vec3 unit = {1, 1, 1};
                if (!bone.vectors<3>("s", std::span(&unit, 1), operation_failure)) {
                    return false;
                }

                if (!bone.text("id", b.identifier, operation_failure)) {
                    return false;
                }

                if (b.name) {
                    if (!bone.text("on", *b.name, operation_failure)) {
                        return false;
                    }
                }
                if (!bone.vectors<3>("dlp", std::span(&b.local.translation, 1), operation_failure, scale)) {
                    return false;
                }

                if (!bone.vectors<4>("dlr", std::span(&b.local.rotation, 1), operation_failure)) {
                    return false;
                }

                skel.children.push_back(std::move(bone));
            }
            anim.children.push_back(std::move(skel));
        }
        std::vector<animation::Sample> samples;
        if (!prepared.bound) {
            samples.reserve(document.numframes);
            for (std::uint32_t frame = 0; frame < document.numframes; ++frame) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                samples.emplace_back();
                if (!animation::sample_at(document, float(frame), samples.back(), operation_failure)) {
                    return false;
                }
            }
        }
        const auto curve_node = [&](const std::string &name,
                                    const char *property,
                                    const auto &values,
                                    bool held,
                                    diagnostics::Failure &operation_failure) {
            auto curve = node("curv");
            if (!curve.text("nn", name, operation_failure)) {
                return false;
            }

            if (!curve.text("kp", property, operation_failure)) {
                return false;
            }

            Bytes keys;
            const auto count = held ? std::size_t(1) : values.size();
            const auto maximum = held ? 0 : document.numframes - 1;
            const char kind = maximum <= UINT8_MAX ? 'b' : maximum <= UINT16_MAX ? 'h' : 'i';
            for (std::size_t key = 0; key < count; ++key) {
                if (kind == 'b') {
                    number(keys, static_cast<std::uint8_t>(key));
                } else if (kind == 'h') {
                    number(keys, static_cast<std::uint16_t>(key));
                } else {
                    number(keys, static_cast<std::uint32_t>(key));
                }
            }
            if (!curve.prop("kb", {kind, 0}, count, keys, operation_failure)) {
                return false;
            }

            using V = typename std::decay_t<decltype(values)>::value_type;
            if constexpr (std::is_same_v<V, asset::Vec4>) {
                if (!curve.vectors<4>("kv", std::span(values).first(count), operation_failure)) {
                    return false;
                }

            } else {
                Bytes bytes;
                for (std::size_t i = 0; i < count; ++i) {
                    number(bytes, values[i]);
                }
                if (!curve.prop("kv", {'f', 0}, count, bytes, operation_failure)) {
                    return false;
                }
            }
            if (!curve.text("m", "absolute", operation_failure)) {
                return false;
            }

            anim.children.push_back(std::move(curve));
            return true;
        };
        std::size_t zero_rot = 0;
        for (std::size_t i = 0; i < document.curves.size(); ++i) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            const auto &input = document.curves[i];
            const auto classification = i < document.curve_classes.size() ? document.curve_classes[i]
                : std::holds_alternative<std::monostate>(input.rotation)  ? asset::AnimCurveClass::zero_trans
                                                                          : asset::AnimCurveClass::rot3d_anim;
            if (classification == asset::AnimCurveClass::zero_rot) {
                ++zero_rot;
                continue;
            }
            const bool rotation = classification >= asset::AnimCurveClass::rot2d_anim &&
                classification <= asset::AnimCurveClass::rot3d_static;
            const auto bone = prepared.bound ? prepared.binding.curve_bones.at(i) : std::nullopt;
            const auto name = prepared.bound
                ? (bone ? std::optional(prepared.bound->skeleton.bones.at(*bone).name.value_or(
                              prepared.bound->skeleton.bones.at(*bone).identifier))
                        : std::nullopt)
                : input.bone.identifier;
            if (!name) {
                continue;
            }
            if (rotation) {
                std::vector<asset::Vec4> values;
                values.reserve(document.numframes);
                for (std::size_t f = 0; f < document.numframes; ++f) {
                    values.push_back(prepared.bound
                            ? prepared.frames[f][*bone].rotation
                            : animation::normalize_rotation(samples[f][i].rotation.value_or(asset::Vec4{0, 0, 0, 1})));
                }
                const bool held = std::ranges::all_of(values, [&](const auto &v) {
                    return v == values.front();
                });
                if (held && prepared.bound &&
                    values.front() ==
                        animation::normalize_rotation(prepared.bound->skeleton.bones[*bone].local.rotation)) {
                    continue;
                }
                if (!curve_node(*name, "rq", values, held, operation_failure)) {
                    return false;
                }

            } else {
                std::vector<asset::Vec3> values;
                values.reserve(document.numframes);
                for (std::size_t f = 0; f < document.numframes; ++f) {
                    auto value = prepared.bound
                        ? prepared.frames[f][*bone].translation
                        : samples[f][i].translation.value_or(animation::SampledTranslation{}).target;
                    for (auto &v : value) {
                        v *= scale;
                    }
                    values.push_back(value);
                }
                const bool held = std::ranges::all_of(values, [&](const auto &v) {
                    return v == values.front();
                });
                if (held && prepared.bound) {
                    auto bind = prepared.bound->skeleton.bones[*bone].local.translation;
                    for (auto &v : bind) {
                        v *= scale;
                    }
                    if (values.front() == bind) {
                        continue;
                    }
                }
                for (std::size_t c = 0; c < 3; ++c) {
                    std::vector<float> scalars;
                    for (const auto &v : values) {
                        scalars.push_back(v[c]);
                    }
                    constexpr std::array names = {"tx", "ty", "tz"};
                    if (!curve_node(*name, names[c], scalars, held, operation_failure)) {
                        return false;
                    }
                }
            }
        }
        if (zero_rot) {
            prepared.warnings.push_back(qcodex::localization::message(
                "message.cast.zero_rot_curves_participate_only_in_weight_calculation_and_were_not_exported",
                {std::to_string(zero_rot)}));
        }
        if (anim.children.empty()) {
            operation_failure = diagnostics::Failure{"export_failed",
                qcodex::localization::message("message.cast.animation_has_no_exportable_bone_channels")};
            return false;
        }
        // 与官方 v2.01 Blender 插件的 NotificationTrack / importNotificationTrackNode 保持一致：
        // https://github.com/dtzxporter/cast/releases/tag/v2.01
        // anim 下的 ntif 使用 n 文本与 kb 无符号整数帧数组；同名事件共用轨道，保留重复触发。
        std::map<std::string, std::vector<std::uint32_t>> notifications;
        for (const auto &event : document.events) {
            if (stop.stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto &identifier =
                event.identifier_index < document.identifiers.size() && document.identifiers[event.identifier_index]
                ? document.identifiers[event.identifier_index]
                : event.identifier;
            if (!identifier || identifier->empty()) {
                prepared.warnings.push_back(
                    localization::message("message.cast.notification_without_identifier_was_not_exported",
                        {event.identifier_index, event.frame_absolute}));
                continue;
            }
            const double frame = std::round(double(event.frame_absolute));
            if (!std::isfinite(event.frame_absolute) || event.frame_absolute < 0 || frame > UINT32_MAX) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    localization::message("message.cast.notification_has_an_invalid_frame_coordinate", {*identifier})};
                return false;
            }
            notifications[*identifier].push_back(static_cast<std::uint32_t>(frame));
        }
        for (const auto &[name, frames] : notifications) {
            if (stop.stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }
            auto notification = node("ntif");
            if (!notification.text("n", name, operation_failure)) {
                return false;
            }
            const auto maximum = *std::ranges::max_element(frames);
            const char kind = maximum <= UINT8_MAX ? 'b' : maximum <= UINT16_MAX ? 'h' : 'i';
            Bytes keys;
            for (const auto frame : frames) {
                if (kind == 'b') {
                    number(keys, static_cast<std::uint8_t>(frame));
                } else if (kind == 'h') {
                    number(keys, static_cast<std::uint16_t>(frame));
                } else {
                    number(keys, frame);
                }
            }
            if (!notification.prop("kb", {kind, 0}, frames.size(), keys, operation_failure)) {
                return false;
            }
            anim.children.push_back(std::move(notification));
        }
        root.children.push_back(std::move(anim));
        Bytes bytes;
        if (!root.bytes(bytes, operation_failure, stop)) {
            return false;
        }
        std::unique_ptr<qcodex::exporting::detail::NewFile> file_owner;
        if (!NewFile::open(path, file_owner, operation_failure)) {
            return false;
        }
        auto &file = *file_owner;
        if (!file.write("cast", operation_failure)) {
            return false;
        }

        Bytes header;
        for (auto v : {1u, 1u, 0u}) {
            number(header, v);
        }
        if (!file.write(
                std::string_view(reinterpret_cast<const char *>(header.data()), header.size()), operation_failure)) {
            return false;
        }

        if (!file.write(
                std::string_view(reinterpret_cast<const char *>(bytes.data()), bytes.size()), operation_failure)) {
            return false;
        }

        if (!file.sync(operation_failure)) {
            return false;
        }

        return file.close(operation_failure);
    }
} // namespace qcodex::exporting::detail

#include "../source_exporter.hpp"
#include "../animation.hpp"
namespace qcodex::exporting::detail {
    namespace {
        bool material_text(const asset::SourceModel &source,
            std::size_t n,
            std::span<const std::optional<std::string>> paths,
            Transaction &transaction,
            std::set<std::string> &written,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            const auto &material = source.appearance->materials[n];
            std::string label;
            if (!safe_name(material.name.value_or(material.logical_key), label, operation_failure)) {
                return false;
            }
            std::string images = "semantic,image_name\n";
            const auto row = [&](std::uint32_t semantic, std::uint32_t slot, diagnostics::Failure &operation_failure) {
                const auto found = std::ranges::find(material.texture_slots, slot, &asset::MaterialTextureSlot::index);
                if (found == material.texture_slots.end() || !found->image) {
                    return true;
                }
                const auto &image = source.appearance->images.at(*found->image).description;
                std::string name;
                if (paths[*found->image]) {
                    std::filesystem::path read_1;
                    if (!io::decode_path(*paths[*found->image], read_1, operation_failure)) {
                        return false;
                    }
                    std::string read_2;
                    if (!io::encode_path(std::move(read_1).stem(), read_2, operation_failure)) {
                        return false;
                    }
                    name = std::move(read_2);
                } else {
                    name = asset::display_name(image.name.value_or(image.logical_key));
                }
                const std::array fields = {std::format("unk_semantic_0x{:X}", semantic), name};
                std::string encoded;
                if (const auto error = glz::write<glz::opts_csv{.use_headers = false}>(std::array{fields}, encoded)) {
                    operation_failure = {"export_failed", glz::format_error(error, encoded)};
                    return false;
                }
                images += encoded;
                return true;
            };
            if (material.native_fields->bindings.empty()) {
                for (const auto &slot : material.texture_slots) {
                    if (!row(slot.index, slot.index, operation_failure)) {
                        return false;
                    }
                }
            } else {
                for (const auto &binding : material.native_fields->bindings) {
                    if (!row(binding.semantic, binding.slot, operation_failure)) {
                        return false;
                    }
                }
            }
            if (!written.insert(label + images).second) {
                return true;
            }
            std::filesystem::path read_1;
            if (!io::decode_path(label + "_images.txt", read_1, operation_failure)) {
                return false;
            }
            std::filesystem::path file;
            if (!transaction.unique(std::move(read_1), file, operation_failure)) {
                return false;
            }
            std::filesystem::path read_2;
            if (!transaction.reserve(file, read_2, operation_failure)) {
                return false;
            }
            std::unique_ptr<qcodex::exporting::detail::NewFile> output_owner;
            if (!NewFile::open(std::move(read_2), output_owner, operation_failure)) {
                return false;
            }
            auto &output = *output_owner;
            if (!output.write(images, operation_failure)) {
                return false;
            }

            if (!output.sync(operation_failure)) {
                return false;
            }

            if (!output.close(operation_failure)) {
                return false;
            }

            std::filesystem::path read_3;
            if (!transaction.dependency_path(file, read_3, operation_failure)) {
                return false;
            }
            file = std::move(read_3);
            if (!transaction.record(file, "material", operation_failure)) {
                return false;
            }

            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            return true;
        }
    } // namespace
    bool encode_cast_model(ModelExport &prepared,
        const ModelConfiguration &config,
        Transaction &transaction,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        std::map<std::string, std::string> written;
        report_linear_skinning(prepared);
        std::set<std::string> material_written;
        std::vector<CastTexturePaths> images;
        for (const auto &document : prepared.documents) {
            const auto &source = *document;
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            CastTexturePaths materials;
            for (std::size_t n = 0; n < source.appearance->materials.size(); ++n) {
                std::vector<std::optional<std::string>> paths;
                if (!encode_images(source,
                        source.asset,
                        *source.appearance,
                        config.textures,
                        config.texture_format,
                        config.allow_missing_textures,
                        transaction,
                        written,
                        prepared.warnings,
                        paths,
                        operation_failure,
                        stop,
                        static_cast<std::uint32_t>(n))) {
                    return false;
                }
                if (!material_text(source, n, paths, transaction, material_written, operation_failure, stop)) {
                    return false;
                }

                std::vector<std::optional<std::string>> slots;
                for (const auto &slot : source.appearance->materials[n].texture_slots) {
                    slots.push_back(slot.image ? paths.at(*slot.image) : std::nullopt);
                }
                materials.push_back(std::move(slots));
            }
            images.push_back(std::move(materials));
        }
        std::filesystem::path file;
        if (!transaction.primary("cast", file, operation_failure)) {
            return false;
        }
        std::filesystem::path path;
        if (!transaction.reserve(file, path, operation_failure)) {
            return false;
        }
        if (!write_cast(path, prepared, images, config.scale, operation_failure, stop)) {
            return false;
        }

        return record_model_lods(prepared, config.scale, transaction, file, operation_failure) &&
            prepared.verify(operation_failure);
    }
    bool encode_cast_animation(AnimationExport &prepared,
        const AnimationConfiguration &config,
        Transaction &transaction,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        std::filesystem::path file;
        if (!transaction.primary("cast", file, operation_failure)) {
            return false;
        }
        std::filesystem::path path;
        if (!transaction.reserve(file, path, operation_failure)) {
            return false;
        }
        if (!write_animation_cast(path, prepared, config.scale, operation_failure, stop)) {
            return false;
        }

        return record_animation(prepared, transaction, file, operation_failure);
    }
    void register_cast(std::vector<ExportFactory> &factories) {
        factories.push_back(source_factory<ModelConfiguration, ModelExport>(
            {"builtin.model.cast", localization::message("message.service.cast_model"), "qcodex.model", "cast"},
            prepare_model,
            encode_cast_model));
        factories.push_back(source_factory<ModelConfiguration, CompositionExport>(
            {"builtin.composition.cast", "Composition CAST", "qcodex.composition", "cast"},
            prepare_composition,
            encode_cast_model));
        factories.push_back(source_factory<AnimationConfiguration, AnimationExport>(
            {"builtin.animation.cast",
                localization::message("message.service.cast_animation"),
                "qcodex.animation",
                "cast"},
            prepare_animation,
            encode_cast_animation));
    }
} // namespace qcodex::exporting::detail
