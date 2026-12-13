#pragma once
#include "folder_dialog.hpp"
#include <qcodex/application/names.hpp>
#include <qcodex/application/notification.hpp>
#include <qcodex/jobs/executor.hpp>
#include <array>
#include <qcodex/application/recovery.hpp>

namespace qcodex::desktop {
    /** @brief 词库面板持有分页游标，后台操作经应用层读取并发布词库。 */
    class DictionaryPane final {
    public:
        DictionaryPane(const names::DictionaryService &,
            jobs::Executor &,
            std::string language,
            const catalog::Service &,
            std::shared_ptr<render::DeviceCache>,
            std::filesystem::path,
            std::function<const source::SourceContext *()>);
        void draw();
        void poll();
        void set_language(std::string value) {
            language = std::move(value);
        }

    private:
        void perform(application::DictionaryRequest);
        void reload();
        void sync(names::SyncMode, std::optional<names::SyncReview> = {});
        void draw_sources();
        void draw_sync_review();
        void draw_entries();
        void draw_recovery();
        jobs::Executor &executor;
        const catalog::Service &catalog;
        std::shared_ptr<render::DeviceCache> programs;
        std::function<const source::SourceContext *()> installation;
        std::shared_ptr<recovery::Progress> progress;
        jobs::Task<application::RecoveryReport> recovery_task;
        application::NotificationTask recovery_notice;
        std::optional<application::RecoveryReport> recovered;
        bool gpu = true;
        int workers = 4, strategy = 1;
        std::array<char, 96> type_filter{};
        std::array<char, 33> suffix{};
        std::filesystem::path cache_root;
        void draw_rows();
        void draw_name(const names::Row &);
        std::string text(std::string_view) const;

        const names::DictionaryService &service;
        std::string language;
        jobs::TaskScope requests;
        jobs::Task<application::DictionaryResult> operation;
        application::NotificationTask notice;
        std::shared_ptr<FolderDialog> directory;
        std::optional<names::Browse> browse;
        std::optional<names::SyncReview> sync_review;
        names::SyncMode sync_mode = names::SyncMode::branch_csv;
        std::optional<names::Key> candidate_key;
        std::optional<std::vector<std::string>> candidates;
        std::vector<std::optional<std::string>> back;
        names::Query query{.filter = "conflicts"};
        std::array<char, 256> search{}, repository{}, branch{};
        std::array<char, 65> commit{};
        diagnostics::Failure failure;
        bool syncing_release = false;
        bool offer_csv = false;
        bool open_sync_review = false;
        bool loaded = false;
    };
}
