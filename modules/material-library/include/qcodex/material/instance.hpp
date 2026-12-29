#pragma once
#include <qcodex/localization/message.hpp>
#include <qcodex/source/provider.hpp>
#include <cstdint>
#include <array>
#include <map>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace qcodex::material {
    using Value = std::variant<std::vector<float>, std::vector<std::uint32_t>, std::vector<std::int32_t>>;
    using Values = std::map<std::string, Value, std::less<>>;
    /**
     * @brief 声明纹理使用原生、sRGB 或 linear 视图。
     */
    enum class TextureView {
        native,
        srgb,
        linear
    };
    /**
     * @brief 声明纹理的二维、数组、三维或 cube 维度。
     */
    enum class TextureDimension {
        d2,
        d2_array,
        d3,
        cube
    };
    /**
     * @brief 采样器边缘、重复、镜像或不透明白色边界寻址方式。
     */
    enum class Address {
        clamp,
        repeat,
        mirror,
        border_white
    };
    /**
     * @brief 采样器最近点或线性滤波。
     */
    enum class Filter {
        nearest,
        linear
    };
    /**
     * @brief 完整且可比较的三轴寻址与分层滤波状态。
     */
    struct SamplerState {
        Address address_u, address_v, address_w;
        Filter min_filter, mag_filter, mip_filter;
        /// @brief 各向异性过滤上限。1 表示关闭。
        std::uint32_t max_anisotropy = 1;
        bool operator==(const SamplerState &) const = default;
    };
    /**
     * @brief 仅覆盖明确指定的寻址和滤波值。
     */
    struct SamplerOverride {
        std::optional<Address> address_u, address_v, address_w;
        std::optional<Filter> filter;
        bool operator==(const SamplerOverride &) const = default;
    };
    /**
     * @brief 材质声明图像索引及其可选视图 / sampler 覆盖。
     */
    struct TextureRef {
        std::uint32_t image = 0;
        std::optional<TextureView> view;
        SamplerOverride sampler;
        bool operator==(const TextureRef &) const = default;
    };
    /**
     * @brief 共享母材质显式声明的混合方式。
     */
    enum class BlendMode {
        opaque,
        masked,
        translucent,
        premultiplied,
        additive,
        scene_composite,
        accumulation
    };
    /**
     * @brief 材质深度禁用、只读或读写策略。
     */
    enum class DepthMode {
        disabled,
        read_only,
        read_write
    };
    /** @brief 相机深度光栅偏移，常量使用深度附件单位，斜率保留实际深度方向。 */
    struct CameraDepthBias {
        float bias_constant = 0, bias_slope = 0;
    };
    /**
     * @brief 共享深度 / 模板比较规则。
     */
    enum class Compare {
        never,
        less,
        equal,
        less_equal,
        greater,
        not_equal,
        greater_equal,
        always
    };
    /**
     * @brief 共享模板更新操作。
     */
    enum class StencilOp {
        keep,
        zero,
        replace,
        increment_clamp,
        decrement_clamp,
        invert,
        increment_wrap,
        decrement_wrap
    };
    /**
     * @brief 模板单面的比较与各路径操作。
     */
    struct StencilFace {
        Compare compare = Compare::always;
        StencilOp fail = StencilOp::keep, depth_fail = StencilOp::keep, pass = StencilOp::keep;
        bool operator==(const StencilFace &) const = default;
    };
    /**
     * @brief 模板读写掩码及正背面规则。
     */
    struct StencilState {
        std::uint32_t read_mask = 255, write_mask = 255;
        StencilFace front, back;
        bool operator==(const StencilState &) const = default;
    };
    /**
     * @brief 完整深度与可选模板状态。
     */
    struct DepthStencilState {
        bool depth_test = true, depth_write = true;
        Compare compare = Compare::less_equal;
        std::optional<StencilState> stencil;
        bool operator==(const DepthStencilState &) const = default;
    };
    /**
     * @brief 材质实例对共享渲染状态的明确覆盖，不修改原生资产。
     */
    struct StateOverride {
        std::optional<BlendMode> blend;
        std::optional<DepthMode> depth;
        std::optional<DepthStencilState> depth_stencil;
        std::optional<std::uint32_t> stencil_reference;
        std::optional<bool> two_sided;
        std::optional<float> alpha_cutoff;
        bool operator==(const StateOverride &) const = default;
    };
    /**
     * @brief 材质输入的完整格式与适配器修订身份。
     */
    struct SourceIdentity {
        source::FormatIdentity format;
        std::string adapter_revision;
        bool operator==(const SourceIdentity &) const = default;
    };
    /**
     * @brief 来源输入已核验或不可用的状态。
     * @note 仅描述当前文件记录可读性，与完整材质输入准备、几何来源、GPU resident 或原生执行资格分别判断。
     */
    enum class SourceStatus {
        validated,
        unavailable
    };
    /**
     * @brief 材质来源身份、私有输入格式及实际可用原因。
     */
    struct SourceRecord {
        SourceIdentity identity;
        std::string format;
        std::uint32_t version = 0;
        SourceStatus status = SourceStatus::unavailable;
        localization::Text reason;
    };
    /**
     * @brief 区分已有充分证据与近似预览匹配。
     */
    enum class MatchStatus {
        proven,
        approximate
    };
    /**
     * @brief 提供方程序识别身份及保留的证据 / 限制说明。
     * @note rule_id 为既有证据字段名，标识具体原生程序实现，不解释或执行匹配规则。
     */
    struct MatchInfo {
        std::string adapter, profile, rule_id;
        MatchStatus status = MatchStatus::proven;
        std::vector<localization::Text> evidence;
        std::vector<localization::Text> notes;
    };
    /**
     * @brief 预览基底构造的明确目标字段名。
     * @note 从几何得到的显式可编辑校准，不冒充原生逐实例朝向或捕获的游戏变换。
     */
    struct PreviewBasisFields {
        std::string anchor, axis_u, axis_v, axis_w;
        bool operator==(const PreviewBasisFields &) const = default;
    };
    /**
     * @brief 声明的基本体基底输入和轴符号，不覆盖来源原始几何。
     */
    struct PreviewBasisInput {
        std::array<float, 2> point{};
        std::array<float, 3> axis_signs{1, 1, 1};
        std::vector<PreviewBasisFields> outputs;
        bool paired_caps = false, duplicate_single = false;
        localization::Text note;
        bool operator==(const PreviewBasisInput &) const = default;
    };
    /**
     * @brief 算法 / program、声明纹理、参数与来源证据的完整实例描述。
     */
    struct InstanceDesc {
        /// @brief 具体本机算法及显式程序身份；label 只影响显示。
        std::string algorithm, program, label;
        std::map<std::string, TextureRef, std::less<>> textures;
        Values params;
        StateOverride state;
        std::optional<MatchInfo> matched;
        std::optional<SourceRecord> source_record;
        std::vector<PreviewBasisInput> preview_geometry;
    };
    /**
     * @brief 场景纹理表的强类型索引，不等同于原生资源键。
     * @note 场景 / 文档纹理身份，不是 VkImage 或设备缓存句柄。
     */
    struct SceneTextureId {
        std::uint32_t value = 0;
        bool operator==(const SceneTextureId &) const = default;
        auto operator<=>(const SceneTextureId &) const = default;
    };
}
