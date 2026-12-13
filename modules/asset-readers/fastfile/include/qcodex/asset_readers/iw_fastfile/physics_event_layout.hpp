#pragma once

#include "record_layout.hpp"

namespace qcodex::asset_readers::iw_fastfile {
    /// @brief 原生物理声／视觉规则及其内嵌组。提供方保有各自的引用方式。
    struct PhysicsEventLayouts {
        RecordLayout root, graph, primary, secondary, sound_primary, sound_secondary, visual_primary, visual_secondary;
        std::size_t alignment = 0;
        std::uint32_t sound_target = 0, visual_target = 0;
        std::string sound_elapsed_label;

        /// @brief 返回本组对应的定长行布局。
        const RecordLayout &rows(bool visual, bool primary_group) const {
            if (visual) {
                return primary_group ? visual_primary : visual_secondary;
            }
            return primary_group ? sound_primary : sound_secondary;
        }
    };

    inline constexpr std::string_view event_graph_children[] = {"primary", "secondary"};

    /// @brief 读入并核验事件声明，返回用于冻结此版本的原始文本。
    bool read_physics_event_layouts(const std::filesystem::path &config,
        const std::filesystem::path &executable_directory,
        std::string_view filename,
        std::string &text,
        PhysicsEventLayouts &layouts,
        diagnostics::Failure &failure);
}
