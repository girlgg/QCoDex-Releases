#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/serialization/json.hpp>
#include <deque>
#include <future>
#include <mutex>
#include <stop_token>

namespace qcodex::automation {
    using Value = glz::generic_sorted_u64;

    /** @brief 本地编辑器前端对外开放的具名动作。 */
    enum class Action {
        asset_search,
        preview_open,
        sequence_get,
        sequence_move_clip,
        sequence_undo,
        sequence_save
    };
    std::string_view name(Action action);
    std::optional<Action> action_named(std::string_view name);

    /** @brief 前端请求的 JSON 参数，与业务对象的转换由桌面边界负责。 */
    struct Request {
        Action action;
        Value::object_t parameters;
    };

    /** @brief 已执行动作的返回数据；失败时可同时带当前会话状态。 */
    struct Reply {
        Value result;
        diagnostics::Failure failure;
    };

    /** @brief 跨线程交付给唯一桌面会话的动作及完成通知。 */
    struct Call {
        Request request;
        std::stop_token stop;
        std::promise<Reply> reply;
    };

    /** @brief 连接前端后台线程和桌面循环；关闭时结清尚未消费的请求。 */
    class Channel final {
    public:
        /** @brief 排入一个真实异步编辑器请求，由桌面循环兑现结果。 */
        std::future<Reply> submit(Request request, std::stop_token stop = {});
        Reply invoke(Request request, std::stop_token stop = {});
        std::deque<Call> take();
        void close();

    private:
        std::mutex mutex;
        std::deque<Call> pending;
        bool closed = false;
    };

    const Value *field(const Value::object_t &object, std::string_view key);
    std::string_view string_field(const Value::object_t &object, std::string_view key);
    Reply failed(std::string code, std::string detail);
}
