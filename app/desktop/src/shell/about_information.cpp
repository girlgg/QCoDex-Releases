#include "about_information.hpp"
#include "localization/message.hpp"
#include <QClipboard>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QUrl>

namespace qcodex::desktop {
    AboutInformation::AboutInformation(QObject *parent)
        : QObject(parent), directory(QDir(QCoreApplication::applicationDirPath()).filePath("licenses")) {
        const struct {
            const char *name;
            const char *license;
            const char *path;
        } declarations[] = {{"Qt", "LGPL-3.0 / component licenses", "qt"},
            {"Autodesk FBX SDK", "Autodesk FBX SDK license", "fbxsdk"},
            {"DirectX Shader Compiler", "Microsoft / MIT / LLVM licenses", "dxc"},
            {"SPIRV-Tools", "Apache-2.0", "shader-compiler/spirv-tools"},
            {"SPIRV-Headers", "MIT", "shader-compiler/spirv-headers"},
            {"SPIRV-Reflect", "Apache-2.0", "shader-compiler/spirv-reflect"},
            {"Vulkan-Headers", "Apache-2.0 OR MIT", "vulkan"},
            {"Opus / FLAC", "BSD-style / component licenses", "audio"},
            {"bcdec", "MIT OR Unlicense", "bcdec"},
            {"image — Radiance HDR", "MIT", "radiance"},
            {"Glaze", "MIT", "glaze"},
            {"SQLite", "Public domain", "sqlite"},
            {"xxHash", "BSD-2-Clause", "xxhash"},
            {"ui.AboutDialog.additional_notices", "MIT", "notices"},
            {"Studio Small 09 — Sergej Majboroda / Poly Haven", "CC0-1.0", "environment"}};
        for (const auto &declaration : declarations) {
            Component component{QString::fromUtf8(declaration.name), QString::fromUtf8(declaration.license), {}};
            if (std::string_view(declaration.name).starts_with("ui.")) {
                component.name = ui_message(declaration.name);
            }
            QDirIterator files(QDir(directory).filePath(declaration.path), QDir::Files, QDirIterator::Subdirectories);
            while (files.hasNext()) {
                const auto path = files.next();
                const auto name = QFileInfo(path).fileName().toLower();
                if (name.startsWith("license") || name.startsWith("licence") || name.startsWith("copying") ||
                    name.startsWith("notice") || path.contains("/LICENSES/", Qt::CaseInsensitive) ||
                    QString::fromUtf8(declaration.path) == "notices") {
                    component.files.push_back(QDir(directory).relativeFilePath(path));
                }
            }
            component.files.sort(Qt::CaseInsensitive);
            // The SDK requires this statement in the application's About area.
            const auto statement = component.files.indexOf("fbxsdk/NOTICE.txt");
            if (statement > 0) {
                component.files.move(statement, 0);
            }
            component_rows.push_back(std::move(component));
        }
    }
    QVariantList AboutInformation::components() const {
        QVariantList result;
        for (const auto &component : component_rows) {
            result.push_back(
                QVariantMap{{"name", component.name}, {"license", component.license}, {"files", component.files}});
        }
        return result;
    }
    QString AboutInformation::filePath(int component, int file) const {
        if (component < 0 || static_cast<std::size_t>(component) >= component_rows.size()) {
            return {};
        }
        const auto &files = component_rows[component].files;
        if (file < 0 || file >= files.size()) {
            return {};
        }
        return QDir(directory).filePath(files[file]);
    }
    bool AboutInformation::isDocument(int component, int file) const {
        return filePath(component, file).endsWith(".rtf", Qt::CaseInsensitive);
    }
    QVariant AboutInformation::notice(int component, int file) const {
        const auto path = filePath(component, file);
        if (path.isEmpty()) {
            return ui_message("ui.AboutDialog.notice_unavailable");
        }
        if (isDocument(component, file)) {
            return ui_message("ui.AboutDialog.original_document");
        }
        QFile input(path);
        if (!input.open(QIODevice::ReadOnly)) {
            return ui_message("ui.AboutDialog.notice_unavailable");
        }
        return QString::fromUtf8(input.readAll());
    }
    void AboutInformation::openFile(int component, int file) const {
        const auto path = filePath(component, file);
        if (!path.isEmpty()) {
            QDesktopServices::openUrl(QUrl::fromLocalFile(path));
        }
    }
    void AboutInformation::openDirectory() const {
        QDesktopServices::openUrl(QUrl::fromLocalFile(directory));
    }
    void AboutInformation::copyVersion() const {
        QGuiApplication::clipboard()->setText("QCoDex " + QCoreApplication::applicationVersion());
    }
}
