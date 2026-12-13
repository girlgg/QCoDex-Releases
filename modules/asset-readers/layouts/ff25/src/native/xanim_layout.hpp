#pragma once

#include <qcodex/asset_readers/iw_fastfile/record_layout.hpp>
#include <array>

namespace qcodex::asset_readers::ff25 {
    inline constexpr std::string_view animation_children[] = {
        "identifier_words", "records_60", "stream_records", "animation_payload", "auxiliary_78", "materials"};
    inline constexpr std::string_view animation_event_children[] = {"entries"};
    inline constexpr std::string_view animation_auxiliary_children[] = {"array_10", "array_18", "array_20", "array_28"};
    inline constexpr std::string_view animation_channel_counts[] = {"channel_count_class_0",
        "channel_count_class_1",
        "channel_count_class_2",
        "channel_count_class_3",
        "channel_count_class_4",
        "channel_count_class_5",
        "channel_count_class_6",
        "channel_count_class_7",
        "channel_count_class_8"};

    /// @brief FF25 XAnim 解包流槽表及流内记录。编码值保留原始元素类型。
    struct AnimationPayloadLayout {
        iw_fastfile::RecordLayout header, translation_range, static_translation, event, parameter, track;
        iw_fastfile::RecordLayout rotation_pair, rotation_quaternion, translation8, translation16;
        std::size_t compact_frame_maximum = 0, inline_key_limit = 0, multistream_key_minimum = 0;
        std::size_t directory_page_frames = 0, channel_alignment = 0, frame_table_alignment = 0;
        std::size_t bone_hash_alignment = 0, static_end_alignment = 0, static_trailing_bytes = 0;
    };

    /// @brief FF25 XAnim 根、标量布置和局部子结构的来源声明。
    struct AnimationLayout {
        iw_fastfile::RecordLayout root, scalars, identifier, event, parameter, stream, auxiliary, material;
        std::array<iw_fastfile::RecordLayout, 3> auxiliary_rows;
        std::array<std::size_t, 2> scalar_bases{};
        std::array<std::vector<iw_fastfile::SourceWord>, 2> root_words;
        std::uint32_t resident_mask = 0;
        AnimationPayloadLayout payload;
    };
}
