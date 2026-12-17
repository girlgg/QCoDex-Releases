#include "execution.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>

namespace qcodex::lui {
    namespace {
        /// @brief cod-3c core/layout.cpp，029ab8f0。右边和下边从父矩形远端向近端插值。
        float coordinate(double anchor, float near_edge, float far_edge, double offset) {
            const float a = static_cast<float>(anchor);
            return (1.0f - a) * near_edge + a * far_edge + static_cast<float>(offset);
        }

        /// @brief cod-3c core/scale.cpp，029c0bb0 与 02b63de0 的单分量打包、解码。
        float scale_factor(float value) {
            const auto bits = std::bit_cast<std::uint32_t>(value);
            const auto magnitude = bits & 0x7fffffffu;
            if (magnitude >= 0x47800000u) {
                return std::numeric_limits<float>::quiet_NaN();
            }
            const auto half = magnitude < 0x38800000u
                ? std::bit_cast<std::uint32_t>(std::abs(value) + 0.5f) - 0x3f000000u
                : (magnitude + 0xc8000fffu + ((magnitude >> 13) & 1u)) >> 13;
            const auto encoded = half | ((bits & 0x80000000u) >> 16);
            if (!encoded) {
                return 1;
            }
            const auto shifted = encoded << 14;
            const auto decoded = ((encoded & 0x3fffu) << 14) - ((~shifted) & 0x10000000u);
            return 1.0f + std::bit_cast<float>(((decoded ^ 0x80000001u) >> 1) | (bits & 0x80000000u));
        }

        float pivot(float first, float last, unsigned flag) {
            if (flag == 0) {
                return std::min(first, last);
            }
            if (flag == 2) {
                return std::max(first, last);
            }
            return (first + last) * 0.5f;
        }

        /// @brief 局部到画布的仿射变换。锚点始终在未变换的父矩形中解析。
        struct Transform {
            float xx = 1, xy = 0, yx = 0, yy = 1, x = 0, y = 0;
            Point apply(float u, float v) const {
                return {xx * u + xy * v + x, yx * u + yy * v + y};
            }
            /// @brief cod-3c draw.cpp 029aab4c，按父矩阵、枢轴、缩放、负 Z 角、反向平移组合。
            Transform child(const LayoutInputs &input, const Rect &r) const {
                if (input.scale[0] == 0 && input.scale[1] == 0 && input.rotation_degrees == 0) {
                    return *this;
                }
                const auto px = pivot(r.left, r.right, input.pivot_flags & 3);
                const auto py = pivot(r.top, r.bottom, input.pivot_flags >> 2);
                const auto origin = apply(px, py);
                const float angle = -input.rotation_degrees * std::bit_cast<float>(0x3c8efa35u);
                const float c = std::cos(angle), s = std::sin(angle);
                const float sx = scale_factor(input.scale[0]), sy = scale_factor(input.scale[1]);
                Transform result{xx * sx * c + xy * sy * s,
                    xy * sy * c - xx * sx * s,
                    yx * sx * c + yy * sy * s,
                    yy * sy * c - yx * sx * s};
                result.x = origin.x - result.xx * px - result.xy * py;
                result.y = origin.y - result.yx * px - result.yy * py;
                return result;
            }
        };
    }

    bool compute_layout(WidgetTree &tree) {
        if (tree.nodes.empty()) {
            return false;
        }
        // 独立 Widget 没有真实父页面。仅依赖父级时使用 layout.cpp 的 16:9 参考尺寸。
        const auto &root = tree.nodes.front().inputs.bounds;
        tree.reference_parent = root[0] != 0 || root[1] != 1 || root[2] != 0 || root[3] != 1;
        ComputedLayout reference;
        reference.rect = {0, 1920, 0, 1080};
        struct Entry {
            std::size_t index;
            const ComputedLayout *parent;
            Transform transform;
            float row_offset = 0;
            float column_offset = 0;
        };
        std::vector<Entry> pending{{0, &reference, {}}};
        tree.draw_order.clear();
        tree.draw_order.reserve(tree.nodes.size());
        constexpr float limit = std::numeric_limits<float>::max();
        auto &extent = tree.extent;
        extent = {limit, -limit, limit, -limit};
        while (!pending.empty()) {
            const auto [index, parent, transform, row_offset, column_offset] = pending.back();
            pending.pop_back();
            if (!parent) {
                tree.draw_order.push_back(index);
                continue;
            }
            auto &node = tree.nodes[index];
            const auto &input = node.inputs;
            const auto &a = input.bounds;
            const auto &p = parent->rect;
            auto &layout = node.layout;
            auto &r = layout.rect;
            r = {coordinate(a[0], p.left, p.right, a[4]),
                coordinate(a[1], p.right, p.left, a[5]),
                coordinate(a[2], p.top, p.bottom, a[6]),
                coordinate(a[3], p.bottom, p.top, a[7])};
            r.left += row_offset;
            r.right += row_offset;
            r.top += column_offset;
            r.bottom += column_offset;
            // cod-3c draw.cpp，029ab1de。RGB 在普通父子路径逐通道相乘。
            for (std::size_t channel = 0; channel < layout.rgb.size(); ++channel) {
                layout.rgb[channel] = parent->rgb[channel] * input.rgb[channel];
                if (!std::isfinite(layout.rgb[channel])) {
                    return false;
                }
            }
            layout.alpha = parent->alpha * static_cast<float>(input.alpha);
            if (!std::isfinite(layout.alpha)) {
                return false;
            }
            layout.visible = parent->visible && input.visible && layout.alpha > 0.001f;
            const auto matrix = transform.child(input, r);
            layout.corners = {matrix.apply(r.left, r.top),
                matrix.apply(r.right, r.top),
                matrix.apply(r.right, r.bottom),
                matrix.apply(r.left, r.bottom)};
            for (const auto &point : layout.corners) {
                if (!std::isfinite(point.x) || !std::isfinite(point.y)) {
                    return false;
                }
                extent.left = std::min(extent.left, point.x);
                extent.top = std::min(extent.top, point.y);
                extent.right = std::max(extent.right, point.x);
                extent.bottom = std::max(extent.bottom, point.y);
            }
            // 构造快照是广度优先编号。绘制按实际兄弟顺序深度优先遍历。
            if (input.children_first) {
                // cod-3c draw.cpp，bit33。先将自己压到子树之后，回到该项时无需重复求布局。
                pending.push_back({index, nullptr, {}});
            } else {
                tree.draw_order.push_back(index);
            }
            // cod-3c stacked_layout_bindings.cpp 02d0ebf0。先测量再按主轴对齐，原始锚点保留供检查。
            const bool vertical = node.type == "UIVerticalStackedLayout" || node.type == "UIVerticalList";
            if (vertical || node.type == "UIHorizontalStackedLayout" || node.type == "UIHorizontalList") {
                const auto start = pending.size();
                const float first = vertical ? r.top : r.left;
                const float last = vertical ? r.bottom : r.right;
                const int axis = vertical ? 2 : 0;
                float total = input.stack_padding;
                float position = 0;
                for (const auto child : node.children) {
                    auto &entry = pending.emplace_back(Entry{child, &layout, matrix});
                    const auto &child_input = tree.nodes[child].inputs;
                    if (input.ignore_invisible && !child_input.visible) {
                        continue;
                    }
                    const auto &b = child_input.bounds;
                    const float near_edge = coordinate(b[axis], first, last, b[axis + 4]);
                    const float far_edge = coordinate(b[axis + 1], last, first, b[axis + 5]);
                    // 字体度量尚未接入，文本暂用设计框占位。
                    const float size = std::abs(far_edge - near_edge) + child_input.spacing;
                    auto &translation = vertical ? entry.column_offset : entry.row_offset;
                    translation = first + position - std::min(near_edge, far_edge);
                    translation += child_input.leading_margin;
                    const float margins = child_input.leading_margin + child_input.trailing_margin;
                    position += margins;
                    total += size + margins;
                    if (child != node.children.back() && size != 0) {
                        total += input.spacing;
                    }
                    if (size > 0) {
                        position += size + input.spacing;
                    }
                }
                const float free_space = std::abs(last - first) - total;
                const float origin =
                    input.stack_alignment * free_space + (1 - 2 * input.stack_alignment) * input.stack_padding;
                for (auto i = start; i < pending.size(); ++i) {
                    auto &entry = pending[i];
                    if (!input.ignore_invisible || tree.nodes[entry.index].inputs.visible) {
                        (vertical ? entry.column_offset : entry.row_offset) += origin;
                    }
                }
                std::reverse(pending.begin() + start, pending.end());
                continue;
            }
            // TabManager 的静态标签来自 buildTab 和 Setup。居中在布局阶段处理，
            // 不覆盖脚本原始锚点，反向压栈保持原绘制顺序。
            const float gap = input.tab_spacing.value_or(0);
            float cursor = 0;
            if (input.tab_spacing && !node.children.empty()) {
                float total = -gap;
                for (auto child : node.children) {
                    const auto &bounds = tree.nodes[child].inputs.bounds;
                    total += static_cast<float>(bounds[5] - bounds[4]) + gap;
                }
                cursor = input.center_tabs ? (r.right - r.left + total) * 0.5f : total;
            }
            for (auto it = node.children.rbegin(); it != node.children.rend(); ++it) {
                float offset = 0;
                if (input.tab_spacing) {
                    const auto &bounds = tree.nodes[*it].inputs.bounds;
                    offset = cursor - static_cast<float>(bounds[5]);
                    cursor = offset + static_cast<float>(bounds[4]) - gap;
                }
                pending.push_back({*it, &layout, matrix, offset});
            }
        }
        return std::isfinite(extent.right - extent.left) && std::isfinite(extent.bottom - extent.top);
    }
}
