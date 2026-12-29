#include "export_pane.hpp"
#include "export_form.hpp"
#include "widgets.hpp"
#include <misc/cpp/imgui_stdlib.h>
#include <qcodex/export/naming.hpp>
#include <qcodex/application/export.hpp>
#include <qcodex/catalog/service.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/localization/catalog.hpp>
#include <qcodex/serialization/values.hpp>
#include <qcodex/serialization/json.hpp>
#include <imgui.h>
#include <algorithm>

namespace qcodex::desktop {
    ExportPane::ExportPane(const composition::ICompositionGraph &graph,
        const exporting::Service &service,
        const catalog::Service &catalog,
        jobs::Executor &executor,
        std::string language)
        : graph(graph), service(service), catalog(catalog), language(std::move(language)),
          tasks(executor, jobs::Lane::io) {}

    std::string ExportPane::text(std::string_view id) const {
        return localization::translate(id, language);
    }

    bool ExportPane::select(source::SourceContext installation,
        exporting::Scope scope,
        bool with_model_form,
        std::optional<application::AssemblySelection> assembly) {
        if (exporting_task.valid() || directory) {
            return false;
        }
        inspecting.cancel();
        reading_lods.cancel();
        reading_lods = {};
        model_lods.clear();
        model_drafts = {};
        live_project = false;
        original_model = false;
        prepare_model_form = with_model_form;
        request = {};
        request.targets.emplace_back();
        request.installation = std::move(installation);
        request.scope = std::move(scope);
        inspection.reset();
        formats.clear();
        binding_request.reset();
        report.reset();
        failure = {};
        inspecting = tasks.launch("desktop.export-inspection",
            [service = &service,
                installation = request.installation,
                scope = request.scope,
                graph = &graph,
                assembly = std::move(assembly)](jobs::TaskContext &task) -> tasks::Result<CheckedScope> {
            CheckedScope result;
            diagnostics::Failure failure;
            if (assembly) {
                auto snapshot = std::make_shared<composition::GraphSnapshot>();
                if (!application::compose_selection(
                        *graph, installation, *assembly, *snapshot, failure, task.stop_token()) ||
                    !service->inspect_assembly(*snapshot, result.info, failure)) {
                    return failure;
                }
                result.assembly = std::move(snapshot);
            } else if (!service->inspect(installation, scope, result.info, failure, task.stop_token())) {
                return failure;
            }
            return result;
        });
        return true;
    }

    bool ExportPane::begin_export(std::filesystem::path path, std::string_view requested_format) {
        if (!inspection || inspection->groups.empty() || path.empty() || exporting_task.valid()) {
            if (failure.code.empty()) {
                failure = {"invalid_export", "Export requires a supported frozen asset scope and output directory"};
            }
            return false;
        }
        if (!prepare_model_form && !io::encode_path(path, destination, failure)) {
            return false;
        }
        request.targets.front().output = std::move(path);
        const auto *draft = model_draft(requested_format);
        request.targets.front().filename = filename;
        request.targets.front().live =
            live_project && draft && (requested_format.ends_with(".blender") || requested_format.ends_with(".unreal"));
        request.scope.generation = inspection->generation;
        request.targets.front().selections.clear();
        failure = {};
        for (std::size_t i = 0; i < formats.size(); ++i) {
            const auto &group = inspection->groups[i];
            if (group.exporters.empty()) {
                continue;
            }
            if (!requested_format.empty()) {
                const auto found = std::ranges::find(group.exporters, requested_format, &exporting::ExporterInfo::id);
                if (found == group.exporters.end()) {
                    failure = {"unsupported_exporter", std::string(requested_format)};
                    return false;
                }
                if (draft) {
                    exporting::Options options = *draft;
                    if (!service.validate_settings(found->id, options, group.sample, failure)) {
                        return false;
                    }
                    request.targets.front().selections.push_back({group.binding.id, found->id, std::move(options)});
                    continue;
                }
                load_format(i, static_cast<std::size_t>(found - group.exporters.begin()));
            }
            const auto &selection = formats[i];
            const auto &format = group.exporters[selection.index];
            exporting::Options options;
            if (!service.parse_settings(format.id, selection.values, options, failure, format.settings.version) ||
                !service.validate_settings(format.id, options, group.sample, failure)) {
                return false;
            }
            request.targets.front().selections.push_back({group.binding.id, format.id, std::move(options)});
        }
        report.reset();
        binding_request.reset();
        exporting_task = service.start_export(request);
        const auto running = exporting_task.view();
        tasks.manage(running);
        notice = application::NotificationCenter::begin(
            localization::message("ui.ExportDialog.export_assets"), {.cancel = [running] {
            running.cancel();
        }, .pause = [running] {
            running.pause();
        }, .resume = [running] {
            running.resume();
        }});
        return true;
    }

    void ExportPane::poll() {
        if (inspecting.valid() && inspecting.ready()) {
            auto result = inspecting.get();
            inspecting = {};
            if (result) {
                auto checked = std::move(result).value();
                request.assembly = std::move(checked.assembly);
                inspection = std::move(checked.info);
                formats.resize(inspection->groups.size());
                for (std::size_t i = 0; i < formats.size(); ++i) {
                    const auto &group = inspection->groups[i];
                    if (group.exporters.empty()) {
                        continue;
                    }
                    const auto preferred = std::ranges::find(
                        group.exporters, group.binding.default_exporter, &exporting::ExporterInfo::id);
                    load_format(i,
                        preferred == group.exporters.end()
                            ? 0
                            : static_cast<std::size_t>(preferred - group.exporters.begin()));
                }
                if (prepare_model_form && !inspection->model_output_samples.empty()) {
                    load_model_form();
                }
            } else {
                failure = result.error();
            }
        }
        if (reading_lods.valid() && reading_lods.ready()) {
            auto result = reading_lods.get();
            reading_lods = {};
            if (result) {
                model_lods = std::move(result).value();
            } else {
                failure = result.error();
            }
        }
        if (directory) {
            std::filesystem::path path;
            if (directory->take(path, failure)) {
                directory.reset();
                if (!path.empty()) {
                    io::encode_path(path, destination, failure);
                }
            }
        }
        if (exporting_task.valid()) {
            const auto status = exporting_task.view().snapshot();
            const auto &progress = status.progress;
            notice.update(
                {.progress =
                        application::NotificationProgress{
                            progress.stage_id, progress.detail, progress.unit, progress.completed, progress.total},
                    .activity = application::NotificationActivity{
                        status.state == jobs::State::queued, status.paused, status.pause_requested}});
            if (!exporting_task.ready()) {
                return;
            }
            auto result = exporting_task.get();
            exporting_task = {};
            if (result) {
                notice.finish();
            } else if (result.error().kind == diagnostics::FailureKind::cancelled) {
                failure = result.error();
                notice.finish({.cancelled = true});
            } else {
                failure = result.error();
                notice.finish({.failure = failure});
            }
            if (result.has_value()) {
                report = std::move(result).value();
            }
            notice = {};
        }
    }

    void ExportPane::load_format(std::size_t index, std::size_t candidate) {
        auto &selection = formats[index];
        if (selection.loaded) {
            if (selection.index == candidate) {
                return;
            }
            selection.drafts.insert_or_assign(selection.index, std::move(selection.values));
        }
        selection.index = candidate;
        selection.loaded = true;
        if (auto saved_draft = selection.drafts.extract(candidate); !saved_draft.empty()) {
            selection.values = std::move(saved_draft.mapped());
            return;
        }
        const auto &format = inspection->groups[index].exporters[candidate];
        exporting::Options loaded;
        selection.values = exporting::SettingsValue::object_t{};
        for (const auto &field : format.settings.fields) {
            selection.values[field.key] = field.default_value;
        }
        exporting::SettingsValue saved;
        if (service.saved_settings(format.id, loaded, failure) &&
            service.settings_values(format.id, loaded, saved, failure) && saved.is_object()) {
            for (const auto &[key, value] : saved.get<exporting::SettingsValue::object_t>()) {
                selection.values[key] = value;
            }
        }
    }

    bool ExportPane::bind_asset(const asset::AssetRef &asset, diagnostics::Failure &error) {
        if (!binding_request) {
            error = {"export_binding", "Select an asset reference field in the export panel first"};
            return false;
        }
        application::AssetReferenceDescription reference;
        std::string json;
        if (!application::describe_asset_reference(asset, reference, error) ||
            glz::write<serialization::JsonWriteOptions{}>(reference, json)) {
            if (error.code.empty()) {
                error = {"export_binding", "Cannot encode the selected original asset reference"};
            }
            return false;
        }
        exporting::SettingsValue value;
        if (glz::read<serialization::JsonReadOptions{}>(value, json)) {
            error = {"export_binding", "Cannot read the selected original asset reference"};
            return false;
        }
        const auto &[index, key] = *binding_request;
        formats[index].values[key] = std::move(value);
        binding_request.reset();
        return true;
    }

    void ExportPane::draw_formats(std::size_t index) {
        const auto &group = inspection->groups[index];
        auto &selected = formats[index];
        if (group.exporters.empty()) {
            return;
        }
        for (std::size_t i = 0; i < group.exporters.size(); ++i) {
            const auto &info = group.exporters[i];
            const auto label = localization::render(info.name, language);
            if (i && ImGui::GetContentRegionAvail().x > 0 &&
                ImGui::GetItemRectMax().x + ImGui::CalcTextSize(label.c_str()).x + ImGui::GetFrameHeight() <
                    ImGui::GetWindowPos().x + ImGui::GetWindowWidth()) {
                ImGui::SameLine();
            }
            if (format_button(label.c_str(), i == selected.index) && i != selected.index) {
                binding_request.reset();
                load_format(index, i);
            }
        }
    }

    void ExportPane::draw_format(std::size_t index) {
        const auto &group = inspection->groups[index];
        auto &selected = formats[index];
        if (group.exporters.empty()) {
            return;
        }
        const auto &format = group.exporters[selected.index];
        const auto &schema = format.settings;
        if (schema.fields.empty()) {
            ImGui::TextWrapped("%s",
                text(group.binding.input_contract == "qcodex.audio" ? "ui.ExportDialog.audio_source"
                                                                    : "ui.ExportDialog.native_source")
                    .c_str());
        } else {
            ImGui::SeparatorText(text("ui.ExportDialog.export_parameters").c_str());
        }
        for (const auto &field : schema.fields) {
            if (field.visible_when &&
                !serialization::equal_values(
                    selected.values.at(field.visible_when->field), field.visible_when->equals)) {
                continue;
            }
            ImGui::PushID(field.key.c_str());
            const auto label = localization::render(field.label, language);
            auto &value = selected.values[field.key];
            if (field.type == exporting::FieldType::integer || field.type == exporting::FieldType::choice ||
                field.type == exporting::FieldType::real) {
                option_label(label);
            }
            if (field.type == exporting::FieldType::boolean) {
                bool enabled = value.is_boolean() && value.get<bool>();
                if (ImGui::Checkbox(label.c_str(), &enabled)) {
                    value = enabled;
                }
            } else if (field.type == exporting::FieldType::integer) {
                std::int64_t entered = 0;
                serialization::read_integer_value(value, entered);
                if (ImGui::InputScalar("##value", ImGuiDataType_S64, &entered)) {
                    value = entered;
                }
            } else if (field.type == exporting::FieldType::real) {
                double entered = 0;
                if (value.is_double()) {
                    entered = value.get<double>();
                } else if (std::int64_t integral = 0; serialization::read_integer_value(value, integral)) {
                    entered = static_cast<double>(integral);
                }
                if (ImGui::InputDouble("##value", &entered)) {
                    value = entered;
                }
            } else if (field.type == exporting::FieldType::choice) {
                const auto key = value.is_string() ? value.get<std::string>() : std::string{};
                const auto found = std::ranges::find(field.choices, key, &exporting::Choice::value);
                const auto caption =
                    found == field.choices.end() ? std::string{} : localization::render(found->label, language);
                if (ImGui::BeginCombo("##value", caption.c_str())) {
                    for (const auto &choice : field.choices) {
                        const auto name = localization::render(choice.label, language);
                        if (ImGui::Selectable(name.c_str(), choice.value == key)) {
                            value = choice.value;
                        }
                    }
                    ImGui::EndCombo();
                }
            } else if (field.type == exporting::FieldType::asset_reference) {
                if ((format.id == "builtin.animation.fbx" || format.id == "builtin.animation.gltf") &&
                    value.is_null()) {
                    ImGui::TextWrapped(
                        "%s", text("message.service.fbx_gltf_animation_requires_an_explicit_binding_model").c_str());
                }
                if (ImGui::Button(label.c_str())) {
                    binding_request = std::pair{index, field.key};
                }
                if (binding_request && binding_request->first == index && binding_request->second == field.key) {
                    ImGui::TextWrapped("%s", text("ui.ExportDialog.bind_hint").c_str());
                }
                if (value.is_object()) {
                    const auto &object = value.get<exporting::SettingsValue::object_t>();
                    if (const auto id = object.find("asset_id"); id != object.end() && id->second.is_string()) {
                        ImGui::TextWrapped("%s", id->second.get<std::string>().c_str());
                    }
                    if (ImGui::SmallButton(text("ui.ExportDialog.restore_defaults").c_str())) {
                        value = field.default_value;
                        binding_request.reset();
                    }
                }
            }
            ImGui::PopID();
        }
    }

    void ExportPane::draw_status() const {
        if (!running() && failure.code.empty() && !report) {
            return;
        }
        ImGui::Separator();
        if (running()) {
            ImGui::TextDisabled("%s", text("ui.ModelExport.running").c_str());
        } else if (!failure.code.empty()) {
            ImGui::TextWrapped("%s", localization::render(failure.message, language).c_str());
        } else {
            const auto &result = report->report;
            const auto summary = localization::message(
                "ui.ModelExport.result", {result.succeeded, result.failed, result.skipped, result.cancelled_items});
            ImGui::TextWrapped("%s", localization::render(summary, language).c_str());
            for (const auto &item : result.items) {
                if (item.project) {
                    const auto &receipt = *item.project;
                    ImGui::TextWrapped(
                        "%s  %s  %s", receipt.project.c_str(), receipt.state.c_str(), receipt.message.c_str());
                    ImGui::TextDisabled("Delta  %llu B (%llu)    Reuse  %llu B (%llu)",
                        static_cast<unsigned long long>(receipt.written_bytes),
                        static_cast<unsigned long long>(receipt.written_blocks),
                        static_cast<unsigned long long>(receipt.reused_bytes),
                        static_cast<unsigned long long>(receipt.reused_blocks));
                } else if (item.code && item.code->starts_with("live_")) {
                    for (const auto &detail : item.diagnostics) {
                        ImGui::TextWrapped("%s", localization::render(detail, language).c_str());
                    }
                }
            }
            for (const auto &item : result.items) {
                if (item.failure) {
                    ImGui::TextWrapped("%s", localization::render(item.failure->message, language).c_str());
                    break;
                }
            }
        }
    }

    void option_label(const std::string &label) {
        const auto offset = ImGui::GetContentRegionAvail().x * 0.40F;
        const auto start = ImGui::GetCursorPosX();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(label.c_str());
        if (ImGui::CalcTextSize(label.c_str()).x + ImGui::GetStyle().ItemSpacing.x < offset) {
            ImGui::SameLine(start + offset);
        }
        ImGui::SetNextItemWidth(-1);
    }

    bool format_button(const char *label, bool selected) {
        if (selected) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
        }
        const bool clicked = ImGui::Button(label);
        if (selected) {
            ImGui::PopStyleColor();
        }
        return clicked;
    }

    OutputAction draw_output_bar(
        std::string &directory, std::string &filename, bool busy, bool ready, std::string_view language) {
        const auto text = [language](std::string_view key) {
            return localization::translate(key, language);
        };
        const auto browse = text("ui.ExportDialog.browse");
        const auto close = text("ui.ExportDialog.close");
        const auto submit = text("ui.ModelExport.submit");
        const auto width = [](const std::string &label) {
            return ImGui::CalcTextSize(label.c_str()).x + 2 * ImGui::GetStyle().FramePadding.x;
        };
        const float gap = ImGui::GetStyle().ItemSpacing.x;
        const float available = ImGui::GetContentRegionAvail().x;
        const float actions = width(close) + width(submit) + 2 * gap;
        const bool stacked = available * 0.45F < actions + ImGui::GetFontSize() * 9;
        const float left = stacked ? available : available * 0.55F;
        const float right_x = ImGui::GetCursorPosX() + left + gap;
        ImGui::BeginDisabled(busy);
        ImGui::TextUnformatted(text("ui.ExportDialog.output_directory").c_str());
        if (!stacked) {
            ImGui::SameLine(right_x);
            ImGui::TextUnformatted(text("export.filename").c_str());
        }
        ImGui::SetNextItemWidth(left - width(browse) - gap);
        ImGui::InputTextWithHint("##destination", text("ui.ExportDialog.select_export_directory").c_str(), &directory);
        ImGui::SameLine();
        OutputAction action = OutputAction::none;
        if (ImGui::Button(browse.c_str())) {
            action = OutputAction::browse;
        }
        if (stacked) {
            ImGui::TextUnformatted(text("export.filename").c_str());
        } else {
            ImGui::SameLine(right_x);
        }
        ImGui::SetNextItemWidth(-actions);
        ImGui::InputText("##filename", &filename);
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button(close.c_str())) {
            action = OutputAction::close;
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(busy || !ready || directory.empty() || filename.empty());
        if (ui::primary_button(submit.c_str())) {
            action = OutputAction::submit;
        }
        ImGui::EndDisabled();
        return action;
    }

    std::string ExportPane::title() const {
        if (model_form_available()) {
            return text("ui.ModelExport.title");
        }
        if (inspection && formats.size() == 1) {
            return text("ui.ModelExport.submit") + " · " +
                localization::render(inspection->groups.front().binding.name, language);
        }
        return text("ui.ExportDialog.export_assets");
    }

    bool ExportPane::draw_outputs() const {
        ImGui::SeparatorText(text("ui.ModelExport.output").c_str());
        if (inspection->total > 1) {
            ImGui::TextWrapped("%s", text("ui.ExportDialog.samples").c_str());
        }
        for (std::size_t i = 0; i < formats.size(); ++i) {
            const auto &group = inspection->groups[i];
            if (group.exporters.empty()) {
                continue;
            }
            const auto &selection = formats[i];
            const auto &info = group.exporters[selection.index];
            std::string stem;
            diagnostics::Failure error;
            if (!exporting::output_name(
                    filename, group.sample_name, group.sample_sequence, inspection->total > 1, stem, error)) {
                ImGui::TextWrapped("%s", localization::render(error.message, language).c_str());
                return false;
            }
            ImGui::TextDisabled("%s · %llu",
                localization::render(info.name, language).c_str(),
                static_cast<unsigned long long>(group.count));
            const std::string prefix = request.targets.front().individual_directories ? stem + "/" : "";
            const auto file = [&](std::string_view extension, std::string_view suffix = {}) {
                ImGui::TextWrapped("%s", (prefix + exporting::primary_filename(stem, extension, suffix)).c_str());
            };
            if (info.format == "original") {
                ImGui::TextWrapped("%s", (prefix + "native-index.json").c_str());
                continue;
            }
            if (info.numbered_lods) {
                ImGui::TextWrapped("%s", (prefix + stem + " · glTF + BIN").c_str());
                ImGui::TextWrapped("%s", text("ui.ModelExport.gltf_layout").c_str());
            } else {
                file(info.format);
                if (info.format == "gltf") {
                    file("bin");
                }
            }
            const auto &values = selection.values.get<exporting::SettingsValue::object_t>();
            const auto enabled = [&](const char *key) {
                const auto found = values.find(key);
                return found != values.end() && found->second.is_boolean() && found->second.get<bool>();
            };
            if (enabled("channel_views")) {
                for (const auto suffix : {"_chR", "_chG", "_chB", "_chA"}) {
                    file("png", suffix);
                }
            }
            if (enabled("textures")) {
                const auto &encoding = values.at("texture_format");
                if (encoding.is_string()) {
                    ImGui::TextWrapped(
                        "%s", (prefix + text("ui.ModelExport.texture_pattern") + encoding.get<std::string>()).c_str());
                }
            }
        }
        return true;
    }

    bool ExportPane::draw() {
        if (model_form_available()) {
            return draw_model();
        }
        if (!inspection || formats.empty()) {
            ImGui::TextWrapped(
                "%s", text(inspecting_scope() ? "ui.ExportDialog.inspecting" : "ui.ExportDialog.empty").c_str());
            draw_status();
            return ImGui::Button(text("ui.ExportDialog.close").c_str());
        }
        const auto summary =
            localization::message("ui.ExportDialog.count", {inspection->total, inspection->unsupported});
        ImGui::TextWrapped("%s",
            (inspection->total == 1 ? inspection->groups.front().sample_name : localization::render(summary, language))
                .c_str());
        const bool busy = running() || directory;
        const auto lines = formats.size() > 1 || inspection->groups.front().exporters.empty()
            ? 11.0F
            : std::clamp(3.0F +
                      static_cast<float>(
                          inspection->groups.front().exporters[formats.front().index].settings.fields.size()),
                  5.0F,
                  11.0F);
        const float height = ImGui::GetFrameHeightWithSpacing() * lines;
        ImGui::BeginDisabled(busy);
        if (formats.size() == 1) {
            draw_formats(0);
        }
        if (ImGui::BeginChild(
                "##options", {ImGui::GetContentRegionAvail().x * 0.46F, height}, ImGuiChildFlags_Borders)) {
            ImGui::Checkbox(
                text("ui.Workspace.export_separate_folders").c_str(), &request.targets.front().individual_directories);
            for (std::size_t i = 0; i < formats.size(); ++i) {
                const auto &group = inspection->groups[i];
                ImGui::PushID(group.binding.id.c_str());
                const auto label =
                    localization::render(group.binding.name, language) + " · " + std::to_string(group.count);
                if (formats.size() == 1 || ImGui::CollapsingHeader(label.c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
                    if (formats.size() > 1) {
                        draw_formats(i);
                    }
                    draw_format(i);
                }
                ImGui::PopID();
            }
        }
        ImGui::EndChild();
        ImGui::EndDisabled();
        ImGui::SameLine();
        bool ready = false;
        if (ImGui::BeginChild("##outputs", {0, height}, ImGuiChildFlags_Borders)) {
            ready = draw_outputs();
            draw_status();
            if (report) {
                for (const auto &item : report->report.items) {
                    std::string path;
                    diagnostics::Failure encoding;
                    if (item.output && io::encode_path(*item.output, path, encoding)) {
                        ImGui::TextWrapped("%s", path.c_str());
                    } else {
                        ImGui::TextWrapped("%s", item.name.c_str());
                    }
                }
            }
        }
        ImGui::EndChild();
        const auto action = draw_output_bar(destination, filename, busy, ready, language);
        if (action == OutputAction::browse) {
            directory = FolderDialog::open();
        } else if (action == OutputAction::submit) {
            std::filesystem::path path;
            if (io::decode_path(destination, path, failure)) {
                begin_export(std::move(path));
            }
        }
        return action == OutputAction::close;
    }
}
