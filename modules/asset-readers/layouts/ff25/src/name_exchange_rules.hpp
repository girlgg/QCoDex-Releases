#pragma once
#include <optional>
#include <array>
#include <qcodex/names/dictionary.hpp>
#include <string>
#include <string_view>
#include <cstdint>
#include <bit>
namespace qcodex::asset_readers::ff25::name_exchange {
    /**
     * @brief 普通资产名称的原始字节累加器；原生引用与外围名称匹配共用同一规则。
     * @note 仅折叠 ASCII 大写及连续混合路径分隔符，保留末尾分隔符；高位字节按 signed8 扩展。
     * 不解释 #x4、数字键或引用 marker。MP 418 / SP 414 个普通名称入口已分别核对。
     */
    class OrdinaryAssetNameHash {
    public:
        /// @brief 从非空且末尾无分隔符的已注册名称续算后缀。最高位不影响低 63 位结果。
        static OrdinaryAssetNameHash from_stem(std::uint64_t key) {
            OrdinaryAssetNameHash result;
            result.hash = key;
            result.has_input = true;
            return result;
        }
        void append(std::uint8_t byte) {
            const bool separator = byte == '/' || byte == '\\';
            if (separator && previous_separator) {
                return;
            }
            previous_separator = separator;
            if (separator) {
                byte = '/';
            } else if (byte >= 'A' && byte <= 'Z') {
                byte += 32;
            }
            const auto value = static_cast<std::uint64_t>(static_cast<std::int64_t>(std::bit_cast<std::int8_t>(byte)));
            hash = (hash ^ value) * 0x100000001b3;
            has_input = true;
        }
        /// @brief 返回低 63 位普通名称键；空名称返回零。
        std::uint64_t key() const {
            return has_input ? hash & 0x7fffffffffffffff : 0;
        }

    private:
        std::uint64_t hash = 0x47f5817a5ef961ba;
        bool previous_separator = false;
        bool has_input = false;
    };
    inline constexpr std::array<std::string_view, 13> audio_languages = {"simplified_chinese",
        "traditional_chinese",
        "japanese",
        "korean",
        "french",
        "german",
        "spanish",
        "italian",
        "russian",
        "polish",
        "arabic",
        "brazilian_portuguese",
        "latin_american_spanish"};
    /** @brief 由目标音频键反查已知语言后缀的英文候选键；调用者仍须复算候选与目标键。 */
    void audio_variant_keys(names::Key, std::vector<names::DictionaryVariantKey> &);

    struct Rule {
        std::string_view id, domain;
        std::uint64_t storage_mask, compare_mask;
        std::size_t width;
    };
    const Rule *rule_for_domain(std::string_view);
    const Rule *rule_by_id(std::string_view);
    std::string normalize(std::string_view, const Rule &);
    std::uint64_t hash_of(std::string_view, const Rule &);
    std::optional<std::uint64_t> parse_hash(std::string_view, const Rule &);
    std::string format_hash(std::uint64_t, const Rule &);
    /// @brief 计算普通资产名称低 63 位键；文本不解释为数字键或 #x4 引用字面量。
    std::uint64_t asset_hash(std::string_view);
    /// @brief FastFile 独立名称合同；不套用普通资产名称的分隔符折叠和符号扩展。
    std::uint64_t fastfile_hash(std::string_view);
    std::uint64_t bone_hash(std::string_view);
}
