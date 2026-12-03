#pragma once
#include <qcodex/sequence/project.hpp>

namespace qcodex::preview {
    /**
     * @brief 原生资产预览的完整来源引用。
     */
    struct AssetOrigin {
        asset::AssetRef asset;
        bool operator==(const AssetOrigin &) const = default;
    };
    /**
     * @brief 组装预览捕获的绑定、全部输入引用及选择配置。
     */
    struct CompositionOrigin {
        source::FormatIdentity identity;
        std::string registration;
        std::vector<asset::AssetRef> inputs;
        composition::ModelSource selection;
    };
    /**
     * @brief 编辑器预览捕获的项目 ID、修订与按值保存的工程快照。
     */
    struct EditorOrigin {
        source::FormatIdentity identity;
        std::string registration, project_id;
        std::uint64_t revision = 0;
        sequence::Project snapshot;
    };
    /**
     * @brief 原生资产、组装或编辑器预览的完整来源身份。
     */
    using Origin = std::variant<AssetOrigin, CompositionOrigin, EditorOrigin>;
}
