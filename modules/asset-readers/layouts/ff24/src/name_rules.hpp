#pragma once
#include <cstdint>
#include <string_view>

namespace qcodex::asset_readers::ff24::name_rules {
    inline constexpr std::uint64_t mask = 0x7fffffffffffffff;
    inline constexpr auto rule = "iwffa100-v24:iw-fnv1a:utf8:ascii-lower:slash:mask63:v1";
    inline std::uint64_t hash(std::string_view name) {
        std::uint64_t value = 0x47f5817a5ef961ba;
        for (unsigned char byte : name) {
            if (byte == '\\') {
                byte = '/';
            } else if (byte >= 'A' && byte <= 'Z') {
                byte += 32;
            }
            value = (value ^ byte) * 0x100000001b3;
        }
        return value & mask;
    }
}
