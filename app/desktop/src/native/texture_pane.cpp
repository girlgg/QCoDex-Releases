#include "texture_pane.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/localization/catalog.hpp>
#include <qcodex/vulkan/context.hpp>
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <format>

namespace qcodex::desktop {
    namespace {
        constexpr unsigned rgb = 7, alpha = 8;

        std::string text(std::string_view id, std::string_view language) {
            return localization::translate(id, language);
        }

        /// @brief 生成紧密显示 RGBA8，保留原始显示平面；组合通道保留自身分量位置。
        bool display_channels(
            const asset::ImageData &image, unsigned mask, std::vector<std::uint8_t> &pixels, std::stop_token stop) {
            pixels.resize(image.rgba.size());
            const unsigned color = mask & rgb;
            const bool blend_alpha = color && (mask & alpha);
            const bool grayscale = std::has_single_bit(color) || !color;
            const auto gray_component = std::countr_zero(color ? color : alpha);
            const std::size_t row_size = static_cast<std::size_t>(image.pixel_width) * 4;
            for (std::size_t row = 0; row < pixels.size(); row += row_size) {
                if (stop.stop_requested()) {
                    return false;
                }
                for (std::size_t i = row; i < row + row_size; i += 4) {
                    if (grayscale) {
                        const auto value = image.rgba[i + gray_component];
                        pixels[i] = pixels[i + 1] = pixels[i + 2] = value;
                    } else {
                        for (unsigned component = 0; component < 3; ++component) {
                            pixels[i + component] = color & (1U << component) ? image.rgba[i + component] : 0;
                        }
                    }
                    pixels[i + 3] = blend_alpha ? image.rgba[i + 3] : 255;
                }
            }
            return !stop.stop_requested();
        }

        void fact(const std::string &label, std::string_view value) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextWrapped("%s", label.c_str());
            ImGui::TableSetColumnIndex(1);
            ImGui::TextWrapped("%.*s", static_cast<int>(value.size()), value.data());
        }

        std::string format_name(const asset::ImageData &image) {
            switch (image.dxgi_format) {
            case 28:
                return "RGBA8 UNORM";
            case 29:
                return "RGBA8 sRGB";
            case 71:
                return "BC1 UNORM";
            case 72:
                return "BC1 sRGB";
            case 74:
                return "BC2 UNORM";
            case 75:
                return "BC2 sRGB";
            case 77:
                return "BC3 UNORM";
            case 78:
                return "BC3 sRGB";
            case 80:
                return "BC4 UNORM";
            case 81:
                return "BC4 SNORM";
            case 83:
                return "BC5 UNORM";
            case 84:
                return "BC5 SNORM";
            case 95:
                return "BC6H UF16";
            case 96:
                return "BC6H SF16";
            case 98:
                return "BC7 UNORM";
            case 99:
                return "BC7 sRGB";
            default:
                return std::format("DXGI {}", image.dxgi_format);
            }
        }

        ImU32 canvas_tone(float contrast) {
            const auto base = ImGui::GetStyleColorVec4(ImGuiCol_WindowBg);
            const auto ink = ImGui::GetStyleColorVec4(ImGuiCol_Text);
            return ImGui::GetColorU32({std::lerp(base.x, ink.x, contrast),
                std::lerp(base.y, ink.y, contrast),
                std::lerp(base.z, ink.z, contrast),
                1.0F});
        }

        /// @brief 只在图像与当前画布相交的区域绘制透明度底板，格子使用逻辑像素。
        void draw_checker(ImDrawList &draw, ImVec2 first, ImVec2 last, ImVec2 origin, ImVec2 end) {
            const float tile = ImGui::GetTextLineHeight() * 0.55F;
            const ImVec2 clip_min{std::max(first.x, origin.x), std::max(first.y, origin.y)};
            const ImVec2 clip_max{std::min(last.x, end.x), std::min(last.y, end.y)};
            if (clip_min.x >= clip_max.x || clip_min.y >= clip_max.y) {
                return;
            }
            const auto square = canvas_tone(0.23F);
            draw.AddRectFilled(clip_min, clip_max, canvas_tone(0.10F));
            const int first_row = static_cast<int>(std::floor((clip_min.y - first.y) / tile));
            const int first_column = static_cast<int>(std::floor((clip_min.x - first.x) / tile));
            draw.PushClipRect(clip_min, clip_max, true);
            for (int row = first_row; first.y + row * tile < clip_max.y; ++row) {
                for (int column = first_column + ((first_column + row) & 1); first.x + column * tile < clip_max.x;
                    column += 2) {
                    const ImVec2 position{first.x + column * tile, first.y + row * tile};
                    draw.AddRectFilled(position, {position.x + tile, position.y + tile}, square);
                }
            }
            draw.PopClipRect();
        }
    }

    TexturePane::TexturePane(NativeDesktop &desktop,
        std::shared_ptr<vulkan::Context> context,
        jobs::Executor &executor,
        preview::Session session)
        : desktop(desktop), context(std::move(context)), jobs(executor, jobs::Lane::cpu), session(std::move(session)) {}

    TexturePane::~TexturePane() {
        cancel_upgrade();
        display_pixels.cancel();
    }

    void TexturePane::set_source(
        std::shared_ptr<const asset::SourceImage> image, const preview::Configuration &config) {
        if (generation != session.generation()) {
            cancel_upgrade();
            attempted = false;
            generation = session.generation();
        }
        configuration = config;
        requested_mip.reset();
        request_failure = {};
        last_read = std::move(image);
        const auto &data = last_read->image;
        if (data.diagnostic) {
            image_failure = {data.diagnostic->code, data.diagnostic->message};
            return;
        }
        if (!data.pixel_width || !data.pixel_height || data.rgba.size() % 4 != 0 ||
            data.rgba.size() / 4 != static_cast<std::uint64_t>(data.pixel_width) * data.pixel_height) {
            image_failure = {"invalid_image", localization::message("ui.TexturePane.no_pixels")};
            return;
        }
        image_failure = {};
        source = last_read;
        start_display();
    }

    void TexturePane::start_display() {
        display_pixels.cancel();
        display_pixels = {};
        candidate = {};
        display_failure = {};
        if (!source || !channel_mask || (shown.source == source && shown.mask == channel_mask)) {
            return;
        }
        display_pixels = jobs.launch("desktop.texture-channels",
            [image = source, mask = channel_mask](jobs::TaskContext &task) -> tasks::Result<std::vector<std::uint8_t>> {
            std::vector<std::uint8_t> pixels;
            if (!display_channels(image->image, mask, pixels, task.stop_token())) {
                return diagnostics::cancellation_failure();
            }
            return pixels;
        });
    }

    bool TexturePane::preparing() const {
        return upgrade.id() || upgrading_display || display_pixels.valid() || candidate.texture;
    }

    void TexturePane::cancel_upgrade() {
        if (upgrade.id()) {
            upgrade.close();
            upgrade = {};
        }
        if (upgrading_display) {
            display_pixels.cancel();
            display_pixels = {};
            candidate = {};
            last_read = source = shown.source;
            upgrading_display = false;
        }
    }

    void TexturePane::poll_upgrade(const preview::Service &previews, const source::SourceContext &installation) {
        if (upgrade.id()) {
            if (upgrade.status() == preview::Status::loading) {
                return;
            }
            auto ready = upgrade.snapshot();
            auto error = upgrade.error();
            upgrade.close();
            upgrade = {};
            if (!ready) {
                if (error) {
                    request_failure = std::move(*error);
                }
                return;
            }
            const auto *image = std::get_if<std::shared_ptr<const asset::SourceImage>>(&ready->source);
            if (!image || !*image || (*image)->asset != source->asset || (*image)->image.selected_mip != 0 ||
                !preview::verify_source(ready->source, request_failure)) {
                return;
            }
            set_source(*image, configuration);
            upgrading_display = display_pixels.valid();
            return;
        }
        if (attempted || !source || source != shown.source || !source->image.mip_selectable ||
            !source->image.automatic_mip_upgrade || !source->image.selected_mip.value_or(0) ||
            !configuration.values.at("mip").is_null()) {
            return;
        }
        const auto base = session.snapshot();
        if (!base || base->read_generation != generation) {
            return;
        }
        attempted = true;
        auto request = base->request;
        request.configuration.values["mip"] = 0;
        if (previews.open(installation, std::move(request), upgrade, request_failure)) {
            jobs.manage(upgrade.task().view());
        }
    }

    void TexturePane::poll(const preview::Service &previews, const source::SourceContext *installation) {
        if (!installation || session.generation() != generation) {
            cancel_upgrade();
            attempted = false;
        }
        present_candidate();
        if (installation && session.generation() == generation) {
            poll_upgrade(previews, *installation);
        }
        if (requested_mip && session.status() != preview::Status::loading) {
            requested_mip.reset();
        }
        if (!display_pixels.valid() || !display_pixels.ready()) {
            return;
        }
        auto result = display_pixels.get();
        display_pixels = {};
        if (!result) {
            cancel_upgrade();
            display_failure = result.error();
            return;
        }
        const auto &image = source->image;
        try {
            candidate = {source,
                std::make_shared<DisplayTexture>(
                    context, VkExtent2D{image.pixel_width, image.pixel_height}, result.value()),
                channel_mask};
        } catch (const vulkan::Error &error) {
            cancel_upgrade();
            display_failure = vulkan::failure(error);
        }
    }

    void TexturePane::select_mip(std::uint32_t level) {
        auto next = configuration;
        next.values["mip"] = level;
        request_failure = {};
        if (session.update(std::move(next), request_failure)) {
            cancel_upgrade();
            requested_mip = level;
        }
    }

    const asset::SourceImage &TexturePane::visible_source() const {
        if (shown.source) {
            return *shown.source;
        }
        return source ? *source : *last_read;
    }

    void TexturePane::present_candidate() {
        if (!candidate.texture || !candidate.texture->ready()) {
            return;
        }
        if (generation != session.generation() || !preview::verify_source(candidate.source, display_failure)) {
            candidate = {};
            cancel_upgrade();
            return;
        }
        upgrading_display = false;
        if (shown.source && zoom == Zoom::manual) {
            const auto before = shown.texture->size();
            const auto after = candidate.texture->size();
            magnification = std::clamp(magnification * static_cast<float>(std::max(before.width, before.height)) /
                    static_cast<float>(std::max(after.width, after.height)),
                0.01F,
                64.0F);
        }
        shown = std::move(candidate);
        candidate = {};
    }

    TexturePane::ZoomAction TexturePane::draw_toolbar(std::string_view language) {
        ZoomAction action = ZoomAction::none;
        const auto fit = text("ui.TexturePane.fit", language);
        const auto button = [](const char *label, bool active = false) {
            if (active) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_Header));
            }
            const bool clicked = ImGui::Button(label);
            if (active) {
                ImGui::PopStyleColor();
            }
            return clicked;
        };
        if (button(fit.c_str(), zoom == Zoom::fit)) {
            action = ZoomAction::fit;
        }
        ImGui::SameLine();
        if (button("1:1", zoom == Zoom::one)) {
            action = ZoomAction::one;
        }
        ImGui::SameLine();
        if (button("−")) {
            action = ZoomAction::out;
        }
        ImGui::SameLine();
        if (button("+")) {
            action = ZoomAction::in;
        }
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::Text("%.0f%%", visible_zoom * 100.0F);

        const auto &style = ImGui::GetStyle();
        const auto &image = visible_source().image;
        const bool mip_available = image.mip_selectable && image.mip_count > 1;
        const float button_group = 4 * (ImGui::GetTextLineHeight() + style.FramePadding.x * 2 + style.ItemSpacing.x);
        const float combo_width = ImGui::GetFontSize() * 6;
        const float current_x = ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x;
        if (current_x + button_group + (mip_available ? combo_width : 0) + style.ItemSpacing.x * 2 <
            ImGui::GetWindowWidth()) {
            ImGui::SameLine(0, style.ItemSpacing.x * 2);
        }
        constexpr std::array channels{"R", "G", "B", "A"};
        for (unsigned index = 0; index < channels.size(); ++index) {
            if (index != 0) {
                ImGui::SameLine();
            }
            if (button(channels[index], (channel_mask & (1U << index)) != 0)) {
                channel_mask ^= 1U << index;
                start_display();
            }
        }
        if (mip_available) {
            if (ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x + combo_width + style.ItemSpacing.x * 2 <
                ImGui::GetWindowWidth()) {
                ImGui::SameLine(0, style.ItemSpacing.x * 2);
            }
            const auto label = std::format("Mip {}{}",
                requested_mip.value_or(image.selected_mip.value_or(0)),
                session.status() == preview::Status::loading || upgrade.id() ? "…" : "");
            ImGui::SetNextItemWidth(combo_width);
            if (ImGui::BeginCombo("##texture-mip", label.c_str())) {
                for (std::uint32_t level = 0; level < image.mip_count; ++level) {
                    const bool selected = requested_mip ? *requested_mip == level : image.selected_mip == level;
                    if (ImGui::Selectable(std::format("Mip {}", level).c_str(), selected) && !selected) {
                        select_mip(level);
                    }
                    if (selected) {
                        ImGui::SetItemDefaultFocus();
                    }
                }
                ImGui::EndCombo();
            }
        }
        return action;
    }

    float TexturePane::scale(ImVec2 area, ImVec2 pixels, float density) const {
        if (zoom == Zoom::fit) {
            const float padding = ImGui::GetTextLineHeight();
            return std::max(0.01F, std::min((area.x - padding) / pixels.x, (area.y - padding) / pixels.y));
        }
        return (zoom == Zoom::one ? 1.0F : magnification) / density;
    }

    void TexturePane::draw_canvas(ZoomAction action, std::string_view language) {
        const auto area = ImGui::GetContentRegionAvail();
        if (area.x < 1 || area.y < 1) {
            return;
        }
        const auto origin = ImGui::GetCursorScreenPos();
        const ImVec2 end{origin.x + area.x, origin.y + area.y};
        const ImVec2 center{origin.x + area.x * 0.5F, origin.y + area.y * 0.5F};
        auto &draw = *ImGui::GetWindowDrawList();
        draw.AddRectFilled(origin, end, canvas_tone(0.07F));
        ImGui::InvisibleButton(
            "##texture-canvas", area, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonMiddle);
        if (action == ZoomAction::fit || action == ZoomAction::one) {
            zoom = action == ZoomAction::fit ? Zoom::fit : Zoom::one;
            pan = {};
        }
        if (!channel_mask) {
            const auto hint = text("ui.TexturePane.no_channels", language);
            const auto extent = ImGui::CalcTextSize(hint.c_str());
            draw.AddText({center.x - extent.x * 0.5F, center.y - extent.y * 0.5F},
                ImGui::GetColorU32(ImGuiCol_TextDisabled),
                hint.c_str());
            return;
        }
        if (!shown.texture) {
            return;
        }
        const auto texture_size = shown.texture->size();
        const ImVec2 pixels{static_cast<float>(texture_size.width), static_cast<float>(texture_size.height)};
        const float density = ImGui::GetWindowViewport()->FramebufferScale.x;
        float ratio = scale(area, pixels, density);
        const auto &io = ImGui::GetIO();
        const float wheel = ImGui::IsItemHovered() ? io.MouseWheel : 0.0F;
        if (wheel != 0 || action == ZoomAction::in || action == ZoomAction::out) {
            float steps = wheel;
            if (action == ZoomAction::in || action == ZoomAction::out) {
                steps = action == ZoomAction::in ? 1.0F : -1.0F;
            }
            const auto anchor = wheel != 0 ? io.MousePos : center;
            magnification = std::clamp(ratio * density * std::exp2(steps), 0.01F, 64.0F);
            zoom = Zoom::manual;
            const float next = scale(area, pixels, density);
            const float factor = next / ratio;
            pan.x = (anchor.x - center.x) * (1 - factor) + pan.x * factor;
            pan.y = (anchor.y - center.y) * (1 - factor) + pan.y * factor;
            ratio = next;
        }
        if (ImGui::IsItemActive() && (ImGui::IsMouseDragging(0) || ImGui::IsMouseDragging(2))) {
            pan.x += io.MouseDelta.x;
            pan.y += io.MouseDelta.y;
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
        }
        visible_zoom = ratio * density;
        ImVec2 start{center.x + pan.x - pixels.x * ratio * 0.5F, center.y + pan.y - pixels.y * ratio * 0.5F};
        if (zoom == Zoom::one) {
            start = {std::round(start.x * density) / density, std::round(start.y * density) / density};
        }
        const ImVec2 last{start.x + pixels.x * ratio, start.y + pixels.y * ratio};
        const auto id = DisplayTexture::sample(desktop, shown.texture);
        if (id == ImTextureID_Invalid) {
            return;
        }
        if ((shown.mask & alpha) && (shown.mask & rgb)) {
            draw_checker(draw, start, last, origin, end);
        }
        draw.PushClipRect(origin, end, true);
        const auto &platform = ImGui::GetPlatformIO();
        if (visible_zoom >= 1.0F) {
            draw.AddCallback(platform.DrawCallback_SetSamplerNearest);
        }
        draw.AddImage(id, start, last);
        if (visible_zoom >= 1.0F) {
            draw.AddCallback(platform.DrawCallback_SetSamplerLinear);
        }
        draw.PopClipRect();
    }

    void TexturePane::draw_information(std::string_view language) const {
        const auto &value = visible_source();
        const auto &image = value.image;
        ImGui::SeparatorText(text("ui.TexturePane.information", language).c_str());
        if (!ImGui::BeginTable("##texture-information",
                2,
                ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_NoSavedSettings)) {
            return;
        }
        ImGui::TableSetupColumn("##field", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 6);
        ImGui::TableSetupColumn("##value", ImGuiTableColumnFlags_WidthStretch);
        fact(text("ui.TexturePane.key", language), value.asset.native_key.value_or(image.logical_key));
        fact(text("ui.TexturePane.original_size", language), std::format("{} × {}", image.width, image.height));
        if (image.selected_mip) {
            const auto level = std::min<std::uint32_t>(*image.selected_mip, 31);
            const auto width = std::max(1U, image.width >> level);
            const auto height = std::max(1U, image.height >> level);
            fact(text("ui.TexturePane.current_mip", language),
                std::format("{} · {} × {}", *image.selected_mip, width, height));
            if (image.pixel_width && image.pixel_height &&
                (image.pixel_width != width || image.pixel_height != height)) {
                fact(text("ui.TexturePane.preview_size", language),
                    std::format("{} × {}", image.pixel_width, image.pixel_height));
            }
        }
        if (image.mip_count) {
            fact(text("ui.TexturePane.mip_count", language), std::to_string(image.mip_count));
        }
        if (image.dxgi_format) {
            fact(text("ui.TexturePane.format", language), format_name(image));
        }
        const auto file = value.asset.source_path.filename().u8string();
        fact(text("ui.TexturePane.source", language), {reinterpret_cast<const char *>(file.data()), file.size()});
        ImGui::EndTable();
    }

    void TexturePane::draw(std::string_view language, const diagnostics::Failure &source_failure) {
        const auto available = ImGui::GetContentRegionAvail();
        const float density = ImGui::GetWindowViewport()->DpiScale;
        const float side_width = 274.0F * density;
        const bool columns = available.x >= 580.0F * density;
        const auto gap = ImGui::GetStyle().ItemSpacing;
        const float left_width = columns ? available.x - side_width - gap.x : available.x;
        const float left_height = columns ? available.y : available.y * 0.62F;
        if (ImGui::BeginChild("##texture-view",
                {left_width, left_height},
                ImGuiChildFlags_AlwaysUseWindowPadding,
                ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
            const auto action = draw_toolbar(language);
            const auto &failure = !source_failure.code.empty() ? source_failure
                : !request_failure.code.empty()                ? request_failure
                : !image_failure.code.empty()                  ? image_failure
                                                               : display_failure;
            if (!failure.code.empty()) {
                ImGui::TextWrapped("%s", localization::render(failure.message, language).c_str());
            }
            draw_canvas(action, language);
        }
        ImGui::EndChild();
        if (columns) {
            ImGui::SameLine();
        }
        if (ImGui::BeginChild(
                "##texture-info", {columns ? side_width : 0, 0}, ImGuiChildFlags_AlwaysUseWindowPadding)) {
            draw_information(language);
        }
        ImGui::EndChild();
    }
}
