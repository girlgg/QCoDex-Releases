#pragma once

#include <qcodex/asset_readers/iw_fastfile/model_data.hpp>
#include <qcodex/asset_readers/iw_fastfile/record_layout.hpp>
#include <array>

namespace qcodex::asset_readers::ff24::native::model_record {
    enum class ModelChild {
        name,
        ordinary_weight_mask,
        scriptable,
        skeleton,
        physics,
        packed_88,
        materials,
        lods,
        array_a0,
        material_weights,
        record_b0,
        image_records,
        material_rows,
        material_animation,
        record_d8,
        record_e0
    };

    inline constexpr std::string_view model_children[] = {"name",
        "ordinary_weight_mask",
        "scriptable",
        "skeleton",
        "physics",
        "packed_88",
        "materials",
        "lods",
        "array_a0",
        "material_weights",
        "record_b0",
        "image_records",
        "material_rows",
        "material_animation",
        "record_d8",
        "record_e0"};
    inline constexpr std::string_view lod_children[] = {"surface_set"};
    inline constexpr std::string_view skeletal_children[] = {"indexed_u16",
        "indexed_12",
        "indexed_16",
        "indexed_u32",
        "record_28",
        "record_30",
        "array_38",
        "array_40",
        "parents",
        "local_rotations",
        "local_translations",
        "ordinary_u8",
        "base_mat",
        "bone_identifiers",
        "array_78"};
    inline constexpr std::string_view surface_set_children[] = {"surfaces", "shared_buffer"};
    inline constexpr std::string_view surface_children[] = {
        "shared_buffer", "rigid_groups", "subdivision", "rigid_bounds", "blend_shape"};
    inline constexpr std::string_view subdivision_children[] = {"facePoints", "edgePoints", "vertexPoints", "normals"};
    inline constexpr std::array<std::string_view, 8> skin_counts = {"skin_group_1_vertices",
        "skin_group_2_vertices",
        "skin_group_3_vertices",
        "skin_group_4_vertices",
        "skin_group_5_vertices",
        "skin_group_6_vertices",
        "skin_group_7_vertices",
        "skin_group_8_vertices"};
    inline constexpr std::array<std::string_view, 6> geometry_streams = {"position_offset",
        "uv_offset",
        "frame_offset",
        "cluster_lookup_offset",
        "cluster_table_offset",
        "index_bits_offset"};
    inline constexpr std::array<std::string_view, 6> extra_streams = {"stream_offset_0x5c",
        "stream_offset_0x60",
        "stream_offset_0x64",
        "stream_offset_0x68",
        "skin_offset",
        "auxiliary_stream_offset"};
    inline constexpr std::array<std::string_view, 3> bounds_center = {
        "bounds_center_x", "bounds_center_y", "bounds_center_z"};
    inline constexpr std::array<std::string_view, 3> bounds_extent = {
        "bounds_half_size_x", "bounds_half_size_y", "bounds_half_size_z"};
    inline constexpr std::array<std::string_view, 3> blend_vertex_counts = {
        "vertex_count_0", "vertex_count_1", "vertex_count_2"};

    /// @brief 模型资产根或骨架的阵列、嵌套记录或资产槽。
    struct ChildLayout {
        enum class Count {
            field,
            fixed,
            children,
            total
        };
        Count count = Count::fixed;
        std::size_t stride = 0, alignment_mask = 0, count_width = 0, fixed_count = 0;
        std::optional<std::uint32_t> kind;
        bool presence = false;
    };

    /// @brief FF24 模型读取及原始页共用的根、LOD、骨架和表面集布局。
    struct Layouts {
        iw_fastfile::RecordLayout model, lod, skeletal, base_matrix, surface_set;
        iw_fastfile::RecordLayout surface, buffer, rigid, subdivision, rigid_bounds, blend;
        iw_fastfile::ModelDataLayout projection{};
        std::map<std::string, ChildLayout, std::less<>> model_assets, skeleton_assets;
        std::uint32_t lod_surface_kind = 0;
        /// @brief 查找经过装入校验的骨架子体。
        const ChildLayout &skeleton_child(std::string_view field) const {
            return skeleton_assets.find(field)->second;
        }
        /// @brief 查找经过装入校验的模型子体。
        const ChildLayout &model_child(std::string_view field) const {
            return model_assets.find(field)->second;
        }
        std::size_t identifier_width = 0;
        std::uint8_t shared_external_mask = 0;
    };
}
