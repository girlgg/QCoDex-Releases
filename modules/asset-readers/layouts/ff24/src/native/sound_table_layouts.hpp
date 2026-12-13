#pragma once
#include <qcodex/asset_readers/iw_fastfile/record_layout.hpp>

namespace qcodex::asset_readers::ff24::native {
    inline constexpr std::string_view sound_name_children[] = {
        "string_08", "string_10", "string_18", "value_rows", "lookup_keys", "indices"};
    inline constexpr std::string_view sound_value_children[] = {"name", "names", "keys"};

    /// @brief 固定声音表、原位声道矩阵及曲面音效键的来源声明。
    struct SoundTableLayouts {
        struct Matrix {
            std::string field;
            std::size_t outputs = 0;
        };
        struct Array {
            std::string field;
            const iw_fastfile::RecordLayout *row = nullptr;
            std::size_t alignment = 0, asset_offset = 0;
            std::optional<std::uint32_t> target_kind;
            bool read_names = false;
        };
        struct Global {
            std::string name;
            iw_fastfile::RecordLayout root;
            std::vector<Array> arrays;
        };
        iw_fastfile::RecordLayout material_sfx, speaker_map, speaker_vector, speaker_coefficient;
        iw_fastfile::RecordLayout surface_info, surface_row, sound_event, master_preset;
        std::vector<Matrix> matrices;
        std::map<std::uint32_t, Global> globals;
        std::map<std::string, iw_fastfile::RecordLayout, std::less<>> global_rows;
        iw_fastfile::RecordLayout name_row, name_value, name_index, name_pointer, name_key;
        std::size_t name_array_alignment = 0, name_index_alignment = 0;

        const Global *global(std::uint32_t kind) const {
            const auto found = globals.find(kind);
            return found == globals.end() ? nullptr : &found->second;
        }
    };
}
