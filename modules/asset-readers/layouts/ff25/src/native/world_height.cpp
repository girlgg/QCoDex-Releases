#include "world_height.hpp"
#include <qcodex/asset/scene.hpp>
#include <map>

namespace qcodex::asset_readers::ff25::native {
    namespace ff = fastfile;

    bool read_world_height_page_layout(ff::ByteSpan metadata,
        std::uint32_t resource_flags,
        WorldHeightPageLayout &output,
        diagnostics::Failure &failure) {
        if (metadata.size() != 16) {
            failure = {"invalid_content", "FF25 VHM height texture metadata has invalid extent"};
            return false;
        }
        const auto width = ff::zone::decode<std::uint16_t>(metadata.subspan(4, 2));
        const auto height = ff::zone::decode<std::uint16_t>(metadata.subspan(6, 2));
        const auto tail = ff::zone::decode<std::uint32_t>(metadata.subspan(12, 4));
        const bool coarse = resource_flags == 0x289 && (width == 513 || width == 1025);
        const bool fine = resource_flags == 0x389 && width == 260;
        if (width != height || (!coarse && !fine) || metadata[8] != 1 || metadata[9] != 0 || metadata[10] != 1 ||
            metadata[11] != 12 || tail) {
            failure = {"semantic_unknown", "FF25 VHM height texture format or upload layout is unverified"};
            return false;
        }
        const std::uint32_t texel_row_bytes = std::uint32_t{width} * 2;
        const auto row_bytes = fine ? (texel_row_bytes + 255) & ~255u : texel_row_bytes;
        const auto upload_bytes = coarse ? (row_bytes * height + 15) & ~15u : row_bytes * height;
        if (ff::zone::decode<std::uint32_t>(metadata.first(4)) != upload_bytes) {
            failure = {"invalid_content", "FF25 VHM height upload footprint differs from its metadata"};
            return false;
        }
        output = {width, height, row_bytes, upload_bytes};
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
            ff::ByteSpan header;
            if (!graph.bytes(view, header, failure)) {
                return false;
            }
            if (header.size() != 40) {
                failure = {"invalid_content", "FF25 VHM resource header has invalid extent"};
                return false;
            }
            const auto storage = ff::zone::decode<std::uint64_t>(header.first(8));
            const auto flags = ff::zone::decode<std::uint32_t>(header.subspan(32, 4));
            ff::zone::View field;
            ff::ByteSpan metadata, encoded;
            WorldHeightPageLayout layout;
            if (!height_field(graph, view, 8, (flags >> 5) & 0xfffffff0u, field, metadata, failure) ||
                !read_world_height_page_layout(metadata, flags, layout, failure)) {
                return false;
            }

            StreamData streamed;
            if ((storage >> 63) != 0) {
                if (static_cast<std::uint32_t>(storage) != layout.upload_bytes) {
                    failure = {"invalid_content", "FF25 VHM resident page differs from its declared upload size"};
                    return false;
                }
                if (!height_field(graph, view, 16, layout.upload_bytes, field, encoded, failure)) {
                    return false;
                }
            } else {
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
        if (root.size() != 80 && root.size() != 64) {
            failure = {"unsupported_layout", "FF25 VHM root differs from its verified layouts"};
            return false;
        }

        asset::SceneTerrainHeightSource result;
        result.source = source;
        // SP 087ADEEB / MP 0855B81B 用中心和半长计算原始 XY 高度查询范围。
        // SP 087AE2F7 / MP 0855BC27 读取根中同一高度变换的量程与偏置。
        for (std::size_t axis = 0; axis < 3; ++axis) {
            result.bounds_midpoint[axis] = ff::zone::decode<float>(root.subspan(0x08 + axis * 4, 4));
            result.bounds_half_size[axis] = ff::zone::decode<float>(root.subspan(0x14 + axis * 4, 4));
        }
        result.height_bias = ff::zone::decode<float>(root.subspan(0x2c, 4));
        result.height_scale = ff::zone::decode<float>(root.subspan(0x30, 4));
        const auto bank_count = ff::zone::decode<std::uint32_t>(root.subspan(0x34, 4));
        const std::size_t bank_bytes = root.size() == 80 ? 80 : 56;
        ff::zone::View table;
        ff::ByteSpan banks;
        if (!height_field(graph, view, 0x38, std::size_t{bank_count} * bank_bytes, table, banks, failure)) {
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
            prepared.selector = row[0];
            prepared.levels = row[5];
            if (row[4] != 2 || prepared.levels == 0 || prepared.levels > 8) {
                failure = {"unsupported_layout", "FF25 VHM bank uses an unverified height page layout"};
                return false;
            }
            prepared.extent = {ff::zone::decode<float>(row.subspan(8, 4)),
                ff::zone::decode<float>(row.subspan(12, 4))};
            const auto node_count = ff::zone::decode<std::uint32_t>(row.subspan(0x10, 4));
            if (node_count != ((1u << (prepared.levels * 2)) - 1) / 3) {
                failure = {"invalid_content", "FF25 VHM node count differs from its declared quadtree depth"};
                return false;
            }
            ff::zone::View nodes;
            ff::ByteSpan node_slots;
            if (!height_field(graph, bank_view, 0x18, std::size_t{node_count} * 8, nodes, node_slots, failure)) {
                return false;
            }

            prepared.nodes.resize(node_count);
            for (std::size_t node = 0; node < node_count; ++node) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                std::optional<ff::zone::View> occurrence;
                if (!graph.resolve(nodes, node * 8, occurrence, failure)) {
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
