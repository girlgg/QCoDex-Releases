#pragma once
#include <filesystem>
#include <memory>
#include <string>

namespace qcodex::automation {
    class Channel;
}

namespace qcodex::python {
    /** @brief 在专用线程拥有编辑器内的 CPython 与交互上下文。 */
    class Host final {
    public:
        /** @brief channel 是借用依赖，须在销毁解释器前关闭并保持存活。 */
        Host(std::filesystem::path home, automation::Channel &channel);
        ~Host();

        /** @brief 交给解释器一行 UTF-8 输入。忙碌或启动失败时返回 false。 */
        bool submit(std::string line);
        /** @brief 在同一个解释器中运行用户选择的脚本。 */
        bool run_file(std::filesystem::path path);
        std::string take_output();
        bool busy() const;
        bool continuation() const;
        bool available() const;

    private:
        struct State;
        std::unique_ptr<State> state;
    };
}
