#pragma once
#include <qcodex/serialization/binary.hpp>
#include <qcodex/asset/model.hpp>
#include <optional>
#include <variant>
#include <string_view>

namespace qcodex::asset_readers::ff25::native::geometry {
    /// @brief 解码附加法线基底，x 为弧度，y 为三角形使用的镜像符号。
    asset::Vec4 angular_frame(std::uint32_t word);

    /// @brief F0 通道的原始布局依据；字节偏移和 buffer 大小不依赖预览转换。
    struct ChannelProvenance {
        std::string rule;
        std::uint16_t surface_flags = 0;
        std::uint64_t header_offset = 0;
        std::optional<std::uint32_t> stream_offset;
        std::uint32_t declared_vertices = 0;
        std::uint64_t buffer_bytes = 0;
    };
    /**
     * @brief 已检查的原生通道及其实际状态；未解码通道不携带 values。
     * @note 生产流程为 decoded / unresolved 通道同时保存 provenance，CBOR 写出同步借用这些数据。
     */
    template<class T> struct NativeChannel {
        std::string state = "not_inspected";
        std::optional<std::string> reason;
        std::optional<ChannelProvenance> provenance;
        std::optional<std::vector<T>> values;
    };
    struct NativeVertexInputs {
        /**
         * @brief F0 头 0x40 指定的原始 64 位位置字；三轴各占 21 位，不是已解码 POSITION。
         * @note 缺省表示旧私有记录未保留此来源；仅要求原始位置的材质路径必须拒绝缺省，不能逆推。
         */
        std::optional<NativeChannel<std::uint64_t>> packed_positions;
        /**
         * @brief F0 头 0x78 指定的 skinned MAYHEM 原始逐顶点索引字，保留完整 u32。
         * @note 原生复制核只以低 16 位乘 16 索引动画 float4；高 16 位含义未核，不作权重解码。
         * 缺省表示旧记录或此表面未保留该来源，不能据此补零或放宽权重输入准入。
         */
        std::optional<NativeChannel<std::uint32_t>> packed_mayhem_index_words;
        /// @brief 静态引用的实例缓冲原字。低 18 位方向与两个 7 位系数共用，保留零哨兵。
        std::optional<NativeChannel<std::uint32_t>> packed_self_visibility;
        NativeChannel<std::uint32_t> primary_uv_words, packed_primary_qtangents, packed_colors;
        NativeChannel<asset::Vec2> secondary_uvs;
        NativeChannel<std::uint32_t> packed_secondary_normal;
        NativeChannel<asset::Vec2> multiple_secondary_uvs;
        std::uint8_t multiple_secondary_uv_stride = 0;
        NativeChannel<std::uint32_t> packed_multiple_secondary_normal;
        NativeChannel<asset::Vec2> multiple_secondary_uv1;
        NativeChannel<std::uint32_t> packed_multiple_secondary_normal1;
    };
    struct IndexIdentity {
        std::string provider, family, format_version, adapter_revision;
    };
    /// @brief 源索引的完整提供方、模型、LOD 和共享流身份，model_key / stream_key 保持 uint64。
    struct IndexOrigin {
        IndexIdentity identity;
        std::string reader_revision;
        std::uint64_t model_key = 0, lod = 0, lod_surface_index = 0;
        std::string shared_selection;
        serialization::Binary shared_row;
        std::string storage;
        std::uint64_t stream_key = 0;
    };
    struct IndexHashes {
        std::string surface_header, table_rows, lookup_words, packed_prefix, declared_packed_span;
    };
    /// @brief 显式预览映射保留重排后的表面与材质槽，不替换原始来源身份。
    struct PreviewMapping {
        std::uint32_t surface_index = 0;
        std::uint64_t material_slot = 0;
    };
    /// @brief 此私有字段区分缺省与显式 null；world rebase 对字段存在本身作出检查。
    struct PreviewMappingField {
        bool present = false;
        std::optional<PreviewMapping> value;
    };
    /// @brief 刚性蒙皮记录的实际步长及各 u16 字段坐标。
    struct RigidGroupEvidenceLayout {
        std::size_t size = 0;
        std::size_t joint = 0, reserved = 0, vertex_start = 0, vertex_count = 0;
        std::size_t triangle_start = 0, triangle_count = 0, meshlet_start = 0, meshlet_count = 0;
        bool operator==(const RigidGroupEvidenceLayout &) const = default;
    };
    /// @brief 资产几何缓冲中有序 meshlet 表项的步长和四个 u32 原始字段。
    struct MeshletEvidenceLayout {
        std::size_t size = 0, triangle_range = 0, remap_range = 0, packed_byte_offset = 0, packing_selector = 0;
        bool operator==(const MeshletEvidenceLayout &) const = default;
    };
    /// @brief 曲面量化坐标和 MAYHEM 顶点数据在已冻结曲面头内的字节偏移。
    struct SurfaceEvidenceOffsets {
        std::size_t position_scale = 0, mayhem_indices = 0;
        std::array<std::size_t, 3> center{}, half_size{};
        bool operator==(const SurfaceEvidenceOffsets &) const = default;
    };
    /// @brief 源索引生成时绑定的曲面头和共享缓冲坐标。大小及偏移均以字节计。
    struct IndexEvidenceLayout {
        std::size_t surface_size = 0;
        std::size_t flags = 0, vertex_count = 0, triangle_count = 0, meshlet_count = 0, index_byte_count = 0;
        std::size_t position_offset = 0, remap_offset = 0, meshlet_offset = 0, index_bits_offset = 0;
        std::size_t shared_size = 0, resident_slot = 0, stream_key = 0, buffer_byte_count = 0;
        std::size_t uv_offset = 0, frame_offset = 0, self_visibility_offset = 0, color_offset = 0,
                    secondary_uv_offset = 0;
        std::size_t secondary_frame_offset = 0, normal_transform_0_offset = 0, normal_transform_1_offset = 0;
        std::size_t uv_set_count = 0;
        std::size_t rigid_count = 0;
        RigidGroupEvidenceLayout rigid;
        MeshletEvidenceLayout meshlet;
        /// @brief 缺省沿用早期 ff25.mesh/1 的通道坐标。
        std::optional<SurfaceEvidenceOffsets> surface_offsets;
        bool operator==(const IndexEvidenceLayout &) const = default;
    };
    struct UnresolvedIndices {
        std::string state = "unresolved", issue;
        /// @brief 原始顶点通道仍可保留其坐标；此字段不授权已解析索引的路径。
        std::optional<IndexEvidenceLayout> source_layout;
    };
    /// @brief 经原始页、查找表、哈希和实际三角形核验的源索引证据。
    struct ParsedIndices {
        std::string state = "source_parsed";
        IndexOrigin origin;
        std::uint32_t surface_index = 0, source_material_slot = 0, preview_material_base = 0;
        serialization::Binary surface_header;
        std::uint64_t buffer_bytes = 0;
        serialization::Binary table_rows, lookup_words, packed_prefix;
        std::array<std::uint32_t, 3> native_to_preview{0, 2, 1};
        IndexHashes hashes;
        PreviewMappingField preview_mapping;
        /// @brief 缺省表示采用固定坐标的既有 ff25.mesh/1 载荷。
        std::optional<IndexEvidenceLayout> source_layout;
    };
    using SourceIndices = std::variant<UnresolvedIndices, ParsedIndices>;
    /** @brief 普通模型预览明确创建的新实例上下文，与原始几何字段分别冻结。
     * @note source_model 表示实际交付给预览的原始模型坐标；绘制放置仍由现有模型变换提供。
     * 该策略不是原游戏实体或帧的观测记录，不提供物理 UOB bank/index。
     */
    struct PreviewInstanceContext {
        std::string policy, coordinate_frame;
        std::uint64_t model_key = 0, lod = 0;
        std::array<std::uint32_t, 3> native_to_preview{};
        bool operator==(const PreviewInstanceContext &) const = default;
    };
    /// @brief ff25.mesh/1 私有生产记录；原始三组字节仍写为 CBOR byte string。
    struct MeshSnapshot {
        serialization::Binary header, shared_row, rigid_records;
        NativeVertexInputs native_vertex_inputs;
        std::optional<std::vector<std::uint16_t>> reference_pose_auxiliary;
        SourceIndices native_indices;
        bool static_reference_geometry = false;
        /// @brief 仅实际普通模型预览准备时生成；原始读取、导出及旧载荷不补造此上下文。
        std::optional<PreviewInstanceContext> preview_instance;
        /**
         * @brief 0x1403 的原 half2 形变因子字节，范围由 header +0x7c / +0x38 保留。
         * @note 缺省表示旧载荷或未读取此分支；不等同空因子，不授予动态变形能力。
         */
        std::optional<serialization::Binary> reference_pose_deformation_factors;
    };
    namespace channel_wire {
        /// @brief 同步 CBOR 写出期间借用通道数据，不拥有或延长来源寿命。
        struct State {
            std::string_view state;
        };
        struct Absent {
            std::string_view state;
            const ChannelProvenance *provenance;
        };
        struct Unresolved {
            std::string_view state, reason;
            const ChannelProvenance *provenance;
        };
        template<class T> struct Decoded {
            std::string_view state;
            const ChannelProvenance *provenance;
            const std::vector<T> *values;
        };
    }

}

template<> struct glz::meta<qcodex::asset_readers::ff25::native::geometry::IndexEvidenceLayout> {
    static constexpr bool requires_key(std::string_view key, bool) {
        return key != "surface_offsets";
    }
    static constexpr bool skip_if(const auto &value, std::string_view, const glz::meta_context &) {
        if constexpr (requires { value.has_value(); }) {
            return !value;
        }
        return false;
    }
};
template<> struct glz::meta<qcodex::asset_readers::ff25::native::geometry::UnresolvedIndices> {
    static constexpr bool requires_key(std::string_view key, bool) {
        return key != "source_layout";
    }
    static constexpr bool skip_if(const auto &value, std::string_view, const glz::meta_context &) {
        if constexpr (requires { value.has_value(); }) {
            return !value;
        }
        return false;
    }
};
template<> struct glz::meta<qcodex::asset_readers::ff25::native::geometry::MeshSnapshot> {
    static constexpr bool requires_key(std::string_view key, bool) {
        return key != "preview_instance" && key != "reference_pose_deformation_factors";
    }
};
template<> struct glz::meta<qcodex::asset_readers::ff25::native::geometry::NativeVertexInputs> {
    // 新增来源字段可在旧ff25.mesh/1中缺省；其它既有字段仍遵守严格读取。
    static constexpr bool requires_key(std::string_view key, bool) {
        return key != "packed_self_visibility" && key != "packed_positions" && key != "packed_mayhem_index_words";
    }
};

template<class T> struct glz::to<glz::CBOR, qcodex::asset_readers::ff25::native::geometry::NativeChannel<T>> {
    template<auto Options> static void op(const auto &value, auto &context, auto &buffer, auto &index) {
        namespace wire = qcodex::asset_readers::ff25::native::geometry::channel_wire;
        if ((value.values || value.reason) && !value.provenance) {
            context.error = glz::error_code::syntax_error;
            return;
        }
        if (value.values) {
            glz::serialize<glz::CBOR>::op<Options>(
                wire::Decoded<T>{value.state, &*value.provenance, &*value.values}, context, buffer, index);
        } else if (value.reason) {
            glz::serialize<glz::CBOR>::op<Options>(
                wire::Unresolved{value.state, *value.reason, &*value.provenance}, context, buffer, index);
        } else if (value.provenance) {
            glz::serialize<glz::CBOR>::op<Options>(
                wire::Absent{value.state, &*value.provenance}, context, buffer, index);
        } else {
            glz::serialize<glz::CBOR>::op<Options>(wire::State{value.state}, context, buffer, index);
        }
    }
};

template<> struct glz::from<glz::CBOR, qcodex::asset_readers::ff25::native::geometry::PreviewMappingField> {
    template<auto Options> static void op(auto &value, auto &context, auto &it, auto end) {
        value.present = true;
        glz::parse<glz::CBOR>::op<Options>(value.value, context, it, end);
    }
};
template<> struct glz::meta<qcodex::asset_readers::ff25::native::geometry::SourceIndices> {
    // 两种记录均为 map，按既有 state 字段判别，避免宽松读取误选首个类型。
    static constexpr std::string_view tag = "state";
    static constexpr auto ids = std::array{"unresolved", "source_parsed"};
};
template<> struct glz::meta<qcodex::asset_readers::ff25::native::geometry::ParsedIndices> {
    using T = qcodex::asset_readers::ff25::native::geometry::ParsedIndices;
    static constexpr auto value = glz::object("state",
        &T::state,
        "origin",
        &T::origin,
        "surface_index",
        &T::surface_index,
        "source_material_slot",
        &T::source_material_slot,
        "preview_material_base",
        &T::preview_material_base,
        "surface_header",
        &T::surface_header,
        "buffer_bytes",
        &T::buffer_bytes,
        "table_rows",
        &T::table_rows,
        "lookup_words",
        &T::lookup_words,
        "packed_prefix",
        &T::packed_prefix,
        "native_to_preview",
        &T::native_to_preview,
        "hashes",
        &T::hashes,
        "preview_mapping",
        &T::preview_mapping,
        "source_layout",
        &T::source_layout);
    static constexpr bool requires_key(std::string_view key, bool) {
        return key != "preview_mapping" && key != "source_layout";
    }
};
template<> struct glz::to<glz::CBOR, qcodex::asset_readers::ff25::native::geometry::ParsedIndices> {
    template<auto Options> static void op(const auto &value, auto &context, auto &buffer, auto &index) {
        if (!glz::cbor_detail::encode_arg(context,
                glz::cbor::major::map,
                12 + std::size_t(value.preview_mapping.present) + std::size_t(value.source_layout.has_value()),
                buffer,
                index)) {
            return;
        }
        const auto field = [&](std::string_view key, const auto &item) {
            glz::serialize<glz::CBOR>::op<Options>(key, context, buffer, index);
            glz::serialize<glz::CBOR>::op<Options>(item, context, buffer, index);
        };
        field("state", value.state);
        field("origin", value.origin);
        field("surface_index", value.surface_index);
        field("source_material_slot", value.source_material_slot);
        field("preview_material_base", value.preview_material_base);
        field("surface_header", value.surface_header);
        field("buffer_bytes", value.buffer_bytes);
        field("table_rows", value.table_rows);
        field("lookup_words", value.lookup_words);
        field("packed_prefix", value.packed_prefix);
        field("native_to_preview", value.native_to_preview);
        field("hashes", value.hashes);
        if (value.preview_mapping.present) {
            field("preview_mapping", value.preview_mapping.value);
        }
        if (value.source_layout) {
            field("source_layout", *value.source_layout);
        }
    }
};

template<> struct glz::meta<qcodex::asset_readers::ff25::native::geometry::ChannelProvenance> {
    static constexpr bool requires_key(std::string_view, bool) {
        return true;
    }
};
