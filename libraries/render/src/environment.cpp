#include <qcodex/localization/message.hpp>
#include <qcodex/render/environment.hpp>
#include <qcodex/image/radiance.hpp>
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <bit>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace qcodex::render {
    namespace {
        constexpr float pi = std::numbers::pi_v<float>, tau = 2 * pi;
        struct V3 {
            float x = 0, y = 0, z = 0;
            V3 operator+(V3 b) const {
                return {x + b.x, y + b.y, z + b.z};
            }
            V3 operator-(V3 b) const {
                return {x - b.x, y - b.y, z - b.z};
            }
            V3 operator*(float s) const {
                return {x * s, y * s, z * s};
            }
            V3 operator/(float s) const {
                return *this * (1 / s);
            }
        };
        float dot(V3 a, V3 b) {
            return a.x * b.x + a.y * b.y + a.z * b.z;
        }
        V3 cross(V3 a, V3 b) {
            return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
        }
        V3 normalized(V3 n) {
            return n / std::sqrt(dot(n, n));
        }
        V3 direction(float u, float v) {
            const auto theta = v * pi, phi = (u - .5f) * tau;
            return {std::sin(theta) * std::cos(phi), std::sin(theta) * std::sin(phi), std::cos(theta)};
        }
        std::array<float, 9> sh(V3 n) {
            return {.282095f,
                .488603f * n.y,
                .488603f * n.z,
                .488603f * n.x,
                1.092548f * n.x * n.y,
                1.092548f * n.y * n.z,
                .315392f * (3 * n.z * n.z - 1),
                1.092548f * n.x * n.z,
                .546274f * (n.x * n.x - n.y * n.y)};
        }
        V3 sample(const image::RadianceImage &source, V3 n) {
            const auto u = std::atan2(n.y, n.x) / tau + .5f, v = std::acos(std::clamp(n.z, -1.f, 1.f)) / pi;
            const auto x = u * source.width - .5f, y = v * source.height - .5f;
            const auto ix = static_cast<int>(std::floor(x)), iy = static_cast<int>(std::floor(y));
            const auto texel = [&](int column, int row) {
                const auto width = static_cast<int>(source.width);
                column = (column % width + width) % width;
                const auto &c =
                    source.pixels[std::size_t(std::clamp(row, 0, static_cast<int>(source.height) - 1)) * source.width +
                        column];
                return V3{c[0], c[1], c[2]};
            };
            const auto lerp = [](V3 a, V3 b, float f) {
                return a + (b - a) * f;
            };
            return lerp(lerp(texel(ix, iy), texel(ix + 1, iy), x - std::floor(x)),
                lerp(texel(ix, iy + 1), texel(ix + 1, iy + 1), x - std::floor(x)),
                y - std::floor(y));
        }
        std::uint16_t half(float v) {
            const auto bits = std::bit_cast<std::uint32_t>(std::clamp(v, 0.f, 65504.f));
            const auto exponent = (bits >> 23) & 255, mantissa = bits & 0x7fffff;
            if (exponent < 102) {
                return 0;
            }
            if (exponent < 113) {
                const auto shift = 126 - exponent, m = mantissa | 0x800000, base = m >> shift,
                           remainder = m & ((1u << shift) - 1), mid = 1u << (shift - 1);
                return static_cast<std::uint16_t>(base + (remainder > mid || (remainder == mid && (base & 1))));
            }
            const auto base = ((exponent - 112) << 10) | (mantissa >> 13), remainder = mantissa & 8191;
            return static_cast<std::uint16_t>(base + (remainder > 4096 || (remainder == 4096 && (base & 1))));
        }
        void append(EnvironmentMip &mip, V3 value) {
            for (const auto c : {value.x, value.y, value.z, 1.f}) {
                const auto h = half(c);
                mip.rgba16.push_back(std::byte(h & 255));
                mip.rgba16.push_back(std::byte(h >> 8));
            }
        }
        std::uint32_t reverse_bits(std::uint32_t v) {
            v = ((v >> 1) & 0x55555555) | ((v & 0x55555555) << 1);
            v = ((v >> 2) & 0x33333333) | ((v & 0x33333333) << 2);
            v = ((v >> 4) & 0x0f0f0f0f) | ((v & 0x0f0f0f0f) << 4);
            v = ((v >> 8) & 0x00ff00ff) | ((v & 0x00ff00ff) << 8);
            return (v >> 16) | (v << 16);
        }
    } // namespace
    std::uint16_t environment_half(float value) {
        return half(value);
    }
    bool prepare_environment(std::span<const std::byte> bytes,
        std::uint64_t workspace_bytes,
        Environment &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        int studio) {
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        Environment result;
        image::RadianceImage source;
        if (studio) {
            if (studio < 1 || studio > 5) {
                operation_failure = {"invalid_environment", "Unknown studio environment"};
                return false;
            }
            // 直接按球面方向生成线性 HDR。按立体角归一化平均亮度，使不同灯箱保留高光形状。
            source.width = 512;
            source.height = 256;
            double sum = 0, weight = 0;
            for (unsigned y = 0; y < source.height; ++y) {
                if (cancel.stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }
                const float ring = std::sin(pi * (y + .5f) / source.height);
                for (unsigned x = 0; x < source.width; ++x) {
                    const auto n = direction((x + .5f) / source.width, (y + .5f) / source.height);
                    auto panel = [&](float az, float el, float width, float height) {
                        const auto center = direction(.5f + az / 360.f, .5f - el / 180.f);
                        const auto side = normalized(cross({0, 0, 1}, center));
                        const auto up = cross(center, side);
                        const float depth = dot(n, center);
                        if (depth <= 0) {
                            return 0.f;
                        }
                        const float edge =
                            std::max(std::abs(dot(side, n)) / width, std::abs(dot(up, n)) / height) / depth;
                        return std::clamp((1 - edge) * 16, 0.f, 1.f);
                    };
                    const float sky = std::max(n.z, 0.f);
                    const bool strips = studio == 2;
                    float ambient = studio == 3 ? .45f + .38f * n.z : studio == 4 ? .3f + 1.8f * sky : .025f;
                    float a = panel(-50, 24, strips ? .105f : .52f, .74f);
                    float b = panel(82, 15, strips ? .08f : .24f, .92f);
                    float c = panel(172, 52, .85f, .14f);
                    if (studio == 4) {
                        a = .3f * sky * sky;
                        b = 0;
                        c = 0;
                    }
                    const V3 warm = studio == 5 ? V3{1, .54f, .24f} : V3{1, 1, 1};
                    const V3 cool = studio == 5 ? V3{.22f, .54f, 1} : V3{1, 1, 1};
                    const V3 rgb = V3{ambient, ambient, ambient} + warm * (a * 3) + cool * (b * 2.5f) + V3{c, c, c};
                    source.pixels.push_back({rgb.x, rgb.y, rgb.z});
                    sum += ring * (rgb.x * .2126 + rgb.y * .7152 + rgb.z * .0722);
                    weight += ring;
                }
            }
            for (auto &pixel : source.pixels) {
                for (auto &channel : pixel) {
                    channel *= static_cast<float>(.32 * weight / sum);
                }
            }
            bytes = std::as_bytes(std::span(source.pixels));
        } else {
            if (!image::decode_radiance(bytes,
                    source,
                    operation_failure,
                    cancel,
                    {8192,
                        4096,
                        static_cast<std::size_t>(std::min<std::uint64_t>(8192u * 4096u, workspace_bytes / 64))})) {
                return false;
            }
        }
        result.source_bytes = bytes.size();
        if (!crypto::sha256(bytes, result.source_sha256, operation_failure, cancel)) {
            return false;
        }
        for (const auto &pixel : source.pixels) {
            for (const auto v : pixel) {
                if (!std::isfinite(v) || v < 0 || v > 1e12f) {
                    operation_failure = diagnostics::Failure{"invalid_environment",
                        qcodex::localization::message("message.environment.hdr_contains_invalid_radiance")};
                    return false;
                }
            }
        }
        if (source.width > 2048 || source.height > 1024) {
            image::RadianceImage resized;
            resized.width = std::min(source.width, 2048u);
            resized.height =
                std::clamp(static_cast<std::uint32_t>(std::round(double(source.height) * resized.width / source.width)),
                    1u,
                    1024u);
            resized.pixels.reserve(std::size_t(resized.width) * resized.height);
            for (std::uint32_t y = 0; y < resized.height; ++y) {
                if ((cancel).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                for (std::uint32_t x = 0; x < resized.width; ++x) {
                    const auto v = sample(source, direction((x + .5f) / resized.width, (y + .5f) / resized.height));
                    resized.pixels.push_back({v.x, v.y, v.z});
                }
            }
            source = std::move(resized);
        }
        result.background.width = source.width;
        result.background.height = source.height;
        result.background.rgba16.reserve(source.pixels.size() * 8);
        for (const auto &c : source.pixels) {
            append(result.background, {c[0], c[1], c[2]});
        }
        std::array<V3, 9> coefficients{};
        for (unsigned y = 0; y < 128; ++y) {
            if ((cancel).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            for (unsigned x = 0; x < 256; ++x) {
                const auto theta = (y + .5f) * pi / 128;
                const auto n = direction((x + .5f) / 256, (y + .5f) / 128);
                const auto radiance = sample(source, n) * (std::sin(theta) * (pi / 128) * (tau / 256));
                const auto basis = sh(n);
                for (unsigned i = 0; i < 9; ++i) {
                    coefficients[i] = coefficients[i] + radiance * basis[i];
                }
            }
        }
        for (unsigned i = 0; i < 9; ++i) {
            const auto c = coefficients[i] * (i == 0 ? 1.f : i < 4 ? 2.f / 3 : .25f);
            result.diffuse_sh[i] = {c.x, c.y, c.z, 0};
        }
        for (unsigned level = 0; level < 10; ++level) {
            EnvironmentMip mip;
            mip.width = std::max(512u >> level, 1u);
            mip.height = std::max(256u >> level, 1u);
            mip.rgba16.reserve(std::size_t(mip.width) * mip.height * 8);
            const auto roughness = float(level) / 9;
            for (unsigned y = 0; y < mip.height; ++y) {
                if ((cancel).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                for (unsigned x = 0; x < mip.width; ++x) {
                    const auto n = direction((x + .5f) / mip.width, (y + .5f) / mip.height);
                    V3 color;
                    if (!level) {
                        color = sample(source, n);
                    } else {
                        const auto up = std::abs(n.z) < .999f ? V3{0, 0, 1} : V3{1, 0, 0};
                        const auto tangent = normalized(cross(up, n));
                        const auto bitangent = cross(n, tangent);
                        V3 sum;
                        float weight = 0;
                        const auto a = roughness * roughness;
                        for (unsigned i = 0; i < 64; ++i) {
                            const auto xi_x = float(i) / 64;
                            const auto xi_y = float(reverse_bits(i)) * 2.3283064e-10f;
                            const auto phi = tau * xi_x;
                            const auto cos_theta = std::sqrt((1 - xi_y) / (1 + (a * a - 1) * xi_y));
                            const auto sin_theta = std::sqrt(std::max(1 - cos_theta * cos_theta, 0.f));
                            const auto h = tangent * (std::cos(phi) * sin_theta) +
                                bitangent * (std::sin(phi) * sin_theta) + n * cos_theta;
                            const auto light = normalized(h * (2 * dot(n, h)) - n);
                            const auto ndl = std::max(dot(n, light), 0.f);
                            sum = sum + sample(source, light) * ndl;
                            weight += ndl;
                        }
                        color = sum / std::max(weight, .0001f);
                    }
                    append(mip, color);
                }
            }
            result.specular.push_back(std::move(mip));
        }
        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::render
