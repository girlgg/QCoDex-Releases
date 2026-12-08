import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtCore

FolderDialog {
    id: root
    objectName: "filePicker:" + title
    currentFolder: LocalFiles.url(StandardPaths.writableLocation(StandardPaths.HomeLocation), "")
    options: parentWindow && parentWindow.qcodexOffscreen ? FolderDialog.DontUseNativeDialog : 0
    popupType: Popup.Item
}
