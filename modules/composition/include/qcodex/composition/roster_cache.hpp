#pragma once
#include <qcodex/catalog/service.hpp>
#include <qcodex/composition/weapons.hpp>

namespace qcodex::composition {
    /// @brief 只用于列表展开的不可执行投影。没有来源收据，不能代替预览核验。
    struct BrowserRecord {
        asset::AssetRef root;
        std::string status;
        std::optional<WeaponEvidence> evidence;
        std::vector<Character> characters;
        CharacterCustomization customization;
        std::vector<Weapon> weapons;
        std::vector<AppearanceSlots> appearances;
        /// @brief 磁盘内相同候选表引用前面的槽序号，读页时展开，不影响外观自身选择与可用状态。
        std::vector<std::array<std::uint32_t, 2>> option_links;
        std::string error_code;
        localization::Text error;
    };
    using BrowserPage = std::vector<BrowserRecord>;
    /// @brief 按语言、资产名称、内部代号与原始键的优先级选择组装列表标题。
    std::string browser_name(const catalog::CatalogEntry &, std::string_view language);
    /// @brief 读取同组全部物理根，过滤重复皮肤，保留各根的定制、预览和导出上下文。
    bool read_browser_groups(const catalog::Service &,
        const source::SourceContext &,
        std::span<const catalog::CatalogEntry>,
        BrowserPage &,
        diagnostics::Failure &,
        std::stop_token);
    /// @brief 从目录读取一页浏览数据，不打开原生资源。
    bool read_browser_page(const catalog::Service &,
        const source::SourceContext &,
        std::span<const asset::AssetRef>,
        BrowserPage &,
        diagnostics::Failure &,
        std::stop_token);
    /** @brief 按冻结根读取已核验的关系。不支持持久化或证据过期时返回未命中，调用方继续原生读取。 */
    class RosterCache {
    public:
        RosterCache(const catalog::Service &,
            const catalog::ReadSession &,
            const asset::AssetRef &,
            std::string,
            std::stop_token,
            std::string model_type,
            std::string domain);
        bool restore(Characters &) const;
        bool restore(Weapons &) const;
        /// @brief 只缓存完成并核验过的关系。可重建缓存写入失败不改变原生读取结果。
        void remember(const Characters &, std::vector<asset::DisplayNameLookup> candidates = {}) const;
        void remember(const Weapons &) const;

    private:
        const catalog::Service &catalog;
        const catalog::ReadSession &view;
        const asset::AssetRef &root;
        std::string reader, model_type, domain;
        std::stop_token stop;
    };
}
