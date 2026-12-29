#include "ebx.hpp"

#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <bit>
#include <cmath>
#include <numbers>

namespace qcodex::asset_readers::frostbite {
    /** @brief 5ca61ba..67fd 生成共享的单位网格。索引区包含每个拼接组合保留的退化三角形。 */
    const OceanPatch &ocean_patch() {
        static const OceanPatch patch = [] {
            OceanPatch result{};
            for (unsigned y = 0; y <= 16; ++y) {
                for (unsigned x = 0; x <= 16; ++x) {
                    result.vertices[y * 17 + x] = {x / 16.f - 0.5f, 0.f, 0.5f - y / 16.f, 1.f};
                }
            }
            constexpr std::array corners{0u, 16u, 272u, 288u};
            for (unsigned i = 0; i < 4; ++i) {
                result.vertices[289 + i] = result.vertices[corners[i]];
                result.vertices[289 + i][1] = -0.002f;
            }

            std::size_t cursor = 0;
            const auto triangle = [&](unsigned a, unsigned b, unsigned c) {
                result.indices[cursor++] = a;
                result.indices[cursor++] = b;
                result.indices[cursor++] = c;
            };
            for (unsigned block = 0; block < 25; ++block) {
                const auto start = block * OceanPatch::block_indices;
                cursor = start;
                for (unsigned y = 1; y < 15; ++y) {
                    for (unsigned x = 1; x < 15; ++x) {
                        const auto q = 17 * y + x;
                        triangle(q, q + 18, q + 17);
                        triangle(q, q + 1, q + 18);
                    }
                }

                // 边依次为 +Z、−Z、+X、−X。沿边编号 0..16 表示外沿，21..35 表示内沿。
                for (unsigned edge = 0; edge < 4; ++edge) {
                    const auto pair = edge < 2 ? block / 5 : block % 5;
                    const auto level = edge % 2 ? (pair > 2 ? pair - 2 : 0u) : (pair <= 2 ? pair : 0u);
                    const auto vertex = [edge](unsigned id) {
                        const unsigned u = id % 20, v = id / 20;
                        return std::array{u + 17 * v, u + 17 * (16 - v), 17 * u + 16 - v, 17 * u + v}[edge];
                    };
                    const auto emit = [&](unsigned a, unsigned b, unsigned c) {
                        if (edge % 2) {
                            std::swap(b, c);
                        }
                        triangle(vertex(a), vertex(b), vertex(c));
                    };
                    if (level == 0) {
                        if (edge == 1) {
                            emit(21, 0, 1);
                        } else {
                            emit(0, 1, 21);
                        }
                        for (unsigned j = 1; j < 15; ++j) {
                            if (edge == 1) {
                                emit(j + 20, j + 1, j + 21);
                                emit(j + 20, j, j + 1);
                            } else if (edge == 2) {
                                emit(j + 20, j, j + 1);
                                emit(j + 20, j + 1, j + 21);
                            } else {
                                emit(j, j + 21, j + 20);
                                emit(j, j + 1, j + 21);
                            }
                        }
                        if (edge == 1) {
                            emit(35, 15, 16);
                        } else {
                            emit(15, 16, 35);
                        }
                        continue;
                    }
                    const auto step = 1u << level;
                    for (unsigned j = 0; j < 16; j += step) {
                        const auto mid = j + step / 2;
                        for (unsigned u = std::max(j, 1u); u < mid; ++u) {
                            emit(j, 21 + u, 20 + u);
                        }
                        emit(j, j + step, 20 + mid);
                        for (unsigned u = mid; u < std::min(j + step, 15u); ++u) {
                            if (step == 2) {
                                emit(j + step, 21 + u, 20 + u);
                            } else {
                                emit(20 + u, j + step, 21 + u);
                            }
                        }
                    }
                }
                result.used_indices[block] = static_cast<unsigned>(cursor - start);
            }
            cursor = OceanPatch::far_offset;
            triangle(0, 16, 272);
            triangle(272, 16, 288);
            constexpr std::array loop{0u, 1u, 3u, 2u, 0u};
            for (unsigned i = 0; i < 4; ++i) {
                const auto a = loop[i], b = loop[i + 1];
                triangle(corners[a], 289 + a, corners[b]);
                triangle(289 + a, 289 + b, corners[b]);
            }
            return result;
        }();
        return patch;
    }

    namespace {
        /** @brief 26a4350、26a4520 用两组四段 Hermite 插值，末段终点固定为 1。切线已按段缩放。 */
        float directional_weight(const OceanCascadeSource &source, float direction) {
            const auto &curve = source.curve;
            const auto second = source.point_count == 9 && direction >= curve[20];
            const auto start = second ? 20u : 0u;
            const auto values = second ? 8u : 44u;
            const auto outgoing = second ? 28u : 12u;
            const auto incoming = second ? 40u : 32u;
            const auto next_group = !second && source.point_count == 9;
            float sum = 0;
            for (unsigned i = 0; i < 4; ++i) {
                const float left = curve[start + i];
                const float right = i < 3 ? curve[start + i + 1] : (next_group ? curve[20] : 1.f);
                if (left > direction || (direction >= right && right != 1.f)) {
                    continue;
                }
                const float width = right - left;
                const float t = width < 1e-5f ? 2.f : (direction - left) * (1.f / width);
                const float t2 = t * t;
                const float t3 = t2 * t;
                const float end = i < 3 ? curve[values + i + 1] : curve[next_group ? 8 : 51];
                const float tangent = (t - 2.f * t2 + t3) * curve[outgoing + i] + (t3 - t2) * curve[incoming + i];
                sum += tangent + end * (3.f * t2 - 2.f * t3) + curve[values + i] * (-3.f * t2 + 2.f * t3 + 1.f);
            }
            return std::min(curve[49], std::max(curve[48], sum));
        }

        /** @brief 5c704c1..668 每个频点消耗完整随机对，包括零能量频点。 */
        float wave_sample(std::uint32_t &state) {
            constexpr std::uint64_t modulus = 2147483647;
            state = static_cast<std::uint32_t>((state ? state : 1u) * 0x5e30ull % modulus * 0x661full % modulus);
            return static_cast<float>(((state | 128u) >> 7) + 1u) * 0x1p-23f - 1.f;
        }

        float spectral_density(const OceanCascadeSource &source, float kx, float ky) {
            const auto k = std::sqrt(kx * kx + ky * ky);
            if (k < 1e-4f) {
                return 0;
            }
            auto direction = std::atan2(ky, kx) * 0.159154937f + 0.5f - source.direction_degrees * (1.f / 360.f);
            if (direction < 0) {
                direction += 1.f;
            }
            const auto a = directional_weight(source, direction);
            const auto w = a * source.speed * source.speed;
            if (w * 0.102040812f < 1e-6f) {
                return 0;
            }
            const auto k2 = k * k;
            const auto d = w * w * 0.010412327f * k2;
            const auto mask =
                source.cutoff > 0 ? std::clamp(source.tile_size * 3.f * k / source.cutoff - 2.f, 0.f, 1.f) : 1.f;
            return std::exp(-1.f / d) * source.amplitude / (k2 * k2) * a * (std::exp(-d * source.damping) * mask);
        }
    }

    bool ocean_initial_spectrum(const OceanCascadeSource &source,
        std::stop_token stop,
        OceanSpectrumSummary &summary,
        diagnostics::Failure &failure,
        std::vector<std::array<float, 2>> *amplitudes) {
        const auto n = source.cpu_resolution;
        // 限制单个元数据节点的同步计算量，不改变原始分辨率或缩小波谱。
        if (n > 1024 || (source.point_count != 5 && source.point_count != 9)) {
            return unavailable_content(failure, "BF cascade spectrum resolution or directional curve is unsupported");
        }
        if (source.tile_size <= 0) {
            return invalid_content(failure, "Invalid BF cascade tile size");
        }
        const auto inv = 1.f / source.tile_size;
        const auto radial = inv * 9.869605064f;
        std::uint32_t state = 1;
        std::vector<std::array<float, 2>> spectrum;
        if (amplitudes) {
            spectrum.reserve(n * n);
        }
        OceanSpectrumSummary result;
        for (std::uint32_t y = 0; y < n; ++y) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto dy = static_cast<float>(2 * y) - static_cast<float>(n);
            const auto ky = dy * std::numbers::pi_v<float> * inv;
            const auto row = dy * dy * radial;
            for (std::uint32_t x = 0; x < n; ++x) {
                float u, v, radius;
                do {
                    u = wave_sample(state);
                    v = wave_sample(state);
                    radius = u * u + v * v;
                } while (radius > 1.f);
                const auto gaussian = std::sqrt(-2.f * std::log(radius) / radius);
                const auto dx = static_cast<float>(2 * x) - static_cast<float>(n);
                const auto density = spectral_density(source, dx * -std::numbers::pi_v<float> * inv, ky);
                const auto scale = std::sqrt(density * 0.5f) * inv;
                const double real = u * gaussian * scale;
                const double imaginary = v * gaussian * scale;
                const double energy = real * real + imaginary * imaginary;
                // 5c70868..8c1 先按行合并，再乘倒数。保留与密度计算不同的舍入顺序。
                const auto q = std::sqrt((dx * dx * radial + row) * inv);
                const auto omega = std::sqrt(q * 9.8f);
                if (!std::isfinite(energy) || !std::isfinite(omega)) {
                    return invalid_content(failure, "Non-finite BF cascade spectrum");
                }
                result.max_omega = std::max(result.max_omega, omega);
                if (q > 1e-6f) {
                    result.max_inverse_k = std::max(result.max_inverse_k, 1.f / q);
                }
                if (amplitudes) {
                    spectrum.push_back({static_cast<float>(real), static_cast<float>(imaginary)});
                }
                result.energy += energy;
                if (energy > 0) {
                    ++result.nonzero;
                }
                if (energy > result.peak_energy) {
                    result.peak_energy = energy;
                    result.peak_index = y * n + x;
                }
            }
        }
        if (amplitudes) {
            *amplitudes = std::move(spectrum);
        }
        summary = result;
        return true;
    }
}
