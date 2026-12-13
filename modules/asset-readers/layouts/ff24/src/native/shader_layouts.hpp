#pragma once

#include <qcodex/asset_readers/iw_fastfile/record_layout.hpp>
#include <array>

namespace qcodex::asset_readers::ff24::native {
    inline constexpr std::string_view compute_shader_children[] = {"name", "variant_10", "variant_18", "variants"};
    inline constexpr std::string_view library_shader_children[] = {"name", "payload", "records"};
    inline constexpr std::string_view shader_record_children[] = {"name", "payload"};
    inline constexpr std::string_view techset_children[] = {"techniques"};
    inline constexpr std::string_view shader_descriptor_children[] = {"name", "bytecode"};
    inline constexpr std::string_view technique_stages[] = {"vs", "hs", "ds", "ps"};
    inline constexpr std::string_view technique_arrays[] = {
        "pipeline_entries", "pipeline_defaults", "variant_rows", "arguments"};
    inline constexpr std::string_view technique_children[] = {
        "pipeline_entries", "pipeline_defaults", "vs", "hs", "ds", "ps", "variant_rows", "arguments"};

    /// @brief 已冻结的源描述符坐标，供后来消费私有材质证据的程序使用。
    struct ShaderCoordinates {
        std::size_t size = 0, key = 0, declared = 0, stream_key = 0;
        bool operator==(const ShaderCoordinates &) const = default;
    };
    inline constexpr ShaderCoordinates legacy_shader_coordinates{88, 0, 32, 48};

    /// @brief 已冻结的 technique 头坐标；组计数按原声明槽的顺序。
    struct TechniqueCoordinates {
        std::size_t size = 0, raster = 0, blend = 0;
        std::array<std::size_t, 6> argument_counts{};
        bool operator==(const TechniqueCoordinates &) const = default;
    };
    inline constexpr TechniqueCoordinates legacy_technique_coordinates{168, 136, 144, {104, 105, 106, 107, 108, 109}};

    /// @brief 来源快照中保存 TechSet 根的大小及前 64 个 technique 标记的位置。
    struct TechSetCoordinates {
        std::size_t size = 0, first_mask = 0;
        bool operator==(const TechSetCoordinates &) const = default;
    };
    inline constexpr TechSetCoordinates legacy_techset_coordinates{48, 24};

    /// @brief 独立计算／库着色器、私有子记录及其引用数组的盘面布局。
    struct ShaderLayouts {
        iw_fastfile::RecordLayout compute, library, compute_record, library_record, record_slot;
        std::size_t record_alignment = 0, pointer_table_alignment = 0, payload_alignment = 0;
        iw_fastfile::RecordLayout techset, technique_slot, technique, shader, wrapper;
        std::array<iw_fastfile::RecordLayout, 4> technique_rows;
        std::array<std::size_t, 4> technique_row_alignments{};
        std::size_t technique_alignment = 0, shader_alignment = 0, resident_alignment = 0, wrapper_alignment = 0;
        std::uint32_t resident_mask = 0;
        ShaderCoordinates shader_coordinates;
        TechniqueCoordinates technique_coordinates;
    };
}
