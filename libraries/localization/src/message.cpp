#include <qcodex/localization/message.hpp>
#include <QLocale>
#include <QString>
#include <array>
#include <limits>
#include <stdexcept>

namespace qcodex::localization {
    namespace {
        template<std::size_t... I>
        QString format(const QString &pattern, const std::vector<QString> &arguments, std::index_sequence<I...>) {
            return pattern.arg(arguments[I]...);
        }
        template<std::size_t N = 1> QString format(const QString &pattern, const std::vector<QString> &arguments) {
            if (arguments.size() == N) {
                return format(pattern, arguments, std::make_index_sequence<N>{});
            }
            if constexpr (N < 16) {
                return format<N + 1>(pattern, arguments);
            }
            throw std::logic_error("Message exceeds 16 Qt format arguments");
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
        auto pattern = QString::fromStdString(translate(message.id, language, message.plural_count));
        if (message.arguments.empty()) {
            return pattern.toUtf8().toStdString();
        }
        QLocale locale(QString::fromUtf8(language.data(), static_cast<qsizetype>(language.size())));
        locale.setNumberOptions(QLocale::OmitGroupSeparator);
        std::vector<QString> arguments;
        for (const auto &argument : message.arguments) {
            arguments.push_back(std::visit([&](const auto &value) -> QString {
                using T = std::decay_t<decltype(value)>;
                if constexpr (std::is_same_v<T, Text>) {
                    return QString::fromStdString(render(value, language));
                } else if constexpr (std::is_same_v<T, bool>) {
                    return value ? QStringLiteral("true") : QStringLiteral("false");
                } else if constexpr (std::is_same_v<T, double>) {
                    return locale.toString(value, 'g', std::numeric_limits<double>::max_digits10);
                } else if constexpr (std::is_same_v<T, std::int64_t>) {
                    return locale.toString(static_cast<qlonglong>(value));
                } else {
                    return locale.toString(static_cast<qulonglong>(value));
                }
            }, argument.value));
        }
        return format(pattern, arguments).toUtf8().toStdString();
    }
}
