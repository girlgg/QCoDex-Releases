#include "format_pages.hpp"
#include <map>
#include <string>
namespace qcodex::desktop {
    QUrl export_page(std::string_view id) {
        static const std::map<std::string, QUrl, std::less<>> pages = {
            {"", QUrl("qrc:/qt/qml/QCoDex/Workbench/qml/ExportFieldsPane.qml")},
            {"builtin.animation-settings", QUrl("qrc:/qt/qml/QCoDex/Workbench/qml/AnimationExportPage.qml")}};
        const auto found = pages.find(id);
        return found == pages.end() ? QUrl{} : found->second;
    }
}
