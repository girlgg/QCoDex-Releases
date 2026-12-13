#include "export_pane.hpp"
#include <qcodex/application/export.hpp>
#include <qcodex/catalog/service.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/localization/catalog.hpp>
#include <qcodex/serialization/values.hpp>
#include <qcodex/serialization/json.hpp>
#include <imgui.h>
#include <algorithm>

namespace qcodex::desktop {
    ExportPane::ExportPane(const exporting::Service &service,
        const catalog::Service &catalog,
        jobs::Executor &executor,
        std::string language)
        : service(service), catalog(catalog), language(std::move(language)), tasks(executor, jobs::Lane::io) {
        constexpr std::string_view rule = "{name}";
        std::ranges::copy(rule, filename.begin());
    }

    std::string ExportPane::text(std::string_view id) const {
        return localization::translate(id, language);
    }

    bool ExportPane::select(source::SourceContext installation, exporting::Scope scope, bool with_model_form) {
        if (exporting_task.valid() || directory) {
            return false;
        }
        inspecting.cancel();
        reading_lods.cancel();
        reading_lods = {};
        model_lods.clear();
        model_drafts = {};
        prepare_model_form = with_model_form;
        request = {};
        request.installation = std::move(installation);
        request.scope = std::move(scope);
        inspection.reset();
        formats.clear();
        binding_request.reset();
        report.reset();
        failure = {};
        inspecting = tasks.launch("desktop.export-inspection",
            [service = &service, installation = request.installation, scope = request.scope](
                jobs::TaskContext &task) -> tasks::Result<exporting::Inspection> {
            exporting::Inspection result;
            diagnostics::Failure failure;
            if (!service->inspect(installation, scope, result, failure, task.stop_token())) {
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
        request.output = std::move(path);
        const auto *draft = model_draft(requested_format);
        request.filename = draft ? model_filename : filename.data();
        request.scope.generation = inspection->generation;
        request.selections.clear();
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
                    request.selections.push_back({group.binding.id, found->id, std::move(options)});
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
            request.selections.push_back({group.binding.id, format.id, std::move(options)});
        }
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
                inspection = std::move(result).value();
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
                if (std::exchange(selecting_model_directory, false)) {
                    if (!path.empty()) {
                        io::encode_path(path, model_directory, failure);
                    }
                } else if (!path.empty()) {
                    begin_export(std::move(path));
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
        selection.index = candidate;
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

    void ExportPane::draw_format(std::size_t index) {
        const auto &group = inspection->groups[index];
        auto &selected = formats[index];
        if (group.exporters.empty()) {
            return;
        }
        const auto selection = localization::render(group.exporters[selected.index].name, language);
        if (ImGui::BeginCombo("##export-format", selection.c_str())) {
            for (std::size_t i = 0; i < group.exporters.size(); ++i) {
                const auto label = localization::render(group.exporters[i].name, language);
                if (ImGui::Selectable(label.c_str(), i == selected.index)) {
                    binding_request.reset();
                    load_format(index, i);
                }
            }
            ImGui::EndCombo();
        }
        const auto &schema = group.exporters[selected.index].settings;
        for (const auto &field : schema.fields) {
            if (field.visible_when &&
                !serialization::equal_values(
                    selected.values.at(field.visible_when->field), field.visible_when->equals)) {
                continue;
            }
            ImGui::PushID(field.key.c_str());
            const auto label = localization::render(field.label, language);
            auto &value = selected.values[field.key];
            if (field.type == exporting::FieldType::boolean) {
                bool enabled = value.is_boolean() && value.get<bool>();
                if (ImGui::Checkbox(label.c_str(), &enabled)) {
                    value = enabled;
                }
            } else if (field.type == exporting::FieldType::integer) {
                std::int64_t entered = 0;
                serialization::read_integer_value(value, entered);
                if (ImGui::InputScalar(label.c_str(), ImGuiDataType_S64, &entered)) {
                    value = entered;
                }
            } else if (field.type == exporting::FieldType::real) {
                double entered = 0;
                if (value.is_double()) {
                    entered = value.get<double>();
                } else if (std::int64_t integral = 0; serialization::read_integer_value(value, integral)) {
                    entered = static_cast<double>(integral);
                }
                if (ImGui::InputDouble(label.c_str(), &entered)) {
                    value = entered;
                }
            } else if (field.type == exporting::FieldType::choice) {
                const auto key = value.is_string() ? value.get<std::string>() : std::string{};
                const auto found = std::ranges::find(field.choices, key, &exporting::Choice::value);
                const auto caption =
                    found == field.choices.end() ? std::string{} : localization::render(found->label, language);
                if (ImGui::BeginCombo(label.c_str(), caption.c_str())) {
                    for (const auto &choice : field.choices) {
                        const auto name = localization::render(choice.label, language);
                        if (ImGui::Selectable(name.c_str(), choice.value == key)) {
                            value = choice.value;
                        }
                    }
                    ImGui::EndCombo();
                }
            } else if (field.type == exporting::FieldType::asset_reference) {
                if (ImGui::Button(label.c_str())) {
                    binding_request = std::pair{index, field.key};
                }
                if (value.is_object()) {
                    ImGui::SameLine();
                    const auto &object = value.get<exporting::SettingsValue::object_t>();
                    if (const auto id = object.find("asset_id"); id != object.end() && id->second.is_string()) {
                        ImGui::TextUnformatted(id->second.get<std::string>().c_str());
                    }
                    ImGui::SameLine();
                    if (ImGui::SmallButton(text("ui.ExportDialog.restore_defaults").c_str())) {
                        value = field.default_value;
                        binding_request.reset();
                    }
                }
            }
            ImGui::PopID();
        }
    }

    void ExportPane::draw_report() const {
        if (!report) {
            return;
        }
        for (const auto &item : report->report.items) {
            std::string path;
            diagnostics::Failure encoding;
            if (item.output && io::encode_path(*item.output, path, encoding)) {
                ImGui::TextUnformatted(path.c_str());
            } else {
                ImGui::TextUnformatted(item.name.c_str());
            }
        }
    }

    void ExportPane::draw() {
        if (!failure.code.empty()) {
            ImGui::TextWrapped("%s", localization::render(failure.message, language).c_str());
        }
        if (inspection && !formats.empty()) {
            ImGui::BeginDisabled(exporting_task.valid() || static_cast<bool>(directory));
            for (std::size_t index = 0; index < formats.size(); ++index) {
                const auto &group = inspection->groups[index];
                const auto label = localization::render(group.binding.name, language) + " · " +
                    std::to_string(group.count) + "###" + group.binding.id;
                ImGui::PushID(static_cast<int>(index));
                if (ImGui::CollapsingHeader(label.c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
                    draw_format(index);
                }
                ImGui::PopID();
            }
            ImGui::InputText(text("ui.Workspace.export_filename_template").c_str(), filename.data(), filename.size());
            ImGui::Checkbox(text("ui.Workspace.export_separate_folders").c_str(), &request.individual_directories);
            if (ImGui::Button(text("ui.ExportDialog.select_export_directory").c_str())) {
                directory = FolderDialog::open();
            }
            ImGui::EndDisabled();
        }
        draw_report();
    }

}
