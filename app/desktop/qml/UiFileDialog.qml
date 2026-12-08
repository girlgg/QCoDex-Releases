import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtCore

FileDialog {
    id: root
    objectName: "filePicker:" + title
    currentFolder: LocalFiles.url(StandardPaths.writableLocation(StandardPaths.HomeLocation), "")
    nameFilters: [qsTrId("ui.UiFileDialog.all_files")]
    options: parentWindow && parentWindow.qcodexOffscreen ? FileDialog.DontUseNativeDialog : 0
    popupType: Popup.Item
}
