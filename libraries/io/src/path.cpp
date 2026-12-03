#include <qcodex/localization/message.hpp>
#include <qcodex/io/path.hpp>
#include "file_result.hpp"
#include <Windows.h>
#include <limits>
#include <algorithm>
#include <cwctype>
#include <cstdint>

namespace qcodex::io {
    namespace {
        diagnostics::Failure filesystem_failure(const std::error_code &error) {
            return {"io_error", error_message(error), diagnostics::FailureKind::error, error};
        }
        bool string_length(std::size_t size, int &length, diagnostics::Failure &failure) {
            if (size > static_cast<std::size_t>((std::numeric_limits<int>::max)())) {
                failure = {"string_encoding_range",
                    localization::message("message.path.path_exceeds_the_windows_string_api_range")};
                return false;
            }
            length = static_cast<int>(size);
            return true;
        }
    } // namespace
    bool query_status(
        const std::filesystem::path &path, std::filesystem::file_status &output, diagnostics::Failure &failure) {
        std::error_code error;
        const auto status = std::filesystem::status(path, error);
        if (error && status.type() != std::filesystem::file_type::not_found) {
            failure = filesystem_failure(error);
            return false;
        }
        output = status;
        return true;
    }
    bool query_link_status(
        const std::filesystem::path &path, std::filesystem::file_status &output, diagnostics::Failure &failure) {
        std::error_code error;
        const auto status = std::filesystem::symlink_status(path, error);
        if (error && status.type() != std::filesystem::file_type::not_found) {
            failure = filesystem_failure(error);
            return false;
        }
        output = status;
        return true;
    }
    bool resolve_path(const std::filesystem::path &path, std::filesystem::path &output, diagnostics::Failure &failure) {
        std::error_code error;
        auto resolved = std::filesystem::canonical(path, error);
        if (error) {
            failure = filesystem_failure(error);
            return false;
        }
        output = std::move(resolved);
        return true;
    }
    bool same_file(const std::filesystem::path &first,
        const std::filesystem::path &second,
        bool &output,
        diagnostics::Failure &failure) {
        std::error_code error;
        const bool same = std::filesystem::equivalent(first, second, error);
        if (error) {
            failure = filesystem_failure(error);
            return false;
        }
        output = same;
        return true;
    }
    bool decode_utf8(std::string_view text, std::wstring &output, diagnostics::Failure &failure) {
        if (text.empty()) {
            output.clear();
            return true;
        }
        int length = 0;
        if (!string_length(text.size(), length, failure)) {
            return false;
        }
        const auto count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), length, nullptr, 0);
        if (!count) {
            failure = detail::system_failure("message.path.path_encoding");
            return false;
        }
        std::wstring result(static_cast<std::size_t>(count), L'\0');
        if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), length, result.data(), count)) {
            failure = detail::system_failure("message.path.path_encoding");
            return false;
        }
        output = std::move(result);
        return true;
    }
    bool encode_utf16(std::wstring_view text, std::string &output, diagnostics::Failure &failure) {
        if (text.empty()) {
            output.clear();
            return true;
        }
        int length = 0;
        if (!string_length(text.size(), length, failure)) {
            return false;
        }
        const auto count =
            WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), length, nullptr, 0, nullptr, nullptr);
        if (!count) {
            failure = detail::system_failure("message.path.path_encoding");
            return false;
        }
        std::string result(static_cast<std::size_t>(count), '\0');
        if (!WideCharToMultiByte(
                CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), length, result.data(), count, nullptr, nullptr)) {
            failure = detail::system_failure("message.path.path_encoding");
            return false;
        }
        output = std::move(result);
        return true;
    }
    bool decode_path(std::string_view text, std::filesystem::path &output, diagnostics::Failure &failure) {
        if (text.find('\0') != std::string_view::npos) {
            failure = {"invalid_file_path", localization::message("message.path.a_file_path_cannot_contain_nul")};
            return false;
        }
        std::wstring decoded;
        if (!decode_utf8(text, decoded, failure)) {
            return false;
        }
        output = std::filesystem::path(std::move(decoded));
        return true;
    }
    bool encode_path(const std::filesystem::path &path, std::string &output, diagnostics::Failure &failure) {
        return encode_utf16(path.native(), output, failure);
    }
    bool valid_utf8(std::string_view text) {
        // 不依赖 Windows 字符串 API 的 int 长度限制，整文件文本可按容器上限校验。
        for (std::size_t at = 0; at < text.size();) {
            const auto lead = static_cast<unsigned char>(text[at++]);
            if (lead < 0x80) {
                continue;
            }
            unsigned remaining = 0;
            std::uint32_t codepoint = 0;
            std::uint32_t minimum = 0;
            if (lead >= 0xc2 && lead <= 0xdf) {
                remaining = 1;
                codepoint = lead & 0x1f;
                minimum = 0x80;
            } else if (lead >= 0xe0 && lead <= 0xef) {
                remaining = 2;
                codepoint = lead & 0x0f;
                minimum = 0x800;
            } else if (lead >= 0xf0 && lead <= 0xf4) {
                remaining = 3;
                codepoint = lead & 0x07;
                minimum = 0x10000;
            } else {
                return false;
            }
            if (remaining > text.size() - at) {
                return false;
            }
            while (remaining) {
                const auto byte = static_cast<unsigned char>(text[at++]);
                if ((byte & 0xc0) != 0x80) {
                    return false;
                }
                codepoint = (codepoint << 6) | (byte & 0x3f);
                --remaining;
            }
            if (codepoint < minimum || codepoint > 0x10ffff || (codepoint >= 0xd800 && codepoint <= 0xdfff)) {
                return false;
            }
        }
        return true;
    }
    std::filesystem::path path_key(const std::filesystem::path &path) {
        auto text = path.lexically_normal().native();
        std::ranges::transform(text, text.begin(), [](wchar_t c) {
            return std::towlower(c);
        });
        if (text.starts_with(L"\\\\?\\unc\\")) {
            text = L"\\\\" + text.substr(8);
        } else if (text.starts_with(L"\\\\?\\")) {
            text.erase(0, 4);
        }
        return std::filesystem::path(text).lexically_normal();
    }
    bool filename_equals(const std::filesystem::path &path, std::wstring_view expected) {
        const auto name = path.filename().native();
        const auto maximum = static_cast<std::size_t>((std::numeric_limits<int>::max)());
        if (name.size() > maximum || expected.size() > maximum) {
            return false;
        }
        return CompareStringOrdinal(name.data(),
                   static_cast<int>(name.size()),
                   expected.data(),
                   static_cast<int>(expected.size()),
                   TRUE) == CSTR_EQUAL;
    }
} // namespace qcodex::io
