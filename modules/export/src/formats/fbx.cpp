#include "fbx.hpp"
#include "../animation.hpp"
#include "../geometry.hpp"
#include "../model.hpp"
#include "../source_exporter.hpp"
#include "../transaction.hpp"
#include <format>
#include <memory>
#include <qcodex/asset/display_name.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/fbx/bridge.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/localization/message.hpp>
#include <set>

namespace qcodex::exporting::detail {
    namespace {
        bool count(std::size_t size, int &result, diagnostics::Failure &failure) {
            if (size > INT_MAX) {
                failure = {"export_failed", localization::message("message.fbx.fbx_scene_exceeds_sdk_index_limits")};
                return false;
            }
            result = static_cast<int>(size);
            return true;
        }
        bool text(const std::string &value, diagnostics::Failure &failure) {
            if (value.find('\0') != std::string::npos) {
                failure = {"export_failed", localization::message("message.fbx.fbx_name_or_path_contains_nul")};
                return false;
            }
            return true;
        }
        bool cancelled(std::stop_token stop, diagnostics::Failure &failure) {
            if (!stop.stop_requested()) {
                return false;
            }
            failure = diagnostics::cancellation_failure();
            return true;
        }
        FbxTransformView transform(const asset::BoneTransform &value, float scale) {
            FbxTransformView result{};
            for (int i = 0; i < 3; ++i) {
                result.translation[i] = double(value.translation[i]) * scale;
            }
            for (int i = 0; i < 4; ++i) {
                result.rotation_xyzw[i] = value.rotation[i];
            }
            return result;
        }
        using Scene = std::unique_ptr<qcodex_fbx_scene, decltype(&qcodex_fbx_destroy)>;
        bool check(qcodex_fbx_scene *scene, int success, diagnostics::Failure &failure) {
            if (success) {
                return true;
            }
            if (qcodex_fbx_error_code(scene) == FbxError::cancelled) {
                failure = diagnostics::cancellation_failure();
            } else {
                failure = {"export_failed",
                    localization::message("message.sdk.fbx_sdk_operation_failed") + ": " + qcodex_fbx_error(scene)};
            }
            return false;
        }
        Scene create_scene(diagnostics::Failure &failure) {
            // Declarations only: source transforms are already scaled, without axis
            // conversion. Keep the established Maya Z-up, metre and FBX 2014 output
            // contract.
            const FbxSceneOptions options{"QCoDex", FbxSceneOptions::maya_z_up, 100., "FBX201400"};
            FbxDiagnostic diagnostic{};
            Scene scene(qcodex_fbx_create(&options, &diagnostic), qcodex_fbx_destroy);
            if (!scene) {
                failure = {"export_failed",
                    localization::message("message.fbx.could_not_create_fbx_sdk_scene") + ": " + diagnostic.detail};
            }
            return scene;
        }
        struct Bone {
            std::string name, identifier, payload, original_rotation, world_rotation;
            int parent = -1;
            FbxTransformView local{}, original{}, world{};
            bool verified = false;
        };
        bool prepare_bones(const asset::SkeletonData &skeleton,
            float scale,
            std::vector<Bone> &bones,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            int bone_count;
            if (!skeleton.validate(failure) || !count(skeleton.bones.size(), bone_count, failure)) {
                return false;
            }
            const auto &p = skeleton.payload;
            std::string payload;
            if (!p.provider_id.empty() &&
                !encode_json_record(
                    glz::obj{"provider_id", p.provider_id, "format", p.format, "version", p.version, "bytes", p.bytes},
                    payload,
                    failure)) {
                return false;
            }
            for (std::size_t i = 0; i < skeleton.bones.size(); ++i) {
                if (cancelled(stop, failure)) {
                    return false;
                }
                const auto &source = skeleton.bones[i];
                Bone bone;
                bone.name = source.name.value_or(source.identifier);
                bone.identifier = source.identifier;
                bone.payload = payload;
                if (source.parent && !count(*source.parent, bone.parent, failure)) {
                    return false;
                }
                bone.local = transform(reference_local(skeleton, i), scale);
                bone.original = transform(source.local, scale);
                bone.world = transform(source.reference_world, scale);
                bone.verified = skeleton.bind_pose_verified;
                if (!encode_json_record(source.local.rotation, bone.original_rotation, failure) ||
                    !encode_json_record(source.reference_world.rotation, bone.world_rotation, failure)) {
                    return false;
                }
                for (const auto *value :
                    {&bone.name, &bone.identifier, &bone.payload, &bone.original_rotation, &bone.world_rotation}) {
                    if (!text(*value, failure)) {
                        return false;
                    }
                }
                bones.push_back(std::move(bone));
            }
            return true;
        }
        bool write_bones(qcodex_fbx_scene *scene,
            const std::vector<Bone> &bones,
            bool skinned,
            float scale,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            for (std::size_t i = 0; i < bones.size(); ++i) {
                if (cancelled(stop, failure)) {
                    return false;
                }
                const auto &bone = bones[i];
                const FbxBoneView view{bone.parent, bone.name.c_str(), bone.local};
                if (!check(scene, qcodex_fbx_bone(scene, &view), failure)) {
                    return false;
                }
                const FbxObjectRef target{FbxObjectKind::bone, static_cast<int>(i)};
                const FbxPropertyView properties[] = {
                    {"QCoDexIdentifier", FbxPropertyType::text, bone.identifier.c_str(), {}},
                    {"QCoDexProviderPayload", FbxPropertyType::text, bone.payload.c_str(), {}},
                    {"QCoDexPoseKind", FbxPropertyType::text, "reference", {}},
                    {"QCoDexSkinning", FbxPropertyType::text, skinned ? "exported" : "unavailable", {}},
                    {"QCoDexDefaultLocalRotation", FbxPropertyType::text, bone.original_rotation.c_str(), {}},
                    {"QCoDexReferenceWorldRotation", FbxPropertyType::text, bone.world_rotation.c_str(), {}},
                    {"QCoDexDefaultLocalTranslation",
                        FbxPropertyType::vector3,
                        nullptr,
                        {bone.original.translation[0], bone.original.translation[1], bone.original.translation[2]}},
                    {"QCoDexReferenceWorldTranslation",
                        FbxPropertyType::vector3,
                        nullptr,
                        {bone.world.translation[0], bone.world.translation[1], bone.world.translation[2]}},
                    {"QCoDexBindPoseVerified", FbxPropertyType::boolean, nullptr, {bone.verified ? 1. : 0.}},
                    {"QCoDexExportScale", FbxPropertyType::number, nullptr, {scale}}};
                for (const auto &property : properties) {
                    if (!check(scene, qcodex_fbx_property(scene, target, &property), failure)) {
                        return false;
                    }
                }
            }
            return true;
        }
        struct Mesh {
            FbxMeshView view{};
            std::string name;
            std::vector<double> positions, bind_translations, bind_rotations, weights;
            std::vector<float> uvs;
            std::vector<asset::Vec3> normals;
            std::vector<asset::Vec4> tangents;
            std::vector<const std::uint32_t *> colors;
            std::vector<int> bones, vertices, clusters;
            bool skinned = false;
        };
        struct Material {
            std::string name;
            std::optional<std::string> image;
        };
        struct Lod {
            std::string name;
            unsigned level;
            bool skinned;
            std::vector<Material> materials;
            std::vector<Bone> bones;
            std::vector<Mesh> meshes;
        };
        bool prepare_lod(const ModelExport &prepared,
            std::size_t first,
            std::span<const std::vector<std::optional<std::string>>> paths,
            float scale,
            Lod &lod,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto *rig = prepared.rig(first);
            if (rig && !prepare_bones(*rig, scale, lod.bones, failure, stop)) {
                return false;
            }
            const auto &base = prepared.documents[first]->model;
            lod.name = prepared.assembly ? prepared.assembly->graph->root
                                         : asset::display_name(base.name.value_or(base.logical_key));
            lod.level = base.selected_lod;
            lod.skinned = false;
            if (!text(lod.name, failure)) {
                return false;
            }
            for (std::size_t n = first; n < first + prepared.parts(); ++n) {
                const auto &document = *prepared.documents[n];
                const auto &model = document.model;
                const auto &appearance = *document.appearance;
                const auto &images = paths[n];
                const auto offset = lod.materials.size();
                if (images.size() != appearance.images.size()) {
                    failure = invalid(localization::message("message.fbx.fbx_image_path_count_mismatch"));
                    return false;
                }
                int index_count;
                if (!count(model.meshes.size(), index_count, failure) ||
                    !count(appearance.materials.size(), index_count, failure)) {
                    return false;
                }
                for (const auto &source : appearance.materials) {
                    Material material{asset::display_name(source.name.value_or(source.logical_key)), {}};
                    if (source.base_color) {
                        if (*source.base_color >= images.size()) {
                            failure =
                                invalid(localization::message("message.fbx.fbx_base_color_image_index_out_of_range"));
                            return false;
                        }
                        material.image = images[*source.base_color];
                    }
                    if (!text(material.name, failure) || (material.image && !text(*material.image, failure))) {
                        return false;
                    }
                    lod.materials.push_back(std::move(material));
                }
                static_assert(sizeof(asset::Vec3) == sizeof(float) * 3 && sizeof(asset::Vec4) == sizeof(float) * 4);
                static_assert(sizeof(std::array<std::uint32_t, 3>) == sizeof(std::uint32_t) * 3);
                for (const auto *part : prepared.instances(n)) {
                    for (std::size_t mesh_index = 0; mesh_index < model.meshes.size(); ++mesh_index) {
                        const auto &source = model.meshes[mesh_index];
                        if (cancelled(stop, failure)) {
                            return false;
                        }
                        Mesh mesh;
                        mesh.name = part
                            ? std::format("node_{}_mesh_{}", part->id, mesh_index)
                            : std::format("surface_{}_slot_{}", source.surface_index, source.material_slot);
                        if (!count(source.positions.size(), mesh.view.vertex_count, failure) ||
                            !count(source.faces().size(), mesh.view.triangle_count, failure)) {
                            return false;
                        }
                        mesh.view.material_local = -1;
                        const auto material = appearance.model_slots.at(source.material_slot).material;
                        if (material && !count(offset + *material, mesh.view.material_local, failure)) {
                            return false;
                        }
                        for (auto vertex : source.positions) {
                            if (part) {
                                place_vector(vertex, *part->placement, true);
                            }
                            for (const auto value : vertex) {
                                mesh.positions.push_back(double(value) * scale);
                            }
                        }
                        mesh.view.normals_xyz = source.normals ? source.normals->front().data() : nullptr;
                        mesh.view.tangents_xyzw = source.tangents ? source.tangents->front().data() : nullptr;
                        if (part && source.normals) {
                            mesh.normals = *source.normals;
                            for (auto &normal : mesh.normals) {
                                place_vector(normal, *part->placement, false);
                            }
                            mesh.view.normals_xyz = mesh.normals.front().data();
                        }
                        if (part && source.tangents) {
                            mesh.tangents = *source.tangents;
                            for (auto &tangent : mesh.tangents) {
                                place_vector(tangent, *part->placement, false);
                            }
                            mesh.view.tangents_xyzw = mesh.tangents.front().data();
                        }
                        mesh.view.triangle_indices = source.faces().front().data();
                        // The format adapter owns the established V flip; the bridge copies UVs.
                        if (!count(source.texture_coordinates().size(), mesh.view.uv_count, failure) ||
                            !count(source.vertex_colors().size(), mesh.view.color_count, failure)) {
                            return false;
                        }
                        for (const auto &colors : source.vertex_colors()) {
                            mesh.colors.push_back(colors.data());
                        }
                        for (const auto &layer : source.texture_coordinates()) {
                            if (layer.empty()) {
                                --mesh.view.uv_count;
                                continue;
                            }
                            for (const auto &uv : layer) {
                                mesh.uvs.push_back(uv[0]);
                                mesh.uvs.push_back(1.f - uv[1]);
                            }
                        }
                        if (export_supported_skin(source)) {
                            lod.skinned = true;
                            mesh.skinned = true;
                            const auto &skin = *source.skin;
                            std::set<std::uint16_t> used;
                            for (std::size_t v = 0; v < skin.weights.size(); ++v) {
                                for (int i = 0; i < 8; ++i) {
                                    if (skin.weights[v][i] > 0) {
                                        used.insert(mapped_joint(part, skin.joints[v][i]));
                                    }
                                }
                            }
                            for (const auto bone : used) {
                                mesh.bones.push_back(bone);
                                const auto &world = rig->bones.at(bone).reference_world;
                                for (auto value : world.translation) {
                                    mesh.bind_translations.push_back(double(value) * scale);
                                }
                                double norm = 0;
                                for (auto value : world.rotation) {
                                    norm += double(value) * value;
                                }
                                norm = std::sqrt(norm);
                                for (auto value : world.rotation) {
                                    mesh.bind_rotations.push_back(value / norm);
                                }
                            }
                            for (std::size_t v = 0; v < skin.weights.size(); ++v) {
                                if (v % 4096 == 0 && cancelled(stop, failure)) {
                                    return false;
                                }
                                for (int i = 0; i < 8; ++i) {
                                    if (skin.weights[v][i] > 0) {
                                        mesh.vertices.push_back(static_cast<int>(v));
                                        mesh.clusters.push_back(static_cast<int>(std::distance(
                                            used.begin(), used.find(mapped_joint(part, skin.joints[v][i])))));
                                        mesh.weights.push_back(skin.weights[v][i]);
                                    }
                                }
                            }
                            int count_value;
                            if (!count(mesh.weights.size(), count_value, failure)) {
                                return false;
                            }
                        }
                        lod.meshes.push_back(std::move(mesh));
                    }
                }
            }
            return true;
        }
        struct WriteContext {
            std::stop_token stop;
            const ProgressSink &progress;
        };
        int report_write(void *value, double percent, const char *) noexcept {
            const auto &context = *static_cast<WriteContext *>(value);
            // This sink is the existing progress notification path, never an SDK
            // operation.
            if (context.progress) {
                context.progress(
                    {"encode", "FBX", static_cast<std::uint64_t>(std::clamp(percent, 0., 100.)), 100, "percent"});
            }
            return !context.stop.stop_requested();
        }
        bool write_file(qcodex_fbx_scene *scene,
            const std::string &path,
            const ProgressSink &progress,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            WriteContext context{stop, progress};
            const FbxWriteControl control{&context, report_write};
            return check(scene, qcodex_fbx_write(scene, path.c_str(), &control), failure) && !cancelled(stop, failure);
        }
    } // namespace
    bool write_fbx(const std::filesystem::path &path,
        const ModelExport &prepared,
        float scale,
        std::span<const std::vector<std::optional<std::string>>> images,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const ProgressSink &progress) {
        if (cancelled(stop, failure)) {
            return false;
        }
        const auto &documents = prepared.documents;
        if (documents.empty() || documents.size() != images.size()) {
            failure = invalid(localization::message("message.fbx.fbx_image_path_count_mismatch"));
            return false;
        }
        // Business JSON, geometry and skin arrays are prepared before acquiring SDK
        // serialization.
        std::vector<Lod> lods(documents.size() / prepared.parts());
        for (std::size_t i = 0; i < lods.size(); ++i) {
            if (!prepare_lod(prepared, i * prepared.parts(), images, scale, lods[i], failure, stop)) {
                return false;
            }
        }
        std::string filename;
        if (!io::encode_path(path, filename, failure) || !text(filename, failure)) {
            return false;
        }
        auto scene = create_scene(failure);
        if (!scene) {
            return false;
        }
        for (const auto &lod : lods) {
            if (cancelled(stop, failure)) {
                return false;
            }
            if (!check(scene.get(),
                    qcodex_fbx_begin_lod(scene.get(), lod.name.c_str(), lod.level, lods.size() > 1),
                    failure)) {
                return false;
            }
            if (lods.size() > 1) {
                const auto level = std::to_string(lod.level);
                const FbxPropertyView property{"QCoDexLOD", FbxPropertyType::text, level.c_str(), {}};
                if (!check(
                        scene.get(), qcodex_fbx_property(scene.get(), {FbxObjectKind::lod, 0}, &property), failure)) {
                    return false;
                }
            }
            for (const auto &material : lod.materials) {
                if (!check(scene.get(),
                        qcodex_fbx_material(
                            scene.get(), material.name.c_str(), material.image ? material.image->c_str() : nullptr),
                        failure)) {
                    return false;
                }
            }
            if (!write_bones(scene.get(), lod.bones, lod.skinned, scale, failure, stop)) {
                return false;
            }
            for (std::size_t i = 0; i < lod.meshes.size(); ++i) {
                if (cancelled(stop, failure)) {
                    return false;
                }
                const auto &mesh = lod.meshes[i];
                auto view = mesh.view;
                view.name = mesh.name.c_str();
                view.positions_xyz = mesh.positions.data();
                view.uvs = mesh.uvs.empty() ? nullptr : mesh.uvs.data();
                view.colors = mesh.colors.data();
                if (!check(scene.get(), qcodex_fbx_mesh(scene.get(), &view), failure)) {
                    return false;
                }
                if (mesh.skinned) {
                    const FbxSkinView skin{static_cast<int>(i),
                        static_cast<int>(mesh.bones.size()),
                        mesh.bones.data(),
                        mesh.bind_translations.data(),
                        mesh.bind_rotations.data(),
                        static_cast<int>(mesh.weights.size()),
                        mesh.vertices.data(),
                        mesh.clusters.data(),
                        mesh.weights.data()};
                    if (!check(scene.get(), qcodex_fbx_skin(scene.get(), &skin), failure)) {
                        return false;
                    }
                }
            }
        }
        return write_file(scene.get(), filename, progress, failure, stop);
    }
    bool write_animation_fbx(const std::filesystem::path &path,
        const AnimationExport &prepared,
        float scale,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const ProgressSink &progress) {
        if (cancelled(stop, failure)) {
            return false;
        }
        const auto &skeleton = prepared.bound->skeleton;
        std::vector<Bone> bones;
        if (!prepare_bones(skeleton, scale, bones, failure, stop)) {
            return false;
        }
        const double fps = prepared.source->data.animation.framerate;
        if (!std::isfinite(fps) || fps <= 0 || prepared.frames.empty()) {
            failure = invalid("FBX animation requires frames and a positive finite frame rate");
            return false;
        }
        int key_count;
        if (!count(prepared.frames.size(), key_count, failure)) {
            return false;
        }
        std::vector<double> times;
        for (std::size_t frame = 0; frame < prepared.frames.size(); ++frame) {
            times.push_back(double(frame) / fps);
        }
        struct Channel {
            int bone;
            FbxChannel kind;
            std::vector<double> values;
        };
        std::vector<Channel> channels;
        for (std::size_t bone = 0; bone < bones.size(); ++bone) {
            if (cancelled(stop, failure)) {
                return false;
            }
            const auto &bind = skeleton.bones[bone].local;
            const auto rotation = animation::normalize_rotation(bind.rotation);
            if (std::ranges::any_of(prepared.frames, [&](const auto &frame) {
                return frame[bone].rotation != rotation;
            })) {
                Channel channel{static_cast<int>(bone), FbxChannel::rotation_xyzw, {}};
                for (const auto &frame : prepared.frames) {
                    for (auto value : frame[bone].rotation) {
                        channel.values.push_back(value);
                    }
                }
                channels.push_back(std::move(channel));
            }
            if (std::ranges::any_of(prepared.frames, [&](const auto &frame) {
                return frame[bone].translation != bind.translation;
            })) {
                Channel channel{static_cast<int>(bone), FbxChannel::translation_xyz, {}};
                for (const auto &frame : prepared.frames) {
                    for (auto value : frame[bone].translation) {
                        channel.values.push_back(double(value) * scale);
                    }
                }
                channels.push_back(std::move(channel));
            }
        }
        if (channels.empty()) {
            failure = {"export_failed",
                localization::message(
                    "message.fbx.the_animation_has_no_bound_pose_changing_bone_channels_fbx_animation_export_is")};
            return false;
        }
        const auto name = asset::display_name(prepared.source->data.name.value_or(prepared.source->data.logical_key));
        std::string filename;
        if (!text(name, failure) || !io::encode_path(path, filename, failure) || !text(filename, failure)) {
            return false;
        }
        auto scene = create_scene(failure);
        if (!scene || !write_bones(scene.get(), bones, false, scale, failure, stop)) {
            return false;
        }
        const FbxAnimationView animation{name.c_str(), times.front(), times.back(), fps};
        if (!check(scene.get(), qcodex_fbx_anim_stack(scene.get(), &animation), failure)) {
            return false;
        }
        for (const auto &channel : channels) {
            if (cancelled(stop, failure)) {
                return false;
            }
            const FbxKeysView keys{channel.bone, channel.kind, key_count, times.data(), channel.values.data()};
            if (!check(scene.get(), qcodex_fbx_anim_keys(scene.get(), &keys), failure)) {
                return false;
            }
        }
        return write_file(scene.get(), filename, progress, failure, stop);
    }
    bool encode_fbx_model(ModelExport &prepared,
        const ModelConfiguration &config,
        Transaction &transaction,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const ProgressSink &progress) {
        ModelImages images;
        std::filesystem::path file, path;
        return prepare_model_attachments(prepared, config, transaction, images, failure, stop) &&
            transaction.primary("fbx", file, failure) && transaction.reserve(file, path, failure) &&
            write_fbx(path, prepared, config.scale, images, failure, stop, progress) &&
            record_model_lods(prepared, config.scale, transaction, file, failure) && prepared.verify(failure);
    }
    bool encode_fbx_animation(AnimationExport &prepared,
        const AnimationConfiguration &config,
        Transaction &transaction,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const ProgressSink &progress) {
        if (!prepared.bound) {
            failure = invalid(localization::message("message.animation.fbx_animation_requires_a_binding_model"));
            return false;
        }
        std::filesystem::path file, path;
        return transaction.primary("fbx", file, failure) && transaction.reserve(file, path, failure) &&
            write_animation_fbx(path, prepared, config.scale, failure, stop, progress) &&
            record_animation(prepared, transaction, file, failure);
    }
    void register_fbx(std::vector<ExportFactory> &factories) {
        factories.push_back(source_factory<ModelConfiguration, ModelExport>(
            {"builtin.model.fbx", localization::message("message.service.fbx_model"), "qcodex.model", "fbx"},
            prepare_supported_model,
            encode_fbx_model));
        factories.push_back(source_factory<ModelConfiguration, CompositionExport>(
            {"builtin.composition.fbx", "Composition FBX", "qcodex.composition", "fbx"},
            prepare_supported_composition,
            encode_fbx_model));
        factories.push_back(source_factory<BoundAnimationOptions, AnimationExport>(
            {"builtin.animation.fbx",
                localization::message("message.service.fbx_animation"),
                "qcodex.animation",
                "fbx"},
            prepare_animation,
            encode_fbx_animation));
    }
} // namespace qcodex::exporting::detail
