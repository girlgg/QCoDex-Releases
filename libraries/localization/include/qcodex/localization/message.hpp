#pragma once
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace qcodex::localization {
    struct Message;
    struct TextSequence;
    /** @brief 拥有 UTF-8 原文或不可变消息引用；构造和复制不访问语言、Qt 或全局状态。 */
    class Text {
    public:
        using Value = std::variant<std::string, std::shared_ptr<const Message>, std::shared_ptr<const TextSequence>>;
        Text() = default;
        Text(const char *text) : content(std::string(text ? text : "")) {}
        Text(std::string text) : content(std::move(text)) {}
        Text(std::string_view text) : content(std::string(text)) {}
        Text(Message message);
        Text(TextSequence sequence);
        const Value &value() const {
            return content;
        }
        bool empty() const {
            const auto *raw = std::get_if<std::string>(&content);
            return raw && raw->empty();
        }
        void clear() {
            content = std::string{};
        }
        /** @brief 递归估算拥有的消息载荷字节，供有界缓存记账，不执行呈现。 */
        std::size_t storage_bytes() const;
        friend bool operator==(const Text &, const Text &);

    private:
        Value content;
    };
    /** @brief 消息实参保留整数精度和符号；嵌套文本继续保持结构化身份。 */
    struct Argument {
        using Value = std::variant<Text, std::int64_t, std::uint64_t, double, bool>;
        Value value;
        Argument() : value(Text{}) {}
        Argument(Text text) : value(std::move(text)) {}
        Argument(std::string text) : value(Text(std::move(text))) {}
        Argument(std::string_view text) : value(Text(text)) {}
        Argument(const char *text) : value(Text(text)) {}
        Argument(bool number) : value(number) {}
        template<class T>
            requires(std::is_integral_v<T> && std::is_signed_v<T> && !std::is_same_v<T, bool>)
        Argument(T number) : value(static_cast<std::int64_t>(number)) {}
        template<class T>
            requires(std::is_integral_v<T> && std::is_unsigned_v<T> && !std::is_same_v<T, bool>)
        Argument(T number) : value(static_cast<std::uint64_t>(number)) {}
        template<class T>
            requires std::is_floating_point_v<T>
        Argument(T number) : value(static_cast<double>(number)) {}
        friend bool operator==(const Argument &, const Argument &) = default;
    };
    /** @brief 稳定 ID、拥有的有类型实参及 Qt numerus 数量；-1 表示无复数选择。 */
    struct Message {
        std::string id;
        std::vector<Argument> arguments;
        int plural_count = -1;
        friend bool operator==(const Message &, const Message &) = default;
    };
    /** @brief 拥有已存在的文本段组合（如错误码与诊断列表）；不扫描字符串内容。 */
    struct TextSequence {
        std::vector<Text> parts;
        friend bool operator==(const TextSequence &, const TextSequence &) = default;
    };
    inline Text::Text(TextSequence sequence) : content(std::make_shared<const TextSequence>(std::move(sequence))) {}
    inline Text operator+(Text left, Text right) {
        return TextSequence{{std::move(left), std::move(right)}};
    }
    inline Text &operator+=(Text &left, Text right) {
        left = std::move(left) + std::move(right);
        return left;
    }
    inline Text::Text(Message message) : content(std::make_shared<const Message>(std::move(message))) {}
    inline bool operator==(const Text &a, const Text &b) {
        if (a.content.index() != b.content.index()) {
            return false;
        }
        if (const auto *raw = std::get_if<std::string>(&a.content)) {
            return *raw == std::get<std::string>(b.content);
        }
        if (a.content.index() == 1) {
            return *std::get<1>(a.content) == *std::get<1>(b.content);
        }
        return *std::get<2>(a.content) == *std::get<2>(b.content);
    }
    inline std::size_t Text::storage_bytes() const {
        if (const auto *raw = std::get_if<std::string>(&content)) {
            return raw->capacity();
        }
        std::size_t bytes = 0;
        if (const auto *message = std::get_if<std::shared_ptr<const Message>>(&content)) {
            bytes = sizeof(Message) + (*message)->id.capacity() + (*message)->arguments.capacity() * sizeof(Argument);
            for (const auto &argument : (*message)->arguments) {
                if (const auto *text = std::get_if<Text>(&argument.value)) {
                    bytes += text->storage_bytes();
                }
            }
        } else {
            const auto &sequence = *std::get<2>(content);
            bytes = sizeof(TextSequence) + sequence.parts.capacity() * sizeof(Text);
            for (const auto &part : sequence.parts) {
                bytes += part.storage_bytes();
            }
        }
        return bytes;
    }
    /** @brief 只创建延迟消息数据，不执行翻译或格式化。 */
    inline Text message(std::string_view id, std::initializer_list<Argument> arguments = {}, int plural_count = -1) {
        return Message{std::string(id), arguments, plural_count};
    }
    /** @brief 在最终呈现边界显式查询语言；默认英文供 CLI 和日志使用。 */
    std::string render(const Text &text, std::string_view language = "en");
    /** @brief 在声明的文本列表呈现边界转换，各元素保持原有顺序。 */
    template<class T>
        requires std::is_constructible_v<Text, const T &>
    inline std::vector<std::string> render_all(const std::vector<T> &texts, std::string_view language = "en") {
        std::vector<std::string> result;
        for (const auto &text : texts) {
            result.push_back(render(text, language));
        }
        return result;
    }
    /** @brief 在可选消息字段的最终呈现边界保留缺失与空文本的区别。 */
    inline std::optional<std::string> render_optional(
        const std::optional<Text> &text, std::string_view language = "en") {
        return text ? std::optional{render(*text, language)} : std::nullopt;
    }
    std::string translate(std::string_view id, std::string_view language, int plural_count = -1);
}
