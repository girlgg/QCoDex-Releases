#pragma once
#include <qcodex/automation/channel.hpp>
#include <memory>

namespace qcodex::automation {
    /** @brief 当前 Windows 登录会话的本地自动化监听器，生命周期由桌面管理。 */
    class Pipe final {
    public:
        /** @brief 在后台监听；channel 须存活至监听器销毁。 */
        static std::unique_ptr<Pipe> listen(Channel &channel, diagnostics::Failure &failure);
        ~Pipe();

    private:
        struct State;
        explicit Pipe(std::unique_ptr<State> state);
        std::unique_ptr<State> state;
    };

    /** @brief 将一项具名操作送给已启用自动化的桌面。 */
    Reply send(const Request &request, std::stop_token stop = {});
}
