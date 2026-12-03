#include "world_clutter.hpp"
#include "geometry.hpp"
#include "instance_pose.hpp"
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
        std::uint64_t world_key;
        const ModelStreamReader &extract;
        std::stop_token stop;
        bool initialized = false;
        std::optional<diagnostics::Failure> initialization_failure;
        clutter_archive::Sources sources;
        View surfaces, height_nodes;
        ByteSpan draw_bytes, collection_rows, model_rows, clutter_rows, surface_rows, point_rows, bank;
        std::uint32_t model_count = 0, collection_count = 0, declaration_count = 0, surface_count = 0, levels = 0;
        float height_bias = 0, height_scale = 0, domain_width = 0;
        std::map<View, std::uint32_t> resource_ids;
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
            if (!graph.bytes(draw, draw_bytes, failure) || !u32(draw_bytes, 4, model_count, failure) ||
                !u32(draw_bytes, 8, collection_count, failure) || !u32(draw_bytes, 0x10, declaration_count, failure)) {
                return false;
            }
            View unused;
            if (!field(graph, draw, 0x90, std::size_t(model_count) * 16, unused, model_rows, failure) ||
                !field(graph, draw, 0xa0, std::size_t(collection_count) * 24, unused, collection_rows, failure) ||
                !field(graph, draw, 0x98, std::size_t(declaration_count) * 12, unused, clutter_rows, failure)) {
                return false;
            }
            std::optional<View> terrain, vhm;
            if (!graph.assets_by_name(117, world_key, terrain, failure)) {
                failure.message = "Clutter terrain source: " + failure.message;
                return false;
            }
            if (!graph.assets_by_name(118, world_key, vhm, failure)) {
                failure.message = "Clutter VHM source: " + failure.message;
                return false;
            }
            if (!terrain || !vhm) {
                return reject(failure, "missing_dependency", "Clutter has no bound terrain or VHM source");
            }
            ByteSpan terrain_root, vhm_root;
            if (!graph.bytes(*terrain, terrain_root, failure) || !graph.bytes(*vhm, vhm_root, failure)) {
                return false;
            }
            if ((terrain_root.size() != 1008 && terrain_root.size() != 1016) || vhm_root.size() != 80) {
                return reject(failure, "semantic_unknown", "Clutter terrain or VHM root layout is unverified");
            }
            std::uint64_t terrain_key, vhm_key;
            if (!u64(terrain_root, 0, terrain_key, failure) || !u64(vhm_root, 0, vhm_key, failure)) {
                return false;
            }
            if ((terrain_key & fastfile::zone::name_mask) != world_key ||
                (vhm_key & fastfile::zone::name_mask) != world_key) {
                return reject(failure, "invalid_content", "Clutter terrain/VHM identity differs from its World");
            }
            const auto shift = terrain_root.size() == 1016 ? 8u : 0u;
            std::uint32_t point_count, bank_count;
            if (!u32(terrain_root, 0x1e4 + shift, surface_count, failure) ||
                !u32(terrain_root, 0x308 + shift, point_count, failure) || !u32(vhm_root, 0x34, bank_count, failure) ||
                !f32(vhm_root, 0x2c, height_bias, failure) || !f32(vhm_root, 0x30, height_scale, failure)) {
                return false;
            }
            float half_width, half_height;
            if (!f32(vhm_root, 0x14, half_width, failure) || !f32(vhm_root, 0x18, half_height, failure)) {
                return false;
            }
            domain_width = half_width * 2;
            if (bank_count != 1 || !std::isfinite(domain_width) || domain_width <= 0 || half_width != half_height ||
                !std::isfinite(height_bias) || !std::isfinite(height_scale) || height_scale <= 0) {
                return reject(failure,
                    "semantic_unknown",
                    "Clutter requires its verified square VHM domain and single unconditional bank");
            }
            View bank_view;
            if (!field(graph,
                    *terrain,
                    0x1e8 + shift,
                    std::size_t(surface_count) * 112,
                    surfaces,
                    surface_rows,
                    failure) ||
                !field(graph, *terrain, 0x310 + shift, std::size_t(point_count) * 8, unused, point_rows, failure) ||
                !field(graph, *vhm, 0x38, 80, bank_view, bank, failure)) {
                return false;
            }
            if (bank[0] != 0xff || bank[4] != 2 || bank[5] == 0 || bank[5] > 8) {
                return reject(failure, "semantic_unknown", "Clutter VHM bank selector or page profile is unverified");
            }
            levels = bank[5];
            std::uint32_t node_count;
            if (!u32(bank, 0x10, node_count, failure)) {
                return false;
            }
            const auto expected = ((1u << (levels * 2)) - 1) / 3;
            if (node_count != expected) {
                return reject(failure, "invalid_content", "Clutter VHM quadtree extent differs from its level count");
            }
            ByteSpan nodes;
            if (!field(graph, bank_view, 0x18, std::size_t(node_count) * 8, height_nodes, nodes, failure) ||
                !source_input(graph, *terrain, sources.terrain, failure) ||
                !source_input(graph, *vhm, sources.vhm, failure)) {
                return false;
            }
            sources.bank.bytes.assign(bank.begin(), bank.end());
            sources.points.bytes.assign(point_rows.begin(), point_rows.end());
            sources.height_nodes.bytes.assign(nodes.begin(), nodes.end());
            return true;
        }
        bool resource(View view, bool height, std::uint32_t &id, diagnostics::Failure &failure) {
            if (const auto found = resource_ids.find(view); found != resource_ids.end()) {
                id = found->second;
                return true;
            }
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            ByteSpan header, metadata;
            View unused;
            if (!graph.bytes(view, header, failure)) {
                return false;
            }
            std::uint32_t flags;
            std::uint64_t storage;
            if (header.size() != 40) {
                return reject(failure, "invalid_content", "Clutter resource header has invalid extent");
            }
            if (!u32(header, 32, flags, failure) || !u64(header, 0, storage, failure) ||
                !field(graph, view, 8, (flags >> 5) & 0xfffffff0u, unused, metadata, failure)) {
                return false;
            }
            clutter_archive::Resource candidate;
            std::size_t extent = 0;
            if (height) {
                std::uint32_t bytes, tail;
                std::uint16_t width, height_value;
                if (metadata.size() != 16 || !u32(metadata, 0, bytes, failure) || !u16(metadata, 4, width, failure) ||
                    !u16(metadata, 6, height_value, failure) || !u32(metadata, 12, tail, failure)) {
                    return reject(failure, "invalid_content", "Clutter height texture metadata has invalid extent");
                }
                if (metadata[8] != 1 || metadata[9] != 0 || metadata[10] != 1 || metadata[11] != 12 || tail ||
                    width != height_value ||
                    !((flags == 0x289 && (width == 513 || width == 1025)) || (flags == 0x389 && width == 260))) {
                    return reject(
                        failure, "semantic_unknown", "Clutter height texture format or upload layout is unverified");
                }
                candidate.width = width;
                candidate.height = height_value;
                candidate.pitch = flags == 0x389 ? (std::uint32_t(width) * 2 + 255) & ~255u : std::uint32_t(width) * 2;
                const auto expected =
                    flags == 0x389 ? candidate.pitch * height_value : (candidate.pitch * height_value + 15) & ~15u;
                if (bytes != expected) {
                    return reject(
                        failure, "invalid_content", "Clutter height upload footprint differs from its metadata");
                }
                extent = bytes;
            } else {
                if (flags != 0x409 || metadata.size() != 32) {
                    return reject(failure, "semantic_unknown", "Clutter mask resource descriptor layout is unverified");
                }
                for (std::size_t row = 0; row < 2; ++row) {
                    std::uint32_t offset, stride, count;
                    if (!u32(metadata, row * 16 + 4, offset, failure) ||
                        !u32(metadata, row * 16 + 8, stride, failure) ||
                        !u32(metadata, row * 16 + 12, count, failure)) {
                        return false;
                    }
                    if (stride != 4) {
                        return reject(
                            failure, "semantic_unknown", "Clutter mask resource element stride is unverified");
                    }
                    extent = (std::max)(extent, std::size_t(offset) + std::size_t(count) * stride);
                }
            }
            if (static_cast<std::int32_t>(storage >> 32) < 0) {
                if (std::uint32_t(storage) != extent) {
                    return reject(failure, "invalid_content", "Clutter inline resource size differs from metadata");
                }
                ByteSpan bytes;
                if (!field(graph, view, 16, extent, unused, bytes, failure)) {
                    return false;
                }
                candidate.bytes.bytes.assign(bytes.begin(), bytes.end());
            } else if (!extract(storage, extent, candidate.bytes.bytes, failure)) {
                return false;
            }
            if (candidate.bytes.bytes.size() != extent) {
                return reject(failure, "invalid_content", "Clutter stream decoded extent differs from metadata");
            }
            candidate.header.bytes.assign(header.begin(), header.end());
            candidate.metadata.bytes.assign(metadata.begin(), metadata.end());
            id = static_cast<std::uint32_t>(sources.resources.size());
            sources.resources.push_back(std::move(candidate));
            resource_ids.emplace(view, id);
            return true;
        }
        bool surface(std::uint32_t index, std::size_t &id, diagnostics::Failure &failure) {
            if (const auto found = surface_ids.find(index); found != surface_ids.end()) {
                id = found->second;
                return true;
            }
            View row;
            ByteSpan bytes, layers, counts;
            if (index >= surface_count || !graph.subview(surfaces, std::size_t(index) * 112, 112, row, failure) ||
                !graph.bytes(row, bytes, failure)) {
                return reject(failure, "invalid_content", "Clutter surface index exceeds its source table");
            }
            for (std::size_t axis = 0; axis < 4; ++axis) {
                float value;
                if (!f32(bytes, axis * 4, value, failure)) {
                    return false;
                }
                if (value != (axis == 3 ? 1.0f : 0.0f)) {
                    return reject(failure,
                        "semantic_unknown",
                        "Clutter rotated terrain surface requires an independently verified generator");
                }
            }
            std::uint32_t layer_count, tile_count;
            if (!u32(bytes, 0x1c, layer_count, failure) || !u32(bytes, 0x5c, tile_count, failure)) {
                return false;
            }
            View unused, mask;
            if (!field(graph, row, 0x20, std::size_t(layer_count) * 116, unused, layers, failure) ||
                !field(graph, row, 0x60, std::size_t(tile_count) * 2, unused, counts, failure) ||
                !graph.subview(row, 0x30, 40, mask, failure)) {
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
            float &height,
            asset::Vec3 &normal,
            std::uint32_t &resource_id,
            std::uint32_t &node_id,
            std::uint32_t &selected_level,
            diagnostics::Failure &failure) {
            if (!std::isfinite(u) || !std::isfinite(v) || u < 0 || u > 1 || v < 0 || v > 1) {
                return reject(failure, "invalid_content", "Clutter height UV is outside the declared VHM domain");
            }
            std::vector<View> ancestors;
            std::vector<std::uint32_t> node_indices;
            for (std::uint32_t level = 0; level < levels; ++level) {
                const auto side = 1u << level;
                // 原生UMin使闭区间上界1落在最后一格，不把它作为下一格或越界。
                const auto x = (std::min)(static_cast<std::uint32_t>(u * side), side - 1);
                const auto y = (std::min)(static_cast<std::uint32_t>(v * side), side - 1);
                const auto index = ((1u << (level * 2)) - 1) / 3 + y * side + x;
                std::optional<View> page;
                if (!graph.resolve(height_nodes, std::size_t(index) * 8, page, failure)) {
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
            const auto coarse = texture.width == 513 || texture.width == 1025;
            float texture_u, texture_v, pixel_spacing;
            if (coarse) {
                texture_u = (1.0f - 1.0f / texture.width) * u + 0.5f / texture.width;
                texture_v = (1.0f - 1.0f / texture.height) * v + 0.5f / texture.height;
                pixel_spacing = domain_width / texture.width;
            } else {
                if (!selected_level) {
                    return reject(failure, "invalid_content", "Clutter fine height page has no source quadtree level");
                }
                const auto side = 1u << selected_level;
                const auto cell_x = (std::min)(static_cast<std::uint32_t>(u * side), side - 1);
                const auto cell_y = (std::min)(static_cast<std::uint32_t>(v * side), side - 1);
                // 对应原生减去所选页坐标后Saturate；上界局部UV仍为1，不能用fract回到0。
                const auto local_u = std::clamp(u * side - cell_x, 0.0f, 1.0f);
                const auto local_v = std::clamp(v * side - cell_y, 0.0f, 1.0f);
                texture_u = (1.0f - 4.0f / texture.width) * local_u + 2.5f / texture.width;
                texture_v = (1.0f - 4.0f / texture.height) * local_v + 2.5f / texture.height;
                pixel_spacing = domain_width / (256 * side);
            }
            const auto px = texture_u * texture.width - 0.5f, py = texture_v * texture.height - 0.5f;
            const auto ix = static_cast<int>(std::floor(px)), iy = static_cast<int>(std::floor(py));
            const auto fx = px - std::floor(px), fy = py - std::floor(py);
            const auto texel = [&](int x, int y) {
                x = std::clamp(x, 0, static_cast<int>(texture.width) - 1);
                y = std::clamp(y, 0, static_cast<int>(texture.height) - 1);
                const auto at = std::size_t(y) * texture.pitch + std::size_t(x) * 2;
                const auto &bytes = texture.bytes.bytes;
                return float(std::uint16_t(bytes[at]) | (std::uint16_t(bytes[at + 1]) << 8)) / 65535.0f;
            };
            const auto bilinear = [&](int dx, int dy) {
                // 对应原生Gather的w,z,x,y权重，保留每个乘加的float精度。
                return texel(ix + dx, iy + dy + 1) * ((1 - fx) * fy) + texel(ix + dx + 1, iy + dy + 1) * (fx * fy) +
                    texel(ix + dx + 1, iy + dy) * (fx * (1 - fy)) + texel(ix + dx, iy + dy) * ((1 - fx) * (1 - fy));
            };
            height = height_bias + bilinear(0, 0) * height_scale;
            normal = unit({-(bilinear(1, 0) - bilinear(-1, 0)) * height_scale,
                -(bilinear(0, 1) - bilinear(0, -1)) * height_scale,
                2 * pixel_spacing});
            return true;
        }
        bool read(std::uint32_t collection, std::vector<ClutterPlacement> &output, diagnostics::Failure &failure) {
            if (!initialize(failure)) {
                return false;
            }
            if (collection >= collection_count) {
                return reject(failure, "invalid_content", "Clutter collection index exceeds its source table");
            }
            const auto row = collection_rows.subspan(std::size_t(collection) * 24, 24);
            std::uint16_t kind, model_slot;
            std::uint32_t declaration;
            if (!u16(row, 6, kind, failure) || !u16(row, 8, model_slot, failure) ||
                !u32(row, 12, declaration, failure)) {
                return false;
            }
            if (kind != 3 || model_slot >= model_count || declaration >= declaration_count) {
                return reject(failure, "invalid_content", "Clutter collection kind, model or declaration is invalid");
            }
            const auto model_row = model_rows.subspan(std::size_t(model_slot) * 16, 16);
            const auto clutter_row = clutter_rows.subspan(std::size_t(declaration) * 12, 12);
            std::uint32_t declared_collection;
            std::uint16_t surface_index, layer_index;
            if (!u32(clutter_row, 4, declared_collection, failure) || !u16(clutter_row, 8, surface_index, failure) ||
                !u16(clutter_row, 10, layer_index, failure)) {
                return false;
            }
            if (declared_collection != collection || (model_row[8] & 0x10)) {
                return reject(failure,
                    "semantic_unknown",
                    "Clutter declaration disagrees with its collection or needs special model generation");
            }
            std::optional<View> model;
            View model_table, model_view;
            ByteSpan unused;
            if (!field(graph, draw, 0x90, std::size_t(model_count) * 16, model_table, unused, failure) ||
                !graph.subview(model_table, std::size_t(model_slot) * 16, 16, model_view, failure) ||
                !graph.asset_field(model_view, 0, 8, model, failure)) {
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
            if (layer_index >= surface_source.layers.bytes.size() / 116) {
                return reject(failure, "invalid_content", "Clutter layer index exceeds the terrain surface table");
            }
            const ByteSpan layer_bytes =
                ByteSpan(surface_source.layers.bytes).subspan(std::size_t(layer_index) * 116, 116);
            std::array<float, 29> layer;
            for (std::size_t word = 0; word < 29; ++word) {
                if (!f32(layer_bytes, word * 4, layer[word], failure)) {
                    return false;
                }
            }
            std::uint32_t flags, first_tile, first_point, nx, ny;
            if (!u32(layer_bytes, 112, flags, failure) || !u32(layer_bytes, 44, first_tile, failure) ||
                !u32(layer_bytes, 60, first_point, failure) || !u32(layer_bytes, 64, nx, failure) ||
                !u32(layer_bytes, 68, ny, failure)) {
                return false;
            }
            // 当前MP/SP的静态高度、随机与朝向路径均不读取bit0x10；
            // 由CPU派生的逐帧常量不在这里补造，仍由clutter_frame报告。
            if (flags != 0x1 && flags != 0x3 && flags != 0x7 && flags != 0x11 && flags != 0x13 && flags != 0x17) {
                return reject(failure, "semantic_unknown", "Clutter layer height/orientation branch is unverified");
            }
            for (const auto word :
                {0u, 1u, 2u, 3u, 4u, 5u, 6u, 8u, 9u, 10u, 12u, 13u, 14u, 18u, 19u, 20u, 21u, 22u, 23u, 24u, 25u}) {
                if (!std::isfinite(layer[word])) {
                    return reject(failure, "invalid_content", "Clutter layer generator input is not finite");
                }
            }
            // 拷贝mask描述及数据，后续height resource扩容不会使其引用失效。
            const auto mask = sources.resources[surface_source.resource];
            std::uint32_t tile_offset, tile_count, mask_offset, mask_count;
            if (!u32(mask.metadata.bytes, 4, tile_offset, failure) ||
                !u32(mask.metadata.bytes, 12, tile_count, failure) ||
                !u32(mask.metadata.bytes, 20, mask_offset, failure) ||
                !u32(mask.metadata.bytes, 28, mask_count, failure)) {
                return false;
            }
            if (!nx || !ny || std::uint64_t(first_tile) + std::uint64_t(nx) * ny > tile_count ||
                std::uint64_t(first_tile) + std::uint64_t(nx) * ny > surface_source.counts.bytes.size() / 2 ||
                std::uint64_t(first_point) + 2048 > point_rows.size() / 8) {
                return reject(failure, "invalid_content", "Clutter tile or point range exceeds its declared source");
            }
            // MP 0x83969a0 / SP 0x85d3f20先累计CPU人口；任意可见子区域均为零时
            // 不提交生成。整层为空时，零初始化的mask offset不表示真实候选点。
            bool populated = false;
            for (std::size_t tile = first_tile; tile < std::size_t(first_tile) + std::size_t(nx) * ny; ++tile) {
                std::uint16_t population;
                if (!u16(surface_source.counts.bytes, tile * 2, population, failure)) {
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
                    if (!u32(mask.bytes.bytes, std::size_t(tile_offset) + tile * 4, offset, failure) ||
                        !u16(surface_source.counts.bytes, std::size_t(tile) * 2, population, failure)) {
                        return false;
                    }
                    if (offset == UINT32_MAX) {
                        if (population) {
                            return reject(failure, "invalid_content", "Clutter absent tile has nonzero CPU population");
                        }
                        continue;
                    }
                    if ((offset & 3) || std::uint64_t(offset) + 256 > std::uint64_t(mask_count) * 4) {
                        return reject(failure, "invalid_content", "Clutter tile mask exceeds its resource");
                    }
                    std::uint32_t counted = 0;
                    for (std::uint32_t point = 0; point < 2048; ++point) {
                        const auto byte = std::size_t(mask_offset) + offset + point / 8;
                        if (!(mask.bytes.bytes[byte] & (1u << (point % 8)))) {
                            continue;
                        }
                        ++counted;
                        const auto raw_point = point_rows.subspan(std::size_t(first_point + point) * 8, 8);
                        float point_x, point_y;
                        if (!f32(raw_point, 0, point_x, failure) || !f32(raw_point, 4, point_y, failure)) {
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
                        if (!sample_height(u,
                                v,
                                height,
                                normal,
                                proof.height_resource,
                                proof.height_node,
                                proof.height_level,
                                failure)) {
                            return false;
                        }
                        const auto random = random_values(x, y, point, layer[18]);
                        const asset::Vec3 position = {origin[0] + (px - 0.5f) * layer[20],
                            origin[1] + (0.5f - py) * layer[21],
                            height + (layer[22] + ((layer[23] - layer[22]) * 0x1p-32f) * random[4])};
                        const auto quaternion = multiply(orientation(normal, flags), random_orientation(layer, random));
                        const auto scale = layer[24] + (random[0] * 0x1p-32f) * (layer[25] - layer[24]);
                        if (!packed_pose(position, quaternion, scale, proof.generated_pose.bytes, failure)) {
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
        std::uint64_t world_key,
        const ModelStreamReader &extract,
        std::stop_token stop)
        : state(std::make_unique<State>(graph, draw, world_key, extract, stop)) {}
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
