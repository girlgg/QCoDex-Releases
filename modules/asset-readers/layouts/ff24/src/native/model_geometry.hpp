#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/localization/message.hpp>
#include <glaze/core/meta.hpp>
#include "bytes.hpp"
#include "material_world_source.hpp"
#include <qcodex/asset/model.hpp>
#include <array>
#include <stop_token>
#include <string_view>
namespace qcodex::asset_readers::ff24::native {
    struct SurfaceBlendShapes;
    struct TriangleClusterLayout;
}
namespace qcodex::asset_readers::ff24::native::model_record {
    struct Layouts;
}
namespace qcodex::asset_readers::ff24::native::model_geometry {
    inline bool range(ByteSpan bytes,
        std::size_t at,
        std::size_t size,
        ByteSpan &operation_output,
        diagnostics::Failure &operation_failure) {
        if (at > bytes.size() || size > bytes.size() - at) {
            operation_failure = diagnostics::Failure{"invalid_content",
                localization::message("message.model-geometry.iw_ff24_model_range_exceeds_its_source")};
            return false;
        }
        operation_output = bytes.subspan(at, size);
        return true;
    }
    inline bool u16(
        ByteSpan b, std::size_t at, std::uint16_t &operation_output, diagnostics::Failure &operation_failure) {
        ByteSpan r;
        if (!range(b, at, 2, r, operation_failure)) {
            return false;
        }
        operation_output = std::uint16_t(r[0]) | (std::uint16_t(r[1]) << 8);
        return true;
    }
    bool f32(ByteSpan, std::size_t, float &operation_output, diagnostics::Failure &operation_failure);
    /// @brief 原生几何缓冲区的已核验来源；仅流式来源携带 key/source。
    struct SurfaceLocation {
        std::string storage;
        std::optional<std::string> key, source;
    };
    struct SurfaceBufferSource {
        Bytes info;
        std::string surface_set_key, decoded_sha256;
        SurfaceLocation location;
    };
    /// @brief 模型独立blend-shape描述与目标映射的完整原始字段，不投影尚未核验的顶点形变。
    struct BlendShapeSnapshot {
        Bytes header, identifiers, mappings;
    };
    /// @brief 模型scalar通道的原始声明和4B字数组；不解释尚未核验的顶点运算。
    struct ScalarChannelSnapshot {
        Bytes header, identifiers, values, matrix;
        bool identifiers_present = false, values_present = false, matrix_present = false;
    };
    /// @brief 模型原始头与 LOD 区间；无几何模型不写 material_handles 字段。
    struct ModelSnapshot {
        Bytes header, lods;
        std::optional<Bytes> material_handles;
        std::optional<BlendShapeSnapshot> blend_shapes;
        std::optional<ScalarChannelSnapshot> scalar_channels;
    };
    /// @brief 原 surface+D0 描述、u16 控制成员及真实 shared 范围；不冒充已解码的顶点位移。
    struct SurfaceBlendShapeSource {
        Bytes header, controls, shared_data;
    };
    /// @brief 表面快照生成时绑定的验收字段位置与范围，单位为字节。
    struct SurfaceSnapshotLayout {
        std::size_t surface_size = 0, flags = 0, vertices = 0, rigid_count = 0, rigid_size = 0;
        std::size_t rigid_joint = 0, rigid_vertices = 0;
        std::size_t color_offset = 0, skin_bytes = 0;
        std::array<std::size_t, 8> skin_counts{};
        std::size_t position_offset = 0, frame_offset = 0, position_scale = 0;
        std::array<std::size_t, 3> bounds_center{}, bounds_extent{};
        std::array<std::size_t, 6> extra_streams{};
        std::size_t blend_size = 0, blend_count = 0, blend_bytes = 0;
        std::size_t buffer_size = 0, buffer_bytes = 0;
    };

    /// @brief ff24.surface/1 私有记录；原始区间使用 CBOR byte string，供绑定与导出独立消费。
    struct SurfaceSnapshot {
        Bytes header, colors, rigid, influences;
        std::optional<SurfaceBufferSource> buffer_source;
        std::optional<SurfaceBlendShapeSource> blend_shapes;
        /// @brief 仅实际 World 预览合入该局部 mesh 时追加；不授予 Model2/v6 实例、缺流或 flags 权限。
        std::optional<std::string> world_material_policy;
        /// @brief 本次 World 调用单独冻结的原颜色缺流参考能力；不继承 Model2/v6 权限。
        std::optional<std::string> world_vertex_material_policy;
        /// @brief 独立 World v2 请求下保留的实际 N×8B packed position 原区间，旧/standalone 不创建。
        std::optional<Bytes> packed_positions;
        /// @brief 本表面实际文件行及原 World 完整来源；歧义时不发布该值。
        std::optional<WorldSurfaceSource> world_surface_source;
        /// @brief 该实际 Surface 的文件行映射缺口，保留给必需 Source31 消费者诊断。
        std::optional<std::string> world_surface_source_issue;
        /// @brief World 文件源读取保留的原 N×4B 10109 字；自身 programme 仍须独立权限/来源核验。
        std::optional<Bytes> packed_frames;
        /// @brief 仅新 World 文件 pose/frame 请求冻结的权限；旧 v2 位置请求不授予该列。
        std::optional<std::string> world_file_pose_policy;
        /// @brief 0x40 布局中经原始范围核验的第二套半精 UV，按表面顶点顺序保存。
        std::optional<Bytes> packed_secondary_uv;
        /// @brief 缺省表示旧记录使用发布时的固定布局。
        std::optional<SurfaceSnapshotLayout> source_layout;
    };
    /** @brief 从当前表面的原始半精流准备第二套 UV，只有顶点数及有限值均匹配时发布。 */
    bool secondary_material_uvs(const SurfaceSnapshot &source,
        std::size_t vertices,
        std::vector<asset::Vec2> &output,
        diagnostics::Failure &failure);
    bool decode_surface(ByteSpan header,
        const model_record::Layouts &layouts,
        const TriangleClusterLayout &clusters,
        ByteSpan buffer,
        ByteSpan rigid,
        std::optional<std::size_t> bones,
        ByteSpan buffer_info,
        std::uint64_t surface_key,
        const SurfaceLocation &location,
        std::string_view buffer_sha256,
        std::uint32_t surface,
        std::uint32_t material,
        asset::MeshData &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        const SurfaceBlendShapes *blend_shapes = nullptr,
        bool retain_packed_positions = false,
        bool retain_packed_frames = false,
        ByteSpan subdivision = {});
    /// @brief 借用表面读取冻结的布局，旧记录使用其原始坐标。
    const SurfaceSnapshotLayout &snapshot_layout(const SurfaceSnapshot &);
    // The same complete native intervals feed the reference-pose membership reader.
    bool mesh_record(
        const asset::MeshData &, SurfaceSnapshot &operation_output, diagnostics::Failure &operation_failure);
    /// @brief 按原生表面路径核验已解析的刚性或混合成员布局。
    bool validate_surface_skin_layout(std::uint16_t flags, diagnostics::Failure &);
    /** @brief 核验原生参考帧并发布完整原始蒙皮成员，不执行辅助骨骼或顶点程序。 */
    bool bind_reference(asset::ModelGeometry &, diagnostics::Failure &operation_failure, std::stop_token);
} // namespace qcodex::asset_readers::ff24::native::model_geometry

template<> struct glz::meta<qcodex::asset_readers::ff24::native::model_geometry::SurfaceSnapshot> {
    static constexpr bool requires_key(std::string_view, bool is_nullable) {
        return !is_nullable;
    }
};
