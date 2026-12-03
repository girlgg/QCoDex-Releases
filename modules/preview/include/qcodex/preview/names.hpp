#pragma once
#include <qcodex/asset/source.hpp>

namespace qcodex::preview {
    /**
     * @brief 某完整 AssetRef 的显示名称与标签更新，不改变原始绑定标识。
     */
    struct SourceLabels {
        asset::AssetRef asset;
        std::string display_name;
        std::vector<asset::LabelName> labels;
        std::optional<std::uint32_t> lod;
        /// @brief 同一引用的多语言展示证据；只用于名称视图，不改变文档或 GPU 资源。
        std::optional<asset::DisplayNames> display_names;
    };
    /**
     * @brief 绑定词库快照身份的预览名称视图，独立于文档和 GPU 资源。
     */
    struct NameView {
        names::SnapshotState dictionary;
        std::vector<SourceLabels> sources;
    };
}
