#pragma once
#include <qcodex/desktop/entry.hpp>
#include <qcodex/composition/roster_cache.hpp>
#include <qcodex/composition/weapons.hpp>
#include <qcodex/preview/service.hpp>
#include <map>
#include <qcodex/application/composition.hpp>

namespace qcodex::desktop {
    /** @brief 读取当前目录中提供方声明的角色与武器定义，并准备完整选定组装。 */
    class AssemblyPane final {
    public:
        using Publish = std::function<bool(const source::Registration &, composition::ModelSource, diagnostics::Failure &)>;
        using Export = std::function<void(source::SourceContext, application::AssemblySelection)>;
        AssemblyPane(const Services &, Publish, Export);
        bool supports(const asset::AssetRef &) const;
        bool is_character(const asset::AssetRef &) const;
        void open(source::Registration, asset::AssetRef);
        void draw(std::string_view);
        void poll();
        /// @brief 词库提交后重读名称，只合并同一引用和皮肤身份的标签，不替换关系或预览。
        void refresh_names(const source::Registration *browser_source);
        /// @brief 在已打开的浏览器表格中绘制根条目，展开时直接显示当前页已有的子项。
        void draw_browser_row(const source::Registration &,
            const catalog::CatalogEntry &,
            std::string_view language,
            float height,
            const std::function<void()> &root_menu,
            const std::function<void(const asset::AssetRef &)> &open_part);
        /// @brief 仅发布与当前分页请求一同准备的浏览数据。
        void set_browser_rows(composition::BrowserPage, std::string_view language);
        void reset_browser();

    private:
        using Roster = std::variant<composition::Characters, composition::Weapons>;
        struct BrowserRoot {
            std::optional<Roster> roster;
            diagnostics::Failure error;
            std::map<std::string, composition::AppearanceSlots> attachments;
        };
        jobs::Task<Roster> start_read(const source::Registration &, const asset::AssetRef &, bool character);
        void prepare(composition::ModelSource);
        void prepare_browser(const source::Registration &, composition::ModelSource);
        void draw_characters(const composition::Characters &, std::string_view);
        void draw_weapons(const composition::Weapons &, std::string_view);
        void draw_browser_characters(const composition::Characters &,
            const source::Registration &,
            std::string_view language,
            float height,
            const std::function<void(const asset::AssetRef &)> &open_part);
        void draw_browser_weapons(const composition::Weapons &,
            const source::Registration &,
            BrowserRoot &,
            std::string_view language,
            float height,
            const std::function<void(const asset::AssetRef &)> &open_part);
        void draw_attachment_slots(const composition::WeaponAppearance &,
            const source::Registration &,
            const composition::AppearanceSlots &,
            std::string_view language,
            float height);
        Services services;
        Publish publish;
        Export export_model;
        jobs::TaskScope jobs;
        jobs::Task<Roster> reading;
        jobs::Task<Roster> naming;
        std::optional<asset::AssetRef> opened_ref;
        std::optional<source::Registration> registration;
        std::optional<Roster> standalone_roster;
        diagnostics::Failure failure;
        std::map<std::string, BrowserRoot> browser_rows;
        unsigned browser_selection = 0;
        static void merge_names(Roster &, const Roster &);
    };
}
