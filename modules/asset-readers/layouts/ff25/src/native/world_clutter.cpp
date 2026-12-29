#include "world_clutter.hpp"
#include "world.hpp"
#include "world_height.hpp"
#include "world_source.hpp"
#include "geometry.hpp"
#include "instance_pose.hpp"
#include "model_record.hpp"
#include <qcodex/io/path.hpp>
#include <qcodex/serialization/cbor.hpp>
#include <cmath>
#include <format>

namespace qcodex::asset_readers::ff25::native::clutter_archive {
    /** @brief 来源身份与原始根；不序列化进程指针或借用lease。 */
    struct Input {
        instance_pose::PlacementSourceIdentity identity;
        std::string path, input_revision;
        std::vector<asset::SourceComponent> components;
        std::optional<asset::AssetRef> reference;
        serialization::Binary root;
    };
    /** @brief 实际读取的Header40资源；bytes保留声明的完整上传字节和padding。 */
    struct Resource {
        serialization::Binary header, metadata, bytes;
        std::uint32_t width = 0, height = 0, pitch = 0;
    };
    struct Surface {
        std::uint32_t index = 0, resource = 0;
        serialization::Binary row, layers, counts;
    };
    struct Collection {
        std::uint32_t index = 0, declaration = 0;
        serialization::Binary row, model_row, clutter_row;
    };
    /** @brief 一个实际查询的quadtree节点及其已解析资源；别名层级单独保留。 */
    struct HeightBinding {
        std::uint32_t node = 0, source_node = 0, level = 0, resource = 0;
    };
    /** @brief 同分区共享的文件输入；高度选择为最高声明页，不表示运行时驻留/可见性。 */
    struct Sources {
        std::string height_policy = "highest_declared_page";
        Input terrain, vhm;
        serialization::Binary bank, points, height_nodes;
        std::vector<Surface> surfaces;
        std::vector<Collection> collections;
        std::vector<Resource> resources;
        std::vector<HeightBinding> height_bindings;
    };
    /** @brief 文件密度候选生成的量化姿态；tile/point是源索引，不是GPU atomic分配序号。 */
    struct Placement {
        std::uint64_t world_key = 0, model_key = 0;
        std::uint32_t collection = 0, surface = 0, layer = 0, tile_x = 0, tile_y = 0, point = 0;
        std::uint32_t height_resource = 0, height_node = 0, height_level = 0;
        serialization::Binary source_point, generated_pose;
    };
}

namespace qcodex::asset_readers::ff25::native {
    namespace {
        using fastfile::Bytes;
        using fastfile::ByteSpan;
        using fastfile::PackageGraph;
        using fastfile::zone::View;
        using namespace geometry;
        bool reject(diagnostics::Failure &failure, const char *code, std::string message) {
            failure = {code, std::move(message)};
            return false;
        }
        bool field(const PackageGraph &graph,
            View parent,
            std::size_t slot,
            std::size_t bytes,
            View &view,
            ByteSpan &output,
            diagnostics::Failure &failure) {
            std::optional<View> target;
            if (!graph.resolve(parent, slot, target, failure)) {
                return false;
            }
            if (!target) {
                return reject(failure, "input_missing", std::format("Clutter source field {:x} is absent", slot));
            }
            return graph.subview(*target, 0, bytes, view, failure) && graph.bytes(view, output, failure);
        }
        bool source_input(
            const PackageGraph &graph, View view, clutter_archive::Input &output, diagnostics::Failure &failure) {
            const fastfile::LoadedZone *origin;
            ByteSpan bytes;
            if (!graph.origin(view, origin, failure) || !graph.bytes(view, bytes, failure) ||
                !graph.asset_reference(view, output.reference, failure)) {
                return false;
            }
            const auto &source = origin->source;
            output.identity = {source.adapter_revision,
                source.identity.family_id,
                source.identity.format_version,
                source.identity.provider_id};
            if (!io::encode_path(source.path, output.path, failure)) {
                return false;
            }
            output.input_revision = source.input_sha256;
            output.components = source.components;
            output.root.bytes.assign(bytes.begin(), bytes.end());
            return true;
        }
        asset::Vec3 cross(asset::Vec3 a, asset::Vec3 b) {
            return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
        }
        asset::Vec3 unit(asset::Vec3 value) {
            const auto inverse = 1.0f / std::sqrt(value[0] * value[0] + value[1] * value[1] + value[2] * value[2]);
            for (auto &component : value) {
                component *= inverse;
            }
            return value;
        }
        asset::Vec4 unit_quaternion(asset::Vec4 value) {
            float length = 0;
            for (const auto component : value) {
                length += component * component;
            }
            const auto inverse = 1.0f / std::sqrt(length);
            for (auto &component : value) {
                component *= inverse;
            }
            return value;
        }
        /** @brief clutter_gen_pass的列基转四元数；不额外归一化已构造的正交基。 */
        asset::Vec4 basis_quaternion(asset::Vec3 x, asset::Vec3 y, asset::Vec3 z) {
            const auto trace = (x[0] + z[2]) + y[1];
            if (trace > 0) {
                const auto component = trace + 1.0f;
                const auto factor = (1.0f / std::sqrt(component)) * 0.5f;
                return {(y[2] - z[1]) * factor, (z[0] - x[2]) * factor, (x[1] - y[0]) * factor, component * factor};
            }
            if (x[0] > y[1] && x[0] > z[2]) {
                const auto component = ((1.0f - z[2]) + x[0]) - y[1];
                const auto factor = (1.0f / std::sqrt(component)) * 0.5f;
                return {component * factor, (y[0] + x[1]) * factor, (x[2] + z[0]) * factor, (y[2] - z[1]) * factor};
            }
            if (y[1] > z[2]) {
                const auto component = ((1.0f - z[2]) - x[0]) + y[1];
                const auto factor = (1.0f / std::sqrt(component)) * 0.5f;
                return {(y[0] + x[1]) * factor, component * factor, (y[2] + z[1]) * factor, (z[0] - x[2]) * factor};
            }
            const auto component = ((z[2] + 1.0f) - x[0]) - y[1];
            const auto factor = (1.0f / std::sqrt(component)) * 0.5f;
            return {(x[2] + z[0]) * factor, (y[2] + z[1]) * factor, component * factor, (x[1] - y[0]) * factor};
        }
        asset::Vec4 orientation(asset::Vec3 normal, std::uint32_t flags) {
            if (!(flags & 6)) {
                return {0, 0, 0, 1};
            }
            auto x = asset::Vec3{
                normal[2] * normal[0], normal[2] * normal[1], -(normal[0] * normal[0] + normal[1] * normal[1])};
            const auto length = x[0] * x[0] + x[1] * x[1] + x[2] * x[2];
            x = length < 0.001f ? asset::Vec3{1, 0, 0} : unit(x);
            if ((flags & 6) == 6) {
                return basis_quaternion(x, unit(cross(normal, x)), normal);
            }
            if (flags & 2) {
                if (normal[2] > 0.999f) {
                    return {0, 0, 0, 1};
                }
                if (normal[2] < -0.999f) {
                    return {0, -1, 0, 0};
                }
                return unit_quaternion({-normal[1], normal[0], 0, 1.0f + normal[2]});
            }
            if (x[0] > 0.999f) {
                return {0, 0, 0, 1};
            }
            if (x[0] < -0.999f) {
                return {0, 0, -1, 0};
            }
            return unit_quaternion({0, -x[2], x[1], 1.0f + x[0]});
        }
        asset::Vec4 multiply(asset::Vec4 a, asset::Vec4 b) {
            return {(b[3] * a[0] + b[0] * a[3]) + (b[2] * a[1] - b[1] * a[2]),
                (b[3] * a[1] + b[1] * a[3]) + (b[0] * a[2] - b[2] * a[0]),
                ((b[1] * a[0] - b[0] * a[1]) + b[2] * a[3]) + b[3] * a[2],
                b[3] * a[3] - ((a[0] * b[0] + a[1] * b[1]) + a[2] * b[2])};
        }
        std::array<float, 5> random_values(std::uint32_t x, std::uint32_t y, std::uint32_t point, float tile_scale) {
            auto seed = ((x ^ 2166136261u) * 16777619u ^ y) * 16777619u;
            seed = ((seed ^ point) * 16777619u) ^ std::bit_cast<std::uint32_t>(tile_scale);
            std::array<float, 5> output;
            for (auto &value : output) {
                seed ^= seed << 13;
                seed ^= seed >> 17;
                seed ^= seed << 5;
                value = static_cast<float>(seed);
            }
            return output;
        }
        asset::Vec4 random_orientation(const std::array<float, 29> &layer, const std::array<float, 5> &random) {
            asset::Vec3 angle;
            for (std::size_t axis = 0; axis < 3; ++axis) {
                const auto range_scale = (layer[8 + axis] - layer[4 + axis]) * 0x1p-32f;
                angle[axis] = layer[4 + axis] + range_scale * random[axis + 1];
                const auto period = layer[12 + axis];
                if (period != 0) {
                    const auto remainder = std::fmod(angle[axis], period);
                    angle[axis] -= remainder;
                    if (remainder > period * 0.5f) {
                        angle[axis] += period;
                    }
                }
                angle[axis] *= 0.5f;
            }
            const auto sa = std::sin(angle[0]), ca = std::cos(angle[0]);
            const auto sb = std::sin(angle[1]), cb = std::cos(angle[1]);
            const auto sc = std::sin(angle[2]), cc = std::cos(angle[2]);
            return unit_quaternion({cb * ca * sc - cc * sb * sa,
                cc * cb * sa + sc * sb * ca,
                cc * sb * ca - cb * sa * sc,
                cc * cb * ca + sc * sb * sa});
        }
        bool packed_pose(
            asset::Vec3 position, asset::Vec4 quaternion, float scale, Bytes &output, diagnostics::Failure &failure) {
            Bytes bytes(24, 0);
            for (std::size_t axis = 0; axis < 3; ++axis) {
                const auto fixed = position[axis] * 4096.0f;
                if (!std::isfinite(fixed) || double(fixed) < INT32_MIN || double(fixed) > INT32_MAX) {
                    return reject(failure, "invalid_content", "Clutter generated position exceeds native fixed point");
                }
                const auto word = std::bit_cast<std::uint32_t>(static_cast<std::int32_t>(fixed));
                for (std::size_t byte = 0; byte < 4; ++byte) {
                    bytes[axis * 4 + byte] = static_cast<std::uint8_t>(word >> (byte * 8));
                }
            }
            for (std::size_t axis = 0; axis < 4; ++axis) {
                if (!std::isfinite(quaternion[axis])) {
                    return reject(failure, "invalid_content", "Clutter generated quaternion is not finite");
                }
                const auto packed = static_cast<std::uint16_t>(
                    std::floor((std::clamp(quaternion[axis], -1.0f, 1.0f) + 1.0f) * 32767.5f + 0.5f));
                bytes[12 + axis * 2] = static_cast<std::uint8_t>(packed);
                bytes[13 + axis * 2] = static_cast<std::uint8_t>(packed >> 8);
            }
            if (!std::isfinite(scale)) {
                return reject(failure, "invalid_content", "Clutter generated scale is not finite");
            }
            const auto half_scale = half_bits(scale);
            bytes[20] = static_cast<std::uint8_t>(half_scale);
            bytes[21] = static_cast<std::uint8_t>(half_scale >> 8);
            // 高16位包含逐帧reactive标记；静态候选不声称恢复这一GPU标记。
            output = std::move(bytes);
            return true;
        }
    }

    /** @brief 一次同步World读取的实际输入与高度页缓存；失败不发布部分集合。 */
    struct WorldClutter::State {
        const PackageGraph &graph;
        View draw;
        const FeatureRecord &draw_layout;
        std::uint64_t world_key;
        const ModelStreamReader &extract;
        const WorldTerrainInputs &inputs;
        std::stop_token stop;
        const PackageGraph &terrain_graph = inputs.terrain.graph ? *inputs.terrain.graph : graph;
        const PackageGraph &height_graph = inputs.height.graph ? *inputs.height.graph : graph;
        bool initialized = false;
        std::optional<diagnostics::Failure> initialization_failure;
        clutter_archive::Sources sources;
        View surfaces, height_nodes, models;
        ByteSpan collection_rows, model_rows, clutter_rows, point_rows, bank, cutout_directory;
        const FeatureRecord *surface_layout = nullptr;
        const FeatureField *point_table = nullptr, *height_node_table = nullptr;
        std::uint32_t model_count = 0, collection_count = 0, declaration_count = 0, surface_count = 0, levels = 0;
        float height_bias = 0, height_scale = 0, domain_width = 0;
        std::map<std::pair<bool, View>, std::uint32_t> resource_ids;
        std::map<std::uint32_t, std::size_t> surface_ids;
        std::set<std::uint32_t> retained_height_nodes;

        bool initialize(diagnostics::Failure &failure) {
            if (initialized) {
                if (initialization_failure) {
                    failure = *initialization_failure;
                    return false;
                }
                return true;
            }
            initialized = true;
            const bool ready = bind(failure);
            if (!ready) {
                initialization_failure = failure;
            }
            return ready;
        }
        bool bind(diagnostics::Failure &failure) {
            const auto &model_table = *draw_layout.child("static_models");
            const auto &collections = *draw_layout.child("static_collections");
            const auto &declarations = *draw_layout.child("clutter_collections");
            ByteSpan draw_bytes;
            if (!graph.bytes(draw, draw_bytes, failure) ||
                !u32(draw_bytes, model_table.count_offset, model_count, failure) ||
                !u32(draw_bytes, collections.count_offset, collection_count, failure) ||
                !u32(draw_bytes, declarations.count_offset, declaration_count, failure)) {
                return false;
            }
            View unused;
            if (!field(graph,
                    draw,
                    model_table.offset,
                    std::size_t(model_count) * model_table.stride,
                    models,
                    model_rows,
                    failure) ||
                !field(graph,
                    draw,
                    collections.offset,
                    std::size_t(collection_count) * collections.stride,
                    unused,
                    collection_rows,
                    failure) ||
                !field(graph,
                    draw,
                    declarations.offset,
                    std::size_t(declaration_count) * declarations.stride,
                    unused,
                    clutter_rows,
                    failure)) {
                return false;
            }
            std::optional<View> terrain, vhm;
            if (inputs.terrain.graph) {
                terrain = inputs.terrain.root;
            } else if (!graph.assets_by_name(117, world_key, terrain, failure)) {
                failure.message = "Clutter terrain source: " + failure.message;
                return false;
            }
            if (inputs.height.graph) {
                vhm = inputs.height.root;
            } else if (!graph.assets_by_name(118, world_key, vhm, failure)) {
                failure.message = "Clutter VHM source: " + failure.message;
                return false;
            }
            if (!terrain || !vhm) {
                return reject(failure, "missing_dependency", "Clutter has no bound terrain or VHM source");
            }
            ByteSpan terrain_root, vhm_root;
            if (!terrain_graph.bytes(*terrain, terrain_root, failure) || !height_graph.bytes(*vhm, vhm_root, failure)) {
                return false;
            }
            const auto *terrain_profile = terrain_layout(terrain_graph, *terrain, failure);
            if (!terrain_profile) {
                return false;
            }
            const auto *height_profile = height_graph.model_layouts(*vhm, failure);
            if (!height_profile) {
                return false;
            }
            const auto *vhm_layout = height_profile->features.root_for_extent(118, vhm->size);
            if (!terrain_profile->wire.fields.contains("avt_enabled") || !vhm_layout) {
                return reject(failure, "semantic_unknown", "Clutter terrain or VHM root layout is unverified");
            }
            const auto &terrain_chunks = *terrain_profile->child("chunks");
            const auto &terrain_surfaces = *terrain_chunks.element->child("surfaces");
            const auto &terrain_points = *terrain_profile->child("point_table");
            const auto &banks = *vhm_layout->child("banks");
            const auto &bank_layout = *banks.element;
            point_table = terrain_points.element->child("points");
            height_node_table = bank_layout.child("nodes");
            std::uint64_t terrain_key, vhm_key;
            if (!u64(terrain_root, terrain_profile->wire.at("registered_asset_key"), terrain_key, failure) ||
                !u64(vhm_root, vhm_layout->wire.at("registered_asset_key"), vhm_key, failure)) {
                return false;
            }
            if ((terrain_key & fastfile::zone::name_mask) != world_key ||
                (vhm_key & fastfile::zone::name_mask) != world_key) {
                return reject(failure, "invalid_content", "Clutter terrain/VHM identity differs from its World");
            }
            std::uint32_t point_count, bank_count;
            if (!u32(terrain_root, terrain_chunks.offset + terrain_surfaces.count_offset, surface_count, failure) ||
                !u32(terrain_root, terrain_points.offset + point_table->count_offset, point_count, failure) ||
                !u32(vhm_root, banks.count_offset, bank_count, failure) ||
                !f32(vhm_root, vhm_layout->wire.at("height_bias"), height_bias, failure) ||
                !f32(vhm_root, vhm_layout->wire.at("height_scale"), height_scale, failure)) {
                return false;
            }
            float half_width, half_height;
            if (!f32(vhm_root, vhm_layout->wire.at("half_size_x"), half_width, failure) ||
                !f32(vhm_root, vhm_layout->wire.at("half_size_y"), half_height, failure)) {
                return false;
            }
            domain_width = half_width * 2;
            if (bank_count != 1 || !std::isfinite(domain_width) || domain_width <= 0 || half_width != half_height ||
                !std::isfinite(height_bias) || !std::isfinite(height_scale) || height_scale <= 0) {
                return reject(failure,
                    "semantic_unknown",
                    "Clutter requires its verified square VHM domain and single unconditional bank");
            }
            // 加载器已按来源选择表面布局。截短为默认表长会同时错读下一表面和层步长。
            std::optional<View> table;
            if (!terrain_graph.resolve(*terrain, terrain_chunks.offset + terrain_surfaces.offset, table, failure)) {
                return false;
            }
            if (!table || !surface_count || table->size % surface_count) {
                return reject(failure, "invalid_content", "Clutter surface table extent is inconsistent");
            }
            surfaces = *table;
            surface_layout = terrain_surfaces.element;
            const auto stride = surfaces.size / surface_count;
            if (terrain_surfaces.wire_element && terrain_surfaces.wire_element->record->wire.size == stride) {
                surface_layout = terrain_surfaces.wire_element->record;
            }
            if (surface_layout->wire.size != stride) {
                return reject(failure, "unsupported_layout", "Clutter surface stride is not declared");
            }
            View bank_view;
            if (!field(terrain_graph,
                    *terrain,
                    terrain_points.offset + point_table->offset,
                    std::size_t(point_count) * point_table->stride,
                    unused,
                    point_rows,
                    failure) ||
                !field(height_graph, *vhm, banks.offset, banks.stride, bank_view, bank, failure)) {
                return false;
            }
            levels = bank[bank_layout.wire.at("levels")];
            if (bank[bank_layout.wire.at("selector")] != bank_layout.constants.at("unconditional_selector") ||
                bank[bank_layout.wire.at("mode")] != bank_layout.constants.at("height_mode") || !levels ||
                levels > bank_layout.constants.at("maximum_levels")) {
                return reject(failure, "semantic_unknown", "Clutter VHM bank selector or page profile is unverified");
            }
            if (inputs.cutout.graph &&
                !terrain_cutout_directory(
                    *inputs.cutout.graph, inputs.cutout.root, 1u << (levels - 1), cutout_directory, failure)) {
                return false;
            }
            std::uint32_t node_count;
            if (!u32(bank, height_node_table->count_offset, node_count, failure)) {
                return false;
            }
            const auto expected = ((1u << (levels * 2)) - 1) / 3;
            if (node_count != expected) {
                return reject(failure, "invalid_content", "Clutter VHM quadtree extent differs from its level count");
            }
            ByteSpan nodes;
            if (!field(height_graph,
                    bank_view,
                    height_node_table->offset,
                    std::size_t(node_count) * height_node_table->stride,
                    height_nodes,
                    nodes,
                    failure) ||
                !source_input(terrain_graph, *terrain, sources.terrain, failure) ||
                !source_input(height_graph, *vhm, sources.vhm, failure)) {
                return false;
            }
            sources.bank.bytes.assign(bank.begin(), bank.end());
            sources.points.bytes.assign(point_rows.begin(), point_rows.end());
            sources.height_nodes.bytes.assign(nodes.begin(), nodes.end());
            return true;
        }
        bool resource(View view, bool height, std::uint32_t &id, diagnostics::Failure &failure) {
            const auto &owner = height ? height_graph : terrain_graph;
            const auto key = std::pair{height, view};
            if (const auto found = resource_ids.find(key); found != resource_ids.end()) {
                id = found->second;
                return true;
            }
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto &layouts = owner.model_layouts();
            if (!layouts.feature_failure.code.empty()) {
                failure = layouts.feature_failure;
                return false;
            }
            const auto &buffer = layouts.features.buffer;
            const auto &wire = buffer.wire;
            ByteSpan header, metadata;
            View unused;
            if (!owner.bytes(view, header, failure)) {
                return false;
            }
            if (header.size() != wire.size) {
                return reject(failure, "invalid_content", "Clutter resource header has invalid extent");
            }
            const auto active = fastfile::zone::decode<std::int32_t>(header.subspan(wire.at("active"), 4));
            const auto flags = fastfile::zone::decode<std::uint32_t>(header.subspan(wire.at("flags"), 4));
            if (!field(owner, view, wire.at("inline_bytes"), buffer.inline_extent(flags), unused, metadata, failure)) {
                return false;
            }
            clutter_archive::Resource candidate;
            std::size_t extent = 0;
            if (height) {
                WorldHeightPageLayout layout;
                if (!read_world_height_page_layout(layouts.features, metadata, flags, layout, failure)) {
                    return false;
                }
                candidate.width = layout.width;
                candidate.height = layout.height;
                candidate.pitch = layout.row_bytes;
                extent = layout.upload_bytes;
            } else {
                const auto &shape = layouts.features.records.at("ClutterMaskMetadata");
                if (flags != shape.constants.at("resource_flags") || metadata.size() != shape.wire.size) {
                    return reject(failure, "semantic_unknown", "Clutter mask resource descriptor layout is unverified");
                }
                for (const auto prefix : {"tile", "mask"}) {
                    std::uint32_t offset = 0, stride = 0, count = 0;
                    if (!u32(metadata, shape.wire.at(std::format("{}_offset", prefix)), offset, failure) ||
                        !u32(metadata, shape.wire.at(std::format("{}_stride", prefix)), stride, failure) ||
                        !u32(metadata, shape.wire.at(std::format("{}_count", prefix)), count, failure)) {
                        return false;
                    }
                    if (stride != 4) {
                        return reject(
                            failure, "semantic_unknown", "Clutter mask resource element stride is unverified");
                    }
                    extent = (std::max)(extent, std::size_t(offset) + std::size_t(count) * stride);
                }
            }
            if (active < buffer.byte_source_below) {
                if (fastfile::zone::decode<std::uint32_t>(header.subspan(wire.at("serialized_size"), 4)) != extent) {
                    return reject(failure, "invalid_content", "Clutter inline resource size differs from metadata");
                }
                ByteSpan bytes;
                if (!field(owner, view, wire.at("external_bytes"), extent, unused, bytes, failure)) {
                    return false;
                }
                candidate.bytes.bytes.assign(bytes.begin(), bytes.end());
            } else {
                const auto storage = fastfile::zone::decode<std::uint64_t>(header.subspan(wire.at("stream_key"), 8));
                if (!extract(storage, extent, candidate.bytes.bytes, failure)) {
                    return false;
                }
            }
            if (candidate.bytes.bytes.size() != extent) {
                return reject(failure, "invalid_content", "Clutter stream decoded extent differs from metadata");
            }
            candidate.header.bytes.assign(header.begin(), header.end());
            candidate.metadata.bytes.assign(metadata.begin(), metadata.end());
            id = static_cast<std::uint32_t>(sources.resources.size());
            sources.resources.push_back(std::move(candidate));
            resource_ids.emplace(key, id);
            return true;
        }
        bool surface(std::uint32_t index, std::size_t &id, diagnostics::Failure &failure) {
            if (const auto found = surface_ids.find(index); found != surface_ids.end()) {
                id = found->second;
                return true;
            }
            View row;
            ByteSpan bytes, layers, counts;
            const auto stride = surface_layout->wire.size;
            if (index >= surface_count ||
                !terrain_graph.subview(surfaces, std::size_t(index) * stride, stride, row, failure) ||
                !terrain_graph.bytes(row, bytes, failure)) {
                return reject(failure, "invalid_content", "Clutter surface index exceeds its source table");
            }
            constexpr std::string_view rotation_fields[] = {"rotation_x", "rotation_y", "rotation_z", "rotation_w"};
            for (std::size_t axis = 0; axis < std::size(rotation_fields); ++axis) {
                float value;
                if (!f32(bytes, surface_layout->wire.at(rotation_fields[axis]), value, failure)) {
                    return false;
                }
                if (value != (axis == 3 ? 1.0f : 0.0f)) {
                    return reject(failure,
                        "semantic_unknown",
                        "Clutter rotated terrain surface requires an independently verified generator");
                }
            }
            const auto &layer_table = *surface_layout->child("layers");
            const auto &buffer_view = *surface_layout->child("descriptor");
            const auto &mask_header = *buffer_view.element->child("buffer");
            const auto &count_rows = *buffer_view.element->child("indices");
            std::uint32_t layer_count, tile_count;
            if (!u32(bytes, layer_table.count_offset, layer_count, failure) ||
                !u32(bytes, buffer_view.offset + count_rows.count_offset, tile_count, failure)) {
                return false;
            }
            View unused, mask;
            if (!field(terrain_graph,
                    row,
                    layer_table.offset,
                    std::size_t(layer_count) * layer_table.stride,
                    unused,
                    layers,
                    failure) ||
                !field(terrain_graph,
                    row,
                    buffer_view.offset + count_rows.offset,
                    std::size_t(tile_count) * count_rows.stride,
                    unused,
                    counts,
                    failure) ||
                !terrain_graph.subview(row,
                    buffer_view.offset + mask_header.offset,
                    terrain_graph.model_layouts().features.buffer.wire.size,
                    mask,
                    failure)) {
                return false;
            }
            clutter_archive::Surface candidate;
            candidate.index = index;
            if (!resource(mask, false, candidate.resource, failure)) {
                return false;
            }
            candidate.row.bytes.assign(bytes.begin(), bytes.end());
            candidate.layers.bytes.assign(layers.begin(), layers.end());
            candidate.counts.bytes.assign(counts.begin(), counts.end());
            id = sources.surfaces.size();
            sources.surfaces.push_back(std::move(candidate));
            surface_ids.emplace(index, id);
            return true;
        }
        bool sample_height(float u,
            float v,
            bool &cut,
            float &height,
            asset::Vec3 &normal,
            std::uint32_t &resource_id,
            std::uint32_t &node_id,
            std::uint32_t &selected_level,
            diagnostics::Failure &failure) {
            if (!std::isfinite(u) || !std::isfinite(v) || u < 0 || u > 1 || v < 0 || v > 1) {
                return reject(failure, "invalid_content", "Clutter height UV is outside the declared VHM domain");
            }
            const auto side_length = 1u << (levels - 1);
            // 闭区间上界落在最后一格。先查叶层裁切目录，整页裁掉时祖先也可能没有高度页。
            const auto column = (std::min)(static_cast<std::uint32_t>(u * side_length), side_length - 1);
            const auto row = (std::min)(static_cast<std::uint32_t>(v * side_length), side_length - 1);
            const auto offset = std::size_t(row * side_length + column) * 2;
            cut = !cutout_directory.empty() &&
                fastfile::zone::decode<std::uint16_t>(cutout_directory.subspan(offset, 2)) == 0xfffe;
            if (cut) {
                return true;
            }
            std::vector<View> ancestors;
            std::vector<std::uint32_t> node_indices;
            for (std::uint32_t level = 0; level < levels; ++level) {
                const auto side = 1u << level;
                const auto shift = levels - 1 - level;
                const auto x = column >> shift;
                const auto y = row >> shift;
                const auto index = ((1u << (level * 2)) - 1) / 3 + y * side + x;
                std::optional<View> page;
                const auto page_slot = height_node_table->element->child("page")->offset;
                if (!height_graph.resolve(
                        height_nodes, std::size_t(index) * height_node_table->stride + page_slot, page, failure)) {
                    return false;
                }
                if (!page) {
                    return reject(failure, "input_missing", "Clutter declared VHM page is absent");
                }
                ancestors.push_back(*page);
                node_indices.push_back(index);
            }
            const auto page = ancestors.back();
            selected_level = 0;
            while (ancestors[selected_level] != page) {
                ++selected_level;
            }
            node_id = node_indices.back();
            if (!resource(page, true, resource_id, failure)) {
                return false;
            }
            if (retained_height_nodes.insert(node_id).second) {
                sources.height_bindings.push_back({node_id, node_indices[selected_level], selected_level, resource_id});
            }
            const auto &texture = sources.resources[resource_id];
            const WorldHeightSampler sampler{texture.bytes.bytes,
                texture.width,
                texture.height,
                texture.pitch,
                domain_width,
                height_bias,
                height_scale};
            return sampler.sample(u, v, selected_level, height, normal, failure);
        }
        bool read(std::uint32_t collection, std::vector<ClutterPlacement> &output, diagnostics::Failure &failure) {
            if (!initialize(failure)) {
                return false;
            }
            if (collection >= collection_count) {
                return reject(failure, "invalid_content", "Clutter collection index exceeds its source table");
            }
            const auto &collections = *draw_layout.child("static_collections");
            const auto &model_table = *draw_layout.child("static_models");
            const auto &declarations = *draw_layout.child("clutter_collections");
            const auto &collection_layout = collections.element->wire;
            const auto &clutter_layout = declarations.element->wire;
            const auto &model_layout = *model_table.element;
            const auto row = collection_rows.subspan(std::size_t(collection) * collections.stride, collections.stride);
            std::uint16_t kind, model_slot;
            std::uint32_t declaration;
            if (!u16(row, collection_layout.at("kind"), kind, failure) ||
                !u16(row, collection_layout.at("model_index"), model_slot, failure) ||
                !u32(row, collection_layout.at("placement_data_index"), declaration, failure)) {
                return false;
            }
            if (kind != draw_layout.constants.at("clutter_kind") || model_slot >= model_count ||
                declaration >= declaration_count) {
                return reject(failure, "invalid_content", "Clutter collection kind, model or declaration is invalid");
            }
            const auto model_row = model_rows.subspan(std::size_t(model_slot) * model_table.stride, model_table.stride);
            const auto clutter_row =
                clutter_rows.subspan(std::size_t(declaration) * declarations.stride, declarations.stride);
            std::uint32_t declared_collection;
            std::uint16_t surface_index, layer_index;
            if (!u32(clutter_row, clutter_layout.at("collection"), declared_collection, failure) ||
                !u16(clutter_row, clutter_layout.at("surface"), surface_index, failure) ||
                !u16(clutter_row, clutter_layout.at("layer"), layer_index, failure)) {
                return false;
            }
            if (declared_collection != collection ||
                (model_row[model_layout.wire.at("flags")] & model_layout.constants.at("spline_mask"))) {
                return reject(failure,
                    "semantic_unknown",
                    "Clutter declaration disagrees with its collection or needs special model generation");
            }
            std::optional<View> model;
            const auto &model_field = *model_layout.child("model");
            if (!graph.asset_field(models,
                    std::size_t(model_slot) * model_table.stride + model_field.offset,
                    model_field.kind,
                    model,
                    failure)) {
                return false;
            }
            if (!model) {
                return reject(failure, "missing_dependency", "Clutter model slot has no bound model source");
            }
            ByteSpan model_header;
            std::uint64_t model_key;
            if (!graph.bytes(*model, model_header, failure) || !u64(model_header, 0, model_key, failure)) {
                return false;
            }
            std::size_t surface_id;
            if (!surface(surface_index, surface_id, failure)) {
                return false;
            }
            // resource()可扩容resources，surface()在这里之后不再扩容surfaces。
            const auto &surface_source = sources.surfaces[surface_id];
            const auto &layers = *surface_layout->child("layers");
            const auto &descriptor = *surface_layout->child("descriptor")->element;
            const auto count_stride = descriptor.child("indices")->stride;
            if (layer_index >= surface_source.layers.bytes.size() / layers.stride) {
                return reject(failure, "invalid_content", "Clutter layer index exceeds the terrain surface table");
            }
            const ByteSpan layer_bytes =
                ByteSpan(surface_source.layers.bytes).subspan(std::size_t(layer_index) * layers.stride, layers.stride);
            const auto *generator = layers.element->child("generator");
            const auto &layer_layout = generator ? generator->element->wire : layers.element->wire;
            asset::Vec4 local_rotation{0, 0, 0, 1};
            asset::Vec3 local_translation{};
            float local_scale = 1;
            if (generator) {
                const auto &wire = layers.element->wire;
                for (std::size_t axis = 0; axis < local_rotation.size(); ++axis) {
                    if (!f32(layer_bytes, wire.at("local_rotation") + axis * 4, local_rotation[axis], failure)) {
                        return false;
                    }
                }
                for (std::size_t axis = 0; axis < local_translation.size(); ++axis) {
                    if (!f32(layer_bytes, wire.at("local_translation") + axis * 4, local_translation[axis], failure)) {
                        return false;
                    }
                }
                if (!f32(layer_bytes, wire.at("local_scale"), local_scale, failure)) {
                    return false;
                }
            }
            std::array<float, 29> layer{};
            constexpr std::uint32_t generator_words[] = {
                0, 1, 2, 3, 4, 5, 6, 8, 9, 10, 12, 13, 14, 18, 19, 20, 21, 22, 23, 24, 25};
            for (const auto word : generator_words) {
                if (!f32(layer_bytes, layer_layout.at(std::format("generator_word_{}", word)), layer[word], failure)) {
                    return false;
                }
            }
            std::uint32_t flags, first_tile, first_point, nx, ny;
            if (!u32(layer_bytes, layer_layout.at("flags"), flags, failure) ||
                !u32(layer_bytes, layer_layout.at("first_tile"), first_tile, failure) ||
                !u32(layer_bytes, layer_layout.at("first_point"), first_point, failure) ||
                !u32(layer_bytes, layer_layout.at("tile_grid_width"), nx, failure) ||
                !u32(layer_bytes, layer_layout.at("tile_grid_height"), ny, failure)) {
                return false;
            }
            // 当前MP/SP的静态高度、随机与朝向路径均不读取bit0x10；
            // 由CPU派生的逐帧常量不在这里补造，仍由clutter_frame报告。
            if (flags != 0x1 && flags != 0x3 && flags != 0x7 && flags != 0x11 && flags != 0x13 && flags != 0x17) {
                return reject(failure, "semantic_unknown", "Clutter layer height/orientation branch is unverified");
            }
            for (const auto word : generator_words) {
                if (!std::isfinite(layer[word])) {
                    return reject(failure, "invalid_content", "Clutter layer generator input is not finite");
                }
            }
            // 拷贝mask描述及数据，后续height resource扩容不会使其引用失效。
            const auto mask = sources.resources[surface_source.resource];
            const auto &mask_layout = terrain_graph.model_layouts().features.records.at("ClutterMaskMetadata").wire;
            std::uint32_t tile_offset, tile_count, mask_offset, mask_count, tile_stride, mask_stride;
            if (!u32(mask.metadata.bytes, mask_layout.at("tile_offset"), tile_offset, failure) ||
                !u32(mask.metadata.bytes, mask_layout.at("tile_count"), tile_count, failure) ||
                !u32(mask.metadata.bytes, mask_layout.at("tile_stride"), tile_stride, failure) ||
                !u32(mask.metadata.bytes, mask_layout.at("mask_offset"), mask_offset, failure) ||
                !u32(mask.metadata.bytes, mask_layout.at("mask_count"), mask_count, failure) ||
                !u32(mask.metadata.bytes, mask_layout.at("mask_stride"), mask_stride, failure)) {
                return false;
            }
            if (!nx || !ny || std::uint64_t(first_tile) + std::uint64_t(nx) * ny > tile_count ||
                std::uint64_t(first_tile) + std::uint64_t(nx) * ny >
                    surface_source.counts.bytes.size() / count_stride ||
                std::uint64_t(first_point) + 2048 > point_rows.size() / point_table->stride) {
                return reject(failure, "invalid_content", "Clutter tile or point range exceeds its declared source");
            }
            // MP 0x83969a0 / SP 0x85d3f20先累计CPU人口；任意可见子区域均为零时
            // 不提交生成。整层为空时，零初始化的mask offset不表示真实候选点。
            bool populated = false;
            for (std::size_t tile = first_tile; tile < std::size_t(first_tile) + std::size_t(nx) * ny; ++tile) {
                std::uint16_t population;
                if (!u16(surface_source.counts.bytes, tile * count_stride, population, failure)) {
                    return false;
                }
                if (population) {
                    populated = true;
                    break;
                }
            }
            asset::Vec3 origin;
            for (std::size_t axis = 0; axis < 3; ++axis) {
                if (!f32(surface_source.row.bytes, 16 + axis * 4, origin[axis], failure) ||
                    !std::isfinite(origin[axis])) {
                    return reject(failure, "invalid_content", "Clutter surface position is not finite");
                }
            }
            std::vector<ClutterPlacement> candidates;
            for (std::uint32_t y = 0; populated && y < ny; ++y) {
                for (std::uint32_t x = 0; x < nx; ++x) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    const auto tile = first_tile + y * nx + x;
                    std::uint32_t offset;
                    std::uint16_t population;
                    if (!u32(mask.bytes.bytes,
                            std::size_t(tile_offset) + std::size_t(tile) * tile_stride,
                            offset,
                            failure) ||
                        !u16(surface_source.counts.bytes, std::size_t(tile) * count_stride, population, failure)) {
                        return false;
                    }
                    if (offset == UINT32_MAX) {
                        if (population) {
                            return reject(failure, "invalid_content", "Clutter absent tile has nonzero CPU population");
                        }
                        continue;
                    }
                    if (offset % mask_stride || std::uint64_t(offset) + 256 > std::uint64_t(mask_count) * mask_stride) {
                        return reject(failure, "invalid_content", "Clutter tile mask exceeds its resource");
                    }
                    std::uint32_t counted = 0;
                    for (std::uint32_t point = 0; point < 2048; ++point) {
                        const auto byte = std::size_t(mask_offset) + offset + point / 8;
                        if (!(mask.bytes.bytes[byte] & (1u << (point % 8)))) {
                            continue;
                        }
                        ++counted;
                        const auto raw_point = point_rows.subspan(
                            std::size_t(first_point + point) * point_table->stride, point_table->stride);
                        const auto &layout = point_table->element->wire;
                        float point_x, point_y;
                        if (!f32(raw_point, layout.at("x"), point_x, failure) ||
                            !f32(raw_point, layout.at("y"), point_y, failure)) {
                            return false;
                        }
                        if (!std::isfinite(point_x) || !std::isfinite(point_y) || point_x < 0 || point_x > 1 ||
                            point_y < 0 || point_y > 1) {
                            return reject(
                                failure, "invalid_content", "Clutter candidate point is outside its source tile");
                        }
                        const auto px = (static_cast<float>(x) + point_x) * layer[18];
                        const auto py = (static_cast<float>(y) + point_y) * layer[19];
                        const auto u = layer[0] + px * layer[2], v = layer[1] + (1 - py) * layer[3];
                        clutter_archive::Placement proof;
                        proof.world_key = world_key;
                        proof.model_key = model_key;
                        proof.collection = collection;
                        proof.surface = surface_index;
                        proof.layer = layer_index;
                        proof.tile_x = x;
                        proof.tile_y = y;
                        proof.point = point;
                        proof.source_point.bytes.assign(raw_point.begin(), raw_point.end());
                        float height;
                        asset::Vec3 normal;
                        bool cut;
                        if (!sample_height(u,
                                v,
                                cut,
                                height,
                                normal,
                                proof.height_resource,
                                proof.height_node,
                                proof.height_level,
                                failure)) {
                            return false;
                        }
                        if (cut) {
                            continue;
                        }
                        const auto random = random_values(x, y, point, layer[18]);
                        asset::Vec3 position = {origin[0] + (px - 0.5f) * layer[20],
                            origin[1] + (0.5f - py) * layer[21],
                            height + (layer[22] + ((layer[23] - layer[22]) * 0x1p-32f) * random[4])};
                        const auto quaternion = multiply(orientation(normal, flags), random_orientation(layer, random));
                        const auto scale = layer[24] + (random[0] * 0x1p-32f) * (layer[25] - layer[24]);
                        // COD26 clutter_gen_pass %2608–2669，先按随机姿态旋转局部偏移，再接局部旋转与缩放。
                        if (generator) {
                            const asset::Vec3 axis{quaternion[0], quaternion[1], quaternion[2]};
                            auto local_offset = local_translation;
                            for (auto &value : local_offset) {
                                value *= scale;
                            }
                            auto tangent = cross(axis, local_offset);
                            for (auto &value : tangent) {
                                value *= 2;
                            }
                            const auto correction = cross(axis, tangent);
                            for (std::size_t i = 0; i < position.size(); ++i) {
                                position[i] += local_offset[i] + quaternion[3] * tangent[i] + correction[i];
                            }
                        }
                        if (!packed_pose(position,
                                multiply(quaternion, local_rotation),
                                scale * local_scale,
                                proof.generated_pose.bytes,
                                failure)) {
                            return false;
                        }
                        std::optional<asset::SceneTransform> transform;
                        if (!instance_pose::transform(proof.generated_pose.bytes, transform, failure)) {
                            return false;
                        }
                        if (!transform) {
                            continue;
                        }
                        Bytes wire;
                        if (const auto error = glz::write_cbor(proof, wire)) {
                            return reject(failure, "invalid_content", glz::format_error(error, wire));
                        }
                        candidates.push_back({*model,
                            model_slot,
                            collection,
                            point,
                            x,
                            y,
                            *transform,
                            {"native", "ff25.clutter_placement", 1, std::move(wire)}});
                    }
                    if (counted != population) {
                        return reject(failure,
                            "invalid_content",
                            std::format(
                                "Clutter surface {} layer {} tile ({}, {}) mask population {} differs from CPU {}",
                                surface_index,
                                layer_index,
                                x,
                                y,
                                counted,
                                population));
                    }
                }
            }
            sources.collections.push_back({collection,
                declaration,
                serialization::Binary{Bytes(row.begin(), row.end())},
                serialization::Binary{Bytes(model_row.begin(), model_row.end())},
                serialization::Binary{Bytes(clutter_row.begin(), clutter_row.end())}});
            output = std::move(candidates);
            return true;
        }
    };

    WorldClutter::WorldClutter(const PackageGraph &graph,
        View draw,
        const FeatureRecord &layout,
        std::uint64_t world_key,
        const ModelStreamReader &extract,
        const WorldTerrainInputs &inputs,
        std::stop_token stop)
        : state(std::make_unique<State>(graph, draw, layout, world_key, extract, inputs, stop)) {}
    WorldClutter::~WorldClutter() = default;
    bool WorldClutter::read(
        std::uint32_t collection, std::vector<ClutterPlacement> &output, diagnostics::Failure &failure) {
        return state->read(collection, output, failure);
    }
    bool WorldClutter::retain_sources(asset::ProviderPayload &output, diagnostics::Failure &failure) const {
        if (state->sources.collections.empty()) {
            output = {};
            return true;
        }
        Bytes wire;
        if (const auto error = glz::write_cbor(state->sources, wire)) {
            failure = {"invalid_content", glz::format_error(error, wire)};
            return false;
        }
        output = {"native", "ff25.clutter_sources", 1, std::move(wire)};
        return true;
    }
}
