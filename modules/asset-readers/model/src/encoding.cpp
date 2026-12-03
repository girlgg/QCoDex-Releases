#include <qcodex/asset_readers/model/encoding.hpp>
#include <bit>
#include <cmath>
#include <limits>

namespace qcodex::asset_readers::model {
    float half_float(std::uint16_t bits) {
        const float sign = bits & 0x8000 ? -1.f : 1.f;
        const auto exponent = (bits >> 10) & 31;
        const auto fraction = bits & 1023;
        if (!exponent) {
            return sign * std::ldexp(float(fraction), -24);
        }
        if (exponent == 31) {
            return fraction ? std::numeric_limits<float>::quiet_NaN() : sign * std::numeric_limits<float>::infinity();
        }
        return sign * std::ldexp(1.f + float(fraction) / 1024.f, int(exponent) - 15);
    }

    std::uint16_t float_half(float value) {
        const auto bits = std::bit_cast<std::uint32_t>(value);
        const auto sign = (bits >> 16) & 0x8000u;
        const auto exponent = (bits >> 23) & 0xffu;
        const auto fraction = bits & 0x7fffffu;
        if (exponent > 142u) {
            const auto payload = exponent == 255u && fraction ? 0x200u | (fraction >> 13) : 0u;
            return static_cast<std::uint16_t>(sign | 0x7c00u | payload);
        }
        if (exponent >= 113u) {
            const auto magnitude = (exponent - 112u) << 23 | fraction;
            const auto rounded = (magnitude + 0xfffu + ((magnitude >> 13) & 1u)) >> 13;
            return static_cast<std::uint16_t>(sign | rounded);
        }
        if (exponent < 102u) {
            return static_cast<std::uint16_t>(sign);
        }
        const auto mantissa = 0x800000u | fraction;
        const auto shift = 126u - exponent;
        const auto halfway = 1u << (shift - 1u);
        const auto rounded = (mantissa + halfway - 1u + ((mantissa >> shift) & 1u)) >> shift;
        return static_cast<std::uint16_t>(sign | rounded);
    }

    bool local_rotation(const std::array<std::int16_t, 4> &encoded, asset::Vec4 &rotation) {
        asset::Vec4 candidate;
        float squared_length = 0;
        for (std::size_t component = 0; component < encoded.size(); ++component) {
            const auto value = float(encoded[component]) / 32767.f;
            candidate[component] = value;
            squared_length += value * value;
        }
        const auto length = std::sqrt(squared_length);
        if (!std::isfinite(length) || std::abs(length - 1.f) > 0.002f) {
            return false;
        }
        for (auto &value : candidate) {
            value /= length;
        }
        rotation = candidate;
        return true;
    }
}
