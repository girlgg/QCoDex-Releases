#pragma once
#include <qcodex/application/notification.hpp>
#include <qcodex/tasks/result.hpp>
#include <qcodex/preview/service.hpp>
#include <qcodex/jobs/executor.hpp>
#include <qcodex/preview/preparation.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <deque>
#include <functional>

namespace qcodex::desktop {
    using PreviewInput = preview::PreparationInput;
    struct PreviewLoadState;
    /// @brief GUI 拥有的预览控制；准备结果由 typed Task 的结算事件排队交付。
    class PreviewLoad {
    public:
        PreviewLoad() = default;
        void cancel() const;
        void close() const;
        jobs::TaskView task() const;

    private:
        friend class AssetLoader;
        explicit PreviewLoad(std::shared_ptr<PreviewLoadState> state) : state(std::move(state)) {}
        std::shared_ptr<PreviewLoadState> state;
    };
    class AssetLoader {
    public:
        AssetLoader(const preview::Service &, jobs::Executor &, QObject *context);
        ~AssetLoader();
        template<class T, class Work, class Completion>
        bool submit(const source::SourceContext &installation,
            preview::Request request,
            std::shared_ptr<application::Notification> observation,
            Work work,
            Completion completion,
            PreviewLoad &operation_output,
            diagnostics::Failure &operation_failure,
            const PreviewLoad &previous = {}) {
            Started started;
            if (!begin(
                    installation, std::move(request), std::move(observation), previous, started, operation_failure)) {
                return false;
            }
            const auto task = preparation.start<T>(started.session, std::move(work));
            attach(started.state, task.view(), [task, completion = std::move(completion)]() mutable {
                completion(task.get());
            });
            operation_output = PreviewLoad(std::move(started.state));
            return true;
        }
        void shutdown();

    private:
        struct Started {
            std::shared_ptr<PreviewLoadState> state;
            preview::Session session;
        };
        bool begin(const source::SourceContext &,
            preview::Request,
            std::shared_ptr<application::Notification>,
            const PreviewLoad &,
            Started &operation_output,
            diagnostics::Failure &operation_failure);
        void attach(const std::shared_ptr<PreviewLoadState> &, jobs::TaskView, std::function<void()>);
        void finish(const std::shared_ptr<PreviewLoadState> &);
        const preview::Service &previews;
        jobs::Executor &executor;
        preview::SourcePreparation preparation;

        QObject *gui_context;
        std::deque<std::shared_ptr<PreviewLoadState>> loads;
        std::vector<std::weak_ptr<PreviewLoadState>> states;
        bool closing = false;
    };
} // namespace qcodex::desktop
