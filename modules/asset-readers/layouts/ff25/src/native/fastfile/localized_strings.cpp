#include <qcodex/localization/message.hpp>
#include "localized_strings.hpp"
#include "localized_string_algorithm.hpp"

#include <algorithm>
#include <vector>
#include <format>

namespace qcodex::asset_readers::ff25::native::strings {
    namespace {
        bool check_cancel(std::stop_token cancel, diagnostics::Failure &operation_failure) {
            if (cancel.stop_requested()) {
                operation_failure = diagnostics::Failure{"cancelled",
                    localization::message("message.localized-strings.localization_decoding_cancelled"),
                    diagnostics::FailureKind::cancelled};
                return false;
            }
            return true;
        }
        bool valid_utf8(std::span<const std::uint8_t> bytes) {
            std::size_t position = 0;
            while (position < bytes.size()) {
                const auto first = bytes[position++];
                if (first < 0x80) {
                    continue;
                }
                std::uint32_t value = 0;
                std::uint32_t minimum = 0;
                std::size_t continuation = 0;
                if (first >= 0xc2 && first <= 0xdf) {
                    value = first & 0x1f;
                    minimum = 0x80;
                    continuation = 1;
                } else if (first >= 0xe0 && first <= 0xef) {
                    value = first & 0x0f;
                    minimum = 0x800;
                    continuation = 2;
                } else if (first >= 0xf0 && first <= 0xf4) {
                    value = first & 0x07;
                    minimum = 0x10000;
                    continuation = 3;
                } else {
                    return false;
                }
                if (continuation > bytes.size() - position) {
                    return false;
                }
                for (std::size_t index = 0; index < continuation; ++index) {
                    const auto next = bytes[position++];
                    if ((next & 0xc0) != 0x80) {
                        return false;
                    }
                    value = (value << 6) | (next & 0x3f);
                }
                if (value < minimum || value > 0x10ffff || (value >= 0xd800 && value <= 0xdfff)) {
                    return false;
                }
            }
            return true;
        }

    } // namespace

    bool codec(std::string_view value, Codec &operation_output, diagnostics::Failure &operation_failure) {
        if (value.empty() || value == "r13-legacy") {
            operation_output = Codec::r13_legacy;
            return true;
        }
        if (value == "r13-a6") {
            operation_output = Codec::r13_a6;
            return true;
        }
        if (value == "sp-2.0.452.46199") {
            operation_output = Codec::sp_46199;
            return true;
        }
        if (value == "mp-2.0.452.46198") {
            operation_output = Codec::mp_46198;
            return true;
        }
        if (value == "cod25-29648188") {
            operation_output = Codec::cod25_29648188;
            return true;
        }
        operation_failure = diagnostics::Failure{"unsupported_string_encoding",
            qcodex::localization::message("message.localized-strings.unsupported_encoding", {std::string(value)})};
        return false;
    }
    std::string_view codec_id(Codec value) {
        switch (value) {
        case Codec::r13_legacy:
            return "r13-legacy";
        case Codec::r13_a6:
            return "r13-a6";
        case Codec::mp_46198:
            return "mp-2.0.452.46198";
        case Codec::sp_46199:
            return "sp-2.0.452.46199";
        case Codec::cod25_29648188:
            return "cod25-29648188";
        }
        return {};
    }

    bool isolatable_decode_error(std::string_view code) {
        return code == "invalid_string_input" || code == "invalid_string_header" || code == "invalid_string_length" ||
            code == "invalid_string_utf8" || code == "missing_runtime_string_seed" || code == "string_runtime_locked" ||
            code == "unsupported_string_encoding" || code == "invalid_string_control";
    }

    bool decode(std::span<const std::uint8_t> raw,
        std::string &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        Codec selected) {
        if (!check_cancel(cancel, operation_failure)) {
            return false;
        }

        if (raw.size() >= algorithm::capacity) {
            operation_failure = {"invalid_string_input",
                std::format("FF25 {} string exceeds the product byte limit", codec_id(selected))};
            return false;
        }
        if (std::ranges::find(raw, std::uint8_t{0}) != raw.end()) {
            operation_failure = {"invalid_string_input",
                std::format("FF25 {} CString input contains its physical NUL terminator", codec_id(selected))};
            return false;
        }
        std::vector<std::uint8_t> decoded;
        if (!algorithm::decode(selected, raw, decoded, operation_failure)) {
            return false;
        }
        if (!valid_utf8(decoded)) {
            operation_failure = {"invalid_string_utf8",
                std::format("FF25 {} decoded bytes are not valid UTF-8 (marker 0x{:02x})",
                    codec_id(selected),
                    raw.empty() ? 0 : raw.front())};
            return false;
        }
        const auto control = std::ranges::find_if(decoded, [](std::uint8_t byte) {
            return (byte < 0x20 && byte != '\t' && byte != '\n' && byte != '\r') || byte == 0x7f;
        });
        if (control != decoded.end()) {
            operation_failure = {"invalid_string_control",
                std::format("FF25 {} decoded text contains control 0x{:02x} at byte {} (marker 0x{:02x})",
                    codec_id(selected),
                    *control,
                    std::distance(decoded.begin(), control),
                    raw.empty() ? 0 : raw.front())};
            return false;
        }
        if (!check_cancel(cancel, operation_failure)) {
            return false;
        }
        operation_output.assign(decoded.begin(), decoded.end());
        return true;
    }
} // namespace qcodex::asset_readers::ff25::native::strings
