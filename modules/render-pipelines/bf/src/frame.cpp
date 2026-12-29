#include "frame.hpp"
#include <qcodex/asset/scene.hpp>
#include <qcodex/materials/instance.hpp>
#include <qcodex/forward/reference.hpp>
#include <qcodex/forward/frame_inputs.hpp>
#include <qcodex/render/scene_source.hpp>
#include <qcodex/render/camera.hpp>
#include <map>
#include <qcodex/pipeline/bf.hpp>
#include <qcodex/pipeline/bf_programs.hpp>
#include <qcodex/pipeline/outputs.hpp>
#include <algorithm>
#include <ranges>
#include <bit>
#include <cstring>
#include <cmath>
#include <numbers>

namespace qcodex::pipeline::bf {
    using namespace render;
    namespace {
        using Row = std::array<float, 4>;
        using ViewRows = std::array<Row, 108>;
        constexpr VkExtent2D box_extent{256, 256};
        constexpr std::size_t box_limit = 32;
        /// @brief 私有 bf.iblbox 记录。轴的长度为半径，前三行 w 是扩展、渐变、模式，中心 w 是排序偏置。
        struct ReflectionBox {
            std::array<Row, 9> rows;
            std::uint32_t priority;
            const Row &operator[](std::size_t i) const {
                return rows[i];
            }
        };
        static_assert(sizeof(ReflectionBox) == 148);

        float axis_length(const Row &row) {
            return std::hypot(row[0], row[1], row[2]);
        }

        bool valid_box(const ReflectionBox &box) {
            for (std::size_t i = 0; i < box.rows.size(); ++i) {
                if (!std::ranges::all_of(box[i],
                        [](float v) {
                    return std::isfinite(v);
                }) ||
                    (i < 3 && (!(axis_length(box[i]) > 0) || !std::isfinite(axis_length(box[i]))))) {
                    return false;
                }
            }
            for (std::size_t i = 0; i < 3; ++i) {
                if (box[8][i] != 0 && box[8][i] != 1) {
                    return false;
                }
            }
            return box[6][3] >= 0 && box[6][3] < 64 && std::trunc(box[6][3]) == box[6][3];
        }

        /// @brief 5e07670、5e08e10。单视图首次选取，没有已驻留槽、指定刷新对象或上一帧遮挡。
        struct BoxPriority {
            std::uint32_t index;
            float refresh;
            float importance;
            float coverage;
        };

        bool static_box(const ReflectionBox &box) {
            return box[2][3] == 0 && !(static_cast<std::uint32_t>(box[6][3]) & 32u);
        }

        bool rank_boxes(std::span<const ReflectionBox> boxes,
            const ViewRows &view,
            std::vector<BoxPriority> &order,
            diagnostics::Failure &failure) {
            const auto scale = axis_length(view[91]);
            const auto solid_angle = 4.f *
                std::asin(std::sin(std::atan2(scale, axis_length(view[88]))) *
                    std::sin(std::atan2(scale, axis_length(view[89]))));
            if (!(solid_angle > 0)) {
                failure = {"bf_box_projection", "BF box capture requires a perspective view"};
                return false;
            }
            order.clear();
            const auto &eye = view[99];
            constexpr float pi = std::numbers::pi_v<float>;
            for (std::uint32_t i = 0; i < boxes.size(); ++i) {
                const auto &b = boxes[i];
                if (!static_box(b)) {
                    continue;
                }
                const float radius = std::max({axis_length(b[0]), axis_length(b[1]), axis_length(b[2])});
                const float distance = std::hypot(b[3][0] - eye[0], b[3][1] - eye[1], b[3][2] - eye[2]);
                float angle = 2 * pi * (1 - std::cos(std::atan2(radius, std::max(radius, distance))));
                if (distance < radius) {
                    const float t = std::clamp((radius - distance) / radius, 0.f, 1.f);
                    angle = angle - angle * t + 4 * pi * t;
                }
                float coverage = std::clamp(angle / solid_angle, 0.f, 1.f);
                // 5e07c29..d09。两个全局距离系数的构造值均为 1，渐变在此只控制是否保留覆盖率。
                const auto &gate = b[7];
                const auto area = gate[0] > 0
                    ? std::clamp((coverage - gate[0]) / std::max(1.e-5f, gate[1] - gate[0]), 0.f, 1.f)
                    : 1.f;
                const auto fade_start = std::min(gate[2], gate[3]);
                const auto distance_gate = gate[2] > 0
                    ? 1 - std::clamp((distance - fade_start) / std::max(1.e-5f, gate[2] - fade_start), 0.f, 1.f)
                    : 1.f;
                if (coverage < gate[0] || std::min(area, distance_gate) <= 0) {
                    coverage = 0;
                }
                // 5e04e44 重建后置刷新位，5f7ee83 初始槽为 ffff。5e09551 的 1 在 5e07dab 限至 0.999。
                const auto importance = std::max(0.f, coverage + b[3][3]);
                order.push_back({i, std::max(0.f, 0.999f + b[3][3]), importance, coverage});
            }
            if (order.empty()) {
                failure = {"bf_box_static_unavailable", "No static BF reflection box for the initial capture"};
                return false;
            }
            // 5e0846f..8532 先截取容量，再按刷新优先级排序。同分保留本场景的登记顺序。
            std::stable_sort(order.begin(), order.end(), [](const auto &a, const auto &b) {
                return a.importance > b.importance;
            });
            std::stable_sort(
                order.begin(), order.begin() + std::min(box_limit, order.size()), [](const auto &a, const auto &b) {
                return a.refresh > b.refresh;
            });
            return true;
        }

        struct ResidentBox {
            std::uint32_t index;
            std::uint32_t slot;
            float volume;
        };

        /// @brief 每次提交最多填充一个静态盒。占满前保留已有槽，只有提交成功才替换上一帧的表。
        struct BoxSet {
            std::array<ResidentBox, box_limit> entries{};
            std::size_t count = 0;
            std::uint32_t selected = 0;
            bool update = false;

            bool prepare(std::span<const ReflectionBox> boxes, std::span<const BoxPriority> order) {
                const auto candidates = order.first(std::min(box_limit, order.size()));
                std::span active(entries.data(), count);
                // 5e0867a..6e3。静态工作台只需填充尚未驻留的候选。
                const auto next = std::ranges::find_if(candidates, [&](const auto &item) {
                    return std::ranges::find(active, item.index, &ResidentBox::index) == active.end();
                });
                update = next != candidates.end();
                selected = update ? next->index : order.front().index;
                if (update) {
                    std::size_t target = count;
                    auto slot = static_cast<std::uint32_t>(count);
                    if (count == box_limit) {
                        // 5e072e0..745a。普通槽全部占用时释放全表中排名最后的驻留者。
                        for (const auto &item : order | std::views::reverse) {
                            auto victim = std::ranges::find(active, item.index, &ResidentBox::index);
                            if (victim != active.end()) {
                                target = victim - active.begin();
                                slot = victim->slot;
                                break;
                            }
                        }
                        if (target == count) {
                            return false;
                        }
                    } else {
                        ++count;
                    }
                    const auto &b = boxes[selected];
                    entries[target] = {selected, slot, 8.f * axis_length(b[0]) * axis_length(b[1]) * axis_length(b[2])};
                }
                // 60cd060。运行时编号在工作台内以放置顺序表示。
                std::sort(entries.begin(), entries.begin() + count, [&](const ResidentBox &a, const ResidentBox &b) {
                    if (boxes[a.index].priority != boxes[b.index].priority) {
                        return boxes[a.index].priority > boxes[b.index].priority;
                    }
                    if (a.volume != b.volume) {
                        return a.volume < b.volume;
                    }
                    return a.index < b.index;
                });
                return true;
            }
        };

        using BoxLookup = std::array<Row, 7>;
        bool box_lookup(const ReflectionBox &box, const ViewRows &source, BoxLookup &lookup) {
            std::array<Point3, 3> axes{};
            for (std::size_t i = 0; i < 3; ++i) {
                const auto length = axis_length(box[i]);
                for (std::size_t j = 0; j < 3; ++j) {
                    axes[i][j] = box[i][j] / length;
                }
            }
            const auto &[x, y, z] = axes;
            const float determinant = x[0] * (y[1] * z[2] - y[2] * z[1]) + x[1] * (y[2] * z[0] - y[0] * z[2]) +
                x[2] * (y[0] * z[1] - y[1] * z[0]);
            if (determinant == 0) {
                return false;
            }
            if (determinant < 0) {
                for (auto &v : axes[0]) {
                    v = -v;
                }
            }
            // 60d48e0..49af。平移在 CPU 上先减相机位置，避免世界坐标参与逐像素点积。
            const auto expansion =
                std::max(box[0][3], -std::min({axis_length(box[0]), axis_length(box[1]), axis_length(box[2])}));
            const auto boundary = std::max(0.f, box[1][3]);
            for (int i = 0; i < 3; ++i) {
                for (int j = 0; j < 3; ++j) {
                    lookup[i][j] = axes[i][j];
                    lookup[i][3] += axes[i][j] * (source[99][j] - box[3][j]);
                }
                lookup[3][i] = box[4][i];
                lookup[5][i] = axis_length(box[i]) + expansion;
                lookup[4][i] = lookup[5][i] - boundary;
            }
            lookup[3][3] = 1.f / std::max(.0001f, boundary);
            // 606e3ba、606f746 开启 60d4721..4766 的着色淡出，独立于首次选槽的立体角门限。
            const auto distance =
                std::hypot(source[99][0] - box[3][0], source[99][1] - box[3][1], source[99][2] - box[3][2]) + .001f;
            const auto projected =
                axis_length(lookup[5]) * (axis_length(source[89]) / axis_length(source[91])) / distance;
            const auto &gate = box[7];
            const auto screen =
                gate[0] > 0 ? std::clamp((projected - gate[0]) / std::max(.00001f, gate[1] - gate[0]), 0.f, 1.f) : 1.f;
            const auto range = gate[2] > 0
                ? 1.f - std::clamp((distance - gate[3]) / std::max(.00001f, gate[2] - gate[3]), 0.f, 1.f)
                : 1.f;
            lookup[4][3] = std::clamp(box[8][3], 0.f, std::min(screen, range));
            lookup[5][3] = box[6][3];
            lookup[6] = box[8];
            return true;
        }

        /// @brief 5e0b5b0..9e3 和 60dbbc8 的六组局部轴。每个面的第三轴指向相机后方。
        bool box_views(const ReflectionBox &box,
            const ViewRows &source,
            std::array<ViewRows, 6> &faces,
            std::array<Row, 6> &coverage,
            const BoxLookup &axes) {
            const auto radius = std::max({box[4][3], axis_length(box[0]), axis_length(box[1]), axis_length(box[2])});
            const auto &x = axes[0], &y = axes[1], &z = axes[2];
            Row eye{};
            for (int i = 0; i < 3; ++i) {
                eye[i] = x[i] * box[4][0] + y[i] * box[4][1] + z[i] * box[4][2] + box[3][i];
                if (!std::isfinite(eye[i])) {
                    return false;
                }
            }
            const float extra = (static_cast<std::uint32_t>(box[6][3]) & 1u)
                ? std::max({box[5][0], box[5][1], box[5][2], box[6][0], box[6][1], box[6][2]})
                : std::max(0.f, box[5][3]);
            const float far_plane = std::max(.11f, radius + extra);
            if (!std::isfinite(far_plane)) {
                return false;
            }
            constexpr float near_plane = .1f;
            constexpr int basis[6][3] = {{-3, 2, 1}, {3, 2, -1}, {-1, -3, -2}, {-1, 3, 2}, {-1, 2, -3}, {1, 2, 3}};
            for (std::size_t face = 0; face < faces.size(); ++face) {
                auto &rows = faces[face];
                rows = source;
                rows[22] = {256, 256, 1.f / 256, 1.f / 256};
                rows[99] = eye;
                rows[100] = eye;
                for (int i = 0; i < 3; ++i) {
                    const int code = basis[face][i];
                    const auto &axis = axes[std::abs(code) - 1];
                    // 与 preview_projection 保持正 Y，视口负责屏幕方向。仅第三轴从后向改为前向。
                    const float sign = (code < 0 ? -1.f : 1.f) * (i == 2 ? -1.f : 1.f);
                    const Row row{axis[0] * sign, axis[1] * sign, axis[2] * sign, 0};
                    rows[i == 2 ? 91 : 88 + i] = row;
                    rows[i == 2 ? 13 : 10 + i] = row;
                    if (i < 2) {
                        const float direction = i == 0 ? 1.f : -1.f;
                        rows[14 + i] = {direction * row[0], direction * row[1], direction * row[2], 0};
                    }
                }
                for (int i = 0; i < 3; ++i) {
                    rows[90][i] = -rows[91][i] * near_plane / (far_plane - near_plane);
                }
                rows[90][3] = near_plane * far_plane / (far_plane - near_plane);
                // 625d345..395。第 0、1 面的方向选择与另外两对轴相反。
                const auto axis = face / 2;
                const bool first = ((face & 1) != 0) != (axis == 0);
                const auto fade =
                    (static_cast<std::uint32_t>(box[6][3]) & 1u) ? box[first ? 5 : 6][axis] : std::max(0.f, box[5][3]);
                coverage[face] = {radius, fade, far_plane, box[8][0] * box[8][1]};
            }
            return true;
        }

        /// @brief cb0 含投影的绘制常量按视图和实际影响流布局分配。
        enum class DrawView {
            camera,
            motion,
            shadow,
            cascade,
            reflection_shadow,
            box
        };
        struct ProjectedDraw {
            DrawView view;
            std::uint32_t face;
            std::uint32_t variant;
            std::string buffer;
        };

        /** @brief 世界地图和独立文档的方向光深度写入配置。 */
        struct DirectionalDepth {
            VkExtent2D extent;
            VkFormat format;
            float bias;
        };

        DirectionalDepth directional_depth(bool map_scene) {
            // 27309814 OpaqueShadows 的 D32 与 D16 两种声明。地图只改变写入配置，级联范围独立求解。
            if (map_scene) {
                return {{3072, 3072}, VK_FORMAT_D32_SFLOAT, -1000.f};
            }
            return {{1024, 1024}, VK_FORMAT_D16_UNORM, -10.f};
        }

        /** @brief 最外层阴影在屏幕可见的受光范围分配横向分辨率。
         * @note 每个半空间用盒的最正顶点计算保守轴界，未裁净只会扩大范围。
         */
        std::optional<DisplayNormalization> shadow_receivers(
            const SceneGeometry &geometry, std::span<const std::size_t> receivers, const Matrix &clip) {
            std::array<Row, 6> planes{};
            for (std::size_t j = 0; j < 4; ++j) {
                for (std::size_t axis = 0; axis < 3; ++axis) {
                    const float c = clip[4 * j + axis];
                    planes[2 * axis][j] = axis == 2 ? c : clip[4 * j + 3] + c;
                    planes[2 * axis + 1][j] = clip[4 * j + 3] - c;
                }
            }
            std::optional<SpatialBounds> bounds;
            for (const auto mesh : receivers) {
                for (auto box : geometry.meshes[mesh].placements->placement_bounds()) {
                    bool visible = true;
                    for (const auto &plane : planes) {
                        Point3 positive{};
                        double distance = plane[3];
                        for (std::size_t j = 0; j < 3; ++j) {
                            positive[j] = plane[j] > 0 ? box.max[j] : box.min[j];
                            distance += double(positive[j]) * plane[j];
                        }
                        if (distance < 0) {
                            visible = false;
                            break;
                        }
                        for (std::size_t j = 0; j < 3; ++j) {
                            if (plane[j] > 0) {
                                box.min[j] = std::max(box.min[j], float(positive[j] - distance / plane[j]));
                            } else if (plane[j] < 0) {
                                box.max[j] = std::min(box.max[j], float(positive[j] - distance / plane[j]));
                            }
                        }
                    }
                    if (!visible) {
                        continue;
                    }
                    if (!bounds) {
                        bounds = box;
                    }
                    for (std::size_t j = 0; j < 3; ++j) {
                        bounds->min[j] = std::min(bounds->min[j], box.min[j]);
                        bounds->max[j] = std::max(bounds->max[j], box.max[j]);
                    }
                }
            }
            return bounds ? display_normalization(*bounds) : std::nullopt;
        }

        /// @brief 单层正交视图为四次 GatherCmp 保留边缘，深度包含受光范围和光柱内的投影物。
        bool directional_rows(const DisplayNormalization &fit,
            const Row &source,
            VkExtent2D shadow_extent,
            const std::optional<DisplayNormalization> &receivers,
            std::span<const std::span<const SpatialBounds>> casters,
            std::array<Row, 108> &shadow) {
            const auto unit = [](Point3 v) {
                const auto length = std::hypot(v[0], v[1], v[2]);
                if (!(length > 0 && std::isfinite(length))) {
                    return Point3{};
                }
                for (auto &component : v) {
                    component /= length;
                }
                return v;
            };
            const auto cross_product = [](Point3 a, Point3 b) {
                return Point3{a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
            };
            const auto z = unit({source[0], source[1], source[2]});
            if (z == Point3{}) {
                return false;
            }
            const auto up = std::abs(z[1]) < 0.99f ? Point3{0, 1, 0} : Point3{1, 0, 0};
            const auto x = unit(cross_product(up, z));
            const auto y = cross_product(z, x);
            const auto margin = 1.0f - 4.0f / shadow_extent.width;
            const bool cropped = receivers && receivers->radius < fit.radius;
            const auto &focus = cropped ? *receivers : fit;
            const auto scale = margin / focus.radius;
            float near_limit = focus.radius;
            if (cropped) {
                // 将光柱横截面沿三个世界轴投影。盒扩张后与朝光方向的射线求交，
                // 用最远交点保守界定近裁剪面，不把无关的整图深度跨度带入常量偏置。
                Point3 pad{};
                for (int j = 0; j < 3; ++j) {
                    pad[j] = (std::abs(x[j]) + std::abs(y[j])) / scale;
                }
                for (const auto boxes : casters) {
                    for (const auto &box : boxes) {
                        float lo = near_limit, hi = 2.f * fit.radius;
                        for (int j = 0; j < 3 && hi > lo; ++j) {
                            const float lower = box.min[j] - focus.center[j] - pad[j];
                            const float upper = box.max[j] - focus.center[j] + pad[j];
                            if (z[j] == 0) {
                                if (lower > 0 || upper < 0) {
                                    hi = lo;
                                }
                                continue;
                            }
                            const float a = lower / z[j], b = upper / z[j];
                            lo = std::max(lo, std::min(a, b));
                            hi = std::min(hi, std::max(a, b));
                        }
                        if (hi > lo) {
                            near_limit = hi;
                        }
                    }
                }
            }
            const float depth_scale = margin / (0.5f * (near_limit + focus.radius));
            const float depth_offset = 0.5f * (focus.radius - near_limit);
            for (int j = 0; j < 3; ++j) {
                shadow[88][j] = x[j] * scale;
                shadow[89][j] = y[j] * scale;
                shadow[90][j] = z[j] * depth_scale * 0.5f;
                shadow[99][j] = focus.center[j];
            }
            shadow[90][3] = 0.5f + depth_offset * depth_scale * 0.5f;
            shadow[91] = {0, 0, 0, 1};
            return true;
        }

        /** @brief 核验文档中高清面部的原生单区段邻接行，防止无效索引进入计算着色器。 */
        bool face_adjacency(const PreparedMeshGeometry &mesh) {
            const auto count = mesh.vertices.size();
            const auto triangles = mesh.indices.size() / 3;
            if (mesh.source_buffer.size() < 64 || !triangles || mesh.indices.size() % 3 || triangles > 65535 ||
                count > (mesh.source_buffer.size() - 64) / 36) {
                return false;
            }
            std::uint32_t offset = 0;
            std::memcpy(&offset, mesh.source_buffer.data() + 56, 4);
            std::uint32_t positions = 0;
            std::memcpy(&positions, mesh.source_buffer.data(), 4);
            if (offset != 64 || positions != offset + 36 * count || positions > mesh.source_buffer.size() ||
                count > (mesh.source_buffer.size() - positions) / 12) {
                return false;
            }
            for (std::size_t i = 0; i < count; ++i) {
                std::array<std::uint16_t, 16> row{};
                std::memcpy(row.data(), mesh.source_buffer.data() + offset + i * 36, sizeof(row));
                if (!row[0] || row[0] > 15) {
                    return false;
                }
                for (std::size_t j = 1; j <= row[0]; ++j) {
                    if (row[j] >= triangles) {
                        return false;
                    }
                }
            }
            return true;
        }

        /** @brief t66 每实例一组变换，控制根或蒙皮驱动时同一缓冲保留两组。
 * @note 调色板行在源空间读取，实例平移与骨骼旋转分别存储。历史仅引用提交成功的姿态。
 */
        struct TransformTable {
            std::string name;
            std::size_t mesh;
            std::uint32_t rows, bones;
            bool parts;
            std::vector<Row> data;
            Matrix current = identity_matrix, previous = identity_matrix;
            std::vector<std::uint32_t> joint_indices;
            std::vector<Matrix> palette, previous_palette;

            /// @brief 用软件槽首次命中的顶点和权重通道回查已重映射的组合关节。
            bool bind_palette(const PreparedMeshGeometry &source, diagnostics::Failure &failure) {
                const auto offset = source.source_buffer.size() - 4 - 52 * bones;
                for (size_t n = 0; n < bones; ++n) {
                    std::uint32_t link;
                    std::memcpy(&link, source.source_buffer.data() + offset + n * 52, 4);
                    if (link / 8 >= source.vertices.size()) {
                        failure = {"bf_skin_invalid", "BF palette references a vertex outside the source"};
                        return false;
                    }
                    const auto vertex = source.vertices.at(link / 8);
                    const auto lane = link % 4;
                    const bool upper = link & 4;
                    if ((upper ? vertex.weights1 : vertex.weights0)[lane] <= 0) {
                        failure = {"bf_skin_invalid", "BF palette references an inactive influence"};
                        return false;
                    }
                    joint_indices.push_back((vertex.joints[lane] >> (upper ? 16 : 0)) & 0xffffu);
                }
                palette.resize(bones);
                return true;
            }

            bool update(
                const PreparedMeshGeometry &source, std::span<const Matrix> joints, diagnostics::Failure &failure) {
                const auto pose = [&](std::uint32_t index, Matrix &result) {
                    if (index >= joints.size()) {
                        failure = {"bf_skin_invalid", "BF source joint exceeds the active pose"};
                        return false;
                    }
                    // ScenePose 末行存储四元数，不能作为齐次矩阵参与乘法。
                    auto matrix = joints[index];
                    matrix[3] = 0;
                    matrix[7] = 0;
                    matrix[11] = 0;
                    matrix[15] = 1;
                    result = multiply(matrix, source.source_to_reference);
                    return true;
                };
                if (source.source_control_root) {
                    return pose(*source.source_control_root, current);
                }
                for (size_t n = 0; n < joint_indices.size(); ++n) {
                    if (!pose(joint_indices[n], palette[n])) {
                        return false;
                    }
                }
                return true;
            }

            void fill(const PreparedMeshGeometry &original, const Matrix &reference, std::uint32_t frame_tag) {
                const auto &instances = original.placements->values();
                const bool history = original.source_control_root.has_value() || !joint_indices.empty();
                for (std::size_t i = 0; i < instances.size(); ++i) {
                    auto *bank = data.data() + i * rows * (history ? 2 : 1);
                    if (history) {
                        bank[0] = {std::bit_cast<float>((rows << 1) | 1u), std::bit_cast<float>(frame_tag), 0, 0};
                        write_bank(original, bank, multiply(instances[i].transform, previous), previous_palette);
                        bank += rows;
                    }
                    const auto &placement = instances[i].transform;
                    write_bank(original,
                        bank,
                        reference == identity_matrix ? placement : multiply(placement, reference),
                        palette);
                }
            }

            void write_bank(const PreparedMeshGeometry &original,
                Row *bank,
                const Matrix &m,
                std::span<const Matrix> active) const {
                if (!bones) {
                    for (int j = 0; j < 3; ++j) {
                        bank[1 + j] = {m[j], m[j + 4], m[j + 8], m[j + 12]};
                    }
                    if (parts) {
                        std::memcpy(bank + 4, original.source_buffer.data() + 64, 24);
                    }
                    return;
                }
                bank[1] = {m[12], m[13], m[14], 0};
                for (int j = 0; j < 3; ++j) {
                    bank[2 + j] = {m[j], m[j + 4], m[j + 8], m[j + 12]};
                }
                const auto end = original.source_buffer.size() - 4;
                for (std::size_t bone = 0; bone < bones; ++bone) {
                    std::array<Row, 3> pose;
                    const auto stride = joint_indices.empty() ? 48 : 52;
                    std::memcpy(
                        pose.data(), original.source_buffer.data() + end - stride * (bones - bone) + stride - 48, 48);
                    if (!active.empty()) {
                        const auto &joint = active[bone];
                        const auto bind = pose;
                        for (int j = 0; j < 3; ++j) {
                            for (int k = 0; k < 4; ++k) {
                                pose[j][k] = joint[j] * bind[0][k] + joint[j + 4] * bind[1][k] +
                                    joint[j + 8] * bind[2][k] + (k == 3 ? joint[j + 12] : 0.f);
                            }
                        }
                    }
                    for (int j = 0; j < 3; ++j) {
                        for (int k = 0; k < 4; ++k) {
                            bank[5 + 3 * bone + j][k] =
                                m[j] * pose[0][k] + m[j + 4] * pose[1][k] + m[j + 8] * pose[2][k];
                        }
                    }
                }
            }
        };

        /// @brief 反演各视图自身的眼点相对裁剪矩阵，供延迟光照和探针查询重建位置。
        bool lighting_projection(const ViewRows &rows, std::array<Row, 8> &sun, diagnostics::Failure &failure) {
            Matrix relative_clip{};
            for (int i = 0; i < 4; ++i) {
                for (int j = 0; j < 4; ++j) {
                    relative_clip[4 * j + i] = rows[88 + i][j];
                }
            }
            const auto unproject = render::inverse(relative_clip);
            if (!unproject) {
                failure = {"bf_projection_invalid", "BF lighting requires an invertible projection"};
                return false;
            }

            for (int i = 0; i < 4; ++i) {
                for (int j = 0; j < 4; ++j) {
                    sun[i][j] = (*unproject)[4 * j + i];
                }
            }

            return true;
        }

        /// @brief 27309814 的八点序列。零序号不抖动，均值按原单精度累加顺序计算。
        float temporal_offset(std::uint64_t ordinal, unsigned base) {
            if (!ordinal) {
                return 0;
            }
            const float inverse = 1.f / static_cast<float>(base);
            const auto radical = [=](unsigned n) {
                float sum = 0;
                float power = inverse;
                while (n) {
                    sum += static_cast<float>(n % base) * power;
                    power *= inverse;
                    n = static_cast<unsigned>(static_cast<float>(n) * inverse);
                }
                return sum;
            };
            float mean = 0;
            for (unsigned i = 1; i <= 8; ++i) {
                mean = (mean + radical(i)) - 0.5f;
            }
            return radical(static_cast<unsigned>((ordinal - 1) % 8) + 1) - 0.5f - mean * 0.125f;
        }

        /// @brief 0520D030、0520D230。保留负旁瓣和径向多项式中间量的精度。
        float temporal_weight(float x, float y) {
            const float r = std::sqrt(x * x + y * y);
            const double d = r;
            if (r < 1) {
                return static_cast<float>((r * 7.f - 12.f) * r * r * (1.0 / 6) + 8.0 / 9);
            }
            if (r < 2) {
                return static_cast<float>(
                    r * 12.f * r * (1.0 / 6) - d * d * (d * (7.0 / 18)) - r * 20.f * (1.0 / 6) + 16.0 / 9);
            }
            return 0;
        }

        /// @brief 同一视图、固定尺寸和曝光的时域解析参数。历史只随成功提交推进。
        struct TemporalView {
            std::string resolve, sharpen;
            std::string motion_parameters;
            float shutter = 0;
            std::string coc_parameters;
            std::array<float, 5> focus{};
            float divisor = 0;
            VkExtent2D extent{};

            bool write(
                PassRenderer &execution, std::uint64_t ordinal, float phase, diagnostics::Failure &failure) const {
                const auto w = static_cast<float>(extent.width);
                const auto h = static_cast<float>(extent.height);
                std::array<Row, 10> rows{};
                rows[0] = {w, h, 1.f / w, 1.f / h};
                rows[1] = rows[0];
                rows[2] = {1.f, std::bit_cast<float>(7u), (1.f / 60.f) / divisor, 0.f};
                rows[3] = {0.4f, 8.f, 0.125f, 9.9f};
                rows[4] = {50.f, 0.5f, std::bit_cast<float>(ordinal ? 0u : 1u), 0.f};
                rows[5] = {0.f, 0.1f, 0.01f, 0.f};
                const float x = temporal_offset(ordinal, 2);
                const float y = temporal_offset(ordinal, 3);
                float sum = 0;
                for (unsigned i = 0; i < 9; ++i) {
                    const float weight =
                        temporal_weight(static_cast<float>(i % 3) - 1.f + x, static_cast<float>(i / 3) - 1.f - y);
                    rows[7 + i / 4][i % 4] = weight;
                    sum += weight;
                }
                const float normalization = 1.f / sum;
                for (unsigned i = 0; i < 9; ++i) {
                    rows[7 + i / 4][i % 4] *= normalization;
                }
                const std::array<Row, 2> post{{{1.f / w, 1.f / h, 2.5f, std::bit_cast<float>(3u)}, {phase}}};
                return execution.write_buffer(resolve, std::as_bytes(std::span(rows)), failure) &&
                    execution.write_buffer(sharpen, std::as_bytes(std::span(post)), failure);
            }

            /// @brief 负高度视口下使像素采样位置与核偏移一致。两次投影使用相同的当前抖动。
            void shift(ViewRows &rows, std::uint64_t ordinal) const {
                const float x = -2.f * temporal_offset(ordinal, 2) / static_cast<float>(extent.width);
                const float y = -2.f * temporal_offset(ordinal, 3) / static_cast<float>(extent.height);
                for (int i = 0; i < 4; ++i) {
                    rows[88][i] += x * rows[91][i];
                    rows[89][i] += y * rows[91][i];
                }
            }
        };

        /// @brief 视图独占的帧输入。只有实际提交后才推进序号，取消录制不会推进。
        class View final : public PreparedView {
        public:
            explicit View(const SceneDraft &draft)
                : geometry(draft.source), lights(draft.prefix + "/lights"), exposure(draft.prefix + "/exposure"),
                  environment(bool(draft.frame.environment)) {}

            FrameSnapshot select(const FrameSnapshot &snapshot) override {
                return snapshot;
            }

            bool validate_visibility(const DrawVisibility &visibility, diagnostics::Failure &failure) const override {
                // 静态网格包围盒不能代表粒子实例的可见范围。保留模型的独立深度缺项。
                if (!particle_issues.empty()) {
                    const auto &first = *geometry->meshes.at(particle_issues.front()).material_diagnostic;
                    failure = {first.code, first.message};
                    for (auto index : std::span(particle_issues).subspan(1)) {
                        const auto &issue = *geometry->meshes.at(index).material_diagnostic;
                        failure.message += " " + issue.code + " ";
                        failure.message += issue.message;
                    }
                    failure.message += emitter_status;
                    return false;
                }
                for (const auto index : blocked_surfaces) {
                    const bool captured = capture_surface &&
                        std::ranges::any_of(std::span(visibility.projections).subspan(1), [&](const auto &face) {
                        return !face.at(index).empty();
                    });
                    if (captured || !visibility.ranges.at(index).empty()) {
                        const auto &issue = *geometry->meshes.at(index).material_diagnostic;
                        failure = {issue.code, issue.message};
                        return false;
                    }
                }
                return true;
            }

            std::span<const Matrix> projection_clips() const override {
                return std::span<const Matrix>(clips).first(!capture_views ? (has_shadow_casters ? 1 : 0) : 7);
            }

            void submitted() override {
                if (geometry->model_effect || geometry->world_effect) {
                    particles = std::move(pending_particles);
                }
                resident = pending_boxes;
                previous = values;
                if (temporal.divisor) {
                    std::copy_n(pending_clip.begin(), 4, previous.begin() + 88);
                }
                wind_step = pending_wind_step;
                for (auto &table : controlled) {
                    table.previous = table.current;
                    table.previous_palette = table.palette;
                }
                ++ordinal;
            }

            void reset_history(std::uint32_t) override {
                resident = {};
                particles = {};
                ordinal = 0;
            }

            bool write(PassRenderer &execution,
                SceneFrame &frame,
                const FrameSnapshot &snapshot,
                const VisibilityView &,
                std::span<const MeshViewState>,
                std::span<const Matrix> joints,
                std::uint32_t,
                bool &,
                diagnostics::Failure &failure) override {
                if (snapshot.mode == SurfaceMode::wire) {
                    failure = {"bf_display_unsupported", "BF has no wireframe pass"};
                    return false;
                }
                for (auto &table : controlled) {
                    const auto &source = geometry->meshes[table.mesh];
                    if (!table.update(source, joints, failure)) {
                        return false;
                    }
                    if (!ordinal) {
                        table.previous = table.current;
                        table.previous_palette = table.palette;
                    }
                    table.fill(source, table.current, std::uint32_t(ordinal));
                    if (!execution.write_buffer(table.name, std::as_bytes(std::span(table.data)), failure)) {
                        return false;
                    }
                }
                const auto mode = snapshot.mode == SurfaceMode::unlit ? 1u : snapshot.lighting.material_view;
                if (mode > 4) {
                    failure = {
                        "bf_display_unsupported", "BF supports lit, base_color, world_normal, roughness and specular"};
                    return false;
                }
                const auto to_source = render::inverse(frame.model);
                if (!to_source) {
                    failure = {"bf_transform_invalid", "BF display transform is singular"};
                    return false;
                }
                const auto eye = transform_point(*to_source, snapshot.eye);
                const auto clip = render::multiply(frame.view_projection, frame.model);
                const auto &clocks = geometry->model_effect ? geometry->model_effect : geometry->world_effect;
                if (clocks &&
                    !prepare_emitters(*clocks,
                        snapshot.effect_time_seconds,
                        snapshot.effect_quality,
                        clip,
                        eye,
                        {frame.viewport[0], frame.viewport[1]},
                        particles,
                        pending_particles,
                        emitter_status,
                        failure)) {
                    return false;
                }
                const bool advance = particles.emitters.empty() || particles.time != pending_particles.time ||
                    particles.quality != pending_particles.quality;
                if (geometry->world_effect && !geometry->model_effect) {
                    auto &counts = observations.particles;
                    std::uint32_t ready = 0, live = 0, requested = 0;
                    for (const auto &state : pending_particles.emitters) {
                        if (state.properties.known.any()) {
                            ++ready;
                            live += state.live;
                            requested += state.requested;
                        }
                    }
                    counts["bf_world_clock_sources"] = static_cast<std::uint32_t>(pending_particles.emitters.size());
                    counts["bf_world_clock_ready"] = ready;
                    counts["bf_world_clock_deferred"] = counts["bf_world_clock_sources"] - ready;
                    counts["bf_world_cpu_live_slots"] = live;
                    counts["bf_world_cpu_requested_spawns"] = requested;
                    if (!world_particles.write(execution, pending_particles, advance, observations, failure)) {
                        return false;
                    }
                }
                if (geometry->model_effect &&
                    !particle_execution.write(execution, pending_particles, advance, emitter_status, failure)) {
                    return false;
                }
                if (!ocean.leaves.empty() && !ocean.update(execution, clip, eye, failure)) {
                    return false;
                }
                for (int i = 0; i < 4; ++i) {
                    auto &row = values[88 + i];
                    row = {clip[i], clip[i + 4], clip[i + 8], clip[i + 12]};
                    for (int j = 0; j < 3; ++j) {
                        row[3] += row[j] * eye[j];
                    }
                }
                if (temporal.divisor) {
                    std::copy_n(values.begin() + 88, 4, pending_clip.begin());
                    temporal.shift(values, ordinal);
                }
                if (!ocean.height_projection.empty()) {
                    std::array<Row, 8> projection{};
                    if (!lighting_projection(values, projection, failure)) {
                        return false;
                    }
                    const auto &axis = values[91];
                    const float scale = std::hypot(axis[0], axis[1], axis[2]);
                    projection[4] = {axis[0] / scale, axis[1] / scale, axis[2] / scale, eye[1]};
                    projection[5] = values[88];
                    projection[6] = values[89];
                    projection[7] = values[91];
                    if (!execution.write_buffer(
                            ocean.height_projection, std::as_bytes(std::span(projection)), failure)) {
                        return false;
                    }
                }
                // 独立镜片按工作台相机的右、上轴采样。投影第二行含 Vulkan 的 Y 反转。
                for (int i = 0; i < 2; ++i) {
                    const auto &axis = values[88 + i];
                    const auto length = std::hypot(axis[0], axis[1], axis[2]);
                    if (length > 0) {
                        const auto scale = (i ? -1.f : 1.f) / length;
                        values[14 + i] = {axis[0] * scale, axis[1] * scale, axis[2] * scale, 0};
                    }
                }
                if (has_custom_blur || samples_opaque_depth || !temporal.coc_parameters.empty() ||
                    !temporal.motion_parameters.empty()) {
                    const auto &w = values[91];
                    const auto &z = values[90];
                    const auto &y = values[89];
                    const float scale = std::hypot(w[0], w[1], w[2]);
                    const float vertical = std::hypot(y[0], y[1], y[2]);
                    if (!(scale > 0 && vertical > 0)) {
                        if (!temporal.motion_parameters.empty()) {
                            failure = {"bf_motion_projection", "BF motion blur requires perspective projection"};
                            return false;
                        }
                        if (!temporal.coc_parameters.empty()) {
                            failure = {"bf_dof_projection", "BF circular depth of field requires a perspective view"};
                            return false;
                        }
                        failure = has_custom_blur ? diagnostics::Failure{"bf_blur_projection",
                                                        "BF custom blur requires perspective projection"}
                                                  : diagnostics::Failure{"bf_flow_projection",
                                                        "BF soft flow requires perspective projection"};
                        return false;
                    }
                    // 14b6236..14b62ba。透视深度为 B / distance + A，归一化到原生空间。
                    const float slope = (z[0] * w[0] + z[1] * w[1] + z[2] * w[2]) / (scale * scale);
                    values[94] = {z[3] / scale, slope, scale / vertical, 1 / scale};
                }
                if (!temporal.motion_parameters.empty()) {
                    const std::array<Row, 3> params{{{std::bit_cast<float>(temporal.extent.width),
                                                         std::bit_cast<float>(temporal.extent.height),
                                                         std::bit_cast<float>(10u),
                                                         temporal.shutter},
                        {temporal_offset(ordinal, 2), -temporal_offset(ordinal, 3), values[94][0], values[94][1]},
                        {(1.f / 60.f) / temporal.divisor}}};
                    if (!execution.write_buffer(
                            temporal.motion_parameters, std::as_bytes(std::span(params)), failure)) {
                        return false;
                    }
                }
                if (!temporal.coc_parameters.empty()) {
                    const auto &range = temporal.focus;
                    const std::array<Row, 4> params{{{1.f / static_cast<float>(temporal.extent.width),
                                                         1.f / static_cast<float>(temporal.extent.height),
                                                         values[94][0],
                                                         values[94][1]},
                        {range[0], range[1], range[2], range[3]},
                        {0, 0, 1, 0},
                        {range[4], 0, 0, 0}}};
                    if (!execution.write_buffer(temporal.coc_parameters, std::as_bytes(std::span(params)), failure)) {
                        return false;
                    }
                }
                if (has_distortion) {
                    const auto &w = values[91];
                    const float clip_scale = std::hypot(w[0], w[1], w[2]);
                    if (!(clip_scale > 0)) {
                        failure = {"bf_distortion_projection", "BF distortion requires perspective projection"};
                        return false;
                    }
                    for (int i = 0; i < 2; ++i) {
                        const auto &axis = values[88 + i];
                        values[95][i] = std::hypot(axis[0], axis[1], axis[2]) / clip_scale;
                    }
                    values[95][2] = 1 / clip_scale;
                }
                values[99] = {eye[0], eye[1], eye[2], 0};
                auto history = ordinal ? previous : values;
                if (temporal.divisor && ordinal) {
                    temporal.shift(history, ordinal);
                }
                values[10] = history[88];
                values[11] = history[89];
                values[13] = history[91];
                values[100] = history[99];
                // 朝向检查只绘制检查色并跳过场景计算，合成阶段不得取未生成的调色表和扰动图。
                if (geometry->model_effect) {
                    values[1][0] = static_cast<float>(pending_particles.time -
                        (pending_particles.time < particles.time || pending_particles.quality != particles.quality
                                ? 0.0
                                : particles.time));
                }
                values[96][0] = (snapshot.display_flags & display_facing) ? 1.0f : float(mode);
                values[96][1] = float(snapshot.material_time_seconds);
                values[96][2] = float(snapshot.material_time_seconds);
                values[96][3] = snapshot.lighting.count ? 1.f : 0.f;
                if (wind_slots) {
                    const float now = values[96][1];
                    const bool reset = !ordinal || now < previous[96][1];
                    const float elapsed = reset ? now : now - previous[96][1];
                    if (!std::isfinite(now) || now < 0) {
                        failure = {"bf_wind_time_invalid", "MeshWind requires nonnegative finite effect time"};
                        return false;
                    }
                    const float step = std::min(elapsed, 0.033f);
                    pending_wind_step = step > 0 || reset ? step : wind_step;
                    wind_constants[0][0] = now;
                    wind_constants[0][1] = step;
                    wind_constants[0][2] = !reset && wind_step > 0 ? 1.f / wind_step : 0.f;
                    const std::array<std::uint32_t, 4> counts{reset ? wind_slots : 0u};
                    if (!execution.write_buffer(wind_reset, std::as_bytes(std::span(counts)), failure) ||
                        !execution.write_buffer(wind_parameters, std::as_bytes(std::span(wind_constants)), failure)) {
                        return false;
                    }
                }
                values[97][2] = history[96][2];
                // 60782bc..6078327。当前 BF 视图每次提交一幅主视图，按自身计数推进天空抖动。
                const double phase = (std::uint32_t(ordinal) % 1237u) * 0.40764923068791903;
                values[49][1] = static_cast<float>(phase - std::floor(phase));
                values[98][3] = std::bit_cast<float>(std::uint32_t(ordinal));
                if (temporal.divisor && !temporal.write(execution, ordinal, values[49][1], failure)) {
                    return false;
                }
                if (mode == 0 && snapshot.lighting.environment_enabled && snapshot.lighting.environment_illumination) {
                    failure = {"bf_environment_unsupported", "BF environment lighting has not been prepared"};
                    return false;
                }
                std::array<Row, 8> sun{};
                Row direction{0, 0, 1, 0};
                const bool local = snapshot.lighting.map_spot_lighting && (mode == 0 || capture_direct) &&
                    (punctual_count || rectangle_count || area_spot_count);
                if ((mode == 0 && snapshot.lighting.count != 0) || capture_direct || local || probes.enabled() ||
                    sky_reflection) {
                    if (!snapshot.lighting.count && capture_sun) {
                        failure = {
                            "bf_directional_required", "BF sun and shadow attachments require one directional light"};
                        return false;
                    }
                    if ((!snapshot.lighting.count && !local && !probes.enabled() && !sky_reflection) ||
                        snapshot.lighting.count > 1 ||
                        (snapshot.lighting.count && snapshot.lighting.lights[0].source[3] != 0)) {
                        failure = {"bf_directional_required",
                            "BF direct lighting requires local sources or one directional light"};
                        return false;
                    }
                    if (!lighting_projection(values, sun, failure)) {
                        return false;
                    }
                    sun[7] = {eye[0], eye[1], eye[2], std::bit_cast<float>(local ? punctual_count : 0u)};
                    if (snapshot.lighting.count) {
                        const auto &light = snapshot.lighting.lights[0];
                        const auto &m = *to_source;
                        for (int i = 0; i < 3; ++i) {
                            sun[4][i] =
                                m[i] * light.source[0] + m[4 + i] * light.source[1] + m[8 + i] * light.source[2];
                        }
                        direction = sun[4];
                        sun[5] = light.axis_u[3] == 1 ? light.axis_u : Row{1, 0, 0, 0};
                        sun[6] = light.radiance;
                        sun[6][3] = light.axis_u[3] == 1 ? light.axis_u[2] : 1.0f;
                    } else {
                        sun[4] = direction;
                        sun[5][0] = 1;
                    }
                    sun[4][3] = sky_reflection ? scene_exposure * 100.0f : 0.0f;
                    sun[5][2] = std::bit_cast<float>(local ? rectangle_count : 0u);
                    sun[5][3] = std::bit_cast<float>(local ? area_spot_count : 0u);
                    values[41] = sun[6];
                    // 延迟光照使用已曝光的灯光。材质的 IlluminanceAndSpecularScale 在着色后单独乘曝光。
                    if (snapshot.lighting.map_directional_lighting) {
                        for (int channel = 0; channel < 3; ++channel) {
                            values[41][channel] /= scene_exposure;
                        }
                    }
                    if (!execution.write_buffer(sun_buffer, std::as_bytes(std::span(sun)), failure)) {
                        return false;
                    }
                } else {
                    std::array<Row, 8> inactive{};
                    values[41] = {};
                    inactive[4][2] = 1;
                    inactive[5][0] = 1;
                    if (!execution.write_buffer(sun_buffer, std::as_bytes(std::span(inactive)), failure)) {
                        return false;
                    }
                }
                // 原始全景、场景灯和表面共享同一个首帧场景曝光，独立模型保持单位曝光。
                values[101] = {direction[0], direction[1], direction[2], scene_exposure};
                // 6070e7b 普通视图的 HDR 与场景曝光相同。50befc8 在上传前取倒数。
                // 紧凑布局 c102.y 对应原始 cb4[107].w，人物和建筑表面均在写入发光前使用。
                values[102][0] = scene_exposure;
                values[102][1] = 1.0f / scene_exposure;
                if (!std::isfinite(values[102][1])) {
                    failure = {"bf_inverse_exposure_invalid", "BF inverse HDR exposure is not finite"};
                    return false;
                }
                // 52065f0、6269272 与 5f0dd95。用投影高度和半径求截止距离，再投影到相机深度。
                if (scattering_profiles) {
                    const auto &w = values[91];
                    const auto &z = values[90];
                    const auto &y = values[89];
                    const float scale = std::hypot(w[0], w[1], w[2]);
                    // 正交观察没有透视截止距离。保留透射位，关闭按深度选择的散射。
                    const float vertical = scale > 0 ? std::hypot(y[0], y[1], y[2]) / scale : 0;
                    const float slope = scale > 0 ? (z[0] * w[0] + z[1] * w[1] + z[2] * w[2]) / (scale * scale) : 0;
                    for (std::size_t j = 0; j < profile_radii.size(); ++j) {
                        if (scattering_profiles & (1u << j)) {
                            const float radius = profile_radii[j];
                            const float distance = 2 * radius * vertical * values[22][1] / 3 + radius;
                            values[44 + j][0] = scale > 0 ? std::abs((slope * distance + z[3] / scale) / distance) : 1;
                        }
                    }
                }
                std::array<Row, 108> shadow{};
                shadow[96] = values[96];
                shadow[98] = values[98];
                shadow[99][3] = has_shadow_casters ? 1.0f : 0.0f;
                const auto posed = geometry->pose_fit(joints);
                if (!directional_rows(posed ? *posed : shadow_fit,
                        direction,
                        directional_depth(geometry->map_scene).extent,
                        !receiver_meshes.empty() && !posed ? shadow_receivers(*geometry, receiver_meshes, clip)
                                                           : std::nullopt,
                        caster_bounds,
                        shadow)) {
                    failure = {"bf_shadow_light_invalid", "BF shadow view requires a finite light direction"};
                    return false;
                }
                const auto visibility_clip = [&](const ViewRows &projection) {
                    // VS 先减 c99.xyz 再乘 c88..91。可见性合同在显示空间接收裁剪矩阵。
                    Matrix source_clip{};
                    for (std::size_t row = 0; row < 4; ++row) {
                        const auto &coefficients = projection[88 + row];
                        source_clip[12 + row] = coefficients[3];
                        for (std::size_t col = 0; col < 3; ++col) {
                            source_clip[4 * col + row] = coefficients[col];
                            source_clip[12 + row] -= coefficients[col] * projection[99][col];
                        }
                    }
                    return render::multiply(source_clip, *to_source);
                };
                std::array<ViewRows, 2> cascades{};
                if (!cascade_buffers.front().empty()) {
                    // 6238 的三个 D32 切片按近、中、远编号。工作台从反向深度近面到外层包围球对数分段。
                    const auto &fit = posed ? *posed : shadow_fit;
                    Point3 normal{};
                    float offset = clip[15] - clip[14];
                    for (std::size_t axis = 0; axis < 3; ++axis) {
                        normal[axis] = clip[axis * 4 + 3] - clip[axis * 4 + 2];
                        offset += normal[axis] * eye[axis];
                    }
                    const float near_plane = std::abs(offset) / std::hypot(normal[0], normal[1], normal[2]);
                    const float outer =
                        std::hypot(eye[0] - shadow[99][0], eye[1] - shadow[99][1], eye[2] - shadow[99][2]) +
                        1.f / axis_length(shadow[88]);
                    if (!(near_plane > 0 && outer > 0 && std::isfinite(outer / near_plane) &&
                            std::isfinite(near_plane))) {
                        failure = {
                            "bf_shadow_projection_invalid", "BF cascades require a finite perspective depth interval"};
                        return false;
                    }
                    const float ratio = std::cbrt(std::max(1.f, outer / near_plane));
                    DisplayNormalization region;
                    region.center = eye;
                    region.radius = near_plane;
                    for (std::size_t i = 0; i < cascades.size(); ++i) {
                        region.radius *= ratio;
                        auto &layer = cascades[i];
                        layer[96] = values[96];
                        layer[98] = values[98];
                        layer[99][3] = shadow[99][3];
                        if (!directional_rows(
                                fit, direction, directional_depth(true).extent, region, caster_bounds, layer)) {
                            failure = {"bf_shadow_projection_invalid", "Invalid BF cascade direction"};
                            return false;
                        }
                        if (!execution.write_buffer(cascade_buffers[i], std::as_bytes(std::span(layer)), failure)) {
                            return false;
                        }
                    }
                }
                auto reflection_shadow = shadow;
                if (!cascade_buffers.front().empty()) {
                    // 投影矩阵和原点与深度阶段共用同一组值，六面反射保留自己的单层视图。
                    for (std::size_t i = 0; i < cascades.size(); ++i) {
                        std::copy_n(cascades[i].begin() + 88, 3, shadow.begin() + 72 + i * 4);
                        shadow[75 + i * 4] = cascades[i][99];
                    }
                    shadow[99][3] = has_shadow_casters ? 3.f : 0.f;
                    if (!shadow_noise.empty()) {
                        // 060D9C4A..9D57。中、远层按近层与当前层的跨度比缩放。
                        // 近层使用 6238 已核验的静态视图倍率，运行时设置覆盖尚未接入。
                        const float angle = std::clamp(shadow_angle, 1.f, 180.f) * (std::numbers::pi_v<float> / 360.f);
                        const float scale = std::tan(angle) * float(directional_depth(true).extent.width) * 0.5f;
                        const float reference = axis_length(cascades[0][88]);
                        shadow[63] = {scale * shadow_near_scale,
                            scale * axis_length(cascades[1][88]) / reference,
                            scale * axis_length(shadow[88]) / reference,
                            std::bit_cast<float>((shadow_slice + std::uint32_t(ordinal)) & 63u)};
                        // 060D9FE7..060DA05D。6238 远、中层的过渡宽度均为横向跨度的 3%。
                        // XY 投影至 [-1,1]，反向 Z 投影至 [0,1]。
                        const auto blend = [](const ViewRows &layer) {
                            const float span = 2.f / axis_length(layer[88]);
                            const float inverse_width = 1.f / (span * 0.03f);
                            return Row{span * 0.5f * inverse_width,
                                inverse_width / axis_length(layer[89]),
                                0.5f * inverse_width / axis_length(layer[90]),
                                -inverse_width};
                        };
                        shadow[64] = blend(cascades[1]);
                        shadow[65] = blend(shadow);
                        shadow[66] = {axis_length(cascades[1][90]), axis_length(shadow[90]), 0, 0};
                        shadow[25] = shadow_samples;
                        constexpr float golden_angle = std::numbers::pi_v<float> * (3.f - 2.23606797749979f);
                        for (int j = 0; j < 36; ++j) {
                            const float sample_angle = float(j) * golden_angle;
                            shadow[27 + j] = {std::cos(sample_angle), std::sin(sample_angle), 0, 0};
                        }
                    }
                }
                if (!reflection_shadow_buffer.empty()) {
                    if (!directional_rows(posed ? *posed : shadow_fit,
                            direction,
                            directional_depth(geometry->map_scene).extent,
                            std::nullopt,
                            {},
                            reflection_shadow)) {
                        failure = {"bf_shadow_light_invalid", "BF reflection requires a finite light direction"};
                        return false;
                    }
                    if (!execution.write_buffer(
                            reflection_shadow_buffer, std::as_bytes(std::span(reflection_shadow)), failure)) {
                        return false;
                    }
                }
                // 全域投射集合覆盖两套栅格视口，主相机细化不改变反射盒的投射物。
                clips[0] = visibility_clip(reflection_shadow);
                if (!priority_buffer.empty() || capture_views) {
                    if (!rank_boxes(boxes, values, order, failure)) {
                        return false;
                    }
                    if (!priority_buffer.empty()) {
                        std::array<Row, box_limit> ranked{};
                        for (std::size_t i = 0; i < std::min(box_limit, order.size()); ++i) {
                            const auto &item = order[i];
                            ranked[i] = {float(item.index + 1), item.refresh, item.importance, item.coverage};
                        }
                        if (!execution.write_buffer(priority_buffer, std::as_bytes(std::span(ranked)), failure)) {
                            return false;
                        }
                    }
                    if (capture_views) {
                        pending_boxes = history_capacity ? resident : BoxSet{};
                        if (!pending_boxes.prepare(boxes, order)) {
                            failure = {"bf_box_history", "BF reflection slots do not match the current scene"};
                            return false;
                        }
                        observations.reflection_candidates =
                            static_cast<std::uint32_t>(std::min(box_limit, order.size()));
                        observations.resident_reflections = static_cast<std::uint32_t>(pending_boxes.count);
                        observations.updated_reflection =
                            pending_boxes.update ? std::optional{pending_boxes.selected + 1u} : std::nullopt;
                        const auto &selected = boxes[pending_boxes.selected];
                        if (capture_post && !sky_reflection && selected[8][0] != 0 && selected[8][1] != 0) {
                            failure = {"bf_box_sky_unavailable",
                                "The selected BF box requires the static sky capture permutation"};
                            return false;
                        }
                        std::array<Row, 6> coverage{};
                        std::array<Row, 1 + 7 * box_limit> queries{};
                        std::array<Row, box_limit> residency{};
                        for (std::size_t i = 0; i < pending_boxes.count; ++i) {
                            const auto &entry = pending_boxes.entries[i];
                            const auto &box = boxes[entry.index];
                            BoxLookup lookup{};
                            if (!box_lookup(box, values, lookup)) {
                                failure = {"bf_box_camera", "Invalid BF box camera basis"};
                                return false;
                            }
                            const auto base = 1 + 7 * i;
                            const bool capture = entry.index == pending_boxes.selected;
                            if (capture) {
                                if (!box_views(box, values, *capture_views, coverage, lookup)) {
                                    failure = {"bf_box_camera", "Invalid BF box camera range"};
                                    return false;
                                }
                                queries[0] = {float(pending_boxes.count),
                                    float(entry.slot),
                                    float(base),
                                    float(pending_boxes.update)};
                            }
                            lookup[6][3] = float(entry.slot);
                            std::copy(lookup.begin(), lookup.end(), queries.begin() + base);
                            residency[i] = {float(entry.index + 1),
                                float(entry.slot),
                                float(box.priority),
                                float(capture && pending_boxes.update)};
                        }
                        if (!lookup_buffer.empty() &&
                            !execution.write_buffer(lookup_buffer, std::as_bytes(std::span(queries)), failure)) {
                            return false;
                        }
                        if (!residency_buffer.empty() &&
                            !execution.write_buffer(residency_buffer, std::as_bytes(std::span(residency)), failure)) {
                            return false;
                        }
                        if (!coverage_buffer.empty() &&
                            !execution.write_buffer(coverage_buffer, std::as_bytes(std::span(coverage)), failure)) {
                            return false;
                        }
                        for (std::size_t face = 0; face < 6; ++face) {
                            const auto &rows = (*capture_views)[face];
                            clips[1 + face] = visibility_clip(rows);
                            if (!face_lighting[face].empty()) {
                                auto light = sun;
                                if (!lighting_projection(rows, light, failure)) {
                                    return false;
                                }
                                std::copy_n(rows[99].begin(), 3, light[7].begin());
                                if (!execution.write_buffer(
                                        face_lighting[face], std::as_bytes(std::span(light)), failure)) {
                                    return false;
                                }
                            }
                            if (!execution.write_buffer(face_buffers[face], std::as_bytes(std::span(rows)), failure)) {
                                return false;
                            }
                        }
                    }
                }
                if (!execution.write_buffer(shadow_buffer, std::as_bytes(std::span(shadow)), failure)) {
                    return false;
                }
                for (const auto &draw : projected_draws) {
                    const auto &projection = draw.view == DrawView::cascade ? cascades[draw.face]
                        : draw.view == DrawView::reflection_shadow          ? reflection_shadow
                        : draw.view == DrawView::shadow                     ? shadow
                        : draw.view == DrawView::box                        ? (*capture_views)[draw.face]
                                                                            : values;
                    std::array<Row, 9> rows{};
                    std::copy_n(projection.begin() + 88, 4, rows.begin());
                    const bool motion = draw.view == DrawView::motion;
                    if (motion) {
                        std::copy_n(history.begin() + 88, 4, rows.begin() + 4);
                    }
                    const std::array<std::uint32_t, 4> flags{0u, 1u, draw.variant & 1u, draw.variant >> 1};
                    rows[motion ? 8 : 4] = std::bit_cast<Row>(flags);
                    if (!execution.write_buffer(
                            draw.buffer, std::as_bytes(std::span(rows).first(motion ? 9 : 5)), failure)) {
                        return false;
                    }
                }
                if (!execution.write_buffer(view_buffer, std::as_bytes(std::span(values)), failure)) {
                    return false;
                }
                return write_reference_frame(execution,
                    frame,
                    snapshot,
                    *geometry,
                    Technique::forward,
                    environment,
                    ordinal,
                    lights,
                    exposure,
                    failure);
            }

            std::shared_ptr<const SceneGeometry> geometry;
            TemporalView temporal;
            std::array<Row, 4> pending_clip{};
            std::string lights, exposure;
            std::uint32_t punctual_count = 0, rectangle_count = 0, area_spot_count = 0;
            std::string view_buffer, sun_buffer, shadow_buffer;
            /// @brief 反射盒的六面观察共用完整投影，避免主相机裁剪改变反射盒光照。
            std::string reflection_shadow_buffer;
            /// @brief 地图主视图的近、中层。远层与独立模型共用原有投影入口。
            std::array<std::string, 2> cascade_buffers, cascade_maps;
            /// @brief OutdoorLight 的比较次数、搜索次数、半径倍率和上限。角度以度为单位。
            Row shadow_samples{};
            float shadow_angle = 0, shadow_near_scale = 0;
            std::uint32_t shadow_slice = 0;
            std::string shadow_noise;
            OceanTree ocean;
            std::vector<ProjectedDraw> projected_draws;
            std::vector<TransformTable> controlled;
            /// @brief 按主视图和六面表面实际可见范围检查的缺项，索引与 RenderScene 的 placement 绑定一致。
            ParticleExecution particle_execution;
            WorldParticles world_particles;
            ParticleFrame particles, pending_particles;
            std::string emitter_status;
            std::vector<std::size_t> particle_issues;
            std::vector<std::size_t> blocked_surfaces;
            DisplayNormalization shadow_fit;
            /// @brief 当前地图中实际写地表或透明受光的网格索引。
            std::vector<std::size_t> receiver_meshes;
            /// @brief 借用 geometry 持有的投射网格实例范围。
            std::vector<std::span<const SpatialBounds>> caster_bounds;
            std::array<Matrix, 7> clips{};
            std::vector<ReflectionBox> boxes;
            std::vector<BoxPriority> order;
            BoxSet resident, pending_boxes;
            std::uint32_t history_capacity = 0;
            std::string residency_buffer;
            std::string priority_buffer, coverage_buffer, lookup_buffer;
            std::array<std::string, 6> face_buffers, face_depths, face_lighting;
            std::unique_ptr<std::array<ViewRows, 6>> capture_views;
            std::array<Row, 108> values{}, previous{};
            bool has_shadow_casters = false;
            bool capture_surface = false;
            bool capture_post = false;
            bool has_distortion = false;
            bool samples_opaque_depth = false;
            bool has_custom_blur = false;
            std::array<float, 8> profile_radii{};
            std::uint32_t scattering_profiles = 0;
            bool capture_direct = false, capture_sun = false;
            ProbeLighting probes;
            bool environment;
            float scene_exposure = 1;
            bool sky_reflection = false;
            /// @brief 视图提交后才推进风场步长。时间倒退时重新清零两套历史。
            std::string wind_parameters, wind_reset;
            std::array<Row, 4> wind_constants{};
            float wind_step = 0, pending_wind_step = 0;
            std::uint32_t wind_slots = 0;
            std::uint64_t ordinal = 0;
        };

        /// @brief 从共享响应公式和指定阶段组装 BF 着色器，文本由内嵌资源提供。
        std::shared_ptr<const std::string> response_source(const char *file, const std::string &decode = {}) {
            const auto bundle = bf_programs();
            auto text = std::make_shared<std::string>(decode);
            text->append("\n").append(bundle.files.at("response.hlsl"));
            if (std::string_view(file) == "sun.hlsl") {
                text->append("\n").append(bundle.files.at("cube.hlsl"));
            }
            if (std::string_view(file) == "sun.hlsl" || std::string_view(file) == "probes.hlsl") {
                text->append("\n").append(bundle.files.at("gbuffer.hlsl"));
                text->append("\n").append(bundle.files.at("directional.hlsl"));
            }
            if (std::string_view(file) == "sun.hlsl") {
                text->append("\n#define BF_DEFERRED 1\n")
                    .append(bundle.files.at("local_bindings.hlsl"))
                    .append("\n")
                    .append(bundle.files.at("ltc.hlsl"))
                    .append("\n")
                    .append(bundle.files.at("local.hlsl"));
            }
            text->append("\n").append(bundle.files.at(file));
            return text;
        }

        /// @brief 生成槽内持久预积分表，供所有分块和类别共享。
        void append_integral(PassPlan &plan, const std::string &id, bool capture) {
            constexpr VkExtent2D size{128, 128};
            constexpr auto format = VK_FORMAT_R16G16B16A16_SFLOAT;
            plan.resources.emplace_back(id,
                PassImage{{size,
                    format,
                    VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                        VK_IMAGE_USAGE_TRANSFER_SRC_BIT}},
                false,
                ResourceLifetime::history);
            static const PassSource source{"bf/preintegrated", response_source("preintegrated.hlsl")};
            PassGraphics pass;
            pass.source = source;
            pass.vertex = "fgVertex";
            pass.fragment = "fgPixel";
            pass.extent = size;
            pass.state.colors = {{format}};
            pass.colors = {{id, "", VK_ATTACHMENT_LOAD_OP_CLEAR, {}}};
            pass.draws.emplace_back();
            plan.passes.push_back({id, std::move(pass)});
            if (!capture) {
                plan.passes.back().purpose = PassPurpose::slot_setup;
            }
        }

        void bind_punctual_lights(std::vector<PassBinding> &bindings, const std::string &root) {
            bindings.insert(bindings.end(),
                {{0, 25, root + "/punctual"},
                    {0, 26, root + "/map-light-profiles"},
                    {0, 27, root + "/map-light-profile-sampler"}});
        }

        /** @brief 阴影接收阶段共享近、中层采样。独立文档只走最外层分支。 */
        void bind_cascades(std::vector<PassBinding> &bindings, const View &view, const std::string &outer) {
            for (std::uint32_t i = 0; i < view.cascade_maps.size(); ++i) {
                bindings.push_back({0, 68u + i, view.cascade_maps[i].empty() ? outer : view.cascade_maps[i]});
            }
        }

        void bind_local_lights(std::vector<PassBinding> &bindings, const std::string &root) {
            bind_punctual_lights(bindings, root);
            bindings.insert(bindings.end(), {{0, 28, root + "/area-lights"}, {0, 29, root + "/ltc"}});
        }

        /** @brief 将点灯、聚光灯和矩形灯还原到 BF 源坐标。保留原始半径、锥体和光型层，光强沿用当前视图预曝光。 */
        bool append_local_lights(PassPlan &plan,
            const SceneGeometry &scene,
            const std::string &root,
            std::uint32_t &count,
            std::uint32_t &rectangle_count,
            std::uint32_t &area_spot_count,
            diagnostics::Failure &failure) {
            struct Punctual {
                Row position, energy, axis, reference, tangent;
            };
            std::vector<Punctual> lights;
            const auto inverse_model = render::inverse(scene.display_model);
            if (!inverse_model) {
                failure = {"bf_transform_invalid", "BF light transform is singular"};
                return false;
            }
            const auto &m = *inverse_model;
            const auto direction = [&](const Row &v) {
                Row d{};
                for (int i = 0; i < 3; ++i) {
                    d[i] = m[i] * v[0] + m[i + 4] * v[1] + m[i + 8] * v[2];
                }
                const auto length = std::hypot(d[0], d[1], d[2]);
                if (length > 0) {
                    for (int i = 0; i < 3; ++i) {
                        d[i] /= length;
                    }
                }
                d[3] = v[3];
                return d;
            };
            for (const auto &light : scene.map_spot_lights) {
                if (!(light.point_meters_per_display_unit > 0)) {
                    failure = {"bf_light_shape_unsupported", "BF light requires a native punctual record"};
                    return false;
                }
                const auto &p = light.position_inverse_radius;
                const auto position = transform_point(m, Point3{p[0], p[1], p[2]});
                const auto radius_inverse = p[3] / light.point_meters_per_display_unit;
                auto energy = light.radiance_cone_offset;
                energy[3] = light.direction_cone_scale[3] > 0 ? light.segment_cone_bias[3] : 1;
                if (light.profile_reference[3] > 0 && !scene.map_light_profiles) {
                    failure = {"bf_profile_missing", "BF punctual light requires an IES profile array"};
                    return false;
                }
                lights.push_back({{position[0], position[1], position[2], radius_inverse * radius_inverse},
                    energy,
                    direction(light.direction_cone_scale),
                    direction(light.profile_reference),
                    direction(light.profile_tangent)});
            }
            count = static_cast<std::uint32_t>(lights.size());
            if (!count) {
                lights.emplace_back();
            }
            const auto bytes = std::as_bytes(std::span(lights));
            plan.resources.emplace_back(root + "/punctual",
                PassBuffer{bytes.size(), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, {bytes.begin(), bytes.end()}, false},
                true);
            frame_inputs::light_profiles(plan, root, scene.map_light_profiles.get());
            struct AreaLight {
                Row position, u, v, radiance, cone_origin_scale, cone_direction_bias;
            };
            std::vector<AreaLight> emitters;
            constexpr std::size_t matrix_words = 2 * 64 * 64;
            std::span<const Row> lookup;
            if (const auto &area = scene.map_area_lighting; area && !area->lights.empty()) {
                if (area->lights.size() > UINT32_MAX || area->rectangular_light_count > area->lights.size()) {
                    failure = {"bf_area_count_invalid", "Invalid BF area light counts"};
                    return false;
                }
                rectangle_count = area->rectangular_light_count;
                area_spot_count = static_cast<std::uint32_t>(area->lights.size()) - rectangle_count;
                const auto required = matrix_words + (area_spot_count ? 128u * 128u : 0u);
                if (area->lookup.size() < required) {
                    failure = {
                        "bf_area_inputs_invalid", "BF area lights need LTC matrices and the active shape integral"};
                    return false;
                }
                lookup = std::span(area->lookup).first(required);
                emitters.reserve(area->lights.size());
                const auto axis = [&](const Row &source) {
                    Row result{};
                    for (int i = 0; i < 3; ++i) {
                        result[i] = m[i] * source[0] + m[i + 4] * source[1] + m[i + 8] * source[2];
                    }
                    result[3] = source[3];
                    return result;
                };
                for (const auto &light : area->lights) {
                    const auto &p = light.position_inverse_radius_squared;
                    const auto position = transform_point(m, Point3{p[0], p[1], p[2]});
                    const auto inverse_scale = light.radiance[3];
                    const bool spot = emitters.size() < area_spot_count;
                    if ((spot ? !(light.cone_origin_scale[3] > 0) : light.cone_origin_scale[3] != 0) ||
                        !(inverse_scale > 0)) {
                        failure = {"bf_area_shape_invalid", "Invalid BF area light shape or scale"};
                        return false;
                    }
                    const auto &cone = light.cone_origin_scale;
                    const auto origin = transform_point(m, Point3{cone[0], cone[1], cone[2]});
                    emitters.push_back({{position[0], position[1], position[2], p[3] / (inverse_scale * inverse_scale)},
                        axis(light.half_tangent),
                        axis(light.half_bitangent),
                        light.radiance,
                        {origin[0], origin[1], origin[2], cone[3]},
                        direction(light.cone_direction_bias)});
                }
            }
            if (emitters.empty()) {
                emitters.emplace_back();
            }
            const Row empty{};
            frame_inputs::buffer(plan,
                root + "/area-lights",
                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                frame_inputs::bytes(std::span<const AreaLight>(emitters)));
            frame_inputs::buffer(plan,
                root + "/ltc",
                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                frame_inputs::bytes(lookup.empty() ? std::span<const Row>(&empty, 1) : lookup));

            return true;
        }

        using WindRecord = std::array<std::uint32_t, 16>;
        /// @brief t0 不包含保留零槽。各区段的放置索引指向历史缓冲，首个有效槽为 1。
        struct WindPlacements {
            std::map<std::size_t, std::vector<std::uint32_t>> indices;
            std::vector<WindRecord> records;
        };

        bool branch_wind_program(std::string_view entry) {
            return entry == "partLeaf" || entry == "partStem" || entry == "partLeafDepth" ||
                entry == "partLeafShadow" || entry == "partStemDepth" || entry == "matrixWindLeaf" ||
                entry == "matrixWindStem" || entry == "matrixWindLeafDepth" || entry == "matrixWindStemDepth";
        }

        /// @brief 核对视觉环境并为使用真实枝条端点的放置登记历史。不同技术共享同一实例。
        bool prepare_wind(const ModelDraws &model,
            std::span<const ModelDraws::Draw> draws,
            View &view,
            WindPlacements &placements,
            diagnostics::Failure &failure) {
            const auto &draft = model.draft;
            const auto &environment = draft.source->shading_environment;
            if (!environment) {
                return true;
            }
            if (environment->provider_id != "native" || environment->format != "frostbite.visual_environment" ||
                environment->version != 3 || environment->bytes.size() != 156 * sizeof(std::uint32_t)) {
                failure = {
                    "bf_environment_invalid", "BF visual environment layout does not match the lighting program"};
                return false;
            }
            std::array<float, 16> field{};
            std::memcpy(field.data(), environment->bytes.data() + 116 * sizeof(float), sizeof(field));
            const auto mask = std::bit_cast<std::uint32_t>(field[14]);
            if (mask && (mask != 0x3ff || !std::ranges::all_of(field, [](float x) {
                return std::isfinite(x);
            }))) {
                failure = {"bf_wind_environment_invalid", "BF wind profile is incomplete or non-finite"};
                return false;
            }
            if (!mask) {
                return true;
            }
            auto &wind_indices = placements.indices;
            auto &wind_records = placements.records;
            // 5ceac38..5cead85 按 CPU 实际连续写入顺序，保留 3253d742 从第四行读取方向的差异。
            view.wind_constants = {Row{0, 0, 0, field[7]},
                Row{field[9], field[8], field[10], field[12]},
                Row{field[11], field[4], field[0], field[1]},
                Row{field[2], 0, 0, 0}};
            std::map<WindRecord, std::uint32_t> registered;
            for (const auto &d : draws) {
                if (model.cancel.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto &entry = draft.materials[d.material].instance->program->execution.vertex;
                if (!branch_wind_program(entry)) {
                    continue;
                }
                const auto &original = draft.source->meshes[d.mesh];
                if (wind_indices.contains(d.mesh) || original.source_buffer.size() < 64) {
                    continue;
                }
                std::uint32_t offset = 0;
                std::memcpy(&offset, original.source_buffer.data() + 60, 4);
                if (!offset) {
                    continue;
                }
                if (offset < 152 || offset >= original.source_buffer.size() || !original.placements ||
                    original.source_control_root) {
                    failure = {
                        "bf_wind_placement_invalid", "MeshWind requires static placements and a local instance record"};
                    return false;
                }
                WindRecord record;
                std::memcpy(record.data(), original.source_buffer.data() + offset - sizeof(record), sizeof(record));
                const auto raw = std::bit_cast<std::array<float, 16>>(record);
                if (!std::equal(record.begin(), record.begin() + 3, record.begin() + 4) ||
                    !std::all_of(raw.begin() + 4,
                        raw.end(),
                        [](float x) {
                    return std::isfinite(x);
                }) ||
                    raw[8] * raw[10] == 0 || raw[12] * raw[14] == 0 || field[2] == 0) {
                    failure = {
                        "bf_wind_input_invalid", "Missing or degenerate MeshWind direction or integration parameters"};
                    return false;
                }
                auto &indices = wind_indices[d.mesh];
                for (const auto &placement : original.placements->values()) {
                    const auto m = multiply(placement.transform, original.source_to_reference);
                    for (unsigned j = 0; j < 3; ++j) {
                        const float value = ((m[j] * raw[0] + m[j + 12]) + m[j + 4] * raw[1]) + m[j + 8] * raw[2];
                        if (!std::isfinite(value)) {
                            failure = {"bf_wind_placement_invalid", "MeshWind placement is not finite"};
                            return false;
                        }
                        record[j] = record[4 + j] = std::bit_cast<std::uint32_t>(value);
                    }
                    const auto [it, added] =
                        registered.try_emplace(record, static_cast<std::uint32_t>(wind_records.size() + 1));
                    if (added) {
                        wind_records.push_back(record);
                    }
                    indices.push_back(it->second);
                }
            }
            return true;
        }

        /// @brief 主视图及局部捕获共用静态灯、积分表与视觉环境。分块坐标和光照输出按投影视图独立分配。
        bool prepare_lighting(ModelDraws &model,
            View &view,
            bool has_scattering_surface,
            std::array<std::uint32_t, 112> &constants,
            diagnostics::Failure &failure) {
            auto &plan = model.plan;
            const auto &draft = model.draft;
            const auto root = draft.prefix + "/bf";
            const auto integral = root + "/preintegrated-fg";
            append_integral(plan,
                integral,
                draft.frame.raw_outputs &&
                    std::ranges::contains(draft.frame.raw_outputs->resources, "bf_preintegrated_fg"));
            VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
            sampler.minFilter = sampler.magFilter = VK_FILTER_LINEAR;
            sampler.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
            sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
            sampler.maxLod = 15;
            plan.resources.emplace_back(integral + "/sampler", sampler, true);
            // 60d6671..6697 的 53000252h 存入 +388h，60dad3f..46 安装为 s0。
            sampler.maxLod = 0;
            sampler.compareEnable = VK_TRUE;
            sampler.compareOp = VK_COMPARE_OP_GREATER;
            plan.resources.emplace_back(root + "/comparison", sampler, true);
            if (!append_local_lights(plan,
                    *draft.source,
                    root,
                    view.punctual_count,
                    view.rectangle_count,
                    view.area_spot_count,
                    failure)) {
                return false;
            }
            // b11 第一行是网格偏移和宽度，后续 27 行来自原始视觉环境，缺少时禁用相应位。

            if (const auto &environment = draft.source->shading_environment) {
                // 独立材质继续使用集合基础值。世界预设只覆盖显式给出的分量，随视图传给组装人物。
                std::array<std::uint32_t, 16> character{};
                std::memcpy(
                    character.data(), environment->bytes.data() + 132 * sizeof(std::uint32_t), sizeof(character));
                if (character.back() > 0x7fff || !std::all_of(character.begin(), character.end() - 1, [](auto value) {
                    return std::isfinite(std::bit_cast<float>(value));
                })) {
                    failure = {"bf_environment_invalid", "Invalid BF character collection override"};
                    return false;
                }
                std::memcpy(view.values.data() + 53, character.data(), sizeof(character));
                for (std::size_t i = 0; i < 2; ++i) {
                    auto &tint = view.values[57 + i];
                    std::memcpy(tint.data(), environment->bytes.data() + (148 + 4 * i) * sizeof(float), sizeof(tint));
                    const auto valid = std::bit_cast<std::uint32_t>(tint[3]);
                    if ((valid != 0 && valid != 7) || !std::all_of(tint.begin(), tint.begin() + 3, [](float value) {
                        return std::isfinite(value);
                    })) {
                        failure = {"bf_environment_invalid", "Invalid BF collection RGB override"};
                        return false;
                    }
                }
                std::memcpy(constants.data() + 4, environment->bytes.data(), 108 * sizeof(std::uint32_t));
                std::memcpy(view.profile_radii.data(),
                    environment->bytes.data() + 108 * sizeof(std::uint32_t),
                    sizeof(view.profile_radii));
                if ((constants[68] & ~255u) || (constants[69] & ~constants[68]) || (constants[70] & ~255u) ||
                    !std::all_of(constants.begin() + 71,
                        constants.end(),
                        [](auto bits) {
                    return std::isfinite(std::bit_cast<float>(bits));
                }) ||
                    (constants[70] && !(std::bit_cast<float>(constants[71]) > 0)) ||
                    !std::all_of(constants.begin() + 4, constants.begin() + 68, [](auto bits) {
                    return std::isfinite(std::bit_cast<float>(bits));
                })) {
                    failure = {"bf_environment_invalid", "BF scattering coefficients or masks are invalid"};
                    return false;
                }
            }
            // 8213971517 的槽 5 将八个截止深度和透射位集映射到 cb4[44..51].x 和 cb4[107].z。
            view.values[107][2] = std::bit_cast<float>(constants[68]);
            for (std::size_t j = 0; j < view.profile_radii.size(); ++j) {
                const float radius = view.profile_radii[j];
                if (!std::isfinite(radius) || ((constants[70] & (1u << j)) ? radius <= 0 : radius != 0)) {
                    failure = {"bf_environment_invalid", "BF scattering cutoff radius does not match the profile"};
                    return false;
                }
                view.values[44 + j][0] = 1;
            }
            const bool scatter = has_scattering_surface && constants[70];
            view.scattering_profiles = scatter ? constants[70] : 0u;
            return true;
        }

        // 对应 OceanResult 的 SV_Target1..7。只在显式要求与合成结果同一次着色时启用。
        constexpr std::array ocean_terms{"bf_ocean_sun_specular",
            "bf_ocean_sun_diffuse",
            "bf_ocean_refraction_uv",
            "bf_ocean_refracted_hdr",
            "bf_ocean_transmitted_hdr",
            "bf_ocean_reflection_fg",
            "bf_ocean_sky_sample"};

        /// @brief 按水面覆盖更新 HDR 和后续透明阶段的深度。
        void append_ocean_composition(
            ModelDraws &model, const View &view, const std::string &probe, bool capture_terms) {
            const auto &draft = model.draft;
            auto &plan = model.plan;
            const auto root = draft.prefix + "/bf";
            const auto hdr = draft.prefix + "/hdr";
            const auto key = [&](std::string_view label) {
                return draft.prefix + std::string(bf_output_suffix(label));
            };
            const auto extent = draft.frame.extent;
            static const auto source = [] {
                const auto bundle = bf_programs();
                auto text = std::make_shared<std::string>("#define BF_OCEAN_COMPOSE 1\n#define BF_OCEAN_SKY 1\n");
                for (const auto file : {"response.hlsl",
                         "directional.hlsl",
                         "cube.hlsl",
                         "ocean_height.hlsl",
                         "ocean_lighting.hlsl",
                         "ocean_compose.hlsl"}) {
                    text->append(bundle.files.at(file)).append("\n");
                }
                return text;
            }();
            PassGraphics pass;
            if (capture_terms) {
                static const PassSource terms{"bf/ocean/compose-terms",
                    std::make_shared<const std::string>("#define BF_OCEAN_TERMS 1\n" + *source)};
                pass.source = terms;
            } else {
                pass.source = PassSource{"bf/ocean/compose", source};
            }
            pass.vertex = "oceanComposeVertex";
            pass.fragment = "oceanComposePixel";
            pass.extent = extent;
            pass.state.colors = {{VK_FORMAT_R16G16B16A16_SFLOAT}};
            pass.colors = {{hdr, "", VK_ATTACHMENT_LOAD_OP_LOAD, {}}};
            if (capture_terms) {
                constexpr auto format = VK_FORMAT_R32G32B32A32_SFLOAT;
                for (const auto label : ocean_terms) {
                    const auto id = key(label);
                    plan.resources.emplace_back(id,
                        PassImage{
                            {extent, format, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT}});
                    pass.state.colors.push_back({format});
                    pass.colors.push_back({id, "", VK_ATTACHMENT_LOAD_OP_CLEAR, {}});
                }
            }
            pass.state.depth_format = draft.depth_format;
            pass.state.stencil_format = draft.depth_format;
            pass.state.depth_test = true;
            pass.state.depth_write = true;
            pass.depth = PassDepth{draft.prefix + "/depth"};
            pass.bindings = {{0, 1, key("bf_ocean_shore_wave") + "/depth"},
                {0, 2, view.ocean.height_projection},
                {0, 6, view.sun_buffer},
                {0, 7, key("bf_ocean_surface_words")},
                {0, 10, key("bf_ocean_tiles")},
                {0, 11, key("bf_surface_depth")},
                {0, 16, key("bf_ocean_input_hdr")},
                {0, 17, root + "/preintegrated-fg/sampler"},
                {0, 18, root + "/shadow-map"},
                {0, 19, root + "/comparison"},
                {0, 20, view.shadow_buffer},
                {0, 21, root + "/preintegrated-fg"},
                {0, 26, root + "/reflection-cube"},
                {0, 28, view.view_buffer},
                {0, 29, probe}};
            bind_cascades(pass.bindings, view, root + "/shadow-map");
            pass.draws.emplace_back();
            plan.passes.emplace_back(root + "/ocean/compose", std::move(pass));
        }

        /// @brief 主视图与海面按实际可用层绑定同一组已准备的探针资源。
        void bind_probe_sources(PassCompute &pass, const std::string &shared, bool use_dense, bool use_grid) {
            if (use_dense) {
                pass.bindings.insert(pass.bindings.end(),
                    {{0, 0, shared + "/dense-volumes"},
                        {0, 1, shared + "/dense-grid"},
                        {0, 2, shared + "/dense-mapping"},
                        {0, 3, shared + "/probe-coefficients"},
                        {0, 9, shared + "/probe-transfer"}});
            }
            if (use_grid) {
                pass.bindings.insert(
                    pass.bindings.end(), {{0, 11, shared + "/grid-lookup"}, {0, 12, shared + "/grid-transfer"}});
            }
        }

        /// @brief 以 8×8 细分块生成掩码、紧密坐标表和每类独立的间接分派。
        bool append_lighting(ModelDraws &model,
            View &view,
            const std::array<std::string, 6> &targets,
            const std::string &decode,
            std::array<std::uint32_t, 112> constants,
            std::optional<std::size_t> face,
            diagnostics::Failure &failure) {
            auto &plan = model.plan;
            const auto &draft = model.draft;
            const auto extent = face ? box_extent : draft.frame.extent;
            const auto shared = draft.prefix + "/bf";
            const auto &camera = face ? view.face_buffers[*face] : view.view_buffer;
            const auto root = face ? camera : shared;
            const auto depth = face ? view.face_depths[*face] : draft.prefix + "/depth";
            auto &sun = face ? view.face_lighting[*face] : view.sun_buffer;
            const auto requested = [&](std::string_view label) {
                return !face && draft.frame.raw_outputs &&
                    std::ranges::any_of(draft.frame.raw_outputs->resources, [&](const auto &resource) {
                    return resource == label;
                });
            };
            const bool capture_scattering = requested("bf_sss_diffuse") || requested("bf_sss_specular") ||
                requested("bf_sss_first") || requested("bf_sss_original") || requested("bf_sss_second");
            const bool solar_terms =
                requested("bf_sun_diffuse_term") || requested("bf_sun_specular_term") || requested("bf_sun_specular");
            const bool local_terms =
                requested("bf_punctual_light") || requested("bf_rectangular_light") || requested("bf_area_spot_light");
            if (requested("bf_sky_specular") && !view.sky_reflection) {
                failure = {"bf_reflection_unavailable", "BF sky specular lighting requires an active panorama"};
                return false;
            }
            const bool box_reflection = !face && !view.lookup_buffer.empty();
            const bool terms = requested("bf_box_specular") || solar_terms || requested("bf_sky_specular") ||
                requested("bf_direct_light") || local_terms;
            if (!face) {
                view.capture_sun = solar_terms || requested("bf_shadow_depth") || requested("bf_sun_visibility") ||
                    requested("bf_ocean_sun_specular") || requested("bf_ocean_sun_diffuse");
            }
            const bool dense = requested("bf_dense_irradiance");
            const bool grid_only = requested("bf_grid_irradiance");
            const bool combined = requested("bf_probe_irradiance");
            if (!face) {
                view.capture_direct = view.capture_post || requested("bf_box_tile_lighting") ||
                    requested("bf_box_influence") || requested("bf_box_camera") || dense || grid_only || combined ||
                    capture_scattering || terms || view.capture_sun || requested("bf_tile_lighting");
            }
            const auto integral = shared + "/preintegrated-fg";
            const auto width = (extent.width - 1) / 8 + 1;
            const auto height = (extent.height - 1) / 8 + 1;
            constexpr std::array entries{"lightCategory0",
                "lightCategory1",
                "lightCategory2",
                "lightCategory3",
                "lightCategory4",
                "lightCategory5",
                "lightCategory6",
                "lightCategory7"};
            constexpr std::uint32_t category_count = static_cast<std::uint32_t>(entries.size());
            constexpr std::uint32_t page_size = 65535;
            if (width > 65536 || height > 65536 || std::uint64_t(width) * height > UINT32_MAX / category_count) {
                failure = {"bf_grid_too_large", "BF lighting grid exceeds packed coordinates or list capacity"};
                return false;
            }
            const auto count = width * height;
            const auto pages = (count - 1) / page_size + 1;
            const auto masks = root + "/tile-masks";
            const auto grid = root + "/tile-grid";
            const auto commands = root + "/tile-dispatch";
            constexpr auto storage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
            plan.resources.emplace_back(masks, PassBuffer{4ull * count, storage, {}, false});
            plan.resources.emplace_back(
                grid, PassBuffer{4ull * category_count * count, storage | VK_BUFFER_USAGE_TRANSFER_DST_BIT, {}, false});
            plan.resources.emplace_back(commands,
                PassBuffer{16ull * category_count * pages, storage | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT, {}, false});
            static const PassSource tiles{
                "bf/tiles", std::make_shared<const std::string>(bf_programs().files.at("tiles.hlsl"))};
            plan.passes.push_back({root + "/classify",
                PassCompute{tiles,
                    "classifyTiles",
                    {width, height, 1},
                    {{0, 0, targets[2]}, {0, 1, masks, true}, {0, 2, commands, true}}}});
            plan.passes.push_back({grid + "/reset", PassBufferFill{grid, UINT32_MAX}});
            plan.passes.push_back({root + "/build-grid",
                PassCompute{tiles,
                    "buildLightingGrid",
                    {(width + 7) / 8, (height + 7) / 8, 1},
                    {{0, 0, targets[2]}, {0, 2, commands}, {0, 3, masks}, {0, 4, grid}}}});
            sun = root + "/sun";
            plan.resources.emplace_back(sun, PassBuffer{8 * sizeof(Row), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT});
            model.draft.result.execution.frame_inputs.push_back(sun);
            const bool scatter = !face && view.scattering_profiles != 0;
            if (capture_scattering && !scatter) {
                failure = {"bf_scattering_unavailable",
                    "BF scattering outputs require a scattering surface and active visual environment profiles"};
                return false;
            }
            static const PassSource scattering_display{
                "bf/sun-scattering", response_source("sun.hlsl", "#define BF_SCATTER\n" + decode)};
            static const PassSource scattering_capture{"bf/sun-scattering-terms",
                response_source("sun.hlsl", "#define BF_SCATTER\n#define BF_CAPTURE_TERMS\n" + decode)};
            static const PassSource scattering_local{"bf/local-scattering-terms",
                response_source(
                    "sun.hlsl", "#define BF_SCATTER\n#define BF_CAPTURE_TERMS\n#define BF_CAPTURE_LOCAL\n" + decode)};
            static const PassSource display{"bf/sun", response_source("sun.hlsl", decode)};
            static const PassSource capture{
                "bf/sun-terms", response_source("sun.hlsl", "#define BF_CAPTURE_TERMS\n" + decode)};
            static const PassSource local_capture{"bf/local-terms",
                response_source("sun.hlsl", "#define BF_CAPTURE_TERMS\n#define BF_CAPTURE_LOCAL\n" + decode)};
            auto lighting = scatter ? (local_terms    ? scattering_local
                                              : terms ? scattering_capture
                                                      : scattering_display)
                                    : (local_terms    ? local_capture
                                              : terms ? capture
                                                      : display);
            if (box_reflection) {
                lighting.name += "-box";
                lighting.text = std::make_shared<const std::string>("#define BF_BOX_REFLECTION\n" + *lighting.text);
            }
            // 6284f30..6284f78 的 5df00252h 经 6285789..6285790 覆盖默认 s0。
            if (requested("bf_box_influence") || requested("bf_box_camera")) {
                const auto &boxes = view.boxes;
                std::vector<std::array<Row, 9>> transforms;
                transforms.reserve(boxes.size());
                for (const auto &box : boxes) {
                    transforms.push_back(box.rows);
                }
                const auto source = root + "/box-transforms";
                const auto target = root + "/box-influence";
                const auto camera_target = root + "/box-camera";
                frame_inputs::buffer(plan,
                    source,
                    VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                    frame_inputs::bytes(std::span<const std::array<Row, 9>>(transforms)));
                for (const auto &output : {target, camera_target}) {
                    plan.resources.emplace_back(output,
                        PassImage{{extent,
                            VK_FORMAT_R32G32B32A32_SFLOAT,
                            VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT}});
                }
                static const PassSource box_source{"bf/box-influence", response_source("probes.hlsl")};
                plan.passes.push_back({target,
                    PassCompute{box_source,
                        "boxInfluence",
                        {width, height, 1},
                        {{0, 5, depth},
                            {0, 6, sun},
                            {0, 17, source},
                            {0, 18, target, true},
                            {0, 19, camera_target, true}}}});
            }
            const bool apply = view.probes.enabled();
            const bool active_grid = view.probes.active.has_value();
            const bool run_combined = combined || (active_grid && view.probes.dense);
            const bool run_grid = grid_only || (active_grid && !view.probes.dense);
            const bool run_dense = dense || (!active_grid && view.probes.dense);
            if (requested("bf_resolved_radiance") && !apply) {
                failure = {"bf_probe_unavailable", "BF radiance requires active probe data"};
                return false;
            }
            if (run_dense || run_grid || run_combined) {
                if (!draft.frame.sky_atlas || !draft.frame.sky_atlas->panorama) {
                    failure = {"bf_probe_unavailable", "BF probes require an active panorama"};
                    return false;
                }
                static const PassSource probe_source{"bf/probes", response_source("probes.hlsl")};
                const auto layers = view.probes.slices;
                if (run_grid || run_combined) {
                    if (!layers || std::uint64_t(layers) * extent.height > 16384) {
                        failure = {
                            "bf_grid_unavailable", "BF grid lighting layers exceed the capture extent or are absent"};
                        return false;
                    }
                }
                const auto add_probe =
                    [&](const std::string &name, const std::string &entry, bool use_dense, bool use_grid) {
                    const auto probe = root + name;
                    const auto slices = use_grid ? layers : 1u;
                    auto size = extent;
                    size.height *= slices;
                    plan.resources.emplace_back(probe,
                        PassImage{{size,
                            VK_FORMAT_R32G32B32A32_SFLOAT,
                            VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                                VK_IMAGE_USAGE_SAMPLED_BIT}});
                    PassCompute pass{probe_source,
                        entry,
                        {width, height, slices},
                        {{0, 4, camera},
                            {0, 5, depth},
                            {0, 6, sun},
                            {0, 7, targets[4]},
                            {0, 8, shared + "/default-probe"},
                            {0, 10, probe, true}}};
                    bind_probe_sources(pass, shared, use_dense, use_grid);
                    plan.passes.push_back({probe, std::move(pass)});
                };
                if (run_dense) {
                    add_probe("/dense-irradiance", "bfDenseIrradiance", true, false);
                }
                if (run_grid) {
                    add_probe("/grid-irradiance", "bfGridIrradiance", false, true);
                }
                if (run_combined) {
                    add_probe("/probe-irradiance", "bfProbeIrradiance", true, true);
                }
                if (apply) {
                    if (!face) {
                        view.observations.dense_volume = view.probes.dense;
                        view.observations.grid_slices = active_grid ? layers : 0u;
                        view.observations.active_grid_slice = view.probes.active;
                    }
                    const auto resolved = root + "/resolved-radiance";
                    const auto input = root +
                        (active_grid ? (view.probes.dense ? "/probe-irradiance" : "/grid-irradiance")
                                     : "/dense-irradiance");
                    const std::array offset{extent.height * view.probes.active.value_or(0u)};
                    upload_storage(plan, root + "/probe-offset", offset);
                    plan.resources.emplace_back(resolved,
                        PassImage{{extent,
                            VK_FORMAT_R16G16B16A16_SFLOAT,
                            VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                                VK_IMAGE_USAGE_SAMPLED_BIT}});
                    plan.passes.push_back({resolved,
                        PassCompute{probe_source,
                            "bfComposeRadiance",
                            {width, height, 1},
                            {{0, 13, targets[3]},
                                {0, 14, input},
                                {0, 15, root + "/probe-offset"},
                                {0, 16, resolved, true}}}});
                }
            }
            const auto visibility = root + "/sun-visibility";
            const bool soft = !face && !view.cascade_buffers.front().empty() && !view.shadow_noise.empty();
            plan.resources.emplace_back(visibility,
                PassImage{{extent,
                    soft ? VK_FORMAT_R8G8_UNORM : VK_FORMAT_R32_SFLOAT,
                    VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT}});
            PassCompute resolve_shadow{display,
                "deferredShadow",
                {width, height, 1},
                {{0, 5, depth},
                    {0, 6, sun},
                    {0,
                        18,
                        shared +
                            (face && !view.reflection_shadow_buffer.empty() ? "/reflection-shadow-map"
                                                                            : "/shadow-map")},
                    {0, 19, shared + "/comparison"},
                    {0,
                        20,
                        face && !view.reflection_shadow_buffer.empty() ? view.reflection_shadow_buffer
                                                                       : view.shadow_buffer},
                    {0, soft ? 71u : 21u, visibility, true},
                    {0, 4, camera}}};
            if (!face && !view.cascade_buffers.front().empty()) {
                resolve_shadow.entry = "deferredShadowCascades";
                if (soft) {
                    const auto profiles = root + "/shadow-profiles";
                    const auto bytes = std::as_bytes(std::span(constants));
                    plan.resources.emplace_back(profiles,
                        PassBuffer{
                            bytes.size(), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, {bytes.begin(), bytes.end()}, false},
                        true);
                    resolve_shadow.entry = "deferredShadowSoft";
                    resolve_shadow.bindings.push_back({0, 0, targets[0]});
                    resolve_shadow.bindings.push_back({0, 3, targets[2]});
                    resolve_shadow.bindings.push_back({0, 11, profiles});
                    resolve_shadow.bindings.push_back({0, 13, integral + "/sampler"});
                    resolve_shadow.bindings.push_back({0, 70, view.shadow_noise});
                    resolve_shadow.bindings.push_back({0, 72, depth, false, true});
                }
                bind_cascades(resolve_shadow.bindings, view, shared + "/shadow-map");
            }
            plan.passes.push_back({visibility, std::move(resolve_shadow)});
            std::vector<PassBinding> bindings{{0, 0, targets[0]},
                {0, 22, visibility},
                {0, 1, targets[1]},
                {0, 2, targets[3]},
                {0, 36, view.sky_reflection ? shared + "/reflection-cube" : targets[3]},
                {0, 35, apply ? root + "/resolved-radiance" : targets[3]},
                {0, 3, targets[2]},
                {0, 5, depth},
                {0, 6, sun},
                {0, 7, masks},
                {0, 8, grid},
                {0, 12, integral},
                {0, 13, integral + "/sampler"},
                {0, 14, targets[4]}};
            if (box_reflection) {
                bindings.push_back({0, 38, view.lookup_buffer});
                bindings.push_back({0, 39, root + (view.history_capacity ? "/box-atlas" : "/box-cube")});
                bindings.push_back({0, 40, root + (view.history_capacity ? "/box-sh-atlas" : "/box-sh")});
            }
            bind_local_lights(bindings, shared);
            const auto lighting_target = root + "/tile-lighting";
            constexpr auto packed_light = VK_FORMAT_B10G11R11_UFLOAT_PACK32;
            VkImageUsageFlags light_usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
            if (scatter) {
                light_usage |= VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
            }
            plan.resources.emplace_back(lighting_target,
                PassImage{{extent, scatter ? packed_light : VK_FORMAT_R32G32B32A32_SFLOAT, light_usage}});
            plan.passes.push_back({lighting_target + "/clear", PassImageClear{lighting_target}});
            bindings.push_back({0, 17, lighting_target});
            const auto original = root + "/sss-diffuse";
            const auto preserved = root + "/sss-specular";
            const auto first = root + "/sss-first";
            const auto reinjection = root + "/sss-original";
            const auto second = root + "/sss-second";
            if (scatter) {
                // 5e8ac272 的 RT0 与 RT1 均为 R11G11B10_FLOAT。两路量化后才进入后续卷积。
                for (const auto &id : {original, preserved, first, reinjection}) {
                    const auto format = id == preserved ? VK_FORMAT_R32G32B32A32_SFLOAT : packed_light;
                    plan.resources.emplace_back(id,
                        PassImage{{extent,
                            format,
                            VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                                VK_IMAGE_USAGE_TRANSFER_SRC_BIT}});
                    plan.passes.push_back({id + "/clear", PassImageClear{id}});
                }
                bindings.push_back({0, 33, original});
                bindings.push_back({0, 34, preserved});
            }
            if (terms) {
                for (const auto &[slot, suffix] : std::array{std::pair{9u, "/sun-diffuse"},
                         std::pair{10u, "/sun-specular"},
                         std::pair{15u, "/sun-compensated"},
                         std::pair{24u, "/direct-light"},
                         std::pair{37u, "/sky-specular"},
                         std::pair{41u, "/box-specular"},
                         std::pair{30u, "/punctual-light"},
                         std::pair{31u, "/rectangular-light"},
                         std::pair{32u, "/area-spot-light"}}) {
                    if ((slot >= 30 && slot <= 32 && !local_terms) || (slot == 41 && !box_reflection)) {
                        continue;
                    }
                    const auto id = root + suffix;
                    plan.resources.emplace_back(id,
                        PassImage{{extent,
                            VK_FORMAT_R32G32B32A32_SFLOAT,
                            VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                                VK_IMAGE_USAGE_TRANSFER_SRC_BIT}});
                    plan.passes.push_back({id + "/clear", PassImageClear{id}});
                    bindings.push_back({0, slot, id});
                }
            }
            for (std::uint32_t page = 0; page < pages; ++page) {
                for (std::uint32_t category = 0; category < entries.size(); ++category) {
                    const auto index = page * category_count + category;
                    const auto id = root + "/lighting/" + std::to_string(index);
                    constants[0] = category * count + page * page_size;
                    constants[1] = width;
                    constants[2] = category;
                    const auto bytes = std::as_bytes(std::span(constants));
                    plan.resources.emplace_back(id,
                        PassBuffer{
                            bytes.size(), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, {bytes.begin(), bytes.end()}, false},
                        true);
                    PassCompute pass{lighting, entries[category], {1, 1, 1}, bindings};
                    pass.bindings.push_back({0, 23, targets[5]});
                    pass.bindings.push_back({0, 11, id});
                    pass.indirect = {commands, 16ull * index};
                    plan.passes.push_back({id, std::move(pass)});
                }
            }
            if (scatter) {
                static const PassSource source{
                    "bf/scattering", std::make_shared<const std::string>(bf_programs().files.at("scattering.hlsl"))};
                // 邻域允许跨页和跨类别取样，首轮必须全部完成后再读取。
                for (std::uint32_t page = 0; page < pages; ++page) {
                    for (const auto category : {2u, 6u}) {
                        const auto index = page * category_count + category;
                        const auto id = root + "/lighting/" + std::to_string(index);
                        PassCompute pass{source,
                            "scatterFirst",
                            {1, 1, 1},
                            {{0, 0, original},
                                {0, 2, depth},
                                {0, 3, targets[2]},
                                {0, 5, grid},
                                {0, 6, sun},
                                {0, 7, camera},
                                {0, 8, id},
                                {0, 11, first},
                                {0, 12, reinjection}}};
                        pass.indirect = {commands, 16ull * index};
                        plan.passes.push_back({id + "/sss-first", std::move(pass)});
                    }
                }
                // 0520C34F..0520C362。首目标与已保留的高光相加，第二目标直接写入散射贡献。
                const bool separate = requested("bf_sss_second");
                PassGraphics combine;
                combine.source = source;
                combine.vertex = "scatterVertex";
                combine.fragment = separate ? "scatterSecondPair" : "scatterSecond";
                combine.extent = extent;
                combine.state.colors = {{packed_light}};
                combine.colors = {{lighting_target, "", VK_ATTACHMENT_LOAD_OP_LOAD, {}}};
                auto &blend = combine.state.colors.front().blend;
                blend.blendEnable = VK_TRUE;
                blend.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
                blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
                blend.colorBlendOp = VK_BLEND_OP_ADD;
                blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
                blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
                blend.alphaBlendOp = VK_BLEND_OP_ADD;
                if (separate) {
                    plan.resources.emplace_back(second,
                        PassImage{{extent,
                            packed_light,
                            VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT}});
                    combine.state.colors.push_back({packed_light});
                    combine.colors.push_back({second, "", VK_ATTACHMENT_LOAD_OP_CLEAR, {}});
                }
                // 光栅阶段只取共享的配置字段，不读取分派页号和类别常量。
                combine.bindings = {{0, 0, reinjection},
                    {0, 1, first},
                    {0, 2, depth},
                    {0, 3, targets[2]},
                    {0, 4, targets[4]},
                    {0, 6, sun},
                    {0, 7, camera},
                    {0, 8, root + "/lighting/0"},
                    {0, 9, targets[1]}};
                combine.draws.emplace_back();
                plan.passes.push_back({second, std::move(combine)});
            }
            return true;
        }

        /// @brief 原生区段已核对实际决策叶。覆盖或重准备改变执行入口时，不把接收表绑定给无关程序。
        bool receives_lightmap(std::string_view algorithm, std::string_view vertex) {
            if (algorithm == "bf.projected_layer" || algorithm == "bf.array_projected") {
                return vertex == "staticProjected" || vertex == "rigidProjected";
            }
            if (algorithm == "bf.intact_projected_layer") {
                return vertex == "staticProjected" || vertex == "intactProjected";
            }
            if (algorithm == "bf.direct_uv4" || algorithm == "bf.layered_uv4" || algorithm == "bf.rigid_scroll_uv4" ||
                algorithm == "bf.intact_uv4" || algorithm == "bf.weighted_uv4" ||
                algorithm == "bf.weighted_category_uv4") {
                return vertex == "staticLayeredUV4" || vertex == "rigidLayeredUV4";
            }
            if (algorithm == "bf.compact_blend") {
                return vertex == "staticDetail" || vertex == "rigidDetail";
            }
            if (vertex == "staticDetail") {
                return algorithm == "bf.ground_detail" || algorithm == "bf.ground_local" ||
                    algorithm == "bf.ground_dual_mask" || algorithm == "bf.ground_mask" ||
                    algorithm == "bf.masked_blend" || algorithm == "bf.dual_detail" ||
                    algorithm == "bf.terrain_detail" || algorithm == "bf.local_detail" ||
                    algorithm == "bf.detail_layer";
            }
            return (algorithm == "bf.fixture_uv4" && vertex == "staticFixtureUV4") ||
                (algorithm == "bf.vehicle_body" && vertex == "rigidVehicle") ||
                (algorithm == "bf.coating" && vertex == "rigidCoating") ||
                (algorithm == "bf.tint_layer" && vertex == "rigidTint");
        }

        /// @brief 每个实例的首字索引变换行，随后是软件流偏移。布料在首字之前另存风场索引。
        bool append_native(ModelDraws &model,
            const materials::PreparedImageUploads &uploads,
            View &view,
            diagnostics::Failure &failure) {
            auto &draft = model.draft;
            auto &plan = model.plan;
            const auto root = draft.prefix + "/bf";
            const auto extent = draft.frame.extent;
            const auto buffer = [&](std::string name, VkBufferUsageFlags usage, const auto &values) {
                const auto data = std::as_bytes(std::span(values));
                plan.resources.push_back(
                    {std::move(name), PassBuffer{data.size(), usage, {data.begin(), data.end()}, false}, true});
            };
            const auto input = [&](const std::string &name, VkBufferUsageFlags usage, VkDeviceSize size) {
                plan.resources.push_back({name, PassBuffer{size, usage}});
                draft.result.execution.frame_inputs.push_back(name);
            };
            const auto requested = [&](std::string_view label) {
                return draft.frame.raw_outputs && std::ranges::contains(draft.frame.raw_outputs->resources, label);
            };
            constexpr std::array box_names{"bf_box_gbuffer_0",
                "bf_box_gbuffer_1",
                "bf_box_gbuffer_2",
                "bf_box_gbuffer_3",
                "bf_box_gbuffer_4",
                "bf_box_gbuffer_5"};
            const auto &fields = draft.source->illumination_fields;
            auto &boxes = view.boxes;
            if (fields) {
                for (const auto &field : *fields) {
                    if (field.format == "bf.shadow_sampling") {
                        if (!draft.source->map_scene || !view.shadow_noise.empty() || field.provider_id != "native" ||
                            field.version != 1 || field.bytes.size() != 28 + 128 * 128 * 64 * 4) {
                            failure = {"bf_shadow_sampling_invalid", "Invalid or repeated BF shadow sampling data"};
                            return false;
                        }
                        std::array<std::uint32_t, 7> params{};
                        std::memcpy(params.data(), field.bytes.data(), sizeof(params));
                        view.shadow_samples = {float(params[0]),
                            float(params[1]),
                            std::bit_cast<float>(params[2]),
                            std::bit_cast<float>(params[3])};
                        view.shadow_angle = std::bit_cast<float>(params[4]);
                        view.shadow_near_scale = std::bit_cast<float>(params[5]);
                        view.shadow_slice = params[6];
                        if (!params[0] || !params[1] || params[0] > 36 || params[1] > 36 ||
                            !std::isfinite(view.shadow_angle) || !std::isfinite(view.shadow_near_scale) ||
                            view.shadow_near_scale < 0 || view.shadow_slice >= 64 ||
                            !std::ranges::all_of(view.shadow_samples, [](float value) {
                            return std::isfinite(value) && value >= 0;
                        })) {
                            failure = {"bf_shadow_sampling_invalid", "Unsupported BF outdoor shadow filter parameters"};
                            return false;
                        }
                        view.shadow_noise = root + "/shadow-noise";
                        upload_storage(plan, view.shadow_noise, std::span(field.bytes).subspan(sizeof(params)));
                        continue;
                    }
                    if (field.format != "bf.iblbox") {
                        continue;
                    }
                    if (field.provider_id != "native" || field.version != 6 || field.bytes.empty() ||
                        field.bytes.size() % sizeof(ReflectionBox) || field.bytes.size() > UINT32_MAX ||
                        !boxes.empty()) {
                        failure = {"bf_box_format", "Invalid or repeated BF reflection box table"};
                        return false;
                    }
                    boxes.resize(field.bytes.size() / sizeof(ReflectionBox));
                    std::memcpy(boxes.data(), field.bytes.data(), field.bytes.size());
                    for (const auto &box : boxes) {
                        if (!valid_box(box)) {
                            failure = {"bf_box_format", "Invalid BF box transform or controls"};
                            return false;
                        }
                    }
                }
            }
            const auto glass_draws = model.ordered(2);
            auto draws = model.ordered(0);
            std::erase_if(draws, [&](const auto &draw) {
                const auto &issue = draft.source->meshes[draw.mesh].material_diagnostic;
                // 计划入口已校验可延后到可见性检查的缺项，不能把诊断实例当成 BF 表面。
                return issue.has_value();
            });
            const auto depth_draws = model.ordered(depth_only_phase);
            draws.insert(draws.end(), depth_draws.begin(), depth_draws.end());
            // 纯发射器模型没有静态相机深度。延至取得帧时间后报告粒子缺项，禁止提交空帧。
            const bool pending_emitters = draws.empty() && glass_draws.empty() && !view.particle_issues.empty();
            const bool only_glass = draws.empty() && !glass_draws.empty();
            const bool forward_only = !draws.empty() && std::ranges::all_of(draws, [&](const auto &d) {
                const auto &algorithm = draft.materials[d.material].instance->program->description.key.algorithm;
                return algorithm == "bf.forward_opaque";
            });
            // 仅透明的视图没有写入反射盒的深度和表面，双源着色也不消费延迟反射。
            // 显式请求盒附件仍走下方原始输入检查。
            const bool local_reflections = !only_glass && draft.frame.sky_atlas && draft.frame.sky_atlas->panorama &&
                std::ranges::any_of(boxes, static_box);
            if ((requested("bf_box_specular") || requested("bf_box_residency")) && !local_reflections) {
                failure = {"bf_box_unavailable", "BF local specular requires a panorama and placed reflection boxes"};
                return false;
            }
            if (local_reflections) {
                view.lookup_buffer = root + "/box-lookup";
                input(view.lookup_buffer, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, (1 + 7 * box_limit) * sizeof(Row));
                if (draft.frame.continuous_frames) {
                    view.history_capacity = static_cast<std::uint32_t>(
                        std::min<std::size_t>(box_limit, std::ranges::count_if(boxes, static_box)));
                }
            }
            const bool box_sh = local_reflections || requested("bf_box_sh");
            const bool box_cube = box_sh || requested("bf_box_cube");
            view.capture_post = box_cube || requested("bf_box_post");
            const bool box_coverage = view.capture_post || requested("bf_box_coverage");
            const bool box_lighting = view.capture_post || requested("bf_box_tile_lighting");
            if (box_coverage) {
                view.coverage_buffer = root + "/capture-fade";
                input(view.coverage_buffer, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, 6 * sizeof(Row));
            }
            view.capture_surface = box_lighting || box_coverage || requested("bf_box_surface_depth") ||
                std::ranges::any_of(box_names, requested);
            const bool box_depth = requested("bf_box_depth") || view.capture_surface;
            if (boxes.empty() &&
                (box_depth || requested("bf_box_priority") || requested("bf_box_camera") ||
                    requested("bf_box_influence"))) {
                failure = {"bf_box_unavailable", "No placed BF box reflection volumes"};
                return false;
            }
            static const PassSource box_capture{
                "bf/box-capture", std::make_shared<const std::string>(bf_programs().files.at("depth_capture.hlsl"))};
            const auto box_table = [&](std::string &buffer, const std::string &target) {
                buffer = target + "-input";
                input(buffer, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, box_limit * sizeof(Row));
                plan.resources.emplace_back(target,
                    PassImage{{{32, 1},
                        VK_FORMAT_R32G32B32A32_SFLOAT,
                        VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT}});
                plan.passes.push_back({target,
                    PassCompute{box_capture, "boxPriority", {1, 1, 1}, {{0, 2, buffer}, {0, 3, target, true}}}});
            };
            if (requested("bf_box_priority")) {
                box_table(view.priority_buffer, root + "/box-priority");
            }
            if (requested("bf_box_residency")) {
                box_table(view.residency_buffer, root + "/box-residency");
            }
            auto &face_depths = view.face_depths;
            std::array<std::vector<RenderPass>, 6> face_draws, face_decals;
            std::array<std::array<std::string, 6>, 6> face_targets;
            std::array<std::string, 6> face_basis;
            if (box_depth) {
                view.capture_views = std::make_unique<std::array<ViewRows, 6>>();
                for (std::size_t face = 0; face < 6; ++face) {
                    const auto prefix = root + "/box-face-" + std::to_string(face);
                    view.face_buffers[face] = prefix + "/view";
                    input(view.face_buffers[face], VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, sizeof(view.values));
                    face_depths[face] = prefix + "/depth";
                    plan.resources.emplace_back(face_depths[face],
                        PassImage{{box_extent,
                            draft.depth_format,
                            VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                                VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                            VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT}});
                }
            }
            view.values[22] = {float(extent.width), float(extent.height), 1.f / extent.width, 1.f / extent.height};
            view.view_buffer = root + "/view";
            const auto wind_buffer = root + "/wind";
            bool wind_initialized = false;
            view.shadow_buffer = root + "/shadow-view";
            input(view.shadow_buffer, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, sizeof(view.values));
            auto bounds = draft.source->effect_bounds;
            for (const auto &mesh : draft.source->meshes) {
                if (mesh.object_foreground && view.shadow_noise.empty()) {
                    failure = {"bf_foreground_shadow_unavailable", "BF foreground placement requires a PCSS world"};
                    return false;
                }
                if (!mesh.placements) {
                    failure = {"bf_shadow_placements_missing", "BF shadow view requires source placements"};
                    return false;
                }
                for (const auto &box : mesh.placements->placement_bounds()) {
                    if (!bounds) {
                        bounds = box;
                    }
                    for (std::size_t j = 0; j < 3; ++j) {
                        bounds->min[j] = std::min(bounds->min[j], box.min[j]);
                        bounds->max[j] = std::max(bounds->max[j], box.max[j]);
                    }
                }
            }
            const auto fit = bounds ? display_normalization(*bounds) : std::nullopt;
            if (!fit) {
                failure = {"bf_shadow_bounds_invalid", "BF shadow view has no finite placement bounds"};
                return false;
            }
            view.shadow_fit = *fit;
            const auto shadow_map = root + "/shadow-map";
            const auto shadow_target = directional_depth(draft.source->map_scene);
            const PassImage directional_image{{shadow_target.extent,
                shadow_target.format,
                VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                    VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                VK_IMAGE_ASPECT_DEPTH_BIT}};
            plan.resources.emplace_back(shadow_map, directional_image);
            if (draft.source->map_scene) {
                for (std::size_t i = 0; i < view.cascade_buffers.size(); ++i) {
                    view.cascade_buffers[i] = root + "/cascade-view-" + std::to_string(i);
                    view.cascade_maps[i] = root + "/cascade-depth-" + std::to_string(i);
                    input(view.cascade_buffers[i], VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, sizeof(view.values));
                    plan.resources.emplace_back(view.cascade_maps[i], directional_image);
                }
            }
            const auto reflection_map = root + "/reflection-shadow-map";
            if (draft.source->map_scene && box_lighting) {
                view.reflection_shadow_buffer = root + "/reflection-shadow-view";
                input(view.reflection_shadow_buffer, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, sizeof(view.values));
                plan.resources.emplace_back(reflection_map, directional_image);
            }
            std::vector<bool> registered_casters(draft.source->meshes.size());
            std::array<std::vector<RenderPass>, 2> cascade_passes;
            std::vector<RenderPass> reflection_shadows;
            bool first_shadow = true;
            bool has_camera_depth = false;
            input(view.view_buffer, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, sizeof(view.values));
            const bool needs_waterline = std::ranges::any_of(glass_draws, [&](const auto &draw) {
                return draft.materials[draw.material].instance->program->description.key.algorithm == "bf.water_screen";
            });
            // 位置编码与权重组数分别由原生程序决定，四种绘制常量只按需分配。
            std::array<std::string, 4> draw_buffers{};
            std::map<std::string, PassSource> projected_sources;
            const auto projected_draw =
                [&](std::uint32_t variant, DrawView kind, std::uint32_t face = 0) -> std::string & {
                for (auto &draw : view.projected_draws) {
                    if (draw.variant == variant && draw.view == kind && draw.face == face) {
                        return draw.buffer;
                    }
                }
                auto &draw = view.projected_draws.emplace_back(
                    kind, face, variant, root + "/draw-view/" + std::to_string(view.projected_draws.size()));
                input(draw.buffer, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, kind == DrawView::motion ? 144 : 80);
                return draw.buffer;
            };
            // 先求出静态图集。单方向表面在 G-Buffer 阶段读取，背景全景仍等深度完成后再画。
            PassGraphics sky;
            std::map<std::uint32_t, std::span<const std::uint8_t>> lightmaps;
            // 隐藏天空只关闭背景和依赖该背景的图集，不改变已准备的地图光强单位。
            if (draft.source->sky_atlas && draft.source->sky_atlas->panorama) {
                view.scene_exposure = draft.source->sky_atlas->panorama->mapping[5][0];
                if (!std::isfinite(view.scene_exposure) || view.scene_exposure <= 0) {
                    failure = {"bf_exposure_invalid", "BF panorama requires a positive finite scene exposure"};
                    return false;
                }
            }
            if (draft.frame.sky_atlas && draft.frame.sky_atlas->panorama) {
                view.sky_reflection = true;
                bind_bf_panorama(sky, draft.prefix);
                sky.bindings.push_back({0, 4, view.view_buffer});
                if (draft.source->illumination_fields) {
                    for (const auto &field : *draft.source->illumination_fields) {
                        if (field.format != "bf.lightmap") {
                            continue;
                        }
                        const std::span<const std::uint8_t> data = field.bytes;
                        if (field.provider_id != "native" || field.version != 1 || data.size() < 36 ||
                            (data.size() - 4) % 32) {
                            failure = {"bf_lightmap_invalid", "Invalid BF surface lightmap table"};
                            return false;
                        }
                        for (std::size_t offset = 4; offset < data.size(); offset += 32) {
                            std::array<float, 8> row;
                            std::memcpy(row.data(), data.data() + offset, 32);
                            if (!std::ranges::all_of(row,
                                    [](float n) {
                                return std::isfinite(n);
                            }) ||
                                row[7] < 0 ||
                                (row[7] > 0 &&
                                    (row[4] < 1 || row[5] < 1 || row[6] < 0 || row[4] > 65535 ||
                                        row[5] + row[6] > 65535))) {
                                failure = {
                                    "bf_lightmap_invalid", "Invalid BF lightmap scale, offset, extent or exposure"};
                                return false;
                            }
                        }
                        std::uint32_t index;
                        std::memcpy(&index, data.data(), 4);
                        if (!lightmaps.emplace(index, data.subspan(4)).second) {
                            failure = {"bf_lightmap_invalid", "Duplicate BF surface lightmap table"};
                            return false;
                        }
                    }
                }
                if (!append_environment(model, sky, !lightmaps.empty(), view.probes, failure)) {
                    return false;
                }
                if (!lightmaps.empty()) {
                    // 41f002d2 线性过滤，三个轴均为 CLAMP。只显式取零级。
                    VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
                    sampler.minFilter = sampler.magFilter = VK_FILTER_LINEAR;
                    sampler.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
                    sampler.addressModeU = sampler.addressModeV = sampler.addressModeW =
                        VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
                    sampler.maxLod = 15;
                    plan.resources.emplace_back(root + "/lightmap-sampler", sampler, true);
                }
            }
            constexpr std::array formats{VK_FORMAT_A2B10G10R10_UNORM_PACK32,
                VK_FORMAT_R8G8B8A8_SRGB,
                VK_FORMAT_R8G8B8A8_UNORM,
                VK_FORMAT_R16G16B16A16_SFLOAT,
                VK_FORMAT_R16G16B16A16_UINT,
                VK_FORMAT_R16G16B16A16_UINT};
            const auto prepare_gbuffer =
                [&](std::array<std::string, 6> &targets, VkExtent2D size, const std::string &prefix) {
                for (std::size_t i = 0; i < targets.size(); ++i) {
                    auto &id = targets[i];
                    id = prefix + "/rt" + std::to_string(i);
                    plan.resources.push_back({id,
                        PassImage{{size,
                            formats[i],
                            VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                                VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT}}});
                    // 27309814 RVA 611c70e..611c75a。RT2 的空像素属于类别 15，不能落入普通表面列表。
                    PassImageClear clear{id};
                    if (i == 0) {
                        clear.value[2] = 1;
                    } else if (i == 2) {
                        clear.value[3] = std::bit_cast<float>(0x3d70f0f1u);
                    }
                    plan.passes.push_back({id + "/clear", std::move(clear)});
                }
            };
            std::array<std::string, 6> targets;
            prepare_gbuffer(targets, extent, root);
            if (view.capture_surface) {
                for (std::size_t i = 0; i < 6; ++i) {
                    prepare_gbuffer(face_targets[i], box_extent, face_depths[i]);
                    face_basis[i] = face_depths[i] + "/normal-basis";
                }
            }
            const auto uses_opaque_depth = [](const auto &program) {
                return program.description.key.algorithm == "bf.water_screen" ||
                    program.description.key.algorithm == "bf.soft_flow" ||
                    program.description.key.algorithm == "bf.channel_flow";
            };
            const bool compose_ocean = !draft.source->material_isolated && view.sky_reflection &&
                view.probes.enabled() && has_static_ocean(model);
            view.samples_opaque_depth = compose_ocean || (draft.source->world_volumes && !draft.source->model_effect) ||
                std::ranges::any_of(glass_draws, [&](const auto &d) {
                return uses_opaque_depth(*draft.materials[d.material].instance->program);
            });
            std::vector<RenderPass> transparent_depth;
            std::vector<RenderPass> transparent;
            std::vector<RenderPass> distortion, pre_depth, pre_color, blur_masks;
            std::vector<RenderPass> forward_opaque, volume_lights;
            const auto blur_mask = root + "/custom-blur-mask";
            const auto distortion_target = root + "/distortion";
            std::set<std::size_t> uploaded, uploaded_lightmaps;
            const auto thermal_target = draft.prefix + std::string(bf_output_suffix("bf_shell_thermal"));
            const auto thermal_depth = thermal_target + "/depth";
            const bool capture_shell = requested("bf_shell_thermal");
            bool first_thermal = true;
            const auto velocity = draft.prefix + std::string(bf_outputs[targets.size()].second);
            plan.resources.push_back({velocity,
                PassImage{{extent,
                    VK_FORMAT_R16G16_SFLOAT,
                    VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                        VK_IMAGE_USAGE_TRANSFER_SRC_BIT}}});
            plan.passes.push_back({velocity + "/clear", PassImageClear{velocity}});
            const auto capture_depth = [&](std::string_view label, const std::string &source, VkExtent2D size) {
                const bool sampled = label == "bf_surface_depth" && view.samples_opaque_depth;
                if (!sampled &&
                    (!draft.frame.raw_outputs || !std::ranges::contains(draft.frame.raw_outputs->resources, label))) {
                    return;
                }
                const auto id = draft.prefix + std::string(bf_output_suffix(label));
                VkImageUsageFlags usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
                if (sampled) {
                    usage |= VK_IMAGE_USAGE_SAMPLED_BIT;
                }
                const bool stencil = label == "bf_surface_stencil";
                const auto format = stencil ? VK_FORMAT_R8_UINT : VK_FORMAT_R32_SFLOAT;
                plan.resources.emplace_back(id, PassImage{{size, format, usage}});
                static const PassSource capture{"bf/depth-capture",
                    std::make_shared<const std::string>(bf_programs().files.at("depth_capture.hlsl"))};
                plan.passes.push_back({id,
                    PassCompute{capture,
                        stencil ? "captureStencil" : "captureDepth",
                        {(size.width + 7) / 8, (size.height + 7) / 8, 1},
                        {{0, stencil ? 13u : 0u, source, false, stencil}, {0, stencil ? 14u : 1u, id, true}}}});
            };
            const auto copy_basis =
                [&](const std::string &primary, const std::string &basis, const std::string &linear, VkExtent2D size) {
                constexpr auto usage =
                    VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
                plan.resources.emplace_back(basis, PassImage{{size, VK_FORMAT_R32_SFLOAT, usage}});
                plan.resources.emplace_back(linear, PassImage{{size, VK_FORMAT_R32G32B32A32_SFLOAT, usage}});
                static const PassSource copy{
                    "bf/basis", std::make_shared<const std::string>(bf_programs().files.at("basis.hlsl"))};
                plan.passes.push_back({primary + "/copy-normal-basis",
                    PassCompute{copy,
                        "copyNormalBasis",
                        {(size.width + 15) / 16, (size.height + 15) / 16, 1},
                        {{0, 0, primary}, {0, 1, basis, true}, {0, 2, linear, true}}}});
            };
            bool has_scattering_surface = false;
            std::vector<RenderPass> decals;
            const auto basis = root + "/normal-basis";
            const auto linear = root + "/linear-normal";
            enum class Stage {
                prepass,
                surface,
                motion,
                glass
            };
            // 六张同格式附件按原面号纵排。整数半字在 RGBA32F 里可逐项无损表示。
            const auto pack_faces =
                [&](std::string_view label, const std::array<std::string, 6> &images, bool depth, bool integer) {
                if (!requested(label) && !(box_coverage && label == "bf_box_surface_depth") &&
                    !(view.capture_post && label == "bf_box_tile_lighting")) {
                    return;
                }
                const auto id = draft.prefix + std::string(bf_output_suffix(label));
                static const PassSource floating{"bf/box-float",
                    std::make_shared<const std::string>("#define BF_BOX_FLOAT 1\n" + *box_capture.text)};
                static const PassSource words{"bf/box-words",
                    std::make_shared<const std::string>("#define BF_BOX_WORDS 1\n" + *box_capture.text)};
                plan.resources.emplace_back(id,
                    PassImage{{{box_extent.width, box_extent.height * 6},
                        depth ? VK_FORMAT_R32_SFLOAT : VK_FORMAT_R32G32B32A32_SFLOAT,
                        VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT}});
                PassCompute pack{depth ? box_capture : integer ? words : floating, "boxFaces", {32, 32, 6}, {}};
                for (std::uint32_t i = 0; i < 6; ++i) {
                    pack.bindings.push_back({0, 4 + i, images[i]});
                }
                pack.bindings.push_back({0, depth ? 1u : 3u, id, true});
                plan.passes.emplace_back(id, std::move(pack));
            };
            WindPlacements wind_data;
            if (!prepare_wind(model, draws, view, wind_data, failure)) {
                return false;
            }
            const auto &wind_indices = wind_data.indices;
            const auto &wind_records = wind_data.records;
            // 独立网格先读取清空的场景深度，再写本帧碎片，避免自身参与深度碰撞。
            if (draft.source->world_effect && !draft.source->model_effect &&
                !view.world_particles.append(model, uploads, failure)) {
                return false;
            }
            if (draft.source->model_effect && !view.particle_execution.append(model, failure)) {
                return false;
            }
            for (const auto stage : {Stage::prepass, Stage::surface, Stage::motion, Stage::glass}) {
                const bool depth = stage == Stage::prepass;
                const bool motion = stage == Stage::motion;
                const bool glass = stage == Stage::glass;
                for (const auto &d : (glass ? glass_draws : draws)) {
                    if (model.cancel.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    const auto &material = draft.materials[d.material];
                    const auto &mesh = material.meshes[d.draw];
                    const auto &original = draft.source->meshes[d.mesh];
                    const auto &program = *material.instance->program;
                    const bool gated_opaque = program.description.key.algorithm == "bf.gated_opaque";
                    const bool gated_depth = program.description.key.algorithm == "bf.gated_depth";
                    const bool forward = gated_opaque || program.description.key.algorithm == "bf.forward_opaque";
                    if (forward && depth) {
                        continue;
                    }
                    const bool color_decal = program.description.key.algorithm == "bf.color_decal";
                    const bool normal_decal = program.description.key.algorithm == "bf.normal_decal";
                    const bool decal = normal_decal || color_decal ||
                        program.description.key.algorithm == "bf.ground_decal" ||
                        program.description.key.algorithm == "bf.decal";
                    if (decal && stage != Stage::surface) {
                        continue;
                    }
                    const bool compact_skin_selector = program.execution.vertex == "skinCompactSelector";
                    const bool skin_selector = program.execution.vertex == "skinSelector";
                    const bool water_screen = program.description.key.algorithm == "bf.water_screen";
                    const bool sampled_depth = uses_opaque_depth(program);
                    const bool radiant_flow = program.description.key.algorithm == "bf.radiant_flow";
                    const bool effect = radiant_flow || sampled_depth ||
                        program.description.key.algorithm == "bf.forward_gate" ||
                        program.description.key.algorithm == "bf.forward_streak";
                    const bool selector_alpha = program.description.key.algorithm == "bf.selector_alpha";
                    const bool pane_layer = program.description.key.algorithm == "bf.pane_mask" ||
                        program.description.key.algorithm == "bf.pane_layer";
                    const bool pool_pre = program.description.key.algorithm == "bf.pool_pre";
                    const bool premultiplied_layer = pool_pre ||
                        program.description.key.algorithm == "bf.damage_layer_alpha" ||
                        program.description.key.algorithm == "bf.scroll_mask" ||
                        program.description.key.algorithm == "bf.pool";
                    const bool vehicle_tint = program.execution.vertex == "vehicleTint";
                    const bool matrix_vehicle_glass = program.execution.vertex == "matrixVehicleGlass";
                    const bool static_vehicle_glass = program.execution.vertex == "staticVehicleGlass";
                    const bool rigid_vehicle_glass =
                        matrix_vehicle_glass || static_vehicle_glass || program.execution.vertex == "rigidVehicleGlass";
                    const bool compact_glass = rigid_vehicle_glass || program.execution.vertex == "skinCompactGlass";
                    const bool vehicle_glass = compact_glass || program.execution.vertex == "skinVehicleGlass";
                    const bool layer_clear = program.description.key.algorithm == "bf.glass_layer_clear";
                    const bool clear_glass = layer_clear || program.description.key.algorithm == "bf.clear_glass";
                    const bool glass_records = clear_glass || vehicle_glass || pane_layer || selector_alpha ||
                        program.description.key.algorithm == "bf.glass" ||
                        program.description.key.algorithm == "bf.glass_layer";
                    const bool meniscus = program.execution.vertex == "skinMeniscus";
                    const bool reticle = program.execution.vertex == "skinMappedReticle" ||
                        program.execution.vertex == "skinEdgeReticle" || program.execution.vertex == "skinReticle";
                    const bool scope_glass =
                        program.execution.vertex == "skinScopeGlass" || program.execution.vertex == "skinRadialGlass";
                    const bool static_radial = program.execution.vertex == "staticRadialGlass";
                    const bool static_lens = program.execution.vertex == "staticLens";
                    const bool skin_glass = meniscus || program.execution.vertex == "skinClearGlass" ||
                        program.execution.vertex == "skinCanopy" || program.execution.vertex == "skinMarkedVisor" ||
                        program.execution.vertex == "skinVisor" || program.execution.vertex == "skinMaskedGlass" ||
                        scope_glass;
                    if (glass !=
                        (effect || glass_records || premultiplied_layer || skin_glass || static_radial ||
                            program.description.key.algorithm == "bf.liquid_surface" ||
                            program.description.key.algorithm == "bf.pane" ||
                            program.description.key.algorithm == "bf.damage_layer")) {
                        failure = {"bf_phase_invalid", "BF surface does not match its native phase"};
                        return false;
                    }
                    const bool wind_part = program.execution.vertex == "windPartUV4";
                    const bool wind_part_depth =
                        program.execution.vertex == "windPartMaskDepth" || program.execution.vertex == "windPartDepth";
                    const bool wind_layer =
                        program.execution.vertex == "windLayered" || program.execution.vertex == "windLayeredUV4";
                    const bool wind_layer_depth = program.execution.vertex == "windSingleMaskDepth" ||
                        program.execution.vertex == "windLayerDepth" ||
                        program.execution.vertex == "windLayerMaskDepth";
                    const bool wind_cable = program.execution.vertex == "windCable";
                    const bool part_cable = program.execution.vertex == "partCable";
                    const bool static_cable = program.execution.vertex == "staticCable72";
                    const bool cloth = program.description.key.algorithm == "bf.cloth";
                    const bool paint = program.description.key.algorithm == "bf.paint";
                    const bool paint_record = paint || program.description.key.algorithm == "bf.panel" ||
                        program.description.key.algorithm == "bf.coating_array";
                    const bool masked_coating = program.description.key.algorithm == "bf.masked_coating";
                    const bool coating =
                        masked_coating || paint_record || program.description.key.algorithm == "bf.coating";
                    const bool part_plant =
                        program.execution.vertex == "partLeaf" || program.execution.vertex == "partStem";
                    const bool ground_stem = program.execution.vertex == "groundStem";
                    const bool ground_stem_depth = program.execution.vertex == "groundStemDepth";
                    const bool rigid_plant =
                        program.execution.vertex == "rigidLeaf" || program.execution.vertex == "rigidStem";
                    const bool matrix_wind_stem_depth = program.execution.vertex == "matrixWindStemDepth";
                    const bool matrix_wind_depth = program.execution.vertex == "matrixWindLeafDepth";
                    const bool matrix_leaf_depth = matrix_wind_depth || program.execution.vertex == "matrixLeafDepth";
                    const bool part_leaf_depth = matrix_leaf_depth || program.execution.vertex == "partLeafDepth" ||
                        program.execution.vertex == "rigidLeafDepth";
                    const bool part_plant_depth = matrix_wind_stem_depth || part_leaf_depth ||
                        program.execution.vertex == "partLeafShadow" || program.execution.vertex == "partStemDepth";
                    const bool sway_leaf = program.execution.vertex == "swayLeaf";
                    const bool wind_leaf = program.execution.vertex == "windLeaf";
                    const bool wind_leaf_depth = program.execution.vertex == "windLeafDepth";
                    const bool plant = wind_leaf || sway_leaf || program.execution.vertex == "stemVertex" ||
                        program.execution.vertex == "leafVertex";
                    const bool fixed_leaf_depth = program.execution.vertex == "fixedLeafDepth";
                    const bool static_leaf_depth = fixed_leaf_depth || program.execution.vertex == "staticLeafDepth";
                    const bool sway_mask = program.execution.vertex == "swayMaskDepth";
                    const bool leaf_depth = wind_leaf_depth || sway_mask || program.execution.vertex == "leafDepth" ||
                        program.execution.vertex == "leafShadow";
                    const bool plant_depth = leaf_depth || program.execution.vertex == "stemDepth";
                    const bool terrain_surface = program.execution.vertex == "terrainSurface";
                    const bool static_array_weapon = program.execution.vertex == "staticWeaponArray";
                    const bool static_weapon = static_array_weapon || program.execution.vertex == "staticWeapon";
                    const bool static_vehicle = program.execution.vertex == "staticVehicle";
                    const bool static_patch = program.execution.vertex == "staticPatch";
                    const bool static_character = static_patch || program.execution.vertex == "staticCharacter";
                    const bool cluster =
                        program.execution.vertex == "clusterSurface" || program.execution.vertex == "clusterMask";
                    const bool debris_mask = program.execution.vertex == "debrisAtlasMask" ||
                        program.execution.vertex == "debrisMask" || program.execution.vertex == "clusterMask";
                    const bool debris = cluster || debris_mask || program.execution.vertex == "debrisSurface" ||
                        program.execution.vertex == "debrisAtlasSurface" || program.execution.vertex == "debrisTint";
                    if (debris &&
                        (!view.particle_execution.count ||
                            std::ranges::any_of(view.particle_execution.layouts, [&](auto layout) {
                        return (layout == ParticleExecution::Layout::cluster ||
                                   layout == ParticleExecution::Layout::anchored) != cluster;
                    }))) {
                        failure = {"bf_particle_state_required",
                            "BF debris requires matching compute inputs." + view.particle_execution.unavailable};
                        return false;
                    }
                    const bool static_surface = gated_opaque || debris || static_character || static_vehicle ||
                        static_lens || static_cable || static_radial || effect || wind_layer ||
                        program.execution.vertex == "staticSelector" ||
                        program.execution.vertex == "staticHeightLayer" ||
                        program.execution.vertex == "staticDisplay" || static_weapon || terrain_surface || plant ||
                        program.execution.vertex == "staticDecal" || program.execution.vertex == "staticPaneMask" ||
                        program.execution.vertex == "staticPaneLayer" || program.execution.vertex == "staticCable" ||
                        program.execution.vertex == "staticDetail" ||
                        program.execution.vertex == "staticGroundBlendUV2" ||
                        program.execution.vertex == "staticGroundBlend" ||
                        program.execution.vertex == "staticGroundLayer" ||
                        program.execution.vertex == "staticGroundBase" || program.execution.vertex == "staticStem" ||
                        program.execution.vertex == "staticLeaf" || program.execution.vertex == "staticBackdrop" ||
                        program.execution.vertex == "staticTint" || program.execution.vertex == "staticGlass" ||
                        program.execution.vertex == "atlasSurface" || program.execution.vertex == "scrollMaskVertex" ||
                        program.execution.vertex == "poolVertex" || program.execution.vertex == "staticGlazed" ||
                        program.execution.vertex == "paletteVertex" || program.execution.vertex == "constantVertex" ||
                        program.execution.vertex == "staticSplit" || program.execution.vertex == "staticLayered" ||
                        program.execution.vertex == "staticLayeredUV4" ||
                        program.execution.vertex == "staticFixtureUV4" || program.execution.vertex == "staticFixture" ||
                        program.execution.vertex == "weightedLayered" ||
                        program.execution.vertex == "staticProjected" || program.execution.vertex == "staticCoating" ||
                        program.execution.vertex == "staticCoatingArray" || program.execution.vertex == "staticPanel" ||
                        program.execution.vertex == "staticPaint";
                    const bool terrain_depth =
                        program.execution.vertex == "terrainMaskedDepth" || program.execution.vertex == "terrainDepth";
                    const bool terrain_holes = program.execution.vertex == "terrainMaskedDepth" ||
                        (terrain_surface && material.instance->description.textures.contains("hole_mask"));
                    const bool radial_surface = program.execution.vertex == "radialSurface";
                    const bool height_depth = program.execution.fragment == "heightCoverage";
                    const bool radial_depth = program.execution.vertex == "radialDepth";
                    const bool rotor_surface = program.execution.vertex == "rotorSurface" ||
                        program.execution.vertex == "rotorWeighted" || program.execution.vertex == "rotorProjected";
                    const bool rotor_depth =
                        program.execution.vertex == "rotorDepth" || program.execution.vertex == "rotorMaskDepth";
                    const bool skin_vehicle_depth = program.execution.vertex == "skinVehicleDepth";
                    const bool vehicle_shadow = program.execution.vertex == "vehicleShadow" || skin_vehicle_depth;
                    const bool part_vehicle_depth = program.execution.vertex == "partVehicleDepth" ||
                        program.execution.vertex == "partVehicleSingleShadow";
                    const bool weapon_mask_depth = program.execution.vertex == "weaponMaskDepth" ||
                        program.execution.vertex == "staticWeaponMaskDepth";
                    const bool arm_mask_depth = program.execution.vertex == "armMaskDepth" ||
                        program.execution.vertex == "armWindMaskDepth" || program.execution.fragment == "armCoverage";
                    const bool static_patch_depth = program.execution.vertex == "staticPatchDepth";
                    const bool character_mask_depth = static_patch_depth || arm_mask_depth ||
                        program.execution.vertex == "skinScrollDepth" || program.execution.vertex == "cardDepth" ||
                        program.execution.vertex == "characterMaskDepth" || program.execution.vertex == "patchDepth";
                    const bool multi_input_mask = height_depth || program.execution.fragment == "rotorCoverage" ||
                        program.execution.fragment == "weaponDither" || weapon_mask_depth || character_mask_depth ||
                        part_vehicle_depth || vehicle_shadow || radial_depth || terrain_holes || static_leaf_depth ||
                        part_leaf_depth || wind_leaf_depth || sway_mask || program.execution.vertex == "leafDepth" ||
                        program.execution.fragment == "biasedAlphaCoverage" ||
                        program.execution.fragment == "dualScrollCoverage" ||
                        program.execution.fragment == "atlasCoverage" || program.execution.fragment == "scrollCoverage";
                    const bool rigid_scroll_depth = depth && program.description.key.algorithm == "bf.rigid_scroll_uv4";
                    const bool tint_depth = depth && program.description.key.algorithm == "bf.tint_layer";
                    const bool coating_depth = depth && masked_coating;
                    const bool masked = coating_depth || rigid_scroll_depth || tint_depth || sway_leaf || leaf_depth ||
                        program.execution.vertex == "partLeafShadow" || program.execution.vertex == "rigidLeafShadow" ||
                        program.execution.vertex == "staticLeafShadow" || multi_input_mask ||
                        program.execution.fragment == "maskCoverage" || program.execution.fragment == "alphaCoverage";
                    const bool matrix_vehicle = program.execution.vertex == "matrixVehicle";
                    const bool rigid_vehicle = program.execution.vertex == "rigidVehicle";
                    const bool eight_vehicle = program.execution.vertex == "skinEightVehicle";
                    const bool body = eight_vehicle || static_vehicle || rigid_vehicle || matrix_vehicle ||
                        program.execution.vertex == "skinVehicle";
                    const bool array_weapon = static_array_weapon || program.execution.vertex == "skinWeaponArray";
                    const bool weapon = static_weapon || array_weapon || program.execution.vertex == "skinWeapon";
                    const bool wind_character = program.execution.vertex == "skinWindCharacter";
                    const bool wind_depth =
                        program.execution.vertex == "skinWindDepth" || program.execution.vertex == "armWindMaskDepth";
                    const bool response_character = program.execution.vertex == "skinResponseCharacter";
                    const bool patch = static_patch || program.execution.vertex == "skinPatch";
                    if ((response_character || patch) && depth) {
                        continue;
                    }
                    const bool masked_character = program.execution.vertex == "skinMaskedCharacter";
                    const bool character = static_character || patch || response_character || masked_character ||
                        wind_character || program.execution.vertex == "skinCharacter";
                    const bool matrix_wind_plant =
                        program.execution.vertex == "matrixWindLeaf" || program.execution.vertex == "matrixWindStem";
                    const bool matrix_plant = matrix_wind_plant || program.execution.vertex == "matrixStem" ||
                        program.execution.vertex == "matrixLeaf";
                    const bool part_matrix = matrix_wind_stem_depth || matrix_plant || matrix_leaf_depth ||
                        matrix_vehicle || matrix_vehicle_glass || program.execution.vertex == "matrixWeightedLayered" ||
                        program.execution.vertex == "matrixProjected" ||
                        program.execution.vertex == "matrixProjectedMaskArray" ||
                        program.execution.vertex == "matrixProjectedMask" ||
                        program.execution.vertex == "matrixConstant" || program.execution.vertex == "matrixTintBands" ||
                        program.execution.vertex == "matrixTint" || program.execution.vertex == "matrixPaint" ||
                        program.execution.vertex == "matrixPanel" || program.execution.vertex == "matrixCoating" ||
                        program.execution.vertex == "matrixCoatingArray" ||
                        program.execution.vertex == "matrixFixture" || program.execution.vertex == "matrixFixtureUV4" ||
                        program.execution.vertex == "matrixPaneMask" || program.execution.vertex == "matrixPaneLayer" ||
                        program.execution.vertex == "matrixGlassLayer" || program.execution.vertex == "matrixGlass" ||
                        program.execution.vertex == "matrixSelector" || program.execution.vertex == "matrixLayered" ||
                        program.execution.vertex == "matrixLayeredUV4" || program.execution.vertex == "matrixDepth" ||
                        program.execution.vertex == "matrixScrollDepth" ||
                        program.execution.vertex == "matrixMaskDepth";
                    const bool hair = program.execution.vertex == "bfCardVertex";
                    const bool anisotropic = hair && program.execution.fragment == "hairGBuffer";
                    const bool rigid_lash = program.execution.vertex == "rigidLashVertex";
                    const bool lash = rigid_lash || program.execution.vertex == "lashVertex";
                    const bool standard_eye = program.execution.vertex == "standardEyeVertex";
                    const bool rigid_eye = program.execution.vertex == "rigidEyeVertex";
                    const bool eye = rigid_eye || standard_eye || program.execution.vertex == "eyeVertex";
                    const bool rigid_part = program.execution.vertex == "rigidFacePartVertex";
                    const bool rigid_face = program.execution.vertex == "rigidFaceVertex";
                    const bool rigid_standard = program.execution.vertex == "rigidStandardFaceVertex";
                    const bool pre_skin = rigid_lash || rigid_eye || rigid_part || rigid_face || rigid_standard;
                    const bool face_part = rigid_part || program.execution.vertex == "facePartVertex";
                    const bool standard_face = rigid_standard || program.execution.vertex == "standardFaceVertex";
                    const bool face =
                        rigid_face || standard_face || eye || face_part || program.execution.vertex == "faceVertex";
                    const auto face_stride = standard_face ? 39u
                        : standard_eye                     ? 24u
                        : eye                              ? 40u
                        : face_part                        ? 20u
                                                           : 97u;
                    has_scattering_surface |= face || response_character;
                    const bool blade = program.execution.vertex == "skinBlade";
                    const bool skin = program.execution.vertex == "skinTint" ||
                        program.execution.vertex == "skinCoatingArray" ||
                        program.execution.vertex == "weaponMaskDepth" || program.execution.vertex == "skinLayered" ||
                        program.execution.vertex == "skinLayeredUV4" || skin_glass || lash || hair || blade ||
                        vehicle_shadow || program.execution.vertex == "skinDecal" ||
                        (vehicle_glass && !rigid_vehicle_glass) || skin_selector || compact_skin_selector ||
                        (body && !rigid_vehicle && !static_vehicle) || face || part_matrix || wind_depth ||
                        (character_mask_depth && !static_patch_depth) || (character && !static_character) ||
                        (weapon && !static_weapon) || program.execution.vertex == "skinEightDepth" ||
                        program.execution.vertex == "skinDepth" || program.execution.vertex == "skinLens" || reticle ||
                        program.execution.vertex == "skinGauges" || program.execution.vertex == "skinSignal";
                    const bool static_depth = gated_depth || program.execution.vertex == "heightDepth" || debris_mask ||
                        weapon_mask_depth || character_mask_depth || wind_layer_depth || static_leaf_depth ||
                        vehicle_shadow || terrain_depth || plant_depth || wind_depth ||
                        program.execution.vertex == "skinEightDepth" || program.execution.vertex == "skinDepth" ||
                        program.execution.vertex == "atlasDepth" || program.execution.vertex == "staticDepth" ||
                        program.execution.vertex == "shiftedScrollDepth" ||
                        program.execution.vertex == "staticScrollDepth" ||
                        program.execution.vertex == "staticMaskDepth" || program.execution.vertex == "staticLeafShadow";
                    const bool part_depth = ground_stem_depth || program.execution.vertex == "partHeightDepth" ||
                        program.execution.vertex == "rigidLeafShadow" || wind_part_depth || part_vehicle_depth ||
                        rotor_depth || program.execution.vertex == "matrixDepth" ||
                        program.execution.vertex == "matrixScrollDepth" ||
                        program.execution.vertex == "matrixMaskDepth" || radial_depth || part_plant_depth ||
                        program.execution.vertex == "partDepth" || program.execution.vertex == "partScrollDepth" ||
                        program.execution.vertex == "partMaskDepth" || program.execution.vertex == "partMaskDepthUV4";
                    const auto &params = material.instance->description.params;
                    if (cluster) {
                        const auto values = params.find(debris_mask ? "coverage_words" : "surface_words");
                        const auto *words =
                            values == params.end() ? nullptr : std::get_if<std::vector<std::uint32_t>>(&values->second);
                        const auto index = debris_mask ? 9u : 19u;
                        if (!words || words->size() <= index) {
                            failure = {"bf_particle_layout_invalid", "Missing BF particle grid constants"};
                            return false;
                        }
                        const std::array<std::uint32_t, 4> grid{(*words)[0], (*words)[1], (*words)[2], (*words)[index]};
                        auto &layout = view.particle_execution.grid;
                        if ((layout && *layout != grid) ||
                            !std::ranges::all_of(std::span(grid).first<3>(), [](auto word) {
                            const float spacing = std::bit_cast<float>(word);
                            return std::isfinite(spacing) && spacing > 0;
                        })) {
                            failure = {"bf_particle_layout_invalid",
                                "Invalid or inconsistent BF particle grids across mesh sections"};
                            return false;
                        }
                        layout = grid;
                    }
                    if ((reticle && stage == Stage::surface) || scope_glass || static_radial) {
                        const auto compensation = params.find("reticle_compensation");
                        const auto *flag = compensation == params.end()
                            ? nullptr
                            : std::get_if<std::vector<std::uint32_t>>(&compensation->second);
                        if (!flag || flag->size() != 1) {
                            failure = {"bf_scope_selector", "Invalid BF scope width selector"};
                            return false;
                        }
                        if (flag->front()) {
                            const auto scope_state = params.find("lens_zoom_fovs");
                            const auto *state = scope_state == params.end()
                                ? nullptr
                                : std::get_if<std::vector<float>>(&scope_state->second);
                            if (!state || state->size() != 3 || !((*state)[0] > 0) || !((*state)[1] > 0) ||
                                !((*state)[2] > 0) || (*state)[1] >= std::numbers::pi_v<float> ||
                                (*state)[2] >= std::numbers::pi_v<float>) {
                                failure = {"bf_scope_view_required",
                                    std::format(
                                        "BF material {} requires lens_zoom_fovs [LensZoom, FOVs.x, FOVs.y] with both angles in radians",
                                        material.instance->description.label)};
                                return false;
                            }
                            const auto scale =
                                (1.0f / (*state)[0]) * (std::tan((*state)[2] * 0.5f) / std::tan((*state)[1] * 0.5f));
                            if (!std::isfinite(scale) || scale <= 0) {
                                failure = {"bf_scope_view_invalid",
                                    "BF scope projection scale is outside the positive finite range"};
                                return false;
                            }
                        }
                    }
                    const auto flags = params.find("draw_flags");
                    const auto *words =
                        flags == params.end() ? nullptr : std::get_if<std::vector<std::uint32_t>>(&flags->second);
                    if (!words || words->size() != 1 || (words->front() & ~0xff01ff0cu) != 0x10u ||
                        ((words->front() & 0x10000u) && program.execution.vertex != "skinCharacter" &&
                            program.execution.vertex != "skinEightDepth" && program.execution.vertex != "skinDepth" &&
                            !weapon && !body && !skin_vehicle_depth && program.execution.vertex != "skinCanopy" &&
                            program.execution.vertex != "skinGauges" &&
                            program.execution.vertex != "skinCompactGlass" && !compact_skin_selector &&
                            program.execution.vertex != "staticSelector" && !static_lens && !static_radial &&
                            program.execution.vertex != "staticDepth" && !reticle &&
                            program.execution.vertex != "skinLens" && program.execution.vertex != "skinScopeGlass" &&
                            program.execution.vertex != "skinVisor" && program.execution.vertex != "skinMarkedVisor" &&
                            program.execution.vertex != "skinMaskedGlass" && program.execution.vertex != "skinSignal" &&
                            !weapon_mask_depth && !arm_mask_depth && !response_character && !patch &&
                            program.execution.vertex != "patchDepth" && !wind_character && !wind_depth) ||
                        // 69ba67a2 与 107a0529 共用无材质遮罩的覆盖程序，前者使用视图投影。
                        (((arm_mask_depth &&
                              !(program.execution.vertex == "skinDepth" &&
                                  program.execution.fragment == "armCoverage")) ||
                             program.execution.fragment == "weaponDither") &&
                            !(words->front() & 0x10000u)) ||
                        (response_character && (words->front() & 0x10000u) && !(words->front() & 0x4000u)) ||
                        (words->front() & 0xc00) == 0xc00 ||
                        ((words->front() & 0xc00) &&
                            !(static_depth || part_depth || body || blade ||
                                ((masked_coating || sway_leaf ||
                                     (paint && program.execution.vertex == "staticPaint")) &&
                                    (words->front() & 0x400u))))) {
                        failure = {"bf_raster_invalid", "Missing or unsupported BF draw state"};
                        return false;
                    }
                    const auto raster = words->front();
                    // 25c9912f 的入口使用四权重，e9e176c5 和 469f545c 读取普通 68 字节表。
                    const bool skin_surface =
                        (character && !static_character) || program.description.key.algorithm == "bf.opaque_visor";
                    const bool four_weights = skin_surface && (raster & 0x8000u);
                    const bool vehicle_mask = body && depth && (raster & 0x2000u);
                    if (((static_depth || part_depth) && !depth && !(terrain_depth && motion)) ||
                        ((raster & 0x100) && depth)) {
                        continue;
                    }
                    const auto base = root + "/" + std::to_string(d.mesh);
                    const auto instances = original.placements->values();
                    if (!mesh.source_buffer ||
                        original.source_buffer.size() < (static_surface || static_depth || skin ? 64u : 88u) ||
                        instances.size() > UINT32_MAX / 6) {
                        failure = {"bf_stream_invalid", "Missing or invalid BF software vertex stream"};
                        return false;
                    }
                    std::uint32_t endpoint_offset = 0;
                    if (branch_wind_program(program.execution.vertex)) {
                        std::memcpy(&endpoint_offset, original.source_buffer.data() + 60, 4);
                        auto table_end = original.source_buffer.size();
                        if (endpoint_offset && part_matrix) {
                            std::uint32_t parts = 0;
                            std::memcpy(&parts, original.source_buffer.data() + table_end - 4, 4);
                            if (!parts || parts > (table_end - 4) / 48) {
                                failure = {"bf_wind_table_invalid", "BF branch palette exceeds the vertex stream"};
                                return false;
                            }
                            table_end -= 4 + 48ull * parts;
                        }
                        if (endpoint_offset &&
                            (endpoint_offset < 152 || endpoint_offset % 4 || endpoint_offset >= table_end ||
                                (table_end - endpoint_offset) % 16 != 8)) {
                            failure = {"bf_wind_table_invalid",
                                "BF branch endpoints require a reserved row and complete pairs"};
                            return false;
                        }
                    }
                    const bool uses_wind = wind_leaf || wind_leaf_depth || endpoint_offset || sway_mask || sway_leaf ||
                        wind_part || wind_part_depth || wind_layer || wind_layer_depth || wind_cable || cloth ||
                        wind_character || wind_depth;
                    if (uses_wind && !wind_initialized) {
                        // 5cec77c..5cec7ad。零号槽供静风实例使用，其余槽按位置和参数登记。
                        if (wind_records.size() >= 65535) {
                            failure = {"bf_wind_capacity", "BF MeshWind indices exceed the native 16-bit range"};
                            return false;
                        }
                        const bool integrate = !wind_records.empty();
                        const auto count = wind_buffer + "/count";
                        const auto slots = wind_buffer + "/indices";
                        const auto n = static_cast<std::uint32_t>(wind_records.size() + 1);
                        std::vector<std::uint32_t> indices(n);
                        for (std::uint32_t i = 0; i < n; ++i) {
                            indices[i] = i;
                        }
                        if (integrate) {
                            view.wind_slots = n;
                            view.wind_reset = count;
                            input(count, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, 16);
                        } else {
                            buffer(count, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, std::array<std::uint32_t, 4>{1});
                        }
                        buffer(slots, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, indices);
                        plan.resources.emplace_back(wind_buffer,
                            PassBuffer{64ull * n,
                                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                                {},
                                false},
                            false,
                            integrate ? ResourceLifetime::view_history : ResourceLifetime::history);
                        // 静风也逐帧提交清零，保证当前图在首次深度读取前已写入零号槽。
                        static const PassSource clear{"bf/mesh-wind-clear",
                            std::make_shared<const std::string>(bf_programs().files.at("mesh_wind_clear.hlsl"))};
                        plan.passes.push_back({wind_buffer + "/clear",
                            PassCompute{clear,
                                "meshWindClear",
                                {(n + 63) / 64, 1, 1},
                                {{0, 0, count}, {0, 1, slots}, {0, 2, wind_buffer, true}}}});
                        if (integrate) {
                            const auto records = wind_buffer + "/instances";
                            view.wind_parameters = wind_buffer + "/constants";
                            buffer(records, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, wind_records);
                            input(view.wind_parameters, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, 64);
                            static const PassSource compute{"bf/mesh-wind",
                                std::make_shared<const std::string>(bf_programs().files.at("mesh_wind.hlsl"))};
                            plan.passes.push_back({wind_buffer + "/integrate",
                                PassCompute{compute,
                                    "meshWind",
                                    {(n + 62) / 64, 1, 1},
                                    {{0, 0, view.wind_parameters}, {0, 1, records}, {0, 2, wind_buffer}}}});
                            constexpr auto capture_usage =
                                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
                            if (requested("bf_mesh_wind_input")) {
                                const auto dest = wind_buffer + "/input";
                                plan.resources.emplace_back(
                                    dest, PassBuffer{wind_records.size() * sizeof(WindRecord), capture_usage});
                                plan.passes.push_back({dest,
                                    PassCompute{compute,
                                        "captureWindInput",
                                        {(n + 62) / 64, 1, 1},
                                        {{0, 1, records}, {0, 3, dest, true}}}});
                            }
                            if (requested("bf_mesh_wind_parameters")) {
                                const auto dest = wind_buffer + "/parameters";
                                plan.resources.emplace_back(dest, PassBuffer{64, capture_usage});
                                plan.passes.push_back({dest,
                                    PassCompute{compute,
                                        "captureWindParameters",
                                        {1, 1, 1},
                                        {{0, 0, view.wind_parameters}, {0, 4, dest, true}}}});
                            }
                        }
                        wind_initialized = true;
                    }
                    if (uploaded.insert(d.mesh).second) {
                        const bool prefixed_record = matrix_wind_plant || matrix_wind_depth || rotor_surface ||
                            height_depth || rotor_depth || radial_surface || radial_depth || wind_part ||
                            wind_part_depth || wind_layer || wind_layer_depth || wind_cable || part_cable ||
                            static_cable || cloth || plant || plant_depth || fixed_leaf_depth || part_plant ||
                            (part_plant_depth && !matrix_leaf_depth && program.execution.vertex != "rigidLeafDepth");
                        const auto stride = prefixed_record ? 18u : 17u;
                        std::uint32_t instance_value = 0;
                        if (height_depth || radial_depth || radial_surface) {
                            const auto it = params.find(height_depth ? "height_threshold" : "radial_value");
                            const auto *value =
                                it != params.end() ? std::get_if<std::vector<float>>(&it->second) : nullptr;
                            if (!value || value->size() != 1 || !std::isfinite(value->front())) {
                                failure = height_depth ? diagnostics::Failure{"bf_height_threshold_missing",
                                                             "BF coverage requires a finite instance height"}
                                                       : diagnostics::Failure{"bf_radial_value_missing",
                                                             "BF radial deformation requires a native instance value"};
                                return false;
                            }
                            instance_value = std::bit_cast<std::uint32_t>(value->front());
                        }
                        std::uint32_t screen_word = 0;
                        if (water_screen) {
                            const auto it = params.find("screen_word");
                            const auto *value =
                                it == params.end() ? nullptr : std::get_if<std::vector<std::uint32_t>>(&it->second);
                            if (!value || value->size() != 1) {
                                failure = {
                                    "bf_water_screen_instance", "BF water screen requires one native instance weight"};
                                return false;
                            }
                            screen_word = value->front();
                        }
                        std::vector<std::uint32_t> records(instances.size() * stride), indices(instances.size());
                        std::uint32_t bones = 0;
                        bool bound = false;
                        const auto end = original.source_buffer.size() - 4;
                        if (skin) {
                            std::memcpy(&bones, original.source_buffer.data() + end, 4);
                            bound = (bones & 0x80000000u) != 0;
                            bones &= 0x7fffffffu;
                            if (!bones || bones > 65536 || end < 64 + (bound ? 52 : 48) * bones ||
                                instances.size() > UINT32_MAX / (5 + 3 * bones)) {
                                failure = {"bf_skin_invalid", "Invalid BF software skin palette"};
                                return false;
                            }
                        }
                        const auto rows = skin ? 5 + 3 * bones : 6;
                        const bool animated = bound || original.source_control_root.has_value();
                        const auto stride_rows = rows * (animated ? 2u : 1u);
                        if ((animated && rows > 65535) || instances.size() > UINT32_MAX / stride_rows) {
                            failure = {
                                "bf_transform_capacity", "BF transform history exceeds the addressable bank range"};
                            return false;
                        }
                        TransformTable table{
                            base + "/transforms", d.mesh, rows, bones, !skin && !static_surface && !static_depth};
                        if (bound && !table.bind_palette(original, failure)) {
                            return false;
                        }
                        const auto wind = wind_indices.find(d.mesh);
                        if (endpoint_offset && view.wind_slots &&
                            (wind == wind_indices.end() || wind->second.size() != instances.size())) {
                            failure = {
                                "bf_wind_placement_invalid", "MeshWind slot count differs from static placement count"};
                            return false;
                        }
                        table.data.resize(instances.size() * stride_rows);
                        for (std::size_t i = 0; i < instances.size(); ++i) {
                            indices[i] = static_cast<std::uint32_t>(i);
                            auto *record = records.data() + stride * i + (prefixed_record ? 1 : 0);
                            if (height_depth || radial_depth || radial_surface) {
                                records[stride * i] = instance_value;
                            } else if (endpoint_offset && view.wind_slots) {
                                records[stride * i] = wind->second[i];
                            }
                            if (water_screen) {
                                std::memcpy(record, original.source_buffer.data(), 64);
                                record[16] = screen_word;
                            } else {
                                record[0] = indices[i] * stride_rows;
                                std::memcpy(record + 1, original.source_buffer.data(), 64);
                            }
                        }
                        if (pre_skin) {
                            const auto vertices = original.vertices.size();
                            if (instances.empty() || !vertices || vertices > 65535 * 64 || instances.size() > 65535 ||
                                vertices > UINT32_MAX / 48 / instances.size()) {
                                failure = {"bf_face_pretransform_capacity",
                                    "BF face pretransform streams exceed dispatch limits"};
                                return false;
                            }
                            const auto count = static_cast<std::uint32_t>(vertices);
                            const auto copies = static_cast<std::uint32_t>(instances.size());
                            for (std::uint32_t i = 0; i < copies; ++i) {
                                records[stride * i] = 0;
                                records[stride * i + 15] = i * count * 48;
                            }
                            const auto params_name = base + "/skin-constants";
                            const auto dest = base + "/skinned";
                            // 3037 的计算着色器已输出世界空间位置。图形阶段 t66[3] 的三行是单位变换。
                            const std::array<Row, 4> placement{
                                Row{}, Row{1, 0, 0, 0}, Row{0, 1, 0, 0}, Row{0, 0, 1, 0}};
                            buffer(base + "/rigid", VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, placement);
                            const auto settings = std::array{count,
                                stride_rows,
                                rows,
                                rigid_eye || rigid_lash                    ? 1u
                                    : rigid_part                           ? 6u
                                    : rigid_standard && (raster & 0x8000u) ? 4u
                                                                           : 8u};
                            buffer(params_name, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, settings);
                            plan.resources.emplace_back(dest,
                                PassBuffer{vertices * copies * 48, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, {}, false});
                            static const PassSource deform{"bf/face-skin",
                                std::make_shared<const std::string>(bf_programs().files.at("face_skin.hlsl"))};
                            plan.passes.push_back({base + "/skin",
                                PassCompute{deform,
                                    "skinFaceStreams",
                                    {(count + 63) / 64, copies, 1},
                                    {{0, 0, params_name},
                                        {0, 1, *mesh.source_buffer},
                                        {0, 2, table.name},
                                        {0, 3, dest, true}}}});
                            if (rigid_face) {
                                if (!face_adjacency(original)) {
                                    failure = {"bf_face_adjacency",
                                        "BF face requires verified single-section adjacency from the mesh GPU graph"};
                                    return false;
                                }
                                const auto triangles = static_cast<std::uint32_t>(original.indices.size() / 3);
                                const auto faces = base + "/triangle-normals";
                                buffer(base + "/face-counts",
                                    VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                                    std::array{count, triangles, 0u, 0u});
                                buffer(base + "/face-indices",
                                    VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                                    original.indices.bytes());
                                plan.resources.emplace_back(faces,
                                    PassBuffer{std::size_t{triangles} * copies * 8,
                                        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                                        {},
                                        false});
                                static const PassSource normals{"bf/face-normals",
                                    std::make_shared<const std::string>(bf_programs().files.at("face_normals.hlsl"))};
                                plan.passes.push_back({base + "/triangle-normals-pass",
                                    PassCompute{normals,
                                        "faceTriangles",
                                        {(triangles + 63) / 64, copies, 1},
                                        {{0, 0, base + "/face-counts"},
                                            {0, 1, base + "/face-indices"},
                                            {0, 2, dest},
                                            {0, 3, faces, true}}}});
                                plan.passes.push_back({base + "/vertex-normals",
                                    PassCompute{normals,
                                        "faceDirections",
                                        {(count + 63) / 64, copies, 1},
                                        {{0, 0, base + "/face-counts"},
                                            {0, 4, *mesh.source_buffer},
                                            {0, 5, faces},
                                            {0, 6, dest}}}});
                            }
                        }
                        if (animated) {
                            input(table.name, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, table.data.size() * sizeof(Row));
                            view.controlled.push_back(std::move(table));
                        } else {
                            table.fill(original, original.source_to_reference, 0);
                            buffer(table.name, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, table.data);
                        }
                        if (body || vehicle_tint || face || coating || glass_records || weapon || character) {
                            const auto found = params.find("instance_words");
                            const auto *values = found == params.end()
                                ? nullptr
                                : std::get_if<std::vector<std::uint32_t>>(&found->second);
                            if (!values ||
                                values->size() !=
                                    (body ? 168u
                                            : face                       ? ((face_stride + 3u) & ~3u)
                                            : response_character         ? 48u
                                            : patch                      ? 60u
                                            : masked_character           ? 56u
                                            : wind_character             ? 68u
                                            : character                  ? 64u
                                            : array_weapon               ? 164u
                                            : weapon                     ? 148u
                                            : vehicle_tint || pane_layer ? 4u
                                            : selector_alpha             ? 32u
                                            : glass                      ? 8u
                                            : paint_record               ? 24u
                                                                         : 28u)) {
                                failure = {"bf_instance_invalid", "Missing BF surface instance fields"};
                                return false;
                            }
                            // 分层窗、车辆玻璃、车漆、涂层的 80、92、96、104 字节记录分别从 +12、+24、+20、+24 存放动态地址。
                            const bool single = character && (raster & 0x4000u);
                            // 388 字节面部记录的末尾三字填充只属于常量缓冲。
                            const auto surface_stride = body ? 167u
                                : vehicle_tint               ? 18u
                                : face                       ? face_stride
                                : response_character         ? 45u - unsigned(single)
                                : patch                      ? 59u - unsigned(single)
                                : masked_character           ? 54u - unsigned(single)
                                : character                  ? 64u + unsigned(wind_character) - unsigned(single)
                                : array_weapon               ? 164u
                                : weapon                     ? 148u
                                : pane_layer                 ? 20u
                                : selector_alpha             ? 29u + unsigned(skin_selector)
                                : vehicle_glass              ? (compact_glass ? 25u : 26u)
                                : glass                      ? 23u
                                : paint_record               ? 24u
                                                             : 26u;
                            std::vector<std::uint32_t> surface_records(instances.size() * surface_stride);
                            for (std::size_t i = 0; i < instances.size(); ++i) {
                                auto *row = surface_records.data() + i * surface_stride;
                                std::copy_n(values->data(),
                                    vehicle_tint                   ? 1u
                                        : face                     ? face_stride
                                        : pane_layer               ? 3u
                                        : vehicle_glass            ? 8u
                                        : glass && !selector_alpha ? 6u
                                                                   : surface_stride,
                                    row);
                                const auto *draw = records.data() + i * 17;
                                if (compact_glass) {
                                    std::copy_n(draw, 17, row + 8);
                                } else if (vehicle_glass) {
                                    row[8] = draw[0];
                                    std::copy_n(draw, 17, row + 9);
                                } else if (skin_selector) {
                                    row[7] = draw[0];
                                    std::copy_n(draw, 17, row + 8);
                                } else if (face) {
                                    std::copy_n(draw,
                                        17,
                                        row +
                                            (standard_face         ? 19u
                                                    : standard_eye ? 5u
                                                    : eye          ? 17u
                                                    : face_part    ? 2u
                                                                   : 71u));
                                } else if (body) {
                                    // +384 的辅助骨骼表已重排至同一变换地址，+408 起保存主地址和十六个流偏移。
                                    if (!matrix_vehicle && !rigid_vehicle && !static_vehicle) {
                                        row[96] = draw[0];
                                    }
                                    std::copy_n(draw, 17, row + 102);
                                } else if (patch) {
                                    if (!single) {
                                        row[28] = draw[0];
                                    }
                                    std::copy_n(draw, 17, row + surface_stride - 25);
                                } else if (response_character) {
                                    if (!single) {
                                        row[19] = draw[0];
                                    }
                                    std::copy_n(draw, 17, row + surface_stride - 21);
                                } else if (character) {
                                    // 风场与第二骨骼表各占一字。双表在上传副本合并后共用同一地址。
                                    if (!single) {
                                        row[masked_character ? 24u : 30 + unsigned(wind_character)] = draw[0];
                                    }
                                    std::copy_n(draw, 17, row + surface_stride - (masked_character ? 24u : 28u));
                                } else if (weapon) {
                                    // 592 字节实例的地址与流表分别在 352、364，之间两个字是原始 UV 倍率。
                                    const auto transform_word = array_weapon ? 98u : 88u;
                                    row[transform_word] = draw[0];
                                    std::copy_n(draw + 1, 16, row + transform_word + 3);
                                } else {
                                    std::copy_n(draw,
                                        17,
                                        row +
                                            (vehicle_tint            ? 1
                                                    : pane_layer     ? 3
                                                    : selector_alpha ? 7
                                                    : paint_record   ? 5
                                                                     : 6));
                                }
                            }
                            buffer(base + "/surface-records", VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, surface_records);
                        }
                        buffer(base + "/records", VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, records);

                        buffer(base + "/indices", VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, indices);
                    }
                    PassGraphics pass;
                    pass.source = source(*material.instance);
                    if (endpoint_offset) {
                        const auto key = pass.source.name + "/branch-wind";
                        auto [phase, inserted] = projected_sources.try_emplace(key);
                        if (inserted) {
                            phase->second = {key,
                                std::make_shared<const std::string>("#define BF_BRANCH_WIND 1\n" + *pass.source.text)};
                        }
                        pass.source = phase->second;
                    }
                    pass.vertex = depth && !blade && !vehicle_mask && !static_depth && !part_depth
                        ? (rigid_lash                             ? "rigidLashDepth"
                                  : lash                          ? "lashDepth"
                                  : masked_character              ? "maskedCharacterDepth"
                                  : skin_surface || eight_vehicle ? "skinSurfaceDepth"
                                  : body                          ? "vehicleDepth"
                                  : face                          ? (pre_skin     ? "preSkinDepth"
                                                                            : eye ? "eyeDepth"
                                                                                  : "faceDepth")
                                  : cloth                         ? "clothDepth"
                                  : part_cable                    ? "partCableDepth"
                                  : static_cable                  ? "staticCable72Depth"
                                  : wind_cable                    ? "windCableDepth"
                                  : static_surface                ? "staticDepth"
                                                                  : "rigidDepth")
                        : program.execution.vertex;
                    pass.fragment = lash && depth   ? "lashCoverage"
                        : masked_character && depth ? "maskedCharacterCoverage"
                        : vehicle_mask              ? "vehicleCoverage"
                        : depth && !masked          ? (cloth ? "depthCoverage" : "")
                                                    : program.execution.fragment;
                    if (depth && debris) {
                        pass.vertex = debris_mask ? program.execution.vertex : "debrisDepth";
                        pass.fragment = program.execution.vertex == "debrisAtlasMask" ? "debrisAtlasCoverage"
                            : cluster && (raster & 0x800u)                            ? "clusterShadow"
                                                                                      : "debrisCoverage";
                    }
                    if (depth && sway_leaf) {
                        pass.vertex = "swayLeafDepth";
                        pass.fragment = "swayLeafCoverage";
                    }
                    if (coating_depth) {
                        pass.vertex = "coatingMaskDepth";
                        pass.fragment = "maskCoverage";
                    }
                    if (rigid_scroll_depth) {
                        pass.vertex = "rigidScrollDepth";
                        pass.fragment = "rigidScrollCoverage";
                    }
                    if (tint_depth) {
                        pass.vertex = "tintMaskDepth";
                        pass.fragment = "tintAlphaCoverage";
                    }
                    if (depth && terrain_surface) {
                        pass.vertex = terrain_holes ? "terrainMaskedDepth" : "terrainDepth";
                        pass.fragment = terrain_holes ? "terrainPageCoverage" : "";
                    }
                    const bool full_card = (lash || hair) && (raster & 0x4000u);
                    if (full_card) {
                        pass.vertex = "fullCardVertex";
                    }
                    if (motion) {
                        pass.vertex = cluster ? "clusterMotion"
                            : debris          ? "debrisMotion"
                            : full_card       ? ((raster & 0x8000u) ? "eyeMotion" : "faceMotion")
                            : rigid_lash      ? "preSkinMotion"
                            : (lash || hair)
                            ? ((raster & 0x100u) ? ((raster & 0x8000u) ? "skinMotion" : "skinEightMotion")
                                                 : "eyeMotion")
                            : face                             ? (pre_skin     ? "preSkinMotion"
                                                                         : eye ? "eyeMotion"
                                                                               : "faceMotion")
                            : matrix_wind_plant                ? "matrixWindPlantMotion"
                            : matrix_plant                     ? "matrixPlantMotion"
                            : part_matrix                      ? "matrixMotion"
                            : blade                            ? "bladeMotion"
                            : rotor_surface                    ? "rotorMotion"
                            : radial_surface                   ? "radialMotion"
                            : terrain_depth || terrain_surface ? "terrainMotion"
                            : wind_character                   ? "skinWindMotion"
                            : four_weights                     ? "skinMotion"
                            : skin_surface || eight_vehicle    ? "skinEightMotion"
                            : skin                             ? "skinMotion"
                            : part_plant                       ? "partPlantMotion"
                            : gated_opaque                     ? "gatedMotion"
                            : ground_stem                      ? "groundStemMotion"
                            : rigid_plant                      ? "rigidLeafMotion"
                            : sway_leaf                        ? "swayLeafMotion"
                            : wind_leaf                        ? "windLeafMotion"
                            : plant                            ? "plantMotion"
                            : cloth                            ? "clothMotion"
                            : part_cable                       ? "partCableMotion"
                            : static_cable                     ? "plantMotion"
                            : wind_cable                       ? "windCableMotion"
                            : wind_part                        ? "windPartMotion"
                            : wind_layer                       ? "windLayerMotion"
                            : static_surface                   ? "staticMotion"
                                                               : "rigidMotion";
                        pass.fragment = "motionVectors";
                    }
                    pass.extent = extent;
                    pass.state.vertices = {{0, 4, VK_VERTEX_INPUT_RATE_INSTANCE}};
                    pass.state.attributes = {{0, 0, VK_FORMAT_R32_UINT, 0}};
                    pass.state.front = mesh.vertex_layout.front;
                    // 27309814 镜像条件命中的排列已经翻转 K[7] 位 3，抵消公共放置步骤的重复翻转。
                    if (water_screen) {
                        // 近面顶点绕过场景变换。原始 XY 的正向三角形在 Vulkan 投影翻转 Y 后为逆时针。
                        pass.state.front = VK_FRONT_FACE_COUNTER_CLOCKWISE;
                    } else if (((raster & 8) == 0) != ((raster & 0x200) != 0)) {
                        pass.state.front = pass.state.front == VK_FRONT_FACE_COUNTER_CLOCKWISE
                            ? VK_FRONT_FACE_CLOCKWISE
                            : VK_FRONT_FACE_COUNTER_CLOCKWISE;
                    }
                    pass.state.cull = material.instance->state.two_sided ? VK_CULL_MODE_NONE : VK_CULL_MODE_BACK_BIT;
                    pass.state.depth_format = draft.depth_format;
                    pass.state.stencil_format = draft.depth_format;
                    pass.state.depth_test = true;
                    const auto &depth_state = material.instance->state.depth_stencil;
                    const bool glass_depth = glass && depth_state && depth_state->depth_write;
                    pass.state.depth_write = !motion && !glass && !decal;
                    pass.state.depth_compare =
                        motion || (!depth && (raster & 0x2000u)) ? VK_COMPARE_OP_EQUAL : VK_COMPARE_OP_GREATER_OR_EQUAL;
                    if (decal) {
                        pass.state.depth_bias_constant = 200;
                        pass.state.depth_bias_slope = 0.1f;
                    }
                    if (depth && !debris && !lash && !masked_character && !vehicle_mask && !cloth && !masked &&
                        !terrain_depth && !terrain_surface) {
                        pass.state.depth_bias_constant = -1000;
                        pass.state.depth_bias_slope = -1;
                    }
                    if (glass_depth) {
                        if (!materials::graphics_depth_stencil(*depth_state, pass.state, failure)) {
                            return false;
                        }
                    } else if (!motion && !glass) {
                        constexpr StencilFace stencil_face{VK_STENCIL_OP_KEEP,
                            VK_STENCIL_OP_REPLACE,
                            VK_STENCIL_OP_KEEP,
                            VK_COMPARE_OP_GREATER_OR_EQUAL};
                        pass.state.stencil =
                            StencilState{stencil_face, stencil_face, 0x08, static_cast<std::uint8_t>(decal ? 0 : 0xfe)};
                    }
                    pass.depth = PassDepth{draft.prefix + "/depth", VK_ATTACHMENT_LOAD_OP_LOAD, 0};
                    const auto float_position = (raster >> 12) & 1u;
                    const auto first_weights_only = (raster >> 15) & 1u;
                    const auto variant = float_position + 2 * first_weights_only;
                    const bool draw_view = (raster & 0x10000u) != 0;
                    auto &draw_buffer = draw_view
                        ? projected_draw(variant, motion ? DrawView::motion : DrawView::camera)
                        : draw_buffers[variant];
                    if (draw_view) {
                        // 保持源程序中的相机集合与绘制投影分离。普通区段不占用额外的矩阵缓冲。
                        const auto key = pass.source.name + (motion ? "/draw-history" : "/draw-view");
                        auto [phase, inserted] = projected_sources.try_emplace(key);
                        if (inserted) {
                            const auto defines = motion ? "#define BF_DRAW_VIEW 1\n#define BF_DRAW_HISTORY 1\n"
                                                        : "#define BF_DRAW_VIEW 1\n";
                            phase->second = {key, std::make_shared<const std::string>(defines + *pass.source.text)};
                        }
                        pass.source = phase->second;
                    } else if (draw_buffer.empty()) {
                        draw_buffer = root + "/draw/" + std::to_string(variant);
                        buffer(draw_buffer,
                            VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                            std::array{0u, 1u, float_position, first_weights_only});
                    }
                    // 71bb8464 预深度与 0b157fe4 运动都按 68 字节寻址，只有车漆表面使用 96 字节记录。
                    pass.bindings = {{0, 0, draw_buffer},
                        {0, 4, view.view_buffer},
                        {0,
                            16,
                            base +
                                (((body && (!depth || vehicle_mask)) || (face && !depth) || vehicle_tint ||
                                     glass_records || (coating && !depth) || weapon || (character && !depth)) &&
                                            !motion
                                        ? "/surface-records"
                                        : "/records")},
                        {0, 17, *mesh.source_buffer},
                        {0, 66, base + (pre_skin ? "/rigid" : "/transforms")}};
                    if (pre_skin) {
                        pass.bindings.push_back({0, 67, base + "/skinned"});
                    }
                    if (debris) {
                        pass.bindings.push_back({0, 18, view.particle_execution.root + "/data"});
                        pass.bindings.push_back({0, 19, view.particle_execution.root + "/properties"});
                    }
                    const auto lit = lightmaps.find(original.mesh);
                    if (stage == Stage::surface && lit != lightmaps.end() &&
                        receives_lightmap(program.description.key.algorithm, program.execution.vertex)) {
                        const auto table = lit->second;
                        std::uint32_t uv = 0;
                        std::memcpy(&uv, original.source_buffer.data() + 52, 4);
                        if (table.size() / 32 != instances.size() || uv < 64 || uv > original.source_buffer.size() ||
                            (original.source_buffer.size() - uv) / 12 < original.vertices.size()) {
                            failure = {"bf_lightmap_invalid", "BF lightmap placement or vertex stream mismatch"};
                            return false;
                        }
                        const auto key = pass.source.name + "/unidirectional";
                        auto [phase, inserted] = projected_sources.try_emplace(key);
                        if (inserted) {
                            phase->second = {key,
                                std::make_shared<const std::string>("#define BF_LIGHTMAP 1\n" + *pass.source.text)};
                        }
                        pass.source = phase->second;
                        if (uploaded_lightmaps.insert(d.mesh).second) {
                            // InstanceSet 按行列式符号和空间树重排实例。保持与变换表完全相同的 GPU 下标。
                            std::vector<std::array<float, 8>> ordered(instances.size());
                            for (std::size_t i = 0; i < instances.size(); ++i) {
                                const auto source_index = instances[i].placement_index;
                                if (source_index >= instances.size()) {
                                    failure = {"bf_lightmap_invalid", "BF lightmap placement index out of range"};
                                    return false;
                                }
                                std::memcpy(ordered[i].data(), table.data() + 32ull * source_index, 32);
                            }
                            buffer(base + "/lightmap", VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, ordered);
                        }
                        pass.bindings.push_back({0, 41, base + "/lightmap"});
                        pass.bindings.push_back({0, 42, root + "/static-irradiance"});
                        pass.bindings.push_back({0, 43, root + "/static-direction"});
                        pass.bindings.push_back({0, 44, root + "/lightmap-sampler"});
                    }
                    if (uses_wind) {
                        pass.bindings.push_back({0, endpoint_offset ? 19u : 18u, wind_buffer});
                    }
                    for (const auto &binding : material.bound.bindings) {
                        if ((!forward || gated_opaque) &&
                            (!motion || gated_opaque ||
                                (ground_stem &&
                                    (binding.binding == 0 || binding.binding == 9 || binding.binding == 11)) ||
                                ((cluster || sway_leaf || radial_surface || rotor_surface || blade) &&
                                    binding.binding == 0)) &&
                            binding.group == 1 &&
                            (!depth || gated_depth || ground_stem_depth ||
                                (lash && (binding.binding == 0 || binding.binding == 2 || binding.binding == 3)) ||
                                debris || (blade && binding.binding == 0) || vehicle_mask || masked_character ||
                                rotor_depth || multi_input_mask ||
                                (rigid_scroll_depth &&
                                    (binding.binding == 0 || binding.binding == 4 || binding.binding == 5 ||
                                        binding.binding == 19)) ||
                                (sway_leaf && (binding.binding == 0 || binding.binding == 5 || binding.binding == 6)) ||
                                (coating_depth && (binding.binding == 2 || binding.binding == 13)) ||
                                (masked && !coating_depth && !rigid_scroll_depth && !sway_leaf &&
                                    (binding.binding == 1 || binding.binding == 2)) ||
                                (cloth && (binding.binding == 0 || binding.binding == 3 || binding.binding == 4)))) {
                            pass.bindings.push_back(binding);
                        }
                    }
                    if (decal) {
                        pass.bindings.push_back({0, 19, basis});
                        for (std::size_t i = 0; i < 3; ++i) {
                            pass.state.colors.push_back({formats[i]});
                            auto &blend = pass.state.colors.back().blend;
                            blend.blendEnable = VK_TRUE;
                            blend.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
                            blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
                            blend.colorBlendOp = VK_BLEND_OP_ADD;
                            blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
                            blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
                            blend.alphaBlendOp = VK_BLEND_OP_ADD;
                            constexpr std::array<VkColorComponentFlags, 3> color_masks{4, 7, 2};
                            constexpr std::array<VkColorComponentFlags, 3> detail_masks{7, 7, 6};
                            // 4de4262b 只改动法线与标量，另外两个目标的写掩码均为零。
                            if (normal_decal && i != 0) {
                                blend.blendEnable = VK_FALSE;
                                blend.colorWriteMask = 0;
                            } else {
                                blend.colorWriteMask = (color_decal ? color_masks : detail_masks)[i];
                            }
                            pass.colors.push_back({targets[i], "", VK_ATTACHMENT_LOAD_OP_LOAD, {}});
                        }
                    } else if (glass) {
                        if (sampled_depth) {
                            pass.bindings.push_back(
                                {0, 21, draft.prefix + std::string(bf_output_suffix("bf_surface_depth"))});
                        }
                        if (water_screen) {
                            std::erase_if(pass.bindings, [](const auto &binding) {
                                return !binding.group && binding.binding == 66;
                            });
                            pass.bindings.push_back(
                                {0, 22, draft.prefix + std::string(bf_output_suffix("bf_ocean_screen_distance"))});
                        }
                        if (!selector_alpha && !effect) {
                            bind_local_lights(pass.bindings, root);
                            pass.bindings.push_back({0, 6, root + "/sun"});
                            pass.bindings.push_back({0, 12, root + "/preintegrated-fg"});
                            pass.bindings.push_back({0, 13, root + "/preintegrated-fg/sampler"});
                            pass.bindings.push_back({0, 18, shadow_map});
                            pass.bindings.push_back({0, 19, root + "/comparison"});
                            pass.bindings.push_back({0, 20, view.shadow_buffer});
                            bind_cascades(pass.bindings, view, shadow_map);
                        }
                        pass.state.colors.push_back({VK_FORMAT_R16G16B16A16_SFLOAT});
                        auto &blend = pass.state.colors.front().blend;
                        blend.blendEnable = VK_TRUE;
                        blend.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
                        blend.dstColorBlendFactor = (meniscus || radiant_flow) ? VK_BLEND_FACTOR_ONE
                            : (effect || selector_alpha || pane_layer || premultiplied_layer)
                            ? VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA
                            : VK_BLEND_FACTOR_SRC1_COLOR;
                        blend.colorBlendOp = VK_BLEND_OP_ADD;
                        blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
                        blend.dstAlphaBlendFactor =
                            (meniscus || radiant_flow) ? VK_BLEND_FACTOR_ONE : VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
                        blend.alphaBlendOp = VK_BLEND_OP_ADD;
                        pass.colors.push_back({draft.prefix + "/hdr", "", VK_ATTACHMENT_LOAD_OP_LOAD, {}});
                    } else if (motion) {
                        pass.state.colors.push_back({VK_FORMAT_R16G16_SFLOAT});
                        pass.colors.push_back({velocity, "", VK_ATTACHMENT_LOAD_OP_LOAD, {}});
                    } else if (forward) {
                        pass.state.colors.push_back({VK_FORMAT_R16G16B16A16_SFLOAT});
                        pass.colors.push_back({draft.prefix + "/hdr", "", VK_ATTACHMENT_LOAD_OP_LOAD, {}});
                    } else if (!depth) {
                        for (std::size_t i = 0; i < (paint || face || patch || lash || anisotropic ? 6u : 5u); ++i) {
                            pass.state.colors.push_back({formats[i]});
                            pass.colors.push_back({targets[i], "", VK_ATTACHMENT_LOAD_OP_LOAD, {}});
                        }
                    }
                    pass.draws = d.instance ? std::vector<PassDraw>{mesh.draws.at(*d.instance)} : mesh.draws;
                    for (auto &draw : pass.draws) {
                        // 507a86b..875、5077c66..70。程序字节与逐项参考值合成，模板写入仍受各阶段掩码限制。
                        if (pass.state.stencil) {
                            draw.stencil_reference |= raster >> 24;
                        }
                        if (!motion && !glass) {
                            // 5f36579..5a7 逐项模板高三位与前景位互不覆盖。
                            draw.stencil_reference |= original.object_temporal_class << 5;
                            if (original.object_foreground) {
                                draw.stencil_reference |= 0x08u;
                            }
                        }
                        if (debris) {
                            const auto indices = view.particle_execution.root + "/instances";
                            draw.vertex_buffers = {{0, indices}};
                            draw.first_instance = 0;
                            draw.instances = view.particle_execution.capacity;
                            draw.visibility_key.reset();
                            draw.activity_key.reset();
                            draw.uploaded_instances = {indices, 4};
                        } else {
                            draw.vertex_buffers = {{0, base + "/indices"}};
                        }
                    }
                    if (forward) {
                        // 颜色先写主深度，再以同一个位置程序的等深运动读回。两次绘制均不写延迟附件。
                        forward_opaque.emplace_back(
                            base + (motion ? "/forward-motion/" : "/forward-opaque/") + std::to_string(d.ordinal),
                            std::move(pass));
                        continue;
                    }
                    if ((depth && box_depth && !(raster & 0x800)) ||
                        (stage == Stage::surface && view.capture_surface)) {
                        for (std::uint32_t face_index = 0; face_index < 6; ++face_index) {
                            auto capture = pass;
                            capture.extent = box_extent;
                            capture.depth = PassDepth{face_depths[face_index], VK_ATTACHMENT_LOAD_OP_LOAD, 0};
                            for (std::size_t target = 0; target < capture.colors.size(); ++target) {
                                capture.colors[target].image = face_targets[face_index][target];
                            }
                            for (auto &draw : capture.draws) {
                                draw.projection_index = face_index + 1;
                                if (original.object_foreground && !motion && !glass) {
                                    draw.stencil_reference = (draw.stencil_reference & ~0x08u) | (raster >> 24);
                                }
                                draw.visibility_key.reset();
                            }
                            for (auto &binding : capture.bindings) {
                                if (decal && binding.group == 0 && binding.binding == 19) {
                                    binding.resource = face_basis[face_index];
                                } else if (binding.group == 0 && binding.binding == 4) {
                                    binding.resource = view.face_buffers[face_index];
                                } else if (draw_view && binding.group == 0 && binding.binding == 0) {
                                    binding.resource = projected_draw(variant, DrawView::box, face_index);
                                }
                            }
                            auto &queue = decal ? face_decals[face_index] : face_draws[face_index];
                            queue.emplace_back(face_depths[face_index] +
                                    (depth ? "/prepass/"
                                            : decal ? "/decal/"
                                                    : "/surface/") +
                                    std::to_string(d.ordinal),
                                std::move(capture));
                        }
                    }
                    if (decal) {
                        decals.push_back({base + "/decal/" + std::to_string(d.ordinal), std::move(pass)});
                        continue;
                    }
                    const bool hair_edges = anisotropic &&
                        std::get<std::vector<std::uint32_t>>(params.at("transparent_edges")).front() != 0;
                    if ((lash || hair_edges) && stage == Stage::surface) {
                        // 同一分段先以遮罩写深度，再仅对剩余的近侧片元做预乘合成。
                        auto fringe = pass;
                        fringe.vertex = rigid_lash ? "rigidLashForwardVertex"
                            : full_card            ? "fullCardVertex"
                            : hair                 ? "bfCardVertex"
                                                   : "lashForwardVertex";
                        fringe.fragment = hair ? "hairForward" : "lashForward";
                        fringe.state.depth_write = false;
                        fringe.state.depth_compare = VK_COMPARE_OP_GREATER;
                        fringe.state.stencil.reset();
                        bind_punctual_lights(fringe.bindings, root);
                        fringe.bindings.push_back({0, 6, root + "/sun"});
                        fringe.bindings.push_back({0, 12, root + "/preintegrated-fg"});
                        fringe.bindings.push_back({0, 13, root + "/preintegrated-fg/sampler"});
                        fringe.bindings.push_back({0, 18, shadow_map});
                        fringe.bindings.push_back({0, 19, root + "/comparison"});
                        fringe.bindings.push_back({0, 20, view.shadow_buffer});
                        bind_cascades(fringe.bindings, view, shadow_map);
                        fringe.state.colors = {{VK_FORMAT_R16G16B16A16_SFLOAT}};
                        auto &blend = fringe.state.colors.front().blend;
                        blend.blendEnable = VK_TRUE;
                        blend.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
                        blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
                        blend.colorBlendOp = VK_BLEND_OP_ADD;
                        blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
                        blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
                        blend.alphaBlendOp = VK_BLEND_OP_ADD;
                        fringe.colors = {{draft.prefix + "/hdr", "", VK_ATTACHMENT_LOAD_OP_LOAD, {}}};
                        auto &entry = transparent.emplace_back(
                            base + "/transparent/" + std::to_string(d.ordinal), std::move(fringe));
                        entry.sort_key = d.ordinal;
                        entry.surface_modes = 3;
                    }
                    if (meniscus) {
                        auto mask = pass;
                        mask.vertex = "meniscusBlurVertex";
                        mask.fragment = "meniscusBlur";
                        mask.colors.front().image = blur_mask;
                        mask.state.colors = {{VK_FORMAT_R16G16_SFLOAT}};
                        std::erase_if(mask.bindings, [](const auto &binding) {
                            return binding.group == 0 && binding.binding != 0 && binding.binding != 4 &&
                                binding.binding != 16 && binding.binding != 17 && binding.binding != 66;
                        });
                        blur_masks.emplace_back(base + "/custom-blur/" + std::to_string(d.ordinal), std::move(mask));
                    }

                    if (water_screen || pool_pre || clear_glass || vehicle_glass) {
                        auto field = pass;
                        field.vertex = matrix_vehicle_glass                ? "matrixVehicleField"
                            : static_vehicle_glass                         ? "staticVehicleField"
                            : rigid_vehicle_glass                          ? "rigidVehicleField"
                            : compact_glass                                ? "compactGlassField"
                            : vehicle_glass                                ? "vehicleGlassField"
                            : program.execution.vertex == "skinClearGlass" ? "skinClearGlassField"
                            : clear_glass                                  ? pass.vertex
                            : water_screen                                 ? "waterDistortionVertex"
                                                                           : "poolDistortionVertex";
                        field.fragment = vehicle_glass ? "vehicleGlassDistortion"
                            : clear_glass              ? "clearGlassDistortion"
                            : water_screen             ? "waterScreenDistortion"
                                                       : "poolDistortion";
                        field.colors.front().image = distortion_target;
                        // 5644 的 K[8]=0x35。即使颜色通道为 TransparentDepth，偏移通道也只读场景深度。
                        field.state.depth_write = false;
                        constexpr StencilFace keep{
                            VK_STENCIL_OP_KEEP, VK_STENCIL_OP_KEEP, VK_STENCIL_OP_KEEP, VK_COMPARE_OP_GREATER_OR_EQUAL};
                        field.state.stencil = StencilState{keep, keep, 0x08, 0xfe};
                        if (clear_glass || vehicle_glass) {
                            field.state.colors.front().blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
                        }
                        if (pool_pre || clear_glass || vehicle_glass) {
                            std::erase_if(
                                field.bindings, [clear_glass, layer_clear, vehicle_glass](const auto &binding) {
                                if (binding.group == 1) {
                                    if (vehicle_glass) {
                                        return binding.binding != 0 && binding.binding != 2 && binding.binding != 3 &&
                                            binding.binding != 7 && binding.binding != 9;
                                    }
                                    if (layer_clear) {
                                        return binding.binding != 0 && binding.binding != 2 && binding.binding != 11 &&
                                            binding.binding != 13;
                                    }
                                    if (clear_glass) {
                                        return binding.binding != 0 && binding.binding != 2 && binding.binding != 5 &&
                                            binding.binding != 7;
                                    }
                                    return binding.binding != 2 && binding.binding != 3 && binding.binding != 5;
                                }
                                return binding.binding != 0 && binding.binding != 4 && binding.binding != 16 &&
                                    binding.binding != 17 && binding.binding != 66;
                            });
                        }
                        distortion.emplace_back(base + "/distortion/" + std::to_string(d.ordinal), std::move(field))
                            .surface_modes = 1;
                    }
                    if (pool_pre) {
                        // 628c290 先汇集整个集合的 Z，再向当前 HDR 写入颜色。使用相同实例和索引。
                        auto z = pass;
                        z.vertex = "staticDepth";
                        z.fragment.clear();
                        z.state.colors.clear();
                        z.colors.clear();
                        z.state.depth_write = true;
                        z.state.depth_bias_constant = -1000;
                        z.state.depth_bias_slope = -1;
                        constexpr StencilFace pre_stencil{VK_STENCIL_OP_KEEP,
                            VK_STENCIL_OP_REPLACE,
                            VK_STENCIL_OP_KEEP,
                            VK_COMPARE_OP_GREATER_OR_EQUAL};
                        z.state.stencil = StencilState{pre_stencil, pre_stencil, 0x08, 0xfe};
                        std::erase_if(z.bindings, [](const auto &binding) {
                            return binding.group != 0 ||
                                (binding.binding != 0 && binding.binding != 4 && binding.binding != 16 &&
                                    binding.binding != 17 && binding.binding != 66);
                        });
                        const auto ordinal = std::to_string(d.ordinal);
                        pre_depth.emplace_back(base + "/transparent-pre-z/" + ordinal, std::move(z)).surface_modes = 3;
                        pre_color.emplace_back(base + "/transparent-pre/" + ordinal, std::move(pass)).surface_modes = 3;
                        continue;
                    }
                    if (glass) {
                        if (draft.source->map_scene && !glass_depth) {
                            view.receiver_meshes.push_back(d.mesh);
                        }
                        auto &queue = glass_depth ? transparent_depth : transparent;
                        auto &entry = queue.emplace_back(
                            base + (glass_depth ? "/transparent-depth/" : "/transparent/") + std::to_string(d.ordinal),
                            std::move(pass));
                        entry.sort_key = d.ordinal;
                        entry.surface_modes = 3;
                        continue;
                    }
                    if (depth && !(raster & 0x400)) {
                        // 仅使用读取器按区段核验的 OpaqueShadows 入口。无模板、反向深度。
                        if (draft.source->map_scene && !registered_casters[d.mesh]) {
                            registered_casters[d.mesh] = true;
                            view.caster_bounds.push_back(original.placements->placement_bounds());
                        }
                        auto shadow = pass;
                        if (terrain_holes) {
                            shadow.vertex = "terrainDepth";
                            shadow.fragment.clear();
                            std::erase_if(shadow.bindings, [](const auto &binding) {
                                return binding.group == 1;
                            });
                        }
                        if (raster & 0x800u) {
                            if (radial_depth) {
                                shadow.fragment = "radialShadow";
                            } else if (shadow.fragment == "leafCoverage") {
                                shadow.fragment = "leafAngleShadow";
                            } else if (shadow.fragment == "alphaCoverage") {
                                shadow.fragment = "alphaShadow";
                            } else if (shadow.fragment == "maskCoverage") {
                                shadow.fragment = "shadowCoverage";
                            } else if (shadow.fragment == "scrollCoverage") {
                                shadow.fragment = "shadowScroll";
                            } else if (shadow.fragment == "dualScrollCoverage") {
                                shadow.fragment = "dualShadowScroll";
                            }
                        }
                        // 主相机视锥外仍可向场内投影。用同一光源矩阵选择投射实例。
                        for (auto &draw : shadow.draws) {
                            if (!debris) {
                                draw.projection_index = 0;
                            }
                            draw.visibility_key.reset();
                        }
                        shadow.extent = shadow_target.extent;
                        shadow.state.depth_format = shadow_target.format;
                        shadow.state.stencil_format = VK_FORMAT_UNDEFINED;
                        shadow.state.stencil.reset();
                        shadow.state.depth_bias_constant = shadow_target.bias;
                        shadow.state.depth_bias_slope = -4;
                        shadow.depth = PassDepth{
                            shadow_map, first_shadow ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD, 0};
                        first_shadow = false;
                        for (auto &binding : shadow.bindings) {
                            if (binding.group == 0 && binding.binding == 4) {
                                binding.resource = view.shadow_buffer;
                            } else if (draw_view && binding.group == 0 && binding.binding == 0) {
                                binding.resource = projected_draw(variant, DrawView::shadow);
                            }
                        }
                        if (!view.cascade_buffers.front().empty()) {
                            for (std::uint32_t i = 0; i < cascade_passes.size(); ++i) {
                                auto layer = shadow;
                                layer.depth->image = view.cascade_maps[i];
                                for (auto &binding : layer.bindings) {
                                    if (binding.group == 0 && binding.binding == 4) {
                                        binding.resource = view.cascade_buffers[i];
                                    } else if (draw_view && binding.group == 0 && binding.binding == 0) {
                                        binding.resource = projected_draw(variant, DrawView::cascade, i);
                                    }
                                }
                                cascade_passes[i].push_back(
                                    {view.cascade_maps[i] + "/" + std::to_string(d.ordinal), std::move(layer)});
                            }
                        }
                        if (!view.reflection_shadow_buffer.empty()) {
                            auto wide = shadow;
                            wide.depth->image = reflection_map;
                            for (auto &binding : wide.bindings) {
                                if (binding.group == 0 && binding.binding == 4) {
                                    binding.resource = view.reflection_shadow_buffer;
                                } else if (draw_view && binding.group == 0 && binding.binding == 0) {
                                    binding.resource = projected_draw(variant, DrawView::reflection_shadow);
                                }
                            }
                            reflection_shadows.push_back(
                                {base + "/reflection-shadow/" + std::to_string(d.ordinal), std::move(wide)});
                        }
                        plan.passes.push_back({base + "/shadow/" + std::to_string(d.ordinal), std::move(shadow)});
                    }
                    if (depth && (raster & 0x800)) {
                        continue;
                    }
                    if (capture_shell && stage == Stage::surface && program.description.key.algorithm == "bf.shell") {
                        // ThermalEffect 4092 具有独立的深度写入，不能改变普通视图的可见性。
                        if (first_thermal) {
                            plan.resources.emplace_back(thermal_target,
                                PassImage{{extent,
                                    VK_FORMAT_R8_UINT,
                                    VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                                        VK_IMAGE_USAGE_TRANSFER_DST_BIT}});
                            plan.resources.emplace_back(thermal_depth,
                                PassImage{{extent,
                                    draft.depth_format,
                                    VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                                    VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT}});
                            plan.passes.push_back({thermal_target + "/clear", PassImageClear{thermal_target}});
                        }
                        auto thermal = pass;
                        thermal.vertex = "shellThermal";
                        thermal.fragment = "shellHeat";
                        thermal.state.depth_write = true;
                        thermal.state.depth_compare = VK_COMPARE_OP_GREATER_OR_EQUAL;
                        thermal.state.stencil.reset();
                        thermal.depth = PassDepth{
                            thermal_depth, first_thermal ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD, 0};
                        thermal.state.colors = {{VK_FORMAT_R8_UINT}};
                        thermal.colors = {{thermal_target, "", VK_ATTACHMENT_LOAD_OP_LOAD, {}}};
                        plan.passes.push_back({base + "/thermal/" + std::to_string(d.ordinal), std::move(thermal)});
                        first_thermal = false;
                    }
                    if (stage == Stage::surface && draft.source->map_scene) {
                        view.receiver_meshes.push_back(d.mesh);
                    }
                    has_camera_depth |= depth;
                    plan.passes.push_back({base +
                            (depth ? "/depth/"
                                    : motion ? "/motion/"
                                             : "/surface/") +
                            std::to_string(d.ordinal),
                        std::move(pass)});
                }
                // 通过基本体检查的蒙皮表面直接写入深度。真实网格仍须具备自己选定的深度区段。
                if (depth) {
                    for (auto &layer : cascade_passes) {
                        for (auto &entry : layer) {
                            plan.passes.push_back(std::move(entry));
                        }
                    }
                    for (auto &reflection_pass : reflection_shadows) {
                        plan.passes.push_back(std::move(reflection_pass));
                    }
                }
                if ((depth && box_depth) || (stage == Stage::surface && view.capture_surface)) {
                    if (depth && face_draws.front().empty()) {
                        failure = {"bf_box_depth_missing", "No BF camera depth sections for static reflection capture"};
                        return false;
                    }
                    for (std::size_t i = 0; i < 6; ++i) {
                        if (depth) {
                            plan.passes.push_back({face_depths[i] + "/clear", PassImageClear{face_depths[i]}});
                        }
                        for (auto &draw : face_draws[i]) {
                            plan.passes.push_back(std::move(draw));
                        }
                        face_draws[i].clear();
                        if (!depth && !face_decals[i].empty()) {
                            copy_basis(face_targets[i][0], face_basis[i], face_depths[i] + "/linear", box_extent);
                            for (auto &draw : face_decals[i]) {
                                plan.passes.push_back(std::move(draw));
                            }
                        }
                    }
                    if (depth) {
                        pack_faces("bf_box_depth", face_depths, true, false);
                    } else {
                        pack_faces("bf_box_surface_depth", face_depths, true, false);
                        if (box_coverage) {
                            const auto id = root + "/box-coverage";
                            plan.resources.emplace_back(id,
                                PassImage{{{box_extent.width, box_extent.height * 6},
                                    VK_FORMAT_R32_SFLOAT,
                                    VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                                        VK_IMAGE_USAGE_SAMPLED_BIT}});
                            plan.passes.emplace_back(id,
                                PassCompute{box_capture,
                                    "boxCoverage",
                                    {32, 32, 6},
                                    {{0, 0, root + "/box-surface-depth"},
                                        {0, 1, id, true},
                                        {0, 10, view.coverage_buffer}}});
                        }
                        for (std::size_t i = 0; i < box_names.size(); ++i) {
                            if (requested(box_names[i])) {
                                std::array<std::string, 6> images;
                                for (std::size_t j = 0; j < 6; ++j) {
                                    images[j] = face_targets[j][i];
                                }
                                pack_faces(box_names[i], images, false, i >= 4);
                            }
                        }
                    }
                }
                if (depth && !has_camera_depth && !only_glass && !forward_only && !pending_emitters &&
                    !draft.source->material_primitive) {
                    failure = {"bf_camera_depth_missing", "BF view has no selected camera depth section"};
                    return false;
                }
                if (depth && first_shadow) {
                    // 所有深度区段都未声明 OpaqueShadows。反向深度零表示整张投影没有遮挡。
                    plan.passes.push_back({shadow_map + "/clear", PassImageClear{shadow_map}});
                    for (const auto &layer : view.cascade_maps) {
                        if (!layer.empty()) {
                            plan.passes.push_back({layer + "/clear", PassImageClear{layer}});
                        }
                    }
                    if (!view.reflection_shadow_buffer.empty()) {
                        plan.passes.push_back({reflection_map + "/clear", PassImageClear{reflection_map}});
                    }
                }
                if (!motion && !glass) {
                    capture_depth(depth ? "bf_prepass_depth" : "bf_surface_depth", draft.prefix + "/depth", extent);
                    if (!depth) {
                        capture_depth("bf_surface_stencil", draft.prefix + "/depth", extent);
                    }
                }
            }
            std::ranges::sort(view.receiver_meshes);
            const auto repeated = std::ranges::unique(view.receiver_meshes);
            view.receiver_meshes.erase(repeated.begin(), repeated.end());
            view.has_shadow_casters = !first_shadow;
            capture_depth("bf_shadow_depth", shadow_map, shadow_target.extent);
            if (!view.cascade_maps.front().empty()) {
                capture_depth("bf_shadow_near_depth", view.cascade_maps[0], shadow_target.extent);
                capture_depth("bf_shadow_middle_depth", view.cascade_maps[1], shadow_target.extent);
            }
            // 27309814 6120f80，贴花批次共同读取首个贴花写入之前的主轴编号。
            const auto &outputs = draft.frame.raw_outputs;
            if (!decals.empty() || !view.world_particles.volumes.empty() ||
                (outputs &&
                    (std::ranges::contains(outputs->resources, "bf_normal_basis") ||
                        std::ranges::contains(outputs->resources, "bf_linear_normal")))) {
                copy_basis(targets[0], basis, linear, extent);
                for (auto &decal : decals) {
                    plan.passes.push_back(std::move(decal));
                }
                const auto &particles = view.world_particles;
                const auto wrap = particles.root + "/volume-wrap";
                const auto clamp_u = particles.root + "/volume-clamp-u";
                bool sampler_ready = false;
                for (const auto &volume : particles.volumes) {
                    if (!volume.capacity) {
                        continue;
                    }
                    if (!sampler_ready) {
                        VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
                        sampler.minFilter = sampler.magFilter = VK_FILTER_LINEAR;
                        sampler.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
                        sampler.maxLod = VK_LOD_CLAMP_NONE;
                        plan.resources.emplace_back(wrap, sampler, true);
                        sampler.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
                        plan.resources.emplace_back(clamp_u, sampler, true);
                        sampler_ready = true;
                    }
                    const auto section = volume.instances + "/section";
                    buffer(section, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, volume.section);
                    static const auto program =
                        std::make_shared<const std::string>(bf_programs().files.at("world_volume.hlsl"));
                    PassGraphics pass;
                    pass.source = {"bf/world-volume", program};
                    pass.vertex = "volumeVertex";
                    pass.fragment = "volumeSurface";
                    pass.extent = extent;
                    pass.bindings = {{0, 0, section},
                        {0, 1, particles.root + "/properties"},
                        {0, 2, particles.root + "/data"},
                        {0, 3, volume.instances},
                        {0, 4, view.view_buffer},
                        {0, 5, draft.prefix + std::string(bf_output_suffix("bf_surface_depth"))},
                        {0, 6, basis},
                        {0, 7, linear},
                        {0, 8, volume.images[4]},
                        {0, 9, wrap}};
                    pass.depth = PassDepth{draft.prefix + "/depth", VK_ATTACHMENT_LOAD_OP_LOAD, 0};
                    pass.state.depth_format = pass.state.stencil_format = draft.depth_format;
                    pass.state.depth_test = true;
                    pass.state.cull = VK_CULL_MODE_BACK_BIT;
                    pass.state.depth_bias_constant = 200;
                    pass.state.depth_bias_slope = 0.1f;
                    constexpr StencilFace keep{
                        VK_STENCIL_OP_KEEP, VK_STENCIL_OP_KEEP, VK_STENCIL_OP_KEEP, VK_COMPARE_OP_EQUAL};
                    pass.state.stencil = StencilState{keep, keep, 0xe0, 0};
                    // 6238 PSO 134408，三个附件只写 B、RGB、G。
                    constexpr std::array<VkColorComponentFlags, 3> masks{4, 7, 2};
                    for (std::size_t i = 0; i < masks.size(); ++i) {
                        pass.state.colors.push_back({formats[i]});
                        auto &blend = pass.state.colors.back().blend;
                        blend.blendEnable = VK_TRUE;
                        blend.srcColorBlendFactor = blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
                        blend.dstColorBlendFactor = blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
                        blend.colorWriteMask = masks[i];
                        pass.colors.push_back({targets[i], "", VK_ATTACHMENT_LOAD_OP_LOAD, {}});
                    }
                    auto &draw = pass.draws.emplace_back();
                    std::memcpy(&draw.count, volume.section.data() + 12, 4);
                    draw.count *= 3;
                    draw.stencil_reference = 1;
                    draw.instances = volume.capacity;
                    draw.uploaded_instances = std::pair{volume.instances, 4u};
                    // 6238 PSO 126483。共用模拟结果、时钟、场景深度与 t36，发光阶段读独立的 cb1 和效果集合。
                    PassGraphics light;
                    light.source = pass.source;
                    light.vertex = "volumeLightVertex";
                    light.fragment = "volumeLight";
                    light.extent = extent;
                    light.bindings = {{0, 0, section},
                        {0, 1, particles.root + "/properties"},
                        {0, 2, particles.root + "/data"},
                        {0, 3, volume.instances},
                        {0, 4, view.view_buffer},
                        {0, 5, draft.prefix + std::string(bf_output_suffix("bf_surface_depth"))},
                        {0, 8, volume.images[4]},
                        {0, 9, wrap},
                        {0, 10, volume.images[0]},
                        {0, 11, volume.images[1]},
                        {0, 12, volume.images[2]},
                        {0, 13, volume.images[3]},
                        {0, 14, clamp_u}};
                    light.depth = pass.depth;
                    light.state.depth_format = light.state.stencil_format = draft.depth_format;
                    light.state.depth_test = true;
                    light.state.cull = pass.state.cull;
                    light.state.stencil = pass.state.stencil;
                    light.state.colors = {{VK_FORMAT_R16G16B16A16_SFLOAT}};
                    auto &add = light.state.colors.front().blend;
                    add.blendEnable = VK_TRUE;
                    add.srcColorBlendFactor = add.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
                    add.srcAlphaBlendFactor = add.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
                    light.colors = {{draft.prefix + "/hdr", "", VK_ATTACHMENT_LOAD_OP_LOAD, {}}};
                    light.draws.push_back(draw);
                    light.draws.front().stencil_reference = 0;
                    volume_lights.push_back({volume.instances + "/radiance", std::move(light)});
                    plan.passes.push_back({volume.instances + "/surface", std::move(pass)});
                }
            }
            PassGraphics inspect;
            static const auto shader = std::make_shared<const std::string>(bf_programs().files.at("inspect.hlsl"));
            inspect.source = {"bf/inspect", shader};
            inspect.vertex = "inspectVertex";
            inspect.fragment = "inspectPixel";
            inspect.extent = extent;
            inspect.state.colors = {{VK_FORMAT_R16G16B16A16_SFLOAT}};
            inspect.colors = {{draft.prefix + "/hdr", "", VK_ATTACHMENT_LOAD_OP_LOAD, {}}};
            inspect.bindings = {{0, 0, targets[0]},
                {0, 23, targets[5]},
                {0, 1, targets[1]},
                {0, 2, targets[3]},
                {0, 3, targets[2]},
                {0, 4, view.view_buffer}};
            inspect.draws.emplace_back();
            std::array<std::uint32_t, 112> light_constants{};
            if (!prepare_lighting(model, view, has_scattering_surface, light_constants, failure)) {
                return false;
            }
            if (box_lighting) {
                // 6071f66..6071fc0 禁用动态环境和分离光照。各面独立分块与反投影，保留静态天空输入。
                std::array<std::string, 6> lit;
                for (std::size_t i = 0; i < 6; ++i) {
                    if (!append_lighting(model, view, face_targets[i], *shader, light_constants, i, failure)) {
                        return false;
                    }
                    lit[i] = view.face_buffers[i] + "/tile-lighting";
                }
                pack_faces("bf_box_tile_lighting", lit, false, false);
                if (view.capture_post) {
                    const auto id = root + "/box-post";
                    plan.resources.emplace_back(id,
                        PassImage{{{box_extent.width, box_extent.height * 6},
                            VK_FORMAT_R32G32B32A32_SFLOAT,
                            VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                                VK_IMAGE_USAGE_SAMPLED_BIT}});
                    if (local_reflections) {
                        PassCompute post{sky.source, "bfBoxSkyPost", {32, 32, 6}, {}};
                        for (const auto &binding : sky.bindings) {
                            if (binding.binding != 0) {
                                post.bindings.push_back(binding);
                            }
                        }
                        post.bindings.push_back({0, 56, view.lookup_buffer});
                        post.bindings.push_back({0, 57, root + "/box-surface-depth"});
                        post.bindings.push_back({0, 58, root + "/box-coverage"});
                        post.bindings.push_back({0, 59, root + "/box-tile-lighting"});
                        post.bindings.push_back({0, 60, id, true});
                        plan.passes.emplace_back(id, std::move(post));
                    } else {
                        plan.passes.emplace_back(id,
                            PassCompute{box_capture,
                                "boxPost",
                                {32, 32, 6},
                                {{0, 0, root + "/box-coverage"},
                                    {0, 11, root + "/box-tile-lighting"},
                                    {0, 12, view.view_buffer},
                                    {0, 3, id, true}}});
                    }
                    if (box_cube) {
                        append_box_cube(plan, root, box_sh);
                        if (view.history_capacity) {
                            const auto atlas = root + "/box-atlas";
                            const auto sh = root + "/box-sh-atlas";
                            constexpr auto usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
                            const auto capacity = view.history_capacity;
                            plan.resources.emplace_back(atlas,
                                PassImage{{{2032u * std::min(capacity, 2u), 258u * ((capacity + 1) / 2)},
                                    VK_FORMAT_R32G32B32A32_SFLOAT,
                                    usage}},
                                false,
                                ResourceLifetime::view_history);
                            plan.resources.emplace_back(sh,
                                PassImage{{{9, 2 * capacity}, VK_FORMAT_R32_SFLOAT, usage}},
                                false,
                                ResourceLifetime::view_history);
                            plan.passes.push_back({atlas,
                                PassCompute{bf_panorama_source(),
                                    "bfStoreBox",
                                    {254, 33, 1},
                                    {{0, 56, view.lookup_buffer},
                                        {0, 61, root + "/box-cube"},
                                        {0, 62, root + "/box-sh"},
                                        {0, 63, atlas},
                                        {0, 64, sh}}}});
                        }
                    }
                }
            }
            if (!append_lighting(model, view, targets, *shader, light_constants, std::nullopt, failure)) {
                return false;
            }
            inspect.bindings.push_back({0, 16, root + "/tile-lighting"});
            plan.passes.push_back({root + "/inspect", std::move(inspect)});
            // 仅在反向 Z 仍为清除值时写入天空。只有深度、没有表面输出的区域不能透出背景。
            if (draft.frame.sky_atlas && draft.frame.sky_atlas->panorama) {
                sky.extent = extent;
                sky.state.colors = {{VK_FORMAT_R16G16B16A16_SFLOAT}};
                sky.colors = {{draft.prefix + "/hdr", "", VK_ATTACHMENT_LOAD_OP_LOAD, {}}};
                sky.state.depth_format = draft.depth_format;
                sky.state.stencil_format = draft.depth_format;
                sky.state.depth_test = true;
                sky.state.depth_write = false;
                sky.state.depth_compare = VK_COMPARE_OP_EQUAL;
                sky.depth = PassDepth{draft.prefix + "/depth"};
                sky.draws.emplace_back();
                plan.passes.push_back({root + "/panorama", std::move(sky)});
            }
            if (requested("bf_ocean_composed_hdr") && !compose_ocean) {
                failure = {"bf_ocean_unavailable",
                    "Ocean composition requires a complete static surface, active probes and a panorama in a scene view"};
                return false;
            }
            // 直接捕获实际用于合成的半精度快照，避免为读回重算折射或转换格式。
            const auto snapshot_ocean = [&](std::string_view label) {
                const auto target = draft.prefix + std::string(bf_output_suffix(label));
                VkImageUsageFlags usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
                if (requested(label)) {
                    usage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
                }
                plan.resources.emplace_back(target, PassImage{{extent, VK_FORMAT_R16G16B16A16_SFLOAT, usage}});
                plan.passes.emplace_back(target, PassImageCopy{draft.prefix + "/hdr", target});
            };
            if (compose_ocean || requested("bf_ocean_input_hdr")) {
                snapshot_ocean("bf_ocean_input_hdr");
            }
            // 611f1f7 申请视图深度，6080a40..68 把海面解析版本和后续视图版本分开。
            const bool capture_terms =
                requested("bf_ocean_composed_hdr") && std::ranges::any_of(ocean_terms, requested);
            const auto composition = capture_terms ? OceanComposition::terms
                : compose_ocean                    ? OceanComposition::scene
                                                   : OceanComposition::disabled;
            if (!append_ocean(model, uploads, view.view_buffer, view.ocean, needs_waterline, composition, failure)) {
                return false;
            }
            capture_depth("bf_ocean_depth",
                draft.prefix + std::string(bf_output_suffix("bf_ocean_shore_wave")) + "/depth",
                extent);
            if (compose_ocean || requested("bf_ocean_probe")) {
                if (!view.probes.enabled()) {
                    failure = {"bf_probe_unavailable", "BF ocean requires a prepared probe set and active panorama"};
                    return false;
                }
                const auto key = draft.prefix + std::string(bf_output_suffix("bf_ocean_probe"));
                const auto output_key = [&](std::string_view name) {
                    return draft.prefix + std::string(bf_output_suffix(name));
                };
                plan.resources.emplace_back(key,
                    PassImage{{extent,
                        VK_FORMAT_R32G32B32A32_SFLOAT,
                        VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT}});
                const bool dense = view.probes.dense, grid = view.probes.active.has_value();
                static const PassSource source{"bf/probes", response_source("probes.hlsl")};
                PassCompute probe{source,
                    dense && grid ? "bfOceanProbeIrradiance"
                        : dense   ? "bfOceanDenseIrradiance"
                                  : "bfOceanGridIrradiance",
                    {(extent.width + 7) / 8, (extent.height + 7) / 8, 1},
                    {{0, 4, view.view_buffer},
                        {0, 5, output_key("bf_ocean_shore_wave") + "/depth"},
                        {0, 6, view.sun_buffer},
                        {0, 7, output_key("bf_ocean_surface_words")},
                        {0, 8, root + "/default-probe"},
                        {0, 10, key, true},
                        {0, 17, output_key("bf_ocean_tiles")}}};
                if (grid) {
                    probe.bindings.push_back({0, 15, root + "/probe-offset"});
                }
                bind_probe_sources(probe, root, dense, grid);
                plan.passes.emplace_back(key, std::move(probe));
                if (compose_ocean) {
                    append_ocean_composition(model, view, key, capture_terms);
                    if (requested("bf_ocean_composed_hdr")) {
                        snapshot_ocean("bf_ocean_composed_hdr");
                    }
                }
            }
            // 前向不透明在延迟合成后写场景 HDR，后续透明绘制继续测试更新过的主深度。
            plan.passes.append_range(std::move(forward_opaque) | std::views::as_rvalue);
            // 27309814 608119a 与 608127f，写深度的透明技术先于普通透明。
            for (auto &pass : transparent_depth) {
                plan.passes.push_back(std::move(pass));
            }
            plan.passes.append_range(std::move(volume_lights) | std::views::as_rvalue);
            for (auto &pass : transparent) {
                plan.passes.push_back(std::move(pass));
            }
            if (!distortion.empty()) {
                // 27309814 610ef75..610f02c 与 608248e..6082501，使用 818db95 中的构造默认值。
                constexpr float scale = 0.15f;
                const float horizontal = scale * float(extent.height) / float(extent.width);
                view.values[52] = {horizontal, scale, 0.5f / horizontal, 0.5f / scale};
                view.has_distortion = true;
                plan.resources.emplace_back(distortion_target,
                    PassImage{{extent,
                        VK_FORMAT_R16G16B16A16_SFLOAT,
                        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                            VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT}});
                plan.passes.emplace_back(
                    distortion_target + "/clear", PassImageClear{distortion_target, {0.5f, 0.5f, 0, 0}});
                plan.passes.append_range(std::move(distortion) | std::views::as_rvalue);
            }
            plan.passes.append_range(std::move(pre_depth) | std::views::as_rvalue);
            plan.passes.append_range(std::move(pre_color) | std::views::as_rvalue);
            if (!blur_masks.empty()) {
                view.has_custom_blur = true;
                constexpr auto usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
                plan.resources.emplace_back(blur_mask,
                    PassImage{{extent,
                        VK_FORMAT_R16G16_SFLOAT,
                        usage | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT}});
                plan.passes.emplace_back(blur_mask + "/clear", PassImageClear{blur_mask});
                plan.passes.append_range(std::move(blur_masks) | std::views::as_rvalue);
                static const PassSource blur{
                    "bf/custom-blur", std::make_shared<const std::string>(bf_programs().files.at("custom_blur.hlsl"))};
                auto input_color = draft.prefix + "/hdr";
                for (const bool vertical : {false, true}) {
                    const auto target = root + (vertical ? "/custom-blur" : "/custom-blur-x");
                    plan.resources.emplace_back(
                        target, PassImage{{extent, VK_FORMAT_R16G16B16A16_SFLOAT, usage | VK_IMAGE_USAGE_STORAGE_BIT}});
                    plan.passes.emplace_back(target,
                        PassCompute{blur,
                            vertical ? "blurY" : "blurX",
                            {(extent.width + 7) / 8, (extent.height + 7) / 8, 1},
                            {{0, 0, draft.prefix + "/depth"},
                                {0, 1, blur_mask},
                                {0, 2, input_color},
                                {0, 3, target, true},
                                {0, 4, view.view_buffer}}});
                    input_color = target;
                }
            }
            capture_depth("bf_transparent_depth", draft.prefix + "/depth", extent);
            return true;
        }

        /** @brief 生成单预设的两级调色图集。保留未调色 HDR 供场景诊断读回。 */
        bool append_grading(ModelDraws &model, PassGraphics &output, diagnostics::Failure &failure) {
            const auto &packet = *model.draft.source->color_correction;
            constexpr std::size_t input_size = 33 * 33 * 33 * 4;
            if (packet.provider_id != "native" || packet.format != "bf.color_correction" || packet.version != 1 ||
                packet.bytes.size() != 96 + input_size) {
                failure = {"bf_grade_invalid", "Unexpected BF color correction volume or parameter layout"};
                return false;
            }
            const auto bytes = std::as_bytes(std::span(packet.bytes));
            std::array<Row, 4> controls;
            std::memcpy(controls.data(), bytes.data(), 64);
            for (const auto &control : controls) {
                if (!std::ranges::all_of(control, [](float x) {
                    return std::isfinite(x);
                })) {
                    failure = {"bf_grade_invalid", "Nonfinite BF color correction parameters"};
                    return false;
                }
            }
            const auto root = model.draft.prefix + "/bf/grade";
            auto &plan = model.plan;
            const auto params = root + "/parameters", source = root + "/original", cube = root + "/interpolated",
                       lut = root + "/lut";
            plan.resources.emplace_back(params,
                PassBuffer{64, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, {bytes.begin(), bytes.begin() + 64}, false},
                true);
            plan.resources.emplace_back(source,
                PassBuffer{input_size, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, {bytes.begin() + 96, bytes.end()}, false},
                true);
            plan.resources.emplace_back(cube, PassBuffer{input_size, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, {}, false});
            plan.resources.emplace_back(
                lut, PassBuffer{32 * 32 * 32 * 4, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, {}, false});
            static const PassSource compute{"bf/grading",
                std::make_shared<const std::string>(
                    "#define BF_GENERATE_GRADE 1\n" + std::string(bf_programs().files.at("grading.hlsl")))};
            plan.passes.push_back({root + "/interpolate",
                PassCompute{
                    compute, "bfInterpolateCube", {1, 11, 33}, {{0, 5, source}, {0, 6, cube, true}, {0, 7, params}}}});
            plan.passes.push_back({root + "/generate",
                PassCompute{compute, "bfGenerateForPost", {1, 16, 32}, {{0, 5, cube}, {0, 6, lut, true}}}});
            const auto display_map = root + "/display";
            plan.resources.emplace_back(display_map,
                PassImage{{{32, 1024},
                    VK_FORMAT_B10G11R11_UFLOAT_PACK32,
                    VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT}});
            plan.passes.push_back({root + "/display-map",
                PassCompute{compute, "bfGenerateDisplayMap", {1, 16, 32}, {{0, 8, display_map, true}}}});
            output.bindings.push_back({0, 5, lut});
            output.bindings.push_back({0, 8, display_map});
            return true;
        }

        /** @brief 以静态预设和本帧实际尺寸计算各层的 RGB 系数。尾部无贡献的层保持零。 */
        bool bloom_coefficients(const asset::ProviderPayload &packet,
            VkExtent2D extent,
            Row &tint,
            std::array<Row, 15> &weights,
            diagnostics::Failure &failure) {
            if (packet.provider_id != "native" || packet.format != "bf.gaussian_bloom" || packet.version != 1 ||
                packet.bytes.empty() || packet.bytes.front() > 1 ||
                packet.bytes.size() != (packet.bytes.front() ? 93u : 17u)) {
                failure = {"bf_bloom_invalid", "Unexpected BF Gaussian bloom parameters"};
                return false;
            }
            std::array<float, 23> fields{};
            std::memcpy(fields.data(), packet.bytes.data() + 1, packet.bytes.size() - 1);
            if (!std::ranges::all_of(fields, [](float x) {
                return std::isfinite(x);
            })) {
                failure = {"bf_bloom_invalid", "Nonfinite BF Gaussian bloom parameters"};
                return false;
            }
            tint = {fields[0], fields[1], fields[2], 0};
            const int count = std::min(
                {15, std::bit_width(std::max(extent.width, extent.height) >> 1), std::bit_width(extent.height) - 2});
            if (count <= 0) {
                return true;
            }
            const auto bound = [count](int index) {
                const float n = static_cast<float>(count);
                return std::pow(2.f, static_cast<float>(index) * (1.f / n) * n - n);
            };
            float sum = 0;
            for (int i = 0; i < count; ++i) {
                const float lo = bound(i), span = bound(i + 1) - lo;
                float mass = 0;
                for (int j = 0; j < 10; ++j) {
                    const float x = lo + static_cast<float>(j) * span * 0.1f;
                    if (packet.bytes.front() == 0) {
                        // 6117130，按标量衰减曲线对每层区间取十点。
                        const float base = 2 * std::max(1.f - fields[3], 0.01f);
                        mass += std::pow(base, x * 20.f) * (1 - x) * ((1 - x) * 0.1f);
                    } else {
                        // 6117610..61176f3。原程序将小数部分乘前一点，余量乘后一点。
                        const float t = 4.f * std::sqrt(std::log(32.f * x + 1.f) * 0.2859996557235718f);
                        const int k = std::min(4, static_cast<int>(t));
                        const auto point = [&](int channel) {
                            const auto at = 3 + 4 * k + channel;
                            if (k == 4) {
                                return fields[at];
                            }
                            const float f = t - static_cast<float>(k);
                            return fields[at] * f + (fields[at + 4] - fields[at + 4] * f);
                        };
                        const float w = point(3) * 0.1f;
                        mass += w;
                        for (int c = 0; c < 3; ++c) {
                            weights[i][c] += point(c) * w;
                        }
                    }
                }
                if (packet.bytes.front() == 0) {
                    weights[i] = {mass, mass, mass, 0};
                }
                sum += mass;
            }
            for (auto &row : weights) {
                for (auto &v : row) {
                    if (sum > 0) {
                        v *= 1.f / sum;
                    }
                    if (!std::isfinite(v) || !std::isfinite(sum)) {
                        failure = {"bf_bloom_invalid", "BF Gaussian bloom weights exceed the finite range"};
                        return false;
                    }
                }
            }
            return true;
        }

        /// @brief 从粗到细合成独立辉光，主颜色金字塔仍可供折射解析。
        void append_bloom(PassPlan &plan,
            const std::string &prefix,
            const std::string &pyramid,
            const std::string &sampler,
            const PassSource &shader,
            VkExtent2D extent,
            const Row &tint,
            const std::array<Row, 15> &weights) {
            const auto root = prefix + std::string(bf_output_suffix("bf_bloom"));
            const auto parameters = [&](const std::string &id, const Row &row) {
                const auto bytes = std::as_bytes(std::span(row));
                plan.resources.emplace_back(id,
                    PassBuffer{bytes.size(), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, {bytes.begin(), bytes.end()}, false},
                    true);
            };
            parameters(root + "/tint", tint);
            constexpr auto format = VK_FORMAT_R16G16B16A16_SFLOAT;
            constexpr auto usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
            auto previous = root + "/zero";
            plan.resources.emplace_back(previous, PassImage{{{1, 1}, format, usage | VK_IMAGE_USAGE_TRANSFER_DST_BIT}});
            plan.passes.emplace_back(previous + "/clear", PassImageClear{previous});
            // 两个算法都把第 K 项起的尾部清零，先用零纹理代替连续的全零合成。
            int level = static_cast<int>(weights.size());
            while (level > 1 && weights[level - 1] == Row{}) {
                --level;
            }
            for (; level > 0; --level) {
                auto target = level == 1 ? root : std::format("{}/{}", root, level);
                const VkExtent2D size{std::max(1u, extent.width >> level), std::max(1u, extent.height >> level)};
                auto row = weights[level - 1];
                row[3] = static_cast<float>(level);
                parameters(target + "/weight", row);
                plan.resources.emplace_back(
                    target, PassImage{{size, format, usage | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT}});
                PassGraphics pass;
                pass.source = shader;
                pass.vertex = "gaussianVertex";
                pass.fragment = "blendBloom";
                pass.extent = size;
                pass.state.cull = VK_CULL_MODE_NONE;
                pass.state.colors = {{format}};
                pass.colors = {{target, "", VK_ATTACHMENT_LOAD_OP_CLEAR, {}}};
                pass.bindings = {{0, 0, pyramid}, {0, 1, sampler}, {0, 5, previous}, {0, 6, target + "/weight"}};
                pass.draws.emplace_back();
                plan.passes.emplace_back(target, std::move(pass));
                previous = std::move(target);
            }
        }

        /// @brief 构建共用高斯链，分别生成辉光和扭曲解析结果。
        bool append_gaussian(ModelDraws &model, const View &view, std::string &hdr, diagnostics::Failure &failure) {
            const auto &prefix = model.draft.prefix;
            auto &plan = model.plan;
            const auto &frame = model.draft.frame;
            const auto extent = frame.extent;
            const auto &view_buffer = view.view_buffer;
            const bool read_levels =
                frame.raw_outputs && std::ranges::contains(frame.raw_outputs->resources, "bf_gaussian_mips");
            static const PassSource shader{"bf/gaussian-pyramid",
                std::make_shared<const std::string>(bf_programs().files.at("gaussian_pyramid.hlsl"))};
            const auto result = prefix + std::string(bf_output_suffix("bf_gaussian_resolve"));
            const auto pyramid = result + "/levels";
            const auto sampler = result + "/sampler";
            VkSamplerCreateInfo filter{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
            filter.minFilter = filter.magFilter = VK_FILTER_LINEAR;
            filter.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
            filter.addressModeU = filter.addressModeV = filter.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
            filter.maxLod = 15;
            plan.resources.emplace_back(sampler, filter, true);
            constexpr auto format = VK_FORMAT_R16G16B16A16_SFLOAT;
            constexpr auto usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
            const unsigned levels = std::bit_width(std::max(extent.width, extent.height));
            plan.resources.emplace_back(pyramid,
                PassImage{{extent,
                    format,
                    VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                    VK_IMAGE_ASPECT_COLOR_BIT,
                    VK_SAMPLE_COUNT_1_BIT,
                    levels}});
            auto input = hdr;
            if (view.temporal.divisor) {
                // 锐化和景深均按原 R11G11B10 量化。高斯链各级共用 RGBA16F，复制前只展开基级。
                input = pyramid + "/expanded";
                plan.resources.emplace_back(input, PassImage{{extent, format, usage | VK_IMAGE_USAGE_STORAGE_BIT}});
                plan.passes.emplace_back(input,
                    PassCompute{shader,
                        "expandGaussianBase",
                        {(extent.width + 7) / 8, (extent.height + 7) / 8, 1},
                        {{0, 0, hdr}, {0, 2, input, true}}});
            }
            plan.passes.emplace_back(pyramid + "/0", PassImageCopy{input, pyramid});
            for (unsigned level = 1; level < levels; ++level) {
                const VkExtent2D size{std::max(1u, extent.width >> level), std::max(1u, extent.height >> level)};
                auto next = std::format("{}/{}", pyramid, level);
                plan.resources.emplace_back(next, PassImage{{size, format, usage | VK_IMAGE_USAGE_STORAGE_BIT}});
                plan.passes.emplace_back(next,
                    PassCompute{shader,
                        "buildGaussianLevel",
                        {(size.width + 7) / 8, (size.height + 31) / 32, 1},
                        {{0, 0, input}, {0, 1, sampler}, {0, 2, next, true}}});
                plan.passes.emplace_back(next + "/copy", PassImageCopy{next, pyramid, level});
                input = std::move(next);
            }
            if (read_levels) {
                capture_mips(
                    plan, pyramid, prefix + std::string(bf_output_suffix("bf_gaussian_mips")), extent, levels, format);
            }
            if (const auto &packet = model.draft.source->bloom) {
                Row tint{};
                std::array<Row, 15> weights{};
                if (!bloom_coefficients(*packet, extent, tint, weights, failure)) {
                    return false;
                }
                append_bloom(plan, prefix, pyramid, sampler, shader, extent, tint, weights);
            }
            if (!view.has_distortion) {
                return true;
            }
            plan.resources.emplace_back(
                result, PassImage{{extent, format, usage | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT}});
            PassGraphics pass;
            pass.source = shader;
            pass.vertex = "gaussianVertex";
            pass.fragment = "resolveGaussian";
            pass.extent = extent;
            pass.state.cull = VK_CULL_MODE_NONE;
            pass.state.colors = {{format}};
            pass.colors = {{result, "", VK_ATTACHMENT_LOAD_OP_CLEAR, {}}};
            pass.bindings = {{0, 0, pyramid}, {0, 1, sampler}, {0, 3, prefix + "/bf/distortion"}, {0, 4, view_buffer}};
            pass.draws.emplace_back();
            plan.passes.emplace_back(result, std::move(pass));
            hdr = result;
            return true;
        }

        /// @brief BF 后处理全屏绘制。各输出只在本次计划中创建，供后续阶段采样和显式捕获。
        struct PostDraws {
            PassPlan &plan;
            const std::string &root;
            const PassSource &shader;
            const char *vertex;
            std::string parameters;

            void operator()(const std::string &entry,
                VkExtent2D size,
                std::vector<PassBinding> bindings,
                std::initializer_list<std::pair<std::string, VkFormat>> outputs) const {
                constexpr auto usage =
                    VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
                PassGraphics pass;
                pass.source = shader;
                pass.vertex = vertex;
                pass.fragment = entry;
                pass.extent = size;
                pass.state.cull = VK_CULL_MODE_NONE;
                pass.bindings = std::move(bindings);
                if (!parameters.empty()) {
                    pass.bindings.push_back({0, 0, parameters});
                }
                for (const auto &[name, format] : outputs) {
                    plan.resources.emplace_back(name, PassImage{{size, format, usage}});
                    pass.state.colors.push_back({format});
                    pass.colors.push_back({name, "", VK_ATTACHMENT_LOAD_OP_CLEAR, {}});
                }
                pass.draws.emplace_back();
                plan.passes.emplace_back(root + "/" + entry, std::move(pass));
            }
        };

        /// @brief 3037 的圆形景深排列。远近景在半分辨率分开卷积，近景另用四分之一分辨率的扩张范围。
        void append_circular_dof(
            ModelDraws &model, const std::string &sampler, const std::string &coc, std::string &hdr) {
            auto &plan = model.plan;
            const auto root = model.draft.prefix + "/bf/dof";
            const auto full = model.draft.frame.extent;
            const VkExtent2D half{(full.width + 1) / 2, (full.height + 1) / 2};
            const VkExtent2D quarter{(half.width + 1) / 2, (half.height + 1) / 2};
            constexpr auto packed = VK_FORMAT_B10G11R11_UFLOAT_PACK32;
            constexpr auto rgba = VK_FORMAT_R16G16B16A16_SFLOAT;
            constexpr auto mask = VK_FORMAT_R8_UNORM;
            const auto point = root + "/point";
            VkSamplerCreateInfo filter{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
            filter.addressModeU = filter.addressModeV = filter.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
            plan.resources.emplace_back(point, filter, true);

            // 四个卷积程序的常量相同且偶对称。复指数按六位小数量化后逐项匹配原 33 点核。
            std::array<Row, 17> taps{};
            for (size_t i = 0; i < taps.size(); ++i) {
                const auto square = static_cast<double>(i * i);
                const double amplitude = 0.03215925085859054 * std::exp(-0.0034629827978114986 * square);
                const double phase = 0.006346990021620693 * square;
                taps[i][0] = static_cast<float>(std::round(amplitude * std::cos(phase) * 1e6) / 1e6);
                taps[i][1] = static_cast<float>(std::round(amplitude * std::sin(phase) * 1e6) / 1e6);
            }
            const auto kernel = root + "/kernel";
            const auto bytes = std::as_bytes(std::span(taps));
            plan.resources.emplace_back(kernel,
                PassBuffer{bytes.size(), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, {bytes.begin(), bytes.end()}, false},
                true);
            static const PassSource shader{
                "bf/circular-dof", std::make_shared<const std::string>(bf_programs().files.at("circular_dof.hlsl"))};
            const PostDraws draw{plan, root, shader, "circularVertex", {}};
            const auto back = root + "/back";
            const auto front = root + "/front";
            const auto back_radius = root + "/back-radius";
            const auto front_radius = root + "/front-radius";
            const auto spread = root + "/spread";
            const auto radius = root + "/radius";
            const auto peak = root + "/maximum";
            const auto far_real = root + "/far-real";
            const auto far_imag = root + "/far-imag";
            const auto near_real = root + "/near-real";
            const auto near_imag = root + "/near-imag";
            const auto coverage = root + "/coverage";
            const auto far_color = root + "/far";
            const auto near_color = root + "/near";
            const auto near_mask = root + "/mask";
            draw("splitLayers",
                half,
                {{0, 1, hdr}, {0, 8, coc}, {0, 10, point}},
                {{back, rgba}, {front, rgba}, {back_radius, mask}, {front_radius, mask}});
            draw("spreadHorizontal", half, {{0, 0, sampler}, {0, 3, back_radius}}, {{spread, packed}});
            draw("spreadVertical", half, {{0, 0, sampler}, {0, 3, spread}}, {{radius, mask}});
            draw("nearMaximum", quarter, {{0, 3, front_radius}, {0, 10, point}}, {{peak, mask}});
            draw("farVertical",
                half,
                {{0, 0, sampler}, {0, 1, back}, {0, 3, radius}, {0, 9, kernel}},
                {{far_real, rgba}, {far_imag, rgba}});
            draw("farHorizontal",
                half,
                {{0, 0, sampler}, {0, 1, far_real}, {0, 2, far_imag}, {0, 3, radius}, {0, 9, kernel}},
                {{far_color, rgba}});
            draw("nearVertical",
                half,
                {{0, 0, sampler}, {0, 1, front}, {0, 3, peak}, {0, 4, front_radius}, {0, 9, kernel}},
                {{near_real, rgba}, {near_imag, rgba}, {coverage, packed}});
            draw("nearHorizontal",
                half,
                {{0, 0, sampler}, {0, 1, near_real}, {0, 2, near_imag}, {0, 3, peak}, {0, 5, coverage}, {0, 9, kernel}},
                {{near_color, rgba}, {near_mask, mask}});
            draw("composite",
                full,
                {{0, 0, sampler}, {0, 1, hdr}, {0, 4, near_mask}, {0, 6, far_color}, {0, 7, near_color}, {0, 8, coc}},
                {{root + "/hdr", packed}});
            hdr = root + "/hdr";
        }

        /// @brief 先按模板重算运动，再沿两轴归约速度并按深度合成。去抖深度只用于采样。
        void append_motion_blur(
            ModelDraws &model, const TemporalView &temporal, const std::string &sampler, std::string &hdr) {
            auto &plan = model.plan;
            const auto &prefix = model.draft.prefix;
            const auto root = prefix + "/bf/motion";
            const auto full = temporal.extent;
            const VkExtent2D rows{(full.width + 9) / 10, full.height};
            const VkExtent2D grid{rows.width, (full.height + 9) / 10};
            constexpr auto rg = VK_FORMAT_R16G16_SFLOAT;
            constexpr auto rgba = VK_FORMAT_R16G16B16A16_SFLOAT;
            static const PassSource shader{
                "bf/motion-blur", std::make_shared<const std::string>(bf_programs().files.at("motion_blur.hlsl"))};
            const PostDraws draw{plan, root, shader, "motionVertex", temporal.motion_parameters};
            const auto velocity = root + "/velocity";
            const auto depth = root + "/depth";
            const auto horizontal = root + "/rows";
            const auto vertical = root + "/tiles";
            const auto expanded = root + "/expanded";
            const auto pixels = root + "/pixels";
            const auto output = root + "/hdr";
            draw("prepareVelocity",
                full,
                {{0, 1, prefix + "/bf/velocity"}, {0, 3, prefix + "/depth", false, true}},
                {{velocity, rg}});
            draw("removeJitter",
                full,
                {{0, 2, prefix + "/depth"}, {0, 3, prefix + "/depth", false, true}},
                {{root + "/coverage", VK_FORMAT_R8_UNORM}, {depth, VK_FORMAT_R32_SFLOAT}});
            draw("horizontal", rows, {{0, 1, velocity}}, {{horizontal, rgba}});
            draw("vertical", grid, {{0, 4, horizontal}}, {{vertical, rgba}});
            draw("expandTiles", grid, {{0, 4, vertical}}, {{expanded, rgba}});
            draw("speedDepth", full, {{0, 1, velocity}, {0, 2, depth}}, {{pixels, rg}});
            draw("resolveMotion",
                full,
                {{0, 1, velocity}, {0, 2, depth}, {0, 4, expanded}, {0, 5, hdr}, {0, 6, pixels}, {0, 7, sampler}},
                {{output, VK_FORMAT_B10G11R11_UFLOAT_PACK32}});
            hdr = output;
        }

        /// @brief 先解析到独立附件，再复制到视图历史，避免跨帧槽改写仍在使用的描述符。
        void append_temporal(ModelDraws &model, View &view, std::string &hdr) {
            auto &draft = model.draft;
            auto &plan = model.plan;
            const auto &prefix = draft.prefix;
            const auto root = prefix + "/bf/temporal";
            const auto extent = draft.frame.extent;
            auto &temporal = view.temporal;
            temporal.resolve = root + "/parameters";
            temporal.sharpen = root + "/sharpen";
            temporal.divisor = draft.frame.bf_temporal_motion_divisor;
            temporal.extent = extent;
            const auto input = [&](const std::string &name, VkDeviceSize size) {
                plan.resources.emplace_back(name, PassBuffer{size, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT});
                draft.result.execution.frame_inputs.push_back(name);
            };
            input(temporal.resolve, 10 * sizeof(Row));
            input(temporal.sharpen, 2 * sizeof(Row));
            const auto sampler = root + "/filter";
            VkSamplerCreateInfo filter{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
            filter.minFilter = filter.magFilter = VK_FILTER_LINEAR;
            filter.addressModeU = filter.addressModeV = filter.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
            plan.resources.emplace_back(sampler, filter, true);
            const auto speed = root + "/speed";
            const auto category = root + "/class";
            const auto color = root + "/color";
            const auto result = root + "/resolved";
            const auto output = root + "/hdr";
            constexpr auto usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
            const auto pair = [&](const std::string &name, VkFormat format) {
                plan.resources.emplace_back(name, PassImage{{extent, format, usage | VK_IMAGE_USAGE_SAMPLED_BIT}});
                plan.resources.emplace_back(name + "/previous",
                    PassImage{{extent, format, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT}},
                    false,
                    ResourceLifetime::view_history);
            };
            pair(speed, VK_FORMAT_R16_SFLOAT);
            pair(category, VK_FORMAT_R8_UINT);
            pair(color, VK_FORMAT_R16G16B16A16_UNORM);
            plan.resources.emplace_back(
                result, PassImage{{extent, VK_FORMAT_R16G16B16A16_UNORM, usage | VK_IMAGE_USAGE_SAMPLED_BIT}});
            constexpr auto format = VK_FORMAT_B10G11R11_UFLOAT_PACK32;
            plan.resources.emplace_back(output,
                PassImage{{extent,
                    format,
                    VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                        VK_IMAGE_USAGE_TRANSFER_SRC_BIT}});
            static const PassSource shader{
                "bf/temporal", std::make_shared<const std::string>(bf_programs().files.at("temporal.hlsl"))};
            static const PassSource with_coc{
                "bf/temporal-coc", std::make_shared<const std::string>("#define BF_TEMPORAL_COC 1\n" + *shader.text)};
            const auto coc = root + "/coc";
            const auto filtered = root + "/filtered-coc";
            const auto &focus = draft.frame.bf_circular_dof;
            if (focus) {
                temporal.coc_parameters = root + "/coc-parameters";
                temporal.focus = *focus;
                input(temporal.coc_parameters, 4 * sizeof(Row));
                plan.resources.emplace_back(
                    coc, PassImage{{extent, VK_FORMAT_R16_SFLOAT, usage | VK_IMAGE_USAGE_SAMPLED_BIT}});
                pair(filtered, VK_FORMAT_R16_SFLOAT);
                plan.passes.emplace_back(coc,
                    PassCompute{shader,
                        "temporalCoc",
                        {(extent.width + 7) / 8, (extent.height + 7) / 8, 1},
                        {{0, 1, prefix + "/depth"}, {0, 18, temporal.coc_parameters}, {0, 19, coc, true}}});
            }
            PassCompute resolve{focus ? with_coc : shader,
                "temporalResolve",
                {(extent.width + 7) / 8, (extent.height + 7) / 8, 1},
                {{0, 0, temporal.resolve},
                    {0, 1, prefix + "/depth"},
                    {0, 2, prefix + "/bf/velocity"},
                    {0, 3, speed + "/previous"},
                    {0, 4, category + "/previous"},
                    {0, 5, prefix + "/depth", false, true},
                    {0, 6, hdr},
                    {0, 7, color + "/previous"},
                    {0, 8, sampler},
                    {0, 9, speed, true},
                    {0, 10, category, true},
                    {0, 11, result, true},
                    {0, 12, color, true}}};
            if (focus) {
                resolve.bindings.push_back({0, 13, coc});
                resolve.bindings.push_back({0, 14, filtered + "/previous"});
                resolve.bindings.push_back({0, 15, filtered, true});
            }
            plan.passes.emplace_back(root + "/resolve", std::move(resolve));
            if (focus) {
                plan.passes.emplace_back(filtered + "/store", PassImageCopy{filtered, filtered + "/previous"});
            }
            for (const auto &name : {speed, category, color}) {
                plan.passes.emplace_back(name + "/store", PassImageCopy{name, name + "/previous"});
            }
            PassGraphics pass;
            pass.source = shader;
            pass.vertex = "temporalVertex";
            pass.fragment = "temporalSharpen";
            pass.extent = extent;
            pass.state.cull = VK_CULL_MODE_NONE;
            pass.state.colors = {{format}};
            pass.colors = {{output, "", VK_ATTACHMENT_LOAD_OP_CLEAR, {}}};
            pass.bindings = {{0, 8, sampler}, {0, 16, result}, {0, 17, temporal.sharpen}};
            pass.draws.emplace_back();
            plan.passes.emplace_back(output, std::move(pass));
            hdr = output;
            if (draft.frame.bf_motion_shutter) {
                temporal.motion_parameters = root + "/motion-parameters";
                temporal.shutter = draft.frame.bf_motion_shutter;
                input(temporal.motion_parameters, 3 * sizeof(Row));
                append_motion_blur(model, temporal, sampler, hdr);
            }
            if (focus) {
                append_circular_dof(model, sampler, filtered, hdr);
            }
        }

        bool append_surfaces(ModelDraws &model,
            const materials::PreparedImageUploads &uploads,
            View &view,
            diagnostics::Failure &failure) {
            auto &draft = model.draft;
            const auto &prefix = draft.prefix;
            const auto &frame = draft.frame;
            auto &passes = model.plan.passes;
            auto &planner = *model.planner;
            if (!planner.append_inputs(failure)) {
                return false;
            }
            passes.push_back({prefix + "/bf-background",
                model_background(frame, prefix, draft.stencil, model.context.frame_bindings)});
            if (!append_native(model, uploads, view, failure)) {
                return false;
            }
            passes.push_back(depth_reconstruction(frame, prefix, draft.grid, false));
            passes.push_back(depth_reconstruction(frame, prefix, draft.grid, true));
            passes.push_back(visibility_reconstruction(frame, prefix, draft.grid));
            auto hdr = prefix + (view.has_custom_blur ? "/bf/custom-blur" : "/hdr");
            if (frame.bf_temporal_motion_divisor) {
                append_temporal(model, view, hdr);
            }
            const bool bloom = draft.source->bloom != nullptr;
            if ((view.has_distortion || bloom) && !append_gaussian(model, view, hdr, failure)) {
                return false;
            }
            // 最终合成使用 BF 的单目标像素排列。合成前仍保留场景 HDR，供显式读回。
            static const auto merge = [](bool grading, bool distortion, bool bloom_enabled) {
                const auto programs = bf_programs();
                std::string text;
                std::string name = "bf/merge";
                if (grading) {
                    name += "-graded";
                    text += "#define BF_FINAL_GRADE 1\n";
                    text += programs.files.at("grading.hlsl");
                    text += '\n';
                }
                if (distortion) {
                    name += "-distorted";
                    text += "#define BF_DISTORTION 1\n";
                }
                if (bloom_enabled) {
                    name += "-bloom";
                    text += "#define BF_BLOOM 1\n";
                }
                text += programs.files.at("merge.hlsl");
                return PassSource{std::move(name), std::make_shared<const std::string>(std::move(text))};
            };
            static const std::array variants{merge(false, false, false),
                merge(false, true, false),
                merge(true, false, false),
                merge(true, true, false),
                merge(false, false, true),
                merge(false, true, true),
                merge(true, false, true),
                merge(true, true, true)};
            const bool grading = draft.source->color_correction != nullptr;
            PassGraphics output;
            output.source = variants[(bloom ? 4 : 0) + (grading ? 2 : 0) + (view.has_distortion ? 1 : 0)];
            output.vertex = "mergeVertex";
            output.fragment = "mergeSdr";
            output.extent = frame.extent;
            output.state.cull = VK_CULL_MODE_NONE;
            output.state.colors = {{VK_FORMAT_R8G8B8A8_UNORM}};
            output.colors = {{prefix + "/output", "", VK_ATTACHMENT_LOAD_OP_CLEAR, {}}};
            output.bindings = {{0, 0, hdr}, {0, 1, prefix + "/sampler"}, {0, 2, view.exposure}};
            if (view.has_distortion) {
                output.fragment = "mergeDistortedSdr";
                output.bindings.push_back({0, 3, prefix + "/bf/distortion"});
            }
            if (bloom) {
                const auto root = prefix + std::string(bf_output_suffix("bf_bloom"));
                output.bindings.push_back({0, 9, root});
                output.bindings.push_back({0, 10, root + "/tint"});
            }
            if (view.has_distortion || grading || bloom) {
                output.bindings.push_back({0, 4, view.view_buffer});
            }
            if (grading && !append_grading(model, output, failure)) {
                return false;
            }
            output.draws.emplace_back();
            passes.push_back({prefix + "/bf/merge-sdr", std::move(output)});
            passes.back().purpose = PassPurpose::display_composite;
            return true;
        }
    }

    void capture_mips(render::PassPlan &plan,
        const std::string &image,
        const std::string &capture,
        VkExtent2D extent,
        unsigned levels,
        VkFormat format) {
        const bool unorm = format == VK_FORMAT_R8G8B8A8_UNORM;
        static const PassSource half{
            "bf/capture-half-mips", std::make_shared<const std::string>(bf_programs().files.at("capture_mips.hlsl"))};
        static const PassSource bytes{
            "bf/capture-unorm-mips", std::make_shared<const std::string>("#define BF_CAPTURE_UNORM8 1\n" + *half.text)};
        VkDeviceSize count = 0;
        for (unsigned level = 0; level < levels; ++level) {
            count += VkDeviceSize(std::max(1u, extent.width >> level)) * std::max(1u, extent.height >> level);
        }
        plan.resources.emplace_back(capture,
            PassBuffer{count * (unorm ? 4u : 8u),
                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                {},
                false});
        plan.passes.emplace_back(capture,
            PassCompute{unorm ? bytes : half,
                "captureMips",
                {(extent.width + 7) / 8, (extent.height + 7) / 8, 1},
                {{0, 0, image}, {0, 1, capture, true}}});
    }

    bool build_frame(std::shared_ptr<const SceneGeometry> geometry,
        const materials::PreparedImageUploads &uploads,
        SceneView request,
        std::string prefix,
        SceneDraft &draft,
        diagnostics::Failure &failure,
        std::stop_token cancel,
        std::shared_ptr<const SceneGeometryRecipe> recipe) {
        if (!geometry || !geometry->pipeline || geometry->pipeline->kind() != Kind::bf || prefix.empty() ||
            !request.extent.width || !request.extent.height) {
            failure = {"bf_scene_invalid", "BF requires a BF scene and a nonempty view"};
            return false;
        }
        if (request.technique != Technique::forward || request.material_display != MaterialDisplay::native) {
            failure = {"bf_view_unsupported", "Unsupported BF view technique or material display"};
            return false;
        }
        draft.source = std::move(geometry);
        draft.recipe = std::move(recipe);
        draft.prefix = std::move(prefix);
        draft.stencil = true;
        request.samples = VK_SAMPLE_COUNT_1_BIT;
        draft.frame = ViewConfiguration(std::move(request));
        auto &frame = draft.frame;
        frame.values.model = draft.source->display_model;
        frame.map_spot_lights = draft.source->map_spot_lights;
        frame.map_light_profiles = draft.source->map_light_profiles;
        if (frame.map_sky && !frame.environment && draft.source->sky_atlas && draft.source->sky_atlas->panorama) {
            frame.sky_atlas = draft.source->sky_atlas;
        }
        if (!prepare_view_configuration(frame, draft.grid, failure)) {
            return false;
        }
        auto &result = draft.result;
        auto view = std::make_unique<View>(draft);
        result.execution.frame_inputs.push_back(view->lights);
        result.execution.frame_inputs.push_back(view->exposure);
        ModelDraws model(draft, cancel);
        if (!model.begin(uploads, failure)) {
            return false;
        }
        const bool has_emitter = draft.source->model_effect && std::ranges::any_of(draft.draws, [&](const auto &draw) {
            const auto &issue = draft.source->meshes[draw.mesh].material_diagnostic;
            return draw.phase == 0 && issue && issue->code == "bf_particle_state_required";
        });
        for (const auto &draw : draft.draws) {
            const auto &mesh = draft.source->meshes[draw.mesh];
            if (const auto &issue = mesh.material_diagnostic) {
                // 仅对有明确发射器来源的模型合并独立区段与粒子缺项。
                const bool camera_only = issue->code == "bf_atlas_dimensions_invalid" && draft.source->map_scene &&
                    draft.source->meshes.size() > 1 && !mesh.camera_depth_prepass && !mesh.sun_depth;
                const bool emitter = has_emitter &&
                    (issue->code == "bf_particle_state_required" || issue->code == "bf_depth_unresolved" ||
                        issue->code == "bf_shadow_unresolved" || issue->code == "bf_auxiliary_unresolved");
                if ((emitter || camera_only || issue->code == "bf_transparent_depth_absent") && draw.phase == 0) {
                    if (camera_only && frame.fixed_visibility) {
                        InstanceVisibility visible;
                        mesh.placements->visible_ranges(*frame.fixed_visibility, visible);
                        if (!visible.levels.at(mesh.lod_level).empty()) {
                            failure = {issue->code, issue->message};
                            return false;
                        }
                    }
                    if (emitter) {
                        view->particle_issues.push_back(draw.mesh);
                    } else if (camera_only) {
                        view->blocked_surfaces.push_back(draw.mesh);
                    }
                    for (auto &report : result.material_issues) {
                        if (report.mesh == mesh.mesh && report.code == issue->code) {
                            report.diagnostic_draw_omitted = true;
                            report.execution_algorithm.clear();
                        }
                    }
                    continue;
                }
                failure = {issue->code, issue->message};
                return false;
            }
            const auto &program = *draft.materials[draw.material].instance->program;
            if (!program.description.key.algorithm.starts_with("bf.") || draw.phase == receiver_overlay_phase) {
                failure = {"bf_surface_unsupported", "BF requires a native surface program for " + program.identity};
                return false;
            }
        }
        if (!append_surfaces(model, uploads, *view, failure)) {
            return false;
        }
        if (frame.raw_outputs) {
            const std::vector<materials::ProcessingGroup> *groups;
            if (!model.planner->groups(groups, failure)) {
                return false;
            }
            draft.captured_groups = *groups;
        }
        result.updates = std::move(view);
        model.planner.reset();
        result.execution.passes = std::move(model.plan);
        return model.complete(failure);
    }
}
