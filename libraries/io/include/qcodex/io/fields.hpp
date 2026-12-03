#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace qcodex::io {
    /**
     * @brief 按既定字段编码写入自有字节存储，不解释业务 schema。
     * @note 为请求键和不透明边界 token 编码有序、显式类型字段；schema 由调用方拥有，不作为对象 / 文档序列化格式。
     */
    class FieldWriter {
    public:
        std::vector<std::uint8_t> bytes;
        void number(std::uint64_t value) {
            for (unsigned n = 0; n < 8; ++n) {
                bytes.push_back(static_cast<std::uint8_t>(value >> (n * 8)));
            }
        }
        void flag(bool value) {
            bytes.push_back(value ? 1 : 0);
        }
        void text(std::string_view value) {
            number(value.size());
            bytes.insert(bytes.end(), value.begin(), value.end());
        }
        void optional(const std::optional<std::string> &value) {
            flag(value.has_value());
            if (value) {
                text(*value);
            }
        }
        std::string token() const {
            constexpr std::string_view digits = "0123456789abcdef";
            std::string result = "qcf1:";
            result.reserve(5 + bytes.size() * 2);
            for (const auto value : bytes) {
                result += digits[value >> 4];
                result += digits[value & 15];
            }
            return result;
        }
    };
    inline bool decode_field_token(std::string_view value,
        std::vector<std::uint8_t> &output,
        diagnostics::Failure &failure,
        std::size_t maximum = 16384) {
        if (!value.starts_with("qcf1:") || value.size() > maximum || (value.size() - 5) % 2) {
            failure = {"invalid_fields", "Invalid field token"};
            return false;
        }
        value.remove_prefix(5);
        const auto digit = [](char c) {
            if (c >= '0' && c <= '9') {
                return c - '0';
            }
            if (c >= 'a' && c <= 'f') {
                return c - 'a' + 10;
            }
            if (c >= 'A' && c <= 'F') {
                return c - 'A' + 10;
            }
            return -1;
        };
        std::vector<std::uint8_t> result;
        result.reserve(value.size() / 2);
        for (std::size_t n = 0; n < value.size(); n += 2) {
            const auto high = digit(value[n]), low = digit(value[n + 1]);
            if (high < 0 || low < 0) {
                failure = {"invalid_fields", "Invalid field token digit"};
                return false;
            }
            result.push_back(static_cast<std::uint8_t>((high << 4) | low));
        }
        output = std::move(result);
        return true;
    }
    /**
     * @brief 借用有界字节范围逐字段读取；输入存储须覆盖读取器寿命。
     */
    class FieldReader {
    public:
        explicit FieldReader(std::span<const std::uint8_t> bytes) : bytes(bytes) {}
        bool number(std::uint64_t &output, diagnostics::Failure &failure) {
            std::span<const std::uint8_t> data;
            if (!take(8, data, failure)) {
                return false;
            }
            std::uint64_t value = 0;
            for (unsigned n = 0; n < 8; ++n) {
                value |= std::uint64_t(data[n]) << (n * 8);
            }
            output = value;
            return true;
        }
        bool flag(bool &output, diagnostics::Failure &failure) {
            std::span<const std::uint8_t> data;
            if (!take(1, data, failure)) {
                return false;
            }
            if (data[0] > 1) {
                failure = {"invalid_fields", "Invalid field flag"};
                return false;
            }
            output = data[0] != 0;
            return true;
        }
        bool blob(std::vector<std::uint8_t> &output, diagnostics::Failure &failure) {
            std::uint64_t size;
            if (!number(size, failure)) {
                return false;
            }
            std::span<const std::uint8_t> data;
            if (!take(size, data, failure)) {
                return false;
            }
            output.assign(data.begin(), data.end());
            return true;
        }
        bool text(std::string &output, diagnostics::Failure &failure) {
            std::uint64_t size;
            if (!number(size, failure)) {
                return false;
            }
            std::span<const std::uint8_t> data;
            if (!take(size, data, failure)) {
                return false;
            }
            output.assign(reinterpret_cast<const char *>(data.data()), data.size());
            return true;
        }
        bool optional(std::optional<std::string> &output, diagnostics::Failure &failure) {
            bool present;
            if (!flag(present, failure)) {
                return false;
            }
            if (!present) {
                output.reset();
                return true;
            }
            std::string value;
            if (!text(value, failure)) {
                return false;
            }
            output = std::move(value);
            return true;
        }
        bool finish(diagnostics::Failure &failure) const {
            if (!this->bytes.empty()) {
                failure = {"invalid_fields", "Unexpected trailing fields"};
                return false;
            }
            return true;
        }

    private:
        bool take(std::uint64_t size, std::span<const std::uint8_t> &output, diagnostics::Failure &failure) {
            if (size > this->bytes.size()) {
                failure = {"invalid_fields", "Truncated field record"};
                return false;
            }
            output = this->bytes.first(static_cast<std::size_t>(size));
            this->bytes = this->bytes.subspan(output.size());
            return true;
        }
        std::span<const std::uint8_t> bytes;
    };
} // namespace qcodex::io
