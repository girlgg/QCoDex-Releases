#pragma once
#include "folder_dialog.hpp"
#include <qcodex/application/notification.hpp>
#include <qcodex/application/releases.hpp>
#include <qcodex/jobs/executor.hpp>
#include <qcodex/update/portable.hpp>

namespace qcodex::desktop {
    /** @brief 使用官方发布清单准备便携更新；启动更新器需要成功完成应用正常退出协商。 */
    class UpdatePane final {
    public:
        UpdatePane(jobs::Executor &, std::filesystem::path data_root, std::string version);
        /// @brief 首次打开检查发布清单；后续打开继续呈现现有操作及其结果。
        void check_on_first_open();
        /// @return 本帧是否请求通过工作台正常退出并安装已准备的版本。
        bool draw(std::string_view language);
        void poll();
        bool install_pending() const {
            return armed;
        }
        void cancel_install();
        bool commit_close(bool chinese, diagnostics::Failure &);

    private:
        enum class Phase {
            idle,
            checking,
            downloading,
            preparing,
            current,
            available,
            no_package,
            ready,
            failed,
            cancelled
        };
        struct Report {
            std::vector<application::ReleasePackage> releases;
            std::optional<application::ReleasePackage> prepared;
            bool missing_package = false;
        };
        void start(std::filesystem::path local, bool download);
        static const char *phase_text(Phase);

        update::Layout layout = update::installed_layout();
        std::filesystem::path data_root;
        std::string current;
        jobs::TaskScope requests;
        jobs::Task<Report> task;
        application::NotificationTask notice;
        std::shared_ptr<FolderDialog> archive;
        std::vector<application::ReleasePackage> releases;
        std::optional<application::ReleasePackage> selected;
        Phase phase = Phase::idle;
        diagnostics::Failure failure;
        bool armed = false;
    };
}
