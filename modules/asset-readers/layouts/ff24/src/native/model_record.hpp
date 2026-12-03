#pragma once

#include <qcodex/asset_readers/iw_fastfile/model_data.hpp>

namespace qcodex::asset_readers::ff24::native::model_record {
    /// @brief 由原生模型读取器及原始资产页共享的根、LOD 和骨架布局。
    inline constexpr std::size_t root_size = 232, lod_size = 72, skeletal_size = 128;
    inline constexpr std::size_t materials = 144, lods = 152, skeletal_slot = 112;
    inline constexpr std::size_t parents = 72, identifiers = 112, identifier_width = 4;
    using iw_fastfile::SourceWord;
    inline constexpr SourceWord model_layout[] = {{"registered_asset_key", 0, 8, "u64 LE", true},
        {"name", 8, 8, "CString token", true},
        {"material_surface_count", 16, 2, "u16 LE"},
        {"lod_count", 18, 1, "u8"},
        {"conditional_lod_floor_13", 0x13, 1, "u8"},
        {"image_count", 0x16, 2, "u16 LE"},
        {"count_18", 0x18, 1, "u8", false, false, true},
        {"flags_20", 0x20, 4, "u32 LE", true, false, true},
        {"scale_28", 0x28, 4, "f32 LE"},
        {"ordinary_weight_mask", 0x68, 8, "bytes token", true},
        {"skeleton", skeletal_slot, 8, "skeletal record token", true},
        {"physics", 0x78, 8, "record token", true},
        {"scriptable", 0x80, 8, "scriptable token", true},
        {"packed_88", 0x88, 8, "record token", true},
        {"materials", materials, 8, "material[] token", true},
        {"lods", lods, 8, "LOD[72 B] token", true},
        {"array_a0", 0xa0, 8, "array token", true},
        {"material_weights", 0xa8, 8, "f32[] token", true},
        {"record_b0", 0xb0, 8, "record token", true},
        {"image_records", 0xc0, 8, "array token", true},
        {"material_rows", 0xc8, 8, "record token", true},
        {"material_animation", 0xd0, 8, "materialanimation token", true},
        {"record_d8", 0xd8, 8, "record token", true},
        {"record_e0", 0xe0, 8, "record token", true}};
    inline constexpr SourceWord model_lod_layout[] = {{"surface_set", 0, 8, "xmodelsurfs token", true},
        {"surf", 8, 8, "u64 LE", true},
        {"distance_0", 16, 4, "f32 LE"},
        {"distance_1", 20, 4, "f32 LE"},
        {"distance_2", 24, 4, "f32 LE"},
        {"surface_count", 28, 2, "u16 LE"},
        {"surface_start", 30, 2, "u16 LE"}};
    inline constexpr SourceWord skeletal_layout[] = {{"ordinary_bone_count", 0, 1, "u8"},
        {"root_count", 1, 1, "u8"},
        {"count_02", 2, 1, "u8", false, false, true},
        {"count_03", 3, 1, "u8", false, false, true},
        {"indexed_count", 4, 2, "u16 LE", false, false, true},
        {"extra_bone_count", 6, 2, "u16 LE"},
        {"parents", parents, 8, "u16[] token", true},
        {"local_rotations", 80, 8, "array token", true},
        {"local_translations", 88, 8, "array token", true},
        {"base_mat", 104, 8, "array token", true},
        {"bone_identifiers", identifiers, 8, "u32[] token", true}};
    inline constexpr iw_fastfile::ModelDataLayout layout{model_layout,
        model_lod_layout,
        skeletal_layout,
        materials,
        lods,
        skeletal_slot,
        parents,
        identifiers,
        80,
        88,
        104,
        11,
        8,
        identifier_width,
        0xa8,
        true};
}
