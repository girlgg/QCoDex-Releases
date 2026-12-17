#include "world_height.hpp"
#include "model_record.hpp"
#include <qcodex/asset/scene.hpp>
#include <map>

namespace qcodex::asset_readers::ff25::native {
    namespace ff = fastfile;

    bool WorldHeightSampler::sample(float u,
        float v,
        std::uint32_t selected_level,
        float &elevation,
        asset::Vec3 &normal,
        diagnostics::Failure &failure) const {
        const auto coarse = width == 513 || width == 1025;
        float texture_u, texture_v, pixel_spacing;
        if (coarse) {
            texture_u = (1.0f - 1.0f / width) * u + 0.5f / width;
            texture_v = (1.0f - 1.0f / height) * v + 0.5f / height;
            pixel_spacing = domain_width / width;
        } else {
            if (!selected_level) {
                failure = {"invalid_content", "FF25 fine height page has no source quadtree level"};
                return false;
            }
            const auto side = 1u << selected_level;
            const auto cell_x = (std::min)(static_cast<std::uint32_t>(u * side), side - 1);
            const auto cell_y = (std::min)(static_cast<std::uint32_t>(v * side), side - 1);
            // 对应原生减去所选页坐标后Saturate；上界局部UV仍为1，不能用fract回到0。
            const auto local_u = std::clamp(u * side - cell_x, 0.0f, 1.0f);
            const auto local_v = std::clamp(v * side - cell_y, 0.0f, 1.0f);
            texture_u = (1.0f - 4.0f / width) * local_u + 2.5f / width;
            texture_v = (1.0f - 4.0f / height) * local_v + 2.5f / height;
            pixel_spacing = domain_width / (256 * side);
        }
        const auto px = texture_u * width - 0.5f, py = texture_v * height - 0.5f;
        const auto ix = static_cast<int>(std::floor(px)), iy = static_cast<int>(std::floor(py));
        const auto fx = px - std::floor(px), fy = py - std::floor(py);
        const auto texel = [&](int x, int y) {
            x = std::clamp(x, 0, static_cast<int>(width) - 1);
            y = std::clamp(y, 0, static_cast<int>(height) - 1);
            const auto at = std::size_t(y) * pitch + std::size_t(x) * 2;
            return float(std::uint16_t(bytes[at]) | (std::uint16_t(bytes[at + 1]) << 8)) / 65535.0f;
        };
        const auto bilinear = [&](int dx, int dy) {
            // 对应原生Gather的w,z,x,y权重，保留每个乘加的float精度。
            return texel(ix + dx, iy + dy + 1) * ((1 - fx) * fy) + texel(ix + dx + 1, iy + dy + 1) * (fx * fy) +
                texel(ix + dx + 1, iy + dy) * (fx * (1 - fy)) + texel(ix + dx, iy + dy) * ((1 - fx) * (1 - fy));
        };
        elevation = height_bias + bilinear(0, 0) * height_scale;
        normal = {-(bilinear(1, 0) - bilinear(-1, 0)) * height_scale,
            -(bilinear(0, 1) - bilinear(0, -1)) * height_scale,
            2 * pixel_spacing};
        const auto inverse = 1.0f / std::sqrt(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);
        for (auto &component : normal) {
            component *= inverse;
        }
        return true;
    }

    bool read_world_height_page_layout(const FeatureLayouts &layouts,
        ff::ByteSpan metadata,
        std::uint32_t resource_flags,
        WorldHeightPageLayout &output,
        diagnostics::Failure &failure) {
        const auto &description = layouts.records.at("VhmHeightTextureMetadata");
        const auto &wire = description.wire;
        const auto &values = description.constants;
        if (metadata.size() != wire.size) {
            failure = {"invalid_content", "FF25 VHM height texture metadata has invalid extent"};
            return false;
        }
        const auto width = ff::zone::decode<std::uint16_t>(metadata.subspan(wire.at("width"), 2));
        const auto height = ff::zone::decode<std::uint16_t>(metadata.subspan(wire.at("height"), 2));
        const auto tail = ff::zone::decode<std::uint32_t>(metadata.subspan(wire.at("reserved"), 4));
        const bool coarse = resource_flags == values.at("coarse_flags") &&
            (width == values.at("coarse_width_a") || width == values.at("coarse_width_b"));
        const bool fine = resource_flags == values.at("fine_flags") && width == values.at("fine_width");
        const auto matches_byte = [&](const char *name) {
            return metadata[wire.at(name)] == values.at(name);
        };
        if (width != height || (!coarse && !fine) || !matches_byte("field_08") || !matches_byte("field_09") ||
            !matches_byte("field_0a") || !matches_byte("field_0b") || tail != values.at("reserved")) {
            failure = {"semantic_unknown", "FF25 VHM height texture format or upload layout is unverified"};
            return false;
        }
        const auto align = [](std::uint64_t size, std::uint64_t alignment) {
            return (size + alignment - 1) & ~(alignment - 1);
        };
        const std::uint64_t texel_row_bytes = std::uint64_t{width} * 2;
        const auto row_bytes = fine ? align(texel_row_bytes, values.at("fine_pitch_alignment")) : texel_row_bytes;
        const auto upload_bytes =
            coarse ? align(row_bytes * height, values.at("coarse_upload_alignment")) : row_bytes * height;
        if (ff::zone::decode<std::uint32_t>(metadata.subspan(wire.at("upload_size"), 4)) != upload_bytes) {
            failure = {"invalid_content", "FF25 VHM height upload footprint differs from its metadata"};
            return false;
        }
        output = {width, height, static_cast<std::uint32_t>(row_bytes), static_cast<std::uint32_t>(upload_bytes)};
        return true;
    }

    namespace {
        /// @brief 绑定有确切尺寸的 VHM 表。零数量允许原槽为空。
        bool height_field(const ff::PackageGraph &graph,
            ff::zone::View parent,
            std::size_t slot,
            std::size_t extent,
            ff::zone::View &view,
            ff::ByteSpan &bytes,
            diagnostics::Failure &failure) {
            std::optional<ff::zone::View> target;
            if (!graph.resolve(parent, slot, target, failure)) {
                return false;
            }
            if ((target ? target->size : 0) != extent) {
                failure = {"invalid_content", "FF25 VHM bound field differs from its declared extent"};
                return false;
            }
            if (target) {
                view = *target;
                return graph.bytes(view, bytes, failure);
            }
            view = {};
            bytes = {};
            return true;
        }

        /// @brief 保留有效 texel，行间和尾部填充不参与采样。
        bool read_height_page(const ff::PackageGraph &graph,
            ff::zone::View view,
            const StreamReader &read_stream,
            asset::SceneTerrainHeightPage &page,
            diagnostics::Failure &failure) {
            const auto *layouts = graph.model_layouts(view, failure);
            if (!layouts) {
                return false;
            }
            if (!layouts->feature_failure.code.empty()) {
                failure = layouts->feature_failure;
                return false;
            }
            const auto &buffer = layouts->features.buffer;
            const auto &wire = buffer.wire;
            ff::ByteSpan header;
            if (!graph.bytes(view, header, failure)) {
                return false;
            }
            if (header.size() != wire.size) {
                failure = {"invalid_content", "FF25 VHM resource header has invalid extent"};
                return false;
            }
            const auto active = ff::zone::decode<std::int32_t>(header.subspan(wire.at("active"), 4));
            const auto flags = ff::zone::decode<std::uint32_t>(header.subspan(wire.at("flags"), 4));
            ff::zone::View field;
            ff::ByteSpan metadata, encoded;
            WorldHeightPageLayout layout;
            if (!height_field(
                    graph, view, wire.at("inline_bytes"), buffer.inline_extent(flags), field, metadata, failure) ||
                !read_world_height_page_layout(layouts->features, metadata, flags, layout, failure)) {
                return false;
            }

            StreamData streamed;
            if (active < buffer.byte_source_below) {
                if (ff::zone::decode<std::uint32_t>(header.subspan(wire.at("serialized_size"), 4)) !=
                    layout.upload_bytes) {
                    failure = {"invalid_content", "FF25 VHM resident page differs from its declared upload size"};
                    return false;
                }
                if (!height_field(
                        graph, view, wire.at("external_bytes"), layout.upload_bytes, field, encoded, failure)) {
                    return false;
                }
            } else {
                const auto storage = ff::zone::decode<std::uint64_t>(header.subspan(wire.at("stream_key"), 8));
                page.stream_key = storage;
                if (!read_stream || !storage) {
                    failure = {"missing_stream", "FF25 VHM declares a nonresident height page without local bytes"};
                    return false;
                }
                if (!read_stream(storage, layout.upload_bytes, streamed, failure)) {
                    return false;
                }
                encoded = streamed.bytes;
            }
            if (encoded.size() != layout.upload_bytes) {
                failure = {"invalid_content", "FF25 VHM page size does not match its verified upload layout"};
                return false;
            }

            page.width = layout.width;
            page.height = layout.height;
            const auto active_row_bytes = std::size_t{layout.width} * 2;
            page.texels.reserve(active_row_bytes * layout.height);
            for (std::size_t y = 0; y < layout.height; ++y) {
                const auto row = encoded.subspan(y * layout.row_bytes, active_row_bytes);
                page.texels.insert(page.texels.end(), row.begin(), row.end());
            }
            return true;
        }
    }

    bool read_world_height_source(const ff::PackageGraph &graph,
        ff::zone::View view,
        const asset::AssetRef &source,
        const StreamReader &read_stream,
        asset::SceneTerrainHeightSource &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        ff::ByteSpan root;
        if (!graph.bytes(view, root, failure)) {
            return false;
        }
        const auto *source_layout = graph.model_layouts(view, failure);
        if (!source_layout) {
            return false;
        }
        const auto *layout = source_layout->features.root_for_extent(118, view.size);
        if (!layout) {
            failure = {"unsupported_layout", "FF25 VHM root differs from its verified layouts"};
            return false;
        }

        asset::SceneTerrainHeightSource result;
        result.source = source;
        // SP 087ADEEB / MP 0855B81B 用中心和半长计算原始 XY 高度查询范围。
        // SP 087AE2F7 / MP 0855BC27 读取根中同一高度变换的量程与偏置。
        constexpr std::string_view midpoint[] = {"midpoint_x", "midpoint_y", "midpoint_z"};
        constexpr std::string_view half_size[] = {"half_size_x", "half_size_y", "half_size_z"};
        for (std::size_t axis = 0; axis < 3; ++axis) {
            result.bounds_midpoint[axis] = ff::zone::decode<float>(root.subspan(layout->wire.at(midpoint[axis]), 4));
            result.bounds_half_size[axis] = ff::zone::decode<float>(root.subspan(layout->wire.at(half_size[axis]), 4));
        }
        result.height_bias = ff::zone::decode<float>(root.subspan(layout->wire.at("height_bias"), 4));
        result.height_scale = ff::zone::decode<float>(root.subspan(layout->wire.at("height_scale"), 4));
        const auto &banks_field = *layout->child("banks");
        const auto &bank_layout = *banks_field.element;
        const auto &node_table = *bank_layout.child("nodes");
        const auto page_slot = node_table.element->child("page")->offset;
        const auto bank_count =
            ff::zone::decode<std::uint32_t>(root.subspan(banks_field.count_offset, banks_field.count_width));
        const auto bank_bytes = banks_field.stride;
        ff::zone::View table;
        ff::ByteSpan banks;
        if (!height_field(
                graph, view, banks_field.offset, std::size_t{bank_count} * bank_bytes, table, banks, failure)) {
            return false;
        }

        std::map<ff::zone::View, std::uint32_t> source_pages;
        result.banks.reserve(bank_count);
        for (std::size_t bank = 0; bank < bank_count; ++bank) {
            ff::zone::View bank_view;
            if (!graph.subview(table, bank * bank_bytes, bank_bytes, bank_view, failure)) {
                return false;
            }
            const auto row = banks.subspan(bank * bank_bytes, bank_bytes);
            auto &prepared = result.banks.emplace_back();
            prepared.selector = row[bank_layout.wire.at("selector")];
            prepared.levels = row[bank_layout.wire.at("levels")];
            if (row[bank_layout.wire.at("mode")] != bank_layout.constants.at("height_mode") || prepared.levels == 0 ||
                prepared.levels > bank_layout.constants.at("maximum_levels")) {
                failure = {"unsupported_layout", "FF25 VHM bank uses an unverified height page layout"};
                return false;
            }
            prepared.extent = {ff::zone::decode<float>(row.subspan(bank_layout.wire.at("extent_x"), 4)),
                ff::zone::decode<float>(row.subspan(bank_layout.wire.at("extent_y"), 4))};
            const auto node_count =
                ff::zone::decode<std::uint32_t>(row.subspan(node_table.count_offset, node_table.count_width));
            if (node_count != ((1u << (prepared.levels * 2)) - 1) / 3) {
                failure = {"invalid_content", "FF25 VHM node count differs from its declared quadtree depth"};
                return false;
            }
            ff::zone::View nodes;
            ff::ByteSpan node_slots;
            if (!height_field(graph,
                    bank_view,
                    node_table.offset,
                    std::size_t{node_count} * node_table.stride,
                    nodes,
                    node_slots,
                    failure)) {
                return false;
            }

            prepared.nodes.resize(node_count);
            for (std::size_t node = 0; node < node_count; ++node) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                std::optional<ff::zone::View> occurrence;
                if (!graph.resolve(nodes, node * node_table.stride + page_slot, occurrence, failure)) {
                    return false;
                }
                if (!occurrence) {
                    continue;
                }

                const auto [source_page, added] =
                    source_pages.try_emplace(*occurrence, static_cast<std::uint32_t>(result.pages.size()));
                if (added) {
                    auto &page = result.pages.emplace_back();
                    diagnostics::Failure page_failure;
                    if (!read_height_page(graph, *occurrence, read_stream, page, page_failure)) {
                        if (!asset::isolatable_content_error(page_failure.code) && page_failure.code != "invalid_stream") {
                            failure = std::move(page_failure);
                            return false;
                        }
                        page.diagnostic = asset::DataDiagnostic{page_failure.code, page_failure.message};
                    }
                }
                prepared.nodes[node] = source_page->second;
            }
        }
        if (!result.valid()) {
            failure = {"invalid_content", "FF25 VHM world bounds, height transform or prepared page references are invalid"};
            return false;
        }
        output = std::move(result);
        return true;
    }
}
