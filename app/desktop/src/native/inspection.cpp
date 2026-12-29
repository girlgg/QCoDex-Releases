#include "inspection.hpp"
#include <qcodex/localization/catalog.hpp>
#include <imgui.h>
#include <algorithm>
#include <format>

namespace qcodex::desktop {
    namespace {
        void line(std::string_view text) {
            if (!text.empty()) {
                ImGui::TextUnformatted(text.data(), text.data() + text.size());
            }
        }
    }

    Inspection::Inspection(const materials::Compiler &compiler, OpenAsset open_asset, OpenProgram open_program)
        : compiler(compiler), open_asset(std::move(open_asset)), open_program(std::move(open_program)) {}

    void Inspection::show_asset(
        const asset::AssetRef &reference, const source::SourceContext *installation, bool original) const {
        open_asset(reference, installation, original);
    }

    void Inspection::show_program(const materials::ProgramKey &key, std::string focus, std::string phase) const {
        if (!focus.empty()) {
            focus_requests.insert_or_assign(key, std::make_pair(std::move(focus), std::move(phase)));
        }
        open_program(key);
    }

    void Inspection::draw_material(
        const preview::Snapshot &snapshot, std::string_view language, std::optional<std::uint32_t> selected) const {
        const auto dependencies = std::visit([](const auto &source) -> std::span<const asset::AssetRef> {
            if constexpr (requires { source->dependencies; }) {
                if (source) {
                    return source->dependencies;
                }
            }
            return {};
        }, snapshot.source);
        const auto draw = [&](const asset::AppearanceData &appearance) {
            for (std::size_t index = 0; index < appearance.materials.size(); ++index) {
                if (selected && index != *selected) {
                    continue;
                }
                const auto &material = appearance.materials[index];
                ImGui::PushID(&material);
                if (selected) {
                    ImGui::SetNextItemOpen(true, ImGuiCond_Once);
                }
                if (ImGui::TreeNode("##material", "%s", material.name.value_or(material.logical_key).c_str())) {
                    for (const auto &diagnostic : material.diagnostics) {
                        line(localization::render(diagnostic.message, language));
                    }
                    if (material.adaptation) {
                        for (const auto &candidate : material.adaptation->candidates) {
                            if (candidate.instance) {
                                const auto &instance = *candidate.instance;
                                line(std::format("{} / {}", instance.algorithm, instance.program));
                            }
                            if (candidate.diagnostic) {
                                line(localization::render(candidate.diagnostic->message, language));
                            }
                        }
                    }
                    for (const auto &slot : material.texture_slots) {
                        ImGui::PushID(&slot);
                        ImGui::Text("%u", slot.index);
                        if (slot.image && *slot.image < appearance.images.size()) {
                            const auto &image = appearance.images[*slot.image];
                            ImGui::SameLine();
                            if (!image.source_asset_id.empty()) {
                                const auto found =
                                    std::ranges::find(dependencies, image.source_asset_id, &asset::AssetRef::asset_id);
                                if (found != dependencies.end() && ImGui::SmallButton(image.source_asset_id.c_str())) {
                                    show_asset(*found);
                                }
                            }
                        }
                        if (slot.diagnostic) {
                            line(localization::render(slot.diagnostic->message, language));
                        }
                        ImGui::PopID();
                    }
                    if (ImGui::TreeNode("##native",
                            "%s",
                            localization::translate("ui.DataPreview.original_title", language).c_str())) {
                        line(material.inspection_json);
                        ImGui::TreePop();
                    }
                    ImGui::TreePop();
                }
                ImGui::PopID();
            }
        };
        if (!selected) {
            ImGui::TextUnformatted(snapshot.display_name.c_str());
        }
        std::visit([&](const auto &source) {
            if (!source) {
                return;
            }
            if constexpr (std::same_as<std::remove_cvref_t<decltype(*source)>, asset::SourceMaterial>) {
                draw(source->appearance);
            } else if constexpr (requires { source->appearance.has_value(); }) {
                if (source->appearance) {
                    draw(*source->appearance);
                }
            }
        }, snapshot.source);
    }

    void Inspection::draw_program_source(ProgramView &view, std::string_view language) {
        if (!view.program || !view.failure.code.empty()) {
            ImGui::TextWrapped("%s", localization::render(view.failure.message, language).c_str());
            return;
        }
        const auto label = [&](const char *id) {
            return localization::translate(id, language);
        };
        const auto &phases = view.program->phases;
        const int count = static_cast<int>(phases.size());
        const auto source = [&](int page) -> const materials::Source & {
            return page < count ? phases[page].source : page == count ? view.original : view.declaration;
        };
        const auto caption = [&](int page) {
            return page < count
                ? phases[page].name
                : label(page == count ? "ui.MaterialDetails.original" : "ui.MaterialDetails.declaration");
        };
        ImGui::TextWrapped(
            "%s  %s  %s", view.key.algorithm.c_str(), view.key.program.c_str(), view.key.variant.c_str());
        bool locate = false;
        int jump = -1;
        if (auto request = focus_requests.extract(view.key); request) {
            const auto &[name, phase] = request.mapped();
            const auto length = std::min(name.size(), view.find.size() - 1);
            std::copy_n(name.begin(), length, view.find.begin());
            view.find[length] = 0;
            for (int offset = 0; offset < count + 2; ++offset) {
                const auto index = (view.page + offset) % (count + 2);
                if (phase.empty() ? source(index).text.contains(name) : index < count && phases[index].name == phase) {
                    view.page = index;
                    break;
                }
            }
            locate = true;
        }
        ImGui::SetNextItemWidth(180);
        if (ImGui::BeginCombo("##phase", caption(view.page).c_str())) {
            for (int i = 0; i < count + 2; ++i) {
                if (ImGui::Selectable(caption(i).c_str(), i == view.page)) {
                    view.page = i;
                }
            }
            ImGui::EndCombo();
        }
        const auto &current = source(view.page);
        const auto &text = current.text;
        if (view.indexed != view.page) {
            view.offsets = {0};
            for (std::size_t i = 0; i < text.size(); ++i) {
                if (text[i] == '\n' && i + 1 < text.size()) {
                    view.offsets.push_back(i + 1);
                }
            }
            view.indexed = view.page;
            view.selected = -1;
            jump = 0;
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(220);
        locate |= ImGui::InputTextWithHint("##find",
            label("ui.MaterialDetails.find").c_str(),
            view.find.data(),
            view.find.size(),
            ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::SameLine();
        const bool next = ImGui::Button(label("ui.MaterialDetails.next").c_str());
        ImGui::SameLine();
        if (ImGui::Button(label("ui.MaterialDetails.copy").c_str())) {
            ImGui::SetClipboardText(text.c_str());
        }
        if (view.page < count) {
            for (const auto &entry : phases[view.page].entries) {
                if (ImGui::SmallButton(entry.name.c_str())) {
                    const auto length = std::min(entry.name.size(), view.find.size() - 1);
                    std::copy_n(entry.name.begin(), length, view.find.begin());
                    view.find[length] = 0;
                    locate = true;
                }
                ImGui::SameLine();
            }
            ImGui::NewLine();
        }
        if ((locate || next) && view.find[0]) {
            const auto start = next && view.selected >= 0 && view.selected + 1 < static_cast<int>(view.offsets.size())
                ? view.offsets[view.selected + 1]
                : 0;
            auto at = text.find(view.find.data(), start);
            if (at == text.npos && start) {
                at = text.find(view.find.data());
            }
            if (at != text.npos) {
                jump = static_cast<int>(std::ranges::upper_bound(view.offsets, at) - view.offsets.begin()) - 1;
            }
            view.selected = at == text.npos ? -1 : jump;
        }
        if (ImGui::BeginChild("##segments",
                {std::min(275.0F, ImGui::GetContentRegionAvail().x * 0.32F), 0},
                ImGuiChildFlags_Borders)) {
            ImGui::SeparatorText(label("ui.MaterialDetails.sources").c_str());
            for (const auto &segment : current.segments) {
                ImGui::PushID(&segment);
                const auto name = segment.origin.substr(segment.origin.find_last_of('/') + 1);
                if (ImGui::Selectable(name.c_str())) {
                    view.selected = jump = static_cast<int>(segment.first_line) - 1;
                }
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("%s · %u", segment.origin.c_str(), segment.first_line);
                }
                ImGui::PopID();
            }
        }
        ImGui::EndChild();
        ImGui::SameLine();
        if (ImGui::BeginChild("##hlsl", {}, ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar)) {
            const auto height = ImGui::GetTextLineHeightWithSpacing();
            if (jump >= 0) {
                ImGui::SetScrollY(std::max(0.f, height * (jump - 3)));
            }
            ImGuiListClipper clipper;
            clipper.Begin(static_cast<int>(view.offsets.size()), height);
            while (clipper.Step()) {
                for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
                    const auto first = view.offsets[i];
                    const auto last =
                        i + 1 < static_cast<int>(view.offsets.size()) ? view.offsets[i + 1] - 1 : text.size();
                    auto row = std::string_view(text).substr(first, last - first);
                    ImGui::TextDisabled("%5d", i + 1);
                    if (!row.empty()) {
                        ImGui::SameLine();
                        const auto token = row.find_first_not_of(" \t");
                        const auto code = token == row.npos ? std::string_view{} : row.substr(token);
                        const bool highlighted = i == view.selected || (view.find[0] && row.contains(view.find.data()));
                        const auto color = highlighted ? ImVec4(1.f, .78f, .31f, 1.f)
                            : code.starts_with("//")   ? ImVec4(.43f, .72f, .48f, 1.f)
                            : code.starts_with("#")    ? ImVec4(.67f, .61f, .94f, 1.f)
                                                       : ImGui::GetStyleColorVec4(ImGuiCol_Text);
                        ImGui::PushStyleColor(ImGuiCol_Text, color);
                        line(row);
                        ImGui::PopStyleColor();
                    }
                }
            }
        }
        ImGui::EndChild();
    }

    void Inspection::draw_programs(std::string_view language) {
        if (!programs) {
            programs = compiler.descriptions();
        }
        ImGui::InputText("##search-programs", search.data(), search.size());
        for (const auto &program : *programs) {
            const auto &key = program.key;
            const auto id = std::format("{} / {} / {}", key.algorithm, key.program, key.variant);
            const auto title = localization::render(program.name, language);
            if (!id.contains(search.data()) && !title.contains(search.data())) {
                continue;
            }
            ImGui::PushID(&program);
            if (ImGui::TreeNode("##program", "%s", id.c_str())) {
                line(title);
                line(program.source);
                for (const auto &parameter : program.parameters) {
                    ImGui::BulletText("%s · %s", parameter.name.c_str(), parameter.type.hlsl().c_str());
                }
                ImGui::TreePop();
            }
            ImGui::PopID();
        }
    }
}
