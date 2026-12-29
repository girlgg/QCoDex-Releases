#include "frame.hpp"
#include <qcodex/asset/scene.hpp>
#include <qcodex/materials/image_uploads.hpp>
#include <qcodex/pipeline/bf_programs.hpp>
#include <qcodex/pipeline/outputs.hpp>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <format>
#include <map>

namespace qcodex::pipeline::bf {
    using namespace render;

    namespace {
        using OceanImages = std::array<std::uint32_t, 5>;
        using OceanMaterial = std::array<float, 100>;
        constexpr auto tree_bytes = sizeof(OceanTree::parameters) + sizeof(OceanTree::overlap);
        constexpr auto material_bytes = sizeof(OceanMaterial);
        constexpr auto full_bytes = tree_bytes + material_bytes + sizeof(OceanImages);

        /** @brief 5cab43d..6d8 将重叠层角度按两条独立单精度多项式归约，生成旋转、剪切和双向缩放。 */
        bool pack_overlap(const std::array<float, 7> &inputs, std::array<std::array<float, 4>, 7> &constants) {
            const auto &[enabled, sx, sy, sz, shear_x, shear_z, angle] = inputs;
            if (sx == 0 || sz == 0 || !std::ranges::all_of(inputs, [](float x) {
                return std::isfinite(x);
            })) {
                return false;
            }
            constexpr float tau = 6.283185482f;
            constexpr float inverse_tau = 0.159154937f;
            float a = angle - std::floor(angle * inverse_tau) * tau;
            if (a > tau * 0.5f) {
                a -= tau;
            }
            const float square = a * a;
            float sine = 1.361159657e-10f;
            for (const float coefficient :
                {-2.472836691e-8f, 2.75358002e-6f, -0.0001984053088f, 0.008333321661f, -0.1666666716f, 1.f}) {
                sine = sine * square + coefficient;
            }
            sine *= a;
            const float phase = -std::abs(angle) * inverse_tau;
            const float nearest = (phase - 12582912.f) + 12582912.f;
            const float t = std::abs(nearest - phase - 0.5f) - 0.25f;
            float cosine = t * tau;
            float power = t;
            for (const float coefficient : {-41.34170151f,
                     81.6052475f,
                     -76.70585632f,
                     42.05869293f,
                     -15.09464264f,
                     3.819952488f,
                     -0.7181223035f,
                     0.1042291597f,
                     -0.01203158591f}) {
                power *= t * t;
                cosine += power * coefficient;
            }
            constants[4] = {sine, std::clamp(cosine, -1.f, 1.f), shear_x, shear_z};
            constants[5] = {1.f / sx, 1.f / sz, sx, sz};
            constants[6] = {sy, 0, 0, 0};
            return std::isfinite(sine) && std::isfinite(cosine) && std::isfinite(constants[5][0]) &&
                std::isfinite(constants[5][1]);
        }

        /** @brief 把同批未量化的中间结果保留在组共享内存中，下一批只读取上一批末级的原生格式纹理。 */
        void append_ocean_levels(PassPlan &plan,
            const PassSource &program,
            const std::string &target,
            VkFormat format,
            unsigned n,
            const std::string &capture) {
            const auto levels = std::bit_width(n) - 1u;
            const auto image = target + "/levels";
            plan.resources.emplace_back(image,
                PassImage{{{n, n},
                    format,
                    VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                    VK_IMAGE_ASPECT_COLOR_BIT,
                    VK_SAMPLE_COUNT_1_BIT,
                    levels}});
            plan.passes.push_back({image + "/0", PassImageCopy{target, image}});
            auto input = target;
            for (unsigned first = 1; first < levels; first += 4) {
                const auto batch = std::min(4u, levels - first);
                const auto groups = ((n >> first) + 7) / 8;
                const PassSource shader{std::format("{}/mips-{}", program.name, batch),
                    std::make_shared<const std::string>(
                        std::format("#define BF_OCEAN_LEVELS {}\n", batch) + *program.text)};
                PassCompute compute{shader, "bfOceanMips", {groups, groups, 1}, {{0, 11, input}}};
                for (unsigned i = 0; i < batch; ++i) {
                    const auto size = n >> (first + i);
                    input = std::format("{}/{}", image, first + i);
                    plan.resources.emplace_back(input,
                        PassImage{{{size, size},
                            format,
                            VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                                VK_IMAGE_USAGE_TRANSFER_SRC_BIT}});
                    compute.bindings.push_back({0, 18 + i, input, true});
                }
                plan.passes.push_back({input + "/generate", std::move(compute)});
                for (unsigned i = 0; i < batch; ++i) {
                    const auto source = std::format("{}/{}", image, first + i);
                    plan.passes.push_back({source, PassImageCopy{source, image, first + i}});
                }
            }
            if (!capture.empty()) {
                capture_mips(plan, image, capture, {n, n}, levels, format);
            }
        }

        /** @brief 上传粗级波浪遮罩的整数页表与原始 R8 数组。仅在程序声明该输入时调用。 */
        bool bind_coarse_mask(PassPlan &plan,
            const asset::ProviderPayload &source,
            const OceanTree &tree,
            diagnostics::Failure &failure) {
            const auto data = std::as_bytes(std::span(source.bytes));
            std::array<unsigned, 5> fields{};
            if (source.provider_id != "native" || source.version != 1 || data.size() < sizeof(fields)) {
                failure = {"bf_ocean_invalid", "Invalid BF coarse mask header"};
                return false;
            }
            std::memcpy(fields.data(), data.data(), sizeof(fields));
            const auto [side, layers, grid, border, span_bits] = fields;
            const auto span = std::bit_cast<float>(span_bits);
            const auto bytes = std::size_t(grid) * grid * 4;
            if ((side != 259 && side != 515) || !layers || layers > 2048 || grid > 256 || !std::has_single_bit(grid) ||
                border != 1 || !std::isfinite(span) || span <= 0 ||
                data.size() != sizeof(fields) + bytes + std::size_t(layers) * side * side) {
                failure = {"bf_ocean_invalid", "Invalid BF coarse mask array or grid"};
                return false;
            }
            const auto table = data.subspan(sizeof(fields), bytes), tiles = data.subspan(sizeof(fields) + bytes);
            for (std::size_t i = 0; i < bytes; i += 4) {
                std::array<std::uint16_t, 2> entry;
                std::memcpy(entry.data(), table.data() + i, 4);
                if (((entry[0] & 0x8000) ? entry[0] > 0x80ff : entry[0] >= layers) ||
                    entry[1] >= std::bit_width(grid)) {
                    failure = {"bf_ocean_invalid", "Invalid BF coarse mask page reference"};
                    return false;
                }
            }
            const auto &key = tree.leaves;
            constexpr auto usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
            plan.resources.emplace_back(key + "/indirection",
                PassImage{{{grid, grid}, VK_FORMAT_R16G16_UINT, usage}, {{0, 0, 1, {table.begin(), table.end()}}}},
                true);
            PassImage atlas{{{side, side}, VK_FORMAT_R8_UNORM, usage}, {{0, 0, layers, {tiles.begin(), tiles.end()}}}};
            atlas.description.array_layers = layers;
            atlas.description.array_view = true;
            plan.resources.emplace_back(key + "/height", std::move(atlas), true);
            VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
            sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
            sampler.minFilter = sampler.magFilter = VK_FILTER_LINEAR;
            plan.resources.emplace_back(key + "/linear", sampler, true);
            const std::array constants{std::bit_cast<unsigned>(1.f / span),
                grid,
                std::bit_cast<unsigned>(float(border) / float(side - 1)),
                0u};
            const auto buffer = std::as_bytes(std::span(constants));
            plan.resources.emplace_back(key + "/shore",
                PassBuffer{buffer.size(), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, {buffer.begin(), buffer.end()}, false},
                true);
            return true;
        }

        /** @brief 组件 5 的 BC7 物理页和附带有效位的页表。 */
        bool bind_ocean_colour(PassPlan &plan,
            const asset::ProviderPayload &source,
            const OceanTree &tree,
            diagnostics::Failure &failure) {
            std::array<std::uint32_t, 4> header{};
            const auto data = std::as_bytes(std::span(source.bytes));
            if (source.provider_id != "native" || source.version != 1 || data.size() < sizeof(header)) {
                failure = {"bf_ocean_invalid", "Invalid BF ocean colour header"};
                return false;
            }
            std::memcpy(header.data(), data.data(), sizeof(header));
            const auto w = header[0], h = header[1], grid = header[2];
            const auto span = std::bit_cast<float>(header[3]);
            if (!w || !h || w > 16384 || h > 16384 || w % 132 || h % 132 || !std::has_single_bit(grid) || grid > 4096 ||
                !std::isfinite(span) || span <= 0 ||
                data.size() != sizeof(header) + 4ull * grid * grid + std::size_t{w} * h) {
                failure = {"bf_ocean_invalid", "Invalid BF ocean colour pages or indirection dimensions"};
                return false;
            }
            const auto table = data.subspan(sizeof(header), 4ull * grid * grid);
            for (std::size_t i = 0; i < table.size(); i += 4) {
                if (std::to_integer<unsigned>(table[i]) >= w / 132 ||
                    std::to_integer<unsigned>(table[i + 1]) >= h / 132 ||
                    std::to_integer<int>(table[i + 2]) >= std::bit_width(grid) || table[i + 3] != std::byte{255}) {
                    failure = {"bf_ocean_invalid", "Invalid BF ocean colour page entry"};
                    return false;
                }
            }
            const auto atlas = data.subspan(sizeof(header) + table.size());
            const auto key = tree.leaves + "/colour";
            plan.resources.emplace_back(key + "/indirection",
                PassImage{{{grid, grid},
                              VK_FORMAT_R8G8B8A8_UNORM,
                              VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT},
                    {{0, 0, 1, {table.begin(), table.end()}}}},
                true);
            plan.resources.emplace_back(key + "/atlas",
                PassImage{
                    {{w, h}, VK_FORMAT_BC7_UNORM_BLOCK, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT},
                    {{0, 0, 1, {atlas.begin(), atlas.end()}}}},
                true);
            VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
            sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
            plan.resources.emplace_back(key + "/point", sampler, true);
            const std::array constants{1.f / span, static_cast<float>(grid), 1.f / w, 1.f / h};
            const auto bytes = std::as_bytes(std::span(constants));
            plan.resources.emplace_back(key + "/params",
                PassBuffer{bytes.size(), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, {bytes.begin(), bytes.end()}, false},
                true);
            return true;
        }

        /** @brief 5cae3f9..58b 绑定主高度页表、图集和静态岸线参数。 */
        bool bind_shore(PassPlan &plan,
            const asset::ProviderPayload &source,
            const OceanTree &tree,
            diagnostics::Failure &failure) {
            std::array<std::uint32_t, 4> header{};
            const auto data = std::as_bytes(std::span(source.bytes));
            constexpr unsigned table_bytes = 256 * 256 * 4;
            if (source.provider_id != "native" || source.version != 1 || data.size() < sizeof(header) + table_bytes) {
                failure = {"bf_ocean_invalid", "Invalid BF ocean height header"};
                return false;
            }
            std::memcpy(header.data(), data.data(), sizeof(header));
            const auto w = header[0], h = header[1];
            const float span = std::bit_cast<float>(header[2]), scale = std::bit_cast<float>(header[3]);
            if (!w || !h || w > 16384 || h > 16384 || w % 256 || h % 256 || !std::isfinite(span) || span <= 0 ||
                !std::isfinite(scale) || scale <= 0 || data.size() != sizeof(header) + table_bytes + 2ull * w * h) {
                failure = {"bf_ocean_invalid", "Invalid BF ocean height dimensions or scale"};
                return false;
            }
            const auto key = tree.leaves + "/terrain";
            const auto upload =
                [&](std::string suffix, VkExtent2D extent, VkFormat format, std::span<const std::byte> bytes) {
                plan.resources.emplace_back(key + suffix,
                    PassImage{{extent, format, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT},
                        {{0, 0, 1, {bytes.begin(), bytes.end()}}}},
                    true);
            };
            upload("/indirection", {256, 256}, VK_FORMAT_R8G8B8A8_UNORM, data.subspan(sizeof(header), table_bytes));
            upload("/height", {w, h}, VK_FORMAT_R16_UNORM, data.subspan(sizeof(header) + table_bytes));
            VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
            sampler.maxLod = 15;
            sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
            sampler.minFilter = sampler.magFilter = VK_FILTER_NEAREST;
            plan.resources.emplace_back(key + "/point", sampler, true);
            sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
            sampler.minFilter = sampler.magFilter = VK_FILTER_LINEAR;
            plan.resources.emplace_back(key + "/linear", sampler, true);
            const float x = 1.f / w, y = 1.f / h;
            const auto &p = tree.parameters;
            const std::array<float, 16> constants{1.f / span,
                scale,
                256 * x,
                256 * y,
                p[14],
                p[15],
                p[16],
                p[17],
                4.5f * x,
                4.5f * y,
                265 * x,
                265 * y,
                p[13]};
            const auto buffer = std::as_bytes(std::span(constants));
            plan.resources.emplace_back(key + "/shore",
                PassBuffer{buffer.size(), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, {buffer.begin(), buffer.end()}, false},
                true);
            return true;
        }

        constexpr unsigned capacity = 4096;
        using Node = std::array<std::uint32_t, 4>;

        /** @brief 5c9ab80 沿指定边跨到同级邻块。跨根边界时返回值不可能命中同深度叶。 */
        std::uint64_t adjacent(std::uint64_t id, unsigned edge) {
            if (id <= 1) {
                return 0;
            }
            const auto axis = (edge & 5) ? 2u : 1u;
            const auto outer = axis == 2 ? ((id & 2) ? 4u : 1u) : ((id & 1) ? 2u : 8u);
            const auto parent = outer == edge ? adjacent(id >> 2, edge) : id >> 2;
            return (parent << 2) | ((id & 3) ^ axis);
        }

        /** @brief Vulkan 齐次裁剪的六个平面，使用未发生位移反馈的初始水平包围盒。 */
        bool visible_tile(const Matrix &clip, float x, float y, float z, float side) {
            for (unsigned i = 0; i < 6; ++i) {
                const auto coefficient = [&](unsigned column) {
                    const auto value = clip[column * 4 + i / 2];
                    if (i == 4) {
                        return value;
                    }
                    return clip[column * 4 + 3] + (i % 2 ? -value : value);
                };
                const float a = coefficient(0), b = coefficient(1), c = coefficient(2);
                if (a * (a > 0 ? x + side : x) + b * y + c * (c > 0 ? z + side : z) + coefficient(3) < 0) {
                    return false;
                }
            }
            return true;
        }
    }

    bool OceanTree::update(PassRenderer &execution,
        const Matrix &clip,
        const std::array<float, 3> &eye,
        diagnostics::Failure &failure) const {
        const auto &[cx,
            cy,
            cz,
            spacing,
            density,
            detail,
            far_distance,
            largest,
            plain,
            origin_x,
            origin_z,
            vertical_scale,
            vertex_program,
            shore_depth,
            shore_a,
            shore_b,
            shore_c,
            shore_d,
            enabled_slots,
            cascade_slopes] = parameters;
        if (plain != 1 ||
            !std::ranges::all_of(parameters,
                [](float x) {
            return std::isfinite(x);
        }) ||
            spacing <= 0 || density <= 0 || detail <= 0 || !height) {
            failure = {"unsupported_content", "BF ocean requires an unpartitioned plane and valid tree parameters"};
            return false;
        }
        // QCoDex 预览使用当前视口高度与投影纵向倍率。保留 5c9a8a7 对大于一的倍率开方的分支。
        const float w = std::hypot(clip[3], clip[7], clip[11]);
        const float vertical = std::hypot(clip[1], clip[5], clip[9]);
        if (!(w > 0 && vertical > 0)) {
            failure = {"bf_ocean_projection", "BF ocean subdivision requires a perspective view"};
            return false;
        }
        const auto factor = vertical / w;
        const float q = spacing / (static_cast<float>(height) * (factor > 1 ? std::sqrt(factor) : factor));
        const auto depth = [](float scale) {
            const float cells = (0.0625f / scale) * 65536.f;
            return cells >= 1 && cells < 4294967296.f ? std::bit_width(static_cast<unsigned>(cells)) - 1u : 0u;
        };
        const unsigned limit = depth(1.f / density), fine = depth(q * detail),
                       far_limit = largest > 0 ? depth(largest) : fine;
        if (!limit || !std::isfinite(q) || q <= 0) {
            failure = {"bf_ocean_projection", "Invalid BF ocean subdivision scale"};
            return false;
        }
        std::map<std::uint64_t, unsigned, std::greater<>> tiles;
        const auto visit = [&](auto &self, std::uint64_t id, unsigned level, float x, float z, float size) -> bool {
            if (level && !visible_tile(clip, x, cy, z, size)) {
                return true;
            }
            const float half = size * 0.5f;
            const float dx = std::max(0.f, std::abs(eye[0] - (x + half)) - half);
            const float dz = std::max(0.f, std::abs(eye[2] - (z + half)) - half);
            const float dy = eye[1] - cy;
            const float distance = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (level && (level >= limit || q * distance > size * 0.0625f)) {
                if (tiles.size() == capacity) {
                    failure = {"bf_ocean_capacity", "Visible BF ocean tree exceeds 4096 leaves"};
                    return false;
                }
                tiles.emplace(id, level <= far_limit && distance >= far_distance ? 0u : (level > fine ? 2u : 1u));
                return true;
            }
            for (unsigned child = 0; child < 4; ++child) {
                if (!self(self,
                        (id << 2) | child,
                        level + 1,
                        x + ((child & 1) ? half : 0),
                        z + ((child & 2) ? half : 0),
                        half)) {
                    return false;
                }
            }
            return true;
        };
        if (!visit(visit, 1, 0, cx - 32768.f, cz - 32768.f, 65536.f)) {
            return false;
        }
        std::vector<Node> nodes(tiles.size());
        const Node center = {std::bit_cast<unsigned>(cx),
            std::bit_cast<unsigned>(cy),
            std::bit_cast<unsigned>(cz),
            static_cast<unsigned>(tiles.size())};
        const std::array<Node, 2> root{center, std::bit_cast<Node>(std::array{origin_x, origin_z, vertical_scale, q})};
        unsigned row = 0;
        // 5cc1710、5c9c1b0 逆序。边界仅在相邻的父级或祖父级本身是叶时收缩。
        for (unsigned category : {2u, 1u, 0u}) {
            for (const auto &[id, kind] : tiles) {
                if (kind != category) {
                    continue;
                }
                unsigned flags = 0;
                const auto parent = id >> 2;
                for (unsigned axis : {1u, 2u}) {
                    const unsigned edge = axis == 1 ? ((id & 1) ? 2u : 8u) : ((id & 2) ? 4u : 1u);
                    if (tiles.contains(adjacent(parent, edge))) {
                        flags |= edge;
                    }
                    if ((parent >> 2) > 1 && ((id ^ parent) & axis) == 0 &&
                        tiles.contains(adjacent(parent >> 2, edge))) {
                        flags |= edge << 4;
                    }
                }
                nodes[row++] = {static_cast<unsigned>(id), static_cast<unsigned>(id >> 32), flags, kind};
            }
        }
        return execution.write_buffer(leaves + "/root", std::as_bytes(std::span(root)), failure) &&
            execution.write_buffer(leaves, std::as_bytes(std::span(nodes)), failure);
    }

    bool has_static_ocean(const ModelDraws &model) {
        const auto &scene = *model.draft.source;
        const auto unique = [&](std::string_view format) {
            return std::ranges::count_if(scene.ocean_sources, [&](const auto &source) {
                return source && source->format == format;
            }) == 1;
        };
        if (!scene.ocean_patch || !unique("bf.ocean_tree") || !unique("bf.ocean_height") ||
            !unique("bf.ocean_wave_mask") || !unique("bf.ocean_colour")) {
            return false;
        }
        const auto &tree = **std::ranges::find_if(scene.ocean_sources, [](const auto &source) {
            return source && source->format == "bf.ocean_tree";
        });
        if (tree.provider_id != "native" || tree.version != 8 || tree.bytes.size() != full_bytes) {
            return false;
        }
        decltype(OceanTree::parameters) parameters{};
        std::memcpy(parameters.data(), tree.bytes.data(), sizeof(parameters));
        return parameters[8] == 1.f && parameters[12] == 2.f && parameters[18] > 0 && parameters[19] == 1.f;
    }

    /** @brief 5c96780 的色散、两轴逆变换和三路合并。只为显式请求的作者级联建立捕获附件。 */
    bool append_ocean(ModelDraws &model,
        const materials::PreparedImageUploads &uploads,
        const std::string &view_buffer,
        OceanTree &tree,
        bool water_screen,
        OceanComposition composition,
        diagnostics::Failure &failure) {
        const bool compose = composition != OceanComposition::disabled;
        const bool capture_terms = composition == OceanComposition::terms;
        const auto &draft = model.draft;
        if (!draft.frame.raw_outputs && !water_screen && !compose) {
            return true;
        }
        auto &plan = model.plan;
        const std::span<const std::string> requested = draft.frame.raw_outputs
            ? std::span<const std::string>(draft.frame.raw_outputs->resources)
            : std::span<const std::string>{};
        static const PassSource patch_shader{
            "bf/ocean/patch", std::make_shared<const std::string>(bf_programs().files.at("ocean_patch.hlsl"))};
        constexpr std::string_view coverage_label = "bf_ocean_base_coverage";
        const bool coverage = std::ranges::contains(requested, coverage_label);
        const auto instances = draft.prefix + std::string(bf_output_suffix("bf_ocean_instances"));
        const auto offsets = draft.prefix + std::string(bf_output_suffix("bf_ocean_index_offsets"));
        constexpr std::string_view patch_label = "bf_ocean_patch_positions";
        const auto positions = draft.prefix + std::string(bf_output_suffix(patch_label));
        const auto grid = positions + "/vertices", topology = positions + "/indices";
        const auto sample_name = [](unsigned slot) {
            return std::format("bf_ocean_vertex_wave_{}", slot);
        };
        const bool shore = std::ranges::contains(requested, "bf_ocean_shore");
        const bool screen_distance = water_screen || std::ranges::contains(requested, "bf_ocean_screen_distance");
        const bool boundary = screen_distance || std::ranges::contains(requested, "bf_ocean_boundary");
        const bool buckets = boundary || std::ranges::contains(requested, "bf_ocean_side_counts") ||
            std::ranges::contains(requested, "bf_ocean_height_buckets");
        const bool probe = compose || std::ranges::contains(requested, "bf_ocean_probe");
        const bool capture_depth = buckets || probe || std::ranges::contains(requested, "bf_ocean_depth");
        const bool capture_sky = std::ranges::contains(requested, "bf_ocean_sky_sample");
        if (capture_sky && (!draft.frame.sky_atlas || !draft.frame.sky_atlas->panorama)) {
            failure = {"bf_reflection_unavailable", "BF ocean reflection requires the active distant panorama"};
            return false;
        }
        const bool distort = !capture_terms &&
            (capture_sky || std::ranges::contains(requested, "bf_ocean_reflection_fg") ||
                std::ranges::contains(requested, "bf_ocean_transmitted_hdr") ||
                std::ranges::contains(requested, "bf_ocean_refraction_uv") ||
                std::ranges::contains(requested, "bf_ocean_refracted_hdr"));
        const bool capture_sun = !capture_terms &&
            (std::ranges::contains(requested, "bf_ocean_sun_specular") ||
                std::ranges::contains(requested, "bf_ocean_sun_diffuse"));
        const bool decode = distort || capture_sun || std::ranges::contains(requested, "bf_ocean_normal_roughness") ||
            std::ranges::contains(requested, "bf_ocean_linear_color") ||
            std::ranges::contains(requested, "bf_ocean_refraction");
        const bool classify = buckets || probe || decode || std::ranges::contains(requested, "bf_ocean_tiles");
        const bool surface_words = classify || std::ranges::contains(requested, "bf_ocean_surface_words") ||
            std::ranges::contains(requested, "bf_ocean_input_hdr");
        const auto words_key = draft.prefix + std::string(bf_output_suffix("bf_ocean_surface_words"));
        const auto wave_key = draft.prefix + std::string(bf_output_suffix("bf_ocean_shore_wave"));
        const bool foam_sources = surface_words || std::ranges::contains(requested, "bf_ocean_foam_sources");
        const bool foam_field = foam_sources || std::ranges::contains(requested, "bf_ocean_foam_field");
        const bool coastal = foam_field || std::ranges::contains(requested, "bf_ocean_coastal_weights");
        const bool sample_material = coastal || std::ranges::contains(requested, "bf_ocean_foam_controls") ||
            std::ranges::contains(requested, "bf_ocean_detail_samples");
        std::array<std::string, 5> material_images;
        const bool cascade_surface = sample_material || std::ranges::contains(requested, "bf_ocean_cascade_surface");
        const bool slopes = cascade_surface || std::ranges::contains(requested, "bf_ocean_cascade_slopes");
        const bool surface = slopes || capture_depth || std::ranges::contains(requested, "bf_ocean_shore_wave");
        const bool capture_mask = std::ranges::contains(requested, "bf_ocean_wave_mask");
        const bool heights = shore || surface || capture_mask;
        const bool capture_overlap = std::ranges::contains(requested, "bf_ocean_overlap");
        bool sample_waves = surface || capture_overlap;
        for (unsigned slot = 0; slot < 4; ++slot) {
            sample_waves |= std::ranges::contains(requested, sample_name(slot));
        }
        if (heights || sample_waves || coverage || std::ranges::contains(requested, "bf_ocean_instances") ||
            std::ranges::contains(requested, "bf_ocean_index_offsets")) {
            const auto &effects = draft.source->ocean_sources;
            const auto is_tree = [](const auto &effect) {
                return effect && effect->format == "bf.ocean_tree";
            };
            if (std::ranges::count_if(effects, is_tree) != 1) {
                failure = {"unsupported_content", "BF ocean view requires exactly one resolved water tree"};
                return false;
            }
            const auto &source = **std::ranges::find_if(effects, is_tree);
            OceanImages image_indices{};
            if (source.provider_id != "native" || source.version != 8 ||
                (source.bytes.size() != tree_bytes && source.bytes.size() != tree_bytes + material_bytes &&
                    source.bytes.size() != full_bytes)) {
                failure = {"bf_ocean_invalid", "Invalid BF ocean tree inputs"};
                return false;
            }
            std::memcpy(tree.parameters.data(), source.bytes.data(), sizeof(tree.parameters));
            std::memcpy(tree.overlap.data(), source.bytes.data() + sizeof(tree.parameters), sizeof(tree.overlap));
            if (cascade_surface) {
                if (source.bytes.size() < tree_bytes + material_bytes) {
                    failure = {"unsupported_content", "BF ocean requires the selected material's complete cb1"};
                    return false;
                }
                const auto bytes = std::as_bytes(std::span(source.bytes)).subspan(tree_bytes, material_bytes);
                OceanMaterial words{};
                std::memcpy(words.data(), bytes.data(), bytes.size());
                // fdcdb71f %1236..1258。区间允许倒序，分母为零时不能计算。
                for (const auto i : {36, 37, 45, 46, 47, 48, 81, 82}) {
                    if (!std::isfinite(words[i])) {
                        failure = {"bf_ocean_invalid", "Non-finite BF ocean material parameter"};
                        return false;
                    }
                }
                if (words[45] == words[46] || words[47] == words[48]) {
                    failure = {"bf_ocean_invalid", "Degenerate BF ocean distance interval"};
                    return false;
                }
                if (sample_material) {
                    if (source.bytes.size() != full_bytes) {
                        failure = {"unsupported_content", "BF ocean requires set0 t32..36 and the matching s4"};
                        return false;
                    }
                    std::memcpy(
                        image_indices.data(), source.bytes.data() + tree_bytes + material_bytes, sizeof(image_indices));
                    for (std::size_t i = 0; i < image_indices.size(); ++i) {
                        const auto image = uploads.resolve({material::SceneTextureId{image_indices[i]},
                            material::TextureView::native,
                            material::TextureDimension::d2,
                            {}});
                        if (!image || image->dimension != material::TextureDimension::d2) {
                            failure = {"bf_ocean_image_missing", std::format("No native ocean image for t{}", i + 32)};
                            return false;
                        }
                        material_images[i] = image->resource;
                    }
                    if (surface_words &&
                        (!std::ranges::all_of(words,
                             [](float value) {
                        return std::isfinite(value);
                    }) || words[68] == 0.8f ||
                            words[63] == 1 || words[97] == words[98] || words[30] == words[31])) {
                        failure = {"bf_ocean_invalid", "Invalid static ocean shading coefficients or intervals"};
                        return false;
                    }
                    if (foam_field &&
                        (words[93] == words[94] || words[92] == 1 || words[86] == 0 || words[87] == 0 ||
                            words[44] == words[43] || words[72] == words[71] || words[34] <= 0)) {
                        failure = {"bf_ocean_invalid", "Degenerate BF ocean foam field parameters"};
                        return false;
                    }
                    if (words[19] == 0 || words[59] == 1 || words[56] == words[55] ||
                        !std::ranges::all_of(words, [](float x) {
                        return std::isfinite(x);
                    })) {
                        failure = {"bf_ocean_invalid", "Invalid BF ocean foam or detail parameters"};
                        return false;
                    }
                }
                plan.resources.emplace_back(draft.prefix + "/bf/ocean/cb1",
                    PassBuffer{bytes.size(), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, {bytes.begin(), bytes.end()}, false},
                    true);
            }
            tree.height = draft.frame.extent.height;
            tree.leaves = instances + "/nodes";
            plan.resources.emplace_back(
                tree.leaves, PassBuffer{capacity * sizeof(Node), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT});
            model.draft.result.execution.frame_inputs.push_back(tree.leaves);
            plan.resources.emplace_back(
                tree.leaves + "/root", PassBuffer{2 * sizeof(Node), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT});
            model.draft.result.execution.frame_inputs.push_back(tree.leaves + "/root");
            constexpr auto usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
            plan.resources.emplace_back(instances, PassBuffer{capacity * 16, usage, {}, false});
            plan.resources.emplace_back(offsets, PassBuffer{capacity * 4, usage, {}, false});
            plan.passes.push_back({instances,
                PassCompute{patch_shader,
                    "bfOceanInstances",
                    {capacity / 64, 1, 1},
                    {{0, 9, tree.leaves + "/root"},
                        {0, 3, tree.leaves},
                        {0, 4, instances, true},
                        {0, 5, offsets, true}}}});
        }
        if (heights || sample_waves || coverage || std::ranges::contains(requested, patch_label)) {
            const auto &patch = draft.source->ocean_patch;
            if (!patch) {
                failure = {"unsupported_content", "BF scene has no ocean patch source"};
                return false;
            }
            constexpr std::size_t vertices = 293 * 16, indices = 38430 * 4;
            if (patch->provider_id != "native" || patch->format != "bf.ocean_patch" || patch->version != 1 ||
                patch->bytes.size() != vertices + indices) {
                failure = {"bf_ocean_invalid", "Invalid BF ocean patch layout"};
                return false;
            }
            const auto data = std::as_bytes(std::span(patch->bytes));
            for (std::size_t offset = vertices; offset < data.size(); offset += sizeof(std::uint32_t)) {
                std::uint32_t index;
                std::memcpy(&index, data.data() + offset, sizeof(index));
                if (index >= vertices / 16) {
                    failure = {"bf_ocean_invalid", "BF ocean patch index exceeds the vertex table"};
                    return false;
                }
            }
            const auto upload = [&](const std::string &key, std::span<const std::byte> bytes) {
                plan.resources.emplace_back(key,
                    PassBuffer{bytes.size(), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, {bytes.begin(), bytes.end()}, false},
                    true);
            };
            upload(grid, data.first(vertices));
            upload(topology, data.subspan(vertices));
            if (std::ranges::contains(requested, patch_label)) {
                constexpr unsigned count = indices / sizeof(std::uint32_t);
                plan.resources.emplace_back(positions,
                    PassBuffer{
                        count * 16, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT, {}, false});
                plan.passes.push_back({positions,
                    PassCompute{patch_shader,
                        "bfOceanPatchPositions",
                        {(count + 63) / 64, 1, 1},
                        {{0, 0, grid}, {0, 1, topology}, {0, 2, positions, true}}}});
            }
        }
        const bool coarse = tree.parameters[12] == 2.f;
        if (surface_words && !coarse) {
            failure = {"unsupported_content", "Packed ocean shading requires the coarse wave mask permutation"};
            return false;
        }
        if ((coastal && !coarse) || (shore && tree.parameters[12] != 1.f) || (capture_mask && !coarse) ||
            (sample_waves && tree.parameters[12] != 1.f && tree.parameters[12] != 2.f)) {
            failure = {"unsupported_content", "Unverified BF ocean vertex program, sampler or requested height layout"};
            return false;
        }
        if (slopes && tree.parameters[19] != 1.f) {
            failure = {"unsupported_content", "Unverified BF ocean normal program or sampler"};
            return false;
        }
        unsigned mask = 0;
        if (surface || capture_overlap) {
            const float enabled = tree.parameters[18];
            if (!(enabled >= 1 && enabled <= 15 && std::floor(enabled) == enabled)) {
                failure = {"unsupported_content", "BF ocean wave surface requires a verified active cascade set"};
                return false;
            }
            mask = static_cast<unsigned>(enabled);
            if (capture_overlap && (tree.overlap[0] != 1.f || !(mask & 1u))) {
                failure = {"unsupported_content", "BF ocean overlap and cascade zero must both be enabled"};
                return false;
            }
            if (!surface) {
                mask = 1;
            }
        }
        if (heights) {
            const auto &effects = draft.source->ocean_sources;
            if (foam_sources) {
                const auto match = [](const auto &effect) {
                    return effect && effect->format == "bf.ocean_colour";
                };
                if (std::ranges::count_if(effects, match) != 1) {
                    failure = {
                        "unsupported_content", "BF ocean foam requires the selected component 5 atlas and table"};
                    return false;
                }
                if (!bind_ocean_colour(plan, **std::ranges::find_if(effects, match), tree, failure)) {
                    return false;
                }
            }
            const auto bind_source = [&](bool mask_source) {
                const auto matches = [mask_source](const auto &effect) {
                    return effect && effect->format == (mask_source ? "bf.ocean_wave_mask" : "bf.ocean_height");
                };
                if (std::ranges::count_if(effects, matches) != 1) {
                    failure = {"unsupported_content",
                        mask_source ? "BF ocean requires a unique resolved coarse wave mask"
                                    : "BF ocean shore requires a unique resolved world height source"};
                    return false;
                }
                const auto bind = mask_source ? bind_coarse_mask : bind_shore;
                return bind(plan, **std::ranges::find_if(effects, matches), tree, failure);
            };
            if (!bind_source(coarse) || (coastal && !bind_source(false))) {
                return false;
            }
        }
        std::array<std::array<float, 4>, 7> wave_constants{};
        const bool overlap = (surface || capture_overlap) && tree.overlap[0] == 1.f;
        if (overlap && (!(mask & 1u) || !pack_overlap(tree.overlap, wave_constants))) {
            failure = {
                "unsupported_content", "BF ocean overlap requires cascade zero and a finite invertible transform"};
            return false;
        }
        std::array<std::string, 4> slot_levels, normal_levels;
        enum class Patch {
            coverage,
            slot,
            shore,
            overlap_wave,
            displaced,
            packed
        };
        const auto draw_patch = [&](const std::string &output, Patch kind, const std::string &levels = {}) {
            const bool wave = kind == Patch::slot;
            const bool packed = kind == Patch::packed;
            const bool displaced = kind == Patch::displaced || packed;
            const auto format = packed                                         ? VK_FORMAT_R32G32_UINT
                : kind != Patch::coverage && !(coarse && kind == Patch::shore) ? VK_FORMAT_R32G32B32A32_SFLOAT
                                                                               : VK_FORMAT_R32_SFLOAT;
            const auto depth =
                packed ? wave_key + "/depth" : output + (displaced && surface_words ? "/input-depth" : "/depth");
            const auto extent = draft.frame.extent;
            VkImageUsageFlags usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
            if (packed) {
                usage |= VK_IMAGE_USAGE_SAMPLED_BIT;
            }
            plan.resources.emplace_back(output, PassImage{{extent, format, usage}});
            VkImageUsageFlags depth_usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
            if (displaced && (capture_depth || decode)) {
                depth_usage |= VK_IMAGE_USAGE_SAMPLED_BIT;
            }
            plan.resources.emplace_back(
                depth, PassImage{{extent, VK_FORMAT_D32_SFLOAT, depth_usage, VK_IMAGE_ASPECT_DEPTH_BIT}});
            PassGraphics pass;
            pass.source = patch_shader;
            pass.vertex = wave ? "bfOceanWaveVertex" : "bfOceanBaseVertex";
            pass.fragment = kind == Patch::coverage ? "bfOceanBasePixel" : "bfOceanWavePixel";
            pass.extent = extent;
            pass.state.colors = {{format}};
            pass.colors = {{output, "", VK_ATTACHMENT_LOAD_OP_CLEAR, {}}};
            pass.state.depth_format = VK_FORMAT_D32_SFLOAT;
            pass.state.depth_test = true;
            pass.state.depth_write = true;
            if (displaced) {
                // 主视图带模板，海面只需要相同像素的 D32 分量。单独保存写后深度供水线提取。
                static const PassSource copy{"bf/ocean/view-depth",
                    std::make_shared<const std::string>(bf_programs().files.at("depth_capture.hlsl"))};
                PassGraphics initial;
                initial.source = copy;
                initial.vertex = "oceanDepthVertex";
                initial.fragment = "oceanDepthPixel";
                initial.extent = extent;
                initial.state.depth_format = VK_FORMAT_D32_SFLOAT;
                initial.state.depth_test = true;
                initial.state.depth_write = true;
                initial.state.depth_compare = VK_COMPARE_OP_ALWAYS;
                initial.depth = PassDepth{depth, VK_ATTACHMENT_LOAD_OP_CLEAR, 0};
                initial.bindings = {{0, 0, draft.prefix + "/depth"}};
                initial.draws.emplace_back();
                plan.passes.emplace_back(depth + "/initial", std::move(initial));
            }
            pass.depth = PassDepth{depth, displaced ? VK_ATTACHMENT_LOAD_OP_LOAD : VK_ATTACHMENT_LOAD_OP_CLEAR, 0};
            pass.bindings = {{0, 0, grid}, {0, 1, topology}, {0, 6, instances}, {0, 7, offsets}, {0, 8, view_buffer}};
            if (wave) {
                pass.bindings.push_back({0, 9, tree.leaves + "/root"});
                pass.bindings.push_back({0, 10, levels});
                pass.bindings.push_back({0, 11, tree.leaves + "/wave-sampler"});
                pass.bindings.push_back({0, 12, output + "/scale"});
            }
            if (displaced || kind == Patch::shore) {
                if (coarse) {
                    if (!displaced) {
                        pass.source = {"bf/ocean/coarse-mask",
                            std::make_shared<const std::string>("#define BF_COARSE_MASK 1\n" + *patch_shader.text)};
                        pass.vertex = "bfOceanMaskVertex";
                        pass.fragment = "bfOceanMaskPixel";
                    }
                } else {
                    pass.vertex = "bfOceanShoreVertex";
                }
                for (const auto &[binding, suffix] : std::array<std::pair<unsigned, const char *>, 5>{
                         {{13, "/indirection"}, {14, "/height"}, {15, "/point"}, {16, "/linear"}, {17, "/shore"}}}) {
                    if (coarse && binding != 15) {
                        pass.bindings.push_back({0, binding, tree.leaves + suffix});
                    }
                    if (!coarse || (displaced && coastal)) {
                        pass.bindings.push_back({0, binding + 24, tree.leaves + "/terrain" + suffix});
                    }
                }
            }
            if (displaced || kind == Patch::overlap_wave) {
                const unsigned active = displaced ? mask : 1u;
                const unsigned sample_slopes = !displaced || !slopes ? 0u
                    : foam_sources                                   ? 6u
                    : foam_field                                     ? 5u
                    : coastal                                        ? 4u
                    : sample_material                                ? 3u
                    : cascade_surface                                ? 2u
                                                                     : 1u;
                const auto add_attachment = [&](std::string_view label) {
                    if (packed) {
                        return;
                    }
                    const auto key = draft.prefix + std::string(bf_output_suffix(label));
                    plan.resources.emplace_back(key,
                        PassImage{
                            {extent, format, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT}});
                    pass.state.colors.push_back({format});
                    pass.colors.push_back({key, "", VK_ATTACHMENT_LOAD_OP_CLEAR, {}});
                };
                if (sample_slopes) {
                    add_attachment("bf_ocean_cascade_slopes");
                    pass.bindings.push_back({0, 23, tree.leaves + "/normal-sampler"});
                    if (cascade_surface) {
                        add_attachment("bf_ocean_cascade_surface");
                        pass.bindings.push_back({0, 28, draft.prefix + "/bf/ocean/cb1"});
                        if (sample_material) {
                            add_attachment("bf_ocean_foam_controls");
                            add_attachment("bf_ocean_detail_samples");
                            if (coastal) {
                                add_attachment("bf_ocean_coastal_weights");
                                if (foam_field) {
                                    add_attachment("bf_ocean_foam_field");
                                    if (foam_sources) {
                                        add_attachment("bf_ocean_foam_sources");
                                        pass.bindings.push_back({0, 42, tree.leaves + "/colour/indirection"});
                                        pass.bindings.push_back({0, 43, tree.leaves + "/colour/atlas"});
                                        pass.bindings.push_back({0, 44, tree.leaves + "/colour/point"});
                                        pass.bindings.push_back({0, 45, tree.leaves + "/colour/params"});
                                    }
                                }
                            }
                            // 41f098c0 的等级码 19 在独立观察中选择修正为零的三线性重复采样。
                            pass.bindings.push_back({0, 29, tree.leaves + "/wave-sampler"});
                            for (unsigned i = 0; i < material_images.size(); ++i) {
                                pass.bindings.push_back({0, 32 + i, material_images[i]});
                            }
                        }
                    }
                }
                pass.source = {std::format("bf/ocean/shore-wave-{}-{}-{}-{}", active, overlap, coarse, sample_slopes),
                    std::make_shared<const std::string>(
                        std::format(
                            "#define BF_WAVE_MASK {}\n#define BF_WAVE_OVERLAP {}\n#define BF_COARSE_MASK {}\n#define BF_CASCADE_SLOPES {}\n",
                            active,
                            int(overlap),
                            int(coarse),
                            sample_slopes) +
                        *patch_shader.text)};
                pass.vertex = displaced ? "bfOceanShoreWaveVertex" : "bfOceanOverlapVertex";
                pass.fragment = displaced ? "bfOceanShoreWavePixel" : "bfOceanWavePixel";
                pass.bindings.push_back({0, 9, tree.leaves + "/root"});
                pass.bindings.push_back({0, 11, tree.leaves + "/wave-sampler"});
                for (unsigned slot = 0; slot < 4; ++slot) {
                    if (active & (1u << slot)) {
                        pass.bindings.push_back({0, 18 + slot, slot_levels[slot]});
                        if (sample_slopes) {
                            pass.bindings.push_back({0, 24 + slot, normal_levels[slot]});
                        }
                    }
                }
                const auto values = std::as_bytes(std::span(wave_constants));
                plan.resources.emplace_back(output + "/scales",
                    PassBuffer{
                        values.size(), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, {values.begin(), values.end()}, false},
                    true);
                pass.bindings.push_back({0, 22, output + "/scales"});
            }
            auto &draw = pass.draws.emplace_back();
            draw.count = 1536;
            draw.instances = capacity;
            draw.uploaded_instances = std::pair{tree.leaves, static_cast<unsigned>(sizeof(Node))};
            if (packed) {
                pass.source = {pass.source.name + "/packed",
                    std::make_shared<const std::string>("#define BF_OCEAN_PACKED 1\n" + *pass.source.text)};
            }
            plan.passes.push_back({output, std::move(pass)});
        };
        if (coverage) {
            draw_patch(draft.prefix + std::string(bf_output_suffix(coverage_label)), Patch::coverage);
        }
        if (shore || capture_mask) {
            draw_patch(draft.prefix + std::string(bf_output_suffix(coarse ? "bf_ocean_wave_mask" : "bf_ocean_shore")),
                Patch::shore);
        }
        if (sample_waves) {
            VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
            sampler.minFilter = sampler.magFilter = VK_FILTER_LINEAR;
            sampler.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
            sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
            sampler.maxLod = 15;
            plan.resources.emplace_back(tree.leaves + "/wave-sampler", sampler, true);
            if (slopes) {
                // s3 41f020c0 的等级码为 4，三轴重复，LOD 0..15。
                sampler.anisotropyEnable = VK_TRUE;
                sampler.maxAnisotropy = 4.f;
                plan.resources.emplace_back(tree.leaves + "/normal-sampler", sampler, true);
            }
        }
        for (unsigned slot = 0; slot < 4; ++slot) {
            const auto name = std::format("bf_ocean_displacement_{}", slot);
            const auto differential = std::format("bf_ocean_differential_{}", slot);
            const auto difference_mips = std::format("bf_ocean_differential_mips_{}", slot);
            const bool capture_difference_mips = std::ranges::contains(requested, difference_mips);
            const bool normal_map = slopes && (mask & (1u << slot));
            const bool derive = normal_map || capture_difference_mips || std::ranges::contains(requested, differential);
            const auto maximum = std::format("bf_ocean_max_displacement_{}", slot);
            const bool reduce = std::ranges::contains(requested, maximum);
            const auto mip_name = std::format("bf_ocean_displacement_mips_{}", slot);
            const bool mip_capture = std::ranges::contains(requested, mip_name);
            const bool sample = std::ranges::contains(requested, sample_name(slot));
            const bool use_slot = sample || (mask & (1u << slot));
            if (!use_slot && !mip_capture && !reduce && !derive && !std::ranges::contains(requested, name)) {
                continue;
            }
            const asset::ProviderPayload *packet = nullptr;
            std::array<std::uint32_t, 9> header{};
            for (const auto &candidate : draft.source->ocean_sources) {
                if (candidate &&
                    (candidate->format == "bf.ocean_tree" || candidate->format == "bf.ocean_height" ||
                        candidate->format == "bf.ocean_wave_mask" || candidate->format == "bf.ocean_colour")) {
                    continue;
                }
                if (!candidate || candidate->provider_id != "native" || candidate->format != "bf.ocean_spectrum" ||
                    candidate->version != 2 || candidate->bytes.size() < sizeof(header)) {
                    failure = {"bf_ocean_invalid", "Invalid BF ocean spectrum header"};
                    return false;
                }
                std::array<std::uint32_t, 9> fields;
                std::memcpy(fields.data(), candidate->bytes.data(), sizeof(fields));
                if (fields[0] != slot) {
                    continue;
                }
                if (packet) {
                    failure = {"bf_ocean_ambiguous", "Multiple BF ocean surfaces provide " + name};
                    return false;
                }
                packet = candidate.get();
                header = fields;
            }
            if (!packet) {
                failure = {"unsupported_content", "No enabled and resolved BF ocean spectrum for " + name};
                return false;
            }
            const auto n = header[1];
            const auto tile = std::bit_cast<float>(header[2]);
            if (!std::has_single_bit(n) || n < 16 || n > 512 || !std::isfinite(tile) || tile <= 0 ||
                !std::isfinite(1.f / tile) || packet->bytes.size() != sizeof(header) + 8ull * n * n) {
                failure = {"bf_ocean_invalid", "Invalid BF ocean spectrum dimensions"};
                return false;
            }
            const auto target = draft.prefix + std::string(bf_output_suffix(name));
            const auto params = target + "/params", initial = target + "/h0";
            const std::array<std::uint32_t, 4> constants{n, std::bit_cast<std::uint32_t>(1.f / tile), 0, 0};
            const auto bytes = std::as_bytes(std::span(constants));
            plan.resources.emplace_back(params,
                PassBuffer{bytes.size(), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, {bytes.begin(), bytes.end()}, false},
                true);
            const auto h0 = std::as_bytes(std::span(packet->bytes)).subspan(sizeof(header));
            const VkExtent2D extent{n, n};
            plan.resources.emplace_back(initial,
                PassImage{
                    {extent, VK_FORMAT_R32G32_SFLOAT, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT},
                    {{0, 0, 1, {h0.begin(), h0.end()}}}},
                true);
            const std::array<std::string, 3> axes{target + "/x", target + "/y", target + "/z"};
            for (const auto &axis : axes) {
                plan.resources.emplace_back(axis,
                    PassImage{
                        {extent, VK_FORMAT_R32G32_SFLOAT, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT}});
            }
            plan.resources.emplace_back(target,
                PassImage{{extent,
                    VK_FORMAT_R16G16B16A16_SFLOAT,
                    VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT}});
            static const PassSource program{
                "bf/ocean", std::make_shared<const std::string>(bf_programs().files.at("ocean.hlsl"))};
            plan.passes.push_back({target + "/dispersion",
                PassCompute{program,
                    "bfOceanDispersion",
                    {n / 16, n / 32 + 1, 1},
                    {{0, 0, params},
                        {0, 1, view_buffer},
                        {0, 2, initial},
                        {0, 3, axes[0], true},
                        {0, 4, axes[1], true},
                        {0, 5, axes[2], true}}}});
            // 5c7ea50 根据边长选组大小，先列后行，两次都在原图上变换，不乘归一化系数。
            const auto threads = n >= 128 ? 128 : n >= 64 ? 64 : 16;
            for (bool columns : {true, false}) {
                const auto label = std::format("bf/ocean/{}-{}", columns ? "columns" : "rows", threads);
                const auto defines = std::format(
                    "#define BF_WAVE_THREADS {}\n{}", threads, columns ? "#define BF_WAVE_COLUMNS 1\n" : "");
                const PassSource transform{label, std::make_shared<const std::string>(defines + *program.text)};
                for (const auto &axis : axes) {
                    plan.passes.push_back({axis + (columns ? "/columns" : "/rows"),
                        PassCompute{transform, "bfOceanTransform", {n, 1, 1}, {{0, 0, params}, {0, 6, axis}}}});
                }
            }
            plan.passes.push_back({target,
                PassCompute{program,
                    "bfOceanMerge",
                    {n / 16, n / 16, 1},
                    {{0, 7, axes[0]}, {0, 8, axes[1]}, {0, 9, axes[2]}, {0, 10, target, true}}}});
            if (mip_capture || use_slot) {
                append_ocean_levels(plan,
                    program,
                    target,
                    VK_FORMAT_R16G16B16A16_SFLOAT,
                    n,
                    mip_capture ? draft.prefix + std::string(bf_output_suffix(mip_name)) : std::string{});
            }
            if (use_slot) {
                const auto output = draft.prefix + std::string(bf_output_suffix(sample_name(slot)));
                const float horizontal = -std::bit_cast<float>(header[8]);
                const float density = static_cast<float>(n) * (1.f / tile);
                if (!std::isfinite(horizontal) || !std::isfinite(density)) {
                    failure = {"bf_ocean_invalid", "Invalid BF ocean vertex scaling"};
                    return false;
                }
                const std::array<float, 4> scales{1.f / tile, density, horizontal, 0};
                wave_constants[slot] = scales;
                slot_levels[slot] = target + "/levels";
                if (sample) {
                    const auto payload = std::as_bytes(std::span(scales));
                    plan.resources.emplace_back(output + "/scale",
                        PassBuffer{payload.size(),
                            VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                            {payload.begin(), payload.end()},
                            false},
                        true);
                    draw_patch(output, Patch::slot, slot_levels[slot]);
                }
            }
            if (reduce) {
                const auto result = draft.prefix + std::string(bf_output_suffix(maximum));
                plan.resources.emplace_back(result,
                    PassBuffer{16, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT, {}, false});
                auto input = target;
                // 5c95e80..5c96132 每层边长减半，末层向读回缓冲区写入一个 float4。
                for (auto size = n / 2; size; size >>= 1) {
                    const auto level = std::format("{}/{}", result, size);
                    plan.resources.emplace_back(level,
                        PassImage{{{size, size},
                            VK_FORMAT_R32G32B32A32_SFLOAT,
                            VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT}});
                    const auto groups = (size + 7) / 8;
                    plan.passes.push_back({level,
                        PassCompute{program,
                            "bfOceanMaxDisplacement",
                            {groups, groups, 1},
                            {{0, 11, input}, {0, 16, level, true}, {0, 17, result, true}}}});
                    input = level;
                }
            }
            if (!derive) {
                continue;
            }
            const float half_life = std::bit_cast<float>(header[4]);
            const float threshold = std::bit_cast<float>(header[5]);
            const float divisor = std::bit_cast<float>(header[6]);
            const float scale = std::bit_cast<float>(header[7]);
            const float amplitude = std::bit_cast<float>(header[8]);
            if (header[3] > 1 || !(half_life > 0) || !std::isfinite(half_life) || !std::isfinite(threshold) ||
                !std::isfinite(divisor) || divisor == 0 ||
                (header[3] && (!std::isfinite(scale) || !std::isfinite(amplitude)))) {
                failure = {"bf_ocean_differential_invalid", "Invalid BF wave difference parameters"};
                return false;
            }
            // 5c98345..397 使用一秒衰减构造源项，历史项另用实际时间差。
            const float denominator = (1.f - std::pow(0.5f, 1.f / half_life)) * divisor;
            if (denominator == 0 || !std::isfinite(1.f / denominator)) {
                failure = {"bf_ocean_differential_invalid", "Invalid BF foam gain"};
                return false;
            }
            const float gain = 1.f / denominator;
            const auto output = draft.prefix + std::string(bf_output_suffix(differential));
            const auto history = output + "/history", decay = output + "/parameters";
            const auto size = static_cast<float>(n);
            const std::array<float, 8> rows{
                0.5f * (size / tile), threshold, gain, half_life, tile / size, scale, amplitude, 0};
            const auto packed = std::as_bytes(std::span(rows));
            plan.resources.emplace_back(decay,
                PassBuffer{packed.size(), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, {packed.begin(), packed.end()}, false},
                true);
            plan.resources.emplace_back(history,
                PassImage{{extent,
                    VK_FORMAT_R32G32_SFLOAT,
                    VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT}},
                false,
                ResourceLifetime::view_history);
            // 5c7cc12 为差分图选择格式 12h，量化发生在每批纹理写出时。
            plan.resources.emplace_back(output,
                PassImage{{extent,
                    VK_FORMAT_R8G8B8A8_UNORM,
                    VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT}});
            static const PassSource thick{"bf/ocean/thickness",
                std::make_shared<const std::string>("#define BF_WAVE_THICKNESS 1\n" + *program.text)};
            const auto &difference = header[3] ? thick : program;
            plan.passes.push_back({history,
                PassCompute{difference,
                    "bfOceanHistory",
                    {n / 8, n / 8, 1},
                    {{0, 0, params}, {0, 1, view_buffer}, {0, 11, target}, {0, 12, decay}, {0, 13, history}}}});
            plan.passes.push_back({output,
                PassCompute{difference,
                    "bfOceanDifference",
                    {n / 8, n / 8, 1},
                    {{0, 0, params}, {0, 11, target}, {0, 12, decay}, {0, 14, history}, {0, 15, output, true}}}});
            if (normal_map || capture_difference_mips) {
                normal_levels[slot] = output + "/levels";
                static const PassSource normal_program{"bf/ocean/differential",
                    std::make_shared<const std::string>("#define BF_OCEAN_DIFFERENTIAL 1\n" + *program.text)};
                append_ocean_levels(plan,
                    normal_program,
                    output,
                    VK_FORMAT_R8G8B8A8_UNORM,
                    n,
                    capture_difference_mips ? draft.prefix + std::string(bf_output_suffix(difference_mips))
                                            : std::string{});
            }
        }
        if (capture_overlap) {
            draw_patch(draft.prefix + std::string(bf_output_suffix("bf_ocean_overlap")), Patch::overlap_wave);
        }
        if (surface) {
            static const PassSource source{
                "bf/ocean/height", std::make_shared<const std::string>(bf_programs().files.at("ocean_height.hlsl"))};
            const auto tiles = draft.prefix + std::string(bf_output_suffix("bf_ocean_tiles"));
            if (surface_words) {
                draw_patch(words_key, Patch::packed);
            }
            if (classify) {
                const auto width = (draft.frame.extent.width + 31) / 32;
                const auto height = (draft.frame.extent.height + 15) / 16;
                plan.resources.emplace_back(tiles,
                    PassImage{{{width, height},
                        VK_FORMAT_R32_UINT,
                        VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT}});
                plan.passes.push_back({tiles,
                    PassCompute{
                        source, "classifyOceanTiles", {width, height, 1}, {{0, 7, words_key}, {0, 9, tiles, true}}}});
            }
            // 八个中间附件只供显式捕获，水线在正常绘制中直接读取整数表面。
            if (!surface_words || std::ranges::any_of(requested, [](const auto &label) {
                return label == "bf_ocean_shore_wave" || label == "bf_ocean_cascade_slopes" ||
                    label == "bf_ocean_cascade_surface" || label == "bf_ocean_foam_controls" ||
                    label == "bf_ocean_detail_samples" || label == "bf_ocean_coastal_weights" ||
                    label == "bf_ocean_foam_field" || label == "bf_ocean_foam_sources";
            })) {
                draw_patch(wave_key, Patch::displaced);
            }
            if (buckets || decode || compose) {
                tree.height_projection = words_key + "/projection";
                plan.resources.emplace_back(
                    tree.height_projection, PassBuffer{8 * 16, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT});
                model.draft.result.execution.frame_inputs.push_back(tree.height_projection);
            }
            if (decode) {
                const auto size = draft.frame.extent;
                PassCompute surface_decode{source,
                    "decodeOceanSurface",
                    {(size.width + 7) / 8, (size.height + 7) / 8, 1},
                    {{0, 1, wave_key + "/depth"},
                        {0, 2, tree.height_projection},
                        {0, 7, words_key},
                        {0, 10, tiles},
                        {0, 11, draft.prefix + "/depth"}}};
                const auto target =
                    [&](PassCompute &pass, unsigned binding, std::string_view label, bool sampled = false) {
                    const auto key = draft.prefix + std::string(bf_output_suffix(label));
                    VkImageUsageFlags usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
                    if (sampled) {
                        usage |= VK_IMAGE_USAGE_SAMPLED_BIT;
                    }
                    plan.resources.emplace_back(key, PassImage{{size, VK_FORMAT_R32G32B32A32_SFLOAT, usage}});
                    pass.bindings.push_back({0, binding, key, true});
                    return key;
                };
                const auto normals = target(surface_decode, 12, "bf_ocean_normal_roughness", distort || capture_sun);
                const auto color = target(surface_decode, 13, "bf_ocean_linear_color", distort);
                const auto rays = target(surface_decode, 14, "bf_ocean_refraction", distort || capture_sun);
                plan.passes.emplace_back(words_key + "/decode", std::move(surface_decode));
                if (capture_sun) {
                    static const PassSource light_source{"bf/ocean/sun", [] {
                        const auto bundle = bf_programs();
                        auto text = std::make_shared<std::string>(bundle.files.at("response.hlsl"));
                        text->append("\n")
                            .append(bundle.files.at("directional.hlsl"))
                            .append("\n")
                            .append(bundle.files.at("ocean_lighting.hlsl"));
                        return text;
                    }()};
                    const auto root = draft.prefix + "/bf";
                    PassCompute light{light_source,
                        "evaluateOceanSun",
                        {(size.width + 7) / 8, (size.height + 7) / 8, 1},
                        {{0, 0, wave_key + "/depth"},
                            {0, 1, normals},
                            {0, 2, rays},
                            {0, 6, root + "/sun"},
                            {0, 18, root + "/shadow-map"},
                            {0, 19, root + "/comparison"},
                            {0, 20, root + "/shadow-view"}}};
                    target(light, 3, "bf_ocean_sun_specular");
                    target(light, 4, "bf_ocean_sun_diffuse");
                    plan.passes.emplace_back(words_key + "/sun", std::move(light));
                }
                if (distort) {
                    // 6273249、6274148、6275aa7..adb、6276856。t7 与分块光照共用预积分表。
                    const auto integral = draft.prefix + "/bf/preintegrated-fg";
                    PassCompute lookup{source,
                        "sampleOceanRefraction",
                        {(size.width + 7) / 8, (size.height + 7) / 8, 1},
                        {{0, 1, wave_key + "/depth"},
                            {0, 2, tree.height_projection},
                            {0, 11, draft.prefix + "/depth"},
                            {0, 15, rays},
                            {0, 16, draft.prefix + "/hdr"},
                            {0, 17, integral + "/sampler"},
                            {0, 21, integral},
                            {0, 22, normals},
                            {0, 23, color}}};
                    target(lookup, 18, "bf_ocean_refraction_uv");
                    target(lookup, 19, "bf_ocean_refracted_hdr");
                    target(lookup, 24, "bf_ocean_reflection_fg");
                    target(lookup, 25, "bf_ocean_transmitted_hdr");
                    if (capture_sky) {
                        static const PassSource sky_source{"bf/ocean/distant", [] {
                            const auto bundle = bf_programs();
                            auto text = std::make_shared<std::string>("#define BF_OCEAN_SKY 1\n");
                            text->append(bundle.files.at("cube.hlsl"))
                                .append("\n")
                                .append(bundle.files.at("ocean_height.hlsl"));
                            return text;
                        }()};
                        lookup.source = sky_source;
                        lookup.bindings.push_back({0, 26, draft.prefix + "/bf/reflection-cube"});
                        target(lookup, 27, "bf_ocean_sky_sample");
                    }
                    plan.passes.emplace_back(words_key + "/refract", std::move(lookup));
                }
            }
            if (buckets) {
                const auto output = draft.prefix + std::string(bf_output_suffix("bf_ocean_height_buckets"));
                const auto counts = draft.prefix + std::string(bf_output_suffix("bf_ocean_side_counts"));
                plan.resources.emplace_back(counts,
                    PassBuffer{3 * sizeof(std::uint32_t),
                        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                        {},
                        false});
                plan.resources.emplace_back(output,
                    PassBuffer{
                        2048 * 8, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT, {}, false});
                const auto extent = draft.frame.extent;
                plan.passes.push_back({output + "/clear",
                    PassCompute{source, "clearOceanBuckets", {8, 1, 1}, {{0, 0, output, true}, {0, 8, counts, true}}}});
                plan.passes.push_back({output + "/extract",
                    PassCompute{source,
                        "extractOceanBuckets",
                        {(extent.width + 7) / 8, (extent.height + 7) / 8, 1},
                        {{0, 0, output},
                            {0, 1, wave_key + "/depth"},
                            {0, 2, tree.height_projection},
                            {0, 7, words_key},
                            {0, 8, counts},
                            {0, 10, tiles}}}});
                plan.passes.push_back(
                    {output + "/scan", PassCompute{source, "scanOceanBuckets", {1, 1, 1}, {{0, 0, output}}}});
                if (boundary) {
                    const auto heights_key = draft.prefix + std::string(bf_output_suffix("bf_ocean_boundary"));
                    plan.resources.emplace_back(heights_key,
                        PassBuffer{2049 * sizeof(std::uint32_t),
                            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                            {},
                            false});
                    plan.passes.push_back({heights_key,
                        PassCompute{source,
                            "resolveOceanBoundary",
                            {9, 1, 1},
                            {{0, 0, output},
                                {0, 1, wave_key + "/depth"},
                                {0, 2, tree.height_projection},
                                {0, 3, heights_key, true},
                                {0, 8, counts}}}});
                    if (screen_distance) {
                        const auto field = draft.prefix + std::string(bf_output_suffix("bf_ocean_screen_distance"));
                        plan.resources.emplace_back(field,
                            PassImage{{extent,
                                VK_FORMAT_R32G32B32A32_SFLOAT,
                                VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                                    VK_IMAGE_USAGE_SAMPLED_BIT}});
                        plan.passes.push_back({field,
                            PassCompute{source,
                                "projectOceanBoundary",
                                {(extent.width + 7) / 8, (extent.height + 7) / 8, 1},
                                {{0, 2, tree.height_projection},
                                    {0, 4, heights_key},
                                    {0, 5, field, true},
                                    {0, 6, output}}}});
                    }
                }
            }
        }
        return true;
    }
}
