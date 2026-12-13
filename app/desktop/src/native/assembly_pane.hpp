#pragma once
#include <qcodex/desktop/entry.hpp>
#include <qcodex/composition/characters.hpp>
#include <qcodex/composition/weapons.hpp>
#include <qcodex/preview/service.hpp>
#include <map>

namespace qcodex::desktop {
    /** @brief 读取当前目录中提供方声明的角色与武器定义，并准备完整选定组装。 */
    class AssemblyPane final {
    public:
        using Publish = std::function<void(preview::Session)>;
        AssemblyPane(const Services &, Publish);
        bool supports(const asset::AssetRef &) const;
        bool is_character(const asset::AssetRef &) const;
        void open(source::Registration, asset::AssetRef);
        void draw(std::string_view);
        void poll();
        /// @brief 词库提交后重读名称，只合并同一引用和皮肤身份的标签，不替换关系或预览。
        void refresh_names(const source::Registration *browser_source);
        /// @brief 在已打开的浏览器表格中绘制根条目，展开时按冻结引用读取子项。
        void draw_browser_row(const source::Registration &,
            const catalog::CatalogEntry &,
            std::string_view language,
            float height,
            const std::function<void()> &root_menu,
            const std::function<void(const asset::AssetRef &)> &open_part);
        /// @brief 释放已离开当前页或引用已变化的组装读取。
        void retain_browser_rows(std::span<const catalog::CatalogEntry>);
        void reset_browser();
        const diagnostics::Failure &browser_failure() const {
            return browser_error;
        }

    private:
        using Roster = std::variant<composition::Characters, composition::Weapons>;
        struct OptionsRead {
            jobs::Task<composition::WeaponOptions> task;
            std::optional<composition::WeaponOptions> options;
            diagnostics::Failure error;
        };
        struct BrowserRoot {
            asset::AssetRef ref;
            jobs::Task<Roster> task;
            jobs::Task<Roster> naming;
            std::optional<Roster> roster;
            diagnostics::Failure error;
            std::map<std::string, OptionsRead> attachments;
            void cancel() const;
        };
        jobs::Task<Roster> start_read(const source::Registration &, const asset::AssetRef &, bool character);
        jobs::Task<preview::Session> start_preview(const source::Registration &, composition::ModelSource);
        void poll_preview(jobs::Task<preview::Session> &, diagnostics::Failure &);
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
            OptionsRead &,
            std::string_view language,
            float height);
        Services services;
        Publish publish;
        jobs::TaskScope jobs;
        jobs::Task<Roster> reading;
        jobs::Task<Roster> naming;
        std::optional<asset::AssetRef> opened_ref;
        jobs::Task<preview::Session> previewing;
        std::optional<source::Registration> registration;
        std::optional<Roster> standalone_roster;
        diagnostics::Failure failure;
        std::map<std::string, BrowserRoot> browser_rows;
        jobs::Task<preview::Session> browser_preview;
        diagnostics::Failure browser_error;
        unsigned browser_selection = 0;
        static void merge_names(Roster &, const Roster &);
    };
}
