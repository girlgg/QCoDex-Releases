#pragma once
#include "serialization/content.hpp"
#include <array>
#include <stop_token>
namespace qcodex::asset_readers::ff24::native {
    /** @brief kind7 的独立 blendshape 权重身份与原始帧优先 u16 值，不混入骨骼或 primary scalar 轨道。 */
    struct BlendShapeAnimation {
        Bytes header, identifier_bytes, sample_bytes;
        std::uint16_t last_frame = 0, declared_weights = 0;
        bool identifiers_present = false, samples_present = false;
        std::vector<std::uint32_t> identifiers;
        std::vector<std::uint16_t> samples;
    };
    /** @brief XModel+b0 描述符内的原始 8B weight→target 行，保留源顺序和全部阈值。 */
    struct BlendShapeMapping {
        std::uint16_t weight = 0, target = 0;
        float threshold = 0;
    };
    /** @brief 模型独立权重身份和原映射行；仅保留源字段，不执行目标转换或LOD策略。 */
    struct ModelBlendShapes {
        bool present = false;
        Bytes model_header, header, identifier_bytes, mapping_bytes;
        std::uint16_t targets = 0;
        std::vector<std::uint32_t> identifiers;
        std::vector<BlendShapeMapping> mappings;
    };
    /** @brief surface+D0 的原始 32B 控制声明及其共享数据范围。 */
    struct SurfaceBlendShapes {
        bool present = false, controls_present = false;
        Bytes header, control_bytes;
        std::uint32_t shared_offset = UINT32_MAX, shared_bytes = 0;
        std::uint16_t model_weights = 0, control_boundary = 0;
        std::array<std::uint16_t, 3> vertex_groups{};
        std::vector<std::uint16_t> controls;
    };
    /** @brief 读取原 kind7 声明；可空原槽独立保留，声明非零但缺正文时不伪造零值。 */
    bool read_blend_shape_animation(const serialization::Memory &,
        std::size_t header,
        BlendShapeAnimation &,
        diagnostics::Failure &,
        std::stop_token);
    /** @brief 沿 kind9+b0 的真实私有 24B 描述符读取完整身份、8B 映射原数组。 */
    bool read_model_blend_shapes(
        const serialization::Memory &, std::size_t header, ModelBlendShapes &, diagnostics::Failure &, std::stop_token);
    /** @brief 沿原 surface+D0 读取完整 32B 描述符和 +0 的 u16 控制成员，不把共享偏移当指针。 */
    bool read_surface_blend_shapes(const serialization::Memory &,
        std::size_t surface_header,
        SurfaceBlendShapes &,
        diagnostics::Failure &,
        std::stop_token);
    /** @brief 从调用方已实际解码的同一 surface.shared 正文复制声明字节范围，成功才发布原始载荷。
     * @param[in] shared 复用正常模型读取持有的 resident 或 streamed 解码正文；不另行读取来源。
     * @note 此函数只核验与保留原 UOB 输入，不输出形变顶点或解除几何限制。
     */
    bool read_surface_blend_shape_data(const SurfaceBlendShapes &, ByteSpan shared, Bytes &, diagnostics::Failure &);
}
