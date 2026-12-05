#include "localization/message.hpp"
#include <qcodex/localization/message.hpp>
#include <qcodex/io/path.hpp>
#include "preferences.hpp"
#include <algorithm>
#include <limits>

namespace qcodex::desktop {
    namespace {
        QVariantMap decode(const settings::DesktopOptions &o) {
            return {{"width", o.width},
                {"height", o.height},
                {"showProviders", o.show_providers},
                {"showDetails", o.show_details},
                {"dark", o.dark}};
        }

    }
    Preferences::Preferences(settings::Repository &repository, QObject *parent)
        : QObject(parent), repository(repository), current(repository.initial().desktop),
          initial_settings(decode(current)) {}
    bool Preferences::save(const QVariantMap &value) {

        current.width = std::max(920, value.value("width").toInt());
        current.height = std::max(600, value.value("height").toInt());
        current.show_providers = value.value("showProviders").toBool();
        current.show_details = value.value("showDetails").toBool();
        current.dark = value.value("dark").toBool();
        return retry();
    }
    QUrl Preferences::browse_directory() const {
        const auto path = std::filesystem::u8path(current.last_browse_directory);
        std::error_code error;
        return !path.empty() && std::filesystem::is_directory(path, error)
            ? QUrl::fromLocalFile(QString::fromStdWString(path.native()))
            : QUrl{};
    }
    void Preferences::set_export_highest_textures(bool enabled) {
        if (current.export_highest_textures != enabled) {
            current.export_highest_textures = enabled;
            retry();
            emit exportTextureQualityChanged();
        }
    }
    std::filesystem::path Preferences::last_source_path() const {
        return std::filesystem::u8path(current.last_source_path);
    }
    void Preferences::remember_source(const std::string &id, const std::filesystem::path &root) {
        const auto utf8 = io::path_key(root).u8string();
        current.last_source_id = id;
        current.last_source_path.assign(reinterpret_cast<const char *>(utf8.data()), utf8.size());
        retry();
        emit historyChanged();
    }
    void Preferences::remember_browse(const std::filesystem::path &directory) {
        const auto utf8 = directory.u8string();
        current.last_browse_directory.assign(reinterpret_cast<const char *>(utf8.data()), utf8.size());
        retry();
        emit historyChanged();
    }
    void Preferences::forget_source(const std::string &id) {
        if (current.last_source_id == id) {
            current.last_source_id.clear();
            current.last_source_path.clear();
            retry();
            emit historyChanged();
        }
    }
    bool Preferences::retry() {
        if (diagnostics::Failure save_failure; !this->repository.save(current, save_failure)) {
            error_text = ui_text(save_failure.message);
            emit errorChanged();
            return false;
        }
        error_text.clear();
        emit errorChanged();
        return true;
    }
}
