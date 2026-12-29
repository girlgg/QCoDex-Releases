#include "../native.hpp"
#include "../map_decals.hpp"
#include "../project_geometry.hpp"
#include "../source_exporter.hpp"
#include <qcodex/image/png.hpp>
#include <qcodex/image/pixels.hpp>
#include <cmath>
#include <limits>

namespace qcodex::exporting::detail {
    namespace map_package {
        /// @brief 独立地图读取的来源收据和本次交付的诊断，持有至发布完成。
        struct MapExport {
            static constexpr std::string_view contract = "qcodex.scene";
            asset::SourceScene source;
            std::vector<DecalAtlas> atlases;
            std::vector<Projection> projections;
            std::vector<localization::Text> warnings;
            bool verify(diagnostics::Failure &failure) const {
                if (!source.lease) {
                    failure = {"invalid_export", "Map has no source lease"};
                    return false;
                }
                return source.lease->verify(failure);
            }
            bool inputs(std::string &output, diagnostics::Failure &failure) const {
                std::vector<wire::Component> components;
                return component_records(source.components, components, failure) &&
                    encode_json_record(
                        glz::obj{
                            "components", components, "reader", source.reader_revision, "input", source.input_sha256},
                        output,
                        failure);
            }
        };
        struct OriginalMap : NativeExport {
            static constexpr std::string_view contract = "qcodex.scene";
        };
        bool prepare_map(const PrepareRequest &input,
            const NativeConfiguration &,
            MapExport &result,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto &data = input.source;
            input.inputs.record(false);
            asset::SceneReadOptions options;
            options.native_fields = true;
            options.materials = true;
            options.images = true;
            options.all_images = true;
            options.image_options.native_max_edge = 1024;
            if (!data.catalog.scene(data.installation, data.ref, result.source, failure, options, stop)) {
                return false;
            }
            const auto &scene = result.source.scene;
            if (!result.source.map_scene || result.source.asset != data.ref ||
                scene.source_up_axis != asset::SourceUpAxis::positive_z ||
                !std::isfinite(scene.source_units_per_meter) || scene.source_units_per_meter <= 0) {
                failure = {"invalid_export", "Expected a Z-up map with verified units and matching source"};
                return false;
            }
            if (!scene.validate(failure) ||
                !project_decals(result.source.scene, result.atlases, result.projections, failure, stop)) {
                return false;
            }
            if (result.source.appearance) {
                const auto &appearance = *result.source.appearance;
                unsigned unresolved = 0, missing = 0;
                for (const auto &binding : appearance.model_slots) {
                    if (!binding.material) {
                        ++unresolved;
                    }
                }
                for (const auto &material : appearance.materials) {
                    for (const auto &slot : material.texture_slots) {
                        if (!slot.image && slot.diagnostic && slot.diagnostic->code != "null_image") {
                            ++missing;
                        }
                    }
                }
                for (const auto &input : appearance.images) {
                    if (input.diagnostic || input.description.diagnostic ||
                        input.description.native_payload().empty()) {
                        ++missing;
                    }
                }
                if (unresolved || missing) {
                    result.source.scene.diagnostics.push_back({"partial_map_materials",
                        std::format("Map has {} unresolved material slots and {} unavailable texture inputs",
                            unresolved,
                            missing)});
                }
            }
            for (const auto &item : scene.diagnostics) {
                result.warnings.push_back(item.message);
            }
            return scene.validate(failure);
        }
        /// @brief 原型中的网格按来源档位顺序保存，索引指向去重后的几何流。
        struct Prototype {
            std::uint32_t source_index;
            std::uint32_t lod;
            std::vector<std::uint32_t> meshes;
        };
        struct MeshInfo {
            std::uint32_t source_index, slot;
            std::uint64_t vertices, triangles;
        };
        /// @brief QCI1 小端记录，来源列主序在这里转为三行四列。
        struct Placement {
            std::uint32_t index, prototype, binding, partition, layer, flags, source, stable;
            std::array<float, 12> matrix;
        };
        static_assert(sizeof(Placement) == 80);
        /// @brief 纹理包的 PNG 字节范围。空范围保留不可读取图像的原始身份。
        struct ImageRecord {
            std::string name, asset_id;
            std::uint64_t offset = 0, bytes = 0;
            unsigned mip = 0, format = 0;
            std::string issue;
        };
        struct TextureSlot {
            unsigned slot;
            int image;
            std::vector<unsigned> resources;
            std::string issue;
        };
        /// @brief 仅提供方确认的用途参与自动连线，完整声明表独立保存。
        struct Surface {
            std::string key;
            int base_color = -1, normal = -1, roughness = -1, occlusion = -1, mask = -1;
            std::vector<TextureSlot> textures;
            glz::raw_json native_fields{"{}"};
        };
        struct Surfaces {
            std::vector<ImageRecord> images;
            std::vector<Surface> materials;
            std::vector<int> slots;
            std::vector<std::string> slot_issues;
        };
        /// @brief 连续写入各个图像，不在内存中积累第二份压缩包。
        struct TextureWriter {
            NewFile &file;
            Surfaces &out;
            diagnostics::Failure &failure;
            std::stop_token stop;
            std::uint64_t offset = 4;
            bool png(unsigned w, unsigned h, const std::vector<std::uint8_t> &pixels) {
                std::vector<std::byte> bytes;
                if (!image::encode_png(w, h, pixels, bytes, failure, false, stop) ||
                    !file.write({reinterpret_cast<const char *>(bytes.data()), bytes.size()}, failure)) {
                    return false;
                }
                auto &record = out.images.back();
                record.offset = offset;
                record.bytes = bytes.size();
                offset += bytes.size();
                return true;
            }
            bool image_data(const asset::ImageData &data, std::string id) {
                auto &record = out.images.emplace_back();
                record.name = data.logical_key;
                record.asset_id = std::move(id);
                record.format = data.dxgi_format;
                if (data.diagnostic || !data.selected_mip || *data.selected_mip >= 32 ||
                    data.native_payload().empty()) {
                    record.issue = data.diagnostic ? data.diagnostic->code : "missing_pixels";
                    return true;
                }
                record.mip = *data.selected_mip;
                const auto w = std::max(1u, data.width >> record.mip), h = std::max(1u, data.height >> record.mip);
                std::size_t bytes;
                if (!image::encoded_size(w, h, record.format, bytes, failure)) {
                    return false;
                }
                if (bytes > data.native_payload().size()) {
                    failure = {"invalid_content", "Truncated map texture"};
                    return false;
                }
                std::vector<std::uint8_t> pixels;
                if (!image::display_rgba8(std::span(data.native_payload()).first(bytes),
                        w,
                        h,
                        record.format,
                        pixels,
                        failure,
                        {},
                        stop)) {
                    return false;
                }
                return png(w, h, pixels);
            }
            bool write(const MapExport &prepared) {
                const auto &source = prepared.source;
                if (!file.write("QCT1", failure)) {
                    return false;
                }
                out.slots.resize(source.scene.material_keys.size(), -1);
                out.slot_issues.resize(out.slots.size());
                if (source.appearance) {
                    const auto &appearance = *source.appearance;
                    for (const auto &input : appearance.images) {
                        if (!image_data(input.description, input.source_asset_id)) {
                            return false;
                        }
                        if (input.diagnostic) {
                            out.images.back().issue = input.diagnostic->code;
                        }
                    }
                    for (const auto &input : appearance.materials) {
                        const auto mask = source.coverage_images.find(unsigned(out.materials.size()));
                        auto &m = out.materials.emplace_back();
                        m.key = input.logical_key;
                        m.native_fields.str = input.native_fields->fields_json;
                        if (input.base_color) {
                            m.base_color = int(*input.base_color);
                        }
                        if (mask != source.coverage_images.end()) {
                            m.mask = int(mask->second);
                        }
                        for (const auto &slot : input.texture_slots) {
                            m.textures.push_back({slot.index,
                                slot.image ? int(*slot.image) : -1,
                                slot.resources,
                                slot.diagnostic ? slot.diagnostic->code : ""});
                        }
                    }
                    for (const auto &binding : appearance.model_slots) {
                        if (binding.slot >= out.slots.size()) {
                            failure = {"invalid_content", "Invalid map material slot"};
                            return false;
                        }
                        if (binding.diagnostic) {
                            out.slot_issues[binding.slot] = binding.diagnostic->code;
                        }
                        if (binding.material) {
                            if (*binding.material >= out.materials.size()) {
                                failure = {"invalid_content", "Invalid map material binding"};
                                return false;
                            }
                            out.slots[binding.slot] = int(*binding.material);
                        }
                    }
                }
                for (const auto &atlas : prepared.atlases) {
                    out.slots[atlas.slot] = int(out.materials.size());
                    auto &m = out.materials.emplace_back();
                    m.key = *source.scene.material_keys[atlas.slot];
                    m.base_color = int(out.images.size());
                    out.images.emplace_back().name = m.key + "_Color";
                    if (!png(atlas.edge, atlas.edge, atlas.color)) {
                        return false;
                    }
                    m.mask = int(out.images.size());
                    out.images.emplace_back().name = m.key + "_Mask";
                    if (!png(atlas.edge, atlas.edge, atlas.mask)) {
                        return false;
                    }
                }
                for (const auto &tile : source.surface_tiles) {
                    out.slots[tile.slot] = int(out.materials.size());
                    auto &m = out.materials.emplace_back();
                    m.key = *source.scene.material_keys[tile.slot];
                    auto channel = [&](int &index, const auto &pixels, const char *suffix) {
                        index = int(out.images.size());
                        out.images.emplace_back().name = m.key + suffix;
                        return png(tile.edge, tile.edge, pixels);
                    };
                    if (!channel(m.base_color, tile.color, "_Color") || !channel(m.normal, tile.normal, "_Normal") ||
                        !channel(m.roughness, tile.roughness, "_Roughness") ||
                        !channel(m.occlusion, tile.occlusion, "_AO")) {
                        return false;
                    }
                }
                return true;
            }
        };
        bool encode_map(MapExport &prepared,
            const NativeConfiguration &,
            Transaction &transaction,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto &scene = prepared.source.scene;
            std::filesystem::path geometry, layout, entry, path, textures;
            Surfaces surfaces;
            std::unique_ptr<NewFile> file;
            const auto open = [&](std::string_view ext, std::filesystem::path &relative) {
                return transaction.primary(ext, relative, failure) && transaction.reserve(relative, path, failure) &&
                    NewFile::open(path, file, failure);
            };
            const auto finish = [&](const std::filesystem::path &relative, std::string_view role) {
                return file->sync(failure) && file->close(failure) && transaction.record(relative, role, failure);
            };
            constexpr auto absent = std::numeric_limits<std::uint32_t>::max();
            const std::uint64_t count = scene.instances.size() + scene.model_instances.size();
            if (!count || count >= absent || scene.meshes.size() >= absent || scene.partitions.size() >= absent) {
                failure = {"invalid_geometry", "Map has no static placements or exceeds layout limits"};
                return false;
            }
            if (!open("qcgeo", geometry)) {
                return false;
            }
            std::vector<MeshInfo> library;
            std::vector<Prototype> prototypes;
            std::vector<Placement> placements;
            std::map<std::pair<bool, std::uint32_t>, std::uint32_t> indices;
            std::map<std::uint32_t, std::uint32_t> meshes;
            const auto place =
                [&](bool model, std::uint32_t index, std::uint32_t partition, const asset::SceneTransform &m) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto [pos, added] =
                    indices.try_emplace({model, index}, static_cast<std::uint32_t>(prototypes.size()));
                if (added) {
                    Prototype prototype{index, 0, {}};
                    if (model) {
                        const auto &lods = scene.models[index].lods;
                        while (prototype.lod < lods.size() && lods[prototype.lod].meshes.empty()) {
                            ++prototype.lod;
                        }
                        if (prototype.lod == lods.size()) {
                            failure = {"invalid_geometry", "Placed model has no readable LOD"};
                            return false;
                        }
                        prototype.meshes = lods[prototype.lod].meshes;
                    } else {
                        prototype.meshes.push_back(index);
                    }
                    for (auto &id : prototype.meshes) {
                        const auto [it, fresh] = meshes.try_emplace(id, static_cast<std::uint32_t>(library.size()));
                        if (fresh) {
                            const auto &mesh = scene.meshes[id];
                            if (!emit_project_mesh(mesh, [&](std::string_view bytes) {
                                return file->write(bytes, failure);
                            })) {
                                return false;
                            }
                            library.push_back({id, scene.meshes.slot(id), mesh.positions.size(), mesh.faces().size()});
                        }
                        id = it->second;
                    }
                    prototypes.push_back(std::move(prototype));
                }
                placements.push_back({static_cast<std::uint32_t>(placements.size()),
                    pos->second,
                    absent,
                    partition,
                    model ? 1u : 0u,
                    0,
                    absent,
                    absent,
                    {m[0], m[4], m[8], m[12], m[1], m[5], m[9], m[13], m[2], m[6], m[10], m[14]}});
                return true;
            };
            for (const auto &item : scene.instances) {
                if (!place(false, item.mesh_index, item.partition, item.transform)) {
                    return false;
                }
            }
            for (const auto &item : scene.model_instances) {
                if (!place(true, item.model_index, item.partition, item.transform)) {
                    return false;
                }
            }
            const std::uint32_t stride = sizeof(Placement);
            if (!finish(geometry, "geometry") || !open("qci", layout) || !file->write("QCI1", failure) ||
                !file->write({reinterpret_cast<const char *>(&stride), sizeof(stride)}, failure) ||
                !file->write({reinterpret_cast<const char *>(&count), sizeof(count)}, failure) ||
                !file->write({reinterpret_cast<const char *>(placements.data()), placements.size() * sizeof(Placement)},
                    failure) ||
                !finish(layout, "layout") || !open("qctex", textures) ||
                !TextureWriter{*file, surfaces, failure, stop}.write(prepared) || !finish(textures, "textures") ||
                !open("qcmap", entry)) {
                return false;
            }
            std::vector<std::string> partitions, diagnostics;
            for (const auto &part : scene.partitions) {
                partitions.push_back(localization::render(part.label));
            }
            for (const auto &issue : scene.diagnostics) {
                diagnostics.push_back(issue.code);
            }
            std::string json;
            return encode_json_record(glz::obj{"schema",
                                          "qcodex.map/2",
                                          "surfaces",
                                          surfaces,
                                          "projections",
                                          prepared.projections,
                                          "ground_cover",
                                          prepared.source.ground_cover,
                                          "asset_id",
                                          prepared.source.asset.asset_id,
                                          "units_per_meter",
                                          scene.source_units_per_meter,
                                          "partitions",
                                          partitions,
                                          "meshes",
                                          library,
                                          "prototypes",
                                          prototypes,
                                          "placements",
                                          count,
                                          "direct",
                                          scene.instances.size(),
                                          "models",
                                          scene.model_instances.size(),
                                          "diagnostics",
                                          diagnostics,
                                          "files",
                                          transaction.recorded_files()},
                       json,
                       failure) &&
                file->write(json, failure) && finish(entry, "primary");
        }
    }
    void register_map(std::vector<ExportFactory> &factories) {
        using namespace map_package;
        factories.push_back(source_factory<NativeConfiguration, MapExport>(
            {"builtin.scene.package", "Map package (Blender / Unreal)", "qcodex.scene", "qcmap"},
            prepare_map,
            encode_map));
        factories.push_back(source_factory<NativeConfiguration, OriginalMap>(
            {"builtin.scene.original",
                localization::message("message.service.native_extraction"),
                "qcodex.scene",
                "original"},
            [](const PrepareRequest &request,
                const NativeConfiguration &,
                OriginalMap &output,
                diagnostics::Failure &failure,
                std::stop_token stop) {
            return prepare_native(request, output, failure, stop);
        },
            [](OriginalMap &value,
                const NativeConfiguration &,
                Transaction &transaction,
                diagnostics::Failure &failure,
                std::stop_token stop) {
            return encode_native(value, transaction, failure, stop);
        }));
    }
}
