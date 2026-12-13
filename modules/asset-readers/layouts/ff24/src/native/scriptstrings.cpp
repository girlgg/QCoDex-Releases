/**
 * @file
 * @brief FF24固定码域的普通C++字符串解码入口。
 * @note 普通参数来自原dispatcher RVA 0x0271c8d0及42个helper的直接常量赋值，
 *       Chain系数转录自DeCoDer的plugins/cod23/resources/decoder/scriptstrings.bin（C23STR01）。
 *       scriptstring_parameters.hpp与scriptstring_chains.hpp保留分支、取得方式和更新定位。
 * @note Chain使用固定系数数组，原编译前发生器仍未知；运行时直接索引C++参数，不计算资源哈希。
 *       更新须同步来源码域、marker/selector、长度/NUL及相应参数，不能只替换seed或系数。
 *       研究导航见 research/cross-version/serialization-and-strings/README.md；该目录不参与构建或运行。
 */
#include <qcodex/localization/message.hpp>
#include "scriptstrings.hpp"
#include "scriptstring_parameters.hpp"
#include <Windows.h>
#include <algorithm>

namespace qcodex::asset_readers::ff24::native {
    namespace {
        bool utf8(ByteSpan bytes, std::string &output, diagnostics::Failure &failure) {
            if (!bytes.empty() &&
                !MultiByteToWideChar(CP_UTF8,
                    MB_ERR_INVALID_CHARS,
                    reinterpret_cast<const char *>(bytes.data()),
                    static_cast<int>(bytes.size()),
                    nullptr,
                    0)) {
                failure = {"invalid_fastfile",
                    localization::message("message.scriptstrings.iw_ff24_scriptstring_is_not_utf_8")};
                return false;
            }
            output = std::string(bytes.begin(), bytes.end());
            return true;
        }
    }

    bool decode_scriptstring(ByteSpan raw, std::string &output, diagnostics::Failure &failure) {
        if (raw.empty() || (raw[0] & 0xc0) != 0x80) {
            return utf8(raw, output, failure);
        }

        const auto &route = scriptstring_data::routes[raw[0] - 128];
        Bytes text;
        switch (route.kind) {
        case scriptstring_data::RouteKind::helper: {
            if (raw.size() < 3 || !raw[2] || raw.size() != std::size_t(raw[2]) + 2) {
                failure = {"invalid_fastfile",
                    localization::message("message.scriptstrings.encoded_iw_ff24_scriptstring_length_differs")};
                return false;
            }
            text.assign(raw.begin() + 3, raw.end());
            const auto &rule = scriptstring_data::helpers[route.helper_or_offset][raw[1] >> 2];
            // 原Chain还旋转末尾NUL；物理终止符已由CString读取者移除，ROR8(0,r)仍为0。
            if (!iw_fastfile::strings::decode_bytes(text, rule)) {
                failure = {"initialization_defect", "FF24 Chain coefficients do not cover the encoded payload"};
                return false;
            }
            break;
        }
        case scriptstring_data::RouteKind::inlined:
            text.assign(raw.begin() + 1, raw.end());
            iw_fastfile::strings::decode_splitmix(text, route.seed);
            break;
        case scriptstring_data::RouteKind::cached:
            if (raw.size() < route.helper_or_offset) {
                failure = {"invalid_fastfile",
                    localization::message("message.scriptstrings.encoded_iw_ff24_scriptstring_length_differs")};
                return false;
            }
            text.assign(raw.begin() + route.helper_or_offset, raw.end());
            break;
        case scriptstring_data::RouteKind::unsupported:
            failure = {"semantic_unknown",
                localization::message(
                    "message.scriptstrings.unrecovered_iw_ff24_scriptstring_marker", {std::to_string(raw[0])})};
            return false;
        }

        if (std::ranges::find(text, 0) != text.end()) {
            failure = {"invalid_fastfile",
                localization::message("message.scriptstrings.decoded_iw_ff24_scriptstring_has_an_interior_terminator")};
            return false;
        }
        return utf8(text, output, failure);
    }
}
