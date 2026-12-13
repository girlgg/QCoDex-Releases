#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/serialization/json.hpp>
#include <imgui.h>
#include <deque>

namespace qcodex::desktop {
    /** @brief 将脚本输入投递给本进程的实际 ImGui 事件队列。只使用工作台逻辑坐标。 */
    class ScriptInput final {
    public:
        using Value = glz::generic_sorted_u64;
        bool enqueue(std::string_view operation, const Value::object_t &, diagnostics::Failure &);
        void deliver();
        bool pending() const {
            return !events.empty();
        }

    private:
        struct Event {
            std::optional<ImVec2> pointer;
            std::optional<ImVec2> wheel;
            int button = -1;
            ImGuiKey key = ImGuiKey_None;
            ImGuiKeyChord modifiers = 0;
            bool pressed = false;
            std::string text;
        };
        std::deque<Event> events;
    };
}
