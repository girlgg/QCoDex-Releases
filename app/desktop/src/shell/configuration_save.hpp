#pragma once
#include "localization/message.hpp"
#include <qcodex/settings/repository.hpp>
#include <qcodex/jobs/executor.hpp>
#include <QObject>
#include <QTimer>
#include <functional>

namespace qcodex::desktop {
    /**
     * @brief GUI 线程拥有的单节配置保存编排，三个偏好控制器共用。
     * @note 借用 Repository/Executor，二者须活到本对象销毁之后。后台仅持有值快照；GUI 回调受 QObject 寿命及代次保护。
     * 输入防抖为 300ms，失败保持 pending，retry 显式重试。flush 先结清在途发布，再同步保存最新修订；不承诺多文件事务。
     */
    class ConfigurationSave final : public QObject {
        Q_OBJECT
    public:
        ConfigurationSave(settings::Repository &, jobs::Executor &, std::function<settings::Section()> snapshot);
        ~ConfigurationSave() override;
        /// @brief 标记最新修改；schedule 为 false 时只留待提交或关闭保存。
        void changed(bool schedule = true);
        /// @brief 对已有待保存修订启动防抖，不增加修订。
        void schedule();
        void retry();
        /// @brief 不取消已提交写入；成功仅表示本节最新修订已发布，失败仍可重试。
        bool flush();
        bool saving() const {
            return active;
        }
        bool pending() const {
            return revision != written_revision;
        }
        UiText error() const {
            return error_text;
        }
    signals:
        void stateChanged();

    private:
        void start_save();
        void finish(const jobs::Outcome &, std::uint64_t revision);
        settings::Repository &repository;
        std::function<settings::Section()> snapshot;
        QTimer delay;
        UiText error_text;
        jobs::Task<void> task;
        std::uint64_t revision = 0, written_revision = 0, inflight_revision = 0, epoch = 0;
        bool active = false;
        jobs::TaskScope scope;
    };
}
