#pragma once

#include <qcodex/asset_readers/iw_fastfile/model_data.hpp>

namespace qcodex::asset_readers::ff25::native::model_record {
    /// @brief 由原生模型读取器及原始资产页共享的根、LOD 和骨架布局。
    inline constexpr std::size_t root_size = 216, lod_size = 72, skeletal_size = 152;
    inline constexpr std::size_t materials = 136, lods = 144, skeletal_slot = 96;
    inline constexpr std::size_t parents = 80, identifiers = 120, identifier_width = 8;
    using iw_fastfile::SourceWord;
    inline constexpr iw_fastfile::SourceWord model_layout[] = {{"registered_asset_key", 0, 8, "u64 LE", true},
        {"name", 8, 8, "CString token", true},
        {"material_surface_count", 16, 2, "u16 LE"},
        {"lod_count", 18, 1, "u8"},
        {"buffer_count", 0x16, 2, "u16 LE"},
        {"flags_1e", 0x1e, 1, "u8", true, false, true},
        {"block_58", 0x58, 8, "bytes token", true},
        {"skeleton", skeletal_slot, 8, "skeletal record token", true},
        {"physics", 0x68, 8, "record token", true},
        {"scriptable", 0x70, 8, "scriptable token", true},
        {"character_collision_bounds", 0x78, 8, "charcollbounds token", true},
        {"packed_80", 0x80, 8, "record token", true},
        {"materials", materials, 8, "material[] token", true},
        {"lods", lods, 8, "LOD[72 B] token", true},
        {"array_98", 0x98, 8, "array token", true},
        {"buffer_records", 0xa8, 8, "array token", true},
        {"material_rows", 0xb0, 8, "record token", true},
        {"material_animation", 0xb8, 8, "materialanimation token", true},
        {"record_c0", 0xc0, 8, "record token", true},
        {"bounds", 0xc8, 8, "record token", true},
        {"record_d0", 0xd0, 8, "record token", true}};
    inline constexpr iw_fastfile::SourceWord model_lod_layout[] = {{"surface_set", 0, 8, "xmodelsurfs token", true},
        {"surf", 8, 8, "u64 LE", true},
        {"distance", 24, 4, "f32 LE"},
        {"surface_count", 28, 2, "u16 LE"},
        {"surface_start", 30, 2, "u16 LE"}};
    inline constexpr iw_fastfile::SourceWord skeletal_layout[] = {{"ordinary_bone_count", 0, 1, "u8"},
        {"root_count", 1, 1, "u8"},
        {"count_02", 2, 1, "u8", false, false, true},
        {"count_03", 3, 1, "u8", false, false, true},
        {"indexed_count", 4, 2, "u16 LE", false, false, true},
        {"extra_bone_count", 6, 2, "u16 LE"},
        {"parents", parents, 8, "u16[] token", true},
        {"local_rotations", 88, 8, "array token", true},
        {"local_translations", 96, 8, "array token", true},
        {"base_mat", 112, 8, "array token", true},
        {"bone_identifiers", identifiers, 8, "u64[] token", true}};
    inline constexpr iw_fastfile::ModelDataLayout layout{model_layout,
        model_lod_layout,
        skeletal_layout,
        materials,
        lods,
        skeletal_slot,
        parents,
        identifiers,
        88,
        96,
        112,
        10,
        7,
        identifier_width,
        std::nullopt,
        false};
}
