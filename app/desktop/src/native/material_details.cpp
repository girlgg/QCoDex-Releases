#include "material_details.hpp"
#include <format>
#include "model_materials.hpp"
#include "inspection.hpp"
#include "widgets.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/image/pixels.hpp>
#include <qcodex/localization/catalog.hpp>
#include <qcodex/preview/service.hpp>
#include <qcodex/vulkan/context.hpp>
#include <algorithm>

namespace qcodex::desktop {
    namespace {
        constexpr std::uint32_t thumbnail_edge = 64;
        constexpr ImGuiTableFlags detail_table =
            ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_NoSavedSettings;

        std::string translated(std::string_view name, std::string_view language) {
            return localization::translate(name, language);
        }

        bool ready_pixels(const asset::ImageData &data) {
            return data.pixel_width && data.pixel_height &&
                data.rgba.size() == std::uint64_t{data.pixel_width} * data.pixel_height * 4;
        }

        /// @brief 复用已冻结图像的显示像素，必要时解码普通二维平面中最接近缩略图大小的 mip。
        bool retained_pixels(const asset::ImageData &source,
            asset::ImageData &result,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            if (ready_pixels(source)) {
                result.pixel_width = source.pixel_width;
                result.pixel_height = source.pixel_height;
                result.rgba = source.rgba;
                return true;
            }
            const auto &mips = source.native_mips();
            if (source.dimension != asset::ImageDimension::d2 || mips.empty()) {
                return false;
            }
            const auto found = std::ranges::find_if(mips, [](const auto &mip) {
                return std::max(mip.width, mip.height) <= 2 * thumbnail_edge;
            });
            const auto &mip = found == mips.end() ? mips.back() : *found;
            image::PixelBuffer pixels;
            if (!image::decode_surface({mip.width, mip.height, source.dxgi_format, mip.bytes}, pixels, failure, stop) ||
                !image::display_rgba8(
                    pixels.bytes, pixels.width, pixels.height, pixels.dxgi_format, result.rgba, failure, {}, stop)) {
                return false;
            }
            result.pixel_width = pixels.width;
            result.pixel_height = pixels.height;
            return true;
        }

        void fact(std::string_view label, std::string_view value) {
            if (value.empty()) {
                return;
            }
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextUnformatted(label.data(), label.data() + label.size());
            ImGui::TableSetColumnIndex(1);
            ImGui::TextWrapped("%.*s", static_cast<int>(value.size()), value.data());
        }

        std::string image_key(std::string_view key) {
            if (key.empty() || key.starts_with("0x") || key.find_first_not_of("0123456789abcdefABCDEF") != key.npos) {
                return std::string(key);
            }
            return "0x" + std::string(key);
        }

        bool draw_parameter_value(const materials::Parameter &parameter, material::Value &value) {
            return std::visit([&](auto &components) {
                using Scalar = typename std::decay_t<decltype(components)>::value_type;
                if (parameter.ui == materials::ParameterUi::toggle && components.size() == 1) {
                    bool checked = components.front() != 0;
                    if (ImGui::Checkbox("##value", &checked)) {
                        components.front() = static_cast<Scalar>(checked);
                        return true;
                    }
                    return false;
                }
                if constexpr (std::same_as<Scalar, float>) {
                    if (parameter.ui == materials::ParameterUi::color && components.size() == 3) {
                        ImGui::ColorEdit3("##value",
                            components.data(),
                            ImGuiColorEditFlags_NoPicker | ImGuiColorEditFlags_Float | ImGuiColorEditFlags_DisplayRGB);
                        return ImGui::IsItemDeactivatedAfterEdit();
                    }
                }
                constexpr auto type = std::same_as<Scalar, float> ? ImGuiDataType_Float
                    : std::same_as<Scalar, std::uint32_t>         ? ImGuiDataType_U32
                                                                  : ImGuiDataType_S32;
                ImGui::InputScalarN("##value",
                    type,
                    components.data(),
                    static_cast<int>(components.size()),
                    nullptr,
                    nullptr,
                    std::same_as<Scalar, float> ? "%.4g" : nullptr);
                return ImGui::IsItemDeactivatedAfterEdit();
            }, value);
        }
    }

    MaterialDetails::MaterialDetails(NativeDesktop &desktop,
        std::shared_ptr<vulkan::Context> context,
        jobs::TaskScope &jobs,
        const catalog::Service &catalog,
        std::shared_ptr<const source::SourceContext> installation,
        std::shared_ptr<const preview::Snapshot> snapshot,
        std::optional<std::uint32_t> bound_material,
        const materials::Compiler &compiler)
        : desktop(desktop), context(std::move(context)), jobs(jobs), catalog(catalog),
          installation(std::move(installation)), snapshot(std::move(snapshot)) {
        std::uint32_t index = 0;
        if (bound_material) {
            const auto *source = std::get_if<std::shared_ptr<const asset::SourceModel>>(&this->snapshot->source);
            if (source && *source && (*source)->appearance) {
                receipt = source->get();
                appearance = std::shared_ptr<const asset::AppearanceData>(*source, &*(*source)->appearance);
            } else if (const auto *projection =
                           std::get_if<std::shared_ptr<const asset::SourceGeometryPreview>>(&this->snapshot->source);
                projection && *projection && (*projection)->appearance) {
                receipt = projection->get();
                appearance = std::shared_ptr<const asset::AppearanceData>(*projection, &*(*projection)->appearance);
            }
            index = *bound_material;
            model = this->snapshot->display_name;
            if (receipt) {
                material_path = receipt->path;
            }
        } else if (const auto *source =
                       std::get_if<std::shared_ptr<const asset::SourceMaterial>>(&this->snapshot->source);
            source && *source) {
            receipt = source->get();
            appearance = std::shared_ptr<const asset::AppearanceData>(*source, &(*source)->appearance);
            index = (*source)->material;
            material_path = (*source)->asset.source_path;
        }
        if (!appearance || index >= appearance->materials.size()) {
            return;
        }
        material = &appearance->materials[index];
        display_name = material->name;
        lookup = material_label_key(*receipt, material->logical_key, index);
        const auto &adaptation = material->adaptation;
        if (!adaptation || adaptation->selected >= adaptation->candidates.size()) {
            return;
        }
        const auto &resolution = adaptation->candidates[adaptation->selected];
        technique = resolution.technique;
        const auto &instance = resolution.instance;
        if (!instance) {
            if (resolution.diagnostic) {
                inspection_failure = {resolution.diagnostic->code, resolution.diagnostic->message};
            }
            return;
        }
        if (!application::inspect_material(compiler, *instance, inspection, inspection_failure)) {
            return;
        }
        const auto &description = inspection.program->description;
        program = description.key;
        for (const auto &declaration : description.parameters) {
            const auto authored = instance->params.find(declaration.name);
            const bool supplied = authored != instance->params.end();
            const auto &base = supplied ? authored->second : declaration.default_value;
            parameters.push_back({declaration, base, base, false, supplied});
        }
    }

    MaterialDetails::~MaterialDetails() {
        for (auto &[image, thumbnail] : thumbnails) {
            thumbnail.work.cancel();
        }
    }

    const asset::AssetRef *MaterialDetails::texture_reference(const asset::MaterialImage &image) const {
        if (image.source_asset_id.empty()) {
            return nullptr;
        }
        const auto found = std::ranges::find(receipt->dependencies, image.source_asset_id, &asset::AssetRef::asset_id);
        return found == receipt->dependencies.end() ? nullptr : &*found;
    }

    void MaterialDetails::draw_thumbnail(std::uint32_t image, ImVec2 position, float edge) {
        auto it = thumbnails.find(image);
        if (it == thumbnails.end()) {
            Thumbnail thumbnail;
            thumbnail.work = jobs.launch("desktop.material-thumbnail",
                [appearance = appearance,
                    snapshot = snapshot,
                    receipt = receipt,
                    image,
                    catalog = &catalog,
                    installation = installation](jobs::TaskContext &task) -> tasks::Result<Thumbnail::Pixels> {
                const auto stop = task.stop_token();
                Thumbnail::Pixels result;
                auto &pixels = result.image;
                diagnostics::Failure failure;
                if (!retained_pixels(appearance->images[image].description, pixels, failure, stop)) {
                    if (stop.stop_requested()) {
                        return diagnostics::cancellation_failure();
                    }
                    const auto *origin = std::get_if<preview::AssetOrigin>(&snapshot->request.origin);
                    if (!origin || !installation) {
                        return diagnostics::Failure{"no_thumbnail", {}};
                    }
                    asset::ImageReadOptions options;
                    options.rgba = true;
                    options.native_mips = false;
                    options.middle_slice = true;
                    options.max_edge = thumbnail_edge;
                    auto decoded_source = std::make_shared<asset::SourceMaterialImage>();
                    if (!catalog->material_image(*installation,
                            origin->asset,
                            *receipt,
                            *appearance,
                            image,
                            *decoded_source,
                            failure,
                            options,
                            stop)) {
                        return failure;
                    }
                    const auto &decoded = decoded_source->image.description;
                    if (!ready_pixels(decoded)) {
                        return diagnostics::Failure{"no_thumbnail", {}};
                    }
                    pixels.pixel_width = decoded.pixel_width;
                    pixels.pixel_height = decoded.pixel_height;
                    pixels.rgba = std::move(decoded_source->image.description.rgba);
                    result.source = std::move(decoded_source);
                }
                if (!image::resize_rgba8(pixels.rgba,
                        pixels.pixel_width,
                        pixels.pixel_height,
                        thumbnail_edge,
                        image::ResizeFilter::triangle,
                        failure,
                        stop)) {
                    return failure;
                }
                return result;
            });
            it = thumbnails.emplace(image, std::move(thumbnail)).first;
        }
        auto &thumbnail = it->second;
        if (thumbnail.work.valid() && thumbnail.work.ready()) {
            auto result = thumbnail.work.get();
            thumbnail.work = {};
            diagnostics::Failure failure;
            if (result && preview::verify_source(snapshot->source, failure) &&
                (!result.value().source || !result.value().source->lease ||
                    result.value().source->lease->verify(failure))) {
                const auto &pixels = result.value().image;
                try {
                    thumbnail.texture = std::make_shared<DisplayTexture>(
                        context, VkExtent2D{pixels.pixel_width, pixels.pixel_height}, pixels.rgba);
                } catch (const vulkan::Error &) {
                    thumbnail.texture.reset();
                }
            }
        }
        auto *draw = ImGui::GetWindowDrawList();
        const ImVec2 end{position.x + edge, position.y + edge};
        draw->AddRectFilled(position, end, ImGui::GetColorU32(ImGuiCol_FrameBg));
        draw->AddRect(position, end, ImGui::GetColorU32(ImGuiCol_Border));
        if (!thumbnail.texture) {
            return;
        }
        const auto id = DisplayTexture::sample(desktop, thumbnail.texture);
        if (id == ImTextureID_Invalid) {
            return;
        }
        const auto size = thumbnail.texture->size();
        const float ratio = edge / static_cast<float>(std::max(size.width, size.height));
        const ImVec2 padding{(edge - size.width * ratio) * 0.5F, (edge - size.height * ratio) * 0.5F};
        draw->AddImage(id, {position.x + padding.x, position.y + padding.y}, {end.x - padding.x, end.y - padding.y});
    }

    void MaterialDetails::draw_textures(Inspection &inspector, std::string_view language) {
        if (!ImGui::BeginTable("##texture-slots", 2, detail_table)) {
            return;
        }
        const float edge = ImGui::GetTextLineHeight() * 2.25F;
        ImGui::TableSetupColumn("##slot", ImGuiTableColumnFlags_WidthFixed, edge * 3.15F);
        ImGui::TableSetupColumn("##texture", ImGuiTableColumnFlags_WidthStretch);
        for (std::size_t row = 0; row < material->texture_slots.size(); ++row) {
            const auto &slot = material->texture_slots[row];
            const auto *image =
                slot.image && *slot.image < appearance->images.size() ? &appearance->images[*slot.image] : nullptr;
            const auto *ref = image ? texture_reference(*image) : nullptr;
            ImGui::PushID(static_cast<int>(row));
            ImGui::TableNextRow(ImGuiTableRowFlags_None, edge + ImGui::GetStyle().CellPadding.y * 2);
            ImGui::TableSetColumnIndex(0);
            const auto slot_name =
                localization::render(localization::message("ui.MaterialDetails.slot", {slot.index}), language);
            std::string usage, inputs;
            if (slot.image) {
                const auto found = inspection.image_inputs.find(*slot.image);
                if (found != inspection.image_inputs.end()) {
                    for (const auto &name : found->second) {
                        if (!inputs.empty()) {
                            inputs += ", ";
                            usage += " / ";
                        }
                        inputs += name;
                        const auto layer =
                            name.size() > 3 && name[0] == 'l' && name[1] >= '1' && name[1] <= '9' && name[2] == '_';
                        const auto semantic = layer ? name.substr(3) : name;
                        if (layer) {
                            usage += name.substr(0, 2) + " ";
                        }
                        const auto id = "ui.MaterialDetails.input_" + semantic;
                        const auto label = localization::translate(id, language);
                        usage += label.empty() || label == id ? semantic : label;
                    }
                }
            }
            const auto origin = ImGui::GetCursorScreenPos();
            if (ImGui::Selectable("##select",
                    selected_texture == row,
                    ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick,
                    {0, edge})) {
                selected_texture = row;
                if (ref &&
                    (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) || ImGui::IsKeyPressed(ImGuiKey_Enter))) {
                    inspector.show_asset(*ref, installation.get());
                }
            }
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) {
                ImGui::BeginTooltip();
                ImGui::TextUnformatted(slot_name.c_str());
                if (!inputs.empty()) {
                    ImGui::TextUnformatted(inputs.c_str());
                }
                for (const auto resource : slot.resources) {
                    ImGui::Text("%s %u", translated("ui.MaterialDetails.resource", language).c_str(), resource);
                }
                if (image) {
                    const auto &data = image->description;
                    ImGui::Text(
                        "%u × %u   DXGI %u   Mip %u", data.width, data.height, data.dxgi_format, data.mip_count);
                }
                if (slot.diagnostic) {
                    ImGui::TextUnformatted(localization::render(slot.diagnostic->message, language).c_str());
                }
                if (ref) {
                    ImGui::TextUnformatted(translated("ui.MaterialDetails.open_texture", language).c_str());
                }
                ImGui::EndTooltip();
            }
            if (program && !inputs.empty() && ImGui::BeginPopupContextItem("##input")) {
                for (const auto &input : inspection.image_inputs.at(*slot.image)) {
                    if (ImGui::MenuItem(input.c_str())) {
                        inspector.show_program(*program, input);
                    }
                }
                ImGui::EndPopup();
            }
            ImGui::SetCursorScreenPos(origin);
            ImGui::TextWrapped(
                "%s", (usage.empty() ? translated("ui.MaterialDetails.unknown_input", language) : usage).c_str());
            ImGui::TextDisabled("%s", slot_name.c_str());
            if (ImGui::TableSetColumnIndex(1)) {
                const auto position = ImGui::GetCursorScreenPos();
                if (image && ImGui::IsRectVisible(position, {position.x + edge, position.y + edge})) {
                    draw_thumbnail(*slot.image, position, edge);
                }
                ImGui::Dummy({edge, edge});
                const float line = ImGui::GetTextLineHeight();
                const bool named =
                    image && image->description.name && *image->description.name != image->description.logical_key;
                ImGui::SetCursorScreenPos({position.x + edge + ImGui::GetStyle().ItemSpacing.x,
                    position.y + (edge - (named ? line + ImGui::GetTextLineHeightWithSpacing() : line)) * 0.5F});
                ImGui::BeginGroup();
                if (image) {
                    const auto &data = image->description;
                    if (named) {
                        ImGui::TextUnformatted(data.name->c_str());
                    }
                    ImGui::TextUnformatted(image_key(data.logical_key).c_str());
                } else {
                    ImGui::TextDisabled("%s", translated("ui.MaterialDetails.unresolved_texture", language).c_str());
                }
                ImGui::EndGroup();
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }

    bool MaterialDetails::draw_overrides(Inspection &inspector, std::string_view language, bool can_edit) {
        bool changed = false;
        const auto label = [&](const char *id) {
            return translated(id, language);
        };
        filter.Draw(
            label("ui.MaterialDetails.filter").c_str(), std::max(70.0f, ImGui::GetContentRegionAvail().x - 155.0f));
        ImGui::SameLine();
        ImGui::BeginDisabled(!can_edit || std::ranges::none_of(parameters, &ParameterRow::enabled));
        if (ImGui::SmallButton(label("ui.MaterialDetails.reset_all").c_str())) {
            restore({});
            changed = true;
        }
        ImGui::EndDisabled();
        const auto group = [](const auto &row) {
            if (row.declaration.editable) {
                return 0;
            }
            const auto &key = row.declaration.name;
            if (key.size() > 3 && key[0] == 'l' && key[1] >= '1' && key[1] <= '3' && key[2] == '_') {
                return key[1] - '0' + 1;
            }
            if (key.starts_with("use_") || key.starts_with("bind_")) {
                return 5;
            }
            return 1;
        };
        constexpr std::array groups{"ui.MaterialDetails.overrides",
            "ui.MaterialDetails.effective",
            "ui.MaterialDetails.layer1",
            "ui.MaterialDetails.layer2",
            "ui.MaterialDetails.layer3",
            "ui.MaterialDetails.switches"};
        for (int n = 0; n < static_cast<int>(groups.size()); ++n) {
            const auto visible = [&](const auto &row) {
                return group(row) == n &&
                    (filter.PassFilter(row.declaration.name.c_str()) ||
                        filter.PassFilter(localization::render(row.declaration.label, language).c_str()));
            };
            if (std::ranges::none_of(parameters, visible)) {
                continue;
            }
            ImGui::PushID(n);
            if (filter.IsActive()) {
                ImGui::SetNextItemOpen(true);
            }
            if (ImGui::CollapsingHeader(label(groups[n]).c_str(), n <= 1 ? ImGuiTreeNodeFlags_DefaultOpen : 0) &&
                ImGui::BeginTable("##values", 2, detail_table)) {
                ImGui::TableSetupColumn("##parameter", ImGuiTableColumnFlags_WidthStretch, 1.15F);
                ImGui::TableSetupColumn("##value", ImGuiTableColumnFlags_WidthStretch, 1.0F);
                for (auto &row : parameters) {
                    if (!visible(row)) {
                        continue;
                    }
                    const auto &parameter = row.declaration;
                    ImGui::PushID(parameter.name.c_str());
                    ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    if (parameter.editable) {
                        ImGui::BeginDisabled(!can_edit);
                        changed |= ImGui::Checkbox("##enabled", &row.enabled);
                        if (!row.enabled) {
                            row.value = row.base;
                        }
                        ImGui::EndDisabled();
                        ImGui::SameLine();
                    }
                    const auto title = localization::render(parameter.label, language);
                    ImGui::TextWrapped("%s", title.empty() ? parameter.name.c_str() : title.c_str());
                    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) {
                        ImGui::SetTooltip("%s · %s · %s",
                            parameter.name.c_str(),
                            parameter.type.hlsl().c_str(),
                            label(row.supplied ? "ui.MaterialDetails.supplied" : "ui.MaterialDetails.default").c_str());
                    }
                    if (program && ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
                        inspector.show_program(*program, parameter.name);
                    }
                    ImGui::TableSetColumnIndex(1);
                    if (!parameter.editable) {
                        std::string text;
                        std::visit([&](const auto &values) {
                            for (const auto v : values) {
                                if (!text.empty()) {
                                    text += ", ";
                                }
                                text += std::format("{}", v);
                            }
                        }, row.value);
                        ImGui::TextWrapped("%s", text.c_str());
                    } else {
                        ImGui::BeginDisabled(!can_edit || !row.enabled);
                        ImGui::SetNextItemWidth(std::max(1.0F,
                            ImGui::GetContentRegionAvail().x - ImGui::GetFrameHeight() -
                                ImGui::GetStyle().ItemSpacing.x));
                        changed |= draw_parameter_value(parameter, row.value);
                        ImGui::SameLine();
                        if (ui::tool_button(
                                "##reset", ui::Icon::restore, label("ui.MaterialDetails.reset_override").c_str())) {
                            row.enabled = false;
                            row.value = row.base;
                            changed = true;
                        }
                        ImGui::EndDisabled();
                    }
                    ImGui::PopID();
                }
                ImGui::EndTable();
            }
            ImGui::PopID();
        }
        return changed;
    }

    std::optional<material::Values> MaterialDetails::draw(Inspection &inspector,
        std::string_view language,
        std::optional<std::uint32_t> model_slot,
        bool can_edit,
        bool applying,
        const diagnostics::Failure &failure) {
        if (!material) {
            return std::nullopt;
        }
        ImGui::SeparatorText(translated("ui.MaterialDetails.information", language).c_str());
        const auto key = image_key(material->logical_key);
        if (display_name) {
            ImGui::TextWrapped("%s", display_name->c_str());
        } else if (!model_slot && !snapshot->display_name.empty() && snapshot->display_name != key &&
            snapshot->display_name != material->logical_key) {
            ImGui::TextWrapped("%s", snapshot->display_name.c_str());
        }
        if (ImGui::BeginTable("##material-facts", 2, detail_table)) {
            ImGui::TableSetupColumn("##field", ImGuiTableColumnFlags_WidthStretch, 0.75F);
            ImGui::TableSetupColumn("##value", ImGuiTableColumnFlags_WidthStretch, 2.0F);
            fact(translated("ui.MaterialDetails.key", language), key);
            if (!material_path.empty()) {
                const auto source = material_path.filename().u8string();
                fact(translated(model_slot ? "ui.MaterialDetails.model_source" : "ui.MaterialDetails.source", language),
                    {reinterpret_cast<const char *>(source.data()), source.size()});
            }
            if (model_slot) {
                fact(translated("ui.MaterialDetails.model", language), model);
                fact(translated("ui.MaterialDetails.bound_slot", language), std::to_string(*model_slot));
            }
            ImGui::EndTable();
        }
        if (!inspection_failure.code.empty()) {
            ui::detail(localization::render(inspection_failure.message, language).c_str());
        }
        bool changed = false;
        if (ImGui::BeginTabBar("##material-details")) {
            if (ImGui::BeginTabItem(translated("ui.MaterialDetails.parameters", language).c_str())) {
                if (parameters.empty()) {
                    ui::detail(translated("ui.MaterialDetails.no_parameters", language).c_str());
                } else {
                    changed = draw_overrides(inspector, language, can_edit);
                }
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(translated("ui.MaterialDetails.textures", language).c_str())) {
                draw_textures(inspector, language);
                ImGui::EndTabItem();
            }
            if (program && ImGui::BeginTabItem(translated("ui.MaterialDetails.implementation", language).c_str())) {
                ImGui::TextWrapped("%s / %s", program->algorithm.c_str(), program->program.c_str());
                ImGui::TextWrapped("%s", program->variant.c_str());
                if (technique) {
                    ImGui::Text("Technique %u", *technique);
                }
                if (ImGui::Button(translated("ui.MaterialDetails.open_program", language).c_str())) {
                    inspector.show_program(*program);
                }
                for (const auto &phase : inspection.program->phases) {
                    ImGui::PushID(&phase);
                    ImGui::SeparatorText(phase.name.c_str());
                    for (const auto &entry : phase.entries) {
                        if (ImGui::Selectable(entry.name.c_str())) {
                            inspector.show_program(*program, entry.name, phase.name);
                        }
                    }
                    ImGui::PopID();
                }
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(translated("ui.MaterialDetails.native", language).c_str())) {
                for (const auto &item : material->constants) {
                    std::string bytes;
                    for (auto byte : item.bytes) {
                        bytes += std::format("{:02X} ", byte);
                    }
                    ImGui::TextDisabled("%s %u · %s %u",
                        translated("ui.MaterialDetails.resource", language).c_str(),
                        item.resource,
                        translated("ui.MaterialDetails.value_slot", language).c_str(),
                        item.slot);
                    ImGui::TextWrapped("%s", bytes.c_str());
                }
                if (!material->inspection_json.empty()) {
                    if (ImGui::CollapsingHeader("JSON")) {
                        ImGui::PushTextWrapPos();
                        ImGui::TextUnformatted(material->inspection_json.c_str());
                        ImGui::PopTextWrapPos();
                    }
                } else if (material->constants.empty()) {
                    ui::detail(translated("ui.MaterialDetails.no_native", language).c_str());
                }
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
            if (applying) {
                ui::detail(translated("ui.MaterialDetails.applying", language).c_str());
            }
            if (!failure.code.empty()) {
                ImGui::TextWrapped("%s", localization::render(failure.message, language).c_str());
            }
            if (changed) {
                material::Values values;
                for (const auto &row : parameters) {
                    if (row.declaration.editable && row.enabled) {
                        values.emplace(row.declaration.name, row.value);
                    }
                }
                return values;
            }
        }
        return std::nullopt;
    }

    void MaterialDetails::restore(const material::Values &values) {
        for (auto &row : parameters) {
            const auto value = values.find(row.declaration.name);
            row.enabled = value != values.end();
            row.value = row.enabled ? value->second : row.base;
        }
    }
}
