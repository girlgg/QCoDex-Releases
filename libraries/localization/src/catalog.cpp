#include <qcodex/localization/catalog.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/diagnostics/crash.hpp>
#include <qcodex/diagnostics/log.hpp>
#include <QLocale>
#include <QTranslator>
#include <algorithm>
#include <map>

namespace qcodex::localization {
    namespace {
        const Catalog *active_catalog = nullptr;
        QString utf8(std::string_view value) {
            return QString::fromUtf8(value.data(), static_cast<qsizetype>(value.size()));
        }
    }
    struct Catalog::Storage {
        std::vector<Language> languages;
        std::map<std::string, std::unique_ptr<QTranslator>, std::less<>> translators;
    };
    Catalog::Catalog(std::vector<Language> languages) : storage(std::make_unique<Storage>()) {
        storage->languages = std::move(languages);
        for (const auto &language : storage->languages) {
            auto translator = std::make_unique<QTranslator>();
            if (!translator->load(utf8(language.path))) {
                diagnostics::fatal("Cannot load application QM catalog: " + language.path);
            }
            storage->translators.emplace(language.id, std::move(translator));
        }
        if (!storage->translators.contains("en")) {
            diagnostics::fatal("Application has no English QM catalog");
        }
    }
    Catalog::~Catalog() = default;
    const std::vector<Language> &Catalog::languages() const {
        return storage->languages;
    }
    std::string Catalog::lookup(std::string_view id, std::string_view language, int count) const {
        const std::string key(id);
        auto found = storage->translators.find(language);
        QString text;
        if (found != storage->translators.end()) {
            text = found->second->translate(nullptr, key.c_str(), nullptr, count);
        }
        if (text.isNull()) {
            text = storage->translators.at("en")->translate(nullptr, key.c_str(), nullptr, count);
        }
        if (text.isNull()) {
            // A missing ID is a packaging / declaration diagnostic, independent of translation initialization.
            QCODEX_LOG_WARNING("Localization",
                (diagnostics::Failure{"missing_translation", key}),
                "language={} plural_count={}",
                language,
                count);
            return key;
        }
        // Direct QTranslator queries select a plural form but do not substitute %n.
        if (count >= 0) {
            const QLocale locale(utf8(language));
            text.replace(QStringLiteral("%Ln"), locale.toString(count));
            text.replace(QStringLiteral("%n"), QString::number(count));
        }
        return text.toUtf8().toStdString();
    }
    void bind_catalog(const Catalog *catalog) {
        active_catalog = catalog;
    }
    const std::vector<Language> &languages() {
        static const std::vector<Language> empty;
        return active_catalog ? active_catalog->languages() : empty;
    }
    bool has_language(std::string_view id) {
        return std::ranges::any_of(languages(), [&](const auto &language) {
            return language.id == id;
        });
    }
    std::string match_languages(const std::vector<std::string> &candidates) {
        for (const auto &candidate : candidates) {
            const QLocale locale(utf8(candidate));
            if (locale.language() == QLocale::Chinese && has_language("zh-Hans")) {
                return "zh-Hans";
            }
            for (const auto &language : languages()) {
                if (QLocale(utf8(language.id)).language() == locale.language()) {
                    return language.id;
                }
            }
        }
        return "en";
    }
    std::string translate(std::string_view id, std::string_view language, int plural_count) {
        return active_catalog ? active_catalog->lookup(id, language, plural_count) : std::string(id);
    }
}
