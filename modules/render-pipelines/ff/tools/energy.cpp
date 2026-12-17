#include <DirectXPackedVector.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <numbers>

namespace {
    using Coefficients = std::array<double, 4>;
    constexpr double pi = std::numbers::pi;
    constexpr int samples = 128;

    /// @brief 以 GGX 半角分布和相关 Smith 可见性积分两对菲涅耳系数。半周对称，p 轴换元加密端点。
    Coefficients integrate(double nv, double gloss) {
        if (gloss == 1) {
            const double f = std::pow(1 - nv, 3.4);
            const double g = std::pow(1 - nv, 5);
            return {1 - f, f, 1 - g, g};
        }
        const double a = std::pow(1 - gloss, 4);
        const double sv = std::sqrt(a + (1 - a) * nv * nv);
        const double vx = std::sqrt(1 - nv * nv);
        Coefficients result{};
        for (int i = 0; i < samples; ++i) {
            const double p = pi * (i + 0.5) / samples;
            const double nh = 1 / std::sqrt(1 + a * std::pow(std::tan(p * 0.5), 2));
            const double hx = vx * std::sqrt(1 - nh * nh);
            const double weight = pi * std::sin(p) / (samples * samples);
            for (int j = 0; j < samples; ++j) {
                const double vh = nv * nh + hx * std::cos(pi * (j + 0.5) / samples);
                const double nl = 2 * vh * nh - nv;
                if (nl <= 0) {
                    continue;
                }
                const double sl = std::sqrt(a + (1 - a) * nl * nl);
                const double w = weight * nl * vh / (nh * (nl * sv + nv * sl));
                const double x = std::max(0.0, 1 - vh);
                const double f = std::pow(x, 3.4);
                const double g = x * x * x * x * x;
                result[0] += w * (1 - f);
                result[1] += w * f;
                result[2] += w * (1 - g);
                result[3] += w * g;
            }
        }
        return result;
    }
}

int main(int argc, char **argv) {
    if (argc != 2) {
        return 1;
    }
    std::ofstream file(argv[1]);
    file << "static constexpr unsigned char energy_bytes[] = {\n";
    std::array<unsigned short, 64 * 64 * 4> halves{};
    std::size_t channel = 0;
    for (int row = 0; row < 64; ++row) {
        for (int column = 0; column < 64; ++column) {
            for (double c : integrate(column / 63.0, row / 63.0)) {
                c = std::clamp(c, 0.0, 1.0);
                file << std::lround(c * 255) << ",";
                halves[channel++] = DirectX::PackedVector::XMConvertFloatToHalf(static_cast<float>(c));
            }
            file << '\n';
        }
    }
    file << "};\nstatic constexpr unsigned short energy_halves[] = {\n";
    for (auto half : halves) {
        file << half << ",\n";
    }
    file << "};\n";
    file.close();
    return file ? 0 : 1;
}
