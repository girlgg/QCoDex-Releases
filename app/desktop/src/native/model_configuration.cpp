#include "model_configuration.hpp"
#include <qcodex/application/preview.hpp>
#include <qcodex/io/file.hpp>
#include <qcodex/localization/catalog.hpp>
#include <imgui.h>
#include <algorithm>
#include <format>
#include <numeric>
#include <Windows.h>
#include <objbase.h>

namespace qcodex::desktop {
    namespace {
        std::string configuration_id() {
            GUID value{};
            if (CoCreateGuid(&value) != S_OK) {
                return {};
            }
            return std::format("model-{:08x}{:04x}{:04x}{:02x}{:02x}{:02x}{:02x}{:02x}{:02x}{:02x}{:02x}",
                value.Data1,
                value.Data2,
                value.Data3,
                value.Data4[0],
                value.Data4[1],
                value.Data4[2],
                value.Data4[3],
                value.Data4[4],
                value.Data4[5],
                value.Data4[6],
                value.Data4[7]);
        }
    }

    ModelConfigurationPane::ModelConfigurationPane(const Services &services, Publish publish)
        : services(services), publish(std::move(publish)), jobs(services.jobs, jobs::Lane::io) {
        reset();
    }

    void ModelConfigurationPane::reset() {
        draft = {};
        draft.id = configuration_id();
        assembled.reset();
        path.clear();
        name.fill(0);
        selected = 0;
        saved_revision = ++revision;
    }

    bool ModelConfigurationPane::dirty() const {
        return saved_revision != revision && !draft.inputs.empty();
    }

    void ModelConfigurationPane::add(const source::Registration &registration, const catalog::CatalogEntry &entry) {
        if (preparing.valid() || file) {
            return;
        }
        if (!draft.inputs.empty() &&
            (draft.registration != registration.id || draft.identity != registration.installation.identity)) {
            failure = {"source_mismatch", "Select models from the configuration's registered installation"};
            return;
        }
        draft.registration = registration.id;
        draft.identity = registration.installation.identity;
        if (draft.name.empty()) {
            draft.name = entry.name;
            std::ranges::copy(draft.name.substr(0, name.size() - 1), name.begin());
        }
        draft.inputs.push_back({entry.name, composition::NativeModelSource{entry.ref.asset_id, 0}, {entry.ref}});
        selected = draft.inputs.size() - 1;
        anchor.fill(0);
        ++revision;
        assembled.reset();
    }

    bool ModelConfigurationPane::save(diagnostics::Failure &error) {
        if (!dirty()) {
            return true;
        }
        if (path.empty()) {
            error = {"model_configuration_path", "Choose a name and save the model configuration"};
            return false;
        }
        std::string json;
        if (!composition::encode_configuration(draft, json, error) || !io::save_text_utf8(path, json, error)) {
            return false;
        }
        saved_revision = revision;
        return true;
    }

    void ModelConfigurationPane::prepare() {
        failure = {};
        preparing = jobs.launch("desktop.assemble-configuration",
            [services = services, config = draft](jobs::TaskContext &task) mutable -> tasks::Result<Prepared> {
            const auto stop = task.stop_token();
            diagnostics::Failure failure;
            source::Registration registration;
            if (!services.sources.library.inspect(config.registration, registration, failure, stop)) {
                return failure;
            }
            if (registration.installation.identity != config.identity) {
                return diagnostics::Failure{"source_mismatch", "The model configuration source changed"};
            }
            std::vector<std::shared_ptr<const composition::ModelDocument>> inputs;
            for (auto &input : config.inputs) {
                std::shared_ptr<const composition::ModelDocument> document;
                if (const auto *native = std::get_if<composition::NativeModelSource>(&input.selection)) {
                    catalog::CatalogEntry entry;
                    if (!services.workspace.catalog.asset(
                            registration.installation, native->asset_id, entry, failure, stop)) {
                        return failure;
                    }
                    if (!input.references.empty() && input.references.front() != entry.ref) {
                        return diagnostics::Failure{
                            "source_changed", "A model input no longer matches its full reference"};
                    }
                    asset::ModelReadOptions options;
                    options.lod = native->lod;
                    options.materials = options.shaders = options.images = true;
                    options.image_options.rgba = options.image_options.tone_map = true;
                    asset::GeometryPreviewSource source;
                    if (!services.workspace.catalog.geometry_preview(
                            registration.installation, entry.ref, options, source, failure, stop)) {
                        return failure;
                    }
                    composition::ModelPart part;
                    if (const auto *model = std::get_if<std::shared_ptr<const asset::SourceModel>>(&source)) {
                        part.source = *model;
                    } else if (const auto *projection =
                                   std::get_if<std::shared_ptr<const asset::SourceGeometryPreview>>(&source)) {
                        part.preview = *projection;
                    } else {
                        return diagnostics::Failure{"model_required", "A configuration input requires a model"};
                    }
                    auto created = std::make_shared<composition::ModelDocument>();
                    created->identity = entry.ref.identity;
                    created->selection = input.selection;
                    created->name = input.label;
                    created->logical_key = native->asset_id;
                    created->skeleton = part.skeleton();
                    if (created->skeleton) {
                        part.bone_map.resize(created->skeleton->bones.size());
                        std::iota(part.bone_map.begin(), part.bone_map.end(), 0u);
                    }
                    created->parts.push_back(std::move(part));
                    document = std::move(created);
                } else {
                    preview::Session preview;
                    preview::Request request;
                    request.configuration.values["decode_images"] = true;
                    if (!application::open_composition(services.workspace.previews,
                            services.workspace.characters,
                            services.workspace.weapons,
                            registration.id,
                            registration.installation,
                            input.selection,
                            std::move(request),
                            preview,
                            failure,
                            stop,
                            true)) {
                        return failure;
                    }
                    if (const auto snapshot = preview.snapshot()) {
                        if (const auto *value =
                                std::get_if<std::shared_ptr<const composition::ModelDocument>>(&snapshot->source)) {
                            document = *value;
                        }
                    }
                }
                if (!document) {
                    return diagnostics::Failure{"missing_model", "A configuration input did not produce a model"};
                }
                std::vector<asset::AssetRef> refs;
                for (const auto &part : document->parts) {
                    refs.push_back(part.asset_ref());
                }
                if (!input.references.empty() && input.references != refs) {
                    return diagnostics::Failure{"source_changed", "A configuration input's full references changed"};
                }
                input.references = std::move(refs);
                inputs.push_back(std::move(document));
            }
            Prepared result;
            if (!composition::assemble_configuration(config, inputs, result.assembly, failure, stop)) {
                return failure;
            }
            result.config = std::move(config);
            if (result.assembly.model) {
                const auto &model = result.assembly.model;
                if (!model->verify(failure)) {
                    return failure;
                }
                preview::Request request;
                request.previewer_id = "builtin.preview.model";
                request.origin = preview::composition_origin(registration.id, *model);
                preview::Session preview;
                if (!services.workspace.previews.adopt(
                        registration.installation, std::move(request), model, preview, failure, stop)) {
                    return failure;
                }
                result.preview = std::move(preview);
            }
            return result;
        });
    }

    void ModelConfigurationPane::poll() {
        if (file) {
            std::filesystem::path selected_path;
            if (file->take(selected_path, failure)) {
                file.reset();
                if (!selected_path.empty() && saving) {
                    const auto previous = path;
                    path = std::move(selected_path);
                    if (path.extension().empty()) {
                        path += L".qcmodels";
                    }
                    if (!save(failure)) {
                        path = previous;
                    }
                } else if (!selected_path.empty()) {
                    io::ReadOnlyFile input;
                    std::string json;
                    composition::ModelConfiguration loaded;
                    if (io::ReadOnlyFile::open(selected_path, input, failure) &&
                        io::load_text_utf8(input, json, failure, 4ull << 20) && input.verify(failure) &&
                        composition::decode_configuration(json, loaded, failure)) {
                        reset();
                        draft = std::move(loaded);
                        path = std::move(selected_path);
                        std::ranges::copy(draft.name.substr(0, name.size() - 1), name.begin());
                        prepare();
                    }
                }
            }
        }
        if (preparing.valid() && preparing.ready()) {
            auto result = preparing.get();
            preparing = {};
            if (!result) {
                failure = result.error();
            } else {
                auto prepared = std::move(result).value();
                draft = std::move(prepared.config);
                assembled = std::move(prepared.assembly);
                if (prepared.preview) {
                    publish(std::move(*prepared.preview));
                }
            }
        }
    }

    void ModelConfigurationPane::draw_inputs(std::string_view language) {
        for (std::size_t i = 0; i < draft.inputs.size(); ++i) {
            ImGui::PushID(static_cast<int>(i));
            const auto &input = draft.inputs[i];
            if (ImGui::Selectable(input.label.c_str(), selected == i)) {
                selected = i;
                anchor.fill(0);
                if (input.parent_anchor) {
                    std::ranges::copy(input.parent_anchor->substr(0, anchor.size() - 1), anchor.begin());
                }
            }
            if (assembled && i < assembled->placements.size() && assembled->placements[i].issue) {
                const auto &issue = *assembled->placements[i].issue;
                ImGui::TextWrapped("%s", localization::render(issue.message, language).c_str());
            }
            ImGui::PopID();
        }
        if (selected < draft.inputs.size()) {
            auto &input = draft.inputs[selected];
            if (ImGui::InputText(localization::translate("ui.AssemblyPane.attachment", language).c_str(),
                    anchor.data(),
                    anchor.size(),
                    ImGuiInputTextFlags_EnterReturnsTrue)) {
                input.parent_anchor = anchor.front() ? std::optional<std::string>{anchor.data()} : std::nullopt;
                ++revision;
            }
        }
    }

    void ModelConfigurationPane::draw(std::string_view language) {
        const auto text = [&](std::string_view key) {
            return localization::translate(key, language);
        };
        if (!failure.code.empty()) {
            ImGui::TextWrapped("%s", localization::render(failure.message, language).c_str());
        }
        ImGui::BeginDisabled(preparing.valid() || static_cast<bool>(file));
        ImGui::BeginDisabled(dirty());
        if (ImGui::Button(text("ui.SequencePane.new").c_str())) {
            reset();
        }
        ImGui::SameLine();
        if (ImGui::Button(text("ui.AssemblyPane.open").c_str())) {
            saving = false;
            file = FolderDialog::model_configuration(false);
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (!draft.inputs.empty() && ImGui::Button(text("ui.SequencePane.save").c_str())) {
            if (path.empty()) {
                saving = true;
                file = FolderDialog::model_configuration(true);
            } else {
                save(failure);
            }
        }
        if (ImGui::InputText(text("ui.AssemblyPane.name").c_str(), name.data(), name.size())) {
            draft.name = name.data();
            ++revision;
        }
        draw_inputs(language);
        if (!draft.inputs.empty() && ImGui::Button(text("ui.AssemblyPane.composition").c_str())) {
            prepare();
        }
        ImGui::EndDisabled();
    }
}
