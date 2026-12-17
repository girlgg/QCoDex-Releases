#include "lui_text.hpp"
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <algorithm>
#include <cmath>

namespace qcodex::desktop {
    std::string label_text(const lui::TextState &text, const lui::TextResources &resources, bool chinese) {
        if (!text.key) {
            if (text.value.starts_with("[{") && text.value.ends_with("}]")) {
                return {};
            }
            return text.value;
        }
        const auto hit = resources.translations.find(*text.key);
        if (hit == resources.translations.end()) {
            return {};
        }
        const auto &names = hit->second;
        const auto &preferred = chinese ? names.chinese : names.english;
        const auto &other = chinese ? names.english : names.chinese;
        const auto *entry = preferred ? &*preferred : other ? &*other : nullptr;
        if (!entry || (entry->text.starts_with("[{") && entry->text.ends_with("}]"))) {
            return {};
        }
        std::string rendered;
        const auto &value = entry->text;
        for (std::size_t i = 0; i < value.size();) {
            if (value.compare(i, 2, "&&") == 0 && i + 2 < value.size() && value[i + 2] >= '1' && value[i + 2] <= '9') {
                const auto index = static_cast<std::size_t>(value[i + 2] - '1');
                if (index >= text.arguments.size() || text.arguments[index].empty()) {
                    return {};
                }
                rendered += text.arguments[index];
                i += 3;
            } else {
                rendered += value[i++];
            }
        }
        return rendered;
    }

    namespace {
        struct FontRuntime {
            ULONG_PTR token = 0;
            ~FontRuntime() {
                if (token) {
                    Gdiplus::GdiplusShutdown(token);
                }
            }
        };

        /// @brief 每个原生文件只建立一个私有字族。GDI+ 借用的字库字节由执行文档保持。
        struct Face {
            Gdiplus::PrivateFontCollection collection;
            Gdiplus::FontFamily family;
            int style = Gdiplus::FontStyleRegular;
            bool valid = false;
            explicit Face(const std::vector<std::uint8_t> &bytes) {
                int count = 0;
                if (collection.AddMemoryFont(bytes.data(), static_cast<int>(bytes.size())) != Gdiplus::Ok ||
                    collection.GetFamilies(1, &family, &count) != Gdiplus::Ok || count != 1) {
                    return;
                }
                if (!family.IsStyleAvailable(style)) {
                    style = Gdiplus::FontStyleBold;
                }
                valid = family.IsStyleAvailable(style);
            }
        };

        std::wstring utf16(std::string_view value, bool uppercase) {
            if (value.empty() || value.size() > 4096) {
                return {};
            }
            std::wstring result(value.size(), L' ');
            const auto count = MultiByteToWideChar(CP_UTF8,
                MB_ERR_INVALID_CHARS,
                value.data(),
                static_cast<int>(value.size()),
                result.data(),
                static_cast<int>(result.size()));
            result.resize(count);
            if (uppercase) {
                CharUpperBuffW(result.data(), count);
            }
            return result;
        }

        /// @brief 沿用 cod-3c core/text_layout.cpp 的行宽与总高度对齐规则。
        /// 用系统排版器测量私有字体，输出白色覆盖率，颜色与透明度继续由 Vulkan 计算。
        bool raster(const lui::WidgetNode &node,
            const std::wstring &value,
            Face *face,
            render::PassImage &image,
            std::size_t &remaining) {
            const auto &rect = node.layout.rect;
            const auto &text = node.text;
            const float width = std::abs(rect.right - rect.left);
            const float height = std::abs(rect.bottom - rect.top);
            if (!(width > 0 && height > 0 && width <= 4096 && height <= 2048 && text.size > 0 && text.size <= 512)) {
                return false;
            }
            const auto w = static_cast<unsigned>(std::ceil(width));
            const auto h = static_cast<unsigned>(std::ceil(height));
            const auto bytes = 4ull * w * h;
            if (bytes > remaining) {
                return false;
            }
            remaining -= bytes;
            image.description = {
                {w, h}, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT};
            auto &data = image.uploads.emplace_back().data;
            data.resize(bytes);
            Gdiplus::Bitmap bitmap(w, h, w * 4, PixelFormat32bppARGB, reinterpret_cast<BYTE *>(data.data()));
            Gdiplus::Graphics g(&bitmap);
            g.SetPageUnit(Gdiplus::UnitPixel);
            g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
            Gdiplus::StringFormat format;
            format.SetFormatFlags(text.wrap ? 0 : Gdiplus::StringFormatFlagsNoWrap);
            format.SetTrimming(Gdiplus::StringTrimmingNone);
            format.SetAlignment(text.horizontal == "Right" ? Gdiplus::StringAlignmentFar
                    : text.horizontal == "Center"          ? Gdiplus::StringAlignmentCenter
                                                           : Gdiplus::StringAlignmentNear);
            format.SetLineAlignment(text.vertical == "Bottom" ? Gdiplus::StringAlignmentFar
                    : text.vertical == "Middle"               ? Gdiplus::StringAlignmentCenter
                                                              : Gdiplus::StringAlignmentNear);
            const Gdiplus::RectF box(0, 0, width, height);
            Gdiplus::SolidBrush white(Gdiplus::Color(255, 255, 255, 255));
            Gdiplus::FontFamily fallback(L"Microsoft YaHei UI");
            const auto *family = face ? &face->family : &fallback;
            const int style = face ? face->style : Gdiplus::FontStyleRegular;
            const auto line = family->GetLineSpacing(style);
            if (!line) {
                return false;
            }
            float size = std::min(text.size, height);
            const auto minimum = text.minimum > 0 ? std::min(text.minimum, size) : size;
            for (int step = 0; step <= 4; ++step) {
                Gdiplus::Font font(family, size * family->GetEmHeight(style) / line, style, Gdiplus::UnitPixel);
                if (!font.IsAvailable()) {
                    return false;
                }
                if (step < 4 && size > minimum) {
                    Gdiplus::RectF measured;
                    g.MeasureString(
                        value.c_str(), -1, &font, Gdiplus::RectF(0, 0, text.wrap ? width : 0, 0), &format, &measured);
                    if (measured.Width > width || measured.Height > height) {
                        size = std::max(minimum, size * 0.85f);
                        continue;
                    }
                }
                if (g.DrawString(value.c_str(), -1, &font, box, &format, &white) != Gdiplus::Ok) {
                    return false;
                }
                break;
            }
            g.Flush(Gdiplus::FlushIntentionSync);
            bool ink = false;
            for (std::size_t i = 0; i < data.size(); i += 4) {
                data[i] = data[i + 1] = data[i + 2] = std::byte{255};
                ink |= data[i + 3] != std::byte{};
            }
            return ink;
        }
    }

    LuiLabels rasterize_labels(
        const lui::WidgetTree &tree, const lui::TextResources &resources, bool chinese, std::stop_token stop) {
        LuiLabels result;
        FontRuntime runtime;
        Gdiplus::GdiplusStartupInput input;
        if (Gdiplus::GdiplusStartup(&runtime.token, &input, nullptr) != Gdiplus::Ok) {
            return result;
        }
        std::map<std::uint64_t, Face> faces;
        std::size_t remaining = 32 * 1024 * 1024;
        for (auto index : tree.draw_order) {
            if (stop.stop_requested()) {
                return {};
            }
            const auto &node = tree.nodes[index];
            if (!node.layout.visible || node.text.value.empty()) {
                continue;
            }
            auto value = utf16(label_text(node.text, resources, chinese), node.text.uppercase);
            if (value.empty()) {
                continue;
            }
            Face *face = nullptr;
            if (node.text.font) {
                const auto source = resources.fonts.find(*node.text.font);
                if (source != resources.fonts.end()) {
                    auto &native = faces.try_emplace(source->first, source->second).first->second;
                    if (native.valid) {
                        face = &native;
                    }
                }
            }
            render::PassImage image;
            if (raster(node, value, face, image, remaining)) {
                result.uploads.emplace(index, std::move(image));
                if (!face) {
                    result.fallback.insert(index);
                }
            }
        }
        return result;
    }
}
