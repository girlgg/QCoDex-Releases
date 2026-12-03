#pragma once
#include <QJsonObject>
#include <QJsonValue>
#include <qcodex/tasks/result.hpp>
#include <qcodex/jobs/task.hpp>
#include <stop_token>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>
namespace qcodex::desktop::script {
    struct Context {
        std::string request_id, task_id;
        std::stop_token stop;
    };
    /// @brief 脚本任务的普通状态事实；前端据此控制等待，不读取自己生成的 JSON。
    struct TaskStatus {
        std::string task_id, request_id, operation, status;
        bool terminal = false, cancel_requested = false;
    };
    // Protocol response: completed reports may accompany failure; pending is distinct
    // from success. Native/domain failures retain their full shared payload.
    struct [[nodiscard]] Result {
        bool ok = true;
        /// @brief 真实 Qt 反射与界面操作的值；业务生产者可另交付完整编码报告。
        QJsonValue value;
        /// @brief 所属生产者已编码的完整 JSON，只在实际 Qt 输出边界解析。
        std::optional<std::string> encoded_value;
        std::optional<TaskStatus> task_status;
        std::string code;
        localization::Text message;
        bool pending = false;
        std::optional<diagnostics::Failure> failure_value;
        Result() = default;
        Result(bool success,
            QJsonValue result = {},
            std::string error_code = {},
            localization::Text error_message = {},
            bool waiting = false)
            : ok(success), value(std::move(result)), code(std::move(error_code)), message(std::move(error_message)),
              pending(waiting) {
            if (!ok) {
                failure_value = diagnostics::Failure{code,
                    message,
                    code == "cancelled" ? diagnostics::FailureKind::cancelled : diagnostics::FailureKind::error};
            }
        }
        Result(diagnostics::Failure failure)
            : ok(false), code(failure.code), message(failure.message), failure_value(std::move(failure)) {}
        static Result encoded(bool success, std::string json) {
            Result result{success};
            result.encoded_value = std::move(json);
            return result;
        }
        static Result failure(std::string code, localization::Text message) {
            return {false, {}, std::move(code), std::move(message)};
        }
        static Result waiting(QJsonObject status = {}) {
            return {true, std::move(status), {}, {}, true};
        }
    };

    class Session final {
    public:
        using Execute = std::function<Result(const std::string &, const QJsonObject &, const Context &)>;
        using Cancel = std::function<std::optional<Result>(const std::string &, const QJsonObject &, const Context &)>;
        Session(Execute execute, Cancel cancel) : execute(std::move(execute)), cancellation_source(std::move(cancel)) {}
        ~Session() {
            cancel_all();
            poll_application();
        }
        Result submit(std::string name, QJsonObject parameters, std::string request = {});
        Result status(std::string_view) const;
        Result result(std::string_view) const;
        Result cancel(std::string_view);
        Result control(std::string_view, const QJsonObject &);
        void poll_application();
        void cancel_all();
        bool active() const;

    private:
        struct Task {
            std::string id, name, request;
            std::uint64_t sequence = 0;
            QJsonObject parameters;
            std::shared_ptr<const Result> last = std::make_shared<Result>();
            jobs::Promise<std::shared_ptr<const Result>> promise{
                [](const tasks::Result<std::shared_ptr<const Result>> &result) -> std::optional<diagnostics::Failure> {
                return result.value()->failure_value;
            }};
            bool terminal() const {
                return promise.task().ready();
            }
            Context context() const {
                return {request, id, promise.context().stop_token()};
            }
            Result snapshot() const;
        };
        Execute execute;
        Cancel cancellation_source;
        std::map<std::string, std::shared_ptr<Task>, std::less<>> tasks;
    };
} // namespace qcodex::desktop::script
