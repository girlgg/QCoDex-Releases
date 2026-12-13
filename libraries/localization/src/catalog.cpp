#include <qcodex/localization/catalog.hpp>
#include <qcodex/diagnostics/log.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/serialization/json.hpp>
#include <algorithm>
#include <fstream>
#include <iterator>
#include <mutex>
#include <shared_mutex>

namespace qcodex::localization {
    namespace {
        constexpr std::string_view english_id = "en";
        constexpr auto manifest_name = L"language.json";
        Catalog *active_catalog = nullptr;

        struct LanguageManifest {
            std::string id;
            std::string name;
            std::vector<std::string> windows_locales;

            struct glaze {
                using T = LanguageManifest;
                static constexpr auto value = glz::object(
                    "id", &T::id, "name", &T::name, "windowsLocales", &T::windows_locales);
            };
        };

        std::string display_path(const std::filesystem::path &path) {
            const auto utf8 = path.generic_u8string();
            return {utf8.begin(), utf8.end()};
        }

        template<class T>
        bool read_json(const std::filesystem::path &path, T &output, diagnostics::Failure &failure) {
            std::ifstream file(path, std::ios::binary);
            if (!file) {
                failure = {"language_read", "Cannot open language file: " + display_path(path)};
                return false;
            }
            std::string json{std::istreambuf_iterator<char>(file), {}};
            if (file.bad() || !io::valid_utf8(json)) {
                failure = {"language_read", "Cannot read UTF-8 language file: " + display_path(path)};
                return false;
            }
            if (const auto error = glz::read<serialization::JsonReadOptions{}>(output, json)) {
                failure = {"language_json", display_path(path) + ": " + glz::format_error(error, json)};
                return false;
            }
            return true;
        }

        bool read_messages(const std::filesystem::path &directory,
            std::string_view language,
            LanguageMessages &output,
            diagnostics::Failure &failure) {
            LanguageMessages candidate{std::string(language), {}};
            std::error_code error;
            for (std::filesystem::directory_iterator file(directory, error), end; !error && file != end;
                 file.increment(error)) {
                const auto &path = file->path();
                if (path.filename() != manifest_name && path.extension() == L".json" && file->is_regular_file(error)) {
                    decltype(candidate.entries) entries;
                    if (!read_json(path, entries, failure)) {
                        return false;
                    }
                    candidate.entries.merge(entries);
                    if (!entries.empty()) {
                        failure = {"language_duplicate",
                            display_path(path) + ": duplicate message ID " + entries.begin()->first};
                        return false;
                    }
                }
            }
            if (error || (language == english_id && candidate.entries.empty())) {
                failure = {"language_read", "Cannot load language messages from: " + display_path(directory)};
                return false;
            }
            output = std::move(candidate);
            return true;
        }

        const std::string *find_text(const LanguageMessages &messages, std::string_view id, int count) {
            const auto text = messages.entries.find(id);
            if (text == messages.entries.end()) {
                return nullptr;
            }
            if (count >= 0 && count != 1) {
                const auto other = messages.entries.find(std::string(id) + ".other");
                if (other != messages.entries.end()) {
                    return &other->second;
                }
            }
            return &text->second;
        }

        bool same_locale(std::string_view a, std::string_view b) {
            const auto lower = [](char letter) {
                return letter >= 'A' && letter <= 'Z' ? static_cast<char>(letter + ('a' - 'A')) : letter;
            };
            return std::ranges::equal(a, b, {}, lower, lower);
        }

        std::string substitute_count(std::string_view pattern, int count) {
            if (count < 0) {
                return std::string(pattern);
            }
            const auto number = std::to_string(count);
            auto grouped = number;
            for (std::size_t position = number.size(); position > 3; position -= 3) {
                grouped.insert(position - 3, 1, ',');
            }
            std::string result;
            while (!pattern.empty()) {
                if (pattern.starts_with("%Ln")) {
                    result += grouped;
                    pattern.remove_prefix(3);
                } else if (pattern.starts_with("%n")) {
                    result += number;
                    pattern.remove_prefix(2);
                } else {
                    result += pattern.front();
                    pattern.remove_prefix(1);
                }
            }
            return result;
        }
    }

    struct Catalog::Storage {
        std::vector<Language> languages;
        std::map<std::string, std::filesystem::path, std::less<>> directories;
        LanguageMessages english;
        mutable std::shared_mutex selection_mutex;
        LanguageMessages selected;
    };

    Catalog::Catalog() : storage(std::make_unique<Storage>()) {}

    Catalog::~Catalog() = default;

    bool Catalog::open(const std::filesystem::path &directory, diagnostics::Failure &failure) {
        auto candidate = std::make_unique<Storage>();
        std::error_code error;
        for (std::filesystem::directory_iterator folder(directory, error), end; !error && folder != end;
             folder.increment(error)) {
            if (!folder->is_directory(error)) {
                continue;
            }
            const auto path = folder->path() / manifest_name;
            std::error_code manifest_error;
            if (!std::filesystem::is_regular_file(path, manifest_error)) {
                continue;
            }
            LanguageManifest manifest;
            diagnostics::Failure manifest_failure;
            if (!read_json(path, manifest, manifest_failure)) {
                QCODEX_LOG_WARNING("Localization", manifest_failure, "file={}", display_path(path));
                continue;
            }
            if (manifest.id.empty() || manifest.name.empty() || manifest.windows_locales.empty() ||
                !candidate->directories.emplace(manifest.id, folder->path()).second) {
                QCODEX_LOG_WARNING("Localization",
                    (diagnostics::Failure{"language_manifest", "Invalid or duplicate language metadata"}),
                    "file={} id={}",
                    display_path(path),
                    manifest.id);
                continue;
            }
            candidate->languages.push_back(
                {std::move(manifest.id), std::move(manifest.name), std::move(manifest.windows_locales)});
        }
        const auto english = candidate->directories.find(english_id);
        if (error || english == candidate->directories.end()) {
            failure = {"language_english", "Cannot find the required English language pack in: " + display_path(directory)};
            return false;
        }
        if (!read_messages(english->second, english_id, candidate->english, failure)) {
            return false;
        }
        std::ranges::sort(candidate->languages, {}, &Language::id);
        storage = std::move(candidate);
        return true;
    }

    bool Catalog::read_language(std::string_view id, LanguageMessages &messages, diagnostics::Failure &failure) const {
        if (id == english_id) {
            messages = {std::string(english_id), {}};
            return true;
        }
        const auto directory = storage->directories.find(id);
        if (directory == storage->directories.end()) {
            failure = {"language_unknown", "Unknown language pack: " + std::string(id)};
            return false;
        }
        return read_messages(directory->second, id, messages, failure);
    }

    void Catalog::select_language(LanguageMessages messages) {
        std::unique_lock lock(storage->selection_mutex);
        std::swap(storage->selected, messages);
    }

    const std::vector<Language> &Catalog::languages() const {
        return storage->languages;
    }

    std::string Catalog::lookup(std::string_view id, std::string_view language, int count) const {
        if (language != english_id) {
            std::shared_lock lock(storage->selection_mutex);
            if (storage->selected.id == language) {
                if (const auto *text = find_text(storage->selected, id, count)) {
                    return substitute_count(*text, count);
                }
            }
        }
        if (const auto *text = find_text(storage->english, id, count)) {
            return substitute_count(*text, count);
        }
        QCODEX_LOG_WARNING("Localization",
            (diagnostics::Failure{"missing_translation", std::string(id)}),
            "language={} plural_count={}",
            language,
            count);
        return std::string(id);
    }

    void bind_catalog(Catalog *catalog) {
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
            const auto found = std::ranges::find_if(languages(), [&](const auto &language) {
                return std::ranges::any_of(language.windows_locales, [&](const auto &locale) {
                    return same_locale(locale, candidate);
                });
            });
            if (found != languages().end()) {
                return found->id;
            }
        }
        return std::string(english_id);
    }

    bool read_language(std::string_view id, LanguageMessages &messages, diagnostics::Failure &failure) {
        if (!active_catalog) {
            failure = {"language_unavailable", "The language catalog has not been opened"};
            return false;
        }
        return active_catalog->read_language(id, messages, failure);
    }

    void select_language(LanguageMessages messages) {
        active_catalog->select_language(std::move(messages));
    }

    std::string translate(std::string_view id, std::string_view language, int plural_count) {
        return active_catalog ? active_catalog->lookup(id, language, plural_count) : std::string(id);
    }
}
