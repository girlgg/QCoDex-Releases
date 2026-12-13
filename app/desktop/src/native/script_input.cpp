#include "script_input.hpp"
#include <qcodex/serialization/values.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace qcodex::desktop {
    namespace {
        using Value = ScriptInput::Value;
        const Value *field(const Value::object_t &object, std::string_view key) {
            const auto found = object.find(std::string(key));
            return found == object.end() ? nullptr : &found->second;
        }

        std::string_view string(const Value::object_t &object, std::string_view key) {
            const auto *value = field(object, key);
            return value && value->is_string() ? std::string_view(value->get<std::string>()) : std::string_view{};
        }

        std::optional<float> number(const Value *value) {
            if (!value) {
                return {};
            }
            if (value->is_double() && std::isfinite(value->get<double>()) &&
                std::abs(value->get<double>()) <= std::numeric_limits<float>::max()) {
                return static_cast<float>(value->get<double>());
            }
            if (value->is_int64()) {
                return static_cast<float>(value->get<std::int64_t>());
            }
            if (value->is_uint64()) {
                return static_cast<float>(value->get<std::uint64_t>());
            }
            return {};
        }

        std::optional<ImVec2> point(const Value *value) {
            if (!value || !value->is_object()) {
                return {};
            }
            const auto &object = value->get<Value::object_t>();
            const auto x = number(field(object, "x"));
            const auto y = number(field(object, "y"));
            return x && y ? std::optional<ImVec2>{{*x, *y}} : std::nullopt;
        }

        ImGuiKey key(std::string_view token) {
            if (token.size() == 1) {
                const auto character = token.front();
                if (character >= 'A' && character <= 'Z') {
                    return static_cast<ImGuiKey>(ImGuiKey_A + character - 'A');
                }
                if (character >= '0' && character <= '9') {
                    return static_cast<ImGuiKey>(ImGuiKey_0 + character - '0');
                }
            }
            constexpr std::array<std::pair<std::string_view, ImGuiKey>, 14> keys{{{"Escape", ImGuiKey_Escape},
                {"Esc", ImGuiKey_Escape},
                {"Enter", ImGuiKey_Enter},
                {"Return", ImGuiKey_Enter},
                {"Tab", ImGuiKey_Tab},
                {"Space", ImGuiKey_Space},
                {"Left", ImGuiKey_LeftArrow},
                {"Right", ImGuiKey_RightArrow},
                {"Up", ImGuiKey_UpArrow},
                {"Down", ImGuiKey_DownArrow},
                {"Home", ImGuiKey_Home},
                {"End", ImGuiKey_End},
                {"Backspace", ImGuiKey_Backspace},
                {"Delete", ImGuiKey_Delete}}};
            const auto found = std::ranges::find_if(keys, [token](const auto &entry) {
                return entry.first == token;
            });
            return found == keys.end() ? ImGuiKey_None : found->second;
        }

        ImGuiKeyChord modifier(std::string_view token) {
            if (token == "Ctrl") {
                return ImGuiMod_Ctrl;
            }
            if (token == "Shift") {
                return ImGuiMod_Shift;
            }
            if (token == "Alt") {
                return ImGuiMod_Alt;
            }
            if (token == "Meta") {
                return ImGuiMod_Super;
            }
            return 0;
        }
    }

    bool ScriptInput::enqueue(
        std::string_view operation, const Value::object_t &fields, diagnostics::Failure &failure) {
        if (operation == "input") {
            const auto *text = field(fields, "text");
            const auto *replace = field(fields, "replace");
            if (text && text->is_string() && (!replace || replace->is_boolean())) {
                if (!replace || replace->get<bool>()) {
                    events.push_back({.key = ImGuiKey_A, .modifiers = ImGuiMod_Ctrl, .pressed = true});
                    events.push_back({.key = ImGuiKey_A, .modifiers = ImGuiMod_Ctrl});
                }
                events.push_back({.text = text->get<std::string>()});
                return true;
            }
        } else if (operation == "wheel") {
            const auto x = number(field(fields, "x")).value_or(0);
            const auto y = number(field(fields, "y")).value_or(0);
            events.push_back({.wheel = ImVec2{x / 120.0F, y / 120.0F}});
            return true;
        } else if (operation == "key") {
            auto token = string(fields, "key");
            ImGuiKeyChord modifiers = 0;
            auto separator = token.find('+');
            while (separator != token.npos) {
                const auto bit = modifier(token.substr(0, separator));
                if (!bit) {
                    break;
                }
                modifiers |= bit;
                token.remove_prefix(separator + 1);
                separator = token.find('+');
            }
            const auto selected = key(token);
            const auto phase = string(fields, "phase");
            if (selected != ImGuiKey_None && (phase.empty() || phase == "press" || phase == "release")) {
                if (phase != "release") {
                    events.push_back({.key = selected, .modifiers = modifiers, .pressed = true});
                }
                if (phase != "press") {
                    events.push_back({.key = selected, .modifiers = modifiers});
                }
                return true;
            }
        } else {
            const auto name = string(fields, "button");
            const int button = name.empty() || name == "left" ? ImGuiMouseButton_Left
                : name == "right"                             ? ImGuiMouseButton_Right
                : name == "middle"                            ? ImGuiMouseButton_Middle
                                                              : -1;
            if (operation == "drag" && button >= 0) {
                const auto from = point(field(fields, "from"));
                const auto to = point(field(fields, "to"));
                const auto *steps_value = field(fields, "steps");
                int steps = 8;
                if (from && to && (!steps_value || serialization::read_integer_value(*steps_value, steps)) &&
                    steps >= 1 && steps <= 120) {
                    events.push_back({.pointer = from, .button = button, .pressed = true});
                    for (int step = 1; step <= steps; ++step) {
                        const float ratio = static_cast<float>(step) / static_cast<float>(steps);
                        events.push_back(
                            {.pointer = ImVec2{std::lerp(from->x, to->x, ratio), std::lerp(from->y, to->y, ratio)}});
                    }
                    events.push_back({.pointer = to, .button = button});
                    return true;
                }
            }
            if (const auto position = point(field(fields, "position")); button >= 0 && position) {
                if (operation == "click" || operation == "doubleClick") {
                    const int clicks = operation == "click" ? 1 : 2;
                    for (int click = 0; click < clicks; ++click) {
                        events.push_back({.pointer = position, .button = button, .pressed = true});
                        events.push_back({.pointer = position, .button = button});
                    }
                    return true;
                }
                if (operation == "pointer") {
                    const auto phase = string(fields, "phase");
                    if (phase == "press" || phase == "move" || phase == "release") {
                        events.push_back({.pointer = position,
                            .button = phase == "move" ? -1 : button,
                            .pressed = phase == "press"});
                        return true;
                    }
                }
            }
        }
        failure = {"invalid_parameters", "Invalid desktop input parameters"};
        return false;
    }

    void ScriptInput::deliver() {
        if (events.empty()) {
            return;
        }
        const auto event = std::move(events.front());
        events.pop_front();
        auto &io = ImGui::GetIO();
        if (event.pointer) {
            const auto origin = ImGui::GetMainViewport()->Pos;
            io.AddMousePosEvent(origin.x + event.pointer->x, origin.y + event.pointer->y);
        }
        if (event.button >= 0) {
            io.AddMouseButtonEvent(event.button, event.pressed);
        }
        if (event.wheel) {
            io.AddMouseWheelEvent(event.wheel->x, event.wheel->y);
        }
        if (event.key != ImGuiKey_None) {
            io.AddKeyEvent(ImGuiMod_Ctrl, event.pressed && (event.modifiers & ImGuiMod_Ctrl));
            io.AddKeyEvent(ImGuiMod_Shift, event.pressed && (event.modifiers & ImGuiMod_Shift));
            io.AddKeyEvent(ImGuiMod_Alt, event.pressed && (event.modifiers & ImGuiMod_Alt));
            io.AddKeyEvent(ImGuiMod_Super, event.pressed && (event.modifiers & ImGuiMod_Super));
            io.AddKeyEvent(event.key, event.pressed);
        }
        if (!event.text.empty()) {
            io.AddInputCharactersUTF8(event.text.c_str());
        }
    }
}
