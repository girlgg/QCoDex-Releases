#include <qcodex/export/assembly_cast.hpp>
#include <qcodex/animation/animation.hpp>
#include <qcodex/composition/model.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/io/path.hpp>
#include "formats/cast.hpp"
#include "model.hpp"
#include <format>

namespace qcodex::exporting {
    namespace {
        bool place_mesh(asset::MeshData &mesh,
            const composition::ModelPart &part,
            bool follow_root,
            std::size_t bone_count,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto &transform = part.reference;
            for (std::size_t n = 0; n < mesh.positions.size(); ++n) {
                if ((n & 4095) == 0 && stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                auto position = animation::rotate(transform.rotation, mesh.positions[n]);
                for (std::size_t axis = 0; axis < position.size(); ++axis) {
                    position[axis] += transform.translation[axis];
                }
                mesh.positions[n] = position;
                if (mesh.normals) {
                    auto &normal = (*mesh.normals)[n];
                    normal = animation::rotate(transform.rotation, normal);
                }
                if (mesh.tangents) {
                    auto &tangent = (*mesh.tangents)[n];
                    const auto xyz = animation::rotate(transform.rotation, {tangent[0], tangent[1], tangent[2]});
                    tangent = {xyz[0], xyz[1], xyz[2], tangent[3]};
                }
            }
            if (mesh.skin) {
                for (auto &joints : mesh.skin->joints) {
                    for (auto &joint : joints) {
                        if (joint >= part.bone_map.size() || part.bone_map[joint] >= bone_count) {
                            failure = {"invalid_bone_map", "A configuration part has an invalid skin joint mapping"};
                            return false;
                        }
                        joint = static_cast<std::uint16_t>(part.bone_map[joint]);
                    }
                }
            } else if (follow_root && !part.bone_map.empty()) {
                if (part.bone_map.front() >= bone_count) {
                    failure = {"invalid_bone_map", "A configuration part has an invalid root bone mapping"};
                    return false;
                }
                mesh.skin.emplace();
                mesh.skin->joints.resize(mesh.positions.size(), {static_cast<std::uint16_t>(part.bone_map.front())});
                mesh.skin->weights.resize(mesh.positions.size(), {1.f});
            }
            return true;
        }

        bool merge(const composition::ModelDocument &assembly,
            std::span<asset::SourceModel> sources,
            std::span<detail::CastTexturePaths> textures,
            asset::SourceModel &output,
            detail::CastTexturePaths &texture_paths,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            output.model.name = assembly.name;
            output.model.logical_key = assembly.logical_key;
            output.model.skeleton = assembly.skeleton;
            output.model.source_units_per_meter = sources.front().model.source_units_per_meter;
            output.model.source_up_axis = sources.front().model.source_up_axis;
            auto &appearance = output.appearance.emplace();
            auto &native = output.native_export.emplace();
            const auto bone_count = assembly.skeleton ? assembly.skeleton->bones.size() : 0;
            native.bone_properties.resize(bone_count);
            for (std::size_t n = 0; n < sources.size(); ++n) {
                auto &source = sources[n];
                const auto &part = assembly.parts[n];
                if (source.model.source_units_per_meter != output.model.source_units_per_meter ||
                    source.model.source_up_axis != output.model.source_up_axis) {
                    failure = {"incompatible_model_coordinates", "Configuration parts use different source coordinates"};
                    return false;
                }
                if (source.model.skeleton && output.model.skeleton) {
                    const auto &source_bones = source.model.skeleton->bones;
                    auto &merged_bones = output.model.skeleton->bones;
                    for (std::size_t i = 0; i < source_bones.size() && i < part.bone_map.size(); ++i) {
                        const auto index = part.bone_map[i];
                        if (index >= merged_bones.size()) {
                            failure = {"invalid_bone_map", "A configuration part has an invalid skeleton mapping"};
                            return false;
                        }
                        auto &bone = merged_bones[index];
                        const auto &fresh = source_bones[i];
                        // Attached roots can map to a different parent bone. Use the
                        // freshly read label only when the native identifiers agree.
                        if (bone.identifier == fresh.identifier && fresh.name &&
                            (!bone.name || *bone.name == bone.identifier)) {
                            bone.name = fresh.name;
                        }
                    }
                }
                const auto image_base = static_cast<std::uint32_t>(appearance.images.size());
                const auto material_base = static_cast<std::uint32_t>(appearance.materials.size());
                for (auto &image : source.appearance->images) {
                    appearance.images.push_back(std::move(image));
                }
                for (auto &material : source.appearance->materials) {
                    for (auto &slot : material.texture_slots) {
                        if (slot.image) {
                            *slot.image += image_base;
                        }
                    }
                    appearance.materials.push_back(std::move(material));
                }
                for (auto &material : source.native_export->materials) {
                    for (auto &slot : material.texture_slots) {
                        if (slot.image) {
                            *slot.image += image_base;
                        }
                    }
                    native.materials.push_back(std::move(material));
                }
                for (auto &paths : textures[n]) {
                    texture_paths.push_back(std::move(paths));
                }
                for (std::size_t m = 0; m < source.model.meshes.size(); ++m) {
                    auto &mesh = source.model.meshes[m];
                    if (!place_mesh(mesh, part, assembly.rigid_parts_follow_roots, bone_count, failure, stop)) {
                        return false;
                    }
                    auto binding = std::move(source.appearance->model_slots[mesh.material_slot]);
                    output.model.material_keys.push_back(std::move(source.model.material_keys[mesh.material_slot]));
                    const auto index = static_cast<std::uint32_t>(output.model.meshes.size());
                    binding.slot = index;
                    if (binding.material) {
                        *binding.material += material_base;
                    }
                    appearance.model_slots.push_back(std::move(binding));
                    mesh.surface_index = mesh.material_slot = index;
                    output.model.meshes.push_back(std::move(mesh));
                    auto &fields = source.native_export->meshes[m];
                    native.meshes.push_back({{}, std::move(fields.uv_layers), std::move(fields.color_layers)});
                }
            }
            output.model.lods.push_back({0, 0, static_cast<std::uint32_t>(output.model.meshes.size()), {}});
            return true;
        }
    }

    bool export_assembly_cast(const catalog::Service &catalog,
        const source::SourceContext &installation,
        const composition::ModelDocument &assembly,
        const std::filesystem::path &folder,
        AssemblyCastMode mode,
        ImageQuality quality,
        std::filesystem::path &destination,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        if (assembly.parts.empty()) {
            failure = {"invalid_export", "The model configuration is empty"};
            return false;
        }
        if (!assembly.verify(failure) || !detail::protect(installation, {}, folder, failure)) {
            return false;
        }

        detail::ModelExport prepared;
        ModelConfiguration config;
        config.lod_mode = LodMode::one;
        config.image.quality = quality;
        for (const auto &part : assembly.parts) {
            config.lod = part.lod().value_or(0);
            detail::ModelExport input;
            if (!detail::prepare_model({catalog, installation, part.asset_ref(), part.name(), {}, {}},
                    {}, config, input, failure, stop)) {
                return false;
            }
            prepared.documents.push_back(std::move(input.documents.front()));
        }

        std::string stem;
        if (!detail::safe_name(assembly.name, stem, failure)) {
            return false;
        }
        io::FileLock lock;
        if (!detail::lock_output(folder, lock, failure, stop)) {
            return false;
        }
        const auto dirname = mode == AssemblyCastMode::merged ? stem : stem + "_parts";
        std::filesystem::path target;
        for (unsigned n = 1;; ++n) {
            std::filesystem::path relative;
            if (!io::decode_path(n == 1 ? dirname : std::format("{}_{}", dirname, n), relative, failure)) {
                return false;
            }
            target = folder / relative;
            bool exists;
            if (!detail::file_system([&](std::error_code &error) {
                    return std::filesystem::exists(target, error);
                }, exists, failure)) {
                return false;
            }
            if (!exists) {
                break;
            }
        }
        std::unique_ptr<detail::Transaction> transaction;
        std::vector<detail::CastTexturePaths> textures;
        if (!detail::Transaction::create(folder, target, stem, transaction, failure, stop) ||
            !detail::prepare_cast_materials(prepared, config, *transaction, textures, failure, stop)) {
            return false;
        }

        const auto write = [&](const auto &model, const auto &images, const std::filesystem::path &name) {
            std::filesystem::path path;
            return transaction->reserve(name, path, failure) &&
                detail::write_cast(path, std::span(&model, 1), std::span(&images, 1), config.scale, failure, stop) &&
                transaction->record(name, "primary", failure);
        };
        if (mode == AssemblyCastMode::merged) {
            asset::SourceModel model;
            detail::CastTexturePaths images;
            std::filesystem::path name;
            if (!merge(assembly, prepared.documents, textures, model, images, failure, stop) ||
                !transaction->primary("cast", name, failure) || !write(model, images, name)) {
                return false;
            }
        } else {
            for (std::size_t n = 0; n < prepared.documents.size(); ++n) {
                std::string part_name;
                std::filesystem::path name;
                const auto &model = prepared.documents[n];
                if (!detail::safe_name(model.model.name.value_or(model.model.logical_key), part_name, failure) ||
                    !io::decode_path(std::format("{:02d}_{}.cast", n + 1, part_name), name, failure) ||
                    !write(model, textures[n], name)) {
                    return false;
                }
            }
        }
        std::filesystem::path published;
        if (!prepared.verify(failure) || !assembly.verify(failure) || !transaction->publish(false, published, failure)) {
            return false;
        }
        destination = std::move(target);
        return true;
    }
}
