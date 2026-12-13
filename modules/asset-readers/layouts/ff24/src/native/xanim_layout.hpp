#pragma once
#include <qcodex/asset_readers/iw_fastfile/record_layout.hpp>
#include <array>

namespace qcodex::asset_readers::ff24::native::xanim_layout {
    enum class Child {
        bone_identifiers,
        notifications,
        delta_tracks,
        primary_channels,
        channel_mappings,
        frame_indices,
        secondary_identifiers,
        secondary_values,
        short_offsets,
        byte_offsets,
        channel_bitmap,
        stream_records
    };
    inline constexpr std::array<std::string_view, 12> children = {"bone_identifiers",
        "notifications",
        "delta_tracks",
        "primary_channels",
        "channel_mappings",
        "frame_indices",
        "secondary_identifiers",
        "secondary_values",
        "short_offsets",
        "byte_offsets",
        "channel_bitmap",
        "stream_records"};
    inline constexpr std::array<std::string_view, 9> channel_classes = {"channel_count_class_0",
        "channel_count_class_1",
        "channel_count_class_2",
        "channel_count_class_3",
        "channel_count_class_4",
        "channel_count_class_5",
        "channel_count_class_6",
        "channel_count_class_7",
        "channel_count_class_8"};
    inline constexpr std::array<std::string_view, 9> primary_partitions = {"partition_end_0",
        "partition_end_1",
        "partition_end_2",
        "partition_end_3",
        "partition_end_4",
        "partition_end_5",
        "partition_end_6",
        "partition_end_7",
        "partition_end_8"};
    inline constexpr std::array<std::string_view, 3> primary_children = {"words", "values", "samples"};
    inline constexpr std::array<std::string_view, 3> delta_children = {"translation", "rotation_2d", "rotation_3d"};
    inline constexpr std::array<std::string_view, 4> delta_values = {"value_0", "value_1", "value_2", "value_3"};
    inline constexpr std::array<std::string_view, 3> translation_mins = {"mins_x", "mins_y", "mins_z"};
    inline constexpr std::array<std::string_view, 3> translation_scale = {"scale_x", "scale_y", "scale_z"};

    /// @brief XAnim 根、包装及共享通知行的只读布局，随读取来源固定。
    struct Layout {
        iw_fastfile::RecordLayout root, notify, parameter, stream, delta, primary;
        iw_fastfile::RecordLayout delta_prefix, dynamic_translation, dynamic_rotation;
        std::array<iw_fastfile::RecordLayout, 3> constant_tracks;
        std::uint16_t byte_frame_limit = 0, constant_last_key_index = 0;
        std::uint8_t external_mask = 0;
        std::uint32_t script_parameter_tag = 0;
        std::size_t notify_alignment = 0, parameter_alignment = 0;

        /// @brief 返回帧索引编码的字节宽度。
        std::size_t frame_width(std::uint64_t frames) const {
            return frames < byte_frame_limit ? 1 : 2;
        }

        /// @brief 返回通道前缀后紧随的常量或动态定长描述；动态帧号在其后。
        const iw_fastfile::RecordLayout &track_body(std::size_t channel, bool animated) const {
            if (!animated) {
                return constant_tracks[channel];
            }
            return channel == 0 ? dynamic_translation : dynamic_rotation;
        }
    };
}
