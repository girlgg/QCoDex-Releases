#pragma once
#include <qcodex/desktop/entry.hpp>

namespace qcodex::desktop {
    /** @brief SDL3 工作台在正常桌面入口下的会话；和 Runtime 同步协商关闭。 */
    class NativeSession final {
    public:
        static std::unique_ptr<NativeSession> open(
            const Services &, const SessionOptions &, std::function<bool()>, diagnostics::Failure &);
        ~NativeSession();
        NativeSession(const NativeSession &) = delete;
        NativeSession &operator=(const NativeSession &) = delete;
        int run(diagnostics::Failure &);
        bool prepare_exit();

    private:
        struct State;
        explicit NativeSession(std::unique_ptr<State>);
        std::unique_ptr<State> state;
    };
}
