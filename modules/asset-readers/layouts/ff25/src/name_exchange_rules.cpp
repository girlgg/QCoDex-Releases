#include "name_exchange_rules.hpp"
#include <qcodex/io/path.hpp>
#include <array>
#include <algorithm>
#include <charconv>
#include <format>

namespace qcodex::asset_readers::ff25::name_exchange {
    /// @brief 仅展开已知音频语言后缀；映射归词库所有，不写入文件名称证据。
    void audio_variant_keys(names::Key key, std::vector<names::DictionaryVariantKey> &output) {
        constexpr names::Key mask = 0x7fffffffffffffff;
        constexpr names::Key prime = 0x100000001b3;
        constexpr names::Key inverse = 0x4e965057aff6957b;
        static_assert((prime * inverse & mask) == 1);
        for (const auto language : audio_languages) {
            auto parent = key & mask;
            for (auto byte = language.rbegin(); byte != language.rend(); ++byte) {
                parent = ((parent * inverse) ^ static_cast<unsigned char>(*byte)) & mask;
            }
            for (const unsigned char byte : std::string_view("english")) {
                parent = ((parent ^ byte) * prime) & mask;
            }
            output.push_back({parent, "." + std::string(language)});
        }
    }

    namespace {
        constexpr std::uint64_t mask = 0x7fffffffffffffff;
        constexpr std::array rules = {Rule{"fnv-layout25-iw-assets-v2", "asset", mask, mask, 16},
            Rule{"fnv-layout25-fastfile-v1", "fastfile", mask, mask, 16},
            Rule{"fnv-layout25-standard-bone-v1", "bone", UINT64_MAX, UINT64_MAX, 16},
            Rule{"fnv-layout25-fnv1a32-assettypes-v1", "asset_type", UINT32_MAX, UINT32_MAX, 8}};
        std::uint64_t fold(std::string_view name, std::uint64_t seed, bool slash) {
            for (unsigned char c : name) {
                if (c >= 'A' && c <= 'Z') {
                    c += 32;
                }
                if (slash && c == '\\') {
                    c = '/';
                }
                seed = (seed ^ c) * 0x100000001b3;
            }
            return seed;
        }
        bool whitespace(wchar_t c) {
            return (c >= 9 && c <= 13) || c == 32 || c == 0x85 || c == 0xa0 || c == 0x1680 ||
                (c >= 0x2000 && c <= 0x200a) || c == 0x2028 || c == 0x2029 || c == 0x202f || c == 0x205f || c == 0x3000;
        }
    }
    const Rule *rule_for_domain(std::string_view domain) {
        const auto found = std::ranges::find(rules, domain, &Rule::domain);
        return found == rules.end() ? nullptr : &*found;
    }
    const Rule *rule_by_id(std::string_view id) {
        const auto found = std::ranges::find(rules, id, &Rule::id);
        return found == rules.end() ? nullptr : &*found;
    }
    std::string normalize(std::string_view value, const Rule &rule) {
        if (rule.domain == "asset_type") {
            return std::string(value);
        }
        std::string result;
        result.reserve(value.size());
        for (auto c : value) {
            if (c >= 'A' && c <= 'Z') {
                c = static_cast<char>(c + 32);
            }
            if ((rule.domain == "asset" || rule.domain == "fastfile") && c == '\\') {
                c = '/';
            }
            if (rule.domain == "asset" && c == '/' && !result.empty() && result.back() == '/') {
                continue;
            }
            result.push_back(c);
        }
        return result;
    }
    std::uint64_t asset_hash(std::string_view value) {
        OrdinaryAssetNameHash hash;
        for (const unsigned char byte : value) {
            hash.append(byte);
        }
        return hash.key();
    }
    std::uint64_t fastfile_hash(std::string_view value) {
        return fold(value, 0x47f5817a5ef961ba, true);
    }
    std::uint64_t bone_hash(std::string_view value) {
        return fold(value, 0xcbf29ce484222325, false);
    }
    std::uint64_t hash_of(std::string_view value, const Rule &rule) {
        if (rule.domain == "asset_type") {
            std::uint32_t hash = 0x811c9dc5;
            for (unsigned char c : value) {
                hash = (hash ^ c) * 0x1000193;
            }
            return hash;
        }
        return (rule.domain == "bone"              ? bone_hash(value)
                       : rule.domain == "fastfile" ? fastfile_hash(value)
                                                   : asset_hash(value)) &
            rule.storage_mask;
    }
    std::optional<std::uint64_t> parse_hash(std::string_view value, const Rule &rule) {
        std::wstring wide;
        if (diagnostics::Failure decoded_failure; !io::decode_utf8(value, wide, decoded_failure)) {
            return {};
        }
        std::size_t first = 0, last = wide.size();
        while (first < last && whitespace(wide[first])) {
            ++first;
        }
        while (last > first && whitespace(wide[last - 1])) {
            --last;
        }
        std::string digits;
        if (diagnostics::Failure encoded_failure;
            !io::encode_utf16(std::wstring_view(wide).substr(first, last - first), digits, encoded_failure)) {
            return {};
        }
        while (digits.starts_with("0x")) {
            digits.erase(0, 2);
        }
        while (digits.starts_with("0X")) {
            digits.erase(0, 2);
        }
        if (digits.size() != rule.width) {
            return {};
        }
        std::uint64_t hash = 0;
        const auto parsed = std::from_chars(digits.data(), digits.data() + digits.size(), hash, 16);
        if (parsed.ec != std::errc{} || parsed.ptr != digits.data() + digits.size()) {
            return {};
        }
        return hash;
    }
    std::string format_hash(std::uint64_t value, const Rule &rule) {
        return std::format("0x{:0{}x}", value, rule.width);
    }
}
