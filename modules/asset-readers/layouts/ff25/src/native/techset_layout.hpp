#pragma once

#include <qcodex/asset_readers/iw_fastfile/record_layout.hpp>
#include <array>

namespace qcodex::asset_readers::ff25 {
    inline constexpr std::string_view technique_children[] = {
        "vertex_shader", "pixel_shader", "slot_48", "slot_50", "slot_58", "array_08", "array_60", "array_80"};
    inline constexpr const char *technique_shader_stages[] = {"vs", "ps", "structural", "structural", "structural"};
    inline constexpr std::string_view compute_shader_children[] = {"group_10", "group_18", "groups"};
    inline constexpr std::string_view compute_group_children[] = {"field_00", "field_08", "field_10"};
    inline constexpr std::string_view library_shader_children[] = {"bytecode", "candidates"};
    inline constexpr std::string_view shader_bytecode_children[] = {"bytecode"};

    /// @brief TechSet 根、技术记录和着色器的来源布局。
    struct TechsetLayouts {
        iw_fastfile::RecordLayout root, compact, reference, technique, shader, shader_compact;
        iw_fastfile::RecordLayout shader_wrapper;
        iw_fastfile::RecordLayout compute, compute_group, compute_variant, library, library_candidate, record_slot;
        std::array<iw_fastfile::RecordLayout, 3> technique_arrays;
        std::uint32_t resident_mask = 0;
        std::size_t shader_alignment = 0;

        const iw_fastfile::RecordLayout *root_for_size(std::size_t size) const {
            return size == root.size ? &root : size == compact.size ? &compact : nullptr;
        }
        const iw_fastfile::RecordLayout *shader_for_size(std::size_t size) const {
            return size == shader.size ? &shader : size == shader_compact.size ? &shader_compact : nullptr;
        }
    };
}
