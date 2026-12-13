#include "material_details.hpp"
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
                index = *bound_material;
                model = this->snapshot->display_name;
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
        const auto &adaptation = material->adaptation;
        if (!adaptation || adaptation->selected >= adaptation->candidates.size()) {
            return;
        }
        const auto &instance = adaptation->candidates[adaptation->selected].instance;
        materials::ProgramKey key;
        diagnostics::Failure failure;
        if (!instance || !compiler.select(instance->algorithm, instance->program, instance->params, key, failure)) {
            return;
        }
        program = std::move(key);
        const auto descriptions = compiler.descriptions();
        const auto description = std::ranges::find(descriptions, *program, &materials::ProgramDescription::key);
        if (description == descriptions.end()) {
            return;
        }
        for (const auto &declaration : description->parameters) {
            if (declaration.editable) {
                const auto authored = instance->params.find(declaration.name);
                const auto &base = authored == instance->params.end() ? declaration.default_value : authored->second;
                parameters.push_back({declaration, base, base});
            }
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
        ImGui::TableSetupColumn("##slot", ImGuiTableColumnFlags_WidthFixed, edge * 1.7F);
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
            if (ImGui::Selectable(slot_name.c_str(),
                    selected_texture == row,
                    ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick,
                    {0, edge})) {
                selected_texture = row;
                if (ref &&
                    (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) || ImGui::IsKeyPressed(ImGuiKey_Enter))) {
                    inspector.show_asset(*ref, installation.get());
                }
            }
            if (ref && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) {
                ImGui::SetTooltip("%s", translated("ui.MaterialDetails.open_texture", language).c_str());
            }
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

    bool MaterialDetails::draw_overrides(std::string_view language) {
        bool changed = false;
        if (!ImGui::BeginTable("##overrides", 2, detail_table)) {
            return changed;
        }
        ImGui::TableSetupColumn("##parameter", ImGuiTableColumnFlags_WidthStretch, 1.15F);
        ImGui::TableSetupColumn("##value", ImGuiTableColumnFlags_WidthStretch, 1.0F);
        for (auto &row : parameters) {
            const auto &parameter = row.declaration;
            ImGui::PushID(parameter.name.c_str());
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            changed |= ImGui::Checkbox("##enabled", &row.enabled);
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) {
                ImGui::SetTooltip("%s", translated("ui.MaterialDetails.enable_override", language).c_str());
            }
            if (!row.enabled) {
                row.value = row.base;
            }
            ImGui::SameLine();
            const auto title = localization::render(parameter.label, language);
            ImGui::TextWrapped("%s", title.empty() ? parameter.name.c_str() : title.c_str());
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) {
                ImGui::SetTooltip("%s · %s", parameter.name.c_str(), parameter.type.hlsl().c_str());
            }
            ImGui::TableSetColumnIndex(1);
            const auto button_width = ImGui::GetFrameHeight();
            ImGui::BeginDisabled(!row.enabled);
            ImGui::SetNextItemWidth(
                std::max(1.0F, ImGui::GetContentRegionAvail().x - button_width - ImGui::GetStyle().ItemSpacing.x));
            changed |= draw_parameter_value(parameter, row.value);
            ImGui::SameLine();
            if (ui::tool_button(
                    "##reset", ui::Icon::restore, translated("ui.MaterialDetails.reset_override", language).c_str())) {
                row.enabled = false;
                row.value = row.base;
                changed = true;
            }
            ImGui::EndDisabled();
            ImGui::PopID();
        }
        ImGui::EndTable();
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
        if (material->name) {
            ImGui::TextWrapped("%s", material->name->c_str());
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
        if (program && ImGui::Button(translated("ui.MaterialDetails.open_program", language).c_str())) {
            inspector.show_program(*program);
        }

        ImGui::SeparatorText(translated("ui.MaterialDetails.parameters", language).c_str());
        if (!material->texture_slots.empty() &&
            ImGui::CollapsingHeader(
                translated("ui.MaterialDetails.textures", language).c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
            draw_textures(inspector, language);
        }
        if (!parameters.empty() &&
            ImGui::CollapsingHeader(
                translated("ui.MaterialDetails.overrides", language).c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::BeginDisabled(!can_edit);
            const bool changed = draw_overrides(language);
            ImGui::EndDisabled();
            if (applying) {
                ui::detail(translated("ui.MaterialDetails.applying", language).c_str());
            }
            if (!failure.code.empty()) {
                ImGui::TextWrapped("%s", localization::render(failure.message, language).c_str());
            }
            if (changed) {
                material::Values values;
                for (const auto &row : parameters) {
                    if (row.enabled) {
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
