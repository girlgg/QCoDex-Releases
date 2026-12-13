#pragma once
#include <qcodex/python/host.hpp>
#include <qcodex/automation/channel.hpp>
#include "folder_dialog.hpp"
#include <array>

namespace qcodex::desktop {
    /** @brief 工作台的 Python 输入、输出和脚本选择，解释器由本会话持有。 */
    class PythonConsole final {
    public:
        void draw(automation::Channel &, std::string_view language);
        void close();

    private:
        std::unique_ptr<python::Host> host;
        std::shared_ptr<FolderDialog> script;
        std::string output;
        std::array<char, 16384> input{};
        bool focus_input = true;
    };
}
