#include "export_pane.hpp"
#include "export_form.hpp"
#include <qcodex/catalog/service.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/export/naming.hpp>
#include <qcodex/io/path.hpp>
#include <imgui.h>
#include <algorithm>

namespace qcodex::desktop {
    namespace {
        constexpr std::array<std::string_view, 5> model_ids{"fbx", "cast", "gltf", "blender", "unreal"};
        constexpr std::array model_labels{"FBX", "CAST", "glTF", "Blender", "Unreal Connect"};
        constexpr std::string_view original_id = "builtin.model.original";
        constexpr std::array quality_labels{"message.configuration.highest_local_quality",
            "message.configuration.highest_quality_may_require_downloading",
            "message.configuration.specific_mip"};
    }

    void ExportPane::load_model_form() {
        for (std::size_t index = 0; index < model_ids.size(); ++index) {
            const auto id = std::string(request.assembly ? "builtin.composition." : "builtin.model.") +
                std::string(model_ids[index]);
            const auto &first = inspection->groups.front();
            const auto format = std::ranges::find(first.exporters, id, &exporting::ExporterInfo::id);
            if (format == first.exporters.end() || !std::ranges::all_of(inspection->groups, [id](const auto &group) {
                return std::ranges::contains(group.binding.exporters, id);
            })) {
                continue;
            }
            auto &draft = model_drafts[index];
            draft.format = &*format;
            exporting::Options saved;
            if (service.saved_settings(id, saved, failure)) {
                draft.options = saved.get<exporting::ModelConfiguration>();
            }
        }
        const auto preferred = inspection->groups.front().binding.default_exporter;
        auto selected = std::ranges::find_if(model_drafts, [&](const auto &draft) {
            return draft.format && draft.format->id == preferred;
        });
        if (selected == model_drafts.end()) {
            selected = std::ranges::find_if(model_drafts, [](const auto &draft) {
                return draft.format != nullptr;
            });
        }
        if (selected == model_drafts.end()) {
            return;
        }
        model_format = static_cast<std::size_t>(selected - model_drafts.begin());
        reading_lods = tasks.launch("desktop.model-export-lods",
            [catalog = &catalog,
                installation = request.installation,
                samples = inspection->model_output_samples,
                assembly = request.assembly](jobs::TaskContext &task) -> tasks::Result<std::vector<ModelLods>> {
            std::vector<ModelLods> results;
            results.reserve(samples.size());
            for (const auto &sample : samples) {
                if (task.stop_token().stop_requested()) {
                    return diagnostics::cancellation_failure();
                }
                auto &result = results.emplace_back();
                const auto read = [&](const asset::AssetRef &ref, bool first) {
                    asset::SourceModel source;
                    if (!catalog->model(installation, ref, source, result.failure, {}, task.stop_token())) {
                        result.levels.clear();
                        return false;
                    }
                    if (first) {
                        result.levels = std::move(source.model.lods);
                    } else {
                        std::erase_if(result.levels, [&](const auto &level) {
                            return std::ranges::none_of(source.model.lods, [&](const auto &other) {
                                return other.index == level.index && !other.unavailable_reason;
                            });
                        });
                    }
                    return true;
                };
                if (!assembly) {
                    read(sample.ref, true);
                    continue;
                }
                bool first = true;
                for (const auto &ref : assembly->resolved_assets) {
                    if (std::ranges::any_of(assembly->nodes, [&](const auto &node) {
                        return node.role == composition::GraphRole::geometry && node.asset_id == ref.asset_id;
                    })) {
                        if (!read(ref, first)) {
                            break;
                        }
                        first = false;
                    }
                }
                std::erase_if(result.levels, [](const auto &level) {
                    return level.unavailable_reason.has_value();
                });
            }
            return results;
        });
    }

    bool ExportPane::model_form_available() const {
        return model_drafts[model_format].format != nullptr;
    }

    const exporting::ModelConfiguration *ExportPane::model_draft(std::string_view id) const {
        const auto found = std::ranges::find_if(model_drafts, [id](const auto &draft) {
            return draft.format && draft.format->id == id;
        });
        return found == model_drafts.end() ? nullptr : &found->options;
    }

    bool ExportPane::supports_original() const {
        return std::ranges::all_of(inspection->groups, [](const auto &group) {
            return std::ranges::contains(group.binding.exporters, original_id);
        });
    }

    void ExportPane::draw_model_geometry(exporting::ModelConfiguration &options) {
        using exporting::LodMode;
        ImGui::SeparatorText(text("message.configuration.geometry").c_str());
        option_label(text("message.configuration.coordinate_scale"));
        ImGui::InputFloat("##scale", &options.scale, 0.0F, 0.0F, "%.6g");
        const std::array modes{text("message.configuration.highest"),
            text("message.configuration.specific"),
            text("message.configuration.all")};
        const char *items[]{modes[0].c_str(), modes[1].c_str(), modes[2].c_str()};
        int mode = static_cast<int>(options.lod_mode);
        option_label("LOD");
        if (ImGui::Combo("##lod-mode", &mode, items, IM_ARRAYSIZE(items))) {
            options.lod_mode = static_cast<LodMode>(mode);
        }
        if (options.lod_mode == LodMode::one) {
            option_label(text("message.configuration.lod_level"));
            if (inspection->total == 1 && !model_lods.empty() && !model_lods.front().levels.empty()) {
                const auto label = "LOD " + std::to_string(options.lod);
                if (ImGui::BeginCombo("##lod", label.c_str())) {
                    for (const auto &level : model_lods.front().levels) {
                        const auto row = "LOD " + std::to_string(level.index);
                        if (ImGui::Selectable(row.c_str(), options.lod == level.index)) {
                            options.lod = level.index;
                        }
                    }
                    ImGui::EndCombo();
                }
            } else {
                ImGui::InputScalar("##lod", ImGuiDataType_U32, &options.lod);
            }
        }
    }

    void ExportPane::draw_fbx_options(exporting::ModelConfiguration &options) {
        draw_model_geometry(options);
        ImGui::SeparatorText(text("ui.ModelExport.skinning").c_str());
        ImGui::Checkbox(text("message.configuration.allow_reference_pose").c_str(), &options.allow_reference_pose);
        ImGui::TextDisabled("%s", text("ui.ModelExport.fbx_layout").c_str());
        draw_model_textures(options);
    }

    void ExportPane::draw_linear_skinning_options(exporting::ModelConfiguration &options) {
        draw_model_geometry(options);
        ImGui::SeparatorText(text("ui.ModelExport.skinning").c_str());
        ImGui::TextWrapped("%s", text("ui.ModelExport.cast_linear").c_str());
        draw_model_textures(options);
    }

    void ExportPane::draw_gltf_options(exporting::ModelConfiguration &options) {
        draw_model_geometry(options);
        ImGui::SeparatorText(text("ui.ModelExport.skinning").c_str());
        ImGui::Checkbox(text("message.configuration.allow_reference_pose").c_str(), &options.allow_reference_pose);
        draw_model_textures(options);
    }

    void ExportPane::draw_model_textures(exporting::ModelConfiguration &options) {
        using exporting::ImageQuality;
        using exporting::TextureFormat;
        ImGui::SeparatorText(text("ui.ModelExport.textures").c_str());
        ImGui::Checkbox(text("message.configuration.include_textures").c_str(), &options.textures);
        if (!options.textures) {
            return;
        }
        int format = static_cast<int>(options.texture_format);
        option_label(text("message.configuration.texture_encoding"));
        if (ImGui::Combo("##encoding", &format, "PNG\0DDS\0")) {
            options.texture_format = static_cast<TextureFormat>(format);
        }
        const std::array labels{text(quality_labels[0]), text(quality_labels[1]), text(quality_labels[2])};
        const char *items[]{labels[0].c_str(), labels[1].c_str(), labels[2].c_str()};
        int quality = static_cast<int>(options.image.quality);
        option_label(text("message.configuration.image_quality"));
        if (ImGui::Combo("##quality", &quality, items, IM_ARRAYSIZE(items))) {
            options.image.quality = static_cast<ImageQuality>(quality);
        }
        if (options.image.quality == ImageQuality::mip) {
            option_label(text("message.configuration.mip_level"));
            ImGui::InputScalar("##mip", ImGuiDataType_U32, &options.image.mip);
        }
        ImGui::Checkbox(
            text("message.configuration.allow_missing_optional_textures").c_str(), &options.allow_missing_textures);
    }

    bool ExportPane::draw_model_outputs(const ModelDraft &draft) const {
        using exporting::LodMode;
        const auto &options = draft.options;
        const auto &format = *draft.format;
        const auto localized = [this](std::string_view id, const auto &value) {
            return localization::render(localization::message(id, {value}), language);
        };
        ImGui::SeparatorText(text("ui.ModelExport.output").c_str());
        if (live_project && (format.format == "qcue" || format.format == "blend")) {
            ImGui::TextWrapped("%s",
                text(format.format == "blend" ? "ui.ModelExport.live_blender" : "ui.ModelExport.live_unreal").c_str());
            return true;
        }
        ImGui::TextWrapped(
            "%s", text(format.numbered_lods ? "ui.ModelExport.gltf_layout" : "ui.ModelExport.single_layout").c_str());
        const auto &samples = inspection->model_output_samples;
        for (std::size_t index = 0; index < samples.size(); ++index) {
            diagnostics::Failure naming;
            std::string stem;
            if (!exporting::output_name(
                    filename, samples[index].name, index + 1, inspection->total > 1, stem, naming)) {
                ImGui::TextWrapped("%s", localization::render(naming.message, language).c_str());
                return false;
            }
            const auto draw_file = [](const std::string &file) {
                ImGui::TextWrapped("%s", file.c_str());
            };
            std::vector<std::uint32_t> levels;
            if (options.lod_mode != LodMode::all) {
                levels.push_back(options.lod_mode == LodMode::highest ? 0 : options.lod);
            } else if (index < model_lods.size()) {
                const auto &loaded = model_lods[index];
                if (loaded.levels.empty() && format.numbered_lods) {
                    ImGui::TextWrapped("%s", localized("ui.ModelExport.lod_unknown", samples[index].name).c_str());
                    if (!loaded.failure.code.empty()) {
                        ImGui::TextWrapped("%s", localization::render(loaded.failure.message, language).c_str());
                    }
                    continue;
                }
                for (const auto &level : loaded.levels) {
                    levels.push_back(level.index);
                }
            } else if (format.numbered_lods) {
                ImGui::TextUnformatted(text("ui.ModelExport.reading_lods").c_str());
                break;
            }
            if (!format.numbered_lods) {
                draw_file(exporting::primary_filename(stem, format.format));
                if (!levels.empty()) {
                    std::string lods = "LOD ";
                    for (std::size_t level = 0; level < levels.size(); ++level) {
                        if (level > 0) {
                            lods += ", ";
                        }
                        lods += std::to_string(levels[level]);
                    }
                    ImGui::TextDisabled("%s", lods.c_str());
                }
                continue;
            }
            for (const auto lod : levels) {
                const auto suffix = exporting::model_lod_suffix(lod, levels.size());
                draw_file(exporting::primary_filename(stem, "gltf", suffix) + "  +  " +
                    exporting::primary_filename(stem, "bin", suffix));
            }
        }
        if (inspection->total > samples.size()) {
            ImGui::TextDisabled(
                "%s", localized("ui.ModelExport.more_models", inspection->total - samples.size()).c_str());
        }
        if (options.textures || format.format == "cast" || format.format == "blend" || format.format == "qcue") {
            ImGui::SeparatorText(text("ui.ModelExport.companions").c_str());
        }
        if (options.textures) {
            const auto pattern = text("ui.ModelExport.texture_pattern") +
                (options.texture_format == exporting::TextureFormat::png ? "png" : "dds");
            ImGui::TextWrapped("%s", pattern.c_str());
            if (options.image.quality == exporting::ImageQuality::mip) {
                ImGui::TextDisabled("Mip %u", options.image.mip);
            } else {
                ImGui::TextDisabled(
                    "%s", text(quality_labels[static_cast<std::size_t>(options.image.quality)]).c_str());
            }
        }
        if (format.format == "blend" || format.format == "qcue") {
            ImGui::TextUnformatted(format.format == "qcue" ? "*.sources.json + *.qcgeo" : "*.sources.json");
        }
        if (format.format == "cast") {
            ImGui::TextWrapped("%s", text("ui.ModelExport.cast_mapping_pattern").c_str());
        }
        return true;
    }

    bool ExportPane::draw_model() {
        const auto &sample = inspection->model_output_samples.front();
        if (inspection->total == 1) {
            ImGui::TextWrapped("%s", sample.name.c_str());
            if (!model_lods.empty() && !model_lods.front().levels.empty()) {
                const auto &levels = model_lods.front().levels;
                std::string lods = "LOD " + std::to_string(levels.front().index);
                if (levels.size() > 1) {
                    lods += "–" + std::to_string(levels.back().index);
                }
                ImGui::TextDisabled("%s", lods.c_str());
            } else if (reading_lods.valid()) {
                ImGui::TextDisabled("%s", text("ui.ModelExport.reading_lods").c_str());
            } else {
                const auto label = localization::message("ui.ModelExport.lod_unknown", {sample.name});
                ImGui::TextDisabled("%s", localization::render(label, language).c_str());
            }
        } else {
            const auto label = localization::message("ui.ModelExport.model_count", {inspection->total});
            ImGui::TextUnformatted(localization::render(label, language).c_str());
        }
        ImGui::BeginDisabled(running() || static_cast<bool>(directory));
        for (std::size_t index = 0; index < model_drafts.size(); ++index) {
            if (index > 0) {
                ImGui::SameLine();
            }
            ImGui::BeginDisabled(!model_drafts[index].format);
            if (format_button(model_labels[index], !original_model && index == model_format)) {
                model_format = index;
                original_model = false;
                request.targets.front().individual_directories = false;
            }
            ImGui::EndDisabled();
        }
        if (supports_original()) {
            ImGui::SameLine();
            if (format_button(text("message.service.native_extraction").c_str(), original_model) && !original_model) {
                original_model = true;
                for (std::size_t index = 0; index < formats.size(); ++index) {
                    const auto &exporters = inspection->groups[index].exporters;
                    const auto found = std::ranges::find(exporters, original_id, &exporting::ExporterInfo::id);
                    load_format(index, static_cast<std::size_t>(found - exporters.begin()));
                }
            }
        }
        auto &draft = model_drafts[model_format];
        const float available = ImGui::GetContentRegionAvail().x;
        const float height = ImGui::GetFrameHeightWithSpacing() * 11.0F;
        const auto option_width = available * 0.46F;
        if (ImGui::BeginChild("##model-options", {option_width, height}, ImGuiChildFlags_Borders)) {
            ImGui::PushID(draft.format->id.c_str());
            if (!original_model && (draft.format->format == "qcue" || draft.format->format == "blend")) {
                ImGui::Checkbox("Live Connect", &live_project);
            }
            if (original_model) {
                ImGui::Checkbox(text("ui.Workspace.export_separate_folders").c_str(),
                    &request.targets.front().individual_directories);
                ImGui::TextWrapped("%s", text("ui.ExportDialog.native_source").c_str());
            } else if (model_format == 0) {
                draw_fbx_options(draft.options);
            } else if (model_format == 1 || model_format >= 3) {
                draw_linear_skinning_options(draft.options);
            } else {
                draw_gltf_options(draft.options);
            }
            ImGui::PopID();
        }
        ImGui::EndChild();
        ImGui::SameLine();
        bool named = true;
        if (ImGui::BeginChild("##model-outputs", {0.0F, height}, ImGuiChildFlags_Borders)) {
            named = original_model ? draw_outputs() : draw_model_outputs(draft);
            draw_status();
        }
        ImGui::EndChild();
        ImGui::EndDisabled();
        const auto action = draw_output_bar(destination,
            filename,
            running() || directory,
            named && (original_model || !reading_lods.valid()),
            language);
        if (action == OutputAction::browse) {
            directory = FolderDialog::open();
        } else if (action == OutputAction::submit) {
            std::filesystem::path path;
            if (io::decode_path(destination, path, failure)) {
                begin_export(std::move(path), original_model ? std::string_view{} : draft.format->id);
            }
        }
        return action == OutputAction::close;
    }
}
