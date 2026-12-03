#pragma once

#include <qcodex/asset/scene.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <charconv>
#include <map>
#include <optional>
#include <ranges>
#include <span>
#include <stop_token>
#include <string>
#include <string_view>

namespace qcodex::asset_readers::iw_fastfile {
    /** @brief 将原 Vision 字段名或其文本哈希标记换成原键。 */
    inline std::optional<std::uint64_t> vision_field_key(std::string_view field) {
        std::uint64_t key = 0xcbf29ce484222325ull;
        if (field.starts_with("#x0")) {
            const auto [end, error] = std::from_chars(field.data() + 3, field.data() + field.size(), key, 16);
            if (error != std::errc{} || end != field.data() + field.size()) {
                return std::nullopt;
            }
            return key;
        }
        for (unsigned char byte : field) {
            if (byte >= 'A' && byte <= 'Z') {
                byte += 'a' - 'A';
            }
            key = (key ^ byte) * 0x100000001b3ull;
        }
        return key;
    }

    /**
     * @brief 解析 IW vision 表中已核验的静态大气雾参数。曲线和配置来源由格式提供方按其原生槽另行绑定。
     * @param[out] selected 原文是否启用大气雾并明确要求查询同路径的 fogspline。
     * @param[out] fog 成功选中时写入共享的静态着色参数，距离仍为原始地图单位。
     */
    inline bool read_vision_atmospheric_parameters(std::string_view text,
        bool &selected,
        asset::SceneAtmosphericFog &fog,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        std::multimap<std::uint64_t, std::string_view> fields;
        for (const auto part : text | std::views::split('\n')) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            std::string_view line(part.begin(), part.end());
            const auto begin = line.find_first_not_of(" \t\r");
            if (begin == std::string_view::npos) {
                continue;
            }
            line.remove_prefix(begin);
            const auto word = line.substr(0, line.find_first_of(" \t"));
            const auto key = vision_field_key(word);
            if (!key) {
                continue;
            }
            const auto quote = line.find('"', word.size());
            const auto close = quote == std::string_view::npos ? quote : line.find('"', quote + 1);
            if (close != std::string_view::npos) {
                fields.emplace(*key, line.substr(quote + 1, close - quote - 1));
            }
        }
        const auto read = [](std::string_view value, std::span<float> output) {
            for (auto &component : output) {
                const auto begin = value.find_first_not_of(" \t");
                if (begin == std::string_view::npos) {
                    return false;
                }
                value.remove_prefix(begin);
                const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), component);
                if (error != std::errc{} || !std::isfinite(component)) {
                    return false;
                }
                value.remove_prefix(static_cast<std::size_t>(end - value.data()));
            }
            return value.find_first_not_of(" \t") == std::string_view::npos;
        };
        const auto numbers = [&](std::uint64_t hash, std::span<float> output) {
            const auto [first, last] = fields.equal_range(hash);
            if (first == last) {
                return true;
            }
            for (auto field = first; field != last; ++field) {
                if (read(field->second, output)) {
                    return true;
                }
            }
            return false;
        };
        const auto number = [&](std::uint64_t hash, float &value) {
            return numbers(hash, {&value, 1});
        };
        float enabled = 0;
        if (!number(0xc7ea1d8fd8e9817e, enabled)) {
            failure = {"invalid_content", "Vision atmospheric fog selector is invalid"};
            return false;
        }
        selected = enabled > 0;
        if (!selected) {
            return true;
        }
        // FF24 0xc3a8bc0，FF25 MP 0xfe3c048 附近和 SP 对应表的实际原始字段默认值。
        fog.direction = {1, 0, 0};
        fog.rayleigh_albedo = fog.mie_albedo = {1, 1, 1};
        fog.height_half_distance = 5000;
        fog.mie_anisotropy = fog.mie_blend = .5f;
        float scattering_ev = 15;
        // 选择项即便值为空也以原始 vision 请求路径查询 fogspline。
        if (!fields.contains(0xe894be0fc1d07fde) || !numbers(0x909e0343c33f0296, fog.direction) ||
            !number(0x9cb2745a40b818db, fog.extinction_neutral_blend) || !number(0x0fb2293284913da5, scattering_ev) ||
            !numbers(0x56abb99d944feebb, fog.rayleigh_albedo) || !numbers(0xd4128630ca211ea9, fog.mie_albedo) ||
            !number(0x89a94552cff79a58, fog.mie_anisotropy) || !number(0x90db71099e9df4a6, fog.mie_blend) ||
            !number(0x2d725e6a9e05ce42, fog.height_base) || !number(0x56e86cc101cec126, fog.height_half_distance) ||
            !number(0x7b2c7881b36c84b9, fog.height_clamp_depth) ||
            !number(0xdf72a5f7f292b5c7, fog.height_density_add)) {
            failure = {"unsupported_layout", "Vision does not supply a valid static atmospheric fog selection"};
            return false;
        }
        // Workbench 静态参考使用原 camera normalization 的 2.84 EV 路径。
        fog.scattering_radiance = .001f * std::exp2(scattering_ev - 2.84f);
        return true;
    }

    /** @brief 按原描述表的键和范围读取一个 Vision 标量。
     * @param[out] authored 空值表示原文本没有显式给出此字段。
     */
    inline bool read_vision_scalar(std::string_view text,
        std::uint64_t key,
        float minimum,
        float maximum,
        std::optional<float> &authored,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        std::optional<float> selected;
        for (const auto part : text | std::views::split('\n')) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            std::string_view line(part.begin(), part.end());
            const auto begin = line.find_first_not_of(" \t\r");
            if (begin == line.npos) {
                continue;
            }
            line.remove_prefix(begin);
            const auto field = line.substr(0, line.find_first_of(" \t"));
            if (vision_field_key(field) != key) {
                continue;
            }
            const auto quote = line.find('"', field.size());
            const auto close = quote == line.npos ? line.npos : line.find('"', quote + 1);
            if (close == line.npos) {
                failure = {"invalid_content", "Vision scalar has no quoted value"};
                return false;
            }
            float value;
            const auto [end, error] = std::from_chars(line.data() + quote + 1, line.data() + close, value);
            if (error != std::errc{} || end != line.data() + close || !std::isfinite(value) || value < minimum ||
                value > maximum || (selected && *selected != value)) {
                failure = {"invalid_content", "Vision scalar differs from its verified numeric domain"};
                return false;
            }
            selected = value;
        }
        authored = selected;
        return true;
    }

    /** @brief 读取普通地图 Vision 的 Veil 权重。缺省或显式零均由原配置关闭。 */
    inline bool read_vision_veil(
        std::string_view text, asset::SceneVeil &output, diagnostics::Failure &failure, std::stop_token stop) {
        // FF24 0x0c3aa6f0、FF25 MP 0x0fe3d970、SP 0x0fd2fb70 的原字段描述相同。
        std::optional<float> authored;
        if (!read_vision_scalar(text, 0xf3a6063c87f138a4ull, 0, 1, authored, failure, stop)) {
            return false;
        }
        output.weight = authored.value_or(0.f);
        output.authored = authored.has_value();
        return true;
    }

    /** @brief 从普通地图 Vision 读取原 Legacy 局部曝光的权重与自然对数亮度死区。 */
    inline bool read_vision_local_exposure(
        std::string_view text, asset::SceneLocalExposure &output, diagnostics::Failure &failure, std::stop_token stop) {
        // FF24 0x0c3a9a70、MP 0x0fe3cc78、SP 0x0fd2ee78 的相邻描述项定义相同键与数值域。
        std::optional<float> weight, deadzone;
        if (!read_vision_scalar(text, 0x22e81f7179846641ull, 0, 1, weight, failure, stop) ||
            !read_vision_scalar(text, 0x8e5e89e9773ed146ull, 0, 16, deadzone, failure, stop)) {
            return false;
        }
        output.weight = weight.value_or(0.f);
        output.log_luminance_deadzone = deadzone.value_or(4.f);
        output.weight_authored = weight.has_value();
        output.deadzone_authored = deadzone.has_value();
        return true;
    }

    /** @brief 从所选原 Vision 读取云探针增益，缺省使用原描述表的默认值 1。 */
    inline bool read_vision_cloud_probe_gain(
        std::string_view text, std::optional<float> &authored, diagnostics::Failure &failure, std::stop_token stop) {
        // FF25 MP 0xfe3e730、SP 0xfd30930 的原字段描述一致，范围为 0 到 100。
        return read_vision_scalar(text, 0xd0d909f55f27d92bull, 0, 100, authored, failure, stop);
    }

    /** @brief 从同地图原始 vision 文本读取已核验的两种调色资源名。 */
    inline bool read_vision_color_grade_name(
        std::string_view contents, std::string &output, diagnostics::Failure &failure, std::stop_token stop) {
        std::optional<std::string_view> selected;
        for (const auto part : contents | std::views::split('\n')) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            std::string_view line(part.begin(), part.end());
            const auto begin = line.find_first_not_of(" \t\r");
            if (begin == std::string_view::npos) {
                continue;
            }
            line.remove_prefix(begin);
            const auto end = line.find_first_of(" \t");
            const auto field = line.substr(0, end);
            // 原描述表的调色主项及覆盖项，分别对应已确认的原生 gradingclut 请求。
            if (field != "#x0296239ab95968496" && field != "#x044e7c325ab9ebb91") {
                continue;
            }
            const auto value_begin = line.find('"', field.size());
            const auto value_end =
                value_begin == std::string_view::npos ? std::string_view::npos : line.find('"', value_begin + 1);
            if (value_end == std::string_view::npos) {
                failure = {"invalid_content", "Vision has an invalid color grade resource name"};
                return false;
            }
            const auto value = line.substr(value_begin + 1, value_end - value_begin - 1);
            if (value.empty()) {
                continue;
            }
            if (field == "#x044e7c325ab9ebb91") {
                failure = {"unsupported_layout", "Vision declares a separate color grade override"};
                return false;
            }
            if (!selected) {
                selected = value;
            }
        }
        if (selected) {
            output.assign(*selected);
        }
        return true;
    }
}
