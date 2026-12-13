#include "sun_shadow.hpp"
#include "serialization/structured_layouts.hpp"

#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <bit>
#include <cmath>
#include <map>

namespace qcodex::asset_readers::ff24::native {
    namespace {
        std::uint32_t read_word(ByteSpan bytes, std::size_t offset) {
            return std::uint32_t(bytes[offset]) | (std::uint32_t(bytes[offset + 1]) << 8) |
                (std::uint32_t(bytes[offset + 2]) << 16) | (std::uint32_t(bytes[offset + 3]) << 24);
        }

        float read_float(ByteSpan bytes, std::size_t offset) {
            return std::bit_cast<float>(read_word(bytes, offset));
        }

        using Node = std::array<std::uint32_t, 4>;
        constexpr auto leaf_flag = 0x80000000u;
        constexpr auto planar_flag = 0x40000000u;

        /** @brief 将 cs_update_msm_prepassed 的树布局转换为公共四叉节点及线性深度叶。 */
        class SunDepthTreeReader {
        public:
            SunDepthTreeReader(ByteSpan tree, std::vector<Node> &nodes, bool planar)
                : tree(tree), nodes(nodes), planar(planar) {}

            bool decode(std::uint32_t &output) {
                Node children{};
                const auto stride = planar ? 10u : 8u;
                for (std::uint32_t i = 0; i < children.size(); ++i) {
                    if (!node(32 + i * stride, 3, 0, 0, children[i])) {
                        return false;
                    }
                }
                output = append(children);
                return true;
            }

        private:
            std::uint32_t append(Node value) {
                const auto index = static_cast<std::uint32_t>(nodes.size());
                nodes.push_back(value);
                return index;
            }

            bool node(std::size_t at,
                std::uint32_t kind,
                std::size_t inherited,
                std::uint32_t depth,
                std::uint32_t &output) {
                if (kind == 0) {
                    return leaf(inherited, output);
                }
                if (kind == 2 || depth == 9) {
                    return leaf(at, output);
                }
                if (at > tree.size() || tree.size() - at < 4) {
                    return false;
                }
                const auto record = read_word(tree, at);
                const auto fallback = kind == 3 ? at + 4 : inherited;
                auto child_offset = at + (record >> 8);
                Node children{};
                for (std::uint32_t i = 0; i < children.size(); ++i) {
                    const auto child_kind = (record >> (i * 2)) & 3u;
                    if (!node(child_offset, child_kind, fallback, depth + 1, children[i])) {
                        return false;
                    }
                    child_offset += (child_kind & 1u) * 4 + ((child_kind >> 1) & 1u) * (planar ? 6u : 2u);
                }
                output = append(children);
                return true;
            }

            bool leaf(std::size_t at, std::uint32_t &output) {
                const auto width = planar ? 6u : 2u;
                if (at < 32 || at > tree.size() || tree.size() - at < width) {
                    return false;
                }
                const auto lower = std::uint32_t(tree[at]) | (std::uint32_t(tree[at + 1]) << 8);
                const auto z = float(lower) / 65535.f;
                if (!planar) {
                    output = append({leaf_flag, std::bit_cast<std::uint32_t>(z), 0, 0});
                    return true;
                }
                const auto upper = read_word(tree, at) >> 16;
                const auto intercept = std::uint32_t(tree[at + 4]) | (std::uint32_t(tree[at + 5]) << 8);
                const auto angle = float(upper & 0x3fffu) / 16383.f;
                const auto x = upper & 0x4000u ? -angle : angle;
                const auto y = upper & 0x8000u ? angle - 1.f : 1.f - angle;
                const auto scale = std::sqrt(std::max(0.f, 1.f - z * z)) / std::hypot(x, y);
                output = append({leaf_flag | planar_flag | std::bit_cast<std::uint32_t>(z),
                    std::bit_cast<std::uint32_t>(x * scale),
                    std::bit_cast<std::uint32_t>(y * scale),
                    std::bit_cast<std::uint32_t>(float(intercept) * (4.f / 65535.f) - 2.f)});
                return true;
            }

            ByteSpan tree;
            std::vector<Node> &nodes;
            bool planar;
        };

        bool append_sun_depth_tree(ByteSpan tree,
            float world_high,
            float world_inv,
            std::vector<Node> &nodes,
            std::uint32_t &output,
            diagnostics::Failure &failure) {
            if (tree.size() < 32) {
                failure = {"invalid_content", "FF24 compressed sun shadow tree has no complete header"};
                return false;
            }
            const auto layout = read_word(tree, 4);
            const auto mode = layout >> 29;
            const auto extent = layout & 0x1fffffffu;
            const auto tree_high = read_float(tree, 20);
            const auto tree_inv = read_float(tree, 24);
            if (!std::has_single_bit(extent) || extent < 2 || !std::isfinite(tree_high) ||
                !std::isfinite(tree_inv) || !(tree_inv > 0.f)) {
                failure = {"invalid_content", "FF24 compressed sun shadow tree has invalid bounds or depth"};
                return false;
            }
            if (mode != 1 && mode != 2) {
                failure = {"unsupported_layout", "FF24 compressed sun shadow tree encoding is unsupported"};
                return false;
            }
            SunDepthTreeReader reader(tree, nodes, mode == 2);
            std::uint32_t node;
            if (!reader.decode(node)) {
                failure = {"invalid_content", "FF24 compressed sun shadow tree contains a leaf outside its bounds"};
                return false;
            }
            output = static_cast<std::uint32_t>(nodes.size());
            nodes.push_back({node, std::bit_cast<std::uint32_t>(world_inv / tree_inv),
                std::bit_cast<std::uint32_t>((world_high - tree_high) * world_inv), extent});
            return true;
        }
    }

    bool sun_shadow_projection(const iw_fastfile::RecordLayout &layout,
        ByteSpan header,
        std::array<std::array<float, 4>, 3> &projection,
        float &span,
        diagnostics::Failure &failure) {
        span = float(read_word(header, layout.at("resolution"))) * read_float(header, layout.at("texel_span"));
        const auto offset_u = read_float(header, layout.at("offset_u"));
        const auto offset_v = read_float(header, layout.at("offset_v"));
        const auto depth_at = layout.at("depth_axis");
        std::array depth{
            read_float(header, depth_at), read_float(header, depth_at + 4), read_float(header, depth_at + 8)};
        if (!(span > 0) || !std::isfinite(span) || !std::isfinite(offset_u) || !std::isfinite(offset_v) ||
            !std::ranges::all_of(depth, [](float value) { return std::isfinite(value); })) {
            failure = {"invalid_content", "FF24 compressed sun shadow has invalid original projection inputs"};
            return false;
        }
        if (depth == std::array{0.0f, 0.0f, 0.0f}) {
            depth[2] = 1.0f;
        }
        auto u = std::abs(depth[2]) > 0.9f ? std::array{0.0f, -depth[2], depth[1]}
                                           : std::array{-depth[1], depth[0], 0.0f};
        const auto u_length = std::sqrt(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
        if (!(u_length > 0) || !std::isfinite(u_length)) {
            failure = {"invalid_content", "FF24 compressed sun shadow has an invalid original projection axis"};
            return false;
        }
        for (auto &value : u) {
            value /= u_length;
        }
        const std::array v{depth[1] * u[2] - depth[2] * u[1],
            depth[2] * u[0] - depth[0] * u[2],
            depth[0] * u[1] - depth[1] * u[0]};
        projection = {{{u[0] / span, u[1] / span, u[2] / span, .5f - offset_u / span},
            {-v[0] / span, -v[1] / span, -v[2] / span, .5f + offset_v / span},
            {depth[0], depth[1], depth[2], 0.f}}};
        return true;
    }

    bool read_sun_shadow_zone(const serialization::Memory &memory,
        std::size_t zone,
        std::optional<SunShadowZone> &output,
        diagnostics::Failure &failure) {
        const auto &slot = *memory.configuration_record("GraphicsZone").child("compressed_sun_shadow");
        const auto &shadow_layout = *slot.element;
        const auto &wire = shadow_layout.layout;
        const auto &indices_field = *shadow_layout.child("root_indices");
        const auto &offsets_field = *shadow_layout.child("root_offsets");
        const auto &payload_field = *shadow_layout.child("payload");
        std::optional<std::size_t> shadow;
        if (!memory.resolve(zone + slot.offset, wire.size, shadow, failure)) {
            return false;
        }
        if (!shadow) {
            return true;
        }
        ByteSpan header;
        if (!memory.bytes(*shadow, wire.size, header, failure)) {
            return false;
        }
        SunShadowZone result;
        const auto u16_at = [&](std::size_t offset) {
            return static_cast<std::uint16_t>(std::uint16_t{header[offset]} | (std::uint16_t{header[offset + 1]} << 8));
        };
        result.declared_bytes = read_word(header, payload_field.count_offset);
        result.streaming_key = u16_at(wire.at("streaming_key"));
        result.candidate = header[wire.at("candidate")];
        if (!result.declared_bytes) {
            output = std::move(result);
            return true;
        }
        std::optional<std::size_t> address;
        if (!memory.resolve(*shadow + payload_field.offset, result.declared_bytes, address, failure)) {
            return false;
        }
        if (!address) {
            failure = {"missing_dependency", "FF24 compressed sun shadow zone has no declared payload"};
            return false;
        }
        serialization::Memory::OriginalRead read_original;
        if (!memory.open_original_payload(*address, result.declared_bytes, read_original, failure)) {
            return false;
        }
        const auto count = u16_at(indices_field.count_offset);
        if (count == 0) {
            output = std::move(result);
            return true;
        }
        std::optional<std::size_t> roots, offsets;
        const auto root_bytes = count * indices_field.stride;
        const auto offset_bytes = count * offsets_field.stride;
        if (!memory.resolve(*shadow + indices_field.offset, root_bytes, roots, failure) ||
            !memory.resolve(*shadow + offsets_field.offset, offset_bytes, offsets, failure)) {
            return false;
        }
        if (!roots || !offsets) {
            failure = {"missing_dependency", "FF24 compressed sun shadow zone has no root index or offset table"};
            return false;
        }
        ByteSpan root_table, offset_table;
        if (!memory.bytes(*roots, root_bytes, root_table, failure) ||
            !memory.bytes(*offsets, offset_bytes, offset_table, failure)) {
            return false;
        }
        result.payload.resize(result.declared_bytes);
        if (!read_original(0, result.payload, failure)) {
            return false;
        }
        result.roots.reserve(count);
        const auto &tree = memory.configuration_record("GraphicsZoneShadowTree").layout;
        const auto index_field = indices_field.element->layout.at("index");
        const auto offset_field = offsets_field.element->layout.at("offset");
        const auto root_index_mask = static_cast<std::uint32_t>(shadow_layout.constants.at("root_index_mask"));
        const auto tree_extent_mask = static_cast<std::uint32_t>(shadow_layout.constants.at("tree_extent_mask"));
        const auto tree_encoding_shift = shadow_layout.constants.at("tree_encoding_shift");
        for (std::uint32_t i = 0; i < count; ++i) {
            const auto index = read_word(root_table, i * indices_field.stride + index_field) & root_index_mask;
            const auto offset = read_word(offset_table, i * offsets_field.stride + offset_field);
            if (offset > result.payload.size() || result.payload.size() - offset < tree.size) {
                failure = {"invalid_content", "FF24 compressed sun shadow zone tree header exceeds its byte range"};
                return false;
            }
            const auto size = read_word(result.payload, offset + tree.at("serialized_size"));
            const auto layout = read_word(result.payload, offset + tree.at("layout"));
            if (size < tree.size || size > result.payload.size() - offset) {
                failure = {"invalid_content", "FF24 compressed sun shadow zone tree exceeds its byte range"};
                return false;
            }
            result.roots.push_back({index, offset, size, layout & tree_extent_mask, layout >> tree_encoding_shift});
        }
        output = std::move(result);
        return true;
    }

    bool select_sun_shadow_stream_roots(std::span<const SunShadowZone> zones,
        std::uint32_t root_count,
        std::uint32_t lanes,
        std::vector<SunShadowStreamRoot> &output,
        diagnostics::Failure &failure) {
        using Candidate = std::pair<ByteSpan, const SunShadowZone *>;
        struct Group {
            std::uint16_t key;
            std::array<Candidate, 3> candidates{};
        };
        std::map<std::uint32_t, std::vector<Group>> roots;
        for (const auto &zone : zones) {
            if (!zone.unconditionally_active()) {
                continue;
            }
            const auto kind = zone.candidate & 3u;
            const auto lane = kind == 3 ? 0u : kind;
            for (const auto &root : zone.roots) {
                if (root.index >= root_count || root.index >= 2048) {
                    failure = {"invalid_content", "FF24 compressed sun shadow zone root exceeds the World table"};
                    return false;
                }
                auto &groups = roots[root.index];
                auto group = std::ranges::find(groups, zone.streaming_key, &Group::key);
                if (group == groups.end()) {
                    group = groups.insert(group, Group{zone.streaming_key});
                }
                auto &target = group->candidates[lane];
                if (target.second) {
                    failure = {"unsupported_layout", "FF24 compressed sun shadow candidate order depends on pending loads"};
                    return false;
                }
                target = {ByteSpan(zone.payload).subspan(root.offset, root.size), &zone};
            }
        }
        std::vector<SunShadowStreamRoot> selected;
        selected.reserve(roots.size());
        for (const auto &[index, groups] : roots) {
            SunShadowStreamRoot root{index, {}};
            std::size_t count = 0;
            for (const auto &group : groups) {
                const auto &candidate = group.candidates[0].second ? group.candidates[0] : group.candidates[1];
                if (candidate.second) {
                    if (count == lanes) {
                        failure = {"invalid_content", "FF24 compressed sun shadow has too many active root candidates"};
                        return false;
                    }
                    root.trees[count++] = candidate;
                }
            }
            if (count == 0) {
                for (const auto &group : groups) {
                    if (group.candidates[2].second) {
                        if (count == lanes) {
                            failure = {"invalid_content", "FF24 compressed sun shadow has too many fallback root candidates"};
                            return false;
                        }
                        root.trees[count++] = group.candidates[2];
                    }
                }
            }
            selected.push_back(root);
        }
        output = std::move(selected);
        return true;
    }

    bool read_world_sun_depth(const serialization::Memory &memory,
        std::size_t world,
        const asset::AssetRef &source,
        std::span<const SunShadowZone> zones,
        std::optional<asset::SceneProjectedSunDepth> &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        const auto &entry = *memory.configuration_record("GraphicsMap").child("compressed_sun_shadow");
        const auto &layout = *entry.element;
        const auto &payload = *layout.child("payload");
        const auto shadow = world + entry.offset;
        ByteSpan header;
        if (!memory.bytes(shadow, layout.layout.size, header, failure)) {
            return false;
        }
        const auto size = read_word(header, payload.count_offset);
        const auto flags = header[layout.layout.at("flags")];
        if (!size || !(flags & layout.constants.at("enabled_mask"))) {
            return true;
        }
        std::optional<std::size_t> address;
        if (!memory.resolve(shadow + payload.offset, size, address, failure)) {
            return false;
        }
        if (!address || size < 32) {
            failure = {"invalid_content", "FF24 compressed sun shadow has no complete World buffer"};
            return false;
        }
        ByteSpan bytes;
        if (!memory.bytes(*address, size, bytes, failure)) {
            return false;
        }
        asset::SceneProjectedSunDepth result;
        result.source = source;
        float span;
        if (!sun_shadow_projection(layout.layout, header, result.projection, span, failure)) {
            return false;
        }
        result.extent = read_word(bytes, 4) & 0x1fffffffu;
        const auto grid = read_word(bytes, 12);
        result.tile_extent = 1u << (grid & 31u);
        const auto pitch = 1u << ((grid >> 16) & 31u);
        const auto stride = 1ull << (read_word(bytes, 16) & 31u);
        const auto root_lanes = std::min(4ull, stride);
        const auto tiles = (std::uint64_t(result.extent) + result.tile_extent - 1) / result.tile_extent;
        const auto available_entries = (size - 32) / 4;
        if (tiles == 0 || tiles > pitch || pitch * (tiles - 1) + tiles > available_entries / stride) {
            failure = {"invalid_content", "FF24 compressed sun shadow root table exceeds the World buffer"};
            return false;
        }
        const auto world_high = read_float(bytes, 20);
        const auto world_inv = read_float(bytes, 24);
        if (!std::isfinite(world_high) || !std::isfinite(world_inv) || !(world_inv > 0.f)) {
            failure = {"invalid_content", "FF24 compressed sun shadow World depth normalization is invalid"};
            return false;
        }
        for (auto &axis : result.projection[2]) {
            axis *= world_inv;
        }
        result.projection[2][3] += world_high * world_inv;
        result.nodes.push_back({leaf_flag, 0, 0, 0});
        result.tiles.resize(tiles * tiles);
        std::vector<SunShadowStreamRoot> stream;
        const auto last_row = pitch * (tiles - 1) + tiles;
        if ((flags & layout.constants.at("streaming_mask")) &&
            !select_sun_shadow_stream_roots(
                zones, static_cast<std::uint32_t>(last_row), static_cast<std::uint32_t>(root_lanes), stream, failure)) {
            return false;
        }
        auto streamed = stream.begin();
        for (std::size_t y = 0; y < tiles; ++y) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            for (std::size_t x = 0; x < tiles; ++x) {
                auto &destination = result.tiles[y * tiles + x];
                const auto root_index = y * pitch + x;
                if (streamed != stream.end() && streamed->index == root_index) {
                    for (std::size_t lane = 0; lane < root_lanes; ++lane) {
                        const auto &[tree, zone] = streamed->trees[lane];
                        if (!zone) {
                            break;
                        }
                        if (!append_sun_depth_tree(tree, world_high, world_inv, result.nodes, destination[lane], failure)) {
                            return false;
                        }
                        if (zone->source && std::ranges::find(result.streaming_sources, *zone->source) ==
                                result.streaming_sources.end()) {
                            result.streaming_sources.push_back(*zone->source);
                        }
                    }
                    ++result.streamed_roots;
                    ++streamed;
                    continue;
                }
                for (std::size_t lane = 0; lane < root_lanes; ++lane) {
                    const auto entry = read_word(bytes, 32 + 4 * (root_index * stride + lane));
                    if (!entry) {
                        continue;
                    }
                    if (entry & leaf_flag) {
                        const auto offset = entry & 0x3fffffffu;
                        if (offset > size || size - offset < 32) {
                            failure = {"invalid_content", "FF24 compressed sun shadow tree is outside the World buffer"};
                            return false;
                        }
                        const auto tree_size = read_word(bytes, offset);
                        if (tree_size < 32 || tree_size > size - offset) {
                            failure = {"invalid_content", "FF24 compressed sun shadow tree exceeds the World buffer"};
                            return false;
                        }
                        if (!append_sun_depth_tree(bytes.subspan(offset, tree_size), world_high, world_inv,
                                result.nodes, destination[lane], failure)) {
                            return false;
                        }
                    } else {
                        const auto node = static_cast<std::uint32_t>(result.nodes.size());
                        result.nodes.push_back({leaf_flag, entry, 0, 0});
                        destination[lane] = static_cast<std::uint32_t>(result.nodes.size());
                        result.nodes.push_back({node, std::bit_cast<std::uint32_t>(1.f), 0, result.tile_extent});
                    }
                    if ((entry & 0xc0000000u) != 0xc0000000u) {
                        break;
                    }
                }
            }
        }
        if (streamed != stream.end()) {
            failure = {"invalid_content", "FF24 compressed sun shadow streamed root is outside the active grid"};
            return false;
        }
        if (result.nodes.size() > 1) {
            output = std::move(result);
        }
        return true;
    }
}
