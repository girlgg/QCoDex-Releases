#pragma once
#include <qcodex/localization/message.hpp>
#include <QString>
#include <QVariant>

namespace qcodex::desktop {
    /** @brief 桌面持有的原文 / 消息值；经 QVariant 原样传给 L10n，不做字符串传输。 */
    class UiText {
    public:
        UiText() = default;
        UiText(localization::Text text) : content(std::move(text)) {}
        UiText(std::string text) : content(std::move(text)) {}
        UiText(std::string_view text) : content(text) {}
        UiText(const QString &text) : content(text.toUtf8().toStdString()) {}
        UiText(const char *text) : content(text) {}
        const localization::Text &value() const {
            return content;
        }
        bool isEmpty() const {
            return content.empty();
        }
        void clear() {
            content.clear();
        }
        operator QVariant() const {
            return QVariant::fromValue(content);
        }
        friend bool operator==(const UiText &, const UiText &) = default;
        friend UiText operator+(const UiText &a, const UiText &b) {
            return a.content + b.content;
        }
        UiText &operator+=(const UiText &other) {
            content += other.content;
            return *this;
        }

    private:
        localization::Text content;
    };
    /** @brief 桌面诊断列表；列表与连接后的文本均保留消息身份。 */
    class UiTextList : public QList<UiText> {
    public:
        using QList<UiText>::QList;
        operator QVariant() const {
            return QVariant(static_cast<QVariantList>(*this));
        }
        operator QVariantList() const {
            QVariantList result;
            for (const auto &text : *this) {
                result.push_back(QVariant(text));
            }
            return result;
        }
        UiText join(const QString &separator) const {
            UiText result;
            for (const auto &text : *this) {
                if (!result.isEmpty()) {
                    result += UiText(separator);
                }
                result += text;
            }
            return result;
        }
    };
    /** @brief 将领域文本装入 Qt 值；不翻译，不改变来源原文。 */
    inline UiText ui_text(localization::Text value) {
        return UiText(std::move(value));
    }
    struct MessageArgument {
        localization::Argument value;
        MessageArgument(const UiText &text) : value(text.value()) {}
        MessageArgument(localization::Text text) : value(std::move(text)) {}
        MessageArgument(const QString &text) : value(text.toUtf8().toStdString()) {}
        MessageArgument(const std::string &text) : value(text) {}
        MessageArgument(std::string_view text) : value(text) {}
        MessageArgument(const char *text) : value(text) {}
        template<class T>
            requires std::is_arithmetic_v<T>
        MessageArgument(T number) : value(number) {}
    };
    inline UiText ui_message(
        std::string_view id, std::initializer_list<MessageArgument> arguments = {}, int count = -1) {
        localization::Message message{std::string(id), {}, count};
        for (const auto &argument : arguments) {
            message.arguments.push_back(argument.value);
        }
        return localization::Text(std::move(message));
    }
}
Q_DECLARE_METATYPE(qcodex::localization::Text)
