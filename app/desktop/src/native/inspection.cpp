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

    void Inspection::show_program(const materials::ProgramKey &key) const {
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

    void Inspection::draw_program_source(
        const materials::Source &source, const diagnostics::Failure &failure, std::string_view language) const {
        if (ImGui::BeginChild(
                "##hlsl", {}, ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_HorizontalScrollbar)) {
            if (failure.code.empty()) {
                line(source.text);
            } else {
                ImGui::TextWrapped("%s", localization::render(failure.message, language).c_str());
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
