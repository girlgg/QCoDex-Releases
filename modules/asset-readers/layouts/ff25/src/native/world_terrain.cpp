#include "world_source.hpp"
#include "model_record.hpp"
#include "fastfile/package.hpp"
#include "fastfile/zone/tables.hpp"
#include <qcodex/asset_readers/iw_fastfile/terrain.hpp>
#include <qcodex/asset/scene.hpp>
#include <bit>
#include <cstring>

namespace qcodex::asset_readers::ff25::native {
    namespace {
        namespace ff = fastfile;
        constexpr unsigned cells = 32;

        using Mask = std::array<std::uint32_t, cells>;

        /// @brief MP 08368E78–08369410。把跳过象限投到 L=0 的单元上，状态 2 只在未到深度上限时有子指针。
        bool descend(ff::ByteSpan block,
            size_t offset,
            unsigned depth,
            unsigned x,
            unsigned y,
            unsigned size,
            Mask &mask,
            Mask &special) {
            if (offset > block.size() || block.size() - offset < 4) {
                return false;
            }
            const auto flags = block[offset];
            const auto count = std::popcount(static_cast<unsigned>((flags >> 1) & ~flags & 0x55));
            const auto base = offset + ((2 * count + 5) & 28);
            size_t link = offset + 2;
            const auto half = size / 2;
            for (unsigned i = 0; i < 4; ++i) {
                const auto state = (flags >> (2 * i)) & 3;
                const auto left = x + (i & 1) * half;
                const auto top = y + (i >> 1) * half;
                if (state == 1) {
                    for (unsigned row = top; row < top + half; ++row) {
                        mask[row] &= ~(((1u << half) - 1) << left);
                    }
                } else if (state == 2 && depth > 1) {
                    if (link + 2 > block.size()) {
                        return false;
                    }
                    const auto child = base + 4 * ff::zone::decode<std::uint16_t>(block.subspan(link, 2));
                    if (!descend(block, child, depth - 1, left, top, half, mask, special)) {
                        return false;
                    }
                    link += 2;
                } else if (state == 2) {
                    // 08575574 仍提交记录，但另选首字。保留区域供后续核验，不能当作完整覆盖。
                    for (unsigned row = top; row < top + half; ++row) {
                        special[row] |= ((1u << half) - 1) << left;
                    }
                } else if (state == 3) {
                    return false;
                }
            }
            return true;
        }

        /// @brief 借用同源 VirtualCutoutMap 的目录与位页，验证两者与地形基础格对齐。
        bool cutout_pages(const ff::PackageGraph &graph,
            ff::zone::View header,
            unsigned columns,
            ff::ByteSpan &roots,
            ff::ByteSpan &blocks,
            diagnostics::Failure &failure) {
            const auto *profile = graph.model_layouts(header, failure);
            if (!profile) {
                return false;
            }
            const auto *layout = profile->features.root_for_extent(390, header.size);
            if (!layout) {
                failure = {"unsupported_layout", "FF25 terrain cutout map layout is unverified"};
                return false;
            }
            ff::ByteSpan bytes;
            if (!graph.bytes(header, bytes, failure)) {
                return false;
            }
            const auto number = [&](const char *key) {
                return ff::zone::decode<unsigned>(bytes.subspan(layout->wire.at(key), 4));
            };
            const auto pages = number("page_count");
            if (number("page_side") != 256 || number("columns") != columns || pages > columns * columns) {
                failure = {"unsupported_layout", "FF25 cutout pages do not match the terrain grid"};
                return false;
            }
            const auto read = [&](const char *name, size_t count, ff::ByteSpan &result) {
                const auto &field = *layout->child(name);
                std::optional<ff::zone::View> view;
                if (!graph.resolve(header, field.offset, view, failure)) {
                    return false;
                }
                if (ff::zone::decode<unsigned>(bytes.subspan(field.count_offset, 4)) != count ||
                    (view ? view->size : 0) != count * field.stride) {
                    failure = {"invalid_content", "FF25 cutout map table differs from its declared extent"};
                    return false;
                }
                return !view || graph.bytes(*view, result, failure);
            };
            return read("array_20", columns * columns, roots) && read("array_30", pages * 2048, blocks);
        }

        /// @brief 每个 256² 页按 8×4 位组成小端字，重排为公共地形裁切使用的 32 行。
        bool cutout_mask(ff::ByteSpan blocks, unsigned index, unsigned x, unsigned y, Mask &mask) {
            if (index >= 0xfffe) {
                mask.fill(index == 0xffff ? UINT32_MAX : 0u);
                return true;
            }
            constexpr unsigned page_bytes = 256 * 256 / 8;
            if (index >= blocks.size() / page_bytes) {
                return false;
            }
            const auto page = blocks.subspan(index * page_bytes, page_bytes);
            for (unsigned row = 0; row < cells; ++row) {
                const auto offset = ((y * cells + row) / 4 * 32 + x * 4) * 4 + row % 4;
                for (unsigned column = 0; column < 4; ++column) {
                    mask[row] |= unsigned(page[offset + 4 * column]) << (column * 8);
                }
            }
            return true;
        }

        /// @brief MP 08367ACD、08368828。两级偏移分别以 16 和 4 字节为单位。
        bool coverage(
            ff::ByteSpan blocks, unsigned index, unsigned depth, unsigned x, unsigned y, Mask &mask, Mask &special) {
            mask.fill(UINT32_MAX);
            if (index == 0xfffe) {
                mask.fill(0);
                return true;
            }
            if (index == 0xffff) {
                return true;
            }
            const auto start = index * 16;
            if (start > blocks.size() || blocks.size() - start < 144) {
                return false;
            }
            const auto length = ff::zone::decode<std::uint32_t>(blocks.subspan(start, 4));
            if (length < 144 || length > blocks.size() - start) {
                return false;
            }
            const auto block = blocks.subspan(start, length);
            const auto node = ff::zone::decode<std::uint16_t>(block.subspan(16 + (y * 8 + x) * 2, 2));
            if (node == 0xfffe) {
                mask.fill(0);
                return true;
            }
            return node == 0xffff || (depth && descend(block, 144 + 4 * node, depth, 0, 0, cells, mask, special));
        }
    }

    bool terrain_cutout_directory(const fastfile::PackageGraph &graph,
        fastfile::zone::View header,
        unsigned columns,
        fastfile::ByteSpan &directory,
        diagnostics::Failure &failure) {
        fastfile::ByteSpan blocks;
        return cutout_pages(graph, header, columns, directory, blocks, failure);
    }

    bool freeze_world_terrain(const fastfile::PackageGraph &graph,
        fastfile::zone::View header,
        const FeatureRecord &root,
        const fastfile::PackageGraph *cutout_graph,
        fastfile::zone::View cutout_header,
        asset::SceneTerrainTextureBindings &terrain,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        namespace ff = fastfile;
        const auto *chunks = root.child("chunks");
        if (!chunks || !chunks->element || !terrain.height_source || !terrain.high_lod_topology) {
            failure = {"unsupported_layout", "FF25 terrain requires a grid and height source"};
            return false;
        }
        const auto &layout = *chunks->element;
        const auto &wire = layout.wire;
        const auto &source = *terrain.height_source;
        if (!wire.fields.contains("terrain_levels") || source.banks.size() != 1 ||
            terrain.high_lod_topology->vertices_per_patch != 1089) {
            failure = {
                "unsupported_layout", "FF25 terrain grid, coverage layout or height bank selection is unverified"};
            return false;
        }
        ff::ByteSpan bytes;
        if (!graph.bytes(header, bytes, failure)) {
            return false;
        }
        const auto data = bytes.subspan(chunks->offset, wire.size);
        const auto integer = [&](const char *name) {
            return ff::zone::decode<std::uint32_t>(data.subspan(wire.at(name), 4));
        };
        const auto scalar = [&](const char *name) {
            return ff::zone::decode<float>(data.subspan(wire.at(name), 4));
        };
        const auto levels = integer("terrain_levels");
        if (levels < 4 || levels > 11) {
            failure = {"unsupported_layout", "FF25 terrain level count is outside the supported domain"};
            return false;
        }
        // 紧凑网格从独立裁切页读取每个基础格的占用，不含内联细分层。
        const bool masked = layout.child("field_88") != nullptr;
        const auto depth = masked ? integer("coverage_depth") : 0u;
        const auto columns = 1u << (levels - 4);
        const auto half = scalar("terrain_half_x"), cx = scalar("terrain_center_x"), cy = scalar("terrain_center_y");
        const auto &bank = source.banks.front();
        if (depth > 5 || (masked && columns != integer("coverage_columns")) || half != scalar("terrain_half_y") ||
            cx != source.bounds_midpoint[0] || cy != source.bounds_midpoint[1] || half != source.bounds_half_size[0] ||
            half != source.bounds_half_size[1] || bank.extent[0] != 2 * half || bank.extent[1] != 2 * half) {
            failure = {
                "unsupported_layout", "FF25 terrain coverage grid or VHM domain differs from supported terrain LODs"};
            return false;
        }
        const auto table = [&](const char *name, ff::ByteSpan &out) {
            const auto *field = layout.child(name);
            std::optional<ff::zone::View> view;
            if (!graph.resolve(header, chunks->offset + field->offset, view, failure)) {
                return false;
            }
            const auto count = ff::zone::decode<std::uint32_t>(data.subspan(field->count_offset, 4));
            if ((view ? view->size : 0) != size_t(count) * field->stride) {
                failure = {"invalid_content", "FF25 terrain coverage table differs from declared length"};
                return false;
            }
            return !view || graph.bytes(*view, out, failure);
        };
        ff::ByteSpan roots, blocks;
        if (masked) {
            if (!table("field_88", roots) || !table("field_98", blocks)) {
                return false;
            }
        } else if (cutout_graph && !cutout_pages(*cutout_graph, cutout_header, columns, roots, blocks, failure)) {
            return false;
        }
        if ((masked || cutout_graph) && roots.size() != columns * columns * 2) {
            failure = {"invalid_content", "FF25 terrain coverage root grid has invalid dimensions"};
            return false;
        }
        const auto side = columns * 8;
        std::vector<unsigned> words(2 + side * side);
        words[0] = side;
        words[1] = depth;
        for (unsigned y = 0; !roots.empty() && y < side; ++y) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            for (unsigned x = 0; x < side; ++x) {
                const auto region = (y / 8) * columns + x / 8;
                const auto index = ff::zone::decode<std::uint16_t>(roots.subspan(region * 2, 2));
                Mask mask{}, special{};
                const bool valid = masked ? coverage(blocks, index, depth, x % 8, y % 8, mask, special)
                                          : cutout_mask(blocks, index, x % 8, y % 8, mask);
                if (!valid) {
                    failure = {
                        "invalid_content", "FF25 terrain contains an invalid coverage node or unsupported quadrant"};
                    return false;
                }
                const auto record = 2 + y * side + x;
                if (mask == Mask{}) {
                    words[record] = 1;
                } else if (special != Mask{} || !std::ranges::all_of(mask, [](unsigned row) {
                    return row == UINT32_MAX;
                })) {
                    words[record] = static_cast<unsigned>(words.size());
                    words.insert(words.end(), mask.begin(), mask.end());
                    words.insert(words.end(), special.begin(), special.end());
                }
            }
        }
        // 原始行 +0x44 的常量块由 AVT 生产端复制，图像句柄必须从绑定表重新取得。
        ff::ByteSpan layers;
        const auto stride = layout.child("meshes")->stride;
        if (!table("meshes", layers)) {
            return false;
        }
        if ((stride != 584 && stride != 568) || terrain.layers.size() > layers.size() / stride) {
            failure = {"unsupported_layout", "FF terrain surface parameter block is unavailable"};
            return false;
        }
        const auto *images = root.child("images");
        std::optional<ff::zone::View> image_table;
        if (!graph.resolve(header, images->offset, image_table, failure)) {
            return false;
        }
        const auto start = words.size();
        words.resize(start + terrain.layers.size() * iw_fastfile::terrain_layer_words);
        const auto decals = words.size();
        words.resize(decals + terrain.projected_decals.size());
        const auto control = [&](std::optional<std::uint16_t> index, unsigned &value) {
            if (!index || !image_table) {
                return true;
            }
            std::optional<ff::zone::View> image;
            if (!graph.asset_field(
                    *image_table, std::size_t(*index) * images->stride, ff::zone::image_kind, image, failure)) {
                return false;
            }
            ff::ByteSpan image_bytes;
            if (image && !graph.bytes(*image, image_bytes, failure)) {
                return false;
            }
            if (image_bytes.size() >= 32) {
                value = ff::zone::decode<std::uint32_t>(image_bytes.subspan(28, 4));
            }
            return true;
        };
        for (std::size_t i = 0; i < terrain.layers.size(); ++i) {
            // 紧凑行仅复制已核验的 UV 变换，扩展行保留完整常量块。
            const auto size = stride == 568 ? 10 * sizeof(unsigned) : iw_fastfile::terrain_layer_words * 4;
            const auto row = layers.subspan(i * stride + 0x44, size);
            auto *layer = words.data() + start + i * iw_fastfile::terrain_layer_words;
            std::memcpy(layer, row.data(), row.size());
            // AVT 上传在复制后从图像头补入 NOG 和颜色的量化控制字。
            if (!control(terrain.layers[i][0], layer[22]) || !control(terrain.layers[i][1], layer[21])) {
                return false;
            }
        }
        for (std::size_t i = 0; i < terrain.projected_decals.size(); ++i) {
            if (!control(terrain.projected_decals[i][1], words[decals + i])) {
                return false;
            }
        }
        asset::ProviderPayload result{"iw_fastfile", std::string(iw_fastfile::terrain_mask_format), 2};
        result.bytes.resize(words.size() * 4);
        std::memcpy(result.bytes.data(), words.data(), result.bytes.size());
        terrain.coverage = std::move(result);
        return true;
    }
}
