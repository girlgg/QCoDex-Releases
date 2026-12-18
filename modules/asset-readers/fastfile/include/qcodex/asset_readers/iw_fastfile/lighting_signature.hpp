#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <span>
#include <string>
#include <string_view>

namespace qcodex::asset_readers::iw_fastfile {
    /** @brief 只分析已核验容器。语义、标量类型、分量和寄存器必须成套，忽略不相关输入。 */
    inline std::string lighting_signature(
        std::span<const std::uint8_t> bytes, std::uint8_t *self_components = nullptr) {
        if (self_components) {
            *self_components = 0;
        }
        if (bytes.size() < 32) {
            return {};
        }
        const auto word = [&](std::size_t offset) {
            std::uint32_t value;
            std::memcpy(&value, bytes.data() + offset, sizeof(value));
            return value;
        };
        const auto chunks = word(28);
        if (chunks > (bytes.size() - 32) / 4) {
            return {};
        }
        for (std::size_t part = 0; part < chunks; ++part) {
            const std::size_t start = word(32 + part * 4);
            if (start > bytes.size() - 8) {
                return {};
            }
            const std::string_view tag(reinterpret_cast<const char *>(bytes.data() + start), 4);
            if (tag != "OSG1" && tag != "ISG1") {
                continue;
            }
            const auto base = start + 8;
            const auto size = word(start + 4);
            if (size < 8 || size > bytes.size() - base) {
                return {};
            }
            const auto rows = word(base);
            const auto offset = word(base + 4);
            if (offset > size || rows > (size - offset) / 32) {
                return {};
            }
            constexpr std::array<std::string_view, 6> names{
                "IRRADZ", "HIGHLIGHT_DIR_VIS", "SH_RED", "SH_GREEN", "SH_BLUE", "IRRADZ_COMPFCT"};
            std::array<std::string, names.size()> registers;
            unsigned self_mask = 0;
            for (std::size_t row = 0; row < rows; ++row) {
                const auto pos = base + offset + 32 * row;
                const auto name_offset = word(pos + 4);
                if (name_offset >= size) {
                    return {};
                }
                const std::string_view tail(
                    reinterpret_cast<const char *>(bytes.data() + base + name_offset), size - name_offset);
                const auto end = tail.find(char{});
                if (end == std::string_view::npos) {
                    return {};
                }
                const auto semantic = tail.substr(0, end);
                if (self_components && semantic == "SELFVIS" && word(pos + 16) == 3) {
                    // 按语义序号和实际读写掩码区分方向、两个面和锥角。寄存器随 SH / IRRADZ 改变。
                    const auto lane = word(pos + 8);
                    constexpr unsigned lanes[] = {7, 4, 8, 8};
                    const unsigned used = tag == "OSG1" ? ~unsigned(bytes[pos + 25]) : unsigned(bytes[pos + 25]);
                    if (lane < 4 && bytes[pos + 24] == lanes[lane] && (used & lanes[lane]) == lanes[lane]) {
                        self_mask |= 1u << lane;
                    }
                }
                const auto found = std::ranges::find(names, semantic);
                if (found == names.end()) {
                    continue;
                }
                const auto index = static_cast<std::size_t>(found - names.begin());
                const bool wide = index == 5 || (index == 1 && bytes[pos + 24] == 15);
                const unsigned mask = index < 2 && !wide ? 7u : 15u;
                const unsigned required = index == 5 ? 7u : mask;
                const unsigned used = tag == "OSG1" ? ~unsigned(bytes[pos + 25]) : unsigned(bytes[pos + 25]);
                if (word(pos + 8) || word(pos + 16) != 3 || bytes[pos + 24] != mask || (used & required) != required ||
                    !registers[index].empty()) {
                    return {};
                }
                registers[index] = std::string(wide ? "/w" : "/") + std::to_string(word(pos + 20));
            }
            if (self_components && (self_mask & 3u) == 3u && (tag == "OSG1" || !(self_mask & 4u))) {
                *self_components = (self_mask & 8u) ? 5 : 4;
            }
            const auto &[rgb, highlight, red, green, blue, compact] = registers;
            if (!compact.empty() && highlight.starts_with("/w") && rgb.empty() && red.empty() && green.empty() &&
                blue.empty()) {
                return "irradiance_comp" + compact + highlight;
            }
            if (compact.empty() && !rgb.empty() && !highlight.empty() && !highlight.starts_with("/w") && red.empty() &&
                green.empty() && blue.empty()) {
                return "irradiance" + rgb + highlight;
            }
            if (compact.empty() && !red.empty() && !green.empty() && !blue.empty() && rgb.empty() &&
                highlight.empty()) {
                return "sh" + red + green + blue;
            }
        }
        return {};
    }

    /// @brief 只有成对接口相符才能选择顶点照度或球谐输入。
    inline std::uint32_t irradiance_interface(std::string_view vs, std::string_view ps) {
        if (vs != ps || vs.empty()) {
            return 0;
        }
        if (vs.starts_with("sh/")) {
            return 2;
        }
        return vs.starts_with("irradiance/") || vs.starts_with("irradiance_comp/") ? 1 : 0;
    }
}
