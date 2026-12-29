#include <qcodex/asset_readers/iw_fastfile/world_surfaces.hpp>
#include <qcodex/cache/contracts.hpp>
// World field layouts and packed geometry. All addresses resolve FF24 serialization,
// never a process, capture, executable, map name or external dump.
#include "scenes.hpp"
#include "../native/model_export.hpp"
#include <qcodex/serialization/cbor.hpp>
#include "../name_rules.hpp"
#include "../composition/roster_names.hpp"
#include <qcodex/io/path.hpp>
#include <qcodex/io/error.hpp>
#include "material_reader.hpp"
#include "images.hpp"
#include "../native/images.hpp"
#include "../native/packed_geometry.hpp"
#include "../native/material_record.hpp"
#include "../native/material_layout.hpp"
#include "../native/model_geometry.hpp"
#include "../native/model_record.hpp"
#include "../native/sun_shadow.hpp"
#include "../native/serialization/rawfile.hpp"
#include "../native/serialization/structured_layouts.hpp"
#include <qcodex/compression/zlib.hpp>
#include <qcodex/asset_readers/iw_fastfile/baked_lighting.hpp>
#include <qcodex/asset_readers/iw_fastfile/native_data.hpp>
#include <qcodex/asset_readers/iw_fastfile/vision.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/image/pixels.hpp>
#include <bit>
#include <charconv>
#include <cmath>
#include <format>
#include <map>
#include <numbers>
#include <set>
#include <tuple>

namespace qcodex::asset_readers::ff24::catalog_detail {
    using native::WorldMeshSnapshot;
    using PlacementSnapshot = native::WorldPlacementSnapshot;
    namespace {
        using namespace native;
        using model_geometry::f32;
        using model_geometry::u16;
        using Memory = serialization::Memory;

        bool array(const Memory &memory,
            std::size_t slot,
            std::size_t count,
            std::size_t stride,
            std::size_t &operation_output,
            diagnostics::Failure &operation_failure) {
            if (stride && count > memory.size() / stride) {
                operation_failure = diagnostics::Failure{"invalid_content", "World array exceeds owned source memory"};
                return false;
            }
            std::optional<std::size_t> at;
            if (!memory.resolve(slot, count * stride, at, operation_failure)) {
                return false;
            }
            if (!at && count) {
                operation_failure = diagnostics::Failure{"missing_dependency", "World array has no loaded source"};
                return false;
            }
            operation_output = at.value_or(0);
            return true;
        }
        /** @brief 每个已解析的传输分区仅取一次介质表，保留地图空间的有向盒。 */
        bool read_zone_media(const Memory &owner,
            std::size_t header,
            std::vector<asset::SceneMediumBox> &boxes,
            diagnostics::Failure &failure) {
            const auto &field = *owner.configuration_record("GraphicsZone").child("array_a0");
            std::optional<std::size_t> table;
            if (!owner.resolve(header + field.offset, field.element->layout.size, table, failure)) {
                return false;
            }
            if (!table) {
                return true;
            }
            const auto &rows = *field.element->child("rows");
            if (rows.stride != 152) {
                failure = {"invalid_content", "Unexpected FF24 medium record size"};
                return false;
            }
            ByteSpan bytes;
            std::uint32_t count;
            std::size_t base;
            if (!owner.bytes(*table, field.element->layout.size, bytes, failure) ||
                !u32(bytes, rows.count_offset, count, failure) ||
                !array(owner, *table + rows.offset, count, rows.stride, base, failure)) {
                return false;
            }
            for (std::size_t i = 0; i < count; ++i) {
                if (!owner.bytes(base + i * rows.stride, rows.stride, bytes, failure)) {
                    return false;
                }
                asset::SceneMediumBox box;
                // +0x18 起连续 60 字节与 GPU OBB 同序。渐隐距离由上传端转为倒数。
                for (unsigned j = 0; j < 3; ++j) {
                    if (!f32(bytes, 24 + j * 4, box.center[j], failure) ||
                        !f32(bytes, 72 + j * 4, box.half_extent[j], failure)) {
                        return false;
                    }
                    for (unsigned k = 0; k < 3; ++k) {
                        if (!f32(bytes, 36 + j * 12 + k * 4, box.axes[j][k], failure)) {
                            return false;
                        }
                    }
                }
                if (!f32(bytes, 96, box.extinction, failure) || !f32(bytes, 100, box.fade_distance, failure) ||
                    !f32(bytes, 112, box.anisotropy, failure)) {
                    return false;
                }
                if (box.valid()) {
                    boxes.push_back(box);
                }
            }
            return true;
        }
        /** @brief 冻结与地图 World 同属一个来源租约的内联和变体回退探针。 */
        bool read_world_fallback_probes(const Memory &memory,
            std::size_t world,
            asset::SceneFallbackProbes &output,
            diagnostics::Failure &failure) {
            const auto &world_layout = memory.configuration_record("GraphicsMap");
            const auto &ambient = *world_layout.child("environment_images");
            const auto &inline_probe = *ambient.element->child("fallback_probe");
            const auto &variants = *world_layout.child("probe_variants");
            ByteSpan fields, count_bytes;
            if (!memory.bytes(
                    world + ambient.offset + inline_probe.offset, inline_probe.element->layout.size, fields, failure) ||
                !memory.bytes(world + variants.count_offset, variants.count_width, count_bytes, failure)) {
                return false;
            }
            // 056f2538–056f2594 从 64 字节变体行复制 58 字节，状态越界时取 World 内联字段。
            asset::SceneFallbackProbes probes;
            probes.inline_probe =
                iw_fastfile::fallback_probe_words(fields.subspan(inline_probe.element->layout.at("words")).first<58>());
            std::uint32_t count;
            if (!u32(count_bytes, 0, count, failure)) {
                return false;
            }
            if (std::bit_cast<std::int32_t>(count) < 0) {
                failure = {"invalid_content", "FF24 World fallback probe count is negative"};
                return false;
            }
            if (count) {
                const auto stride = variants.stride;
                std::size_t position;
                ByteSpan rows;
                if (!array(memory, world + variants.offset, count, stride, position, failure) ||
                    !memory.bytes(position, std::size_t(count) * stride, rows, failure)) {
                    return false;
                }
                for (std::size_t index = 0; index < rows.size(); index += stride) {
                    probes.variants.push_back(iw_fastfile::fallback_probe_words(
                        rows.subspan(index + variants.element->layout.at("words")).first<58>()));
                }
            }
            output = std::move(probes);
            return true;
        }
        /** @brief 由本次冻结引用索引和所有者内已绑定地址取得完整来源。 */
        bool scene_dependency(const Memory &memory,
            ReferenceCandidates &candidates,
            std::uint32_t kind,
            std::size_t header,
            asset::AssetRef &ref,
            diagnostics::Failure &failure) {
            native::ByteSpan raw;
            std::uint64_t key;
            if (!memory.bytes(header, 8, raw, failure) || !u64(raw, 0, key, failure)) {
                return false;
            }
            if (key >> 63) {
                failure = {"missing_dependency", "FF24 map environment requires a bound owned asset"};
                return false;
            }
            std::vector<const catalog::CatalogEntry *> values;
            if (!candidates.find(kind, key, header, values, failure)) {
                return false;
            }
            if (values.size() != 1) {
                failure = {"missing_dependency", "FF24 map environment asset has no unique frozen occurrence"};
                return false;
            }
            ref = values.front()->ref;
            return true;
        }

        /** @brief 按原 World 直属布局冻结 CTSkyLight 的 SVD、列高和可选块图输入。 */
        bool read_world_sky_irradiance(const std::shared_ptr<cache::ICache> &cpu_cache,
            const source::SourceContext &installation,
            const LoadedSource &root,
            std::size_t header,
            const asset::AssetRef &world,
            const catalog::IReferences &references,
            const native::CdnStore &cdn,
            asset::SourceScene &scene,
            ContentLease &lease,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto &memory = root.records;
            const auto &environment = *memory.configuration_record("GraphicsMap").child("environment_images");
            const auto &layout = environment.element->layout;
            const auto environment_base = header + environment.offset;
            ByteSpan fields;
            if (!memory.bytes(environment_base, layout.size, fields, failure)) {
                return false;
            }
            const auto value = [&](std::size_t offset) {
                const auto word = iw_fastfile::data_word(fields.subspan(offset, 4));
                return std::bit_cast<float>(static_cast<std::uint32_t>(word));
            };
            const auto vec4 = [&](std::size_t offset) {
                return asset::Vec4{value(offset), value(offset + 4), value(offset + 8), value(offset + 12)};
            };
            const auto vec3 = [&](std::size_t offset) {
                return asset::Vec3{value(offset), value(offset + 4), value(offset + 8)};
            };
            const auto vec2 = [&](std::size_t offset) {
                return asset::Vec2{value(offset), value(offset + 4)};
            };
            const std::array slots{layout.at("image_0"),
                layout.at("image_8"),
                layout.at("image_10"),
                layout.at("image_18"),
                layout.at("image_188"),
                layout.at("image_190")};
            const auto minimum = vec2(layout.at("sky_minimum_xy"));
            const auto maximum = vec2(layout.at("sky_maximum_xy"));
            // 0571bbb9–0571bc0d 同时要求有效 X 包络和四张原图。
            if (!(maximum[0] > minimum[0]) || std::ranges::any_of(std::span(slots).first<4>(), [&](std::size_t slot) {
                return iw_fastfile::data_word(fields.subspan(slot, 8)) == 0;
            })) {
                return true;
            }
            asset::SceneSkySvd result;
            result.source_layout = asset::SceneSkySvd::SourceLayout::direct_world;
            result.minimum_xy = minimum;
            result.maximum_xy = maximum;
            // Water 008 PS %2415–2416 与 World95e 024 VS %1098–1099 使用同一源空间偏移。
            result.normal_offset = 32.f;
            // 055b0fd8–055b0ffd 注册基础接收距离。普通预览没有 0571bd02 的附加帧偏移。
            result.baked_volume_blend_radius = 4500u;
            result.coefficient_bias = vec3(layout.at("sky_coefficient_bias"));
            result.coefficient_scale = vec3(layout.at("sky_coefficient_scale"));
            result.column_height_ranges = vec4(layout.at("sky_column_height_ranges"));
            result.basis_uv = vec4(layout.at("sky_basis_uv"));
            result.height_uv = vec4(layout.at("sky_height_uv"));
            result.depth_uv = vec2(layout.at("sky_depth_uv"));
            const auto basis_bias = layout.at("sky_basis_bias");
            result.basis_bias = {vec4(basis_bias), vec4(basis_bias + 16)};
            const auto colors = layout.at("sky_lighting_colors");
            result.lighting_colors = {vec3(colors), vec3(colors + 16), vec3(colors + 32)};
            const auto boundary = layout.at("sky_boundary_coefficients");
            result.boundary_coefficients = std::array{vec4(boundary), vec4(boundary + 16)};
            std::array<asset::SceneImageSource *, slots.size()> textures{
                &result.detail_mask, &result.height_map, &result.coefficients, &result.basis};
            std::size_t texture_count = 4;
            if (value(layout.at("sky_block_enable")) > 0.f) {
                auto &blocks = result.blocks.emplace();
                blocks.cell_scale = vec2(layout.at("sky_block_cell_scale"));
                blocks.indirection_scale = vec2(layout.at("sky_block_indirection_scale"));
                blocks.atlas_inv_extent = vec2(layout.at("sky_block_atlas_inv_extent"));
                blocks.secondary_distance = vec2(layout.at("sky_block_secondary_distance"));
                textures[4] = &blocks.indirection;
                textures[5] = &blocks.atlas;
                texture_count = slots.size();
            }
            ReferenceCandidates candidates(root, world, references, stop);
            asset::ImageReadOptions options;
            options.mip = 0;
            options.rgba = false;
            options.native_mips = false;
            auto image_streams = std::make_shared<ContentLease>();
            std::array<asset::SourceImage, slots.size()> sources;
            for (std::size_t index = 0; index < texture_count; ++index) {
                std::optional<std::size_t> address;
                if (!memory.resolve_asset(
                        environment_base + slots[index], 21, memory.root_layout(21).size, address, failure)) {
                    return false;
                }
                if (!address) {
                    failure = {"missing_dependency", "FF24 enabled CTSkyLight texture is unbound"};
                    return false;
                }
                auto &texture = *textures[index];
                auto &source = sources[index];
                if (!scene_dependency(memory, candidates, 21, *address, texture.source, failure) ||
                    !image(cpu_cache,
                        installation,
                        texture.source,
                        options,
                        cdn,
                        source,
                        failure,
                        stop,
                        &references,
                        image_streams.get())) {
                    return false;
                }
                if (source.image.diagnostic) {
                    failure = {source.image.diagnostic->code, source.image.diagnostic->message};
                    return false;
                }
                texture.image = std::move(source.image);
            }
            if (!result.valid()) {
                failure = {"unsupported_layout", "FF24 CTSkyLight inputs differ from the verified World layout"};
                return false;
            }
            for (std::size_t index = 0; index < texture_count; ++index) {
                const auto &source = sources[index];
                if (!source_components(scene, source, failure)) {
                    return false;
                }
                lease.sources.push_back(source.lease);
                const auto &ref = textures[index]->source;
                if (std::ranges::find(scene.dependencies, ref) == scene.dependencies.end()) {
                    scene.dependencies.push_back(ref);
                }
                for (const auto &dependency : source.dependencies) {
                    if (std::ranges::find(scene.dependencies, dependency) == scene.dependencies.end()) {
                        scene.dependencies.push_back(dependency);
                    }
                }
            }
            if (image_streams->streams) {
                if (!stream_components(scene, *image_streams, failure)) {
                    return false;
                }
                lease.sources.push_back(std::move(image_streams));
            }
            scene.scene.sky_svd = std::move(result);
            return true;
        }

        /** @brief 同一 FF24 World 的原地图分区文件表，借用已冻结的 StreamingInfo 正文。 */
        struct WorldTransientFiles {
            ResolvedRecord directory;
            std::size_t files = 0;
            std::uint32_t count = 0;
        };

        /** @brief 核对 World 所属 FastFile 中同键 StreamingInfo 的原文件索引。 */
        bool read_world_transient_files(ReferenceCandidates &candidates,
            Dependencies &dependencies,
            const asset::AssetRef &world,
            std::uint64_t key,
            WorldTransientFiles &output,
            diagnostics::Failure &failure) {
            std::vector<const catalog::CatalogEntry *> entries;
            if (!candidates.find(80, key, std::nullopt, entries, failure)) {
                return false;
            }
            const asset::AssetRef *ref = nullptr;
            for (const auto *entry : entries) {
                const auto &candidate = entry->ref;
                if (candidate.source_id == world.source_id && candidate.source_generation == world.source_generation &&
                    candidate.source_revision == world.source_revision) {
                    if (ref) {
                        failure = {"missing_dependency", "FF24 World StreamingInfo occurrence is ambiguous"};
                        return false;
                    }
                    ref = &candidate;
                }
            }
            if (!ref) {
                failure = {"missing_dependency", "FF24 World has no matching StreamingInfo occurrence"};
                return false;
            }
            WorldTransientFiles result;
            if (!dependencies.read_candidate(*ref, result.directory, failure)) {
                return false;
            }
            const auto &memory = result.directory.source->records;
            const auto &root = *memory.root_layout(80).structured;
            const auto &directory = *root.child("directory");
            const auto &files = *directory.element->child("transient_files");
            std::optional<std::size_t> source;
            if (!memory.resolve(result.directory.header + directory.offset, directory.stride, source, failure)) {
                return false;
            }
            if (!source) {
                failure = {"missing_dependency", "FF24 World StreamingInfo has no transient file directory"};
                return false;
            }
            ByteSpan count;
            if (!memory.bytes(*source + files.count_offset, files.count_width, count, failure) ||
                !u32(count, 0, result.count, failure) ||
                !array(memory, *source + files.offset, result.count, files.stride, result.files, failure)) {
                return false;
            }
            output = std::move(result);
            return true;
        }

        /** @brief 使用原文件名和键核对分区来源，再验证该记录声明的 World 标识与分区号。 */
        bool read_world_transient_zone(const WorldTransientFiles &files,
            std::uint32_t index,
            std::uint32_t world_id,
            ReferenceCandidates &candidates,
            Dependencies &dependencies,
            ResolvedRecord &output,
            diagnostics::Failure &failure) {
            if (index >= files.count) {
                failure = {"missing_dependency", "FF24 partition is outside the original transient file directory"};
                return false;
            }
            const auto &memory = files.directory.source->records;
            const auto &root = *memory.root_layout(80).structured;
            const auto &directory = *root.child("directory")->element;
            const auto &file_rows = *directory.child("transient_files");
            const auto row = files.files + std::size_t(index) * file_rows.stride;
            const auto &layout = file_rows.element->layout;
            std::optional<std::size_t> name_source;
            ByteSpan key_source;
            std::uint64_t key;
            if (!memory.resolve(row + layout.at("name"), 1, name_source, failure) ||
                !memory.bytes(row + layout.at("key"), 8, key_source, failure) || !u64(key_source, 0, key, failure)) {
                return false;
            }
            if (!name_source || key == 0 || key >> 63) {
                failure = {"missing_dependency", "FF24 partition has no original transient file identity"};
                return false;
            }
            std::string name;
            bool terminated;
            std::filesystem::path filename;
            if (!memory.text(*name_source, 256, name, terminated, failure) ||
                !io::decode_path(name, filename, failure)) {
                return false;
            }
            if (!terminated || filename.empty() || filename.has_parent_path() || filename.has_root_path()) {
                failure = {"unsupported_layout", "FF24 partition filename is outside the verified source layout"};
                return false;
            }
            if (filename.extension().empty()) {
                filename += L".ff";
            }
            std::vector<const catalog::CatalogEntry *> entries;
            if (!candidates.find(51, key, std::nullopt, entries, failure)) {
                return false;
            }
            const asset::AssetRef *ref = nullptr;
            for (const auto *entry : entries) {
                if (io::filename_equals(entry->ref.source_path.filename(), filename.native())) {
                    if (ref) {
                        failure = {"missing_dependency", "FF24 partition matches multiple transient file occurrences"};
                        return false;
                    }
                    ref = &entry->ref;
                }
            }
            if (!ref) {
                failure = {"missing_dependency", "FF24 partition has no matching transient file occurrence"};
                return false;
            }
            ResolvedRecord zone;
            if (!dependencies.read_candidate(*ref, zone, failure)) {
                return false;
            }
            ByteSpan identity;
            std::uint32_t owner, partition;
            const auto &partition_wire = zone.source->records.configuration_record("GraphicsZone").layout;
            if (!zone.source->records.bytes(zone.header, partition_wire.size, identity, failure) ||
                !u32(identity, partition_wire.at("world_identity"), owner, failure) ||
                !u32(identity, partition_wire.at("partition_index"), partition, failure)) {
                return false;
            }
            if (owner != world_id || partition != index) {
                failure = {"invalid_content", "FF24 transient file header does not match the World partition"};
                return false;
            }
            output = std::move(zone);
            return true;
        }

        /** @brief 读取原探针描述的空间形状与表面共享的线性辐射响应。 */
        asset::SceneReflectionProbe world_reflection_descriptor(const serialization::StructuredRecord &layout,
            ByteSpan row,
            std::uint32_t candidate,
            std::uint16_t descriptor) {
            const auto &wire = layout.layout;
            const auto &constants = layout.constants;
            const auto number = [&](std::size_t offset) {
                return std::bit_cast<float>(static_cast<std::uint32_t>(iw_fastfile::data_word(row.subspan(offset, 4))));
            };
            const auto vector = [&](auto &destination, std::size_t offset) {
                for (std::size_t i = 0; i < destination.size(); ++i) {
                    destination[i] = number(offset + i * 4);
                }
            };
            asset::SceneReflectionProbe result;
            result.candidate = candidate;
            result.descriptor = descriptor;
            result.priority = row[wire.at("priority")];
            const auto flags = row[wire.at("flags")];
            result.statically_disabled =
                (flags & constants.at("disable_mask")) != 0 || number(wire.at("half_extent")) <= 0.f;
            // 056a1082–056a1282：原始朝向、半轴、衰减分母和视差平面分别写入对应帧记录。
            vector(result.origin, wire.at("origin"));
            vector(result.center, wire.at("center"));
            vector(result.half_extent, wire.at("half_extent"));
            vector(result.negative_fade_width, wire.at("negative_fade"));
            vector(result.positive_fade_width, wire.at("positive_fade"));
            for (std::size_t axis = 0; axis < result.axes.size(); ++axis) {
                vector(result.axes[axis], wire.at("axes") + sizeof(float) * result.axes[axis].size() * axis);
            }
            for (std::size_t plane = 0; plane < result.parallax_planes.size(); ++plane) {
                vector(result.parallax_planes[plane],
                    wire.at("parallax_planes") + sizeof(float) * result.parallax_planes[plane].size() * plane);
            }
            auto &response = result.response.emplace();
            response.radiance[0] = number(wire.at("radiance"));
            vector(response.orientation, wire.at("orientation"));
            response.bypass_parallax = (flags & constants.at("bypass_parallax_mask")) != 0;
            response.directional_edge_fade = (flags & constants.at("directional_fade_mask")) != 0;
            response.limit_to_scene_irradiance = (flags & constants.at("unbounded_irradiance_mask")) == 0;
            return result;
        }

        /** @brief 选择原渲染器从 code_post_gfx 注册的唯一图像。 */
        bool find_code_post_image(ReferenceCandidates &candidates,
            std::uint64_t key,
            const catalog::CatalogEntry *&output,
            diagnostics::Failure &failure) {
            std::vector<const catalog::CatalogEntry *> matching;
            if (!candidates.find(21, key, {}, matching, failure)) {
                return false;
            }
            const auto from_code_post = [](const catalog::CatalogEntry *entry) {
                return io::filename_equals(entry->ref.source_path.filename(), L"code_post_gfx.ff");
            };
            const auto selected = std::ranges::find_if(matching, from_code_post);
            if (selected == matching.end() || std::ranges::count_if(matching, from_code_post) != 1) {
                failure = {"missing_dependency", std::format("FF24 code_post_gfx image {:016x} is not unique", key)};
                return false;
            }
            output = *selected;
            return true;
        }

        /** @brief 冻结 World 候选引用、真实分区和已经可读取的六级八面体图。 */
        bool read_world_reflection_probes(const std::shared_ptr<cache::ICache> &cpu_cache,
            const source::SourceContext &installation,
            const LoadedSource &root,
            std::size_t world_header,
            const asset::AssetRef &world,
            const catalog::IReferences &references,
            Dependencies &dependencies,
            const auto &resolve_zone,
            const native::CdnStore &cdn,
            const compression::Oodle &decoder,
            asset::SourceScene &scene,
            ContentLease &lease,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto &memory = root.records;
            const auto &world_layout = memory.configuration_record("GraphicsMap");
            const auto &zone_slots = *world_layout.child("zones");
            const auto &reflection = *world_layout.child("reflection_probes");
            const auto &reflection_layout = *reflection.element;
            const auto &probe_table = *reflection_layout.child("probes");
            const auto &images_table = *reflection_layout.child("images_a");
            const auto &routes = *reflection_layout.child("routes");
            const auto &descriptors = *reflection_layout.child("descriptors");
            const auto &route_entries = *routes.element->child("entries");
            const auto &route_entry = route_entries.element->layout;
            ByteSpan header;
            if (!memory.bytes(world_header, world_layout.layout.size, header, failure)) {
                return false;
            }
            const auto count = [&](std::size_t offset) {
                return static_cast<std::uint32_t>(iw_fastfile::data_word(header.subspan(offset, 4)));
            };
            const bool partitioned = header[reflection.offset + reflection_layout.layout.at("partitioned")] != 0;
            const auto probe_count = count(reflection.offset + probe_table.count_offset),
                       image_count = count(reflection.offset + images_table.count_offset),
                       zone_count = count(world_layout.layout.at("zone_count"));
            const auto &candidate_table = partitioned ? routes : descriptors;
            const auto candidate_count = count(reflection.offset + candidate_table.count_offset);
            if (!candidate_count) {
                return true;
            }
            if (zone_count > *zone_slots.fixed_count || (!partitioned && candidate_count > UINT16_MAX + 1u)) {
                failure = {"invalid_content", "FF24 reflection probe indices exceed their original tables"};
                return false;
            }
            std::size_t probes, candidates, images;
            if (!array(memory,
                    world_header + reflection.offset + probe_table.offset,
                    probe_count,
                    probe_table.stride,
                    probes,
                    failure) ||
                !array(memory,
                    world_header + reflection.offset + candidate_table.offset,
                    candidate_count,
                    candidate_table.stride,
                    candidates,
                    failure) ||
                !array(memory,
                    world_header + reflection.offset + images_table.offset,
                    image_count,
                    images_table.stride,
                    images,
                    failure)) {
                return false;
            }

            struct Partition {
                asset::SceneReflectionProbePartition source;
                std::size_t descriptors = 0;
                std::uint32_t count = 0;
                std::size_t images = 0;
                std::uint32_t image_count = 0;
                std::shared_ptr<const LoadedSource> owner;
                std::shared_ptr<const LoadedSource> resident_owner;
                std::size_t resident_images = 0;
            };
            std::map<std::uint32_t, Partition> partitions;
            if (!partitioned) {
                partitions.emplace(0, Partition{{0, world, {}}, candidates, candidate_count, 0, 0, {}});
            }
            ReferenceCandidates references_in_world(root, world, references, stop);
            std::optional<WorldTransientFiles> transient_files;
            auto image_lease = std::make_shared<ContentLease>();
            image_lease->streams = lease.streams;
            asset::SceneReflectionProbes result;
            std::map<std::pair<std::uint32_t, std::uint16_t>, std::optional<std::uint32_t>> image_indices;
            std::map<std::string, std::size_t> omitted;
            std::map<std::string, localization::Text> omitted_details;
            const auto note_failure = [&](const diagnostics::Failure &problem) {
                if (!asset::isolatable_content_error(problem.code) && problem.code != "missing_cdn" &&
                    !problem.code.starts_with("dependency_index_")) {
                    failure = problem;
                    return false;
                }
                ++omitted[problem.code];
                omitted_details.try_emplace(problem.code, problem.message);
                return true;
            };
            const auto load_partition = [&](std::uint32_t index, Partition &output, diagnostics::Failure &problem) {
                ResolvedRecord zone;
                const auto slot = world_header + zone_slots.offset + zone_slots.element->child("asset")->offset +
                    std::size_t(index) * zone_slots.stride;
                std::optional<std::size_t> direct;
                if (!memory.resolve_asset(slot,
                        zone_slots.element->child("asset")->kind,
                        memory.root_layout(zone_slots.element->child("asset")->kind).size,
                        direct,
                        problem)) {
                    return false;
                }
                if (direct) {
                    if (!resolve_zone(slot, zone, problem)) {
                        return false;
                    }
                } else {
                    if (!transient_files) {
                        WorldTransientFiles files;
                        if (!read_world_transient_files(references_in_world,
                                dependencies,
                                world,
                                iw_fastfile::data_word(
                                    header.subspan(world_layout.layout.at("registered_asset_key"), 8)),
                                files,
                                problem)) {
                            return false;
                        }
                        transient_files = std::move(files);
                    }
                    if (!read_world_transient_zone(*transient_files,
                            index,
                            count(world_layout.layout.at("transient_zone_identity")),
                            references_in_world,
                            dependencies,
                            zone,
                            problem)) {
                        return false;
                    }
                }
                const auto &zone_memory = zone.source->records;
                const auto &source_field = *zone_memory.configuration_record("GraphicsZone").child("data_refs");
                const auto &source_record = *source_field.element;
                const auto &descriptors_field = *source_record.child("rows");
                const auto &images_field = *source_record.child("data_refs");
                std::optional<std::size_t> body;
                if (!zone_memory.resolve(zone.header + source_field.offset, source_record.layout.size, body, problem)) {
                    return false;
                }
                if (!body) {
                    problem = {"missing_dependency", "FF24 reflection probe partition has no descriptor header"};
                    return false;
                }
                ByteSpan fields;
                std::uint16_t descriptor_count;
                std::uint32_t zone_image_count;
                std::size_t descriptor_rows, image_rows;
                if (!zone_memory.bytes(*body, source_record.layout.size, fields, problem) ||
                    !u16(fields, descriptors_field.count_offset, descriptor_count, problem) ||
                    !u32(fields, images_field.count_offset, zone_image_count, problem) ||
                    !array(zone_memory,
                        *body + descriptors_field.offset,
                        descriptor_count,
                        descriptors_field.stride,
                        descriptor_rows,
                        problem) ||
                    !array(zone_memory,
                        *body + images_field.offset,
                        zone_image_count,
                        images_field.stride,
                        image_rows,
                        problem)) {
                    return false;
                }
                asset::AssetRef resolved;
                if (zone.reference) {
                    resolved = *zone.reference;
                } else if (!scene_dependency(zone_memory, references_in_world, 51, zone.header, resolved, problem)) {
                    return false;
                }
                output = {{index, std::move(resolved), {}},
                    descriptor_rows,
                    descriptor_count,
                    image_rows,
                    zone_image_count,
                    std::move(zone.source)};
                return true;
            };
            const auto prepare_partition = [&](std::uint32_t index) {
                const auto [found, inserted] = partitions.try_emplace(index);
                if (!inserted) {
                    return true;
                }
                diagnostics::Failure problem;
                return load_partition(index, found->second, problem) || note_failure(problem);
            };
            const auto load_world_image =
                [&](std::uint16_t index, asset::SceneImageSource &output, diagnostics::Failure &problem) {
                std::optional<std::size_t> image_header;
                if (!memory.resolve_asset(images + std::size_t(index) * images_table.stride +
                            images_table.element->child("image")->offset,
                        21,
                        memory.root_layout(21).size,
                        image_header,
                        problem)) {
                    return false;
                }
                if (!image_header) {
                    problem = {"missing_dependency", "FF24 reflection probe has no bound World image"};
                    return false;
                }
                native::ImageInput snapshot;
                asset::ImageReadOptions options;
                if (!scene_dependency(memory, references_in_world, 21, *image_header, output.source, problem) ||
                    !native::image_input(memory, *image_header, snapshot, problem) ||
                    !read_image_data(
                        snapshot, installation, options, cdn, decoder, *image_lease, output.image, problem, stop)) {
                    return false;
                }
                if (output.image.diagnostic) {
                    problem = {output.image.diagnostic->code, output.image.diagnostic->message};
                    return false;
                }
                if (!asset::SceneReflectionProbes::valid_octahedron(output)) {
                    problem = {"unsupported_layout", "FF24 reflection image lacks the verified six-level octahedron"};
                    return false;
                }
                return true;
            };
            const auto fetch_probe_stream =
                [&](std::uint64_t key, std::size_t size, StreamData &output, diagnostics::Failure &problem) {
                if (!image_lease->streams) {
                    auto streams = std::make_shared<native::Streams>();
                    if (!native::Streams::open(installation.dependency_root, *streams, problem, stop)) {
                        return false;
                    }
                    image_lease->streams = std::move(streams);
                }
                if (image_lease->streams->read(key, size, decoder, output, problem, stop)) {
                    return true;
                }
                if (problem.code != "missing_stream" && problem.code != "missing_cdn") {
                    return false;
                }
                native::CdnData cached;
                if (!cdn.read_available_image(*image_lease->streams,
                        installation.dependency_root,
                        key,
                        size,
                        decoder,
                        cached,
                        problem,
                        stop,
                        {})) {
                    return false;
                }
                if (cached.lease) {
                    image_lease->caches.push_back(std::move(cached.lease));
                }
                output = std::move(cached.data);
                return true;
            };
            const auto load_resident_images = [&](Partition &part, diagnostics::Failure &problem) {
                // DataRef 驻留数据位于可复用的逻辑流。停在所属分区发生项，保留其原始 BODY 范围。
                const auto &ref = part.source.source;
                Occurrence occurrence_info;
                std::shared_ptr<const LoadedSource> resident;
                std::size_t zone_header;
                std::optional<std::size_t> probe_header;
                if (!occurrence(ref, occurrence_info, problem) ||
                    !load_records(
                        cpu_cache, installation, ref, decoder, resident, problem, stop, occurrence_info.ordinal) ||
                    !resident->header(ref, zone_header, problem)) {
                    return false;
                }
                const auto &probe_field = *resident->records.configuration_record("GraphicsZone").child("data_refs");
                const auto &probe_record = *probe_field.element;
                const auto &images_field = *probe_record.child("data_refs");
                if (!resident->records.resolve(
                        zone_header + probe_field.offset, probe_record.layout.size, probe_header, problem)) {
                    return false;
                }
                if (!probe_header) {
                    problem = {"invalid_content", "FF24 resident probe occurrence has no descriptor header"};
                    return false;
                }
                ByteSpan fields;
                std::uint32_t image_count;
                if (!resident->records.bytes(*probe_header, probe_record.layout.size, fields, problem) ||
                    !u32(fields, images_field.count_offset, image_count, problem)) {
                    return false;
                }
                if (image_count != part.image_count) {
                    problem = {"invalid_content", "FF24 resident probe occurrence declares a different image count"};
                    return false;
                }
                if (!array(resident->records,
                        *probe_header + images_field.offset,
                        image_count,
                        images_field.stride,
                        part.resident_images,
                        problem) ||
                    !source_components(scene, resident->receipt, problem)) {
                    return false;
                }
                image_lease->sources.push_back(resident->receipt.lease);
                part.resident_owner = std::move(resident);
                return true;
            };
            const auto load_partition_image = [&](std::uint32_t partition,
                                                  std::uint16_t image,
                                                  asset::SceneImageSource &output,
                                                  diagnostics::Failure &problem) {
                auto &part = partitions.at(partition);
                if (!part.owner || image >= part.image_count) {
                    problem = {"missing_dependency", "FF24 partition reflection probe image slot is unavailable"};
                    return false;
                }
                output.source = part.source.source;
                const auto &zone_layout = part.owner->records.configuration_record("GraphicsZone");
                const auto &image_field = *zone_layout.child("data_refs")->element->child("data_refs");
                const auto &reference = *image_field.element->child("data_ref");
                const auto row_offset = std::size_t(image) * image_field.stride;
                const auto row = part.images + row_offset;
                ByteSpan fields;
                std::uint32_t flags;
                const auto &payload = *reference.element->child("payload");
                if (!part.owner->records.bytes(row + reference.offset + payload.flags_offset, 4, fields, problem) ||
                    !u32(fields, 0, flags, problem)) {
                    return false;
                }
                const bool resident = (flags & payload.payload_mask) != 0;
                if (resident && !part.resident_owner && !load_resident_images(part, problem)) {
                    return false;
                }
                return native::read_partition_reflection_probe(
                    resident ? part.resident_owner->records : part.owner->records,
                    resident ? part.resident_images + row_offset : row,
                    std::format("{}:{}", output.source.native_key.value_or(output.source.asset_id), image),
                    fetch_probe_stream,
                    output.image,
                    problem,
                    stop);
            };

            for (std::uint32_t index = 0; index < candidate_count; ++index) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                std::uint16_t partition = 0, descriptor = static_cast<std::uint16_t>(index);
                if (partitioned) {
                    ByteSpan route, pair;
                    std::uint16_t pairs;
                    const auto row = candidates + std::size_t(index) * routes.stride;
                    if (!memory.bytes(row, routes.stride, route, failure) ||
                        !u16(route, route_entries.count_offset, pairs, failure)) {
                        return false;
                    }
                    if (!pairs) {
                        continue;
                    }
                    std::size_t entries;
                    if (!array(memory, row + route_entries.offset, pairs, route_entries.stride, entries, failure) ||
                        !memory.bytes(entries, route_entries.stride, pair, failure) ||
                        !u16(pair, route_entry.at("partition"), partition, failure) ||
                        !u16(pair, route_entry.at("descriptor"), descriptor, failure)) {
                        return false;
                    }
                    if (partition >= zone_count) {
                        ++omitted["invalid_partition"];
                        continue;
                    }
                    if (!prepare_partition(partition)) {
                        return false;
                    }
                }
                auto &part = partitions.at(partition);
                if (part.source.source.asset_id.empty() || descriptor >= part.count) {
                    ++omitted["missing_descriptor"];
                    continue;
                }
                const auto &descriptor_memory = part.owner ? part.owner->records : memory;
                const auto &descriptor_layout =
                    descriptor_memory.configuration_record("WorldReflectionProbeDescriptor");
                const auto descriptor_extent = descriptor_layout.layout.size;
                ByteSpan shape;
                if (!descriptor_memory.bytes(part.descriptors + std::size_t(descriptor) * descriptor_extent,
                        descriptor_extent,
                        shape,
                        failure)) {
                    return false;
                }
                auto probe = world_reflection_descriptor(descriptor_layout, shape, index, descriptor);
                if (!probe.valid()) {
                    ++omitted["invalid_descriptor"];
                    continue;
                }
                std::uint16_t probe_index;
                if (!u16(shape, descriptor_layout.layout.at("probe_index"), probe_index, failure)) {
                    return false;
                }
                if (!probe.statically_disabled && probe_index < probe_count) {
                    ByteSpan address;
                    std::uint32_t word;
                    if (!memory.bytes(probes + std::size_t(probe_index) * probe_table.stride +
                                probe_table.element->layout.at("image_route"),
                            4,
                            address,
                            failure) ||
                        !u32(address, 0, word, failure)) {
                        return false;
                    }
                    const auto image = static_cast<std::uint16_t>(word);
                    const auto world_image_route =
                        static_cast<std::uint32_t>(probe_table.element->constants.at("world_image_route"));
                    const auto image_partition = partitioned
                        ? word >> probe_table.element->constants.at("image_route_shift")
                        : world_image_route;
                    const bool world_image = image_partition == world_image_route;
                    if (world_image ? image >= image_count : image_partition >= zone_count) {
                        ++omitted["invalid_image_slot"];
                    } else {
                        if (!world_image && !prepare_partition(image_partition)) {
                            return false;
                        }
                        const auto [found, inserted] = image_indices.try_emplace({image_partition, image});
                        if (inserted) {
                            asset::SceneImageSource texture;
                            diagnostics::Failure problem;
                            const auto loaded = world_image
                                ? load_world_image(image, texture, problem)
                                : load_partition_image(image_partition, image, texture, problem);
                            if (loaded) {
                                found->second = static_cast<std::uint32_t>(result.octahedra.size());
                                result.octahedra.push_back(std::move(texture));
                            } else if (!note_failure(problem)) {
                                return false;
                            }
                        }
                        probe.octahedron = found->second;
                    }
                } else if (!probe.statically_disabled) {
                    ++omitted["invalid_probe_index"];
                }
                part.source.probes.push_back(std::move(probe));
            }

            for (auto &[partition, part] : partitions) {
                if (!part.source.probes.empty()) {
                    result.partitions.push_back(std::move(part.source));
                }
            }
            for (const auto &[reason, total] : omitted) {
                localization::Text message = std::format("FF24 reflection probe sources omitted: {}", total);
                if (const auto detail = omitted_details.find(reason); detail != omitted_details.end()) {
                    message = message + " (" + detail->second + ")";
                }
                scene.scene.diagnostics.push_back({reason, std::move(message)});
            }
            if (!result.partitions.empty()) {
                // CL21776036 056051bc 注册 gtso_lut。1816 PS 7029 的 t31 为单级 BC4 体。
                const catalog::CatalogEntry *entry = nullptr;
                diagnostics::Failure table_failure;
                asset::SourceImage table;
                asset::ImageReadOptions options;
                options.mip = 0;
                options.native_mips = false;
                if (find_code_post_image(references_in_world, 0x5b94431e44ec95b9ull, entry, table_failure) &&
                    image(cpu_cache,
                        installation,
                        entry->ref,
                        options,
                        cdn,
                        table,
                        table_failure,
                        stop,
                        &references,
                        image_lease.get())) {
                    asset::SceneImageSource texture{entry->ref, std::move(table.image)};
                    if (texture.image.diagnostic) {
                        table_failure = {texture.image.diagnostic->code, texture.image.diagnostic->message};
                    } else if (!asset::SceneReflectionProbes::valid_visibility(texture)) {
                        table_failure = {
                            "unsupported_image_format", "FF24 specular visibility volume has an unsupported layout"};
                    } else {
                        if (!source_components(scene, table, failure)) {
                            return false;
                        }
                        image_lease->sources.push_back(table.lease);
                        scene.dependencies.insert(
                            scene.dependencies.end(), table.dependencies.begin(), table.dependencies.end());
                        result.specular_visibility = std::move(texture);
                    }
                }
                if (!table_failure.code.empty()) {
                    if (!asset::isolatable_content_error(table_failure.code) &&
                        !table_failure.code.starts_with("dependency_index_")) {
                        failure = std::move(table_failure);
                        return false;
                    }
                    scene.scene.diagnostics.push_back(
                        {table_failure.code, localization::Text("FF24 gtso_lut: ") + table_failure.message});
                }
                if (!stream_components(scene, *image_lease, failure)) {
                    return false;
                }
                const auto remember = [&](const asset::AssetRef &source) {
                    if (source != world && std::ranges::find(scene.dependencies, source) == scene.dependencies.end()) {
                        scene.dependencies.push_back(source);
                    }
                };
                if (result.specular_visibility) {
                    remember(result.specular_visibility->source);
                }
                for (const auto &partition : result.partitions) {
                    remember(partition.source);
                }
                for (const auto &texture : result.octahedra) {
                    remember(texture.source);
                }
                lease.sources.push_back(std::move(image_lease));
                scene.scene.reflection_probes = std::move(result);
            }
            return true;
        }

        /** @brief 核验唯一地图区的云环境光可保留 World 探针变体。 */
        bool read_cloud_world_probe_partition(const Memory &memory,
            std::size_t world,
            ReferenceCandidates &candidates,
            const asset::SceneFallbackProbes &probes,
            std::optional<asset::AssetRef> &output,
            diagnostics::Failure &failure) {
            if (probes.variants.size() != 1 || !probes.states.empty()) {
                return true;
            }
            const auto &world_layout = memory.configuration_record("GraphicsMap");
            const auto &zone_slots = *world_layout.child("zones");
            const auto &cell_table = *world_layout.child("environment_cells");
            ByteSpan cells, zones;
            std::uint32_t cell_count, zone_count;
            if (!memory.bytes(world + cell_table.count_offset, cell_table.count_width, cells, failure) ||
                !u32(cells, 0, cell_count, failure) ||
                !memory.bytes(world + world_layout.layout.at("zone_count"), 4, zones, failure) ||
                !u32(zones, 0, zone_count, failure)) {
                return false;
            }
            if (cell_count != 1 || zone_count != 1) {
                return true;
            }
            // 057237b4–3827：唯一有效相机行是变体 0；056f253d–2594 按该行复制 World 探针。
            std::size_t cell;
            ByteSpan row;
            std::uint32_t geometry_count;
            if (!array(memory, world + cell_table.offset, 1, cell_table.stride, cell, failure) ||
                !memory.bytes(cell, cell_table.stride, row, failure) ||
                !u32(row, cell_table.element->child("array_28")->count_offset, geometry_count, failure)) {
                return false;
            }
            if (!geometry_count) {
                return true;
            }
            std::optional<std::size_t> partition, legacy, neural;
            if (!memory.resolve_asset(world + zone_slots.offset + zone_slots.element->child("asset")->offset,
                    zone_slots.element->child("asset")->kind,
                    memory.root_layout(zone_slots.element->child("asset")->kind).size,
                    partition,
                    failure)) {
                return false;
            }
            if (!partition) {
                return true;
            }
            // 0548248d–4d2 / 054826e0–2724：普通视图的两种原网格都可用作者点覆盖。
            const auto &group = *memory.configuration_record("GraphicsZone").child("geometry_group");
            const auto &legacy_field = *group.element->child("legacy");
            const auto &neural_field = *group.element->child("neural");
            if (!memory.resolve(
                    *partition + group.offset + legacy_field.offset, legacy_field.stride, legacy, failure) ||
                !memory.resolve(
                    *partition + group.offset + neural_field.offset, neural_field.stride, neural, failure)) {
                return false;
            }
            if (legacy) {
                ByteSpan legacy_fields;
                std::uint32_t legacy_count;
                const auto &wire = legacy_field.element->layout;
                if (!memory.bytes(*legacy, wire.size, legacy_fields, failure) ||
                    !u32(legacy_fields, legacy_field.element->child("array_60")->count_offset, legacy_count, failure)) {
                    return false;
                }
                if (legacy_count && legacy_fields[wire.at("available")]) {
                    return true;
                }
            }
            if (neural) {
                ByteSpan neural_fields;
                std::uint32_t state_count;
                const auto &wire = neural_field.element->layout;
                if (!memory.bytes(*neural, wire.size, neural_fields, failure) ||
                    !u32(neural_fields, neural_field.element->child("rows")->count_offset, state_count, failure)) {
                    return false;
                }
                if (state_count && neural_fields[wire.at("available")]) {
                    return true;
                }
            }
            if (std::ranges::any_of(std::span(probes.variants.front()).first<27>(), [](std::uint16_t lane) {
                return (lane & 0x7c00) == 0x7c00;
            })) {
                failure = {"invalid_content", "FF24 cloud World fallback probe has nonfinite radiance"};
                return false;
            }
            asset::AssetRef source;
            if (!scene_dependency(memory, candidates, 51, *partition, source, failure)) {
                return false;
            }
            output = std::move(source);
            return true;
        }
        /** @brief 在冻结的 World 来源中选择同键的唯一实际伴随记录。 */
        bool find_local_companion(ReferenceCandidates &candidates,
            const asset::AssetRef &world,
            std::uint64_t world_key,
            std::uint32_t kind,
            const catalog::CatalogEntry *&output,
            diagnostics::Failure &failure) {
            std::vector<const catalog::CatalogEntry *> matching;
            if (!candidates.find(kind, world_key, {}, matching, failure)) {
                return false;
            }
            const catalog::CatalogEntry *local = nullptr;
            for (const auto *entry : matching) {
                const auto &ref = entry->ref;
                if (ref.source_id != world.source_id || ref.source_revision != world.source_revision ||
                    ref.source_generation != world.source_generation) {
                    continue;
                }
                if (local) {
                    failure = {"unsupported_layout", "FF24 World companion is ambiguous in the frozen source"};
                    return false;
                }
                local = entry;
            }
            output = local;
            return true;
        }
        /** @brief 从控制组按目标槽还原立即初值。未支持的渐变或多重赋值不推测。 */
        bool read_light_states(const Memory &memory,
            std::size_t header,
            std::vector<std::optional<bool>> &states,
            diagnostics::Failure &failure) {
            const auto &layout = memory.configuration_record("CommonMapKeyArrays");
            const auto &keys = *layout.child("keys");
            const auto &groups = *layout.child("rows");
            const auto &entries = *groups.element->child("rows");
            ByteSpan fields, types;
            std::uint16_t slots;
            std::uint32_t count;
            std::size_t table, start;
            if (!memory.bytes(header, layout.layout.size, fields, failure) ||
                !u16(fields, keys.count_offset, slots, failure) || !u32(fields, groups.count_offset, count, failure) ||
                !array(memory, header + keys.offset, slots, keys.stride, table, failure) ||
                !array(memory, header + groups.offset, count, groups.stride, start, failure) ||
                !memory.bytes(table, std::size_t(slots) * keys.stride, types, failure)) {
                return false;
            }
            states.resize(slots);
            std::vector<bool> assigned(slots);
            for (std::size_t i = 0; i < count; ++i) {
                const auto group = start + i * groups.stride;
                std::uint16_t size;
                std::size_t rows;
                if (!memory.bytes(group, groups.stride, fields, failure) ||
                    !u16(fields, entries.count_offset, size, failure) ||
                    !array(memory, group + entries.offset, size, entries.stride, rows, failure) ||
                    !memory.bytes(rows, std::size_t(size) * entries.stride, fields, failure)) {
                    return false;
                }
                for (std::size_t j = 0; j < size; ++j) {
                    const auto entry = fields.subspan(j * entries.stride, entries.stride);
                    std::uint16_t slot;
                    if (!u16(entry, 0, slot, failure)) {
                        return false;
                    }
                    if (slot >= slots || types[slot * keys.stride + 6] != 1) {
                        continue;
                    }
                    if (assigned[slot] || std::ranges::any_of(entry.subspan(2, 8), [](auto value) {
                        return value != 0;
                    })) {
                        states[slot].reset();
                    } else {
                        states[slot] = entry[10] == 0;
                    }
                    assigned[slot] = true;
                }
            }
            return true;
        }

        /** @brief 常驻双表和流式单表共用数值解码。带光型引用的记录保留在覆盖诊断中。 */
        bool read_world_local_light(const iw_fastfile::RecordLayout &layout,
            ByteSpan row,
            ByteSpan peer,
            ByteSpan bounds,
            std::span<const std::optional<bool>> states,
            std::uint16_t id,
            asset::SceneLocalLighting &lighting,
            diagnostics::Failure &failure) {
            std::uint32_t flags;
            std::uint64_t profile;
            asset::SceneLocalLightSoftDistance distance;
            const auto flags_offset = layout.at("flags");
            const auto state = layout.at("state_index");
            if (!u32(row, flags_offset, flags, failure) || !u16(row, state, distance.state_index, failure) ||
                !u64(row, layout.at("definition"), profile, failure)) {
                return false;
            }
            if ((flags & 0x4000u) || row[layout.at("profile_flag")] || row[layout.at("state_guard")] != 0xff ||
                profile) {
                return true;
            }
            if (!peer.empty()) {
                std::uint32_t peer_flags;
                std::uint16_t peer_state;
                if (!u32(peer, flags_offset, peer_flags, failure) || !u16(peer, state, peer_state, failure)) {
                    return false;
                }
                if (((flags ^ peer_flags) & ~7u) || (peer_state != 0xffff && peer_state != distance.state_index)) {
                    return true;
                }
                for (std::size_t i = 0; i < row.size(); ++i) {
                    if (i != flags_offset && i != state && i != state + 1 && row[i] != peer[i]) {
                        return true;
                    }
                }
            }
            if (distance.state_index != 0xffff) {
                if (distance.state_index >= states.size() || !states[distance.state_index]) {
                    return true;
                }
                distance.enabled = *states[distance.state_index];
            }
            distance.radial_cone = row[layout.at("kind")] == 2;
            distance.volume_scattering = (row[layout.at("volume_scattering")] & 1) != 0;
            asset::SceneSpotLight light;
            light.record_id = id;
            if (!f32(row, layout.at("fade_fraction"), light.fade_fraction, failure)) {
                return false;
            }
            float width, near_cosine, outer, inner, exposure_weight;
            if (!f32(row, layout.at("intensity"), light.intensity, failure) ||
                !f32(row, layout.at("radius"), light.radius, failure) ||
                !f32(row, layout.at("width"), width, failure) || !f32(row, layout.at("outer_cosine"), outer, failure) ||
                !f32(row, layout.at("inner_cosine"), inner, failure) ||
                !f32(row, layout.at("exposure_weight"), exposure_weight, failure) ||
                !f32(row, layout.at("near_cosine"), near_cosine, failure) ||
                !f32(row, layout.at("fade_start"), distance.camera_fade_start, failure) ||
                !f32(row, layout.at("fade_length"), distance.camera_fade_length, failure)) {
                return false;
            }
            if (light.radius < 1.01f || exposure_weight != 0 || !std::isfinite(width) || !std::isfinite(near_cosine) ||
                near_cosine >= 1) {
                return true;
            }
            for (std::size_t axis = 0; axis < light.position.size(); ++axis) {
                const auto relative = axis * sizeof(float);
                if (!f32(bounds, relative, distance.center[axis], failure) ||
                    !f32(bounds, 12 + relative, distance.half_extent[axis], failure) ||
                    !f32(row, layout.at("linear_rgb") + relative, light.linear_rgb[axis], failure) ||
                    !f32(row, layout.at("direction") + relative, light.direction[axis], failure) ||
                    !f32(row, layout.at("position") + relative, light.position[axis], failure) ||
                    !f32(row, layout.at("segment") + relative, light.segment[axis], failure)) {
                    return false;
                }
            }
            const bool requested = row[layout.at("shadow_request")] != 0;
            if (requested) {
                float narrow, wide, bias;
                if (!f32(row, layout.at("shadow_near"), distance.shadow_near, failure) ||
                    !f32(row, layout.at("shadow_filter"), narrow, failure) ||
                    !f32(row, layout.at("shadow_wide_filter"), wide, failure) ||
                    !f32(row, layout.at("shadow_bias"), bias, failure)) {
                    return false;
                }
                for (std::size_t axis = 0; axis < 3; ++axis) {
                    if (!f32(row, layout.at("shadow_up") + axis * sizeof(float), distance.shadow_up[axis], failure)) {
                        return false;
                    }
                }
                // 05824fdf–50a8 的高质量分支，最小搜索半径由实际投影分辨率决定。
                const float half_length = std::hypot(light.segment[0], light.segment[1], light.segment[2]);
                distance.wide_filter = (half_length + 1.0f) * width > 4.0f;
                distance.shadow_filter = distance.wide_filter ? wide * 0.1f : narrow * 0.05f;
                distance.shadow_bias = bias * 0.001f;
            }
            if (row[layout.at("kind")] == 2 || requested) {
                if (!std::isfinite(outer) || outer <= -1 || outer >= 1 || !std::isfinite(inner) || inner <= outer ||
                    inner > 1) {
                    return true;
                }
                light.cone_scale = 1.0f / (inner - outer);
                light.cone_bias = -outer * light.cone_scale;
                light.cone_axis_offset = width * outer / std::sqrt(1.0f - outer * outer);
            }
            // 057e15cb–057e1652 写 t11 线性 RGB，057e1707–057e176f 写范围、有限宽度和近距偏移。
            // 0913fbac 是原普通帧的下限。原 World95e PS %7558–%7562 消费距离、偏移和宽度。
            constexpr float minimum_near_cosine = 0.0017453293548896909f;
            near_cosine = std::max(near_cosine, minimum_near_cosine);
            distance.width = std::max(width, 1.0f);
            distance.near_offset = near_cosine * distance.width / std::sqrt(1.0f - near_cosine * near_cosine);
            const float normalization = (1.0f - near_cosine) * distance.width;
            distance.radiance_scale = 1.0f / (normalization * normalization);
            light.soft_distance = distance;
            if (light.valid()) {
                lighting.spot_lights.push_back(light);
            }
            return true;
        }

        /** @brief 从两组同源 ComMap 记录冻结一个静态方向光。 */
        bool read_world_directional_light(const iw_fastfile::RecordLayout &layout,
            ByteSpan row,
            ByteSpan peer,
            std::uint16_t id,
            const asset::AssetRef &source,
            std::optional<asset::SceneDirectionalLight> &output,
            diagnostics::Failure &failure) {
            if (row[layout.at("kind")] != 1 || peer[layout.at("kind")] != 1) {
                return true;
            }
            for (const auto name : {"intensity", "linear_rgb", "direction", "definition"}) {
                const auto &field = layout.fields.at(name);
                if (!std::ranges::equal(
                        row.subspan(field.offset, field.width), peer.subspan(field.offset, field.width))) {
                    return true;
                }
            }
            asset::SceneDirectionalLight light;
            std::uint64_t definition;
            if (!u64(row, layout.at("definition"), definition, failure) ||
                !f32(row, layout.at("intensity"), light.intensity, failure)) {
                return false;
            }
            for (std::size_t axis = 0; axis < light.direction.size(); ++axis) {
                const auto relative = axis * sizeof(float);
                if (!f32(row, layout.at("linear_rgb") + relative, light.linear_rgb[axis], failure) ||
                    !f32(row, layout.at("direction") + relative, light.direction[axis], failure)) {
                    return false;
                }
            }
            light.source = source;
            light.record_ids.push_back(id);
            if (!definition && light.valid()) {
                output = std::move(light);
            }
            return true;
        }

        /** @brief 解开已验证的内联分块布局，先检查连续区和变长链接，整块通过后才发布。 */
        bool decode_light_block(ByteSpan bytes,
            const iw_fastfile::RecordLayout &layout,
            std::span<const std::optional<bool>> states,
            std::set<std::uint16_t> &seen,
            asset::SceneLocalLighting &lighting,
            std::size_t &authored,
            diagnostics::Failure &failure) {
            const auto invalid = [&]() {
                failure = {"invalid_content", "FF24 invalid packed light arrays or local IDs"};
                return false;
            };
            std::uint32_t count, box_count;
            std::uint16_t first, last;
            // 8 字节前导、40 字节块头、112 字节数组头和 24 字节空间记录。
            constexpr std::size_t start = 8 + 40 + 112 + 24;
            if (!u32(bytes, 8, count, failure) || !u16(bytes, 24, first, failure) || !u16(bytes, 26, last, failure) ||
                !u32(bytes, 48, box_count, failure)) {
                return false;
            }
            if (bytes.size() < start || !count || count > 65535 || count != box_count || layout.size != 200) {
                return invalid();
            }
            for (const auto offset : {16, 32, 40, 64, 72, 80, 88, 96}) {
                std::uint64_t token;
                if (!u64(bytes, offset, token, failure)) {
                    return false;
                }
                if (token != ~std::uint64_t(3)) {
                    return invalid();
                }
            }
            const auto ids = start + count * layout.size;
            const auto links = (ids + count * 2 + 7) & ~std::size_t(7);
            // 每灯 32 字节链接和影响盒之前四组数组共 12 字节，另跳过每个链接的三段变长内容。
            auto boxes = links + count * (32 + 12);
            if (boxes > bytes.size()) {
                return invalid();
            }
            for (std::size_t i = 0; i < count; ++i) {
                const auto row = bytes.subspan(links + 32 * i, 32);
                boxes += 16 * row[0] + ((row[1] + 3) & ~3) + 12 * row[2];
            }
            if (boxes + count * 24 > bytes.size()) {
                return invalid();
            }
            std::uint16_t previous = 0;
            asset::SceneLocalLighting decoded;
            std::vector<std::uint16_t> indices;
            for (std::size_t i = 0; i < count; ++i) {
                std::uint16_t id;
                if (!u16(bytes, ids + 2 * i, id, failure)) {
                    return false;
                }
                const auto row = bytes.subspan(start + layout.size * i, layout.size);
                const auto kind = row[layout.at("kind")];
                if (id <= previous || seen.contains(id) || (!i && id != first) || (i + 1 == count && id != last) ||
                    (kind != 2 && kind != 3)) {
                    return invalid();
                }
                if (!read_world_local_light(
                        layout, row, {}, bytes.subspan(boxes + 24 * i, 24), states, id, decoded, failure)) {
                    return false;
                }
                previous = id;
                indices.push_back(id);
            }
            seen.insert(indices.begin(), indices.end());
            lighting.spot_lights.insert(
                lighting.spot_lights.end(), decoded.spot_lights.begin(), decoded.spot_lights.end());
            authored += count;
            return true;
        }

        /** @brief 提取环境所选方向光，并在同一读取租约内合并常驻与可用分块的局部灯。 */
        bool read_world_lighting(const LoadedSource &root,
            const source::SourceContext &installation,
            const compression::Oodle &decoder,
            std::shared_ptr<Streams> &streams,
            const asset::AssetRef &world,
            std::size_t world_header,
            std::uint64_t world_key,
            const catalog::IReferences &references,
            asset::SourceScene &scene,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            ReferenceCandidates candidates(root, world, references, stop);
            const catalog::CatalogEntry *common = nullptr, *collision = nullptr;
            if (!find_local_companion(candidates, world, world_key, 41, common, failure) ||
                !find_local_companion(candidates, world, world_key, 40, collision, failure)) {
                return false;
            }
            const auto &memory = root.records;
            ByteSpan fields;
            std::uint32_t directional_count;
            if (!memory.bytes(
                    world_header + memory.configuration_record("GraphicsMap").layout.at("directional_light_count"),
                    4,
                    fields,
                    failure) ||
                !u32(fields, 0, directional_count, failure)) {
                return false;
            }
            std::uint32_t count = 0;
            std::size_t header = 0;
            const auto &light_source = memory.configuration_record("CommonMap");
            const auto &primary_records = *light_source.child("light_records_0");
            const auto &secondary_records = *light_source.child("light_records_1");
            const auto &record_ids = *light_source.child("light_record_ids");
            const auto &light_layout = primary_records.element->layout;
            const auto &id_layout = record_ids.element->layout;
            if (common &&
                (!root.header(common->ref, header, failure) ||
                    !memory.bytes(header, light_source.layout.size, fields, failure) ||
                    !u32(fields, primary_records.count_offset, count, failure))) {
                return false;
            }
            const auto stride = primary_records.stride;
            std::size_t primary = 0, secondary = 0, ids = 0;
            ByteSpan id_values;
            if (count &&
                (!array(memory, header + primary_records.offset, count, stride, primary, failure) ||
                    !array(memory, header + secondary_records.offset, count, stride, secondary, failure) ||
                    !array(memory, header + record_ids.offset, count, record_ids.stride, ids, failure) ||
                    !memory.bytes(ids, std::size_t(count) * record_ids.stride, id_values, failure))) {
                return false;
            }

            std::map<std::uint16_t, std::optional<asset::SceneDirectionalLight>> directionals;
            asset::SceneLocalLighting local_lighting;
            std::size_t authored_local_count = 0;
            std::vector<std::optional<bool>> states;
            std::set<std::uint16_t> seen;
            const auto &regions = *light_source.child("light_arrays")->element->child("array_30");
            const auto arrays = header + light_source.child("light_arrays")->offset;
            std::size_t boxes = 0;
            if (common && !read_light_states(memory, header + light_source.child("keys")->offset, states, failure)) {
                return false;
            }
            if (count) {
                std::uint32_t box_count;
                if (!u32(fields, arrays - header + regions.count_offset, box_count, failure) ||
                    !array(memory, arrays + regions.offset, box_count, regions.stride, boxes, failure)) {
                    return false;
                }
                if (box_count != count) {
                    failure = {"invalid_content", "FF24 inconsistent resident light bounds"};
                    return false;
                }
            }
            for (std::size_t index = 0; index < count; ++index) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                ByteSpan a, b;
                if (!memory.bytes(primary + index * stride, stride, a, failure) ||
                    !memory.bytes(secondary + index * stride, stride, b, failure)) {
                    return false;
                }
                std::uint16_t id;
                if (!u16(id_values, index * record_ids.stride + id_layout.at("id"), id, failure)) {
                    return false;
                }
                ByteSpan bounds;
                if (!memory.bytes(boxes + index * regions.stride, regions.stride, bounds, failure)) {
                    return false;
                }
                if (!seen.insert(id).second) {
                    failure = {"invalid_content", "FF24 duplicate resident light ID"};
                    return false;
                }
                const auto a_kind = a[light_layout.at("kind")], b_kind = b[light_layout.at("kind")];
                if (a_kind == 2 || a_kind == 3 || b_kind == 2 || b_kind == 3) {
                    ++authored_local_count;
                    if ((a_kind == 2 || a_kind == 3) &&
                        !read_world_local_light(light_layout, a, b, bounds, states, id, local_lighting, failure)) {
                        return false;
                    }
                }
                if (id && id <= directional_count) {
                    const auto [record, inserted] = directionals.try_emplace(id);
                    if (inserted &&
                        !read_world_directional_light(light_layout, a, b, id, common->ref, record->second, failure)) {
                        return false;
                    }
                }
            }
            if (common) {
                const auto &blocks = *light_source.child("packed_data")->element->child("records");
                const auto packed = light_source.child("packed_data")->offset;
                std::uint32_t total;
                std::size_t refs;
                if (!u32(fields, packed + blocks.count_offset, total, failure) ||
                    !array(memory, header + packed + blocks.offset, total, blocks.stride, refs, failure)) {
                    return false;
                }
                if (total && !streams) {
                    auto opened = std::make_shared<Streams>();
                    if (!Streams::open(installation.dependency_root, *opened, failure, stop)) {
                        return false;
                    }
                    streams = std::move(opened);
                }
                for (std::size_t i = 0; i < total; ++i) {
                    ByteSpan row;
                    std::uint64_t key;
                    if (!memory.bytes(refs + i * blocks.stride, blocks.stride, row, failure) ||
                        !u64(row, 8, key, failure)) {
                        return false;
                    }
                    StreamData data;
                    std::size_t size;
                    diagnostics::Failure problem;
                    if (!streams->resource_size(key, size, problem, stop) ||
                        !streams->read(key, size, decoder, data, problem, stop) ||
                        !decode_light_block(
                            data.bytes, light_layout, states, seen, local_lighting, authored_local_count, problem)) {
                        if (!asset::isolatable_content_error(problem.code)) {
                            failure = std::move(problem);
                            return false;
                        }
                        scene.scene.diagnostics.push_back({problem.code,
                            localization::Text(std::format("FF24 light block {}: ", i)) + problem.message});
                    }
                }
                std::ranges::sort(local_lighting.spot_lights, {}, &asset::SceneSpotLight::record_id);
            }
            if (local_lighting.spot_lights.size() < authored_local_count) {
                scene.scene.diagnostics.push_back({"local_lights_partial",
                    std::format("FF24 local lights cover {} of {} authored local lights",
                        local_lighting.spot_lights.size(),
                        authored_local_count)});
            }
            const auto retain = [&](const asset::AssetRef &ref) {
                if (std::ranges::find(scene.dependencies, ref) == scene.dependencies.end()) {
                    scene.dependencies.push_back(ref);
                }
            };
            if (!local_lighting.spot_lights.empty()) {
                local_lighting.source = common->ref;
                scene.scene.local_lighting = std::move(local_lighting);
                retain(common->ref);
            }
            if (!collision) {
                return true;
            }
            const auto &collision_layout = memory.configuration_record("CollisionMap");
            const auto &collision_objects = *collision_layout.child("collision_objects");
            if (!root.header(collision->ref, header, failure) ||
                !memory.bytes(
                    header + collision_objects.count_offset, collision_objects.count_width, fields, failure)) {
                return false;
            }
            const auto row_count = fields.front();
            if (!row_count) {
                return true;
            }
            std::size_t objects;
            if (!array(
                    memory, header + collision_objects.offset, row_count, collision_objects.stride, objects, failure)) {
                return false;
            }
            // 02936429–02936466 从 1 起写原正向表和 (区, 原 ID) 反向表。
            // 02fecd94 的普通环境选择器使用区 0；056905a0 最终按反向 ID 查同区 ComMap。
            asset::SceneDirectionalLighting selection;
            selection.collision = collision->ref;
            const auto light_selector = collision_objects.element->layout.at("directional_light_selector");
            for (std::size_t i = 0; i < row_count; ++i) {
                if (!memory.bytes(objects + i * collision_objects.stride + light_selector, 1, fields, failure)) {
                    return false;
                }
                auto &row = selection.rows.emplace_back();
                row.selector = fields.front();
                if (!row.selector) {
                    continue;
                }
                const auto record = directionals.find(row.selector);
                if (record != directionals.end() && record->second) {
                    row.light = record->second;
                    retain(common->ref);
                } else {
                    scene.scene.diagnostics.push_back({"world_directional_light_selection_unbound",
                        std::format("FF24 environment row {}: directional light {} has no qualified static record",
                            i,
                            row.selector)});
                }
            }
            retain(collision->ref);
            scene.scene.directional_lighting = std::move(selection);
            return true;
        }
        /** @brief 按原始 vision 输入的长度、压缩和终止规则打开正文。 */
        bool read_vision_text(const LoadedSource &root,
            const asset::AssetRef &vision,
            std::string &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto &memory = root.records;
            const auto &layout = memory.rawfile_layout();
            std::size_t header;
            ByteSpan fields;
            std::uint32_t compressed, plain;
            if (!root.header(vision, header, failure) || !memory.bytes(header, layout.record.size, fields, failure) ||
                !u32(fields, layout.record.at("compressed_payload_length"), compressed, failure) ||
                !u32(fields, layout.record.at("plain_payload_length"), plain, failure)) {
                return false;
            }
            // FF24 0x5422a60 → 0x3cf9190 的 vision 文本读取使用 0x19000 B 缓冲。
            if (plain >= 0x19000) {
                failure = {"unsupported_layout", "FF24 vision text exceeds its original input buffer"};
                return false;
            }
            std::size_t offset;
            ByteSpan stored;
            const auto size = layout.stored_size(compressed, plain);
            if (!array(memory, header + layout.record.at("payload_slot"), size, 1, offset, failure) ||
                !memory.bytes(offset, size, stored, failure)) {
                return false;
            }
            std::vector<std::uint8_t> decoded;
            ByteSpan bytes;
            if (compressed) {
                if (!compression::decode_zlib(stored, plain, decoded, failure, stop)) {
                    return false;
                }
                bytes = decoded;
            } else {
                if (stored.size() <= plain || stored[plain] != 0) {
                    failure = {"invalid_content", "FF24 uncompressed vision has no original terminator"};
                    return false;
                }
                bytes = stored.first(plain);
            }
            if (bytes.empty()) {
                return true;
            }
            output.assign(reinterpret_cast<const char *>(bytes.data()), bytes.size());
            return true;
        }
        /** @brief 冻结已核验的 FF24 云直射散射表以及来自本地图 Vision 和云体的系数。 */
        bool read_cloud_direct_light(const std::shared_ptr<cache::ICache> &cpu_cache,
            const source::SourceContext &installation,
            const LoadedSource &root,
            const asset::AssetRef &vision,
            std::string_view text,
            ReferenceCandidates &candidates,
            const catalog::IReferences &references,
            const native::CdnStore &cdn,
            asset::SourceScene &scene,
            ContentLease &lease,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            auto &cloud = *scene.scene.cloud_shape;
            if (!cloud.rgb_noise || !scene.scene.directional_lighting ||
                !std::ranges::any_of(scene.scene.directional_lighting->rows, [](const auto &row) {
                return row.light && row.light->intensity > 0;
            })) {
                return true;
            }
            std::optional<float> gain, distance;
            // Vision +0x64 → b3[430].x；+0x1c0 → b3[461].x。
            if (!iw_fastfile::read_vision_scalar(text, 0x235f7a0a2d539f42ull, 0, 100000, gain, failure, stop) ||
                !iw_fastfile::read_vision_scalar(text, 0x0b67b556eff0ab55ull, 0, 9999999, distance, failure, stop)) {
                return false;
            }
            if (gain == 0) {
                return true;
            }
            std::size_t header;
            ByteSpan fields;
            asset::SceneCloudDirectLight direct;
            // 原 CloudVolume 两项经 0354d6ef–0354d720、056b953e–056b956d 和 0571f62d–0571f653 进入单独槽位。
            if (!root.header(cloud.source, header, failure) || !root.records.bytes(header + 0x74, 8, fields, failure) ||
                !f32(fields, 0, direct.shadow_density_scale, failure) || !f32(fields, 4, direct.anisotropy, failure)) {
                return false;
            }
            // 055c1ff2–055c200a 注册 hg_lut，原云程序将它读取为 t3。
            const catalog::CatalogEntry *phase;
            if (!find_code_post_image(candidates, 0x02a3f0a532fde529ull, phase, failure)) {
                return false;
            }
            asset::SourceImage input;
            asset::ImageReadOptions options;
            options.mip = 0;
            options.native_mips = false;
            if (!image(cpu_cache, installation, phase->ref, options, cdn, input, failure, stop, &references)) {
                return false;
            }
            if (input.image.diagnostic) {
                failure = {input.image.diagnostic->code, input.image.diagnostic->message};
                return false;
            }
            direct.configuration = vision;
            direct.phase_table = {phase->ref, std::move(input.image)};
            direct.gain = gain.value_or(1.f);
            direct.shadow_distance = distance.value_or(300.f);
            if (!direct.valid()) {
                failure = {"unsupported_layout", "FF24 cloud directional scattering has unsupported optical inputs"};
                return false;
            }
            if (!source_components(scene, input, failure)) {
                return false;
            }
            lease.sources.push_back(input.lease);
            for (const auto *ref : {&direct.configuration, &direct.phase_table.source}) {
                if (std::ranges::find(scene.dependencies, *ref) == scene.dependencies.end()) {
                    scene.dependencies.push_back(*ref);
                }
            }
            scene.dependencies.insert(scene.dependencies.end(), input.dependencies.begin(), input.dependencies.end());
            cloud.rgb_noise->direct_light = std::move(direct);
            return true;
        }
        /** @brief Vision 描述表 +0x234 至 +0x250。仅对有显式曲线字段的来源补齐同表缺省值。 */
        bool read_exposure_curve(std::string_view text,
            const asset::AssetRef &configuration,
            std::optional<asset::SceneExposureCurve> &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            constexpr std::array<std::uint64_t, 8> keys{0xa8205722fb04624aull,
                0x88a6fb1edae5abaaull,
                0x2301bd1bbf7bd9b0ull,
                0x8c03304fd2546cc7ull,
                0x75d16961f3342827ull,
                0xe83a78dfd9da3a8dull,
                0x66de1d1d8c817a25ull,
                0x1b4040b94566e453ull};
            std::array values{2.84f, 7.823f, 12.81f, -3.17f, -0.651f, 1.47f, -3.17f, 2.3f};
            bool authored = false;
            for (std::size_t i = 0; i < keys.size(); ++i) {
                std::optional<float> value;
                if (!iw_fastfile::read_vision_scalar(
                        text, keys[i], i < 3 ? -10.16f : -7.5f, i < 3 ? 28.81f : 7.5f, value, failure, stop)) {
                    return false;
                }
                if (value) {
                    values[i] = *value;
                    authored = true;
                }
            }
            if (!authored) {
                return true;
            }
            asset::SceneExposureCurve curve{configuration,
                {values[0], values[1], values[2]},
                {values[3], values[4], values[5]},
                values[6],
                values[7]};
            if (!curve.valid()) {
                failure = {"unsupported_layout", "FF24 exposure anchors are not ordered"};
                return false;
            }
            output = std::move(curve);
            return true;
        }

        /** @brief 由 FF24 同地图 vision 与本地 kind54 选择原始 PQ 调色纹理。 */
        bool read_world_color_grade(const std::shared_ptr<cache::ICache> &cpu_cache,
            const source::SourceContext &installation,
            const LoadedSource &root,
            const asset::AssetRef &world,
            const asset::AssetRef &vision,
            std::string_view vision_text,
            const catalog::IReferences &references,
            const native::CdnStore &cdn,
            asset::SourceScene &scene,
            ContentLease &lease,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            ReferenceCandidates candidates(root, world, references, stop);
            std::string grade_name;
            if (!iw_fastfile::read_vision_color_grade_name(vision_text, grade_name, failure, stop)) {
                return false;
            }
            if (grade_name.empty()) {
                return true;
            }
            const catalog::CatalogEntry *grade = nullptr;
            if (!find_local_companion(candidates, world, name_rules::hash(grade_name), 54, grade, failure)) {
                return false;
            }
            if (!grade) {
                failure = {"missing_dependency", "FF24 vision color grade is not bound to the original map source"};
                return false;
            }
            std::size_t grade_header;
            ByteSpan grade_fields;
            std::optional<std::size_t> image_header;
            const auto &memory = root.records;
            const auto &layout = *memory.root_layout(54).structured;
            const auto &image_slot = *layout.child("field_10");
            if (!root.header(grade->ref, grade_header, failure) ||
                !memory.bytes(grade_header, layout.layout.size, grade_fields, failure) ||
                !memory.resolve_asset(grade_header + image_slot.offset,
                    image_slot.kind,
                    memory.root_layout(image_slot.kind).size,
                    image_header,
                    failure)) {
                return false;
            }
            // 0x574de80 读取根 +8 并经 0x574d780 发布至 cs_universal_clut_generate 的 b0。
            // 编码 1 由采样分支使用 PQ 原色空间，读写均不做额外的 Rec.2020 → Rec.709 转换。
            if (!image_header || grade_fields[layout.layout.at("color_encoding")] != 1) {
                failure = {"unsupported_layout", "FF24 color grade does not declare a supported PQ volume"};
                return false;
            }
            asset::SceneColorGrade result;
            result.configuration = vision;
            result.source = grade->ref;
            if (!scene_dependency(memory, candidates, image_slot.kind, *image_header, result.image_ref, failure)) {
                return false;
            }
            asset::ImageReadOptions options;
            options.mip = 0;
            options.rgba = false;
            options.native_mips = false;
            asset::SourceImage input;
            if (!image(cpu_cache, installation, result.image_ref, options, cdn, input, failure, stop, &references)) {
                return false;
            }
            if (input.image.diagnostic) {
                failure = {input.image.diagnostic->code, input.image.diagnostic->message};
                return false;
            }
            const auto &pixels = input.image;
            if (pixels.dimension != asset::ImageDimension::d3 || pixels.dxgi_format != 11 || pixels.srgb ||
                pixels.width != 32 || pixels.height != 32 || pixels.depth != 32 || pixels.array_layers != 1 ||
                pixels.native_payload().size() != 32 * 32 * 32 * 8) {
                failure = {"unsupported_layout", "FF24 color grade image differs from the native 32-cube input"};
                return false;
            }
            if (!source_components(scene, input, failure)) {
                return false;
            }
            lease.sources.push_back(input.lease);
            for (const auto *ref : {&result.configuration, &result.source, &result.image_ref}) {
                if (std::ranges::find(scene.dependencies, *ref) == scene.dependencies.end()) {
                    scene.dependencies.push_back(*ref);
                }
            }
            for (const auto &ref : input.dependencies) {
                if (std::ranges::find(scene.dependencies, ref) == scene.dependencies.end()) {
                    scene.dependencies.push_back(ref);
                }
            }
            result.image = std::move(input.image);
            scene.scene.color_grade = std::move(result);
            return true;
        }
        /** @brief 读取 vision 中实际声明的静态大气雾字段与同名曲线资源。 */
        bool read_world_atmospheric_fog(const std::shared_ptr<cache::ICache> &cpu_cache,
            const source::SourceContext &installation,
            const LoadedSource &root,
            const asset::AssetRef &world,
            const asset::AssetRef &vision,
            std::uint64_t vision_key,
            std::string_view vision_text,
            bool map_default,
            ReferenceCandidates &candidates,
            const catalog::IReferences &references,
            const native::CdnStore &cdn,
            asset::SourceScene &scene,
            ContentLease &lease,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            asset::SceneAtmosphericFog result;
            bool selected;
            if (!iw_fastfile::read_vision_atmospheric_parameters(vision_text, selected, result, failure, stop)) {
                return false;
            }
            if (!selected) {
                return true;
            }
            const catalog::CatalogEntry *fog = nullptr;
            if (!find_local_companion(candidates, world, vision_key, 55, fog, failure)) {
                return false;
            }
            if (!fog) {
                failure = {
                    "missing_dependency", "FF24 vision fog curve has no unique occurrence in the original map source"};
                return false;
            }
            const auto &memory = root.records;
            const auto &layout = *memory.root_layout(55).structured;
            const auto &image_slot = *layout.child("image");
            std::size_t header;
            ByteSpan values;
            std::optional<std::size_t> image_header;
            if (!root.header(fog->ref, header, failure) || !memory.bytes(header, layout.layout.size, values, failure) ||
                !f32(values, layout.layout.at("start_distance"), result.start_distance, failure) ||
                !f32(values, layout.layout.at("weighted_divisor_parameter"), result.half_distance, failure) ||
                !f32(values, layout.layout.at("range"), result.range, failure) ||
                !memory.resolve_asset(header + image_slot.offset,
                    image_slot.kind,
                    memory.root_layout(image_slot.kind).size,
                    image_header,
                    failure)) {
                return false;
            }
            result.configuration = vision;
            result.source = fog->ref;
            if (image_header) {
                if (!scene_dependency(memory, candidates, image_slot.kind, *image_header, result.image_ref, failure)) {
                    return false;
                }
            } else {
                // 055c1e19 注册原零曲线，0378c98c-0378c99a 在曲线图像槽为空时取同一资源。
                constexpr auto neutral_curve_key = 0x1819509e5331ee98ull;
                const catalog::CatalogEntry *code_image;
                if (!find_code_post_image(candidates, neutral_curve_key, code_image, failure)) {
                    return false;
                }
                result.image_ref = code_image->ref;
            }
            asset::ImageReadOptions options;
            options.mip = 0;
            options.native_mips = false;
            asset::SourceImage input;
            if (!image(cpu_cache, installation, result.image_ref, options, cdn, input, failure, stop, &references)) {
                return false;
            }
            if (input.image.diagnostic) {
                failure = {input.image.diagnostic->code, input.image.diagnostic->message};
                return false;
            }
            // FF24 水 tile PS 的实际 Rayleigh 常量是 0x3fae8ec8a0000000。
            result.rayleigh_phase_scale = 0x1.e8ec8ap-5f;
            result.curve = std::move(input.image);
            if (!result.valid()) {
                failure = {"unsupported_layout", "FF24 atmospheric fog has an unsupported curve or scattering values"};
                return false;
            }
            if (!source_components(scene, input, failure)) {
                return false;
            }
            lease.sources.push_back(input.lease);
            for (const auto *ref : {&result.configuration, &result.source, &result.image_ref}) {
                if (std::ranges::find(scene.dependencies, *ref) == scene.dependencies.end()) {
                    scene.dependencies.push_back(*ref);
                }
            }
            for (const auto &ref : input.dependencies) {
                if (std::ranges::find(scene.dependencies, ref) == scene.dependencies.end()) {
                    scene.dependencies.push_back(ref);
                }
            }
            if (map_default) {
                scene.scene.atmospheric_fog = std::move(result);
            } else {
                scene.scene.atmospheric_fog_states.push_back(std::move(result));
            }
            return true;
        }

        /** @brief 冻结同文件其他有效的原 Vision/Fogspline 状态，保留各自的绑定失败。 */
        bool read_world_atmospheric_fog_states(const std::shared_ptr<cache::ICache> &cpu_cache,
            const source::SourceContext &installation,
            const LoadedSource &root,
            const asset::AssetRef &world,
            std::uint64_t default_key,
            ReferenceCandidates &candidates,
            const catalog::IReferences &references,
            const native::CdnStore &cdn,
            asset::SourceScene &scene,
            ContentLease &lease,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            catalog::CatalogQuery query;
            query.type_ids = {"native:24:00000037"};
            query.source_id = world.source_id;
            query.limit = 500;
            std::set<std::uint64_t> inspected{default_key};
            do {
                catalog::CatalogPage page;
                if (!references.query(page, failure, query)) {
                    return false;
                }
                for (const auto &row : page.entries) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    if (row.ref.source_generation != world.source_generation ||
                        row.ref.source_revision != world.source_revision) {
                        failure = {"source_changed", "FF24 fogspline source differs from the frozen World"};
                        return false;
                    }
                    Occurrence original;
                    if (!occurrence(row.ref, original, failure)) {
                        return false;
                    }
                    if (original.kind != 55) {
                        failure = {"invalid_catalog_reference", "FF24 fogspline query returned a different type"};
                        return false;
                    }
                    const auto key = original.key;
                    if ((key >> 63) || !inspected.insert(key).second) {
                        continue;
                    }
                    const catalog::CatalogEntry *vision = nullptr;
                    diagnostics::Failure detail;
                    std::string vision_text;
                    if (find_local_companion(candidates, world, key, 68, vision, detail)) {
                        if (!vision) {
                            detail = {"missing_dependency", "No same-source Vision matches the original fogspline"};
                        } else if (read_vision_text(root, vision->ref, vision_text, detail, stop) &&
                            read_world_atmospheric_fog(cpu_cache,
                                installation,
                                root,
                                world,
                                vision->ref,
                                key,
                                vision_text,
                                false,
                                candidates,
                                references,
                                cdn,
                                scene,
                                lease,
                                detail,
                                stop)) {
                            continue;
                        }
                    }
                    if (!asset::isolatable_content_error(detail.code) &&
                        !detail.code.starts_with("dependency_index_") && detail.code != "unsupported_image_format") {
                        failure = std::move(detail);
                        return false;
                    }
                    scene.scene.diagnostics.push_back({detail.code,
                        localization::Text(std::format("FF24 fog state {:016x}: ", key)) + detail.message});
                }
                query.cursor = std::move(page.next_cursor);
            } while (query.cursor);
            return true;
        }

        /** @brief 地图 HwConfig 顶层对原云体、噪声和质量分支的明确选择。 */
        struct MapEnvironmentConfiguration {
            std::string cloud, noise;
            std::optional<bool> optics_enabled;
            /// @brief 本地密度有理项、噪声采样 mip 分辨率的原生注册默认。
            float rational = 545.f, lod_scale = 1.f;
            std::optional<float> wetness, rain_strength;
        };

        /** @brief 从地图 HwConfig 的无条件顶层读取经核验的天气和云输入。 */
        bool read_map_environment_configuration(const Memory &memory,
            std::size_t header,
            MapEnvironmentConfiguration &output,
            diagnostics::Failure &failure) {
            const auto &root = memory.configuration_record("HardwareConfig");
            const auto &nodes = *root.child("nodes");
            const auto &conditions = *nodes.element->child("conditions");
            const auto &items = *conditions.element->child("values");
            const auto &item_layout = items.element->layout;
            const auto &payload = *items.element->child("payload");
            const auto &value_layout = memory.configuration_record("HardwareConfigValue");
            const auto &rules = root.constants;
            ByteSpan fields;
            std::uint32_t selector, group_count, node_count;
            if (!memory.bytes(header, root.layout.size, fields, failure) ||
                !u32(fields, root.layout.at("selector"), selector, failure) ||
                !u32(fields, root.child("groups")->count_offset, group_count, failure) ||
                !u32(fields, nodes.count_offset, node_count, failure)) {
                return false;
            }
            if (selector != rules.at("environment_selector") || group_count != 0 || node_count != 1) {
                return true;
            }
            std::size_t node;
            ByteSpan node_fields;
            std::uint32_t condition_count, name_count;
            std::uint64_t node_flags;
            if (!array(memory, header + nodes.offset, node_count, nodes.stride, node, failure) ||
                !memory.bytes(node, nodes.stride, node_fields, failure) ||
                !u64(node_fields, nodes.element->layout.at("flags"), node_flags, failure) ||
                !u32(node_fields, conditions.count_offset, condition_count, failure) ||
                !u32(node_fields, nodes.element->child("names")->count_offset, name_count, failure)) {
                return false;
            }
            if (node_flags || condition_count != 1 || name_count) {
                return true;
            }
            std::size_t condition, values;
            ByteSpan condition_fields;
            std::uint32_t count;
            if (!array(memory, node + conditions.offset, condition_count, conditions.stride, condition, failure) ||
                !memory.bytes(condition, conditions.stride, condition_fields, failure) ||
                !u32(condition_fields, items.count_offset, count, failure) ||
                !u32(condition_fields, conditions.element->child("names")->count_offset, name_count, failure)) {
                return false;
            }
            if (name_count) {
                return true;
            }
            if (!array(memory, condition + items.offset, count, items.stride, values, failure)) {
                return false;
            }
            for (std::size_t index = 0; index < count; ++index) {
                const auto row = values + index * items.stride;
                ByteSpan tag;
                if (!memory.bytes(row + item_layout.at("type"), 1, tag, failure)) {
                    return false;
                }
                if (tag[0] != rules.at("environment_value_tag")) {
                    continue;
                }
                std::optional<std::size_t> value;
                if (!memory.resolve(row + payload.offset, value_layout.layout.size, value, failure)) {
                    return false;
                }
                if (!value) {
                    continue;
                }
                ByteSpan value_fields;
                std::uint64_t name_key;
                std::uint32_t value_type;
                if (!memory.bytes(*value, value_layout.layout.size, value_fields, failure) ||
                    !u64(value_fields, value_layout.layout.at("name_key"), name_key, failure) ||
                    !u32(value_fields, value_layout.layout.at("value_type"), value_type, failure)) {
                    return false;
                }
                // 0354d510 / 0354d750 选择原资源，056b94a6 检查光学开关，其他两项进入实际 b3。
                constexpr auto cloud_key = 0xbd8a970582340989ull;
                constexpr auto noise_key = 0x66bdfcbe954f0f83ull;
                constexpr auto optics_key = 0x1a47db7921eade63ull;
                constexpr auto rational_key = 0x0c8528b71024d98cull;
                constexpr auto lod_key = 0x9a2547253f6e11c1ull;
                constexpr auto wetness_key = 0x8adcf05d62fe94fdull;
                constexpr auto rain_key = 0x1d03444cd52cc348ull;
                const bool weather_scalar = name_key == wetness_key || name_key == rain_key;
                if (value_fields[value_layout.layout.at("string_flag_0")] != rules.at("string_available") ||
                    !(((name_key == cloud_key || name_key == noise_key) &&
                          value_type == rules.at("resource_value_type")) ||
                        (name_key == optics_key && value_type == rules.at("boolean_value_type")) ||
                        ((name_key == rational_key || name_key == lod_key || weather_scalar) &&
                            value_type == rules.at("scalar_value_type")))) {
                    continue;
                }
                std::optional<std::size_t> text;
                std::string name;
                bool terminated = false;
                if (!memory.resolve(*value + value_layout.child("name_0")->offset, 1, text, failure) ||
                    (text && !memory.text(*text, 256, name, terminated, failure))) {
                    return false;
                }
                if (!terminated || name.empty()) {
                    failure = {"unsupported_layout", "FF24 cloud configuration has an empty value"};
                    return false;
                }
                if (name_key == cloud_key || name_key == noise_key) {
                    auto &resource = name_key == cloud_key ? output.cloud : output.noise;
                    if (!resource.empty() && resource != name) {
                        failure = {"unsupported_layout", "FF24 map has conflicting unconditional cloud selections"};
                        return false;
                    }
                    resource = std::move(name);
                } else if (name_key == optics_key) {
                    if ((name != "0" && name != "1") ||
                        (output.optics_enabled && *output.optics_enabled != (name == "1"))) {
                        failure = {"unsupported_layout", "FF24 map has an unverified cloud optics switch"};
                        return false;
                    }
                    output.optics_enabled = name == "1";
                } else {
                    float scalar;
                    const auto end = name.data() + name.size();
                    const auto parsed = std::from_chars(name.data(), end, scalar);
                    if (parsed.ec != std::errc{} || parsed.ptr != end || !std::isfinite(scalar) ||
                        (weather_scalar ? (scalar < 0 || scalar > 1) : scalar <= 0)) {
                        failure = {"unsupported_layout", "FF24 map has an unverified environment scalar"};
                        return false;
                    }
                    if (weather_scalar) {
                        auto &option = name_key == wetness_key ? output.wetness : output.rain_strength;
                        if (option && *option != scalar) {
                            failure = {"unsupported_layout", "FF24 map has conflicting unconditional weather values"};
                            return false;
                        }
                        option = scalar;
                    } else {
                        auto &option = name_key == lod_key ? output.lod_scale : output.rational;
                        option = scalar;
                    }
                }
            }
            return true;
        }

        /** @brief 发布本地图 HwConfig 选择的原始距离场和有绑定的垂直剖面。 */
        bool read_world_cloud_shape(const source::SourceContext &installation,
            const LoadedSource &root,
            const asset::AssetRef &world,
            const catalog::IReferences &references,
            const native::CdnStore &cdn,
            const compression::Oodle &decoder,
            asset::SourceScene &scene,
            ContentLease &lease,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto &memory = root.records;
            ReferenceCandidates candidates(root, world, references, stop);
            std::optional<asset::AssetRef> configuration;
            MapEnvironmentConfiguration settings;
            for (const auto &[header, kind] : memory.kinds) {
                if (kind != 166 || !memory.header_origins.contains(header)) {
                    continue;
                }
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                MapEnvironmentConfiguration authored;
                if (!read_map_environment_configuration(memory, header, authored, failure)) {
                    return false;
                }
                if (authored.cloud.empty()) {
                    continue;
                }
                if (configuration) {
                    failure = {"unsupported_layout", "FF24 map cloud configuration has multiple owned definitions"};
                    return false;
                }
                asset::AssetRef ref;
                if (!scene_dependency(memory, candidates, 166, header, ref, failure)) {
                    return false;
                }
                configuration = std::move(ref);
                settings = std::move(authored);
            }
            if (!configuration) {
                return true;
            }
            const catalog::CatalogEntry *cloud = nullptr;
            if (!find_local_companion(candidates, world, name_rules::hash(settings.cloud), 146, cloud, failure)) {
                return false;
            }
            if (!cloud) {
                failure = {"missing_dependency", "FF24 map cloud configuration has no matching owned CloudVolume"};
                return false;
            }
            std::size_t header;
            ByteSpan fields;
            const auto &cloud_layout = memory.configuration_record("VolumetricCloud");
            const auto &wire = cloud_layout.layout;
            if (!root.header(cloud->ref, header, failure) || !memory.bytes(header, wire.size, fields, failure)) {
                return false;
            }
            asset::SceneCloudShape result;
            result.source = cloud->ref;
            for (std::size_t axis = 0; axis < 3; ++axis) {
                if (!f32(fields, wire.at("minimum") + 4 * axis, result.minimum[axis], failure) ||
                    !f32(fields, wire.at("extent") + 4 * axis, result.extent[axis], failure)) {
                    return false;
                }
            }
            std::optional<std::size_t> distance_header;
            if (!memory.resolve_asset(header + cloud_layout.child("field_18")->offset,
                    cloud_layout.child("field_18")->kind,
                    memory.root_layout(21).size,
                    distance_header,
                    failure)) {
                return false;
            }
            if (!distance_header) {
                failure = {"missing_dependency", "FF24 CloudVolume has no bound distance field"};
                return false;
            }
            auto image_lease = std::make_shared<ContentLease>();
            asset::ImageReadOptions image_options;
            image_options.mip = 0;
            image_options.native_mips = false;
            const auto read_image = [&](std::size_t source_header,
                                        asset::AssetRef &ref,
                                        asset::ImageData &data,
                                        ContentLease &image_source,
                                        diagnostics::Failure &image_failure,
                                        bool complete_mips = false) {
                auto options = image_options;
                options.native_mips = complete_mips;
                native::ImageInput snapshot;
                if (!scene_dependency(memory, candidates, 21, source_header, ref, image_failure) ||
                    !native::image_input(memory, source_header, snapshot, image_failure) ||
                    !read_image_data(
                        snapshot, installation, options, cdn, decoder, image_source, data, image_failure, stop)) {
                    return false;
                }
                if (data.diagnostic) {
                    image_failure = {data.diagnostic->code, data.diagnostic->message};
                    return false;
                }
                return true;
            };
            if (!read_image(*distance_header, result.image_ref, result.distance_field, *image_lease, failure)) {
                return false;
            }

            std::optional<std::size_t> type_header, profile_header;
            diagnostics::Failure profile_failure;
            std::shared_ptr<ContentLease> accepted_profile_lease;
            if (memory.resolve_asset(header + cloud_layout.child("field_08")->offset,
                    cloud_layout.child("field_08")->kind,
                    memory.root_layout(21).size,
                    type_header,
                    profile_failure) &&
                memory.resolve_asset(header + cloud_layout.child("field_10")->offset,
                    cloud_layout.child("field_10")->kind,
                    memory.root_layout(21).size,
                    profile_header,
                    profile_failure) &&
                type_header && profile_header) {
                // cs_fog_raymarching_clouds 的 t8 取离散类型，t9 按四个类型的剖面列插值。
                asset::SceneCloudProfile profile;
                auto profile_lease = std::make_shared<ContentLease>();
                profile_lease->streams = image_lease->streams;
                if (read_image(*type_header,
                        profile.type_map.source,
                        profile.type_map.image,
                        *profile_lease,
                        profile_failure) &&
                    read_image(*profile_header,
                        profile.profiles.source,
                        profile.profiles.image,
                        *profile_lease,
                        profile_failure)) {
                    if (profile.valid()) {
                        accepted_profile_lease = std::move(profile_lease);
                        result.profile = std::move(profile);
                    } else {
                        profile_failure = {
                            "unsupported_layout", "FF24 CloudVolume profile images have an unverified format"};
                    }
                }
            }
            if (settings.optics_enabled.value_or(false) && result.profile) {
                asset::SceneCloudRgbNoise optics;
                asset::Vec3 velocity;
                // 原云程序使用 b3[43].xyz，对应 +0x50 的原 RGB。+0x5c 缩放的是另一路颜色。
                for (std::size_t axis = 0; axis < 3; ++axis) {
                    if (!f32(fields, wire.at("noise_frequencies") + 4 * axis, optics.frequencies[axis], failure) ||
                        !f32(fields, wire.at("noise_velocity") + 4 * axis, velocity[axis], failure) ||
                        !f32(fields, wire.at("color_rgb") + 4 * axis, optics.color[axis], failure)) {
                        return false;
                    }
                }
                // 0354d63d..0354d6c4 → 056b9601..056b9656 → 0571f5cd..0571f759。
                float profile_limit;
                if (!f32(fields, wire.at("density"), optics.density[0], failure) ||
                    !f32(fields, wire.at("density") + 4, optics.density[1], failure) ||
                    !f32(fields, wire.at("profile_limit"), profile_limit, failure) ||
                    !f32(fields, wire.at("noise_exponent"), optics.exponent, failure)) {
                    return false;
                }
                if (!std::isfinite(profile_limit)) {
                    failure = {"unsupported_layout", "FF24 cloud has a nonfinite profile limit"};
                    return false;
                }
                optics.density[2] = settings.rational;
                optics.density[3] = 1.f / std::clamp(profile_limit, 0.0001f, 0.9999f);
                optics.lod_scale = settings.lod_scale;
                const catalog::CatalogEntry *noise = nullptr;
                if (!settings.noise.empty() &&
                    !find_local_companion(candidates, world, name_rules::hash(settings.noise), 21, noise, failure)) {
                    return false;
                }
                if (std::ranges::any_of(velocity, [](float speed) {
                    return speed != 0;
                })) {
                    profile_failure = {"unsupported_layout", "FF24 cloud declares an animated noise offset"};
                } else if (!noise) {
                    profile_failure = {"missing_dependency", "FF24 cloud optics has no owned noise image"};
                } else {
                    std::size_t noise_header;
                    if (!root.header(noise->ref, noise_header, failure)) {
                        return false;
                    }
                    auto noise_lease = std::make_shared<ContentLease>();
                    noise_lease->streams = image_lease->streams;
                    if (read_image(noise_header,
                            optics.noise_volume.source,
                            optics.noise_volume.image,
                            *noise_lease,
                            profile_failure,
                            true)) {
                        if (!optics.valid()) {
                            profile_failure = {
                                "unsupported_layout", "FF24 cloud optics differs from the verified BC7 input"};
                        } else {
                            if (!stream_components(scene, *noise_lease, failure)) {
                                return false;
                            }
                            if (noise_lease->streams || !noise_lease->caches.empty()) {
                                lease.sources.push_back(std::move(noise_lease));
                            }
                            if (std::ranges::find(scene.dependencies, optics.noise_volume.source) ==
                                scene.dependencies.end()) {
                                scene.dependencies.push_back(optics.noise_volume.source);
                            }
                            result.rgb_noise = std::move(optics);
                        }
                    }
                }
            }
            if (!profile_failure.code.empty()) {
                if (!asset::isolatable_content_error(profile_failure.code) &&
                    profile_failure.code != "unsupported_image_format" &&
                    !profile_failure.code.starts_with("dependency_index_")) {
                    failure = std::move(profile_failure);
                    return false;
                }
                scene.scene.diagnostics.emplace_back(profile_failure.code, profile_failure.message);
            }
            if (!result.valid()) {
                failure = {"unsupported_layout", "FF24 CloudVolume differs from the verified static R8 distance field"};
                return false;
            }
            if (!stream_components(scene, *image_lease, failure)) {
                return false;
            }
            if (image_lease->streams || !image_lease->caches.empty()) {
                lease.sources.push_back(std::move(image_lease));
            }
            if (accepted_profile_lease) {
                if (!stream_components(scene, *accepted_profile_lease, failure)) {
                    return false;
                }
                if (accepted_profile_lease->streams || !accepted_profile_lease->caches.empty()) {
                    lease.sources.push_back(std::move(accepted_profile_lease));
                }
                for (const auto *ref : {&result.profile->type_map.source, &result.profile->profiles.source}) {
                    if (std::ranges::find(scene.dependencies, *ref) == scene.dependencies.end()) {
                        scene.dependencies.push_back(*ref);
                    }
                }
            }
            for (const auto *ref : {&*configuration, &result.source, &result.image_ref}) {
                if (std::ranges::find(scene.dependencies, *ref) == scene.dependencies.end()) {
                    scene.dependencies.push_back(*ref);
                }
            }
            scene.scene.cloud_shape = std::move(result);
            return true;
        }

        /** @brief 读取由 FF24 World 静态天气投影选择的地图独有深度图。 */
        bool read_world_projected_weather(const source::SourceContext &installation,
            const LoadedSource &root,
            const asset::AssetRef &world,
            std::size_t world_header,
            const catalog::IReferences &references,
            const native::CdnStore &cdn,
            const compression::Oodle &decoder,
            Dependencies &dependencies,
            asset::SourceScene &scene,
            ContentLease &lease,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto &memory = root.records;
            ReferenceCandidates candidates(root, world, references, stop);
            asset::SceneProjectedWeather weather;
            for (const auto &[header, kind] : memory.kinds) {
                if (kind != 166 || !memory.header_origins.contains(header)) {
                    continue;
                }
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                MapEnvironmentConfiguration settings;
                if (!read_map_environment_configuration(memory, header, settings, failure)) {
                    return false;
                }
                const float wetness = settings.wetness.value_or(0);
                const float rain = settings.rain_strength.value_or(0);
                if (wetness == 0 && rain == 0) {
                    continue;
                }
                if (!weather.configuration.asset_id.empty()) {
                    failure = {"unsupported_layout", "FF24 map has more than one active precipitation configuration"};
                    return false;
                }
                if (!scene_dependency(memory, candidates, 166, header, weather.configuration, failure)) {
                    return false;
                }
                weather.wetness = wetness;
                weather.rain_strength = rain;
            }
            if (weather.configuration.asset_id.empty()) {
                return true;
            }
            const auto &world_layout = memory.configuration_record("GraphicsMap");
            const auto &cell_table = *world_layout.child("environment_cells");
            const auto &cell_layout = *cell_table.element;
            const auto &depth_table = *world_layout.child("array_8b0");
            const auto &depth_layout = *depth_table.element;
            const auto &depth_image = *depth_layout.child("image");
            ByteSpan header;
            std::uint32_t cell_count, depth_count;
            if (!memory.bytes(world_header, world_layout.layout.size, header, failure) ||
                !u32(header, cell_table.count_offset, cell_count, failure) ||
                !u32(header, depth_table.count_offset, depth_count, failure)) {
                return false;
            }
            // 05723780 逆序选 +0x8a0 的 72B 相机区；056fd482 以原区号选 +0x8b0 的 96B 投影行。
            if (!cell_count) {
                failure = {"missing_dependency", "FF24 authored weather has no original World camera cells"};
                return false;
            }
            std::size_t cells, projections = 0;
            if (!array(memory, world_header + cell_table.offset, cell_count, cell_table.stride, cells, failure) ||
                (depth_count &&
                    !array(memory,
                        world_header + depth_table.offset,
                        depth_count,
                        depth_table.stride,
                        projections,
                        failure))) {
                return false;
            }

            asset::ImageReadOptions image_options;
            image_options.mip = 0;
            image_options.native_mips = false;
            auto image_lease = std::make_shared<ContentLease>();
            const auto read_texture = [&](const Memory &image_memory, std::size_t at, asset::ImageData &data) {
                native::ImageInput input;
                if (!native::image_input(image_memory, at, input, failure) ||
                    !read_image_data(
                        input, installation, image_options, cdn, decoder, *image_lease, data, failure, stop)) {
                    return false;
                }
                if (data.diagnostic) {
                    failure = {data.diagnostic->code, data.diagnostic->message};
                    return false;
                }
                return true;
            };
            weather.regions.resize(cell_count);
            for (std::uint32_t i = 0; i < cell_count; ++i) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                auto &region = weather.regions[i];
                auto &bounds = region.bounds.emplace();
                ByteSpan cell_fields;
                std::uint32_t geometry_count;
                if (!memory.bytes(
                        cells + std::size_t(i) * cell_table.stride, cell_table.stride, cell_fields, failure) ||
                    !u32(cell_fields, cell_layout.child("array_28")->count_offset, geometry_count, failure)) {
                    return false;
                }
                for (std::size_t axis = 0; axis < 3; ++axis) {
                    if (!f32(cell_fields, cell_layout.layout.at("center") + axis * 4, bounds.center[axis], failure) ||
                        !f32(cell_fields,
                            cell_layout.layout.at("half_extent") + axis * 4,
                            bounds.half_extent[axis],
                            failure)) {
                        return false;
                    }
                }
                region.has_geometry = geometry_count != 0;
                if (!region.has_geometry || i >= depth_count) {
                    continue;
                }
                const auto projection_header = projections + std::size_t(i) * depth_table.stride;
                std::optional<std::size_t> image_header;
                if (!memory.resolve_asset(projection_header + depth_image.offset,
                        depth_image.kind,
                        memory.root_layout(depth_image.kind).size,
                        image_header,
                        failure)) {
                    return false;
                }
                if (!image_header) {
                    continue;
                }
                ByteSpan fields;
                if (!memory.bytes(projection_header, depth_table.stride, fields, failure)) {
                    return false;
                }
                auto &projection = region.projection.emplace();
                asset::Vec3 half_extent;
                for (std::size_t axis = 0; axis < 3; ++axis) {
                    if (!f32(fields, depth_layout.layout.at("half_extent") + axis * 4, half_extent[axis], failure)) {
                        return false;
                    }
                }
                if (!std::ranges::all_of(half_extent, [](float value) {
                    return std::isfinite(value) && value > 0;
                })) {
                    failure = {
                        "unsupported_layout", std::format("FF24 precipitation row {} has nonpositive extents", i)};
                    return false;
                }
                for (std::size_t row = 0; row < 3; ++row) {
                    for (std::size_t column = 0; column < 4; ++column) {
                        if (!f32(fields,
                                depth_layout.layout.at("projection") + (column * 4 + row) * 4,
                                projection.projection[row][column],
                                failure)) {
                            return false;
                        }
                    }
                }
                // 0572093f–05720a41 使用原注册距离 4、启用 6 的半径和原图半高乘 2^-16。
                projection.radius = 3.f / std::hypot(half_extent[0], half_extent[1]);
                projection.depth_jitter = half_extent[2] * 0x1p-16f;
                for (auto &row : projection.projection) {
                    row[3] += row[2] * (4.f + projection.depth_jitter);
                }
                if (!scene_dependency(memory, candidates, 21, *image_header, projection.depth.source, failure) ||
                    !read_texture(memory, *image_header, projection.depth.image)) {
                    return false;
                }
            }
            if (weather.rain_strength > 0) {
                // 055c22a1 / 057bf79a：FF24 的 code image 第 54 项从此原始 kind21 获得。
                constexpr auto normal_key = 0x4acdbe4e10cb7de6ull;
                std::vector<const catalog::CatalogEntry *> normal_candidates;
                if (!candidates.find(21, normal_key, {}, normal_candidates, failure)) {
                    return false;
                }
                const asset::AssetRef *selected = nullptr;
                for (const auto *candidate : normal_candidates) {
                    if (candidate->ref.source_path.stem() != "code_post_gfx") {
                        continue;
                    }
                    if (selected) {
                        failure = {"ambiguous_dependency", "FF24 rain normal has multiple original code-image sources"};
                        return false;
                    }
                    selected = &candidate->ref;
                }
                if (!selected) {
                    failure = {"missing_dependency", "FF24 map rain has no frozen Source54 image"};
                    return false;
                }
                ResolvedRecord normal;
                if (!dependencies.read_candidate(*selected, normal, failure)) {
                    return false;
                }
                asset::SceneImageSource image;
                image.source = *selected;
                if (!read_texture(normal.source->records, normal.header, image.image)) {
                    return false;
                }
                weather.rain = std::move(image);
            }
            if (!weather.valid()) {
                failure = {"unsupported_layout", "FF24 precipitation does not match the verified native textures"};
                return false;
            }
            if (!stream_components(scene, *image_lease, failure)) {
                return false;
            }
            if (image_lease->streams || !image_lease->caches.empty()) {
                lease.sources.push_back(std::move(image_lease));
            }
            const auto retain = [&](const asset::AssetRef &ref) {
                if (std::ranges::find(scene.dependencies, ref) == scene.dependencies.end()) {
                    scene.dependencies.push_back(ref);
                }
            };
            retain(weather.configuration);
            if (weather.rain) {
                retain(weather.rain->source);
            }
            for (const auto &region : weather.regions) {
                if (region.projection) {
                    retain(region.projection->depth.source);
                }
            }
            scene.scene.projected_weather = std::move(weather);
            return true;
        }

        /** @brief 读取同一源碰撞图绑定的天空原图、颜色序列与区间运动图。 */
        /// @brief 从当前分区的布局解释内联图像的共享字段。
        bool read_zone_texture_fields(ByteSpan row,
            const iw_fastfile::RecordLayout &wire,
            iw_fastfile::InlineTextureFields &texture,
            diagnostics::Failure &failure) {
            texture.format = row[wire.at("format")];
            texture.mip_count = row[wire.at("mip_count")];
            return u16(row, wire.at("width"), texture.width, failure) &&
                u16(row, wire.at("height"), texture.height, failure) &&
                u16(row, wire.at("depth"), texture.depth, failure) &&
                u16(row, wire.at("layers"), texture.layers, failure) &&
                u32(row, wire.at("flags"), texture.flags, failure) &&
                u32(row, wire.at("byte_count"), texture.byte_count, failure);
        }

        /** @brief 从实际分区读取原始烘焙体纹理和采样表。 */
        bool read_partition_baked_lighting(const ResolvedRecord &zone,
            std::uint32_t partition,
            std::span<const asset::SceneBakedPlacement> placements,
            ReferenceCandidates &candidates,
            asset::SourceScene &scene,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto &memory = zone.source->records;
            const auto &group = *memory.configuration_record("GraphicsZone").child("geometry_group");
            std::vector<asset::ProviderPayload> fields;
            diagnostics::Failure field_failure;
            if (!zone_probe_fields(memory, zone.header, partition, fields, field_failure, stop)) {
                if (!asset::isolatable_content_error(field_failure.code)) {
                    failure = std::move(field_failure);
                    return false;
                }
                scene.scene.diagnostics.push_back({field_failure.code, field_failure.message});
            } else if (!fields.empty()) {
                asset::AssetRef owner;
                if (zone.reference) {
                    owner = *zone.reference;
                } else if (!scene_dependency(memory, candidates, 51, zone.header, owner, failure)) {
                    return false;
                }
                if (std::ranges::find(scene.dependencies, owner) == scene.dependencies.end()) {
                    scene.dependencies.push_back(std::move(owner));
                }
                for (auto &field : fields) {
                    scene.scene.illumination_fields.push_back(std::move(field));
                }
            }
            const auto &baked_slot = *group.element->child("blob_group");
            const auto &baked_layout = *baked_slot.element;
            const auto &locations_field = *baked_layout.child("locations");
            const auto &transforms_field = *baked_layout.child("transforms");
            const auto &location_wire = locations_field.element->layout;
            const auto &transform_wire = transforms_field.element->layout;
            std::optional<std::size_t> baked;
            if (!memory.resolve(
                    zone.header + group.offset + baked_slot.offset, baked_layout.layout.size, baked, failure)) {
                return false;
            }
            if (!baked) {
                return true;
            }
            asset::SceneBakedLighting result;
            result.partition = partition;
            native::ByteSpan header;
            if (!memory.bytes(*baked, baked_layout.layout.size, header, failure) ||
                !u32(header, locations_field.count_offset, result.sample_count, failure)) {
                return false;
            }
            if (result.sample_count == 0) {
                return true;
            }
            std::size_t locations, transforms;
            // 原始 03aeb490 读取本分区独有的 32 B 与 64 B 表。
            if (!array(memory,
                    *baked + locations_field.offset,
                    result.sample_count,
                    locations_field.stride,
                    locations,
                    failure) ||
                !array(memory,
                    *baked + transforms_field.offset,
                    result.sample_count,
                    transforms_field.stride,
                    transforms,
                    failure)) {
                return false;
            }
            for (const auto &[name, format, dxgi, image] : {std::tuple{"lighting", 35u, 26u, &result.lighting},
                     std::tuple{"high_bands", 6u, 28u, &result.high_bands}}) {
                const auto &texture_slot = *baked_layout.child(name);
                const auto &texture_layout = *texture_slot.element;
                const auto &payload = *texture_layout.child("payload");
                iw_fastfile::InlineTextureFields fields;
                std::size_t pixel_address;
                native::ByteSpan pixels;
                if (!read_zone_texture_fields(header.subspan(texture_slot.offset, texture_layout.layout.size),
                        texture_layout.layout,
                        fields,
                        failure) ||
                    !array(memory,
                        *baked + texture_slot.offset + payload.offset,
                        fields.byte_count,
                        1,
                        pixel_address,
                        failure) ||
                    !memory.bytes(pixel_address, fields.byte_count, pixels, failure) ||
                    !iw_fastfile::read_baked_volume_image(
                        fields, pixels, static_cast<std::uint8_t>(format), dxgi, *image, failure, stop)) {
                    return false;
                }
            }
            result.moment_weight = asset::SceneBakedMomentWeight::rgb_sum;
            // 024 VS 的 t21.2/t22.2 取本区三维坐标，再由运行态区槽重排。
            // 文件 32 B 位置行包含归一化跨度和首样本中心，64 B 变换行包含三个 f32x4 点积。
            result.samples.resize(result.sample_count);
            const std::array dimensions{result.lighting.width, result.lighting.height, result.lighting.depth};
            for (std::size_t index = 0; index < result.samples.size(); ++index) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                native::ByteSpan location, transform;
                if (!memory.bytes(locations + index * locations_field.stride, location_wire.size, location, failure) ||
                    !memory.bytes(
                        transforms + index * transforms_field.stride, transform_wire.size, transform, failure)) {
                    return false;
                }
                const auto &tail = transform_wire.fields.at("tail");
                if (std::ranges::any_of(transform.subspan(tail.offset, tail.width),
                        [](std::uint8_t byte) {
                    return byte != 0;
                }) ||
                    location[location_wire.at("active")] != 1) {
                    continue;
                }
                asset::SceneBakedSample sample;
                for (std::size_t axis = 0; axis < sample.rows.size(); ++axis) {
                    float scale, first;
                    const auto axis_offset = sizeof(float) * axis;
                    if (!f32(location, location_wire.at("scale") + axis_offset, scale, failure) ||
                        !f32(location, location_wire.at("first_sample") + axis_offset, first, failure)) {
                        return false;
                    }
                    const auto dimension = float(dimensions[axis]);
                    const float start = first * dimension - 0.5f;
                    const float span = scale * dimension;
                    const float rounded_start = std::round(start);
                    const float rounded_span = std::round(span);
                    if (!std::isfinite(start) || !std::isfinite(span) || rounded_start < 0 || rounded_span < 0 ||
                        rounded_start + rounded_span >= dimension || std::abs(start - rounded_start) > 1e-4f ||
                        std::abs(span - rounded_span) > 1e-4f ||
                        rounded_span + 1.0f != location[location_wire.at("cell_counts") + axis]) {
                        failure = {"invalid_content", "FF24 baked lighting sample exceeds its source grid"};
                        return false;
                    }
                    sample.origin[axis] = static_cast<std::uint16_t>(rounded_start);
                    sample.span[axis] = static_cast<std::uint16_t>(rounded_span);
                    auto &row = sample.rows[axis];
                    for (std::size_t component = 0; component < row.size(); ++component) {
                        if (!f32(transform,
                                transform_wire.at("rows") + (row.size() * axis + component) * sizeof(float),
                                row[component],
                                failure)) {
                            return false;
                        }
                    }
                }
                result.samples[index] = sample;
            }

            for (const auto &placement : placements) {
                if (placement.sample < result.samples.size() && result.samples[placement.sample]) {
                    result.placements.push_back(placement);
                }
            }
            if (zone.reference) {
                result.zone = *zone.reference;
            } else if (!scene_dependency(memory, candidates, 51, zone.header, result.zone, failure)) {
                return false;
            }
            if (!result.valid()) {
                failure = {"unsupported_layout", "FF24 baked lighting pages do not match the verified paired layout"};
                return false;
            }
            if (std::ranges::find(scene.dependencies, result.zone) == scene.dependencies.end()) {
                scene.dependencies.push_back(result.zone);
            }
            scene.scene.baked_lighting.push_back(std::move(result));
            return true;
        }

        /** @brief 按原始放置的分区和区内采样选择准备所需的体纹理。 */
        bool read_world_baked_lighting(const LoadedSource &root,
            std::size_t world_header,
            const asset::AssetRef &world,
            const catalog::IReferences &references,
            const auto &resolve_zone,
            asset::SourceScene &scene,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto &memory = root.records;
            const auto &world_layout = memory.configuration_record("GraphicsMap");
            const auto &zone_slots = *world_layout.child("zones");
            const auto &placements_field = *world_layout.child("placements");
            const auto &selection = *placements_field.element->child("array_98");
            const auto &selection_layout = *selection.element;
            const auto models_header = world_header + placements_field.offset;
            native::ByteSpan models, zones;
            std::uint32_t instances, zone_count;
            std::size_t selectors;
            if (!memory.bytes(world_header + world_layout.layout.at("zone_count"), 4, zones, failure) ||
                !u32(zones, 0, zone_count, failure) ||
                !memory.bytes(models_header, placements_field.element->layout.size, models, failure) ||
                !u32(models, selection.count_offset, instances, failure) ||
                !array(memory, models_header + selection.offset, instances, selection.stride, selectors, failure)) {
                return false;
            }
            if (zone_count > *zone_slots.fixed_count) {
                failure = {"invalid_content", "FF24 baked lighting zone count exceeds the World array"};
                return false;
            }
            std::map<std::uint32_t, std::vector<asset::SceneBakedPlacement>> by_partition;
            if (zone_count) {
                by_partition.try_emplace(0);
            }
            for (std::size_t index = 0; index < scene.scene.model_instances.size(); ++index) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto &payload = scene.scene.model_instances[index].payload;
                if (payload.provider_id != "native" || payload.format != "ff24.placement" ||
                    (payload.version != 1 && payload.version != 2)) {
                    continue;
                }
                PlacementSnapshot placement;
                WorldPlacementLayout placement_layout;
                if (!read_world_placement(payload, placement, placement_layout)) {
                    failure = {"invalid_content", "FF24 baked lighting could not read the source placement identity"};
                    return false;
                }
                if (placement.instance_index >= instances) {
                    failure = {"invalid_content", "FF24 baked lighting placement exceeds the source table"};
                    return false;
                }
                native::ByteSpan selector;
                std::uint32_t low, high;
                if (!memory.bytes(selectors + std::size_t(placement.instance_index) * selection.stride,
                        selection.stride,
                        selector,
                        failure) ||
                    !u32(selector, selection_layout.layout.at("sample_index"), low, failure) ||
                    !u32(selector, selection_layout.layout.at("partition_word"), high, failure)) {
                    return false;
                }
                // 原 024 VS %179/%182/%183：第一个词是区内采样索引，第二词的高 16 位选择 t67 分区。
                const auto partition = high >> selection_layout.constants.at("partition_shift");
                if (low && partition < zone_count) {
                    by_partition[partition].push_back({static_cast<std::uint32_t>(index), low});
                }
            }
            ReferenceCandidates candidates(root, world, references, stop);
            for (const auto &[partition, placements] : by_partition) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                ResolvedRecord zone;
                diagnostics::Failure zone_failure;
                if (!resolve_zone(world_header + zone_slots.offset + zone_slots.element->child("asset")->offset +
                            std::size_t(partition) * zone_slots.stride,
                        zone,
                        zone_failure) ||
                    !read_partition_baked_lighting(
                        zone, partition, placements, candidates, scene, zone_failure, stop)) {
                    if (!asset::isolatable_content_error(zone_failure.code) &&
                        !zone_failure.code.starts_with("dependency_index_")) {
                        failure = std::move(zone_failure);
                        return false;
                    }
                    scene.scene.diagnostics.push_back({zone_failure.code,
                        localization::Text(std::format("FF24 baked lighting partition {}: ", partition)) +
                            zone_failure.message});
                }
            }
            return true;
        }
        /** @brief 对同一分区层解码 FF24 的权重、HDR 和方向图；空层保持缺省。 */
        bool read_surface_lightmap_atlas(const Memory &memory,
            std::size_t atlas,
            native::ByteSpan atlas_header,
            std::uint32_t layer,
            std::optional<asset::SceneSurfaceLightmap> &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto &atlas_layout = *memory.configuration_record("GraphicsZone").child("blob_table")->element;
            const auto &layer_field = *atlas_layout.child("layers");
            if (layer >= *layer_field.fixed_count) {
                return true;
            }
            const auto &layer_layout = *layer_field.element;
            const auto group = layer_field.offset + std::size_t(layer) * layer_field.stride;
            const auto format_at = [&](std::string_view name) {
                const auto &slot = *layer_layout.child(name);
                return std::uint32_t(atlas_header[group + slot.offset + slot.element->layout.at("format")]);
            };
            const auto weight_format = format_at("weight");
            const auto lighting_format = format_at("lighting");
            const auto direction_format = format_at("direction");
            if (!weight_format && !lighting_format && !direction_format) {
                return true;
            }
            asset::SceneSurfaceLightmap result;
            result.layer = layer;
            // 原图集加载器逐个读取图像描述。保留压缩与线性的原始通道组合。
            const bool compressed = weight_format == 42 && direction_format == 43;
            const bool linear = weight_format == 1 && direction_format == 4;
            const bool bc6h_lighting = compressed && lighting_format == 45;
            if ((!compressed && !linear) || (lighting_format != 35 && !bc6h_lighting)) {
                failure = {"unsupported_layout",
                    std::format("FF24 lightmap layer {} native formats are [{}, {}, {}]",
                        layer,
                        weight_format,
                        lighting_format,
                        direction_format)};
                return false;
            }
            for (const auto &[name, native_format, dxgi_format, output] :
                {std::tuple{"weight", weight_format, compressed ? 80u : 61u, &result.weight},
                    std::tuple{"lighting", lighting_format, bc6h_lighting ? 95u : 26u, &result.lighting},
                    std::tuple{"direction", direction_format, compressed ? 83u : 49u, &result.direction}}) {
                const auto &slot = *layer_layout.child(name);
                const auto &texture_layout = *slot.element;
                const auto offset = group + slot.offset;
                const auto header = atlas_header.subspan(offset, texture_layout.layout.size);
                iw_fastfile::InlineTextureFields fields;
                if (!read_zone_texture_fields(header, texture_layout.layout, fields, failure)) {
                    return false;
                }
                if (fields.format != native_format || fields.flags != 0x803 || fields.depth != 1 ||
                    fields.layers != 1 || fields.mip_count != 1) {
                    failure = {"unsupported_layout", "FF24 surface lightmap differs from the verified layer format"};
                    return false;
                }
                std::size_t expected_size, address;
                native::ByteSpan pixels;
                if (!qcodex::image::encoded_size(fields.width, fields.height, dxgi_format, expected_size, failure)) {
                    return false;
                }
                if (fields.byte_count != expected_size) {
                    failure = {"invalid_content", "FF24 surface lightmap payload size differs from its image header"};
                    return false;
                }
                const auto &payload = *texture_layout.child("payload");
                if (!array(
                        memory, atlas + offset + payload.offset, fields.byte_count, payload.stride, address, failure) ||
                    !memory.bytes(address, fields.byte_count, pixels, failure) ||
                    !crypto::sha256(std::as_bytes(pixels), output->source_sha256, failure, stop)) {
                    return false;
                }
                output->internal_format = native_format;
                output->dxgi_format = dxgi_format;
                output->width = fields.width;
                output->height = fields.height;
                output->mip_count = 1;
                output->selected_mip = 0;
                output->mip_selectable = false;
                output->set_native_payload({pixels.begin(), pixels.end()});
            }
            output = std::move(result);
            return true;
        }

        /** @brief 根据原 World UGB 选择分区和图集层，复用几何绑定的原生资源作用域。 */
        bool read_world_surface_lightmaps(const LoadedSource &root,
            std::size_t world_header,
            const asset::AssetRef &world,
            const catalog::IReferences &references,
            const auto &resolve_zone,
            asset::SourceScene &scene,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto &memory = root.records;
            const auto &world_layout = memory.configuration_record("GraphicsMap");
            const auto &zone_slots = *world_layout.child("zones");
            const auto &world_geometry = *world_layout.child("geometry");
            const auto &surface_table = *world_geometry.element->child("surfaces");
            const auto &draw_table = *world_geometry.element->child("draws");
            const auto &surface_layout = surface_table.element->layout;
            const auto &draw_layout = draw_table.element->layout;
            native::ByteSpan table, declaration;
            std::uint32_t surface_count, draw_count, zone_count;
            std::size_t surfaces, draws;
            if (!memory.bytes(
                    world_header + world_geometry.offset, world_geometry.element->layout.size, table, failure) ||
                !memory.bytes(world_header + world_layout.layout.at("zone_count"), 4, declaration, failure) ||
                !u32(table, surface_table.count_offset, surface_count, failure) ||
                !u32(table, draw_table.count_offset, draw_count, failure) ||
                !u32(declaration, 0, zone_count, failure) ||
                !array(memory,
                    world_header + world_geometry.offset + surface_table.offset,
                    surface_count,
                    surface_table.stride,
                    surfaces,
                    failure) ||
                !array(memory,
                    world_header + world_geometry.offset + draw_table.offset,
                    draw_count,
                    draw_table.stride,
                    draws,
                    failure)) {
                return false;
            }
            if (zone_count > *zone_slots.fixed_count) {
                failure = {"invalid_content", "FF24 lightmap zone count exceeds the World array"};
                return false;
            }

            struct Receiver {
                std::uint32_t mesh, layer, offset;
            };
            std::map<std::uint32_t, std::vector<Receiver>> by_partition;
            const auto &zone_layout = memory.configuration_record("GraphicsZone");
            const auto layer_count = *zone_layout.child("blob_table")->element->child("layers")->fixed_count;
            for (const auto &placement : scene.scene.instances) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto &mesh = scene.scene.meshes[placement.mesh_index];
                if (mesh.payload.format != "ff24.world_mesh") {
                    continue;
                }
                native::ByteSpan surface, draw;
                std::uint32_t draw_index, zone_index, layer, coordinate_offset;
                if (mesh.surface_index >= surface_count) {
                    failure = {"invalid_content", "FF24 lightmap receiver has an invalid world surface"};
                    return false;
                }
                if (!memory.bytes(surfaces + std::size_t(mesh.surface_index) * surface_table.stride,
                        surface_table.stride,
                        surface,
                        failure) ||
                    !u32(surface, surface_layout.at("draw_index"), draw_index, failure)) {
                    return false;
                }
                if (draw_index >= draw_count) {
                    failure = {"invalid_content", "FF24 lightmap receiver has an invalid draw descriptor"};
                    return false;
                }
                if (!memory.bytes(
                        draws + std::size_t(draw_index) * draw_table.stride, draw_table.stride, draw, failure) ||
                    !u32(draw, draw_layout.at("zone"), zone_index, failure) ||
                    !u32(draw, draw_layout.at("lightmap_layer"), layer, failure) ||
                    !u32(draw, draw_layout.at("lightmap_offset"), coordinate_offset, failure)) {
                    return false;
                }
                if (zone_index >= zone_count) {
                    failure = {"invalid_content", "FF24 lightmap receiver has an invalid world zone"};
                    return false;
                }
                if (layer < layer_count && coordinate_offset != 0) {
                    by_partition[zone_index].push_back({placement.mesh_index, layer, coordinate_offset});
                }
            }
            ReferenceCandidates candidates(root, world, references, stop);
            for (const auto &[partition, receivers] : by_partition) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto read_partition = [&](diagnostics::Failure &zone_failure) -> bool {
                    ResolvedRecord zone;
                    if (!resolve_zone(world_header + zone_slots.offset + zone_slots.element->child("asset")->offset +
                                std::size_t(partition) * zone_slots.stride,
                            zone,
                            zone_failure)) {
                        return false;
                    }
                    const auto &owner = zone.source->records;
                    const auto &layout = owner.configuration_record("GraphicsZone");
                    const auto &atlas_field = *layout.child("blob_table");
                    const auto &geometry_field = *layout.child("geometry_arrays");
                    const auto &vertex_field = *geometry_field.element->child("array_10");
                    std::optional<std::size_t> atlas;
                    if (!owner.resolve(zone.header + atlas_field.offset, atlas_field.stride, atlas, zone_failure)) {
                        return false;
                    }
                    if (!atlas) {
                        return true;
                    }
                    native::ByteSpan atlas_header, geometry;
                    std::uint32_t vertex_bytes;
                    std::size_t vertices;
                    if (!owner.bytes(*atlas, atlas_field.stride, atlas_header, zone_failure) ||
                        !owner.bytes(zone.header + geometry_field.offset,
                            geometry_field.element->layout.size,
                            geometry,
                            zone_failure) ||
                        !u32(geometry, vertex_field.count_offset, vertex_bytes, zone_failure) ||
                        !array(owner,
                            zone.header + geometry_field.offset + vertex_field.offset,
                            vertex_bytes,
                            vertex_field.stride,
                            vertices,
                            zone_failure) ||
                        !owner.bytes(vertices, vertex_bytes, geometry, zone_failure)) {
                        return false;
                    }
                    std::map<std::uint32_t, std::optional<asset::SceneSurfaceLightmap>> loaded;
                    for (const auto &receiver : receivers) {
                        if (stop.stop_requested()) {
                            zone_failure = diagnostics::cancellation_failure();
                            return false;
                        }
                        auto [entry, added] = loaded.try_emplace(receiver.layer);
                        auto &lightmap = entry->second;
                        if (added &&
                            !read_surface_lightmap_atlas(
                                owner, *atlas, atlas_header, receiver.layer, lightmap, zone_failure, stop)) {
                            return false;
                        }
                        if (!lightmap) {
                            continue;
                        }
                        const auto &mesh = scene.scene.meshes[receiver.mesh];
                        native::ByteSpan coordinates;
                        if (!model_geometry::range(
                                geometry, receiver.offset, mesh.positions.size() * 8, coordinates, zone_failure)) {
                            return false;
                        }
                        asset::SceneSurfaceLightmap::Receiver result;
                        result.mesh = receiver.mesh;
                        result.coordinates.resize(mesh.positions.size());
                        for (std::size_t n = 0; n < result.coordinates.size(); ++n) {
                            auto &uv = result.coordinates[n];
                            if (!f32(coordinates, n * 8, uv[0], zone_failure) ||
                                !f32(coordinates, n * 8 + 4, uv[1], zone_failure)) {
                                return false;
                            }
                        }
                        lightmap->receivers.push_back(std::move(result));
                    }
                    if (std::ranges::none_of(loaded, [](const auto &entry) {
                        return entry.second.has_value();
                    })) {
                        return true;
                    }
                    asset::AssetRef zone_ref;
                    if (zone.reference) {
                        zone_ref = *zone.reference;
                    } else if (!scene_dependency(owner, candidates, 51, zone.header, zone_ref, zone_failure)) {
                        return false;
                    }
                    for (auto &[layer, lightmap] : loaded) {
                        if (lightmap) {
                            lightmap->partition = partition;
                            lightmap->zone = zone_ref;
                            if (!lightmap->valid(scene.scene.meshes)) {
                                zone_failure = {
                                    "invalid_content", "FF24 surface lightmap atlas or receiver is invalid"};
                                return false;
                            }
                        }
                    }
                    if (std::ranges::find(scene.dependencies, zone_ref) == scene.dependencies.end()) {
                        scene.dependencies.push_back(zone_ref);
                    }
                    for (auto &[layer, lightmap] : loaded) {
                        if (lightmap) {
                            scene.scene.surface_lightmaps.push_back(std::move(*lightmap));
                        }
                    }
                    return true;
                };
                diagnostics::Failure zone_failure;
                if (!read_partition(zone_failure)) {
                    if (!asset::isolatable_content_error(zone_failure.code) &&
                        !zone_failure.code.starts_with("dependency_index_")) {
                        failure = std::move(zone_failure);
                        return false;
                    }
                    scene.scene.diagnostics.push_back({zone_failure.code,
                        localization::Text(std::format("FF24 surface lightmap partition {}: ", partition)) +
                            zone_failure.message});
                }
            }
            return true;
        }

        /** @brief 还原 World 48 B 静态贴花的三条投影行和普通颜色分支遮罩取样。 */
        bool world_decal_projection(const iw_fastfile::RecordLayout &layout,
            ByteSpan row,
            std::uint32_t index,
            asset::SceneDecalProjection &result,
            diagnostics::Failure &failure) {
            std::uint32_t packed_rotation, packed_extent, packed_mask, flags, distance;
            std::array<std::uint16_t, 6> uv_codes{};
            const auto center = layout.at("center");
            if (!f32(row, center, result.center[0], failure) ||
                !f32(row, center + sizeof(float), result.center[1], failure) ||
                !f32(row, center + 2 * sizeof(float), result.center[2], failure) ||
                !u32(row, layout.at("rotation"), packed_rotation, failure) ||
                !u32(row, layout.at("extent"), packed_extent, failure) ||
                !u32(row, layout.at("mask"), packed_mask, failure) || !u32(row, layout.at("flags"), flags, failure) ||
                !u32(row, layout.at("distance"), distance, failure)) {
                return false;
            }
            for (std::size_t lane = 0; lane < uv_codes.size(); ++lane) {
                if (!u16(row, layout.at("uv") + lane * sizeof(std::uint16_t), uv_codes[lane], failure)) {
                    return false;
                }
            }
            // cs_decal_volume_generate_draw_data_world 的三条原始刻度分量为 10/10/9 bit。
            const auto missing = packed_rotation >> 30;
            constexpr std::array shifts{0u, 10u, 20u};
            constexpr std::array bits{1023u, 1023u, 511u};
            constexpr std::array scales{0x1.6a648p-10f, 0x1.6a648p-10f, 0x1.6abf46p-9f};
            std::array<float, 4> orientation{};
            float squared = 0;
            unsigned packed_lane = 0;
            for (unsigned lane = 0; lane < orientation.size(); ++lane) {
                if (lane == missing) {
                    continue;
                }
                const auto code = (packed_rotation >> shifts[packed_lane]) & bits[packed_lane];
                orientation[lane] = static_cast<float>(code) * scales[packed_lane] - 0x1.6a09e6p-1f;
                squared += orientation[lane] * orientation[lane];
                ++packed_lane;
            }
            orientation[missing] = std::sqrt(1.0f - std::min(1.0f, squared));
            const auto [x, y, z, w] = orientation;
            const auto sign = ((flags >> 9) & 1) == ((flags >> 10) & 1) ? -1.0f : 1.0f;
            const asset::Vec3 depth{
                sign * (1 - 2 * y * y - 2 * z * z), sign * 2 * (w * z + x * y), sign * 2 * (x * z - w * y)};
            const asset::Vec3 axis_u{2 * (x * y - w * z), 1 - 2 * x * x - 2 * z * z, 2 * (y * z + x * w)};
            const asset::Vec3 axis_v{2 * (x * z + w * y), 2 * (y * z - x * w), 1 - 2 * x * x - 2 * y * y};
            const asset::Vec3 extent{half_float(static_cast<std::uint16_t>((packed_extent << 4) & 32752)),
                half_float(static_cast<std::uint16_t>((packed_extent >> 7) & 32752)),
                half_float(static_cast<std::uint16_t>((packed_extent >> 22) << 5))};
            if (!std::ranges::all_of(extent, [](float value) {
                return std::isfinite(value) && value > 0;
            })) {
                failure = {"invalid_content", "FF24 static decal has an invalid projected extent"};
                return false;
            }
            const auto transform = [&](asset::Vec3 axis, float scale, float shift) {
                const auto a = axis[0] * scale, b = axis[1] * scale, c = axis[2] * scale;
                return std::array{
                    a, b, c, shift - (a * result.center[0] + b * result.center[1] + c * result.center[2])};
            };
            result.record_index = index;
            result.projection_rows = {transform(axis_u, 0.5f / extent[1], 0.5f),
                transform(axis_v, 0.5f / extent[2], 0.5f),
                transform(depth, 1.0f / extent[0], 0.0f)};
            result.facing = depth;
            result.surface_uv = {{{half_float(uv_codes[0]), half_float(uv_codes[1]), half_float(uv_codes[4])},
                {half_float(uv_codes[2]), half_float(uv_codes[3]), half_float(uv_codes[5])}}};
            // FF24 PS 024 直接将两条投影行的结果送到 DrawData +76 的独立遮罩。
            result.mask_uv = {{{1, 0, 0}, {0, 1, 0}}};
            const auto fade = [](std::uint32_t code) {
                return code ? -255.0f / static_cast<float>(code) : -1.0e5f;
            };
            result.edge_fade = {fade((flags >> 16) & 255), fade(flags >> 24), fade(distance >> 24)};
            const auto lower = static_cast<float>(packed_mask & 255) / 255.0f;
            const auto upper = static_cast<float>((packed_mask >> 8) & 255) / 255.0f;
            const auto gain = half_float(static_cast<std::uint16_t>(packed_mask >> 16));
            result.mask_range = lower < upper && gain > 0 ? asset::Vec3{lower, upper, gain} : asset::Vec3{0, 1, 1};
            result.plane_radius = (std::max)(extent[1], extent[2]);
            result.distance_scale = half_float(static_cast<std::uint16_t>(distance));
            result.distance_class = static_cast<std::uint8_t>((distance >> 16) & 3);
            return true;
        }

        /** @brief 读取 World 分区的普通静态贴花、原生遮罩选择及颜色和表面输入。 */
        bool read_world_partition_decals(const source::SourceContext &installation,
            const compression::Oodle &decoder,
            const LoadedSource &root,
            std::size_t world_header,
            const asset::AssetRef &world,
            const ResolvedRecord &zone,
            std::uint32_t partition,
            const catalog::IReferences &references,
            const native::CdnStore &cdn,
            asset::SourceScene &scene,
            ContentLease &lease,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto &memory = root.records;
            const auto &owner = zone.source->records;
            const auto &decal_field = *owner.configuration_record("GraphicsZone").child("array_90");
            const auto &row_field = *decal_field.element->child("array_38");
            const auto &row_layout = row_field.element->layout;
            std::optional<std::size_t> decals;
            if (!owner.resolve(zone.header + decal_field.offset, decal_field.stride, decals, failure)) {
                return false;
            }
            if (!decals) {
                return true;
            }
            const auto &world_layout = memory.configuration_record("GraphicsMap");
            const auto &input = *world_layout.child("decal_inputs");
            const auto &material_slots = *input.element->child("materials");
            const auto &material_layout = memory.material_layout();
            const auto &decal_layout = memory.configuration_record("DecalVolumeMaterial");
            const auto &mask_layout = memory.configuration_record("DecalVolumeMask");
            const auto decal_metadata = memory.image_layout().root.at("decal_channel_metadata");
            const auto color_mask = decal_layout.constants.at("color_mask");
            const auto surface_mask = decal_layout.constants.at("surface_mask");
            const auto &mask_slots = *input.element->child("masks");
            ByteSpan tables, header;
            std::uint32_t material_count, mask_count, count;
            if (!memory.bytes(world_header + input.offset, input.element->layout.size, tables, failure) ||
                !owner.bytes(*decals, decal_field.stride, header, failure) ||
                !u32(header, row_field.count_offset, count, failure) ||
                !u32(tables, material_slots.count_offset, material_count, failure) ||
                !u32(tables, mask_slots.count_offset, mask_count, failure)) {
                return false;
            }
            if (!count || !material_count) {
                return true;
            }
            std::size_t rows, materials, masks = 0;
            if (!array(owner, *decals + row_field.offset, count, row_field.stride, rows, failure) ||
                !array(memory,
                    world_header + input.offset + material_slots.offset,
                    material_count,
                    material_slots.stride,
                    materials,
                    failure) ||
                (mask_count &&
                    !array(memory,
                        world_header + input.offset + mask_slots.offset,
                        mask_count,
                        mask_slots.stride,
                        masks,
                        failure))) {
                return false;
            }
            asset::SceneDecals result;
            result.source_count = count;
            result.partition = partition;
            ReferenceCandidates candidates(root, world, references, stop);
            if (zone.reference) {
                result.zone = *zone.reference;
            } else if (!scene_dependency(owner, candidates, 51, zone.header, result.zone, failure)) {
                return false;
            }
            struct ImageSet {
                std::optional<std::uint32_t> index;
                bool additive_normal = false;
            };
            struct TextureBinding {
                std::optional<std::size_t> index;
                std::uint32_t metadata = 0;
            };
            enum class TextureUse {
                color,
                coverage,
                surface
            };
            std::map<std::pair<std::uint32_t, std::uint32_t>, ImageSet> image_sets;
            std::map<std::size_t, TextureBinding> known_textures;
            auto texture_lease = std::make_shared<ContentLease>();
            asset::ImageReadOptions image_options;
            image_options.mip = 0;
            image_options.native_mips = false;
            const auto read_texture =
                [&](std::size_t address, TextureUse use, asset::AssetRef &out, std::uint32_t &metadata) {
                auto [entry, inserted] = known_textures.try_emplace(address);
                if (inserted) {
                    asset::AssetRef source_ref;
                    std::size_t bound_header;
                    if (!scene_dependency(memory, candidates, 21, address, source_ref, failure) ||
                        !root.header(source_ref, bound_header, failure)) {
                        return false;
                    }
                    if (bound_header != address) {
                        failure = {"source_changed", "FF24 decal image differs from the exact owned World reference"};
                        return false;
                    }
                    native::ImageInput snapshot;
                    asset::ImageData data;
                    if (!native::image_input(memory, bound_header, snapshot, failure) ||
                        !u32(snapshot.header, decal_metadata, entry->second.metadata, failure) ||
                        !read_image_data(
                            snapshot, installation, image_options, cdn, decoder, *texture_lease, data, failure, stop)) {
                        return false;
                    }
                    if (data.diagnostic) {
                        failure = {data.diagnostic->code, data.diagnostic->message};
                        return false;
                    }
                    if (data.dimension == asset::ImageDimension::d2 && data.depth == 1 && data.array_layers == 1 &&
                        data.selected_mip == 0 && !data.native_payload().empty()) {
                        entry->second.index = result.textures.size();
                        result.textures.push_back(
                            {std::move(source_ref), std::make_shared<const asset::ImageData>(std::move(data))});
                    }
                }
                if (!entry->second.index) {
                    return true;
                }
                const auto &texture = result.textures[*entry->second.index];
                const auto &image = *texture.image;
                const auto format = image.dxgi_format;
                bool supported = false;
                switch (use) {
                case TextureUse::color:
                    supported = image.srgb && (format == 29 || format == 72 || format == 78 || format == 99);
                    break;
                case TextureUse::coverage:
                    supported = !image.srgb && (format == 61 || format == 80);
                    break;
                case TextureUse::surface:
                    supported = !image.srgb && (format == 28 || format == 98);
                    break;
                }
                if (supported) {
                    out = texture.source;
                    metadata = entry->second.metadata;
                }
                return true;
            };
            const auto byte_unit = [](std::uint32_t word, unsigned shift) {
                return static_cast<float>((word >> shift) & 255) / 255.0f;
            };
            const auto source_failure_isolatable = [](const diagnostics::Failure &error) {
                return asset::isolatable_content_error(error.code) || error.code.starts_with("dependency_index_");
            };
            for (std::uint32_t index = 0; index < count; ++index) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                ByteSpan row;
                std::uint32_t assignment;
                if (!owner.bytes(rows + std::size_t(index) * row_field.stride, row_field.stride, row, failure) ||
                    !u32(row, row_layout.at("assignment"), assignment, failure)) {
                    return false;
                }
                const auto material_index = assignment & 4095, mask_index = (assignment >> 12) & 1023;
                const auto normal_mode = (assignment >> 22) & 3;
                constexpr auto use_coverage_as_mask = 1023u;
                if (material_index >= material_count ||
                    (mask_index != use_coverage_as_mask && mask_index >= mask_count)) {
                    continue;
                }
                auto [entry, inserted] = image_sets.try_emplace({material_index, mask_index});
                if (inserted) {
                    std::optional<std::size_t> wrapper, material, mask;
                    if (!memory.resolve_asset(materials + std::size_t(material_index) * material_slots.stride +
                                material_slots.element->child("asset")->offset,
                            11,
                            memory.root_layout(11).size,
                            wrapper,
                            failure) ||
                        (mask_index != use_coverage_as_mask &&
                            !memory.resolve_asset(masks + std::size_t(mask_index) * mask_slots.stride +
                                    mask_slots.element->child("asset")->offset,
                                132,
                                memory.root_layout(132).size,
                                mask,
                                failure))) {
                        return false;
                    }
                    if (!wrapper || (mask_index != use_coverage_as_mask && !mask)) {
                        continue;
                    }
                    ByteSpan definition;
                    std::uint32_t selector, material_flags, tint;
                    if (!memory.bytes(*wrapper, material_layout.root.size, definition, failure) ||
                        !u32(definition, material_layout.root.at("technique_selector"), selector, failure)) {
                        return false;
                    }
                    if (selector != material_layout.decal_selector) {
                        continue;
                    }
                    if (!memory.resolve_asset(*wrapper + material_layout.root.at("technique"),
                            131,
                            decal_layout.layout.size,
                            material,
                            failure)) {
                        return false;
                    }
                    if (!material) {
                        continue;
                    }
                    if (!memory.bytes(*material, decal_layout.layout.size, definition, failure) ||
                        !u32(definition, decal_layout.layout.at("flags"), material_flags, failure) ||
                        !u32(definition, decal_layout.layout.at("tint"), tint, failure)) {
                        return false;
                    }
                    // PS 024 的普通分支分别以 bit 2 和 bit 3 选择颜色反射率与合并表面。
                    if ((material_flags & (color_mask | surface_mask)) == 0 ||
                        (material_flags & ~decal_layout.constants.at("supported_flags"))) {
                        continue;
                    }
                    asset::SceneDecalImages input;
                    if (!scene_dependency(memory, candidates, 11, *wrapper, input.material_binding, failure) ||
                        !scene_dependency(memory, candidates, 131, *material, input.material, failure) ||
                        (mask && !scene_dependency(memory, candidates, 132, *mask, input.mask, failure))) {
                        if (!source_failure_isolatable(failure)) {
                            return false;
                        }
                        failure = {};
                        continue;
                    }
                    const auto valid_input =
                        [&](std::size_t slot, TextureUse use, asset::AssetRef &out, std::uint32_t &metadata) {
                        std::optional<std::size_t> address;
                        return memory.resolve_asset(slot, 21, memory.root_layout(21).size, address, failure) &&
                            (!address || read_texture(*address, use, out, metadata));
                    };
                    std::uint32_t unused_metadata = 0;
                    if (!valid_input(*material + decal_layout.child("coverage")->offset,
                            TextureUse::coverage,
                            input.coverage_image,
                            unused_metadata) ||
                        (mask &&
                            !valid_input(*mask + mask_layout.child("image")->offset,
                                TextureUse::coverage,
                                input.mask_image,
                                unused_metadata))) {
                        if (!source_failure_isolatable(failure)) {
                            return false;
                        }
                        failure = {};
                        continue;
                    }
                    if (!mask) {
                        // 原 DrawData 仍分别在投影 UV 与表面 UV 上采样两个槽。
                        input.mask_image = input.coverage_image;
                        input.mask_origin = asset::SceneDecalMaskOrigin::coverage;
                    }
                    if (input.coverage_image.asset_id.empty() || input.mask_image.asset_id.empty()) {
                        continue;
                    }
                    std::uint32_t color_metadata = 0, surface_metadata = 0;
                    if ((material_flags & color_mask) &&
                        !valid_input(*material + decal_layout.child("color")->offset,
                            TextureUse::color,
                            input.color_image,
                            color_metadata)) {
                        if (!source_failure_isolatable(failure)) {
                            return false;
                        }
                        failure = {};
                    }
                    if ((material_flags & surface_mask) &&
                        !valid_input(*material + decal_layout.child("surface")->offset,
                            TextureUse::surface,
                            input.surface_image,
                            surface_metadata)) {
                        if (!source_failure_isolatable(failure)) {
                            return false;
                        }
                        failure = {};
                    }
                    if (input.color_image.asset_id.empty() && input.surface_image.asset_id.empty()) {
                        continue;
                    }
                    // 原 GPU 材质写入器从两个图像头的 +0x1c 搬运通道系数。
                    input.modulation_color = {byte_unit(tint, 0), byte_unit(tint, 8), byte_unit(tint, 16)};
                    if (!input.color_image.asset_id.empty()) {
                        input.projected_reflectance_range =
                            asset::Vec2{byte_unit(color_metadata, 0), byte_unit(color_metadata, 8)};
                    }
                    if (!input.surface_image.asset_id.empty()) {
                        input.projected_gloss_range =
                            asset::Vec2{byte_unit(surface_metadata, 0), byte_unit(surface_metadata, 8)};
                        input.projected_normal_strength = byte_unit(surface_metadata, 16);
                    }
                    entry->second.index = static_cast<std::uint32_t>(result.images.size());
                    entry->second.additive_normal = (material_flags & 1) != 0;
                    result.images.push_back(std::move(input));
                }
                if (entry->second.index) {
                    asset::SceneDecalProjection projection;
                    if (!world_decal_projection(row_layout, row, index, projection, failure)) {
                        return false;
                    }
                    if (projection.distance_class < 3) {
                        projection.images = *entry->second.index;
                        if (normal_mode == 1 || (normal_mode != 0 && entry->second.additive_normal)) {
                            projection.normal_mode = asset::SceneDecalNormalMode::add_vector;
                        }
                        result.volumes.push_back(projection);
                    }
                }
            }
            if (result.volumes.empty()) {
                failure = {"unsupported_layout", "FF24 partition has no supported static decal projection"};
                return false;
            }
            if (!result.valid()) {
                failure = {"invalid_content", "FF24 static decal data does not satisfy the scene preview contract"};
                return false;
            }
            const auto retain = [&](const asset::AssetRef &ref) {
                if (!ref.asset_id.empty() && std::ranges::find(scene.dependencies, ref) == scene.dependencies.end()) {
                    scene.dependencies.push_back(ref);
                }
            };
            retain(result.zone);
            for (const auto &input : result.images) {
                retain(input.material_binding);
                retain(input.material);
                retain(input.mask);
            }
            std::erase_if(result.textures, [&](const asset::SceneDecalTexture &texture) {
                return std::ranges::none_of(result.images, [&](const asset::SceneDecalImages &input) {
                    return input.color_image == texture.source || input.coverage_image == texture.source ||
                        input.mask_image == texture.source || input.surface_image == texture.source;
                });
            });
            for (const auto &texture : result.textures) {
                retain(texture.source);
            }
            if (!stream_components(scene, *texture_lease, failure)) {
                return false;
            }
            if (texture_lease->streams || !texture_lease->caches.empty()) {
                lease.sources.push_back(std::move(texture_lease));
            }
            scene.scene.decals.push_back(std::move(result));
            return true;
        }

        /** @brief 按 World 的原生分区表准备现有颜色投影，保留各区独立的来源和诊断。 */
        bool read_world_decals(const source::SourceContext &installation,
            const compression::Oodle &decoder,
            const LoadedSource &root,
            std::size_t world_header,
            const asset::AssetRef &world,
            const auto &resolve_zone,
            const catalog::IReferences &references,
            const native::CdnStore &cdn,
            asset::SourceScene &scene,
            ContentLease &lease,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto &memory = root.records;
            const auto &world_layout = memory.configuration_record("GraphicsMap");
            const auto &zone_slots = *world_layout.child("zones");
            ByteSpan count_bytes;
            std::uint32_t partitions;
            if (!memory.bytes(world_header + world_layout.layout.at("zone_count"), 4, count_bytes, failure) ||
                !u32(count_bytes, 0, partitions, failure)) {
                return false;
            }
            if (partitions > *zone_slots.fixed_count) {
                failure = {"invalid_content", "FF24 decal partitions exceed the World table"};
                return false;
            }
            for (std::uint32_t partition = 0; partition < partitions; ++partition) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto slot = world_header + zone_slots.offset + zone_slots.element->child("asset")->offset +
                    std::size_t(partition) * zone_slots.stride;
                ByteSpan raw;
                std::uint64_t declaration;
                if (!memory.bytes(slot, 8, raw, failure) || !u64(raw, 0, declaration, failure)) {
                    return false;
                }
                if (!declaration) {
                    continue;
                }
                ResolvedRecord zone;
                diagnostics::Failure zone_failure;
                if (!resolve_zone(slot, zone, zone_failure) ||
                    !read_world_partition_decals(installation,
                        decoder,
                        root,
                        world_header,
                        world,
                        zone,
                        partition,
                        references,
                        cdn,
                        scene,
                        lease,
                        zone_failure,
                        stop)) {
                    if (!asset::isolatable_content_error(zone_failure.code) &&
                        zone_failure.code != "unsupported_image_format" &&
                        !zone_failure.code.starts_with("dependency_index_")) {
                        failure = std::move(zone_failure);
                        return false;
                    }
                    scene.scene.diagnostics.push_back({zone_failure.code,
                        localization::Text(std::format("FF24 static decal partition {}: ", partition)) +
                            zone_failure.message});
                }
            }
            return true;
        }

        // 036ca42b / 036c95db–962f 发布短曲线，036cd330 / 036cfbc4 / 036c96ae–96de 发布长曲线。
        constexpr float water_wave_short_end = 5800.0f;
        constexpr float water_wave_long_end = 65536.0f;

        struct NativeWaterOpticalInputs {
            asset::AssetRef collision;
            asset::SceneWaterOptics data;
            std::size_t entities = 0, tile_layers = 0, profile_rows = 0;
        };

        /** @brief 从同源碰撞图读取 MapEnts 的原始 36 B 瓦片选择与 948 B 光学记录。 */
        bool read_water_optical_inputs(const LoadedSource &root,
            const asset::AssetRef &world,
            std::uint64_t world_key,
            ReferenceCandidates &candidates,
            std::uint32_t tile_count,
            std::uint32_t texture_extent,
            std::optional<NativeWaterOpticalInputs> &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const catalog::CatalogEntry *collision = nullptr;
            if (!find_local_companion(candidates, world, world_key, 40, collision, failure)) {
                return false;
            }
            if (!collision) {
                return true;
            }
            const auto &memory = root.records;
            const auto &entity_map = *memory.configuration_record("CollisionMap").child("entity_map");
            const auto &entity_layout = *memory.root_layout(entity_map.kind).structured;
            const auto &profile_table = *entity_layout.child("optical_profile_rows");
            const auto &selection_table = *entity_layout.child("optical_tile_rows");
            const auto &profiles = *profile_table.element;
            const auto &row = profiles.layout;
            const auto &waves_field = *profiles.child("waves");
            const auto &wave_layout = waves_field.element->layout;
            const auto &layer_field = *profiles.child("surface_layers");
            const auto &layer_layout = layer_field.element->layout;
            std::size_t collision_header;
            std::optional<std::size_t> ents;
            if (!root.header(collision->ref, collision_header, failure) ||
                !memory.resolve_asset(
                    collision_header + entity_map.offset, entity_map.kind, entity_layout.layout.size, ents, failure)) {
                return false;
            }
            if (!ents) {
                return true;
            }
            ByteSpan header;
            std::uint32_t profile_count, selection_count;
            if (!memory.bytes(*ents, entity_layout.layout.size, header, failure) ||
                !u32(header, profile_table.count_offset, profile_count, failure) ||
                !u32(header, selection_table.count_offset, selection_count, failure)) {
                return false;
            }
            if (!profile_count || !selection_count) {
                return true;
            }
            if (selection_count != tile_count) {
                failure = {
                    "unsupported_layout", "FF24 MapEnts optical selections do not match the WaterSystem tile count"};
                return false;
            }
            NativeWaterOpticalInputs result;
            result.collision = collision->ref;
            result.entities = *ents;
            if (!scene_dependency(memory, candidates, entity_map.kind, *ents, result.data.source, failure) ||
                !array(memory,
                    *ents + profile_table.offset,
                    profile_count,
                    profile_table.stride,
                    result.profile_rows,
                    failure) ||
                !array(memory,
                    *ents + selection_table.offset,
                    selection_count,
                    selection_table.stride,
                    result.tile_layers,
                    failure)) {
                return false;
            }
            result.data.profiles.reserve(profile_count);
            for (std::size_t index = 0; index < profile_count; ++index) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                ByteSpan raw;
                asset::SceneWaterOpticalProfile profile;
                if (!memory.bytes(
                        result.profile_rows + index * profile_table.stride, profile_table.stride, raw, failure) ||
                    !f32(raw, row.at("phase"), profile.phase, failure)) {
                    return false;
                }
                // 原 PS8 %358–361、%1630–1631：对瓦片第三路采样的红通道直接应用剖面 +72/+76。
                asset::SceneWaterThinFilm film;
                film.tile_depth_affine = true;
                if (!f32(raw, row.at("thin_film"), film.scale_bias[0], failure) ||
                    !f32(raw, row.at("thin_film") + 4, film.scale_bias[1], failure)) {
                    return false;
                }
                if (film.valid()) {
                    profile.thin_film = std::move(film);
                }

                asset::SceneWaterSurfaceResponse surface_response;
                std::uint32_t surface_flags;
                if (!u32(raw, row.at("surface_flags"), surface_flags, failure) ||
                    !f32(raw, row.at("reflectance"), surface_response.reflectance, failure)) {
                    return false;
                }
                std::array<float, 4> base_surface_layers;
                std::array<asset::Vec2, 4> base_surface_alpha_scale_bias;
                // PS8 %365、%714–715 读取原层，%662–668、%833–840 按层响应纹理 alpha。
                for (std::size_t band = 0; band < base_surface_layers.size(); ++band) {
                    const auto offset = layer_field.offset + band * layer_field.stride;
                    auto &alpha = base_surface_alpha_scale_bias[band];
                    if (!f32(raw, offset + layer_layout.at("value"), base_surface_layers[band], failure) ||
                        !f32(raw, offset + layer_layout.at("alpha"), alpha[0], failure) ||
                        !f32(raw, offset + layer_layout.at("alpha") + 4, alpha[1], failure)) {
                        return false;
                    }
                }
                if (std::ranges::all_of(base_surface_layers, [](float layer) {
                        return std::isfinite(layer);
                    })) {
                    profile.base_surface_layers = base_surface_layers;
                    if (std::ranges::all_of(base_surface_alpha_scale_bias, [](const asset::Vec2 &alpha) {
                            return std::isfinite(alpha[0]) && std::isfinite(alpha[1]);
                        })) {
                        profile.base_surface_alpha_scale_bias = base_surface_alpha_scale_bias;
                    }
                }
                // 原 FF24 水面片段 t47 先读 +24 的 RGBA，再从 +44 读体光学输入。
                // +0 的 bit 5 选择混合原色贴图（原片段 %1573–%1618）。
                surface_response.textured = (surface_flags & profiles.constants.at("textured_mask")) != 0;
                for (std::size_t channel = 0; channel < 3; ++channel) {
                    if (!f32(raw, row.at("surface_color") + channel * 4, surface_response.color[channel], failure) ||
                        !f32(raw, row.at("scattering") + channel * 4, profile.scattering[channel], failure) ||
                        !f32(raw, row.at("absorption") + channel * 4, profile.absorption[channel], failure)) {
                        return false;
                    }
                }
                asset::SceneWaterSmoothness smoothness;
                // 原 PS %355–357、%369–374、%1596–1606 消费原基态及视深曲线。
                if (!f32(raw, row.at("smoothness"), smoothness.base, failure)) {
                    return false;
                }
                for (std::size_t index = 0; index < smoothness.distance_curve.size(); ++index) {
                    if (!f32(raw, row.at("smoothness_curve") + index * 4, smoothness.distance_curve[index], failure)) {
                        return false;
                    }
                }
                if (smoothness.valid()) {
                    surface_response.smoothness = smoothness;
                }
                // 原 FF24 PS8 从 +648 读取常量泡沫 RGBA，原色图分支在 +668 读取纵坐标。
                asset::SceneWaterFoamResponse foam;
                if (!f32(raw, row.at("foam_color"), foam.constant_color[0], failure) ||
                    !f32(raw, row.at("foam_color") + 4, foam.constant_color[1], failure) ||
                    !f32(raw, row.at("foam_color") + 8, foam.constant_color[2], failure) ||
                    !f32(raw, row.at("foam_reflectance"), foam.constant_reflectance, failure)) {
                    return false;
                }
                if (surface_response.textured) {
                    float texture_row;
                    if (!f32(raw, row.at("foam_texture_row"), texture_row, failure)) {
                        return false;
                    }
                    foam.texture_row = texture_row;
                }
                // 原 PS8 %1480 与 %1541–1544 从 bit 4 和 +840 读取投影调制分支。
                asset::SceneWaterProjectedFoam projected;
                if ((surface_flags & profiles.constants.at("projected_mask")) != 0) {
                    float world_frequency;
                    if (!f32(raw, row.at("projected_frequency"), world_frequency, failure)) {
                        return false;
                    }
                    projected.world_frequency = world_frequency;
                }
                if (projected.valid()) {
                    foam.projected = projected;
                }
                // cs_water_tile_process_verts 从 +624 读取仿射系数，bit 8 以反向遮罩调节累积。
                asset::SceneWaterVertexFoam vertex_foam;
                if (!f32(raw, row.at("wave_foam_response"), vertex_foam.wave_response_scale_bias[0], failure) ||
                    !f32(raw, row.at("wave_foam_response") + 4, vertex_foam.wave_response_scale_bias[1], failure)) {
                    return false;
                }
                asset::Vec2 crest_widths;
                float foam_smoothness;
                if (!f32(raw, row.at("crest_widths"), crest_widths[0], failure) ||
                    !f32(raw, row.at("crest_widths") + 4, crest_widths[1], failure) ||
                    !f32(raw, row.at("foam_smoothness"), foam_smoothness, failure)) {
                    return false;
                }
                vertex_foam.crest_phase_widths = crest_widths;
                vertex_foam.surface_smoothness = foam_smoothness;
                vertex_foam.multiply_inverse_mask = (surface_flags & profiles.constants.at("inverse_wave_mask")) != 0;
                if (vertex_foam.valid()) {
                    foam.vertex = vertex_foam;
                }
                // 原 PS8 %395–401、%1171–1183、%1192–1252 和 %1550–1567。
                asset::SceneWaterLocalFoam local;
                local.animation_enabled = (surface_flags & profiles.constants.at("animation_mask")) != 0;
                local.detail_coverage_enabled = (surface_flags & profiles.constants.at("detail_mask")) != 0;
                const auto read_pair = [&](std::size_t offset, asset::Vec2 &value) {
                    return f32(raw, offset, value[0], failure) && f32(raw, offset + 4, value[1], failure);
                };
                if (!read_pair(row.at("local_depth_coverage"), local.depth_coverage_scale_bias) ||
                    !read_pair(row.at("local_texture_coverage"), local.texture_coverage_scale_bias)) {
                    return false;
                }
                if ((surface_flags & profiles.constants.at("coverage_remap_mask")) != 0) {
                    float remap_width;
                    if (!f32(raw, row.at("coverage_remap_width"), remap_width, failure)) {
                        return false;
                    }
                    local.coverage_remap_width = remap_width;
                }
                if (*local.detail_coverage_enabled) {
                    // 原 PS8 %416、%419、%422 和 %473–474 读取细节幅度、边沿参数和两轴采样倍率。
                    asset::SceneWaterLocalFoamDetail detail;
                    if (!f32(raw, row.at("detail_coverage"), detail.coverage_scale, failure) ||
                        !read_pair(row.at("detail_edge"), detail.edge_width_power) ||
                        !read_pair(row.at("detail_uv_scale"), detail.uv_scale)) {
                        return false;
                    }
                    if (detail.valid()) {
                        local.detail = std::move(detail);
                    }
                }
                if (local.animation_enabled) {
                    asset::SceneWaterLocalFoamMotion motion;
                    if (!f32(raw, row.at("motion_coord_offset"), motion.coordinate_offset_scale, failure) ||
                        !f32(raw, row.at("motion_direction"), motion.direction_strength, failure) ||
                        !f32(raw, row.at("motion_mask_frequency_x"), motion.mask_direction_frequency[0], failure) ||
                        !f32(raw, row.at("motion_mask_frequency_y"), motion.mask_direction_frequency[1], failure) ||
                        !f32(raw, row.at("motion_phase_variation"), motion.phase_variation_frequency, failure) ||
                        !f32(raw, row.at("motion_tile_flow"), motion.tile_flow_mix, failure) ||
                        !f32(raw, row.at("motion_phase_speed"), motion.phase_speed, failure) ||
                        !f32(raw, row.at("motion_phase_period"), motion.phase_period, failure) ||
                        !f32(raw, row.at("motion_phase_frequency"), motion.phase_frequency, failure) ||
                        !read_pair(row.at("motion_mask_scale_bias"), motion.mask_scale_bias) ||
                        !read_pair(row.at("motion_drive_scale_bias"), motion.drive_scale_bias)) {
                        return false;
                    }
                    if (motion.valid()) {
                        local.motion = std::move(motion);
                    }
                }
                if (local.valid()) {
                    foam.local = std::move(local);
                }
                if (foam.valid()) {
                    surface_response.foam = std::move(foam);
                }
                if (surface_response.valid()) {
                    profile.surface_response = surface_response;
                }
                // 原 FF24 cs_water_tile_process_verts %703–%729 从 +88 读取 28 B 波分量。
                std::uint32_t wave_count;
                if (!u32(raw, row.at("wave_count"), wave_count, failure)) {
                    return false;
                }
                if (wave_count <= *waves_field.fixed_count) {
                    std::vector<asset::SceneWaterWave> waves;
                    waves.reserve(wave_count);
                    for (std::uint32_t wave_index = 0; wave_index < wave_count; ++wave_index) {
                        const auto start = waves_field.offset + wave_index * waves_field.stride;
                        asset::SceneWaterWave wave;
                        if (!f32(raw, start + wave_layout.at("wave_number"), wave.wave_number, failure) ||
                            !f32(raw, start + wave_layout.at("amplitude"), wave.amplitude, failure) ||
                            !f32(raw, start + wave_layout.at("angular_speed"), wave.angular_speed, failure) ||
                            !f32(raw,
                                start + wave_layout.at("horizontal_strength"),
                                wave.horizontal_strength,
                                failure) ||
                            !f32(raw, start + wave_layout.at("direction"), wave.direction[0], failure) ||
                            !f32(raw, start + wave_layout.at("direction") + 4, wave.direction[1], failure) ||
                            !f32(raw, start + wave_layout.at("phase"), wave.phase, failure)) {
                            return false;
                        }
                        waves.push_back(wave);
                    }
                    if (std::ranges::all_of(waves, &asset::SceneWaterWave::valid)) {
                        if (!waves.empty()) {
                            float vertical_depth_scale;
                            if (!f32(raw, row.at("vertical_depth_scale"), vertical_depth_scale, failure)) {
                                return false;
                            }
                            float amplitude = 0.0f;
                            for (const auto &wave : waves) {
                                amplitude += wave.amplitude;
                            }
                            // 036c986f 发布阈值。原顶点 %628–667 选择遮罩、垂直水深响应和曲线。
                            if (std::isfinite(amplitude)) {
                                const auto end = amplitude > 30.0f ? water_wave_long_end : water_wave_short_end;
                                const asset::SceneWaterWaveResponse response{{end * 0.9f, end},
                                    vertical_depth_scale,
                                    (surface_flags & profiles.constants.at("inverse_wave_mask")) != 0};
                                if (response.valid()) {
                                    profile.wave_response = response;
                                }
                            }
                        }
                        profile.waves = std::move(waves);
                    }
                }
                result.data.profiles.push_back(std::move(profile));
            }
            // Rundown 和 Hydro 的原 BC4 遮罩 mip 2 均重叠 8 texel，对应原尺寸每边 16 texel。
            const auto offset = 16.0f / float(texture_extent);
            const auto texel = 1.0f / float(texture_extent - 32);
            result.data.mask_uv = {1.0f - 2.0f * offset, (0.5f - offset) * texel + offset};
            output = std::move(result);
            return true;
        }

        /** @brief 读取 World 声明水体的原始覆盖、高度及光学图像绑定。 */
        /// @brief 解析同来源碰撞环境与时间序列，冻结主图集及区域图集的依赖。
        bool read_world_sky(const std::shared_ptr<cache::ICache> &cpu_cache,
            const source::SourceContext &installation,
            const std::shared_ptr<const LoadedSource> &root,
            const asset::AssetRef &world,
            std::uint64_t world_key,
            const catalog::IReferences &references,
            const native::CdnStore &cdn,
            MaterialReader &materials,
            asset::ImageReadOptions image_options,
            asset::SourceScene &scene,
            ContentLease &lease,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto &memory = root->records;
            ReferenceCandidates candidates(*root, world, references, stop);
            const catalog::CatalogEntry *collision = nullptr;
            if (!find_local_companion(candidates, world, world_key, 40, collision, failure)) {
                return false;
            }
            if (!collision) {
                return true;
            }
            const auto &collision_layout = memory.configuration_record("CollisionMap");
            const auto &object_table = *collision_layout.child("collision_objects");
            const auto &objects_layout = *object_table.element;
            const auto &groups_field = *objects_layout.child("aux");
            const auto &plane_field = *groups_field.element->child("data");
            const auto &sky_slot = *objects_layout.child("time_lapse_sky");
            const auto &material_slot = *objects_layout.child("material");
            const auto &sky_layout = memory.configuration_record("TimeLapseSky");
            const auto &color_table = *sky_layout.child("image_table_0");
            const auto &motion_table = *sky_layout.child("image_table_1");
            const auto &parameter_table = *sky_layout.child("sample_records");
            const auto &color_slot = *color_table.element->child("image");
            const auto &motion_slot = *motion_table.element->child("image");
            const auto &wrapper_layout = memory.material_layout();
            std::size_t header;
            native::ByteSpan root_bytes;
            if (!root->header(collision->ref, header, failure) ||
                !memory.bytes(header, collision_layout.layout.size, root_bytes, failure)) {
                return false;
            }
            const auto count = std::size_t(root_bytes[object_table.count_offset]);
            std::size_t objects;
            if (!array(memory, header + object_table.offset, count, object_table.stride, objects, failure)) {
                return false;
            }
            const auto read_atlas_binding = [&](std::size_t material,
                                                std::optional<std::size_t> sky,
                                                asset::SceneSky &output,
                                                diagnostics::Failure &atlas_failure) {
                auto atlas_options = image_options;
                asset::SceneSky result;
                result.map_metadata = collision->ref;
                MaterialReader::SkyInputs program;
                if (!scene_dependency(memory, candidates, 11, material, result.material, atlas_failure) ||
                    !materials.sky_inputs(root, material, sky.has_value(), program, atlas_failure)) {
                    return false;
                }
                result.radiance_scale = program.radiance;
                result.projection = program.projection;
                std::uint32_t sample_count = 1;
                std::size_t color_frames;
                if (sky) {
                    native::ByteSpan sequence;
                    if (!scene_dependency(memory, candidates, sky_slot.kind, *sky, result.timeline, atlas_failure) ||
                        !memory.bytes(*sky, sky_layout.layout.size, sequence, atlas_failure) ||
                        !u32(sequence, color_table.count_offset, sample_count, atlas_failure)) {
                        return false;
                    }
                    if (!sample_count) {
                        atlas_failure = {"invalid_content", "FF24 sky sequence has no color images"};
                        return false;
                    }
                    if (!array(memory,
                            *sky + color_table.offset,
                            sample_count,
                            color_table.stride,
                            color_frames,
                            atlas_failure)) {
                        return false;
                    }
                } else {
                    const auto slot = std::size_t(*program.image_slot);
                    std::size_t image_table;
                    if (!array(memory,
                            material + wrapper_layout.root.at("images"),
                            slot + 1,
                            wrapper_layout.image.size,
                            image_table,
                            atlas_failure)) {
                        return false;
                    }
                    color_frames = image_table + slot * wrapper_layout.image.size + wrapper_layout.image.at("asset");
                }
                atlas_options.metadata_only = false;
                atlas_options.rgba = false;
                atlas_options.native_mips = false;
                atlas_options.mip.reset();
                const auto read_atlas = [&](std::size_t slot,
                                            const asset::ImageReadOptions &selection,
                                            std::uint32_t format,
                                            asset::AssetRef &ref,
                                            asset::SourceImage &output,
                                            diagnostics::Failure &image_failure) -> bool {
                    std::optional<std::size_t> header;
                    if (!memory.resolve_asset(slot, 21, memory.root_layout(21).size, header, image_failure)) {
                        return false;
                    }
                    if (!header) {
                        image_failure = {"missing_dependency", "FF24 sky sample has an unbound image"};
                        return false;
                    }
                    if (!scene_dependency(memory, candidates, 21, *header, ref, image_failure) ||
                        !image(
                            cpu_cache, installation, ref, selection, cdn, output, image_failure, stop, &references)) {
                        return false;
                    }
                    const auto &data = output.image;
                    if (data.diagnostic) {
                        image_failure = {data.diagnostic->code, data.diagnostic->message};
                        return false;
                    }
                    const bool packed = program.projection == asset::SceneSkyProjection::packed_hemispheres;
                    const bool dimensions_match =
                        packed ? data.width % 2 == 0 && data.width / 2 == data.height : data.width == data.height;
                    if (data.dxgi_format != format || data.dimension != asset::ImageDimension::d2 || data.srgb ||
                        !dimensions_match || data.native_payload().empty()) {
                        image_failure = {
                            "unsupported_layout", "FF24 sky shader input differs from the verified atlas layout"};
                        return false;
                    }
                    return true;
                };
                asset::SourceImage color;
                if (!read_atlas(color_frames + (sky ? color_slot.offset : 0),
                        atlas_options,
                        95,
                        result.image_ref,
                        color,
                        atlas_failure)) {
                    return false;
                }
                const auto append_input = [&](const asset::SourceReceipt &input) -> bool {
                    if (!source_components(scene, input, atlas_failure)) {
                        return false;
                    }
                    lease.sources.push_back(input.lease);
                    scene.dependencies.insert(
                        scene.dependencies.end(), input.dependencies.begin(), input.dependencies.end());
                    return true;
                };
                if (!append_input(color)) {
                    return false;
                }
                for (const auto *ref : {&result.map_metadata, &result.material, &result.image_ref}) {
                    scene.dependencies.push_back(*ref);
                }
                if (sky) {
                    scene.dependencies.push_back(result.timeline);
                }
                result.image = std::move(color.image);

                if (sample_count > 1) {
                    std::vector<asset::SceneSkyInterval> intervals;
                    std::vector<asset::SourceReceipt> inputs;
                    diagnostics::Failure sequence_failure;
                    const auto read_sequence = [&]() -> bool {
                        std::size_t motion_frames, parameter_rows;
                        native::ByteSpan parameters;
                        if (!array(memory,
                                *sky + motion_table.offset,
                                sample_count,
                                motion_table.stride,
                                motion_frames,
                                sequence_failure) ||
                            !array(memory,
                                *sky + parameter_table.offset,
                                sample_count,
                                parameter_table.stride,
                                parameter_rows,
                                sequence_failure) ||
                            !memory.bytes(parameter_rows,
                                std::size_t(sample_count) * parameter_table.stride,
                                parameters,
                                sequence_failure)) {
                            return false;
                        }
                        auto color_options = atlas_options;
                        color_options.mip = result.image.selected_mip;
                        auto motion_options = atlas_options;
                        motion_options.mip.reset();
                        intervals.reserve(sample_count - 1);
                        inputs.reserve((std::size_t(sample_count) - 1) * 2);
                        for (std::size_t n = 0; n + 1 < sample_count; ++n) {
                            if (stop.stop_requested()) {
                                sequence_failure = diagnostics::cancellation_failure();
                                return false;
                            }
                            asset::SceneSkyInterval interval;
                            asset::SourceImage next, motion;
                            if (!read_atlas(color_frames + (n + 1) * color_table.stride + color_slot.offset,
                                    color_options,
                                    95,
                                    interval.next_ref,
                                    next,
                                    sequence_failure) ||
                                !read_atlas(motion_frames + n * motion_table.stride + motion_slot.offset,
                                    motion_options,
                                    83,
                                    interval.motion_ref,
                                    motion,
                                    sequence_failure)) {
                                return false;
                            }
                            if (next.image.width != result.image.width || next.image.height != result.image.height ||
                                next.image.selected_mip != result.image.selected_mip ||
                                (!intervals.empty() &&
                                    (motion.image.width != intervals.front().motion.width ||
                                        motion.image.height != intervals.front().motion.height ||
                                        motion.image.selected_mip != intervals.front().motion.selected_mip))) {
                                sequence_failure = {"unsupported_layout", "FF24 sky sequence image sizes differ"};
                                return false;
                            }
                            for (std::size_t lane = 0; lane < interval.displacement.size(); ++lane) {
                                std::uint32_t bits;
                                if (!u32(parameters,
                                        n * parameter_table.stride +
                                            parameter_table.element->layout.at("displacement") + lane * 4,
                                        bits,
                                        sequence_failure)) {
                                    return false;
                                }
                                interval.displacement[lane] = std::bit_cast<float>(bits);
                                if (!std::isfinite(interval.displacement[lane])) {
                                    sequence_failure = {
                                        "invalid_content", "FF24 sky contains a nonfinite flow coefficient"};
                                    return false;
                                }
                            }
                            interval.next_color = std::move(next.image);
                            interval.motion = std::move(motion.image);
                            inputs.push_back(std::move(next));
                            inputs.push_back(std::move(motion));
                            intervals.push_back(std::move(interval));
                        }
                        return true;
                    };
                    if (read_sequence()) {
                        for (const auto &input : inputs) {
                            if (!append_input(input)) {
                                return false;
                            }
                        }
                        for (const auto &interval : intervals) {
                            scene.dependencies.push_back(interval.next_ref);
                            scene.dependencies.push_back(interval.motion_ref);
                        }
                        result.intervals = std::move(intervals);
                    } else if (asset::isolatable_content_error(sequence_failure.code)) {
                        scene.scene.diagnostics.push_back({sequence_failure.code,
                            localization::Text("FF24 sky sequence: ") + sequence_failure.message});
                    } else {
                        atlas_failure = std::move(sequence_failure);
                        return false;
                    }
                }
                output = std::move(result);
                return true;
            };
            const auto read_groups = [&](std::size_t row,
                                         std::uint16_t count,
                                         asset::SceneSkyRegion &region,
                                         diagnostics::Failure &group_failure) {
                std::size_t groups;
                if (!array(memory, row + groups_field.offset, count, groups_field.stride, groups, group_failure)) {
                    return false;
                }
                for (std::size_t i = 0; i < count; ++i) {
                    if (stop.stop_requested()) {
                        group_failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    const auto group = groups + groups_field.stride * i;
                    ByteSpan fields;
                    std::uint32_t plane_count;
                    if (!memory.bytes(
                            group + plane_field.count_offset, plane_field.count_width, fields, group_failure) ||
                        !u32(fields, 0, plane_count, group_failure)) {
                        return false;
                    }
                    auto &planes = region.groups.emplace_back();
                    if (!plane_count) {
                        continue;
                    }
                    std::size_t table;
                    ByteSpan coefficients;
                    if (!array(memory,
                            group + plane_field.offset,
                            plane_count,
                            plane_field.stride,
                            table,
                            group_failure) ||
                        !memory.bytes(
                            table, std::size_t(plane_count) * plane_field.stride, coefficients, group_failure)) {
                        return false;
                    }
                    planes.reserve(plane_count);
                    for (std::size_t n = 0; n < plane_count; ++n) {
                        std::array<float, 4> plane;
                        for (std::size_t axis = 0; axis < plane.size(); ++axis) {
                            if (!f32(coefficients,
                                    n * plane_field.stride + plane_field.element->layout.at("coefficients") + axis * 4,
                                    plane[axis],
                                    group_failure)) {
                                return false;
                            }
                        }
                        if (!std::ranges::all_of(plane, [](float value) {
                            return std::isfinite(value);
                        })) {
                            group_failure = {"invalid_content", "FF24 sky region has nonfinite plane coefficients"};
                            return false;
                        }
                        planes.push_back(plane);
                    }
                }
                return true;
            };
            const auto unavailable = [](const diagnostics::Failure &value) {
                return asset::isolatable_content_error(value.code) || value.code == "ambiguous_dependency" ||
                    value.code == "unsupported_image_format" || value.code.starts_with("dependency_index_");
            };
            std::vector<asset::SceneSkyRegion> regions;
            std::map<std::pair<std::size_t, std::optional<std::size_t>>, std::optional<std::uint32_t>> prepared;
            for (std::uint32_t index = 0; index < count; ++index) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto row = objects + std::size_t(index) * object_table.stride;
                ByteSpan fields;
                std::uint16_t group_count;
                if (!memory.bytes(row + groups_field.count_offset, groups_field.count_width, fields, failure) ||
                    !u16(fields, 0, group_count, failure)) {
                    return false;
                }
                asset::SceneSkyRegion region;
                region.row = index;
                if (index) {
                    if (!group_count) {
                        continue;
                    }
                    diagnostics::Failure group_failure;
                    if (!read_groups(row, group_count, region, group_failure)) {
                        if (!unavailable(group_failure)) {
                            failure = std::move(group_failure);
                            return false;
                        }
                        scene.scene.diagnostics.push_back({group_failure.code,
                            localization::Text(std::format("FF24 sky region {}: ", index)) + group_failure.message});
                        continue;
                    }
                }
                diagnostics::Failure row_failure;
                std::optional<std::size_t> timeline, material;
                if (memory.resolve_asset(
                        row + sky_slot.offset, sky_slot.kind, sky_layout.layout.size, timeline, row_failure) &&
                    memory.resolve_asset(row + material_slot.offset,
                        material_slot.kind,
                        wrapper_layout.root.size,
                        material,
                        row_failure)) {
                    if (material) {
                        auto [entry, inserted] = prepared.try_emplace(std::pair{*material, timeline}, std::nullopt);
                        if (inserted) {
                            asset::SceneSky atlas;
                            if (read_atlas_binding(*material, timeline, atlas, row_failure)) {
                                if (!index) {
                                    scene.scene.sky = std::move(atlas);
                                    entry->second = 0;
                                } else {
                                    scene.scene.sky_alternatives.push_back(std::move(atlas));
                                    entry->second = static_cast<std::uint32_t>(scene.scene.sky_alternatives.size());
                                }
                            }
                        }
                        region.atlas = entry->second;
                    } else if (timeline) {
                        row_failure = {"missing_dependency", "FF24 sky sequence has no authored material"};
                    }
                }
                if (!row_failure.code.empty()) {
                    if (!unavailable(row_failure)) {
                        failure = std::move(row_failure);
                        return false;
                    }
                    if (!index) {
                        scene.scene.sky_issue = asset::DataDiagnostic{row_failure.code, row_failure.message};
                    } else {
                        scene.scene.diagnostics.push_back({row_failure.code,
                            localization::Text(std::format("FF24 sky region {}: ", index)) + row_failure.message});
                    }
                }
                if (index) {
                    regions.push_back(std::move(region));
                }
            }
            // 0573c5b0 按原序选择第一个包含相机的非默认行。
            scene.scene.sky_regions = std::move(regions);
            return true;
        }

        bool read_world_water(const std::shared_ptr<cache::ICache> &cpu_cache,
            const source::SourceContext &installation,
            const LoadedSource &root,
            std::size_t world_header,
            const asset::AssetRef &world,
            std::uint64_t world_key,
            const catalog::IReferences &references,
            const native::CdnStore &cdn,
            asset::SourceScene &scene,
            ContentLease &lease,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto &memory = root.records;
            const auto &world_layout = memory.configuration_record("GraphicsMap");
            const auto &water_slot = *world_layout.child("water_system");
            const auto &entities_layout = memory.configuration_record("MapEntities");
            const auto &optical_profiles = *entities_layout.child("optical_profile_rows");
            const auto &optical_profile_layout = optical_profiles.element->layout;
            const auto &optical_tiles = *entities_layout.child("optical_tile_rows");
            const auto &optical_tile_layout = *optical_tiles.element;
            const auto &tile_profiles = *optical_tile_layout.child("profiles");
            const auto &configuration_table = *entities_layout.child("water_visibility");
            const auto &configuration_slot = *configuration_table.element->child("asset");
            const auto &configuration_selectors = *entities_layout.child("water_visibility_selectors");
            const auto &system = *memory.root_layout(148).structured;
            std::optional<std::size_t> water;
            if (!memory.resolve_asset(
                    world_header + water_slot.offset, water_slot.kind, system.layout.size, water, failure)) {
                return false;
            }
            if (!water) {
                return true;
            }
            ReferenceCandidates candidates(root, world, references, stop);
            const auto &embedded_grid = *system.child("grid");
            const auto &grid = *embedded_grid.element;
            const auto &provider_table = *grid.child("providers");
            const auto &tiles_table = *grid.child("grid_tile_records");
            const auto &shader_table = *grid.child("grid_tile_shader_records");
            const auto &index_table = *grid.child("grid_record_indices");
            const auto &optical_pool = *grid.child("optical_images");
            const auto &alternate_pool = *grid.child("alternate_images");
            const auto &tile_layout = tiles_table.element->layout;
            const auto &shader_layout = shader_table.element->layout;
            const auto &tile_optical = *tiles_table.element->child("optical_selectors");
            const auto &shader_optical = *shader_table.element->child("optical_layers");
            const auto &selectors = tiles_table.element->constants;
            const auto code_image_selector = selectors.at("code_image_selector");
            const auto unbound_texture_selector = selectors.at("unbound_texture_selector");
            const auto alternate_pool_mask = selectors.at("alternate_pool_mask");
            const auto texture_index_mask = selectors.at("texture_index_mask");
            const auto empty_tile_index = grid.constants.at("empty_tile_index");
            const auto grid_at = *water + embedded_grid.offset;
            asset::SceneWater result;
            native::ByteSpan header;
            std::uint32_t width, height, height_extent, tile_count, provider_count, optical_count, alternate_count;
            float flow_velocity;
            if (!memory.bytes(grid_at, grid.layout.size, header, failure) ||
                !f32(header, grid.layout.at("tile_size"), result.tile_size, failure) ||
                !f32(header, grid.layout.at("flow_velocity"), flow_velocity, failure) ||
                !u32(header, grid.layout.at("grid_width"), width, failure) ||
                !u32(header, grid.layout.at("grid_height"), height, failure) ||
                !u32(header, grid.layout.at("height_extent"), height_extent, failure) ||
                !u32(header, provider_table.count_offset, provider_count, failure) ||
                !u32(header, tiles_table.count_offset, tile_count, failure) ||
                !u32(header, optical_pool.count_offset, optical_count, failure) ||
                !u32(header, alternate_pool.count_offset, alternate_count, failure)) {
                return false;
            }
            // 036cabb5 / 036cac5a–60 将此原作者值乘 1.0 写到水 PS 的 cb3[386].w。
            result.texture_extent = height_extent;
            if (std::isfinite(flow_velocity)) {
                result.flow_velocity_scale = flow_velocity;
                if (height_extent != 0) {
                    // 036c96e7 / 036c9d66–9dbd 用默认 200 与 0.25 写出 cb5[17].xy 的淡出区间。
                    result.moving_normal_distance = asset::Vec2{150.0f, 200.0f};
                }
            }
            if (!tile_count) {
                return true;
            }
            if (!width || !height || !std::isfinite(result.tile_size) || result.tile_size <= 0 ||
                tile_count > std::size_t(width) * height) {
                failure = {"invalid_content", "FF24 water grid has an invalid size or tile count"};
                return false;
            }
            std::size_t providers, tiles, shader_rows, indices;
            const auto count = std::size_t(width) * height;
            if (!scene_dependency(memory, candidates, 148, *water, result.source, failure) ||
                !array(memory,
                    grid_at + provider_table.offset,
                    provider_count,
                    provider_table.stride,
                    providers,
                    failure) ||
                !array(memory, grid_at + tiles_table.offset, tile_count, tiles_table.stride, tiles, failure) ||
                !array(memory, grid_at + shader_table.offset, tile_count, shader_table.stride, shader_rows, failure) ||
                !array(memory, grid_at + index_table.offset, count, index_table.stride, indices, failure)) {
                return false;
            }
            native::ByteSpan index_words;
            std::array<float, 2> grid_origin;
            if (!memory.bytes(indices, count * index_table.stride, index_words, failure) ||
                !f32(header, grid.layout.at("origin_x"), grid_origin[0], failure) ||
                !f32(header, grid.layout.at("origin_y"), grid_origin[1], failure)) {
                return false;
            }
            std::optional<NativeWaterOpticalInputs> optics;
            diagnostics::Failure optical_failure;
            const auto save_optical_failure = [&](diagnostics::Failure &problem) {
                if (!asset::isolatable_content_error(problem.code) && problem.code != "unsupported_image_format" &&
                    !problem.code.starts_with("dependency_index_")) {
                    failure = std::move(problem);
                    return false;
                }
                scene.scene.diagnostics.push_back(
                    {problem.code, localization::Text("FF24 map water optics: ") + problem.message});
                problem = {};
                return true;
            };
            if (height_extent > 32 &&
                !read_water_optical_inputs(
                    root, world, world_key, candidates, tile_count, height_extent, optics, optical_failure, stop) &&
                !save_optical_failure(optical_failure)) {
                return false;
            }
            std::map<std::size_t, std::uint32_t> mask_indices, height_indices, optical_indices, flow_indices,
                depth_indices;
            std::optional<diagnostics::Failure> first_flow_problem;
            std::size_t missing_flow = 0;
            auto water_streams = std::make_shared<ContentLease>();
            std::vector<asset::SourceReceipt> receipts, optical_receipts;
            std::optional<std::uint32_t> default_coverage, default_height, default_flow, default_depth;
            std::array<std::optional<std::uint32_t>, 2> default_optical;
            const auto read_code_image = [&](bool white,
                                             std::vector<asset::SceneWaterImage> &output,
                                             std::vector<asset::SourceReceipt> &image_receipts,
                                             std::optional<std::uint32_t> &cached_index,
                                             std::uint32_t &output_index) {
                if (!cached_index) {
                    // 055c1d79–96 和 055c1ddb–f3 的 Image21 注册分别发布白图与黑图。
                    const auto key = white ? 0x3c29eeff15212c37ull : 0x4a882744bc523875ull;
                    std::vector<const catalog::CatalogEntry *> matches;
                    if (!candidates.find(21, key, {}, matches, failure)) {
                        return false;
                    }
                    const asset::AssetRef *selected = nullptr;
                    for (const auto *candidate : matches) {
                        if (!io::filename_equals(candidate->ref.source_path.filename(), L"code_post_gfx.ff")) {
                            continue;
                        }
                        if (selected) {
                            failure = {"ambiguous_dependency", "FF24 water code image has multiple original sources"};
                            return false;
                        }
                        selected = &candidate->ref;
                    }
                    if (!selected) {
                        failure = {"missing_dependency", "FF24 water has no original code image in this installation"};
                        return false;
                    }
                    asset::SourceImage source;
                    asset::ImageReadOptions image_options;
                    image_options.mip = 0;
                    image_options.native_mips = false;
                    if (!image(cpu_cache,
                            installation,
                            *selected,
                            image_options,
                            cdn,
                            source,
                            failure,
                            stop,
                            &references,
                            water_streams.get())) {
                        return false;
                    }
                    asset::SceneWaterImage pixels{*selected, std::move(source.image)};
                    if (pixels.constant_red() != (white ? 255 : 0)) {
                        failure = {
                            "invalid_content", "FF24 water code image differs from its original constant layout"};
                        return false;
                    }
                    cached_index = static_cast<std::uint32_t>(output.size());
                    output.push_back(std::move(pixels));
                    image_receipts.push_back(std::move(source));
                }
                output_index = *cached_index;
                return true;
            };
            const auto read_tile_image = [&](std::uint16_t provider_index,
                                             std::uint16_t selector,
                                             float layer,
                                             std::optional<std::uint32_t> format,
                                             std::uint32_t mip,
                                             std::vector<asset::SceneWaterImage> &output,
                                             std::map<std::size_t, std::uint32_t> &known_images,
                                             std::uint32_t &image_index_output) {
                std::size_t pool;
                const std::size_t image_index = selector & texture_index_mask;
                const bool optical = mip != 0;
                const bool use_optical_pool = optical && (selector & alternate_pool_mask) == 0;
                std::uint32_t images = use_optical_pool ? optical_count : alternate_count;
                const auto *image_table = use_optical_pool ? &optical_pool : &alternate_pool;
                auto image_slot = grid_at + image_table->offset;
                if (!optical && !(selector & alternate_pool_mask)) {
                    if (provider_index >= provider_count) {
                        failure = {"invalid_content", "FF24 water texture refers to an unavailable provider"};
                        return false;
                    }
                    const auto provider = providers + std::size_t(provider_index) * provider_table.stride;
                    image_table = provider_table.element->child("images");
                    native::ByteSpan provider_header;
                    if (!memory.bytes(provider, provider_table.stride, provider_header, failure) ||
                        !u32(provider_header, image_table->count_offset, images, failure)) {
                        return false;
                    }
                    image_slot = provider + image_table->offset;
                }
                if (image_index >= images) {
                    failure = {"invalid_content", "FF24 water texture index exceeds its bound image table"};
                    return false;
                }
                std::optional<std::size_t> image_header;
                const auto &image_member = image_table->element->fields.front();
                if (!array(memory, image_slot, images, image_table->stride, pool, failure) ||
                    !memory.resolve_asset(pool + image_index * image_table->stride + image_member.offset,
                        image_member.kind,
                        memory.root_layout(image_member.kind).size,
                        image_header,
                        failure)) {
                    return false;
                }
                if (!image_header) {
                    failure = {"missing_dependency", "FF24 water tile has no bound texture"};
                    return false;
                }
                auto entry = known_images.find(*image_header);
                if (entry == known_images.end()) {
                    asset::ImageReadOptions image_options;
                    image_options.mip = mip;
                    image_options.native_mips = !format || format == 83;
                    asset::SceneWaterImage input;
                    asset::SourceImage source;
                    if (!scene_dependency(memory, candidates, 21, *image_header, input.source, failure) ||
                        !image(cpu_cache,
                            installation,
                            input.source,
                            image_options,
                            cdn,
                            source,
                            failure,
                            stop,
                            &references,
                            water_streams.get())) {
                        return false;
                    }
                    if (source.image.diagnostic) {
                        failure = {source.image.diagnostic->code, source.image.diagnostic->message};
                        return false;
                    }
                    const auto &data = source.image;
                    const bool valid_image = format
                        ? data.dxgi_format == *format && !data.srgb && data.selected_mip == mip &&
                            (data.dimension == asset::ImageDimension::d2 ||
                                data.dimension == asset::ImageDimension::d2_array) &&
                            (format != 83 || data.dimension == asset::ImageDimension::d2_array) &&
                            !data.native_payload().empty() && (!optical || data.mip_count == 3) &&
                            (!(optical || format == 56) ||
                                (data.width == height_extent && data.height == height_extent))
                        : asset::SceneWater::valid_depth_image(data);
                    if (!valid_image) {
                        failure = {"unsupported_layout", "FF24 water texture differs from its verified native layout"};
                        return false;
                    }
                    input.image = std::move(source.image);
                    entry = known_images.emplace(*image_header, static_cast<std::uint32_t>(output.size())).first;
                    output.push_back(std::move(input));
                    (optical ? optical_receipts : receipts).push_back(std::move(source));
                }
                if (!std::isfinite(layer) || layer < 0 || layer != std::floor(layer) ||
                    layer >= output[entry->second].image.array_layers) {
                    failure = {"invalid_content", "FF24 water tile references a missing image layer"};
                    return false;
                }
                image_index_output = entry->second;
                return true;
            };
            const auto read_depth = [&](std::uint16_t provider,
                                        std::uint16_t selector,
                                        float layer,
                                        asset::SceneWaterTileDepth &depth) {
                depth.code_image = selector == UINT16_MAX;
                std::uint32_t image_index;
                bool bound = false;
                if (!std::isfinite(depth.scale_bias[0]) || !std::isfinite(depth.scale_bias[1])) {
                    failure = {"invalid_content", "FF24 native water depth has nonfinite decode coefficients"};
                } else if (depth.code_image) {
                    bound = read_code_image(false, result.depth_maps, receipts, default_depth, image_index);
                } else if (selector == 0x4000u) {
                    failure = {"missing_dependency", "FF24 native tile depth selector has no source texture"};
                } else {
                    bound = read_tile_image(provider,
                        selector,
                        layer,
                        std::nullopt,
                        0,
                        result.depth_maps,
                        depth_indices,
                        image_index);
                }
                if (bound) {
                    depth.layer = depth.code_image ? 0u : static_cast<std::uint32_t>(layer);
                    depth.image = image_index;
                    return true;
                }
                if (!asset::isolatable_content_error(failure.code) && failure.code != "unsupported_image_format" &&
                    !failure.code.starts_with("dependency_index_")) {
                    return false;
                }
                depth.diagnostic = asset::DataDiagnostic{std::move(failure.code), std::move(failure.message)};
                failure = {};
                return true;
            };
            std::vector<bool> placed(tile_count);
            result.tiles.reserve(tile_count);
            for (std::size_t cell = 0; cell < count; ++cell) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                std::uint32_t index;
                if (!u32(index_words,
                        cell * index_table.stride + index_table.element->layout.at("tile_index"),
                        index,
                        failure)) {
                    return false;
                }
                if (index == empty_tile_index) {
                    continue;
                }
                if (index >= tile_count || placed[index]) {
                    failure = {"invalid_content", "FF24 water grid contains an invalid or repeated tile"};
                    return false;
                }
                placed[index] = true;
                native::ByteSpan shader, tile;
                float height_scale, mask_layer;
                asset::SceneWaterTile surface;
                std::uint16_t provider_index, mask_selector, height_selector;
                if (!memory.bytes(
                        shader_rows + std::size_t(index) * shader_table.stride, shader_table.stride, shader, failure) ||
                    !memory.bytes(tiles + std::size_t(index) * tiles_table.stride, tiles_table.stride, tile, failure) ||
                    !f32(shader, shader_layout.at("origin_x"), surface.origin[0], failure) ||
                    !f32(shader, shader_layout.at("origin_y"), surface.origin[1], failure) ||
                    !f32(shader, shader_layout.at("height_scale"), height_scale, failure) ||
                    !f32(shader, shader_layout.at("origin_z"), surface.origin[2], failure) ||
                    !f32(shader, shader_layout.at("mask_layer"), mask_layer, failure) ||
                    !u16(tile, tile_layout.at("provider_index"), provider_index, failure) ||
                    !u16(tile, tile_layout.at("coverage_selector"), mask_selector, failure) ||
                    !u16(tile, tile_layout.at("height_selector"), height_selector, failure)) {
                    return false;
                }
                if (surface.origin[0] != grid_origin[0] + float(cell % width) * result.tile_size ||
                    surface.origin[1] != grid_origin[1] + float(cell / width) * result.tile_size ||
                    !std::isfinite(height_scale) || !std::isfinite(surface.origin[2])) {
                    failure = {"invalid_content", "FF24 water tile origin or height differs from the declared grid"};
                    return false;
                }
                // 036c1f3c–036c1fef 中 FFFF 绑定原图，覆盖和高度的 4000 分支未得到可采样的图。
                if (mask_selector == unbound_texture_selector ||
                    (height_scale != 0 &&
                        (height_selector == unbound_texture_selector ||
                            (height_selector != code_image_selector && height_extent != 128)))) {
                    continue;
                }
                if (mask_selector == code_image_selector) {
                    if (!read_code_image(true, result.masks, receipts, default_coverage, surface.mask)) {
                        return false;
                    }
                } else {
                    if (!read_tile_image(provider_index,
                            mask_selector,
                            mask_layer,
                            80,
                            0,
                            result.masks,
                            mask_indices,
                            surface.mask)) {
                        return false;
                    }
                    surface.layer = static_cast<std::uint32_t>(mask_layer);
                }
                if (height_scale != 0) {
                    // cs_water_tile_process_verts 从 t0 行 +96/+40 取高度图和层，经 b3[365].zw 采样。
                    asset::SceneWaterHeight height_input;
                    if (height_selector == code_image_selector) {
                        if (!read_code_image(false, result.height_maps, receipts, default_height, height_input.image)) {
                            return false;
                        }
                    } else {
                        float height_layer;
                        if (!f32(shader, shader_layout.at("height_layer"), height_layer, failure) ||
                            !read_tile_image(provider_index,
                                height_selector,
                                height_layer,
                                56,
                                0,
                                result.height_maps,
                                height_indices,
                                height_input.image)) {
                            return false;
                        }
                        height_input.layer = static_cast<std::uint32_t>(height_layer);
                    }
                    height_input.scale = height_scale;
                    surface.height = height_input;
                }
                // 036c204d–20a5 从 Tile48 +26 选择基态流向图，原水 PS 从着色行 +48 取数组层。
                std::uint16_t flow_selector;
                float flow_layer;
                if (!u16(tile, tile_layout.at("flow_selector"), flow_selector, failure) ||
                    !f32(shader, shader_layout.at("flow_layer"), flow_layer, failure)) {
                    return false;
                }
                asset::SceneWaterFlow flow;
                bool flow_ready = false;
                if (flow_selector == code_image_selector) {
                    flow_ready = read_code_image(false, result.flow_maps, receipts, default_flow, flow.image);
                } else if (flow_selector == unbound_texture_selector) {
                    failure = {"missing_dependency", "FF24 flow selector has no source texture"};
                } else {
                    flow_ready = read_tile_image(
                        provider_index, flow_selector, flow_layer, 83, 0, result.flow_maps, flow_indices, flow.image);
                }
                if (flow_ready) {
                    flow.layer = flow_selector == code_image_selector ? 0u : static_cast<std::uint32_t>(flow_layer);
                    surface.flow = flow;
                } else {
                    if (!asset::isolatable_content_error(failure.code) && failure.code != "unsupported_image_format" &&
                        !failure.code.starts_with("dependency_index_")) {
                        return false;
                    }
                    ++missing_flow;
                    if (!first_flow_problem) {
                        first_flow_problem = std::move(failure);
                    }
                    failure = {};
                }
                // 036c20a8–036c2100 发布深度图句柄，旧 technique_008 从着色行 +52 取层并直接使用红通道。
                std::uint16_t depth_selector;
                float depth_layer;
                if (!u16(tile, tile_layout.at("depth_selector"), depth_selector, failure) ||
                    !f32(shader, shader_layout.at("depth_layer"), depth_layer, failure) ||
                    !read_depth(provider_index, depth_selector, depth_layer, surface.depth.emplace())) {
                    return false;
                }
                if (optics) {
                    ByteSpan selections;
                    std::uint32_t layers;
                    if (!memory.bytes(optics->tile_layers + std::size_t(index) * optical_tiles.stride,
                            optical_tiles.stride,
                            selections,
                            failure) ||
                        !u32(selections, optical_tile_layout.layout.at("layer_count"), layers, failure)) {
                        return false;
                    }
                    if (layers > *tile_profiles.fixed_count || layers > *tile_optical.fixed_count ||
                        layers > *shader_optical.fixed_count) {
                        optical_failure = {"invalid_content", "FF24 optical tile has more than eight source layers"};
                    }
                    struct Selection {
                        std::uint32_t profile;
                        std::uint16_t texture;
                        float layer;
                    };
                    std::vector<Selection> source_layers;
                    for (std::size_t lane = 0; lane < layers && optical_failure.code.empty(); ++lane) {
                        std::uint32_t raw_profile;
                        Selection selected;
                        if (!u32(selections,
                                tile_profiles.offset + lane * tile_profiles.stride +
                                    tile_profiles.element->layout.at("profile"),
                                raw_profile,
                                failure) ||
                            !u16(tile,
                                tile_optical.offset + lane * tile_optical.stride +
                                    tile_optical.element->layout.at("value"),
                                selected.texture,
                                failure) ||
                            !f32(shader,
                                shader_optical.offset + lane * shader_optical.stride +
                                    shader_optical.element->layout.at("value"),
                                selected.layer,
                                failure)) {
                            return false;
                        }
                        selected.profile =
                            raw_profile & static_cast<std::uint32_t>(optical_tile_layout.constants.at("profile_mask"));
                        // 原 t49 选择行的低 15 位索引 t47。t48 对应的图像和层来自 WaterSystem 行。
                        // 只发布八通道中实际活动层全部具有已核验图像的水块。
                        const auto pool_count =
                            (selected.texture & alternate_pool_mask) ? alternate_count : optical_count;
                        if ((selected.texture != code_image_selector && selected.texture != unbound_texture_selector &&
                                (selected.texture & texture_index_mask) >= pool_count) ||
                            selected.profile >= optics->data.profiles.size() ||
                            !optics->data.profiles[selected.profile].valid()) {
                            break;
                        }
                        source_layers.push_back(selected);
                    }
                    if (optical_failure.code.empty() && source_layers.size() == layers) {
                        for (const auto &selection : source_layers) {
                            std::uint32_t mask;
                            // 原 PS 使用以 3 起始的 LOD；已核实这组 BC4 图像三级 mip 的末级是 2。
                            const bool code_image = selection.texture == UINT16_MAX || selection.texture == 0x4000u;
                            const bool white = selection.texture == UINT16_MAX;
                            // 036c2174–036c21de 的光学选择使用 FFFF 白图和 4000 黑图。
                            const bool bound = code_image
                                ? read_code_image(
                                      white, optics->data.masks, optical_receipts, default_optical[white ? 0 : 1], mask)
                                : read_tile_image(provider_index,
                                      selection.texture,
                                      selection.layer,
                                      80,
                                      2,
                                      optics->data.masks,
                                      optical_indices,
                                      mask);
                            if (!bound) {
                                optical_failure = std::move(failure);
                                failure = {};
                                break;
                            }
                            surface.optical_layers.push_back({selection.profile,
                                mask,
                                code_image ? 0u : static_cast<std::uint32_t>(selection.layer)});
                        }
                    }
                    if (!optical_failure.code.empty()) {
                        if (!save_optical_failure(optical_failure)) {
                            return false;
                        }
                        surface.optical_layers.clear();
                        for (auto &prepared : result.tiles) {
                            prepared.optical_layers.clear();
                            prepared.wave_fade_distance.reset();
                        }
                        optics.reset();
                        optical_receipts.clear();
                    }
                }
                if (optics && !surface.optical_layers.empty()) {
                    const bool uses_thin_film = std::ranges::any_of(surface.optical_layers, [&](const auto &layer) {
                        const auto &film = optics->data.profiles[layer.profile].thin_film;
                        return film && film->enabled();
                    });
                    if (uses_thin_film) {
                        // 036c2103–036c2160 把 Tile48 +30 发布到 GpuTile148 +112，原 PS8 从 +56 取图层。
                        std::uint16_t film_selector;
                        float film_layer;
                        if (!u16(tile, tile_layout.at("film_selector"), film_selector, failure) ||
                            !f32(shader, shader_layout.at("film_layer"), film_layer, failure) ||
                            !read_depth(provider_index, film_selector, film_layer, surface.thin_film_depth.emplace())) {
                            return false;
                        }
                    }
                    // 036c1ff2–036c204a 从水块 +24 发布首路句柄。顶点 %376–387、%434–448 使用其红通道与仿射系数。
                    std::uint16_t wave_depth_selector;
                    float wave_depth_layer;
                    auto &wave_depth = surface.wave_depth.emplace();
                    if (!u16(tile, tile_layout.at("wave_depth_selector"), wave_depth_selector, failure) ||
                        !f32(shader, shader_layout.at("wave_depth_layer"), wave_depth_layer, failure) ||
                        !f32(shader, shader_layout.at("wave_depth_scale"), wave_depth.scale_bias[0], failure) ||
                        !f32(shader, shader_layout.at("wave_depth_bias"), wave_depth.scale_bias[1], failure) ||
                        !read_depth(provider_index, wave_depth_selector, wave_depth_layer, wave_depth)) {
                        return false;
                    }
                    bool has_waves = false;
                    const bool wave_inputs_ready = std::ranges::all_of(surface.optical_layers,
                        [&](const asset::SceneWaterOpticalLayer &layer) {
                        const auto &mask = optics->data.masks[layer.mask];
                        const auto constant = mask.constant_red();
                        if (constant == 0) {
                            return true;
                        }
                        const auto &profile = optics->data.profiles[layer.profile];
                        if (!profile.waves) {
                            return false;
                        }
                        if (profile.waves->empty() || (constant == 255 && profile.wave_response &&
                                                        profile.wave_response->multiply_inverse_mask)) {
                            return true;
                        }
                        has_waves = true;
                        // %540–550 的近顶点网格只接入已有末级 mip 能覆盖的原图。
                        return profile.wave_response &&
                            (profile.wave_response->vertical_depth_scale <= 0.0f || wave_depth.image) &&
                            (constant || (mask.image.width >= 64 && mask.image.selected_mip == 2));
                    });
                    if (wave_inputs_ready && has_waves) {
                        surface.wave_fade_distance = asset::Vec2{water_wave_short_end * 0.9f, water_wave_short_end};
                    }
                }
                result.tiles.push_back(std::move(surface));
            }
            if (std::ranges::find(placed, false) != placed.end()) {
                failure = {"unsupported_layout", "FF24 water grid does not cover all declared tiles"};
                return false;
            }
            if (result.tiles.size() != tile_count) {
                scene.scene.diagnostics.push_back({"water_coverage_partial",
                    std::format(
                        "FF24 water preview includes {} of {} source tiles with supported coverage and height inputs",
                        result.tiles.size(),
                        tile_count)});
            }
            if (result.tiles.empty()) {
                return true;
            }
            if (first_flow_problem) {
                scene.scene.diagnostics.push_back({first_flow_problem->code,
                    localization::Text(std::format(
                        "FF24 water flow unavailable for {} of {} tiles: ", missing_flow, result.tiles.size())) +
                        first_flow_problem->message});
            }
            if (!result.height_maps.empty()) {
                // Bait 原始 128² 图在相邻块间重叠八个 texel，静态参考按内侧样本中心取 120 的跨度。
                result.height_uv = {120.0f / 128.0f, 4.5f / 128.0f};
            }
            if (optics && !optics->data.masks.empty()) {
                const auto &visibility = *memory.root_layout(159).structured;
                const auto moving_slot = visibility.layout.at("moving_normal");
                const auto projected_slot = visibility.layout.at("projected_foam");
                const auto color_slot = visibility.layout.at("surface_color");
                const auto detail_slot = visibility.layout.at("local_foam_detail");
                const auto direction_slot = visibility.layout.at("local_foam_direction");
                const auto select_water_vis = [&](std::size_t profile_index,
                                                  std::optional<std::size_t> &configuration,
                                                  diagnostics::Failure &problem) {
                    // 036c1e50–7a 按 MapEnts +0x8a0 的 i32 选择 +0x898 中的 WaterVis。
                    ByteSpan count_bytes, selector_bytes;
                    std::uint32_t configuration_count, selector;
                    if (!memory.bytes(optics->entities + configuration_table.count_offset,
                            configuration_table.count_width,
                            count_bytes,
                            problem) ||
                        !u32(count_bytes, 0, configuration_count, problem)) {
                        return false;
                    }
                    if (configuration_count == 0) {
                        return true;
                    }
                    std::size_t selectors;
                    if (!array(memory,
                            optics->entities + configuration_selectors.offset,
                            optics->data.profiles.size(),
                            configuration_selectors.stride,
                            selectors,
                            problem) ||
                        !memory.bytes(selectors + profile_index * configuration_selectors.stride,
                            configuration_selectors.stride,
                            selector_bytes,
                            problem) ||
                        !u32(selector_bytes, 0, selector, problem)) {
                        return false;
                    }
                    if (selector == UINT32_MAX) {
                        return true;
                    }
                    if (selector >= configuration_count) {
                        problem = {"invalid_content", "FF24 water WaterVis selector exceeds its original table"};
                        return false;
                    }
                    std::size_t configurations;
                    return array(memory,
                               optics->entities + configuration_table.offset,
                               configuration_count,
                               configuration_table.stride,
                               configurations,
                               problem) &&
                        memory.resolve_asset(configurations + std::size_t(selector) * configuration_table.stride +
                                configuration_slot.offset,
                            configuration_slot.kind,
                            visibility.layout.size,
                            configuration,
                            problem);
                };
                const auto read_visibility_image = [&](std::size_t configuration,
                                                       std::size_t slot,
                                                       std::vector<asset::SceneWaterImage> &textures,
                                                       std::uint32_t &texture,
                                                       std::uint32_t &packed,
                                                       diagnostics::Failure &problem,
                                                       std::uint64_t code_image_key = 0) {
                    asset::AssetRef image_ref;
                    if (code_image_key) {
                        const catalog::CatalogEntry *entry;
                        if (!find_code_post_image(candidates, code_image_key, entry, problem)) {
                            return false;
                        }
                        image_ref = entry->ref;
                        packed = 0;
                    } else {
                        std::optional<std::size_t> image_header;
                        if (!memory.resolve_asset(
                                configuration + slot, 21, memory.root_layout(21).size, image_header, problem)) {
                            return false;
                        }
                        if (!image_header) {
                            problem = {"missing_dependency", "FF24 selected WaterVis has no bound image for this slot"};
                            return false;
                        }
                        ByteSpan descriptor;
                        if (!scene_dependency(memory, candidates, 21, *image_header, image_ref, problem) ||
                            !memory.bytes(*image_header + 0x1c, 4, descriptor, problem) ||
                            !u32(descriptor, 0, packed, problem)) {
                            return false;
                        }
                    }
                    const bool moving_normal = slot == moving_slot;
                    const bool projected_foam = slot == projected_slot;
                    const bool local_foam = slot == detail_slot || slot == direction_slot;
                    const auto existing = std::ranges::find(textures, image_ref, &asset::SceneWaterImage::source);
                    const auto image_index = static_cast<std::uint32_t>(existing - textures.begin());
                    if (existing == textures.end()) {
                        asset::SourceImage source;
                        asset::ImageReadOptions options;
                        options.mip = 0;
                        options.native_mips = moving_normal || projected_foam || local_foam;
                        if (!image(cpu_cache,
                                installation,
                                image_ref,
                                options,
                                cdn,
                                source,
                                problem,
                                stop,
                                &references,
                                water_streams.get())) {
                            return false;
                        }
                        if (source.image.diagnostic) {
                            problem = {source.image.diagnostic->code, source.image.diagnostic->message};
                            return false;
                        }
                        asset::SceneWaterImage binding{std::move(image_ref), std::move(source.image)};
                        const auto &pixels = binding.image;
                        if (pixels.dimension != asset::ImageDimension::d2 || pixels.selected_mip != 0 ||
                            pixels.native_payload().empty() ||
                            (moving_normal && !asset::SceneWater::valid_moving_normal(binding)) ||
                            (projected_foam && !asset::SceneWater::valid_projected_foam_mask(binding)) ||
                            (local_foam && !asset::SceneWater::valid_local_foam_image(binding))) {
                            problem = {"unsupported_layout", "FF24 WaterVis image has an unexpected extent or format"};
                            return false;
                        }
                        textures.push_back(std::move(binding));
                        optical_receipts.push_back(std::move(source));
                    }
                    texture = image_index;
                    return true;
                };
                for (std::size_t index = 0; index < optics->data.profiles.size(); ++index) {
                    std::optional<std::size_t> configuration;
                    diagnostics::Failure profile_failure;
                    auto &profile = optics->data.profiles[index];
                    auto &response = profile.surface_response;
                    if (!select_water_vis(index, configuration, profile_failure)) {
                        if (!save_optical_failure(profile_failure)) {
                            return false;
                        }
                        continue;
                    }
                    if (!configuration) {
                        if (response && response->textured) {
                            scene.scene.diagnostics.push_back({"missing_dependency",
                                std::format("FF24 water profile {} has no WaterVis color configuration", index)});
                        }
                        continue;
                    }
                    ByteSpan configuration_bytes;
                    if (!memory.bytes(*configuration, visibility.layout.size, configuration_bytes, failure)) {
                        return false;
                    }
                    // 036cb38e–0416 用配置的 +0xb8/+0xc4 决定是否提交 +0x188 的法线图和 G/A 编码倍率。
                    const bool moving_normal = configuration_bytes[visibility.layout.at("moving_normal_gate_a")] != 0 ||
                        configuration_bytes[visibility.layout.at("moving_normal_gate_b")] != 0;
                    const bool surface_color = response && response->textured;
                    const bool projected_foam = response && response->foam && response->foam->projected &&
                        response->foam->projected->world_frequency;
                    auto *local = response && response->foam && response->foam->local ? &*response->foam->local : nullptr;
                    auto *local_foam = local && local->motion ? &*local->motion : nullptr;
                    auto *detail = local && local->detail ? &*local->detail : nullptr;
                    if (!surface_color && !moving_normal && !projected_foam && !local_foam && !detail) {
                        continue;
                    }
                    asset::AssetRef configuration_ref;
                    if (!scene_dependency(
                            memory, candidates, 159, *configuration, configuration_ref, profile_failure)) {
                        if (!save_optical_failure(profile_failure)) {
                            return false;
                        }
                        continue;
                    }
                    scene.dependencies.push_back(configuration_ref);
                    if (surface_color) {
                        // 036cb46b–4a8 将原色图与图像 alpha 的反射编码提交给水 PS %1578–1590。
                        response->color_configuration = configuration_ref;
                        std::uint32_t texture, packed;
                        if (read_visibility_image(*configuration,
                                color_slot,
                                optics->data.surface_colors,
                                texture,
                                packed,
                                profile_failure)) {
                            response->texture_reflectance = {
                                float(packed & 255u) / 255.0f, float((packed >> 8) & 255u) / 255.0f};
                            response->color_texture = texture;
                        } else if (!save_optical_failure(profile_failure)) {
                            return false;
                        }
                    }
                    if (projected_foam) {
                        auto &projected = *response->foam->projected;
                        // 036cb44a 将 WaterVis +0x190 图像提交到原水剖面 GPU 行的 +920。
                        projected.configuration = configuration_ref;
                        projected.image_declared =
                            std::ranges::any_of(configuration_bytes.subspan(projected_slot, 8), [](std::uint8_t value) {
                            return value != 0;
                        });
                        std::uint32_t texture, packed;
                        if (projected.image_declared &&
                            read_visibility_image(*configuration,
                                projected_slot,
                                optics->data.projected_foam_masks,
                                texture,
                                packed,
                                profile_failure)) {
                            projected.texture = texture;
                        } else if (projected.image_declared && !save_optical_failure(profile_failure)) {
                            return false;
                        }
                    }
                    if (local_foam || detail) {
                        const auto bind_local_image = [&](std::size_t slot,
                                                          std::vector<asset::SceneWaterImage> &images,
                                                          std::uint64_t fallback_key,
                                                          asset::SceneWaterLocalFoamImage &binding,
                                                          std::uint32_t &packed) {
                            binding.declared = std::ranges::any_of(
                                configuration_bytes.subspan(slot, 8), [](std::uint8_t value) {
                                    return value != 0;
                                });
                            binding.code_image_selected = !binding.declared;
                            const auto code_image_key = binding.code_image_selected ? fallback_key : 0;
                            std::uint32_t texture;
                            if (!read_visibility_image(*configuration,
                                    slot,
                                    images,
                                    texture,
                                    packed,
                                    profile_failure,
                                    code_image_key)) {
                                return save_optical_failure(profile_failure);
                            }
                            binding.texture = texture;
                            return true;
                        };
                        constexpr std::uint64_t black_key = 0x4a882744bc523875ull;
                        if (local_foam) {
                            // PS8 %497、%541 从剖面 +920 取局部红遮罩，与浅水投影共用 +0x190。
                            local_foam->configuration = configuration_ref;
                            std::uint32_t unused_packed;
                            if (!bind_local_image(projected_slot,
                                    optics->data.projected_foam_masks,
                                    black_key,
                                    local_foam->animated_mask,
                                    unused_packed) ||
                                !bind_local_image(direction_slot,
                                    optics->data.local_foam_images,
                                    black_key,
                                    local_foam->direction,
                                    unused_packed)) {
                                return false;
                            }
                        }
                        if (detail) {
                            // 036cb4ae–036cb550 读取独立细节图。空槽取 $identitypackednog 并将解码系数写零。
                            detail->configuration = configuration_ref;
                            std::uint32_t packed;
                            constexpr std::uint64_t identity_packed_key = 0x5c2d1c3e952cb190ull;
                            if (!bind_local_image(detail_slot,
                                    optics->data.local_foam_images,
                                    identity_packed_key,
                                    detail->image,
                                    packed)) {
                                return false;
                            }
                            if (detail->image.texture) {
                                constexpr float inverse_byte = 1.0f / 255.0f;
                                detail->red_scale_bias_slope = {float(packed & 255u) * inverse_byte,
                                    float((packed >> 8) & 255u) * inverse_byte,
                                    float((packed >> 16) & 255u) * inverse_byte};
                            }
                        }
                    }
                    if (moving_normal) {
                        ByteSpan raw;
                        asset::SceneWaterMovingNormal normal{std::move(configuration_ref)};
                        normal.image_declared =
                            std::ranges::any_of(configuration_bytes.subspan(moving_slot, 8), [](std::uint8_t value) {
                            return value != 0;
                        });
                        // 水 PS %375–393 和 %979–1018 读取原基态流向法线系数。
                        if (!memory.bytes(optics->profile_rows + index * optical_profiles.stride,
                                optical_profiles.stride,
                                raw,
                                failure) ||
                            !f32(raw, optical_profile_layout.at("normal_frequency"), normal.world_frequency, failure) ||
                            !f32(raw, optical_profile_layout.at("normal_uv_scale"), normal.uv_scale[0], failure) ||
                            !f32(raw, optical_profile_layout.at("normal_uv_scale") + 4, normal.uv_scale[1], failure) ||
                            !f32(raw,
                                optical_profile_layout.at("normal_velocity"),
                                normal.velocity_scale_bias[0],
                                failure) ||
                            !f32(raw,
                                optical_profile_layout.at("normal_velocity") + 4,
                                normal.velocity_scale_bias[1],
                                failure) ||
                            !f32(raw, optical_profile_layout.at("normal_speed"), normal.speed_multiplier, failure) ||
                            !f32(raw,
                                optical_profile_layout.at("normal_cell_frequency"),
                                normal.cell_frequency,
                                failure) ||
                            !f32(raw, optical_profile_layout.at("normal_cell_scale"), normal.cell_uv_scale, failure) ||
                            !f32(raw, optical_profile_layout.at("normal_mip_floor"), normal.flow_mip_floor, failure)) {
                            return false;
                        }
                        if (!normal.valid()) {
                            scene.scene.diagnostics.push_back({"invalid_content",
                                std::format("FF24 water profile {} has invalid moving normal coefficients", index)});
                            continue;
                        }
                        std::uint32_t texture, packed;
                        if (normal.image_declared &&
                            read_visibility_image(*configuration,
                                moving_slot,
                                optics->data.moving_normals,
                                texture,
                                packed,
                                profile_failure)) {
                            normal.texture = texture;
                            normal.slope_scale = float((packed >> 16) & 255u) / 255.0f;
                        } else if (normal.image_declared && !save_optical_failure(profile_failure)) {
                            return false;
                        }
                        profile.moving_normal = std::move(normal);
                    }
                }
                for (const auto &texture : optics->data.surface_colors) {
                    scene.dependencies.push_back(texture.source);
                }
                for (const auto &texture : optics->data.moving_normals) {
                    scene.dependencies.push_back(texture.source);
                }
                for (const auto &texture : optics->data.projected_foam_masks) {
                    scene.dependencies.push_back(texture.source);
                }
                for (const auto &texture : optics->data.local_foam_images) {
                    scene.dependencies.push_back(texture.source);
                }
                const auto read_table = [&](std::uint64_t key,
                                            bool (*valid)(const asset::SceneWaterImage &),
                                            std::optional<asset::SceneWaterImage> &table) {
                    diagnostics::Failure table_failure;
                    const catalog::CatalogEntry *selected;
                    if (!find_code_post_image(candidates, key, selected, table_failure)) {
                        return save_optical_failure(table_failure);
                    }
                    asset::SourceImage source;
                    asset::ImageReadOptions options;
                    options.mip = 0;
                    options.native_mips = false;
                    if (!image(cpu_cache,
                            installation,
                            selected->ref,
                            options,
                            cdn,
                            source,
                            table_failure,
                            stop,
                            &references,
                            water_streams.get())) {
                        return save_optical_failure(table_failure);
                    }
                    asset::SceneWaterImage texture{selected->ref, std::move(source.image)};
                    if (!valid(texture)) {
                        table_failure = {
                            "unsupported_image_format", "FF24 water optical table has an unsupported layout"};
                        return save_optical_failure(table_failure);
                    }
                    scene.dependencies.push_back(texture.source);
                    table = std::move(texture);
                    optical_receipts.push_back(std::move(source));
                    return true;
                };
                // 原水 PS t33.2 和 t81.2；后者由 FF24 055c1ff2–055c200a 注册为 hg_lut。
                if (!read_table(0x7b69f2f477f6be11ull,
                        [](const asset::SceneWaterImage &table) {
                    return table.image.dxgi_format == 28 && asset::SceneWater::valid_environment_brdf(table);
                },
                        optics->data.environment_brdf) ||
                    !read_table(0x02a3f0a532fde529ull, asset::SceneWater::valid_hg_phase, optics->data.hg_phase)) {
                    return false;
                }
                // 原 PS t34.2 使用 CodeImage 34，描述表 12ff8f70 命名为 thinFilmLutTexture。
                if (std::ranges::any_of(result.tiles, [](const auto &tile) {
                        return tile.thin_film_depth && tile.thin_film_depth->image;
                    }) &&
                    !read_table(0x4d8094f355ea14beull, asset::SceneWater::valid_thin_film_lut, optics->data.thin_film_lut)) {
                    return false;
                }
                // PS t8 的 Source97 从 05729e54 读句柄，036c4fb6 发布 055c2197 注册的原图。
                if (optics->data.uses_local_foam_phase() &&
                    !read_table(0x081aa6fb9e87c8a9ull,
                        asset::SceneWaterOptics::valid_local_foam_phase,
                        optics->data.local_foam_phase)) {
                    return false;
                }
                // 036c4f79–92 回读 GfxWorld +0x1538 的 Image21，供原 PS t9 使用。
                auto &base_surface = optics->data.base_surface.emplace();
                std::optional<std::size_t> base_header;
                diagnostics::Failure base_problem;
                const auto save_base_problem = [&] {
                    base_surface.diagnostic = asset::DataDiagnostic{base_problem.code, base_problem.message};
                    return save_optical_failure(base_problem);
                };
                if (!memory.resolve_asset(world_header + world_layout.child("image_1538")->offset,
                        21,
                        memory.root_layout(21).size,
                        base_header,
                        base_problem)) {
                    base_surface.declared = true;
                    if (!save_base_problem()) {
                        return false;
                    }
                } else {
                    base_surface.declared = base_header.has_value();
                    base_surface.code_image_selected = !base_surface.declared;
                    asset::SceneWaterImage texture;
                    asset::SourceImage source;
                    asset::ImageReadOptions options;
                    options.mip = 0;
                    options.native_mips = false;
                    bool source_found;
                    if (base_header) {
                        source_found = scene_dependency(memory, candidates, 21, *base_header, texture.source, base_problem);
                    } else {
                        // 原 PS t9 是 kind 3 Source163。05729e77–05729ebb 对零描述符绑定已注册的 $black。
                        const catalog::CatalogEntry *selected;
                        source_found = find_code_post_image(candidates, 0x4a882744bc523875ull, selected, base_problem);
                        if (source_found) {
                            texture.source = selected->ref;
                        }
                    }
                    if (source_found && image(cpu_cache,
                            installation,
                            texture.source,
                            options,
                            cdn,
                            source,
                            base_problem,
                            stop,
                            &references,
                            water_streams.get())) {
                        if (source.image.diagnostic) {
                            base_problem = {source.image.diagnostic->code, source.image.diagnostic->message};
                        } else {
                            texture.image = std::move(source.image);
                            const bool valid = base_surface.declared ? asset::SceneWaterBaseSurface::valid_image(texture)
                                                                     : asset::SceneWaterBaseSurface::valid_code_image(texture);
                            if (valid) {
                                scene.dependencies.push_back(texture.source);
                                base_surface.texture = std::move(texture);
                                optical_receipts.push_back(std::move(source));
                            } else {
                                base_problem = {
                                    "unsupported_image_format", "FF24 water base surface image has an unsupported layout"};
                            }
                        }
                    }
                    if (!base_surface.texture && !save_base_problem()) {
                        return false;
                    }
                }
                for (auto &receipt : optical_receipts) {
                    receipts.push_back(std::move(receipt));
                }
                scene.dependencies.push_back(optics->collision);
                scene.dependencies.push_back(optics->data.source);
                for (const auto &mask : optics->data.masks) {
                    scene.dependencies.push_back(mask.source);
                }
                // 036c8d66–95 绑定 waterConstants，036cac7f 将 1.0 写入 [2].w。
                optics->data.center_half_smoothness_scale = 1.0f;
                result.optics = std::move(optics->data);
            }
            for (const auto &receipt : receipts) {
                if (!source_components(scene, receipt, failure)) {
                    return false;
                }
                lease.sources.push_back(receipt.lease);
                scene.dependencies.insert(
                    scene.dependencies.end(), receipt.dependencies.begin(), receipt.dependencies.end());
            }
            if (water_streams->streams) {
                if (!stream_components(scene, *water_streams, failure)) {
                    return false;
                }
                lease.sources.push_back(std::move(water_streams));
            }
            scene.dependencies.push_back(result.source);
            for (const auto &mask : result.masks) {
                scene.dependencies.push_back(mask.source);
            }
            for (const auto &height_map : result.height_maps) {
                scene.dependencies.push_back(height_map.source);
            }
            for (const auto &flow : result.flow_maps) {
                scene.dependencies.push_back(flow.source);
            }
            for (const auto &depth : result.depth_maps) {
                scene.dependencies.push_back(depth.source);
            }
            scene.scene.water = std::move(result);
            return true;
        }

        /** @brief 以同一个 World 的分区选择准备水面静态阴影，并保留实际消费的来源。 */
        bool read_world_water_sun_depth(const LoadedSource &root,
            std::size_t world_header,
            const asset::AssetRef &world,
            const catalog::IReferences &references,
            const auto &resolve_zone,
            asset::SourceScene &scene,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            if (!scene.scene.water || !scene.scene.water->optics) {
                return true;
            }
            const auto &memory = root.records;
            const auto &world_layout = memory.configuration_record("GraphicsMap");
            const auto &zone_slots = *world_layout.child("zones");
            const auto &shadow_field = *world_layout.child("compressed_sun_shadow");
            const auto &shadow_layout = *shadow_field.element;
            const auto enabled_and_streaming =
                shadow_layout.constants.at("enabled_mask") | shadow_layout.constants.at("streaming_mask");
            ByteSpan flags;
            if (!memory.bytes(
                    world_header + shadow_field.offset + shadow_layout.layout.at("flags"), 1, flags, failure)) {
                return false;
            }
            std::vector<SunShadowZone> zones;
            if ((flags[0] & enabled_and_streaming) == enabled_and_streaming) {
                ByteSpan count_bytes;
                std::uint32_t count;
                if (!memory.bytes(world_header + world_layout.layout.at("zone_count"), 4, count_bytes, failure) ||
                    !u32(count_bytes, 0, count, failure)) {
                    return false;
                }
                if (count > *zone_slots.fixed_count) {
                    failure = {"invalid_content", "FF24 water sun shadow partition count exceeds the World table"};
                    return false;
                }
                ReferenceCandidates candidates(root, world, references, stop);
                std::size_t deferred = 0;
                for (std::uint32_t index = 0; index < count; ++index) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    const auto slot = world_header + zone_slots.offset + zone_slots.element->child("asset")->offset +
                        std::size_t(index) * zone_slots.stride;
                    ByteSpan token;
                    std::uint64_t declaration;
                    if (!memory.bytes(slot, 8, token, failure) || !u64(token, 0, declaration, failure)) {
                        return false;
                    }
                    if (!declaration) {
                        continue;
                    }
                    ResolvedRecord resolved;
                    std::optional<SunShadowZone> zone;
                    diagnostics::Failure issue;
                    const auto read_zone = [&] {
                        if (!resolve_zone(slot, resolved, issue) ||
                            !read_sun_shadow_zone(resolved.source->records, resolved.header, zone, issue)) {
                            return false;
                        }
                        if (!zone || zone->roots.empty()) {
                            return true;
                        }
                        if (!zone->unconditionally_active()) {
                            ++deferred;
                            return true;
                        }
                        asset::AssetRef source;
                        if (resolved.reference) {
                            source = *resolved.reference;
                        } else if (!scene_dependency(resolved.source->records, candidates, 51, resolved.header,
                                       source, issue)) {
                            return false;
                        }
                        zone->source = std::move(source);
                        zones.push_back(std::move(*zone));
                        return true;
                    };
                    if (!read_zone()) {
                        if (!asset::isolatable_content_error(issue.code) && !issue.code.starts_with("dependency_index_")) {
                            failure = std::move(issue);
                            return false;
                        }
                        scene.scene.diagnostics.push_back({issue.code,
                            localization::Text(std::format("FF24 water sun shadow partition {}: ", index)) +
                                issue.message});
                    }
                }
                if (deferred != 0) {
                    scene.scene.diagnostics.push_back({"semantic_unknown",
                        std::format("FF24 water sun shadow: {} partitions require a native streaming group state", deferred)});
                }
            }
            auto &shadow = scene.scene.water->optics->static_sun_depth;
            if (!read_world_sun_depth(memory, world_header, world, zones, shadow, failure, stop)) {
                return false;
            }
            if (shadow) {
                for (const auto &source : shadow->streaming_sources) {
                    if (std::ranges::find(scene.dependencies, source) == scene.dependencies.end()) {
                        scene.dependencies.push_back(source);
                    }
                }
            }
            return true;
        }

        asset::SceneTransform identity() {
            return {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        }
        struct SceneReader {
            const source::SourceContext &installation;
            std::stop_token stop;
            const compression::Oodle &decoder;
            Dependencies &dependencies;
            std::shared_ptr<Streams> &streams;
            std::shared_ptr<const LoadedSource> root;
            asset::SceneGeometry result;
            std::map<std::pair<std::string, std::size_t>, std::uint32_t> model_slots;
            std::set<std::pair<std::uint32_t, std::uint32_t>> retained_model_tables;
            std::vector<std::pair<std::shared_ptr<const LoadedSource>, std::size_t>> material_sources;
            std::optional<native::WorldMaterialReference> world_reference;
            std::map<std::tuple<std::uint32_t, std::uint32_t, std::uint32_t>,
                std::vector<native::WorldSurfaceSourceRow>>
                surface_rows;
            /** @brief 只给本次 SceneReader 的 Surface 冻结其真实文件行；别名内容不一致即保留歧义。 */
            bool retain_surface_source(asset::MeshData &mesh,
                const ResolvedRecord &record,
                std::uint32_t table_index,
                std::uint32_t lod,
                diagnostics::Failure &failure) {
                if (!world_reference || !world_reference->smodel_source) {
                    return true;
                }
                model_geometry::SurfaceSnapshot snapshot;
                if (!model_geometry::mesh_record(mesh, snapshot, failure)) {
                    return false;
                }
                const auto found = surface_rows.find({table_index, lod, mesh.surface_index});
                const auto origin = record.source->records.header_origins.find(record.header);
                if (!snapshot.world_surface_source_issue) {
                    if (found == surface_rows.end() || found->second.empty() ||
                        origin == record.source->records.header_origins.end() || !world_reference->source) {
                        snapshot.world_surface_source.reset();
                        snapshot.world_surface_source_issue =
                            "Original World smodelSurfData row/model-header provenance is unavailable for this Surface";
                    } else {
                        native::ByteSpan header;
                        std::uint64_t model_key;
                        if (!record.source->records.bytes(record.header, 8, header, failure) ||
                            !u64(header, 0, model_key, failure)) {
                            return false;
                        }
                        if (!snapshot.world_surface_source) {
                            snapshot.world_surface_source = native::WorldSurfaceSource{*world_reference->smodel_source,
                                *world_reference->source,
                                record.source->anchor.source_id,
                                record.source->anchor.source_revision,
                                std::format("{:016x}", model_key),
                                origin->second,
                                {}};
                        }
                        auto &value = *snapshot.world_surface_source;
                        for (const auto &row : found->second) {
                            if (!value.rows.empty() && value.rows.front().data != row.data) {
                                snapshot.world_surface_source.reset();
                                snapshot.world_surface_source_issue =
                                    "Equivalent original model-table/LOD/Surface rows have differing Source31 bytes";
                                break;
                            }
                            const bool present = std::ranges::any_of(value.rows, [&](const auto &saved) {
                                return saved.row == row.row;
                            });
                            if (!present) {
                                value.rows.push_back(row);
                            }
                        }
                    }
                }
                native::Bytes bytes;
                if (const auto error = glz::write_cbor(snapshot, bytes)) {
                    failure = {"invalid_content", glz::format_error(error, bytes)};
                    return false;
                }
                mesh.payload.bytes = std::move(bytes);
                return true;
            }
            bool resolve(std::shared_ptr<const LoadedSource> source,
                std::size_t slot,
                std::uint32_t kind,
                std::size_t size,
                ResolvedRecord &operation_output,
                diagnostics::Failure &operation_failure) {
                std::optional<std::size_t> at;
                if (!source->records.resolve_asset(slot, kind, size, at, operation_failure)) {
                    return false;
                }
                if (!at) {
                    operation_failure = diagnostics::Failure{"missing_dependency", "World asset reference is null"};
                    return false;
                }
                qcodex::asset_readers::ff24::native::ByteSpan read_1;
                if (!source->records.bytes(*at, 8, read_1, operation_failure)) {
                    return false;
                }
                std::uint64_t key;
                if (!u64(std::move(read_1), 0, key, operation_failure)) {
                    return false;
                }
                if (key >> 63) {
                    qcodex::asset_readers::ff24::catalog_detail::ResolvedRecord read_2;
                    if (!dependencies.resolve(kind, key, read_2, operation_failure)) {
                        return false;
                    }
                    operation_output = std::move(read_2);
                    return true;
                }
                operation_output = ResolvedRecord{std::move(source), *at};
                return true;
            }
            bool material(std::shared_ptr<const LoadedSource> source,
                std::size_t at,
                std::uint32_t slot,
                diagnostics::Failure &operation_failure) {
                if (result.material_keys.size() <= slot) {
                    result.material_keys.resize(std::size_t(slot) + 1);
                }
                qcodex::asset_readers::ff24::native::ByteSpan read_1;
                if (!source->records.bytes(at, 8, read_1, operation_failure)) {
                    return false;
                }
                std::uint64_t read_2;
                if (!u64(std::move(read_1), 0, read_2, operation_failure)) {
                    return false;
                }
                result.material_keys[slot] = std::format("{:016x}", read_2 & 0x7fffffffffffffff);
                material_sources.emplace_back(std::move(source), at);

                return true;
            }
            bool material_handle(std::shared_ptr<const LoadedSource> source,
                std::size_t handle,
                std::uint32_t slot,
                diagnostics::Failure &operation_failure) {
                std::optional<std::size_t> at;
                if (!source->records.resolve_asset(handle, 11, 120, at, operation_failure)) {
                    return false;
                }
                if (!at) {
                    operation_failure = diagnostics::Failure{"missing_dependency", "World material reference is null"};
                    return false;
                }
                return material(std::move(source), *at, slot, operation_failure);
            }
            bool surfaces(std::size_t world, diagnostics::Failure &operation_failure) {
                const auto &memory = root->records;
                const auto &world_layout = memory.configuration_record("GraphicsMap");
                const auto &zone_slots = *world_layout.child("zones");
                const auto &geometry_field = *world_layout.child("geometry");
                const auto &surface_table = *geometry_field.element->child("surfaces");
                const auto &draw_table = *geometry_field.element->child("draws");
                const auto &surface_layout = surface_table.element->layout;
                const auto &draw_layout = draw_table.element->layout;
                const WorldMeshLayout retained_layout{surface_layout.size,
                    draw_layout.size,
                    surface_layout.at("vertex_count"),
                    draw_layout.at("stream_source"),
                    draw_layout.at("layer_count"),
                    draw_layout.at("vertex_count"),
                    draw_layout.at("colour_offset"),
                    draw_layout.at("normal1_offset"),
                    draw_layout.at("normal2_offset"),
                    static_cast<std::uint32_t>(draw_table.element->constants.at("file_stream_source"))};
                const bool legacy_mesh = retained_layout == WorldMeshLayout{};
                const auto &material_table = *geometry_field.element->child("material_table");
                const auto table = world + geometry_field.offset;
                qcodex::asset_readers::ff24::native::ByteSpan header;
                if (!memory.bytes(table, geometry_field.element->layout.size, header, operation_failure)) {
                    return false;
                }
                std::uint32_t count;
                if (!u32(header, surface_table.count_offset, count, operation_failure)) {
                    return false;
                }
                const auto *ranges = geometry_field.element->child("array_58");
                if (!ranges) {
                    operation_failure = {"invalid_content", "Missing world surface range layout"};
                    return false;
                }
                std::uint32_t range_count, primary_limit;
                std::size_t range_start;
                qcodex::asset_readers::ff24::native::ByteSpan range_rows;
                if (!u32(header, ranges->count_offset, range_count, operation_failure) ||
                    (range_count &&
                        (!array(memory,
                             table + ranges->offset,
                             range_count,
                             ranges->stride,
                             range_start,
                             operation_failure) ||
                            !memory.bytes(range_start,
                                std::size_t(range_count) * ranges->stride,
                                range_rows,
                                operation_failure))) ||
                    !iw_fastfile::world_surface_limit(
                        header, range_rows, ranges->stride, count, primary_limit, operation_failure)) {
                    return false;
                }
                if (primary_limit < count) {
                    result.diagnostics.push_back({"world_surface_placement_unresolved",
                        std::format(
                            "{} of {} source surfaces require separate placement", count - primary_limit, count)});
                }
                std::uint32_t ugb_count;
                if (!u32(header, draw_table.count_offset, ugb_count, operation_failure)) {
                    return false;
                }
                std::uint32_t material_count;
                if (!u32(header, material_table.count_offset, material_count, operation_failure)) {
                    return false;
                }
                std::size_t rows;
                if (!array(
                        memory, table + surface_table.offset, count, surface_table.stride, rows, operation_failure)) {
                    return false;
                }
                std::size_t ugb;
                if (!array(memory, table + draw_table.offset, ugb_count, draw_table.stride, ugb, operation_failure)) {
                    return false;
                }
                std::size_t handles;
                if (!array(memory,
                        table + material_table.offset,
                        material_count,
                        material_table.stride,
                        handles,
                        operation_failure)) {
                    return false;
                }
                for (std::uint32_t n = 0; n < material_count; ++n) {
                    if (!material_handle(root,
                            handles + std::size_t(n) * material_table.stride +
                                material_table.element->child("asset")->offset,
                            n,
                            operation_failure)) {
                        return false;
                    }
                }
                qcodex::asset_readers::ff24::native::ByteSpan read_1;
                if (!memory.bytes(world + world_layout.layout.at("zone_count"), 4, read_1, operation_failure)) {
                    return false;
                }
                std::uint32_t zone_count;
                if (!u32(std::move(read_1), 0, zone_count, operation_failure)) {
                    return false;
                }
                if (zone_count > *zone_slots.fixed_count) {
                    operation_failure =
                        diagnostics::Failure{"invalid_content", "World transient count exceeds its native array"};
                    return false;
                }
                std::map<std::uint32_t, std::optional<ResolvedRecord>> zones;
                for (std::uint32_t n = 0; n < count; ++n) {
                    if ((stop).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    qcodex::asset_readers::ff24::native::ByteSpan row;
                    if (!memory.bytes(rows + std::size_t(n) * surface_table.stride,
                            surface_table.stride,
                            row,
                            operation_failure)) {
                        return false;
                    }
                    std::uint32_t index;
                    if (!u32(row, surface_layout.at("draw_index"), index, operation_failure)) {
                        return false;
                    }
                    if (index >= ugb_count) {
                        operation_failure =
                            diagnostics::Failure{"invalid_content", "World UGB index exceeds its array"};
                        return false;
                    }
                    qcodex::asset_readers::ff24::native::ByteSpan data;
                    if (!memory.bytes(
                            ugb + std::size_t(index) * draw_table.stride, draw_table.stride, data, operation_failure)) {
                        return false;
                    }
                    std::uint32_t zone;
                    if (!u32(data, draw_layout.at("zone"), zone, operation_failure)) {
                        return false;
                    }
                    std::uint32_t slot;
                    if (!u32(row, surface_layout.at("material_index"), slot, operation_failure)) {
                        return false;
                    }
                    if (zone >= zone_count || slot >= material_count) {
                        operation_failure = diagnostics::Failure{
                            "invalid_content", "World surface partition or material is out of range"};
                        return false;
                    }
                    auto found = zones.find(zone);
                    if (found == zones.end()) {
                        ResolvedRecord resolved;
                        diagnostics::Failure source_failure;
                        if (resolve(root,
                                world + zone_slots.offset + zone_slots.element->child("asset")->offset +
                                    std::size_t(zone) * zone_slots.stride,
                                zone_slots.element->child("asset")->kind,
                                memory.root_layout(zone_slots.element->child("asset")->kind).size,
                                resolved,
                                source_failure)) {
                            if (!read_zone_media(resolved.source->records,
                                    resolved.header,
                                    result.medium_boxes,
                                    operation_failure)) {
                                return false;
                            }
                            found = zones.emplace(zone, std::move(resolved)).first;
                        } else {
                            if (!asset::isolatable_content_error(source_failure.code) &&
                                !source_failure.code.starts_with("dependency_index_")) {
                                operation_failure = std::move(source_failure);
                                return false;
                            }
                            result.diagnostics.push_back({source_failure.code,
                                localization::Text(std::format("FF24 world surface partition {}: ", zone)) +
                                    source_failure.message});
                            found = zones.emplace(zone, std::nullopt).first;
                        }
                    }
                    if (!found->second) {
                        continue;
                    }
                    const auto &z = *found->second;
                    const auto &owner = z.source->records;
                    const auto &zone_geometry = *owner.configuration_record("GraphicsZone").child("geometry_arrays");
                    const auto &geometry_arrays = *zone_geometry.element;
                    const auto &vertices_field = *geometry_arrays.child("array_10");
                    const auto &lookup_field = *geometry_arrays.child("array_18");
                    const auto &tables_field = *geometry_arrays.child("array_20");
                    const auto clusters =
                        triangle_cluster_layout(tables_field.element->layout, lookup_field.element->layout);
                    const auto &packed_field = *geometry_arrays.child("array_28");
                    const auto geometry_base = z.header + zone_geometry.offset;
                    qcodex::asset_readers::ff24::native::ByteSpan h;
                    if (!owner.bytes(geometry_base, geometry_arrays.layout.size, h, operation_failure)) {
                        return false;
                    }
                    std::uint32_t read_3;
                    if (!u32(h, vertices_field.count_offset, read_3, operation_failure)) {
                        return false;
                    }
                    std::size_t positions;
                    if (!array(owner,
                            geometry_base + vertices_field.offset,
                            read_3,
                            vertices_field.stride,
                            positions,
                            operation_failure)) {
                        return false;
                    }
                    std::uint32_t read_4;
                    if (!u32(h, lookup_field.count_offset, read_4, operation_failure)) {
                        return false;
                    }
                    std::size_t lookup;
                    if (!array(owner,
                            geometry_base + lookup_field.offset,
                            read_4,
                            lookup_field.stride,
                            lookup,
                            operation_failure)) {
                        return false;
                    }
                    std::uint32_t read_5;
                    if (!u32(h, tables_field.count_offset, read_5, operation_failure)) {
                        return false;
                    }
                    std::size_t tables;
                    if (!array(owner,
                            geometry_base + tables_field.offset,
                            read_5,
                            tables_field.stride,
                            tables,
                            operation_failure)) {
                        return false;
                    }
                    std::uint32_t read_6;
                    if (!u32(h, packed_field.count_offset, read_6, operation_failure)) {
                        return false;
                    }
                    std::size_t packed;
                    if (!array(owner,
                            geometry_base + packed_field.offset,
                            read_6,
                            packed_field.stride,
                            packed,
                            operation_failure)) {
                        return false;
                    }
                    std::uint16_t read_7;
                    if (!u16(row, surface_layout.at("vertex_count"), read_7, operation_failure)) {
                        return false;
                    }
                    const auto vertices = std::uint32_t(read_7);
                    std::uint16_t read_8;
                    if (!u16(row, surface_layout.at("face_count"), read_8, operation_failure)) {
                        return false;
                    }
                    const auto faces = std::uint32_t(read_8);
                    std::uint32_t layers;
                    if (!u32(data, draw_layout.at("layer_count"), layers, operation_failure)) {
                        return false;
                    }
                    if (!vertices || !faces) {
                        continue;
                    }
                    std::uint32_t read_9;
                    if (!u32(data, draw_layout.at("vertex_count"), read_9, operation_failure)) {
                        return false;
                    }
                    if (vertices != read_9) {
                        operation_failure = diagnostics::Failure{
                            "invalid_content", "World surface vertex count differs from its UGB record"};
                        return false;
                    }

                    std::uint32_t xyz;
                    if (!u32(data, draw_layout.at("position_offset"), xyz, operation_failure)) {
                        return false;
                    }
                    std::uint32_t tangent;
                    if (!u32(data, draw_layout.at("tangent_offset"), tangent, operation_failure)) {
                        return false;
                    }
                    std::uint32_t uv;
                    if (!u32(data, draw_layout.at("uv_offset"), uv, operation_failure)) {
                        return false;
                    }
                    std::uint32_t read_10;
                    if (!u32(h, vertices_field.count_offset, read_10, operation_failure)) {
                        return false;
                    }
                    qcodex::asset_readers::ff24::native::ByteSpan vertex_bytes;
                    if (!owner.bytes(positions, read_10, vertex_bytes, operation_failure)) {
                        return false;
                    }
                    if (qcodex::asset_readers::ff24::native::ByteSpan validated_bytes; !model_geometry::range(
                            vertex_bytes, xyz, std::size_t(vertices) * 8, validated_bytes, operation_failure)) {
                        return false;
                    }
                    if (qcodex::asset_readers::ff24::native::ByteSpan validated_bytes; !model_geometry::range(
                            vertex_bytes, tangent, std::size_t(vertices) * 4, validated_bytes, operation_failure)) {
                        return false;
                    }
                    if (layers > vertex_bytes.size() / 8 / vertices) {
                        operation_failure =
                            diagnostics::Failure{"invalid_content", "World UV layers exceed their source"};
                        return false;
                    }
                    if (layers) {
                        qcodex::asset_readers::ff24::native::ByteSpan validation;
                        if (!model_geometry::range(
                                vertex_bytes, uv, std::size_t(vertices) * layers * 8, validation, operation_failure)) {
                            return false;
                        }
                    }
                    std::uint32_t half2_offset, stream_source;
                    if (!u32(data, draw_layout.at("half2_offset"), half2_offset, operation_failure) ||
                        !u32(data, draw_layout.at("stream_source"), stream_source, operation_failure)) {
                        return false;
                    }
                    std::optional<Bytes> ugb84_half2;
                    if (!half2_offset) {
                        // 原 3758470 对 +84=0 不改写；只保留缺流事实，不在文件载荷填 half2(0,1)。
                        ugb84_half2.emplace();
                    } else if (stream_source == retained_layout.file_stream_source) {
                        // 原 3758F90 的 +0x14=FFFF 支从同一 zone vertex 源 +84 取 vertex_count*4。
                        // 3758470 改写为页基址，copy_world_surf_data 再将该字段精确发布到 GPU +84。
                        ByteSpan packed_half2;
                        if (!model_geometry::range(vertex_bytes,
                                half2_offset,
                                std::size_t(vertices) * 4,
                                packed_half2,
                                operation_failure)) {
                            return false;
                        }
                        ugb84_half2.emplace(packed_half2.begin(), packed_half2.end());
                    }
                    asset::MeshData mesh;
                    mesh.surface_index = n;
                    mesh.material_slot = slot;
                    mesh.normals.emplace();
                    mesh.tangents.emplace();
                    if (layers) {
                        mesh.uv_layers.emplace_back();
                    }
                    mesh.positions.reserve(vertices);
                    asset::Vec3 position_bias;
                    float position_scale;
                    if (!f32(data, draw_layout.at("position_scale"), position_scale, operation_failure)) {
                        return false;
                    }
                    for (std::size_t axis = 0; axis < position_bias.size(); ++axis) {
                        if (!f32(data,
                                draw_layout.at("position_bias") + axis * sizeof(float),
                                position_bias[axis],
                                operation_failure)) {
                            return false;
                        }
                    }
                    for (std::size_t v = 0; v < vertices; ++v) {
                        if (!(v % 1024)) {
                            if ((stop).stop_requested()) {
                                operation_failure = diagnostics::cancellation_failure();
                                return false;
                            }
                        }
                        std::uint64_t word;
                        if (!u64(vertex_bytes, xyz + v * 8, word, operation_failure)) {
                            return false;
                        }
                        asset::Vec3 point;
                        for (std::size_t a = 0; a < 3; ++a) {
                            point[a] = float((word >> (a * 21)) & 0x1fffff) * position_scale + position_bias[a];
                        }
                        mesh.positions.push_back(point);
                        std::uint32_t read_13;
                        if (!u32(vertex_bytes, tangent + v * 4, read_13, operation_failure)) {
                            return false;
                        }
                        const auto [normal, frame] = packed_tangent(read_13);
                        mesh.normals->push_back(normal);
                        mesh.tangents->push_back(frame);
                        if (layers) {
                            float read_14;
                            if (!f32(vertex_bytes, uv + v * layers * 8, read_14, operation_failure)) {
                                return false;
                            }
                            float read_15;
                            if (!f32(vertex_bytes, uv + v * layers * 8 + 4, read_15, operation_failure)) {
                                return false;
                            }
                            mesh.uv_layers.front().push_back({read_14, read_15});
                        }
                    }
                    std::uint32_t first_table;
                    if (!u32(row, surface_layout.at("first_table"), first_table, operation_failure)) {
                        return false;
                    }
                    std::uint16_t read_16;
                    if (!u16(row, surface_layout.at("table_count"), read_16, operation_failure)) {
                        return false;
                    }
                    const auto table_count = std::uint32_t(read_16);
                    std::uint32_t first_lookup;
                    if (!u32(row, surface_layout.at("first_lookup"), first_lookup, operation_failure)) {
                        return false;
                    }
                    std::uint32_t first_packed;
                    if (!u32(row, surface_layout.at("first_packed"), first_packed, operation_failure)) {
                        return false;
                    }
                    std::uint32_t read_17;
                    if (!u32(h, tables_field.count_offset, read_17, operation_failure)) {
                        return false;
                    }
                    bool condition_read_23 = static_cast<bool>(first_table > read_17);
                    if (!condition_read_23) {
                        std::uint32_t read_18;
                        if (!u32(h, tables_field.count_offset, read_18, operation_failure)) {
                            return false;
                        }
                        bool condition_read_22 = static_cast<bool>(table_count > read_18 - first_table);
                        if (!condition_read_22) {
                            std::uint32_t read_19;
                            if (!u32(h, lookup_field.count_offset, read_19, operation_failure)) {
                                return false;
                            }
                            bool condition_read_21 = static_cast<bool>(first_lookup > read_19);
                            if (!condition_read_21) {
                                std::uint32_t read_20;
                                if (!u32(h, packed_field.count_offset, read_20, operation_failure)) {
                                    return false;
                                }
                                condition_read_21 = static_cast<bool>(first_packed > read_20);
                            }
                            condition_read_22 = static_cast<bool>(condition_read_21);
                        }
                        condition_read_23 = static_cast<bool>(condition_read_22);
                    }
                    if (condition_read_23) {
                        operation_failure =
                            diagnostics::Failure{"invalid_content", "World index source exceeds partition buffers"};
                        return false;
                    }

                    qcodex::asset_readers::ff24::native::ByteSpan read_24;
                    if (!owner.bytes(tables + std::size_t(first_table) * tables_field.stride,
                            std::size_t(table_count) * tables_field.stride,
                            read_24,
                            operation_failure)) {
                        return false;
                    }
                    std::uint32_t read_25;
                    if (!u32(h, lookup_field.count_offset, read_25, operation_failure)) {
                        return false;
                    }
                    qcodex::asset_readers::ff24::native::ByteSpan read_26;
                    if (!owner.bytes(lookup + std::size_t(first_lookup) * lookup_field.stride,
                            std::size_t(read_25 - first_lookup) * lookup_field.stride,
                            read_26,
                            operation_failure)) {
                        return false;
                    }
                    std::uint32_t read_27;
                    if (!u32(h, packed_field.count_offset, read_27, operation_failure)) {
                        return false;
                    }
                    qcodex::asset_readers::ff24::native::ByteSpan read_28;
                    if (!owner.bytes(packed + first_packed, read_27 - first_packed, read_28, operation_failure)) {
                        return false;
                    }
                    std::vector<std::array<std::uint32_t, 3>> read_29;
                    if (!triangle_clusters(std::move(read_24),
                            std::move(read_26),
                            std::move(read_28),
                            clusters,
                            faces,
                            vertices,
                            read_29,
                            operation_failure,
                            stop)) {
                        return false;
                    }
                    mesh.triangles = std::move(read_29);
                    std::optional<WorldSourceReference> layer_source;
                    std::optional<Bytes> packed_colour, packed_normal1, packed_normal2;
                    if (world_reference && world_reference->source &&
                        stream_source == retained_layout.file_stream_source && layers >= 1 && layers <= 3) {
                        // 单 UV 表面也可能由请求 0 消费颜色高字节。按同一 zone 的真实偏移保留颜色。
                        const auto retain_layer_plane = [&](std::size_t field, std::optional<Bytes> &output) {
                            std::uint32_t offset;
                            if (!u32(data, field, offset, operation_failure)) {
                                return false;
                            }
                            if (!offset) {
                                output.emplace();
                                return true;
                            }
                            ByteSpan source_bytes;
                            if (!model_geometry::range(
                                    vertex_bytes, offset, std::size_t(vertices) * 4, source_bytes, operation_failure)) {
                                return false;
                            }
                            output.emplace(source_bytes.begin(), source_bytes.end());
                            return true;
                        };
                        if (!retain_layer_plane(retained_layout.colour, packed_colour) ||
                            (layers >= 2 && !retain_layer_plane(retained_layout.normal1, packed_normal1)) ||
                            (layers == 3 && !retain_layer_plane(retained_layout.normal2, packed_normal2))) {
                            return false;
                        }
                        layer_source = world_reference->source;
                    }
                    WorldMeshSnapshot snapshot{Bytes(row.begin(), row.end()),
                        Bytes(data.begin(), data.end()),
                        layers ? Bytes(vertex_bytes.begin() + uv,
                                     vertex_bytes.begin() + uv + std::size_t(vertices) * layers * 8)
                               : Bytes{},
                        world_reference ? std::optional(world_reference->policy) : std::nullopt,
                        std::move(ugb84_half2),
                        std::move(layer_source),
                        std::move(packed_colour),
                        std::move(packed_normal1),
                        std::move(packed_normal2)};
                    Bytes wire;
                    const auto error = legacy_mesh
                        ? glz::write_cbor(snapshot, wire)
                        : glz::write_cbor(WorldMeshSnapshotV2{std::move(snapshot), retained_layout}, wire);
                    if (error) {
                        operation_failure = diagnostics::Failure{"invalid_content", glz::format_error(error, wire)};
                        return false;
                    }
                    mesh.payload = {"native", "ff24.world_mesh", legacy_mesh ? 1u : 2u, std::move(wire)};
                    if (!mesh.validate(operation_failure)) {
                        return false;
                    }

                    const auto id = static_cast<std::uint32_t>(result.meshes.size());
                    result.meshes.push_back(std::move(mesh));
                    if (n < primary_limit) {
                        result.instances.push_back({id, zone, identity()});
                    }
                }
                for (std::uint32_t zone = 0; zone < zone_count; ++zone) {
                    result.partitions.push_back({"Partition " + std::to_string(zone), {}});
                }

                return true;
            }
            bool model(ResolvedRecord record,
                std::uint32_t table_index,
                std::uint32_t &operation_output,
                diagnostics::Failure &operation_failure) {
                const auto identity = std::pair{record.source->anchor.source_id, record.header};
                if (const auto found = model_slots.find(identity); found != model_slots.end()) {
                    if (retained_model_tables.emplace(found->second, table_index).second) {
                        const auto &model = result.models[found->second];
                        for (std::uint32_t level = 0; level < model.lods.size(); ++level) {
                            for (const auto mesh_index : model.lods[level].meshes) {
                                auto mesh = result.meshes[mesh_index];
                                if (!retain_surface_source(mesh, record, table_index, level, operation_failure)) {
                                    return false;
                                }
                                result.meshes.replace(mesh_index, std::move(mesh));
                            }
                        }
                    }
                    operation_output = found->second;
                    return true;
                }
                const auto &memory = record.source->records;
                qcodex::asset_readers::ff24::native::ByteSpan header;
                const auto &model_layouts = memory.model_layouts();
                const auto &layout = model_layouts.model;
                const auto lod_stride = model_layouts.lod.size;
                const auto material_stride = model_layouts.model_child("materials").stride;
                if (!memory.bytes(record.header, layout.size, header, operation_failure)) {
                    return false;
                }
                const auto lod_count = header[layout.count_at("lods")];
                asset::SceneModel model;
                // Preview projection reference, not an inferred native camera constant.
                model.reference_vertical_fov_radians = std::numbers::pi_v<float> / 4;
                const auto first_slot = static_cast<std::uint32_t>(result.material_keys.size());
                std::uint16_t material_count;
                std::size_t handles;
                if (!u16(header, layout.count_at("materials"), material_count, operation_failure) ||
                    !array(memory,
                        record.header + layout.at("materials"),
                        material_count,
                        material_stride,
                        handles,
                        operation_failure)) {
                    return false;
                }
                for (std::uint32_t slot = 0; slot < material_count; ++slot) {
                    if (!material_handle(record.source,
                            handles + std::size_t(slot) * material_stride,
                            first_slot + slot,
                            operation_failure)) {
                        return false;
                    }
                }
                std::size_t lods;
                if (!array(memory, record.header + layout.at("lods"), lod_count, lod_stride, lods, operation_failure)) {
                    return false;
                }
                for (std::uint32_t level = 0; level < lod_count; ++level) {
                    if ((stop).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    asset::ModelGeometry geometry;
                    if (!scene_model(record.source,
                            record.header,
                            level,
                            dependencies,
                            streams,
                            installation,
                            decoder,
                            geometry,
                            operation_failure,
                            stop,
                            world_reference && world_reference->smodel_source.has_value(),
                            world_reference && world_reference->file_pose.has_value())) {
                        return false;
                    }
                    asset::SceneModelLod lod;
                    // The verified distance selector reads LodDistance[clamp(level,0,2)].
                    qcodex::asset_readers::ff24::native::ByteSpan read_2;
                    if (!memory.bytes(lods + std::size_t(level) * lod_stride, lod_stride, read_2, operation_failure)) {
                        return false;
                    }
                    float read_3;
                    constexpr std::array distances{"distance_0", "distance_1", "distance_2"};
                    const auto distance =
                        model_layouts.lod.at(distances[std::min<std::size_t>(level, distances.size() - 1)]);
                    if (!f32(read_2, distance, read_3, operation_failure)) {
                        return false;
                    }
                    lod.max_distance = read_3;
                    for (auto &mesh : geometry.meshes) {
                        if (world_reference) {
                            // geometry 是本次 scene_model 的值输出；只改本地 payload，不写共享 source/cache 或原字段。
                            model_geometry::SurfaceSnapshot snapshot;
                            if (!model_geometry::mesh_record(mesh, snapshot, operation_failure)) {
                                return false;
                            }
                            snapshot.world_material_policy = world_reference->policy;
                            snapshot.world_vertex_material_policy = world_reference->vertex_material;
                            snapshot.world_file_pose_policy = world_reference->file_pose;
                            native::Bytes encoded;
                            if (const auto error = glz::write_cbor(snapshot, encoded)) {
                                operation_failure = {"invalid_content", glz::format_error(error, encoded)};
                                return false;
                            }
                            mesh.payload.bytes = std::move(encoded);
                        }
                        if (!retain_surface_source(mesh, record, table_index, level, operation_failure)) {
                            return false;
                        }
                        mesh.skin.reset();
                        mesh.material_slot += first_slot;
                        lod.meshes.push_back(static_cast<std::uint32_t>(result.meshes.size()));
                        result.meshes.push_back(std::move(mesh));
                    }
                    model.lods.push_back(std::move(lod));
                }
                if (model.lods.empty()) {
                    operation_failure =
                        diagnostics::Failure{"geometry_unavailable", "World static model declares no LOD"};
                    return false;
                }
                const auto id = static_cast<std::uint32_t>(result.models.size());
                result.models.push_back(std::move(model));
                model_slots.emplace(identity, id);
                retained_model_tables.emplace(id, table_index);
                operation_output = id;
                return true;
            }
            bool placements(std::size_t world, diagnostics::Failure &operation_failure) {
                const auto &memory = root->records;
                const auto &world_layout = memory.configuration_record("GraphicsMap");
                const auto &placement_field = *world_layout.child("placements");
                const auto &placement = *placement_field.element;
                const auto &model_rows = *placement.child("model_rows");
                const auto &model_slot = *model_rows.element->child("model");
                const auto &collections_field = *placement.child("array_68");
                const auto &collection = collections_field.element->layout;
                const auto &poses_field = *placement.child("array_a8");
                const auto &pose_record = *poses_field.element;
                const WorldPlacementLayout pose_layout{collection.size,
                    collection.at("first_instance"),
                    collection.at("instance_count"),
                    collection.at("model_index"),
                    pose_record.layout.size,
                    pose_record.layout.at("position"),
                    pose_record.layout.at("quaternion"),
                    pose_record.layout.at("scale"),
                    static_cast<std::uint32_t>(pose_record.constants.at("position_divisor"))};
                const bool legacy_pose = pose_layout == WorldPlacementLayout{};
                const auto &source31_metadata = *placement.child("array_50");
                const auto &source31_data = *placement.child("array_c8");
                const auto start = world + placement_field.offset;
                qcodex::asset_readers::ff24::native::ByteSpan h;
                if (!memory.bytes(start, placement.layout.size, h, operation_failure)) {
                    return false;
                }
                std::uint32_t models;
                if (!u32(h, model_rows.count_offset, models, operation_failure)) {
                    return false;
                }
                std::uint32_t collections;
                if (!u32(h, collections_field.count_offset, collections, operation_failure)) {
                    return false;
                }
                std::uint32_t instances;
                if (!u32(h, poses_field.count_offset, instances, operation_failure)) {
                    return false;
                }
                std::size_t model_table;
                if (!array(
                        memory, start + model_rows.offset, models, model_rows.stride, model_table, operation_failure)) {
                    return false;
                }
                std::size_t groups;
                if (!array(memory,
                        start + collections_field.offset,
                        collections,
                        collections_field.stride,
                        groups,
                        operation_failure)) {
                    return false;
                }
                std::size_t poses;
                if (!array(
                        memory, start + poses_field.offset, instances, poses_field.stride, poses, operation_failure)) {
                    return false;
                }
                if (world_reference && world_reference->smodel_source) {
                    std::uint32_t surfaces;
                    std::size_t metadata_at, data_at;
                    if (!u32(h, source31_metadata.count_offset, surfaces, operation_failure) ||
                        !array(memory,
                            start + source31_metadata.offset,
                            surfaces,
                            source31_metadata.stride,
                            metadata_at,
                            operation_failure) ||
                        !array(memory,
                            start + source31_data.offset,
                            surfaces,
                            source31_data.stride,
                            data_at,
                            operation_failure)) {
                        return false;
                    }
                    // 原加载器把声明 stream4 映到物理 stream3。这里仅接受同原 World 的真实文件区间。
                    const auto file_range = [&](std::size_t at, std::size_t size) {
                        return at >= memory.starts[3] && at - memory.starts[3] <= memory.sizes[3] &&
                            size <= memory.sizes[3] - (at - memory.starts[3]);
                    };
                    if (surfaces &&
                        (!file_range(metadata_at, std::size_t(surfaces) * source31_metadata.stride) ||
                            !file_range(data_at, std::size_t(surfaces) * source31_data.stride))) {
                        operation_failure = {
                            "invalid_content", "World Source31 planes lack original file-stream ranges"};
                        return false;
                    }
                    for (std::uint32_t row = 0; row < surfaces; ++row) {
                        native::ByteSpan metadata, data;
                        std::uint16_t model_index;
                        if (!memory.bytes(metadata_at + std::size_t(row) * source31_metadata.stride,
                                source31_metadata.stride,
                                metadata,
                                operation_failure) ||
                            !memory.bytes(data_at + std::size_t(row) * source31_data.stride,
                                source31_data.stride,
                                data,
                                operation_failure) ||
                            !u16(metadata, 0, model_index, operation_failure)) {
                            return false;
                        }
                        if (model_index >= models) {
                            operation_failure = {
                                "invalid_content", "World Source31 metadata exceeds its own model table"};
                            return false;
                        }
                        native::WorldSurfaceSourceRow value{model_index,
                            metadata[2],
                            metadata[3],
                            row,
                            Bytes(metadata.begin(), metadata.end()),
                            Bytes(data.begin(), data.end())};
                        surface_rows[{model_index, metadata[2], metadata[3]}].push_back(std::move(value));
                    }
                }
                const auto partition = static_cast<std::uint32_t>(result.partitions.size());
                result.partitions.push_back({"Static objects", {}});
                std::map<std::uint8_t, std::size_t> collection_flags;
                for (std::uint32_t n = 0; n < collections; ++n) {
                    if ((stop).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    qcodex::asset_readers::ff24::native::ByteSpan row;
                    if (!memory.bytes(groups + std::size_t(n) * collections_field.stride,
                            collections_field.stride,
                            row,
                            operation_failure)) {
                        return false;
                    }
                    std::uint32_t first;
                    if (!u32(row, collection.at("first_instance"), first, operation_failure)) {
                        return false;
                    }
                    std::uint32_t count;
                    if (!u32(row, collection.at("instance_count"), count, operation_failure)) {
                        return false;
                    }
                    std::uint16_t read_1;
                    if (!u16(row, collection.at("model_index"), read_1, operation_failure)) {
                        return false;
                    }
                    const auto model_index = std::uint32_t(read_1);
                    if (model_index >= models || first > instances || count > instances - first) {
                        operation_failure = diagnostics::Failure{
                            "invalid_content", "World static collection exceeds its declared arrays"};
                        return false;
                    }
                    if (row[collection.at("flags")]) {
                        ++collection_flags[row[collection.at("flags")]];
                    }
                    ResolvedRecord record;
                    if (!resolve(root,
                            model_table + std::size_t(model_index) * model_rows.stride + model_slot.offset,
                            model_slot.kind,
                            memory.root_layout(model_slot.kind).size,
                            record,
                            operation_failure)) {
                        return false;
                    }
                    std::uint32_t index;
                    if (!model(record, model_index, index, operation_failure)) {
                        return false;
                    }
                    for (std::uint32_t i = 0; i < count; ++i) {
                        qcodex::asset_readers::ff24::native::ByteSpan source_pose;
                        if (!memory.bytes(poses + std::size_t(first + i) * poses_field.stride,
                                poses_field.stride,
                                source_pose,
                                operation_failure)) {
                            return false;
                        }
                        asset::SceneTransform read_2;
                        if (!world_file_pose(source_pose, pose_layout, read_2, operation_failure)) {
                            return false;
                        }
                        PlacementSnapshot snapshot{
                            Bytes(row.begin(), row.end()), first + i, Bytes(source_pose.begin(), source_pose.end())};
                        if (world_reference && world_reference->file_pose && world_reference->source) {
                            snapshot.file_reference = native::WorldPoseSource{
                                *world_reference->file_pose, *world_reference->source, model_index, instances};
                        }
                        Bytes wire;
                        const auto error = legacy_pose
                            ? glz::write_cbor(snapshot, wire)
                            : glz::write_cbor(WorldPlacementSnapshotV2{std::move(snapshot), pose_layout}, wire);
                        if (error) {
                            operation_failure = diagnostics::Failure{"invalid_content", glz::format_error(error, wire)};
                            return false;
                        }
                        result.model_instances.push_back({index,
                            partition,
                            std::move(read_2),
                            {"native", "ff24.placement", legacy_pose ? 1u : 2u, std::move(wire)}});
                    }
                }
                for (const auto &[flags, count] : collection_flags) {
                    result.diagnostics.push_back({"semantic_unknown",
                        std::to_string(count) + " collections retain native flags " + std::to_string(flags) +
                            "; runtime visibility behavior is not interpreted"});
                }
                if (!result.models.empty()) {
                    result.diagnostics.push_back(
                        {"semantic_unknown", qcodex::localization::message("message.scenes.preview_lod_projection")});
                }

                return true;
            }
        };
    } // namespace
    bool scene_names(const std::shared_ptr<cache::ICache> &memory,
        const source::SourceContext &game,
        std::span<const asset::DisplayNameTarget> targets,
        asset::SourceDisplayNames &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        const catalog::IReferences &references) {
        asset::SourceDisplayNames result;
        roster_names::Cache language_cache;
        for (const auto &target : targets) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            const auto &ref = target.asset;
            if (!scene_available(ref)) {
                continue;
            }
            std::filesystem::path path;
            if (!checked_path(game, ref.source_path, path, operation_failure)) {
                return false;
            }
            std::string name;
            if (!io::encode_path(path.stem(), name, operation_failure)) {
                return false;
            }

            qcodex::asset_readers::ff24::catalog_detail::Occurrence matched_occurrence;
            if (!occurrence(ref, matched_occurrence, operation_failure)) {
                return false;
            }
            if (name_rules::hash(name) != (matched_occurrence.key & name_rules::mask)) {
                continue;
            }

            qcodex::asset_readers::ff24::catalog_detail::SourceLease read_2;
            if (!SourceLease::open(path, read_2, operation_failure, &game, stop) ||
                !read_2.bind_indexed_revision(game, operation_failure, stop)) {
                return false;
            }
            auto lease = std::make_shared<SourceLease>(std::move(read_2));
            if (ref.source_observation) {
                std::optional<std::string> observed;
                if (!lease->observation_key(observed, operation_failure)) {
                    return false;
                }
                if (ref.source_observation != observed) {
                    operation_failure = diagnostics::Failure{"source_changed", "World name source changed"};
                    return false;
                }
            }
            std::string read_3;
            if (!lease->verified_observation_key(read_3, operation_failure, stop)) {
                return false;
            }
            if (read_3 != ref.source_revision) {
                operation_failure = diagnostics::Failure{"source_changed", "World name input changed"};
                return false;
            }
            asset::SourceReceipt receipt;
            receipt.identity = game.identity;
            receipt.adapter_revision = ref.adapter_revision;
            receipt.reader_revision = ref.reader_revision;
            receipt.path = path;
            receipt.format = "ff24-fastfile-iwffa100-v24";
            receipt.input_sha256 = ref.source_revision;
            receipt.components = lease->components();
            std::optional<std::string> read_4;
            if (!lease->observation_key(read_4, operation_failure)) {
                return false;
            }
            receipt.observation_key = read_4;
            receipt.lease = lease;
            asset::OccurrenceDisplayNames entry;
            entry.asset = ref;
            const auto display_key = name_rules::hash("PRESENCE/" + name);
            roster_names::Tables labels;
            if (!roster_names::read(memory,
                    game,
                    ref,
                    references,
                    std::span(&display_key, 1),
                    labels,
                    operation_failure,
                    stop,
                    language_cache)) {
                return false;
            }
            entry.names = labels.lookup(display_key, name);
            entry.internal_name_verified = true;
            result.sources.insert(result.sources.end(), labels.sources.begin(), labels.sources.end());
            result.lookups.insert(result.lookups.end(), labels.lookups.begin(), labels.lookups.end());
            result.entries.push_back(std::move(entry));
            result.sources.push_back(std::move(receipt));
            if (!lease->verify(operation_failure)) {
                return false;
            }
        }
        operation_output = std::move(result);
        return true;
    }
    bool scene_available(const asset::AssetRef &ref) {
        qcodex::asset_readers::ff24::catalog_detail::Occurrence parsed_value;
        diagnostics::Failure parsed_failure;
        const bool parsed = occurrence(ref, parsed_value, parsed_failure);
        return parsed && parsed_value.kind == 50;
    }
    bool world_reference_material_request(asset::ProviderPayload &output, diagnostics::Failure &failure) {
        native::WorldMaterialReference reference{std::string(native::world_material_reference_policy),
            std::string(native::world_absent_colour_reference_policy),
            std::string(native::world_smodel_source_reference_policy),
            std::nullopt,
            std::string(native::world_file_pose_reference_policy)};
        native::Bytes bytes;
        if (const auto error = glz::write_cbor(reference, bytes)) {
            failure = {"invalid_content", glz::format_error(error, bytes)};
            return false;
        }
        output = {"native", "ff24.world-reference-material-request", 3, std::move(bytes)};
        return true;
    }
    bool scene(const std::shared_ptr<cache::ICache> &cpu_cache,
        const source::SourceContext &installation,
        const asset::AssetRef &ref,
        const asset::SceneReadOptions &options,
        asset::SourceScene &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        const catalog::IReferences *references,
        const material::IProgramInputsResolver &inputs,
        const native::CdnStore &cdn,
        const std::optional<asset::ProviderPayload> &reference_material_request) try {
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (!scene_available(ref)) {
            operation_failure = diagnostics::Failure{"unsupported_asset", "Occurrence is not an FF24 world"};
            return false;
        }
        std::optional<native::WorldMaterialReference> world_reference;
        if (reference_material_request) {
            const auto &payload = *reference_material_request;
            if (payload.provider_id != "native" || payload.format != "ff24.world-reference-material-request" ||
                (payload.version != 1 && payload.version != 2 && payload.version != 3)) {
                operation_failure = {"invalid_content", "Unknown FF24 World reference material request"};
                return false;
            }
            native::WorldMaterialReference reference;
            constexpr glz::opts read_options{
                .format = glz::CBOR, .error_on_unknown_keys = true, .error_on_missing_keys = true};
            const auto error = glz::read<read_options>(reference, payload.bytes);
            if (error || error.count != payload.bytes.size() ||
                reference.policy != native::world_material_reference_policy ||
                (reference.vertex_material &&
                    *reference.vertex_material != native::world_absent_colour_reference_policy) ||
                reference.source || (payload.version == 1 && reference.smodel_source) ||
                (payload.version >= 2 && reference.smodel_source != native::world_smodel_source_reference_policy) ||
                (payload.version < 3 && reference.file_pose) ||
                (payload.version == 3 && reference.file_pose != native::world_file_pose_reference_policy)) {
                operation_failure = {"invalid_content", "Invalid FF24 World reference material request"};
                return false;
            }
            if (reference.smodel_source) {
                std::string source_path;
                if (!io::encode_path(ref.source_path, source_path, operation_failure)) {
                    return false;
                }
                reference.source = native::WorldSourceReference{ref.identity.provider_id,
                    ref.identity.family_id,
                    ref.identity.format_version,
                    ref.adapter_revision,
                    ref.reader_revision,
                    ref.catalog_id,
                    ref.source_id,
                    ref.asset_id,
                    std::move(source_path),
                    ref.source_revision,
                    ref.type_id,
                    ref.source_generation,
                    ref.ordinal,
                    ref.source_observation,
                    ref.native_key,
                    ref.object_key,
                    ref.payload};
            }
            world_reference = std::move(reference);
        }
        qcodex::compression::Oodle decoder;
        if (!compression::Oodle::open(decoder, operation_failure, stop)) {
            return false;
        }
        std::shared_ptr<const qcodex::asset_readers::ff24::catalog_detail::LoadedSource> root;
        if (!load_records(cpu_cache, installation, ref, decoder, root, operation_failure, stop)) {
            return false;
        }
        asset::SourceScene result;
        static_cast<asset::SourceReceipt &>(result) = root->receipt;
        result.asset = ref;
        auto lease = std::make_shared<ContentLease>();
        lease->sources.push_back(root->receipt.lease);
        std::shared_ptr<native::Streams> streams;
        native::ShaderPrograms programs(
            [&](std::uint64_t key,
                std::size_t size,
                native::StreamData &operation_output,
                diagnostics::Failure &operation_failure) -> bool {
            if (!streams) {
                qcodex::asset_readers::ff24::native::Streams read_1;
                if (!native::Streams::open(installation.dependency_root, read_1, operation_failure, stop)) {
                    return false;
                }
                streams = std::make_shared<native::Streams>(std::move(read_1));
            }
            qcodex::asset_readers::ff24::native::StreamData read_2;
            if (!streams->read(key, size, decoder, read_2, operation_failure, stop)) {
                return false;
            }
            operation_output = std::move(read_2);
            return true;
        },
            stop);
        Dependencies dependencies(cpu_cache, installation, references, decoder, stop);
        asset::MaterialReadOptions read;
        read.shaders = !options.native_fields;
        read.native_fields = options.native_fields;
        read.images = options.images;

        read.stream_progress = options.stream_progress;
        read.all_images = options.all_images;
        MaterialReader materials(installation,
            result,
            read,
            cdn,
            decoder,
            streams,
            *lease,
            dependencies,
            programs,
            stop,
            options.image_options,
            options.native_fields ? MaterialReadPurpose::map_fields : MaterialReadPurpose::preview,
            world_reference);
        SceneReader reader{installation, stop, decoder, dependencies, streams, root};
        reader.world_reference = world_reference;
        // Native CoD coordinates are inches; see docs/preview-capture.md (source scale).
        reader.result.source_units_per_meter = 1.f / .0254f;
        reader.result.source_up_axis = asset::SourceUpAxis::positive_z;
        qcodex::asset_readers::ff24::catalog_detail::Occurrence read_1;
        if (!occurrence(ref, read_1, operation_failure)) {
            return false;
        }
        reader.result.logical_key = std::format("{:016x}", std::move(read_1).key);
        std::size_t header;
        if (!root->header(ref, header, operation_failure)) {
            return false;
        }
        if (!reader.surfaces(header, operation_failure)) {
            return false;
        }

        if (!reader.placements(header, operation_failure)) {
            return false;
        }

        if (options.materials || options.images || options.shaders || options.inspect_materials) {
            for (std::uint32_t slot = 0; slot < reader.material_sources.size(); ++slot) {
                const auto &[source, at] = reader.material_sources[slot];
                asset::ModelMaterialBinding binding;
                binding.slot = slot;
                if (diagnostics::Failure attempt_1_failure; ![&]() -> bool {
                    std::uint32_t read_1;
                    if (!materials.read(source, at, read_1, attempt_1_failure)) {
                        return false;
                    }
                    binding.material = read_1;
                    return true;
                }()) {
                    const auto &e = attempt_1_failure;
                    if (e.code != "ambiguous_dependency" && e.code != "semantic_unknown" &&
                        e.code != "missing_dependency" && e.code != "dependency_index_pending" &&
                        e.code != "dependency_index_incomplete" && e.code != "dependency_index_stale") {
                        operation_failure = diagnostics::Failure(e);
                        return false;
                    }
                    binding.diagnostic = asset::DataDiagnostic{e.code, e.message};
                }

                materials.appearance().model_slots.push_back(std::move(binding));
            }
            if (!materials.prepare_meshes(reader.result.meshes, operation_failure, &inputs, &reader.result)) {
                return false;
            }

            asset::AppearanceData read_2;
            if (!materials.take(read_2, operation_failure, options.inspect_materials)) {
                return false;
            }
            if (options.native_fields && !native::material_export_fields(read_2, operation_failure, stop)) {
                return false;
            }
            if (options.native_fields) {
                for (unsigned i = 0; i < read_2.materials.size(); ++i) {
                    auto &m = read_2.materials[i];
                    const auto unique_image = [&](unsigned resource) {
                        std::optional<unsigned> image;
                        for (const auto &slot : m.texture_slots) {
                            if (std::ranges::find(slot.resources, resource) != slot.resources.end()) {
                                if (!slot.image || (image && image != slot.image)) {
                                    return std::optional<unsigned>{};
                                }
                                image = slot.image;
                            }
                        }
                        return image;
                    };
                    m.base_color = unique_image(0);
                    // R12 仅在 C0.x 启用覆盖时作为静态剪裁近似。
                    if (m.constants.size() == 1 && !m.constants.front().bytes.empty() &&
                        (m.constants.front().bytes[0] & 128)) {
                        if (auto mask = unique_image(12)) {
                            result.coverage_images.emplace(i, *mask);
                        }
                    }
                }
            }
            result.appearance = std::move(read_2);
        }
        result.scene = std::move(reader.result);
        // CL21776036 0575e70b / 0575e7bc。VS 和 PS 从 b3[22].w 读取世界烘焙尺度，与曝光分开。
        const auto &map_layout = root->records.configuration_record("GraphicsMap");
        native::ByteSpan scale_bytes;
        float baked_scale;
        if (!root->records.bytes(
                header + map_layout.layout.at("baked_light_scale"), 4, scale_bytes, operation_failure) ||
            !model_geometry::f32(scale_bytes, 0, baked_scale, operation_failure)) {
            return false;
        }
        if (std::isfinite(baked_scale) && baked_scale > 0.f) {
            result.scene.baked_light_scale = baked_scale;
        }
        asset::SceneFallbackProbes probes;
        diagnostics::Failure fallback_failure;
        if (read_world_fallback_probes(root->records, header, probes, fallback_failure)) {
            result.scene.fallback_probes = std::move(probes);
        } else {
            if (!asset::isolatable_content_error(fallback_failure.code)) {
                operation_failure = std::move(fallback_failure);
                return false;
            }
            result.scene.diagnostics.push_back(
                {fallback_failure.code, localization::Text("FF24 World fallback probe: ") + fallback_failure.message});
        }
        const auto resolve_zone = [&](std::size_t slot, ResolvedRecord &zone, diagnostics::Failure &failure) {
            return reader.resolve(root, slot, 51, root->records.root_layout(51).size, zone, failure);
        };
        if (references && options.static_decals) {
            diagnostics::Failure decal_failure;
            if (!read_world_decals(installation,
                    decoder,
                    *root,
                    header,
                    ref,
                    resolve_zone,
                    *references,
                    cdn,
                    result,
                    *lease,
                    decal_failure,
                    stop) &&
                !asset::isolatable_content_error(decal_failure.code) &&
                !decal_failure.code.starts_with("dependency_index_")) {
                operation_failure = std::move(decal_failure);
                return false;
            }
            if (!decal_failure.code.empty()) {
                result.scene.diagnostics.push_back(
                    {decal_failure.code, localization::Text("FF24 static decal inputs: ") + decal_failure.message});
            }
        }
        if (references && !options.native_fields) {
            diagnostics::Failure light_failure;
            if (!read_world_lighting(*root,
                    installation,
                    decoder,
                    streams,
                    ref,
                    header,
                    read_1.key,
                    *references,
                    result,
                    light_failure,
                    stop)) {
                if (!asset::isolatable_content_error(light_failure.code) &&
                    !light_failure.code.starts_with("dependency_index_")) {
                    operation_failure = std::move(light_failure);
                    return false;
                }
                result.scene.diagnostics.push_back(
                    {light_failure.code, localization::Text("FF24 map lighting: ") + light_failure.message});
            }
            const auto save_environment_failure = [&](diagnostics::Failure failure, std::string_view context) {
                if (!asset::isolatable_content_error(failure.code) && !failure.code.starts_with("dependency_index_")) {
                    operation_failure = std::move(failure);
                    return false;
                }
                result.scene.diagnostics.push_back({failure.code, localization::Text(context) + failure.message});
                return true;
            };
            diagnostics::Failure sky_irradiance_failure;
            if (!read_world_sky_irradiance(cpu_cache,
                    installation,
                    *root,
                    header,
                    ref,
                    *references,
                    cdn,
                    result,
                    *lease,
                    sky_irradiance_failure,
                    stop)) {
                if (sky_irradiance_failure.code == "unsupported_image_format") {
                    result.scene.diagnostics.push_back({sky_irradiance_failure.code,
                        localization::Text("FF24 World sky irradiance: ") + sky_irradiance_failure.message});
                } else if (!save_environment_failure(
                               std::move(sky_irradiance_failure), "FF24 World sky irradiance: ")) {
                    return false;
                }
            }
            diagnostics::Failure cloud_failure;
            if (!read_world_cloud_shape(
                    installation, *root, ref, *references, cdn, decoder, result, *lease, cloud_failure, stop) &&
                !save_environment_failure(std::move(cloud_failure), "FF24 map cloud shape: ")) {
                return false;
            }
            std::string stem;
            if (!io::encode_path(ref.source_path.stem(), stem, operation_failure)) {
                return false;
            }
            if (name_rules::hash(stem) == read_1.key) {
                const auto vision_key = name_rules::hash(std::format("vision/{}.vision", stem));
                ReferenceCandidates candidates(*root, ref, *references, stop);
                const catalog::CatalogEntry *vision = nullptr;
                diagnostics::Failure vision_failure;
                std::string vision_text;
                if (!find_local_companion(candidates, ref, vision_key, 68, vision, vision_failure) ||
                    (vision && !read_vision_text(*root, vision->ref, vision_text, vision_failure, stop))) {
                    if (!save_environment_failure(std::move(vision_failure), "FF24 map vision: ")) {
                        return false;
                    }
                } else if (vision) {
                    diagnostics::Failure curve_failure;
                    if (!read_exposure_curve(
                            vision_text, vision->ref, result.scene.exposure_curve, curve_failure, stop)) {
                        if (!save_environment_failure(std::move(curve_failure), "FF24 map exposure: ")) {
                            return false;
                        }
                    } else if (result.scene.exposure_curve &&
                        std::ranges::find(result.dependencies, vision->ref) == result.dependencies.end()) {
                        result.dependencies.push_back(vision->ref);
                    }
                    asset::SceneVeil veil;
                    veil.configuration = vision->ref;
                    diagnostics::Failure veil_failure;
                    if (iw_fastfile::read_vision_veil(vision_text, veil, veil_failure, stop)) {
                        if (std::ranges::find(result.dependencies, vision->ref) == result.dependencies.end()) {
                            result.dependencies.push_back(vision->ref);
                        }
                        result.scene.veil = std::move(veil);
                    } else if (!save_environment_failure(std::move(veil_failure), "FF24 map veil: ")) {
                        return false;
                    }
                    asset::SceneLocalExposure local_exposure;
                    local_exposure.configuration = vision->ref;
                    // 原 Tonemap 在生成乘数后插值权重；普通质量选择默认为 Legacy。
                    local_exposure.blend = asset::SceneLocalExposureBlend::linear_multiplier;
                    // FF24 054cf443–054cf630：普通模式 0 对原对数亮度图做三层采样并回到全分辨率。
                    local_exposure.pyramid_guide = true;
                    diagnostics::Failure exposure_failure;
                    if (iw_fastfile::read_vision_local_exposure(vision_text, local_exposure, exposure_failure, stop)) {
                        if (std::ranges::find(result.dependencies, vision->ref) == result.dependencies.end()) {
                            result.dependencies.push_back(vision->ref);
                        }
                        result.scene.local_exposure = std::move(local_exposure);
                    } else if (!save_environment_failure(std::move(exposure_failure), "FF24 map local exposure: ")) {
                        return false;
                    }
                    if (result.scene.cloud_shape) {
                        // 054218f0–f6、0571cc38–3f、0571f9dc–e3、0354e225–36：
                        // 原 Vision +0x590 经 refdef +0xe84 和 compact +0x1c4 进入云 cb0[2].x。
                        std::optional<float> authored;
                        diagnostics::Failure gain_failure;
                        if (iw_fastfile::read_vision_cloud_probe_gain(vision_text, authored, gain_failure, stop)) {
                            auto &gain = result.scene.cloud_probe_gain.emplace();
                            gain.configuration = vision->ref;
                            gain.gain = authored.value_or(1.f);
                            gain.authored = authored.has_value();
                            if (std::ranges::find(result.dependencies, vision->ref) == result.dependencies.end()) {
                                result.dependencies.push_back(vision->ref);
                            }
                            if (result.scene.cloud_shape->rgb_noise && result.scene.fallback_probes) {
                                std::optional<asset::AssetRef> partition;
                                std::optional<float> phase;
                                diagnostics::Failure ambient_failure;
                                if (!read_cloud_world_probe_partition(root->records,
                                        header,
                                        candidates,
                                        *result.scene.fallback_probes,
                                        partition,
                                        ambient_failure) ||
                                    (partition &&
                                        !iw_fastfile::read_vision_scalar(
                                            vision_text, 0x509dc618c2d756d5ull, -1, 1, phase, ambient_failure, stop))) {
                                    if (!save_environment_failure(
                                            std::move(ambient_failure), "FF24 cloud World fallback probe: ")) {
                                        return false;
                                    }
                                } else if (partition) {
                                    // Vision +0x74 → 05421885 → 0571cc09 → 0571f3ca → 0571e9ae → b3[428].z。
                                    gain.camera_phase = phase.value_or(.15f);
                                    if (std::ranges::find(result.dependencies, *partition) ==
                                        result.dependencies.end()) {
                                        result.dependencies.push_back(*partition);
                                    }
                                    gain.world_fallback_partition = std::move(partition);
                                }
                            }
                        } else if (!save_environment_failure(
                                       std::move(gain_failure), "FF24 cloud probe Vision input: ")) {
                            return false;
                        }
                        diagnostics::Failure direct_failure;
                        if (!read_cloud_direct_light(cpu_cache,
                                installation,
                                *root,
                                vision->ref,
                                vision_text,
                                candidates,
                                *references,
                                cdn,
                                result,
                                *lease,
                                direct_failure,
                                stop) &&
                            !save_environment_failure(std::move(direct_failure), "FF24 cloud directional light: ")) {
                            return false;
                        }
                    }
                    diagnostics::Failure grade_failure;
                    if (!read_world_color_grade(cpu_cache,
                            installation,
                            *root,
                            ref,
                            vision->ref,
                            vision_text,
                            *references,
                            cdn,
                            result,
                            *lease,
                            grade_failure,
                            stop) &&
                        !save_environment_failure(std::move(grade_failure), "FF24 map color grade: ")) {
                        return false;
                    }
                    diagnostics::Failure fog_failure;
                    if (!read_world_atmospheric_fog(cpu_cache,
                            installation,
                            *root,
                            ref,
                            vision->ref,
                            vision_key,
                            vision_text,
                            true,
                            candidates,
                            *references,
                            cdn,
                            result,
                            *lease,
                            fog_failure,
                            stop) &&
                        !save_environment_failure(std::move(fog_failure), "FF24 map atmospheric fog: ")) {
                        return false;
                    }
                }
                if (!read_world_atmospheric_fog_states(cpu_cache,
                        installation,
                        *root,
                        ref,
                        vision_key,
                        candidates,
                        *references,
                        cdn,
                        result,
                        *lease,
                        operation_failure,
                        stop)) {
                    return false;
                }
            }
            diagnostics::Failure weather_failure;
            if (!read_world_projected_weather(installation,
                    *root,
                    ref,
                    header,
                    *references,
                    cdn,
                    decoder,
                    dependencies,
                    result,
                    *lease,
                    weather_failure,
                    stop) &&
                !save_environment_failure(std::move(weather_failure), "FF24 projected weather: ")) {
                return false;
            }
            auto sky_options = read;
            sky_options.images = false;
            MaterialReader sky_materials(installation,
                result,
                sky_options,
                cdn,
                decoder,
                streams,
                *lease,
                dependencies,
                programs,
                stop,
                options.image_options);
            diagnostics::Failure sky_failure;
            if (!read_world_sky(cpu_cache,
                    installation,
                    root,
                    ref,
                    read_1.key,
                    *references,
                    cdn,
                    sky_materials,
                    options.image_options,
                    result,
                    *lease,
                    sky_failure,
                    stop)) {
                if (!asset::isolatable_content_error(sky_failure.code) &&
                    !sky_failure.code.starts_with("dependency_index_")) {
                    operation_failure = std::move(sky_failure);
                    return false;
                }
                result.scene.sky_issue = asset::DataDiagnostic{sky_failure.code, sky_failure.message};
            }
            diagnostics::Failure water_failure;
            if (!read_world_water(cpu_cache,
                    installation,
                    *root,
                    header,
                    ref,
                    read_1.key,
                    *references,
                    cdn,
                    result,
                    *lease,
                    water_failure,
                    stop)) {
                if (!asset::isolatable_content_error(water_failure.code) &&
                    !water_failure.code.starts_with("dependency_index_")) {
                    operation_failure = std::move(water_failure);
                    return false;
                }
                result.scene.diagnostics.push_back(
                    {water_failure.code, localization::Text("FF24 water coverage: ") + water_failure.message});
            }
            diagnostics::Failure reflection_failure;
            if (!read_world_reflection_probes(cpu_cache,
                    installation,
                    *root,
                    header,
                    ref,
                    *references,
                    dependencies,
                    resolve_zone,
                    cdn,
                    decoder,
                    result,
                    *lease,
                    reflection_failure,
                    stop) &&
                !save_environment_failure(std::move(reflection_failure), "FF24 reflection probes: ")) {
                return false;
            }
            diagnostics::Failure water_shadow_failure;
            if (!read_world_water_sun_depth(*root, header, ref, *references, resolve_zone, result,
                    water_shadow_failure, stop) &&
                !save_environment_failure(std::move(water_shadow_failure), "FF24 water sun shadow: ")) {
                return false;
            }
            diagnostics::Failure baked_failure;
            if (!read_world_baked_lighting(
                    *root, header, ref, *references, resolve_zone, result, baked_failure, stop)) {
                if (!asset::isolatable_content_error(baked_failure.code) &&
                    !baked_failure.code.starts_with("dependency_index_")) {
                    operation_failure = std::move(baked_failure);
                    return false;
                }
                result.scene.diagnostics.push_back(
                    {baked_failure.code, localization::Text("FF24 baked lighting inputs: ") + baked_failure.message});
            }
            diagnostics::Failure lightmap_failure;
            if (!read_world_surface_lightmaps(
                    *root, header, ref, *references, resolve_zone, result, lightmap_failure, stop) &&
                !save_environment_failure(std::move(lightmap_failure), "FF24 surface lightmap: ")) {
                return false;
            }
        }
        if (!result.scene.validate(operation_failure)) {
            return false;
        }

        for (const auto &[id, observed] : dependencies.observations()) {
            if (std::ranges::find(result.dependencies, observed.ref) == result.dependencies.end()) {
                result.dependencies.push_back(observed.ref);
            }
            if (!source_components(result, observed.receipt, operation_failure)) {
                return false;
            }

            lease->sources.push_back(observed.receipt.lease);
        }
        lease->streams = streams;
        if (!stream_components(result, *lease, operation_failure)) {
            return false;
        }

        result.lease = lease;
        if (!lease->verify(operation_failure)) {
            return false;
        }

        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        operation_output = std::move(result);
        return true;

    } catch (const std::system_error &e) {
        operation_failure = diagnostics::Failure{"io_error", io::error_message(e.code())};
        return false;

    } catch (const std::bad_alloc &) {
        operation_failure =
            diagnostics::Failure{"resource_limit", qcodex::localization::message("message.scenes.allocation_failed")};
        return false;
    }
} // namespace qcodex::asset_readers::ff24::catalog_detail
