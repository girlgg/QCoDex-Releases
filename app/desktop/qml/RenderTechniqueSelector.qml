import QtQuick
import QtQuick.Controls

UiComboBox {
    required property var viewport
    objectName: viewport && viewport.objectName.length ? viewport.objectName + ".technique" : "renderTechniqueSelector"
    readonly property var availability: viewport ? viewport.techniqueOptions : []
    readonly property var techniqueIds: [0, 2, 3]
    implicitWidth: contentWidth
    optionEnabled: function(index) {
        return index < availability.length && availability[index].available
    }
    model: [qsTrId("ui.render.forward"), qsTrId("ui.render.deferred"), qsTrId("ui.render.path_tracing")]
    currentIndex: {
        const choices = model
        return viewport ? techniqueIds.indexOf(viewport.renderTechnique) : 0
    }
    Accessible.name: L10n.text(qsTrId("ui.render.technique"))
    onActivated: if (viewport) viewport.renderTechnique = techniqueIds[currentIndex]
}
