#include "python_console.hpp"
#include <qcodex/localization/catalog.hpp>
#include <qcodex/update/portable.hpp>
#include <imgui.h>

namespace qcodex::desktop {
    void PythonConsole::draw(automation::Channel &channel, std::string_view language) {
        if (!host) {
            host = std::make_unique<python::Host>(update::executable_path().parent_path() / L"python", channel);
        }
        if (script) {
            diagnostics::Failure failure;
            std::filesystem::path path;
            if (script->take(path, failure)) {
                script.reset();
                if (!failure.code.empty()) {
                    output += localization::render(failure.message, language) + '\n';
                } else if (!path.empty()) {
                    host->run_file(std::move(path));
                }
                focus_input = true;
            }
        }
        const auto incoming = host->take_output();
        output += incoming;
        constexpr std::size_t history_limit = 256 * 1024;
        if (output.size() > history_limit) {
            auto first = output.size() - history_limit;
            while (first < output.size() && (static_cast<unsigned char>(output[first]) & 0xc0) == 0x80) {
                ++first;
            }
            output.erase(0, first);
        }
        const bool busy = host->busy();
        ImGui::BeginDisabled(busy || script || !host->available());
        if (ImGui::Button(localization::translate("ui.Python.run_script", language).c_str())) {
            script = FolderDialog::open_python();
        }
        ImGui::EndDisabled();
        if (busy) {
            ImGui::SameLine();
            ImGui::TextUnformatted(localization::translate("ui.Python.running", language).c_str());
        }
        const auto footer = ImGui::GetFrameHeightWithSpacing();
        if (ImGui::BeginChild("##python-output", {0, -footer}, ImGuiChildFlags_Borders)) {
            const bool follow = ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 2.0F;
            ImGui::PushTextWrapPos(0);
            ImGui::TextUnformatted(output.data(), output.data() + output.size());
            ImGui::PopTextWrapPos();
            if (follow && !incoming.empty()) {
                ImGui::SetScrollHereY(1);
            }
        }
        ImGui::EndChild();
        const bool can_type = !busy && !script && host->available();
        ImGui::BeginDisabled(!can_type);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(host->continuation() ? "..." : ">>>");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(-1);
        if (can_type && focus_input && ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)) {
            ImGui::SetKeyboardFocusHere();
            focus_input = false;
        }
        const auto hint = localization::translate("ui.Python.input", language);
        if (ImGui::InputTextWithHint(
                "##python-command", hint.c_str(), input.data(), input.size(), ImGuiInputTextFlags_EnterReturnsTrue) &&
            host->submit(input.data())) {
            input.front() = '\0';
            focus_input = true;
        }
        ImGui::EndDisabled();
    }

    void PythonConsole::close() {
        host.reset();
    }
}
