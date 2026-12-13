#include <qcodex/localization/message.hpp>
#include <array>
#include <charconv>
#include <limits>
#include <stdexcept>

namespace qcodex::localization {
    namespace {
        /** @brief 读取 TS 的位置占位符；%L 前缀和普通编号共享同一参数槽。 */
        int placeholder(std::string_view input, std::size_t &length) {
            if (input.empty() || input.front() != '%') {
                return 0;
            }
            std::size_t index = input.starts_with("%L") ? 2 : 1;
            if (index >= input.size() || input[index] < '1' || input[index] > '9') {
                return 0;
            }
            int value = input[index++] - '0';
            if (index < input.size() && input[index] >= '0' && input[index] <= '9') {
                value = value * 10 + input[index++] - '0';
            }
            length = index;
            return value;
        }

        std::string format(std::string_view pattern, const std::vector<std::string> &arguments) {
            std::array<int, 100> positions;
            positions.fill(-1);
            for (std::size_t i = 0; i < pattern.size();) {
                std::size_t length = 1;
                if (const auto key = placeholder(pattern.substr(i), length)) {
                    positions[key] = 0;
                }
                i += length;
            }
            int next = 0;
            for (auto &position : positions) {
                if (position == 0) {
                    position = next++;
                }
            }

            std::string output;
            while (!pattern.empty()) {
                std::size_t length = 1;
                const auto key = placeholder(pattern, length);
                const auto position = positions[key];
                if (position >= 0 && static_cast<std::size_t>(position) < arguments.size()) {
                    output += arguments[position];
                } else {
                    output.append(pattern.substr(0, length));
                }
                pattern.remove_prefix(length);
            }
            return output;
        }
    }

    std::string render(const Text &text, std::string_view language) {
        if (const auto *raw = std::get_if<std::string>(&text.value())) {
            return *raw;
        }
        if (const auto *sequence = std::get_if<std::shared_ptr<const TextSequence>>(&text.value())) {
            std::string result;
            for (const auto &part : (*sequence)->parts) {
                result += render(part, language);
            }
            return result;
        }
        const auto &message = *std::get<1>(text.value());
        const auto pattern = translate(message.id, language, message.plural_count);
        if (message.arguments.empty()) {
            return pattern;
        }
        if (message.arguments.size() > 16) {
            throw std::logic_error("Message exceeds 16 format arguments");
        }
        std::vector<std::string> arguments;
        arguments.reserve(message.arguments.size());
        for (const auto &argument : message.arguments) {
            arguments.push_back(std::visit([&](const auto &value) -> std::string {
                using T = std::decay_t<decltype(value)>;
                if constexpr (std::is_same_v<T, Text>) {
                    return render(value, language);
                } else if constexpr (std::is_same_v<T, bool>) {
                    return value ? "true" : "false";
                } else if constexpr (std::is_same_v<T, double>) {
                    std::array<char, 64> buffer;
                    const auto result = std::to_chars(buffer.data(),
                        buffer.data() + buffer.size(),
                        value,
                        std::chars_format::general,
                        std::numeric_limits<double>::max_digits10);
                    return std::string(buffer.data(), result.ptr);
                } else {
                    return std::to_string(value);
                }
            }, argument.value));
        }
        return format(pattern, arguments);
    }
}
