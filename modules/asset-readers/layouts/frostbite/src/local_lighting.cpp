#include "local_lighting.hpp"

#include <qcodex/asset_readers/model/encoding.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace qcodex::asset_readers::frostbite {
    namespace {
        constexpr float pi = std::numbers::pi_v<float>;
        constexpr std::uint32_t integration_samples = 4096;

        float saturate(float value) {
            return std::clamp(value, 0.0f, 1.0f);
        }

        float fifth_power(float value) {
            const auto squared = value * value;
            return (squared * squared) * value;
        }

        float frac(float value) {
            return value - std::floor(value);
        }

        float stored_half(float value) {
            return model::half_float(model::float_half(value));
        }

        /** @brief 89f8d05b 第四通道对单位球冠与受光半球的交集做余弦积分。 */
        float cap_integral(float cosine, float sine_squared) {
            constexpr float half_pi = pi * 0.5f;
            const auto opening = std::asin(std::sqrt(sine_squared));
            const auto angle = std::acos(cosine);
            float integral = 0;
            if (sine_squared == 0 || angle <= half_pi - opening) {
                integral = std::max(cosine, 0.0f);
            } else if (angle < half_pi + opening) {
                const auto opening_sine = std::sin(opening);
                const auto opening_cosine = std::cos(opening);
                const auto sine = std::sin(angle);
                const auto intersection = std::asin(saturate(opening_cosine / std::max(sine, 1.0e-6f)));
                const auto intersection_sine = std::sin(intersection);
                const auto intersection_cosine = std::cos(intersection);
                const auto opening_sine_squared = opening_sine * opening_sine;
                const auto cap = intersection_cosine *
                        std::sqrt(saturate(opening_sine_squared - intersection_cosine * intersection_cosine)) +
                    opening_sine_squared * std::asin(saturate(intersection_cosine / opening_sine));
                auto clipped = half_pi - intersection - 2.0f * sine * opening_cosine * intersection_cosine +
                    intersection_cosine * intersection_sine;
                if (angle < half_pi) {
                    clipped += cosine * (pi * opening_sine_squared - cap);
                } else {
                    clipped += cosine * cap;
                }
                integral = clipped / (pi * sine_squared);
            }
            return saturate(saturate(integral) * 1.03f - 0.03f);
        }

        /** @brief 原始积分使用两维 Hammersley 序列和每个视角的整数偏移。 */
        std::array<asset::Vec2, integration_samples> sample_azimuths() {
            std::array<asset::Vec2, integration_samples> result;
            for (std::uint32_t i = 0; i < integration_samples; ++i) {
                float reversed = 0;
                float bit = 0.5f;
                for (auto value = i; value; value >>= 1) {
                    reversed += float(value & 1) * bit;
                    bit *= 0.5f;
                }
                const auto azimuth = frac(reversed + 0.49704423546791077f) * (2.0f * pi);
                result[i] = {std::cos(azimuth), -std::sin(azimuth)};
            }
            return result;
        }

        /** @brief 依照 89f8d05b 的三个表面积分输出求源表对应像素，第四通道独立生成。 */
        asset::Vec4 integrate_surface(float nv,
            float vx,
            float roughness,
            float shift,
            float cos_cap,
            float sin_cap_squared,
            std::span<const asset::Vec2> azimuths) {
            const auto r2 = roughness * roughness;
            const auto visibility_view = std::sqrt(nv * nv * (1.0f - r2) + r2);
            const auto diffuse_r = std::max(roughness, 0.002f);
            const auto gloss = saturate(std::log2(2.0f / (diffuse_r * diffuse_r) - 1.0f) * (1.0f / 18.0f));
            const auto diffuse_blend = saturate(gloss * 2.2f - 0.5f);
            const auto spread = (34.5f * gloss - 59.0f) * gloss + 24.5f;
            const auto focus = std::max(gloss * 73.19999694824219f - 21.200000762939453f, 8.899999618530273f);
            const auto retro_view = 1.0f - fifth_power(1.0f - nv);
            asset::Vec4 result{};
            for (std::uint32_t i = 0; i < integration_samples; ++i) {
                const auto [cx, sy] = azimuths[i];
                const auto sample = frac(float(i) / float(integration_samples) + shift);
                const auto nz2 = (1.0f - sample) / (1.0f + sample * (r2 - 1.0f));
                const auto hz = std::sqrt(nz2);
                const auto radial = std::sqrt(std::max(1.0f - nz2, 0.0f));
                const auto hx = cx * radial;
                const auto hy = sy * radial;
                const auto view_half = vx * hx + nv * hz;
                if (view_half > 0 && hz > 0) {
                    const auto rx = 2.0f * view_half * hx - vx;
                    const auto ry = 2.0f * view_half * hy;
                    const auto rz = 2.0f * view_half * hz - nv;
                    if (rz > 0) {
                        const auto nl = saturate(rz / std::sqrt(rx * rx + ry * ry + rz * rz));
                        const auto visibility_light = std::sqrt(nl * nl * (1.0f - r2) + r2);
                        const auto visibility = 2.0f * nl * nv / (nv * visibility_light + nl * visibility_view);
                        const auto grazing = saturate(view_half);
                        const auto weight = visibility * grazing / (saturate(hz) * nv);
                        result[0] += weight;
                        result[1] += weight * fifth_power(1.0f - grazing);
                    }
                }

                const auto disk = std::sqrt(sample);
                const auto dx = disk * cx;
                const auto dy = disk * sy;
                const auto dz = std::sqrt(1.0f - sample);
                const auto ray_length = std::sqrt(dx * dx + dy * dy + dz * dz);
                const auto lx = dx / ray_length;
                const auto ly = dy / ray_length;
                const auto lz = dz / ray_length;
                const auto half_x = lx + vx;
                const auto half_z = lz + nv;
                const auto half_length = std::sqrt(half_x * half_x + ly * ly + half_z * half_z);
                const auto lh = saturate((half_x * lx + ly * ly + half_z * lz) / half_length);
                const auto retro_light = 1.0f - fifth_power(1.0f - lz);
                const auto minimum_diffuse = fifth_power(1.0f - lh) + lh;
                const auto mixed = std::lerp(minimum_diffuse, retro_view * retro_light, diffuse_blend);
                const auto sheen =
                    spread * lh * std::exp2(-focus * std::sqrt(std::abs(half_z / half_length) + 1.0e-5f));
                result[2] += std::max(0.0f, mixed + sheen);
            }
            for (std::size_t channel = 0; channel < 3; ++channel) {
                result[channel] = stored_half(result[channel] / float(integration_samples));
            }
            result[3] = stored_half(cap_integral(cos_cap, sin_cap_squared));
            return result;
        }
    }

    bool read_area_light_tables(ContentRead &read, asset::SceneAreaLighting &output, diagnostics::Failure &failure) {
        std::string digest;
        if (!read.installation_file_digest(L"bf6.exe", digest, failure)) {
            return false;
        }
        if (digest != "6ad7ec4fa5a8672b51751413baeb5821d5708fb31827795bd668786edcd8cb38") {
            return unavailable_content(
                failure, "The installed executable has no verified Frostbite area light lookup layout");
        }
        asset::SceneAreaLighting prepared;
        constexpr std::array<std::uint64_t, 2> offsets{144763472, 144697936};
        constexpr auto tile_size = asset::SceneAreaLighting::transform_side * asset::SceneAreaLighting::transform_side;
        prepared.transforms.resize(offsets.size() * tile_size);
        for (std::size_t i = 0; i < offsets.size(); ++i) {
            auto layer = std::span(prepared.transforms).subspan(i * tile_size, tile_size);
            if (!read.installation_file_region(L"bf6.exe", offsets[i], std::as_writable_bytes(layer), failure)) {
                return false;
            }
            for (auto &pixel : layer) {
                for (auto &channel : pixel) {
                    channel = stored_half(channel);
                }
            }
        }

        // 1461d60b0 创建 128×128 RGBA16F。14509ea20 为原始绘制写入 4096 次积分采样。
        const auto azimuths = sample_azimuths();
        constexpr auto side = asset::SceneAreaLighting::integral_side;
        prepared.integrals.resize(side * side);
        for (std::size_t x = 0; x < side; ++x) {
            if (read.stop().stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto nv = (float(x) + 0.5f) / float(side);
            const auto vx = std::sqrt(1.0f - nv * nv);
            constexpr auto multiplier = std::uint32_t{0x9e3779b9};
            auto seed = (std::uint32_t(vx * 2147483648.0f + 2147483648.0f) ^ std::uint32_t{0xa3c59ac3}) * multiplier;
            seed = (seed ^ (seed >> 16)) * multiplier;
            seed = (seed ^ (seed >> 16)) * multiplier;
            const auto shift = float(seed) * (1.0f / 4294967296.0f);
            const auto cosine = float(x) * (2.0f / float(side - 1)) - 1.0f;
            for (std::size_t y = 0; y < side; ++y) {
                const auto roughness = (float(y) + 0.5f) / float(side);
                const auto sine_squared = float(y) / float(side - 1);
                prepared.integrals[y * side + x] =
                    integrate_surface(nv, vx, roughness, shift, cosine, sine_squared, azimuths);
            }
        }
        output = std::move(prepared);
        return true;
    }
}
