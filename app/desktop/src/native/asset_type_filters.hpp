#pragma once
#include <qcodex/asset/source.hpp>
#include <map>
#include <span>

namespace qcodex::preview {
    class Service;
}

namespace qcodex::desktop {
    /** @brief 资产筛选行。名称随语言变化，查询始终使用提供方类型 ID。 */
    struct AssetTypeChoice {
        std::string id, label;
        std::vector<std::string> types;
        std::vector<std::string> keywords;

        bool selected(std::span<const std::string> ids) const;
        bool matches(std::string_view folded_query) const;
    };

    std::string fold_type_search(std::string_view);

    /** @brief 从活动来源的预览绑定和目录摘要生成筛选选项与列表类型名称。 */
    class AssetTypeFilters final {
    public:
        void bind(const preview::Service &, const source::SourceContext *);
        void update(std::span<const asset::SourceTypeCount>, std::string_view language);

        std::span<const AssetTypeChoice> choices() const {
            return rows;
        }
        std::string_view label(std::string_view type_id, std::string_view fallback) const;
        /// @brief BF 等来源只浏览已归组的类型。FF 还允许查询无预览绑定的原生条目。
        void restrict_query(std::vector<std::string> &ids, bool &empty_types) const;

    private:
        struct Group {
            std::string_view id, label_key;
            std::vector<std::string> types;
        };
        bool browse_native = false;
        std::vector<Group> groups;
        std::vector<std::string> supported;
        std::vector<AssetTypeChoice> rows;
        std::map<std::string, std::string, std::less<>> labels;
    };
}
