#pragma once

#include <qcodex/asset/model.hpp>
#include <qcodex/asset/material.hpp>
#include <qcodex/material/program_inputs.hpp>
#include <span>
#include <string_view>

namespace qcodex::asset_readers::model {
    /// @brief 由格式拥有者按实际层需求提取网格颜色和副坐标。
    using VertexInputsReader = bool (*)(const asset::MeshData &, material::VertexMaterialInputs &);

    /** @brief 提供方核验的基础表面输入，图像编号属于当前外观表。 */
    struct BasicMaterialInput {
        /// @brief 远景替身使用独立图集。尺寸第四项为每边视角数，中心为模型空间坐标。
        struct ViewAtlas {
            asset::Vec4 extent{};
            asset::Vec4 center{};
            std::uint32_t direction = 0, reflectance = 0, depth = 0;
            std::optional<std::uint32_t> contour;
        };
        std::optional<ViewAtlas> atlas;
        /// @brief 普通实例的空间分布。mapping.xy 为来源单位到 UV 的比例，zw 为偏移。
        struct ColorDistribution {
            float value = -1;
            asset::Vec4 mapping{};
            std::optional<std::uint32_t> image;
        };
        /// @brief 首层颜色表与原生噪声、方向、中心及增益参数。
        struct InstanceColor {
            ColorDistribution distribution;
            std::uint32_t palette = 0;
            asset::Vec4 controls{};
            asset::Vec3 center{}, gain{};
        };
        std::optional<InstanceColor> instance_color;
        /// @brief 只更新模板的几何使用提供方核验的状态，无需颜色图。
        std::optional<material::StateOverride> stencil_only;
        /// @brief 双图透射的第二张图，第一张沿用 color。
        std::optional<std::uint32_t> transmission_filter;
        std::uint32_t color = 0;
        std::optional<std::uint32_t> normal, tint_mask, coverage;
        /// @brief 相机与投影共用的首层辅助遮罩，平面按模型空间计算，区间模式使用曲线前两项。
        struct CoverageTransition {
            std::uint32_t image = 0;
            std::array<float, 4> plane{}, curve{};
            bool object_space = false, reverse = false, pulse = false, periodic = false;
        };
        std::optional<CoverageTransition> coverage_transition;
        /// @brief 单颜色附件的表面消光。吸收色与厚度独立于太阳投影的透射纹理。
        struct Extinction {
            std::optional<std::uint32_t> absorption, thickness;
            asset::Vec3 tint{};
            float density = 0, thickness_scale = 0;
            /// @brief 普通标量混合、逐通道双源、或显式采样已解析的不透明颜色。
            enum class Mode : std::uint32_t {
                scalar = 1,
                rgb,
                resolved,
                /// @brief 双源消光，反射可使用上一帧场景颜色。
                reflected_history
            };
            Mode mode = Mode::scalar;
        };
        std::optional<Extinction> extinction;
        /// @brief 半透明投影独立读取的 RGB 透射贴图和已解码的线性色调。
        std::optional<std::uint32_t> transmission;
        asset::Vec3 transmission_tint{};
        /// @brief 每层可选的漫反射散射长度图。单通道读取绿色，增益已包含编码比例。
        struct Diffusion {
            std::optional<std::uint32_t> image;
            float gain = 0;
            bool rgb = false;
            /// @brief 厚度图与距离图共用采样，零表示不评估背光。
            float thickness_gain = 0;
            /// @brief 掠射高光的线性权重。独立于散射距离，复用同一纹理采样。
            float sheen_gain = 0;
        };
        Diffusion diffusion;
        /// @brief 已核对的图形合成分支采用多重重要性采样。
        bool diffusion_mis = false;
        /// @brief 按归一化漫反射颜色调制散射长度。
        bool tint_distance = false;
        /// @brief 相机是否裁剪。投影单独使用遮罩时只准备纹理。
        bool camera_coverage = false;
        /// @brief 无着色透射的混合表面在消光和最终覆盖各应用一次权重。
        bool double_coverage = false;
        /// @brief 按原顺序执行的局部表面叠层。图像编号属于当前外观，空槽不参与采样。
        struct Layer {
            Diffusion diffusion;
            std::optional<std::uint32_t> color, normal, weight, mask;
            /// @brief 独立的渐变、细节遮罩和辐亮度通道。未启用时不产生贴图声明。
            std::optional<std::uint32_t> transition, detail_mask, emission;
            /// @brief 渐变宽度、指数和增益。缺少运行时进度时取零。
            asset::Vec3 transition_curve{};
            /// @brief 细节遮罩的旋转前坐标系数及偏移。
            asset::Vec4 detail_transform{1, 1, 0, 0};
            float detail_angle = 0;
            asset::Vec2 detail_curve{};
            asset::Vec3 emission_gain{};
            /// @brief 视差距离、视角指数与增益。零指数和单位增益不改变权重。
            asset::Vec3 view_response{0, 0, 1};
            bool packed_weight = false, screen_weight = false, pulse = false, separate_detail_uv = false;
            /// @brief 只影响颜色重映射的独立染色遮罩，不参与几何裁剪。
            std::optional<std::uint32_t> tint_mask;
            /// @brief 层遮罩在乘入权重前按严格大于 128/255 二值化。
            bool binary_mask = false;
            std::uint32_t reflectance_word = 0, normal_word = 0;
            asset::Vec3 tint{1, 1, 1};
            std::array<float, 4> tint_bias{};
            bool remap = false;
            asset::Vec2 scale{1, 1}, offset{};
            float angle = 0;
            /// @brief 颜色和 NOG 的独立操作，通道位 0/1/2 分别控制 XY、遮蔽、光泽。
            std::uint32_t color_mode = 0, normal_mode = 0, channels = 7;
            /// @brief 预览顶点中的分量下标，4 表示单位权重。保留源层选择，跳过空层不重排权重。
            std::uint32_t channel = 0;
            /// @brief 非零时按原始层号取独立 UV 和法线旋转，权重读取纹理原点。
            std::uint32_t surface_uv = 0;
            /// @brief 细节遮罩直接乘入权重，跳过曲线重映射。
            bool multiply_detail = false;
            bool nonlinear_tint = false, secondary_uv = false;
        };
        /// @brief 主 UV 上的线性 RGB 层权重，按原始层通道乘顶点色。
        std::optional<std::uint32_t> rgb_weight;
        std::vector<Layer> layers;
        /// @brief 已核实的 FF 层末法线重建和预通道权重覆盖。
        bool folded_normal = false, unit_coverage_weight = false;
        /// @brief 跳过局部灯列表，保留方向光和间接光。
        bool skip_local_lights = false;
        /// @brief 在层合成后用反射率分配漫反射和 RGB F0。
        bool split_reflectance = false;
        /// @brief 来源明确关闭首层色图时，组装无采样的白色介质分支。
        bool constant_base = false;
        /// @brief 以视线采样上半球图集时的线性辐射倍率，不使用表面受光。
        std::optional<float> sky_radiance;
        /// @brief 表面可消费的直接实例乘数。位 0 为基础色，位 1 为已有发光。
        std::uint32_t instance_response = 0;
        /// @brief 首层静态自发光图和线性 RGB 倍率。
        std::optional<std::uint32_t> emission;
        asset::Vec3 emission_gain{1.f, 1.f, 1.f};
        /// @brief 双面表面的背面法线处理。保留切线平面时仅翻转几何法线分量。
        enum class BackfaceNormal : std::uint32_t {
            unchanged,
            geometric,
            full
        };
        BackfaceNormal backface_normal = BackfaceNormal::unchanged;
        /// @brief 仅在覆盖或图层实际使用顶点权重时提供。
        VertexInputsReader read_vertex_inputs = nullptr;
        /// @brief 0 为含边界二值，1 为严格二值，2 为导数平滑响应，3 为连续红通道，4 为坐标钳制后的严格二值。
        std::uint32_t coverage_response = 0;
        asset::Vec2 scale{1, 1}, offset{};
        float angle = 0;
        /// @brief 线性染色增益，或启用 nonlinear_tint 时的原生归一化染色系数。
        asset::Vec3 tint{1, 1, 1};
        std::array<float, 4> tint_bias{};
        bool remap = false;
        std::uint32_t reflectance_word = 0, normal_word = 0;
        /// @brief 首层 NOG 光泽的增益、输入中心和输出中心，第四分量为启用标记。
        asset::Vec4 gloss_curve{};
        /// @brief 已核验前缀选择的短指数菲涅耳与匹配能量积分。
        bool short_fresnel = false;
        /// @brief 成对照明接口，0 未知，1 顶点照度与高光方向，2 插值一阶 RGB 球谐。
        std::uint32_t irradiance_interface = 0;
        /// @brief 方向型自遮蔽输入。四分量传方向与强度，五分量另带锥角控制量。
        std::uint32_t self_visibility_components = 0;
        bool nonlinear_tint = false;
        bool normal_expected = false, tint_mask_expected = false, two_sided = false;
        /// @brief 已核实同一表面的写深度预通道与只读等深主色，且剔除方向一致。
        bool paired_depth = false;
        /// @brief 方向光深度的已核验输入。空值表示不参与该投影。
        std::optional<asset::SunDepth> sun_depth;
        std::optional<material::BlendMode> blend;
        std::optional<material::DepthMode> depth;
        /// @brief 已识别但未进入基础预览的原生输入和绘制行为。
        std::vector<material::SupportIssue> issues;
    };

    /// @brief 检查任一启用层是否使用切线基。
    bool uses_basic_normal(const material::InstanceDesc &);
    /// @brief 同时撤销基础层与附加层的 NOG 需求，用于显式关闭或缺少切线基的表面。
    void disable_basic_normal(material::InstanceDesc &);

    /// @brief 普查只检查声明，预览必须验证真实二维图像载荷。
    enum class BasicImageInput {
        declarations,
        payload
    };
    /** @brief 共用基础功能组装；仅声明的候选只允许选择和编译程序，不可提交绘制。 */
    std::optional<asset::MaterialResolution> basic_material_preview(const BasicMaterialInput &,
        const asset::MaterialData &,
        std::span<const asset::MaterialImage>,
        BasicImageInput mode = BasicImageInput::payload);

    /** @brief 绑定网格自带主 UV 与切线基底，请求外的原生通道仍无来源。 */
    std::optional<asset::MaterialVertexPreparation> basic_material_vertices(const asset::MeshData &,
        std::uint32_t mesh_index,
        const material::InstanceDesc &,
        bool paired_depth,
        VertexInputsReader read_vertex_inputs,
        std::optional<asset::SunDepth> sun_depth);

    /// @brief 用重新解码的原生槽与当前图像重建局部表面。只有完整准备后才发布实例和网格变体。
    bool reprepare_basic_material(const std::optional<BasicMaterialInput> &,
        const asset::AppearanceData &,
        std::uint32_t index,
        const material::InstanceDesc &authored,
        asset::MeshView,
        const material::IProgramInputsResolver &,
        asset::MaterialPreview &,
        diagnostics::Failure &,
        std::stop_token);

    inline constexpr std::string_view basic_material_algorithm = "material.native_slot_preview";
}
