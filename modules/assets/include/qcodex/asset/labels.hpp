#pragma once
#include <qcodex/names/dictionary.hpp>
#include <compare>

namespace qcodex::asset {
    /**
     * @brief 显示标签所属的根、骨骼、材质或图像位置。
     */
    enum class LabelKind {
        root,
        bone,
        material,
        image
    };
    /**
     * @brief 显示标签目标的种类与稳定索引。
     */
    struct LabelTarget {
        LabelKind kind;
        std::uint32_t index = 0;
        auto operator<=>(const LabelTarget &) const = default;
    };
    /**
     * @brief 读取时标签的名称键和文件内基线证据。
     * @note 键规范化由提供方拥有，名称查询前先捕获文件内原始标签。
     */
    struct LabelBaseline {
        LabelTarget target;
        std::optional<names::Key> key;
        std::optional<std::string> value;
    };
    /**
     * @brief 目标显示名称的更新值，不修改原始键或骨骼绑定标识。
     */
    struct LabelName {
        LabelTarget target;
        std::optional<std::string> value;
    };
}
