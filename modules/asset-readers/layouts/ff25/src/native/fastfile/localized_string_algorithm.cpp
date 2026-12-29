/**
 * @file
 * @brief FF25历史Beta/A6及MP 2.0.452.46198的显式码域解码。
 * @note Beta/A6来源见各参数文件；MP来源为该构建normalizer RVA 0x087a8460和41个已形成decoder，
 * seed与反馈由各分支的实际常量加载取得，完整来源导航保存在localized_string_mp_tables.hpp。
 * @note SP 2.0.452.46199 的独立已认证正文确认 41×32 路由、974 个普通参数、338 个 Chain
 * 模板及 16 个 inline 初值与历史 A6 相同，因此共享同一不可变数学数据，保留独立请求码域。
 * 来源：ff-algorithms/ff25-current/restored-sp/index.md、inplace-sp/contract.md 及已核验模板比较；
 * 数据不从游戏版本号、文件名或 UTF-8 结果选择，也不把相同规则扩展到后续 epoch。
 * @note MP五个额外状态族来自原生encoder/decoder的代数逆关系；使用u32回绕与明确反馈方向。
 * Chain保留固定C++系数；产品不读取原码、研究文件或runtime捕获表，不计算旋转资源哈希。
 */
#include "localized_string_algorithm.hpp"
#include "localized_string_tables.hpp"
#include "localized_string_a6_tables.hpp"
#include "localized_string_cod25_tables.hpp"
#include "localized_string_mp_tables.hpp"
#include <bit>
#include <format>

namespace qcodex::asset_readers::ff25::native::strings::algorithm {
    namespace {
        std::uint8_t conditional_xor(std::uint8_t byte, std::uint8_t key) {
            return byte == key ? byte : static_cast<std::uint8_t>(byte ^ key);
        }

        /// @brief 在1..255非零字节环上取原生加法的逆，不把零引入CString正文。
        std::uint8_t subtract_nonzero(std::uint8_t byte, std::uint8_t key) {
            return static_cast<std::uint8_t>((static_cast<std::uint32_t>(byte) + 254u - key % 255u) % 255u + 1u);
        }

        bool apply_variant(const Variant &variant, std::span<std::uint8_t> text) {
            using Common = iw_fastfile::strings::Family;
            switch (variant.kind) {
            case VariantKind::Add:
                return iw_fastfile::strings::decode_bytes(text, {Common::Add, variant.seed, {}});
            case VariantKind::Sub:
                return iw_fastfile::strings::decode_bytes(text, {Common::Sub, variant.seed, {}});
            case VariantKind::Mul:
                return iw_fastfile::strings::decode_bytes(text, {Common::Mul, variant.seed, {}});
            case VariantKind::Chain:
                return iw_fastfile::strings::decode_bytes(text, {Common::Chain, 0, variant.rotations});
            default:
                break;
            }

            auto state = variant.seed;
            auto feedback = variant.feedback_initial;
            for (std::size_t position = 0; position < text.size(); ++position) {
                const auto index = static_cast<std::uint32_t>(position);
                const auto cipher = text[position];
                switch (variant.kind) {
                case VariantKind::XorShift:
                    state ^= state << 13;
                    state ^= state >> 17;
                    state ^= state << 5;
                    text[position] = std::rotr(
                        conditional_xor(cipher, static_cast<std::uint8_t>(state >> 24)), static_cast<int>(state >> 29));
                    break;
                case VariantKind::AvalancheFeedback: {
                    const auto mixed = (state ^ (state >> 16)) * 0x7feb352du;
                    state = mixed ^ (mixed >> 15);
                    const auto key = static_cast<std::uint8_t>((mixed >> 23) ^ feedback);
                    text[position] = conditional_xor(std::rotr(cipher, static_cast<int>((mixed >> 27) & 7)), key);
                    feedback = cipher;
                    break;
                }
                case VariantKind::LcgNonzeroAdd:
                    state = state * 0x19660du + 0x3c6ef35fu + index;
                    text[position] = std::rotr(subtract_nonzero(cipher, static_cast<std::uint8_t>(state >> 24)),
                        static_cast<int>((state >> (index & 7)) & 7));
                    break;
                case VariantKind::StateNibbleMix: {
                    state = state * 0x85ebca77u + 0xc2b2ae3eu + 2u * index;
                    const auto key = static_cast<std::uint8_t>((state >> ((8u * index) & 24u)) ^ (index * 0x53u));
                    const auto unswapped = (state >> 31) != (index & 1) ? std::rotl(cipher, 4) : cipher;
                    text[position] =
                        subtract_nonzero(conditional_xor(unswapped, key), static_cast<std::uint8_t>(29u * index));
                    break;
                }
                case VariantKind::LcgPlainFeedback:
                    state = state * 0x2c9277b5u + 0xac564b06u + index;
                    text[position] = subtract_nonzero(std::rotr(cipher, static_cast<int>((state >> 28) & 7)),
                        static_cast<std::uint8_t>(state ^ feedback));
                    feedback = text[position];
                    break;
                default:
                    return false;
                }
            }
            return true;
        }

        Variant cod25_variant(const cod25::Selector &entry) {
            if (entry.kind == VariantKind::Chain) {
                return {entry.kind, entry.seed, cod25::chains[entry.rotation]};
            }
            return {entry.kind, entry.seed, {}};
        }

        struct CodecMarkers {
            std::uint8_t busy;
            std::uint8_t runtime;
        };

        CodecMarkers codec_markers(Codec selected) {
            switch (selected) {
            case Codec::r13_legacy:
                return {0xb2, 0xbf};
            case Codec::r13_a6:
                return {0xae, 0x8e};
            case Codec::mp_46198:
                return {0x84, 0x8a};
            case Codec::sp_46199:
                return {0xae, 0x8e};
            case Codec::cod25_29648188:
                return {0x8f, 0x9c};
            }
            return {};
        }

        Route route_for(Codec selected, std::uint8_t marker) {
            if (selected == Codec::cod25_29648188) {
                return cod25::routes[marker - 128];
            }
            if (selected == Codec::mp_46198) {
                return mp_46198::routes[marker - 128];
            }
            if (selected == Codec::r13_legacy) {
                return MARKER_ROUTES[marker - 128];
            }
            if (const auto seed = a6::inline_seeds[marker - 128]) {
                return {RouteKind::Inlined, 0, seed, 0xac};
            }
            const auto route = a6::routes[marker - 128];
            if (route >= 0) {
                return {RouteKind::Helper, static_cast<std::size_t>(route), 0, 0xa6};
            }
            if (route == -2 || route == -3) {
                return {RouteKind::Identity, 0, 0, static_cast<std::uint8_t>(route == -2 ? 0xa6 : 0xac)};
            }
            return {RouteKind::Passthrough, 0, 0, 0};
        }
    }

    bool decode(Codec selected,
        std::span<const std::uint8_t> raw,
        std::vector<std::uint8_t> &output,
        diagnostics::Failure &failure) {
        if (raw.empty() || raw.front() < 0x80 || raw.front() >= 0xc0) {
            output.assign(raw.begin(), raw.end());
            return true;
        }
        const auto marker = raw.front();
        const auto name = codec_id(selected);
        const auto [busy, runtime] = codec_markers(selected);
        if (marker == busy) {
            failure = {"string_runtime_locked", std::format("FF25 {} marker 0x{:02x} is runtime-locked", name, marker)};
            return false;
        }
        if (marker == 0x90 || marker == 0xa0 || marker == 0xb0) {
            failure = {"unsupported_string_encoding",
                std::format("FF25 {} marker 0x{:02x} takes the native default busy return", name, marker)};
            return false;
        }
        if (raw.size() < 3) {
            failure = {
                "invalid_string_header", std::format("FF25 {} marker 0x{:02x} has an incomplete header", name, marker)};
            return false;
        }
        if (marker == runtime) {
            const auto index = static_cast<std::uint16_t>(255u * raw[1] + (0xff00u | raw[2]));
            failure = {"missing_runtime_string_seed",
                std::format(
                    "FF25 {} marker 0x{:02x} requires an unavailable runtime word at index {}", name, marker, index)};
            return false;
        }

        const auto route = route_for(selected, marker);
        std::vector<std::uint8_t> text(raw.begin() + 3, raw.end());
        switch (route.kind) {
        case RouteKind::Helper: {
            if (selected == Codec::cod25_29648188 && raw[1] == 0) {
                failure = {"invalid_string_header",
                    std::format("FF25 {} helper marker 0x{:02x} has a zero selector byte", name, marker)};
                return false;
            }
            if (!raw[2] || std::size_t(raw[2]) + 2 != raw.size()) {
                failure = {"invalid_string_length",
                    std::format("FF25 {} helper marker 0x{:02x} declares length {} for {} wire bytes",
                        name,
                        marker,
                        raw[2],
                        raw.size())};
                return false;
            }
            const auto selector = raw[1] >> 3;
            Variant selected_variant{};
            const Variant *variant;
            if (selected == Codec::mp_46198) {
                variant = &mp_46198::helpers[route.helper][selector];
            } else if (selected == Codec::cod25_29648188) {
                selected_variant = cod25_variant(cod25::selectors[route.helper][selector]);
                variant = &selected_variant;
            } else if ((selected == Codec::r13_a6 || selected == Codec::sp_46199)) {
                const auto &entry = a6::helpers[route.helper][selector];
                if (!entry.supported) {
                    failure = {"unsupported_string_encoding",
                        std::format(
                            "FF25 {} marker 0x{:02x} selector {} has no known variant", name, marker, selector)};
                    return false;
                }
                variant = &entry.variant;
            } else {
                variant = &HELPERS[route.helper][selector];
            }
            if (!apply_variant(*variant, text)) {
                failure = {"invalid_string_rule",
                    std::format(
                        "FF25 {} marker 0x{:02x} selector {} has insufficient rule data", name, marker, selector)};
                return false;
            }
            break;
        }
        case RouteKind::Inlined:
            iw_fastfile::strings::decode_splitmix(text, route.seed);
            break;
        case RouteKind::Identity:
            break;
        case RouteKind::Passthrough:
            failure = {
                "unsupported_string_encoding", std::format("FF25 {} marker 0x{:02x} has no known route", name, marker)};
            return false;
        }
        output = std::move(text);
        return true;
    }
}
