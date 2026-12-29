#include "frame.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/pipeline/bf_programs.hpp>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <map>

namespace qcodex::pipeline::bf {
    using namespace render;
    namespace {
        using Words = std::span<const std::uint32_t>;
        using Job = std::array<std::uint32_t, 4>;

        using Point = std::array<float, 3>;
        constexpr std::uint32_t default_probe = UINT32_MAX;
        constexpr std::array offsets{0u, 1u, 8u, 9u, 64u, 65u, 72u, 73u};

        /** @brief 四个系数向量共享八个角和分数。缺少邻居时使用默认探针。 */
        struct Interpolation {
            std::uint32_t base = default_probe;
            Point fraction{};
            std::uint32_t first = 0;
            std::uint32_t count = 0;
        };

        struct Cell {
            Point origin;
            float edge;
            Words tree, indices;
            std::uint32_t first_brick, levels;
        };

        struct Stitch {
            std::size_t cell;
            std::uint32_t direction;
            Point position;
            Interpolation update;
        };

        std::uint32_t unpack(std::uint32_t target) {
            return (target & 65535u) * 512 + (target >> 16);
        }

        /** @brief ed16974f 的完整邻格查找。只在下层存在对应地址时进入子节点。 */
        bool locate(const Cell &cell, Point position, Interpolation &update) {
            for (std::size_t i = 0; i < 3; ++i) {
                position[i] = std::clamp((position[i] - cell.origin[i]) / cell.edge, 0.0f, 1.0f);
            }
            Words node = cell.tree;
            std::uint32_t index = 0;
            for (std::uint32_t depth = 0; depth < cell.levels; ++depth) {
                std::uint32_t child = 0;
                for (std::size_t i = 3; i > 0; --i) {
                    const float scaled = position[i - 1] * 3;
                    const auto digit = static_cast<std::uint32_t>(scaled);
                    child = child * 3 + digit;
                    position[i - 1] = scaled - static_cast<float>(digit);
                }
                const auto bit = 1u << (child & 31);
                if (depth && !(node[3] & bit)) {
                    break;
                }
                index = node[1] + std::popcount(node[3] & (bit - 1));
                update.fraction = position;
                if (!(node[2] & bit)) {
                    break;
                }
                node = cell.tree.subspan(4ull * (node[0] + std::popcount(node[2] & (bit - 1))));
            }
            if (index >= cell.indices.size()) {
                return false;
            }
            update.base = cell.first_brick * 512 + unpack(cell.indices[index]);
            return true;
        }

        struct GridTransfer {
            std::uint32_t bricks = 0;
            std::vector<Job> sources;
            std::vector<std::uint32_t> targets;
            std::vector<Interpolation> updates;
        };

        /** @brief 每层单独查找所在单元。按原点排序代替运行时的三维句柄图，保留原节点和地址索引。 */
        bool append_lookup(std::vector<std::uint32_t> &table,
            std::size_t layer,
            std::vector<Cell> &cells,
            diagnostics::Failure &failure) {
            if (cells.empty()) {
                failure = {"bf_grid_format", "Missing BF grid cells"};
                return false;
            }
            std::ranges::sort(cells, {}, &Cell::origin);
            const auto start = table.size();
            table[2 * layer] = static_cast<std::uint32_t>(start);
            table[2 * layer + 1] = static_cast<std::uint32_t>(cells.size());
            table.resize(start + cells.size() * 8);
            auto at = start;
            for (const auto &cell : cells) {
                if (cell.edge != cells.front().edge ||
                    table.size() + cell.tree.size() + cell.indices.size() > (128ull << 20) / 4) {
                    failure = {"bf_grid_unavailable", "BF grid cell sizes or lookup capacity are unsupported"};
                    return false;
                }
                for (float x : cell.origin) {
                    if (!std::isfinite(x / cell.edge) || std::floor(x / cell.edge) * cell.edge != x) {
                        failure = {"bf_grid_format", "Unaligned BF grid cell"};
                        return false;
                    }
                    table[at++] = std::bit_cast<std::uint32_t>(x);
                }
                table[at++] = std::bit_cast<std::uint32_t>(cell.edge);
                table[at++] = static_cast<std::uint32_t>(table.size());
                table.insert(table.end(), cell.tree.begin(), cell.tree.end());
                table[at++] = static_cast<std::uint32_t>(table.size());
                table.insert(table.end(), cell.indices.begin(), cell.indices.end());
                table[at++] = cell.first_brick;
                table[at++] = cell.levels;
            }
            return true;
        }

        bool resolve_stitches(std::span<const Cell> cells,
            std::span<const Stitch> stitches,
            GridTransfer &grid,
            diagnostics::Failure &failure) {
            std::map<Point, std::size_t> lookup;
            for (std::size_t i = 0; i < cells.size(); ++i) {
                if (!lookup.emplace(cells[i].origin, i).second) {
                    failure = {"bf_grid_format", "Duplicate BF grid cell"};
                    return false;
                }
            }
            // 61894d5..6189844。全量更新掩码为 ff，查找失败传 -2。-1 只用于未选方向。
            constexpr std::array axes{1u, 2u, 4u, 6u, 5u, 3u, 7u};
            for (const auto &stitch : stitches) {
                const auto &cell = cells[stitch.cell];
                auto origin = cell.origin;
                for (std::size_t i = 0; i < 3; ++i) {
                    if (axes[stitch.direction] & (1u << i)) {
                        origin[i] += cell.edge;
                    }
                }
                auto &update = grid.updates.emplace_back(stitch.update);
                const auto it = lookup.find(origin);
                if (it != lookup.end() && !locate(cells[it->second], stitch.position, update)) {
                    failure = {"bf_grid_format", "Invalid BF neighbor probe address"};
                    return false;
                }
            }
            return true;
        }

        /** @brief 以读取角点的实际依赖分批。每批内互不读写同一地址，批间由帧计划插入屏障。 */
        bool order_updates(GridTransfer &grid, std::vector<std::size_t> &ends, diagnostics::Failure &failure) {
            std::vector<bool> pending(512ull * grid.bricks);
            const auto mark = [&](const Interpolation &job, bool value) {
                for (std::size_t i = job.first; i < job.first + job.count; ++i) {
                    pending[grid.targets[i]] = value;
                }
            };
            for (const auto &job : grid.updates) {
                mark(job, true);
            }
            auto first = grid.updates.begin();
            while (first != grid.updates.end()) {
                const auto end = std::partition(first, grid.updates.end(), [&](const Interpolation &job) {
                    return job.base == default_probe || std::ranges::none_of(offsets, [&](auto offset) {
                        return pending[job.base + offset];
                    });
                });
                if (end == first || end - first > 65535 * 64 || ends.size() >= 64) {
                    failure = {
                        "bf_grid_unavailable", "BF probe interpolation exceeds dispatch depth or contains a cycle"};
                    return false;
                }
                for (; first != end; ++first) {
                    mark(*first, false);
                }
                ends.push_back(end - grid.updates.begin());
            }
            return true;
        }

        bool grid_cell(Words &packet,
            const ProbeGridLayer &layer,
            std::vector<Cell> &cells,
            std::vector<Stitch> &seams,
            GridTransfer &grid,
            diagnostics::Failure &failure) {
            if (packet.size() < 10) {
                failure = {"bf_grid_format", "Truncated BF grid cell"};
                return false;
            }
            for (std::size_t i = 0; i < 4; ++i) {
                if (!std::isfinite(std::bit_cast<float>(packet[i])) ||
                    (i == 3 && std::bit_cast<float>(packet[i]) <= 0)) {
                    failure = {"bf_grid_format", "Invalid BF grid bounds"};
                    return false;
                }
            }
            const auto nodes = packet[4], addresses = packet[5], bricks = packet[6], slots = packet[7],
                       links = packet[8], blocks = packet[9];
            const auto size = 10ull + 4ull * nodes + addresses + 2ull * slots + links;
            if (!nodes || !addresses || !bricks || !slots || !blocks || size > packet.size() ||
                bricks > 8192 - grid.bricks || blocks > bricks) {
                failure = {"bf_grid_format", "Unsupported BF grid shape or atlas size"};
                return false;
            }
            const auto indices = packet.subspan(10ull + 4ull * nodes, addresses);
            const auto scatter = packet.subspan(10ull + 4ull * nodes + addresses, 2ull * slots);
            const auto destinations = packet.subspan(size - links, links);
            for (std::size_t i = 0; i < nodes; ++i) {
                const auto node = packet.subspan(10 + 4 * i, 4);
                if ((node[2] && (node[0] <= i || std::uint64_t{node[0]} + std::popcount(node[2]) > nodes)) ||
                    std::uint64_t{node[1]} + std::popcount(node[3]) > addresses) {
                    failure = {"bf_grid_format", "Invalid BF probe tree"};
                    return false;
                }
            }
            // PIPC 低半字是局部砖号，高半字按 x + 8y + 64z 编号。
            std::vector<bool> assigned(512ull * bricks);
            for (const auto target : destinations) {
                const auto texel = unpack(target);
                if ((target >> 16) >= 512 || texel >= assigned.size() || assigned[texel]) {
                    failure = {"bf_grid_format", "Overlapping or invalid BF grid scatter destinations"};
                    return false;
                }
                assigned[texel] = true;
            }
            for (const auto target : indices) {
                const auto texel = unpack(target);
                if ((target >> 16) >= 512 || texel >= assigned.size() || (texel & 7) == 7 || ((texel >> 3) & 7) == 7 ||
                    ((texel >> 6) & 7) == 7) {
                    failure = {"bf_grid_format", "Invalid BF grid interpolation origin"};
                    return false;
                }
                for (const auto delta : {0, 1, 8, 9, 64, 65, 72, 73}) {
                    if (!assigned[texel + delta]) {
                        failure = {"bf_grid_format", "Incomplete BF grid interpolation address"};
                        return false;
                    }
                }
            }
            cells.push_back(
                {{std::bit_cast<float>(packet[0]), std::bit_cast<float>(packet[1]), std::bit_cast<float>(packet[2])},
                    std::bit_cast<float>(packet[3]),
                    packet.subspan(10, 4ull * nodes),
                    indices,
                    grid.bricks,
                    blocks});
            packet = packet.subspan(size);
            std::vector<Words> virtual_rows;
            std::map<std::uint32_t, Job> seen;
            std::vector<bool> written(slots);
            const auto span = [&](std::uint32_t slot) -> Words {
                if (slot >= slots) {
                    return {};
                }
                const auto first = scatter[2ull * slot], count = scatter[2ull * slot + 1];
                if (first > links || count > links - first) {
                    return {};
                }
                return destinations.subspan(first, count);
            };
            const auto scatter_slot = [&](std::uint32_t slot, Interpolation &job) {
                const auto range = span(slot);
                if (range.empty() || written[slot]) {
                    failure = {"bf_grid_format", "Invalid or repeated BF grid destination"};
                    return false;
                }
                written[slot] = true;
                job.first = static_cast<std::uint32_t>(grid.targets.size());
                job.count = static_cast<std::uint32_t>(range.size());
                for (const auto target : range) {
                    grid.targets.push_back(grid.bricks * 512 + unpack(target));
                }
                return true;
            };
            for (std::size_t level = 0; level < blocks; ++level) {
                if (packet.size() < 3) {
                    failure = {"bf_grid_format", "Truncated BF grid level"};
                    return false;
                }
                const auto rows = packet[0], virtuals = packet[1], stitches = packet[2];
                const auto length = 3 + 2ull * rows + 4ull * virtuals + 4ull * stitches;
                if (length > packet.size()) {
                    failure = {"bf_grid_format", "Invalid BF grid update range"};
                    return false;
                }
                packet = packet.subspan(3);
                for (std::size_t i = 0; i < rows; ++i) {
                    const auto position = packet[0];
                    if (position >= layer.positions) {
                        failure = {"bf_grid_format", "Invalid BF grid probe source"};
                        return false;
                    }
                    Interpolation job;
                    if (!scatter_slot(packet[1], job)) {
                        return false;
                    }
                    grid.sources.push_back({position, layer.row, job.first, job.count});
                    packet = packet.subspan(2);
                }
                virtual_rows.push_back(packet.first(4ull * virtuals));
                packet = packet.subspan(4ull * virtuals);
                for (std::size_t i = 0; i < stitches; ++i) {
                    const Job record{packet[0], packet[1], packet[2], packet[3]};
                    packet = packet.subspan(4);
                    const auto slot = record[0] >> 3;
                    const auto [it, added] = seen.emplace(slot, record);
                    if (!added && it->second == record) {
                        continue;
                    }
                    auto &stitch = seams.emplace_back();
                    stitch.cell = cells.size() - 1;
                    stitch.direction = record[0] & 7;
                    stitch.position = {std::bit_cast<float>(record[1]),
                        std::bit_cast<float>(record[2]),
                        std::bit_cast<float>(record[3])};
                    if (stitch.direction >= 7 || std::ranges::any_of(stitch.position, [](float x) {
                        return !std::isfinite(x);
                    })) {
                        failure = {"bf_grid_format", "Invalid BF grid seam"};
                        return false;
                    }
                    if (!scatter_slot(slot, stitch.update)) {
                        return false;
                    }
                }
            }
            if (packet.size() < bricks || std::ranges::any_of(packet.first(bricks), [&](auto level) {
                return level >= blocks;
            })) {
                failure = {"bf_grid_format", "Invalid BF grid brick level"};
                return false;
            }
            // a3f8d78c %19..123，源槽可能映射多块砖，按指定级别取第一个八角均在砖内的起点。
            for (auto group : virtual_rows) {
                while (!group.empty()) {
                    auto &job = grid.updates.emplace_back();
                    if (!scatter_slot(group[0], job)) {
                        return false;
                    }
                    for (const auto src : span(group[1])) {
                        const auto local = src >> 16;
                        if (packet[src & 65535u] == (group[3] >> 16) && (local & 7) != 7 && ((local >> 3) & 7) != 7 &&
                            (local >> 6) != 7) {
                            job.base = grid.bricks * 512 + unpack(src);
                            break;
                        }
                    }
                    if (job.base == default_probe) {
                        failure = {"bf_grid_format", "Missing BF virtual probe interpolation brick"};
                        return false;
                    }
                    job.fraction = {float(group[2] & 65535u) / 65535,
                        float(group[2] >> 16) / 65535,
                        float(group[3] & 65535u) / 65535};
                    group = group.subspan(4);
                }
            }
            packet = packet.subspan(bricks);
            grid.bricks += bricks;
            return true;
        }
    }

    bool append_probe_grid(ModelDraws &model, std::span<const ProbeGridLayer> layers, diagnostics::Failure &failure) {
        GridTransfer grid;
        std::vector<std::uint32_t> lookup(2 * layers.size());
        for (std::size_t i = 0; i < layers.size(); ++i) {
            const auto &layer = layers[i];
            if (layer.bytes.empty() || layer.bytes.size() % 4) {
                failure = {"bf_grid_format", "Invalid BF grid payload"};
                return false;
            }
            std::vector<std::uint32_t> words(layer.bytes.size() / 4);
            std::memcpy(words.data(), layer.bytes.data(), layer.bytes.size());
            Words packet = words;
            std::vector<Cell> cells;
            std::vector<Stitch> seams;
            while (!packet.empty()) {
                if (model.cancel.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (!grid_cell(packet, layer, cells, seams, grid, failure)) {
                    return false;
                }
            }
            if (!resolve_stitches(cells, seams, grid, failure) || !append_lookup(lookup, i, cells, failure)) {
                return false;
            }
        }
        std::vector<std::size_t> ends;
        if (!order_updates(grid, ends, failure)) {
            return false;
        }
        if (grid.sources.empty() || grid.targets.empty() || grid.sources.size() > 65535ull * 64) {
            failure = {"bf_grid_unavailable", "No BF grid probe transfer within the dispatch range"};
            return false;
        }
        const auto root = model.draft.prefix + "/bf";
        const auto target = root + "/grid-transfer";
        auto &plan = model.plan;
        upload_storage(plan, root + "/grid-lookup", lookup);
        upload_storage(plan, target + "/sources", grid.sources);
        upload_storage(plan, target + "/targets", grid.targets);
        plan.resources.emplace_back(target,
            PassImage{{{1024, grid.bricks * 2},
                VK_FORMAT_R32G32B32A32_SFLOAT,
                VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                    VK_IMAGE_USAGE_TRANSFER_SRC_BIT}});
        plan.passes.push_back({target + "/clear", PassImageClear{target}});
        static const PassSource shader{
            "bf/grid", std::make_shared<const std::string>(bf_programs().files.at("grid.hlsl"))};
        plan.passes.push_back({target,
            PassCompute{shader,
                "bfGridTransfer",
                {static_cast<std::uint32_t>((grid.sources.size() + 63) / 64), 1, 1},
                {{0, 0, target + "/sources"},
                    {0, 1, target + "/targets"},
                    {0, 2, root + "/probe-coefficients"},
                    {0, 3, target}}}});

        static_assert(sizeof(Interpolation) == 24);
        std::size_t first = 0;
        for (const auto end : ends) {
            const auto suffix = "/interpolate-" + std::to_string(first);
            upload_storage(plan, target + suffix, std::span(grid.updates).subspan(first, end - first));
            plan.passes.push_back({target + suffix,
                PassCompute{shader,
                    "bfGridInterpolate",
                    {static_cast<std::uint32_t>((end - first + 63) / 64), 1, 1},
                    {{0, 1, target + "/targets"},
                        {0, 2, root + "/default-probe"},
                        {0, 3, target},
                        {0, 4, target + suffix}}}});
            first = end;
        }
        return true;
    }
}
