pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Window
import org.kde.plasma.plasmoid
import org.kde.plasma.core as Core
import org.kde.plasma.components as PC
import org.kde.kirigami as Kirigami
import org.example.strata 1.0

PlasmoidItem {
    id: root
    readonly property bool vertical: Plasmoid.formFactor === Core.Types.Vertical
    readonly property var choices: [
        {id:"floating",name:qsTr("Floating")},{id:"dwindle",name:qsTr("Dwindle")},
        {id:"scrolling",name:qsTr("Scrolling")},{id:"master",name:qsTr("Master")},
        {id:"grid",name:qsTr("Grid")},{id:"monocle",name:qsTr("Monocle")}
    ]
    StrataClient {
        id: backend
        screen: root.Screen.name
    }
    toolTipMainText: backend.state.paused ? qsTr("Strata paused") :
        qsTr("Strata · %1").arg(backend.state.mode || qsTr("Offline"))
    toolTipSubText: backend.state.output || qsTr("Start the Strata KWin plugin")
    preferredRepresentation: compactRepresentation
    compactRepresentation: GridLayout {
        id: strip
        readonly property int unit: Math.max(24, Math.min(40, root.vertical ? width : height))
        columns: root.vertical ? 1 : 4
        rowSpacing: 0
        columnSpacing: 0
        Layout.minimumWidth: root.vertical ? 20 : 4 * unit
        Layout.minimumHeight: root.vertical ? 4 * unit : 20
        Repeater {
            model: root.choices.slice(0,3)
            delegate: PC.ToolButton {
                required property var modelData
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: strip.unit
                Layout.preferredHeight: strip.unit
                enabled: !!backend.state.mode && !backend.state.paused
                Accessible.name: modelData.name
                PC.ToolTip.text: modelData.name
                PC.ToolTip.visible: hovered
                onClicked: backend.run(modelData.id)
                contentItem: Item {
                    Glyph {
                        anchors.centerIn: parent
                        mode: modelData.id
                        width: Math.max(14,strip.unit * 0.62)
                        height: width * 0.72
                        selected: backend.state.mode === mode
                    }
                }
            }
        }
        PC.ToolButton {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredWidth: strip.unit
            Layout.preferredHeight: strip.unit
            icon.name: backend.state.paused ? "media-playback-pause" : "overflow-menu"
            Accessible.name: qsTr("All layouts")
            onClicked: root.expanded = !root.expanded
        }
        WheelHandler {
            onWheel: event => {
                if (event.angleDelta.y !== 0 && backend.state.mode && !backend.state.paused) {
                    backend.run(event.angleDelta.y < 0 ? "next" : "previous")
                    event.accepted = true
                }
            }
        }
        TapHandler {
            acceptedButtons: Qt.MiddleButton
            onTapped: backend.run(backend.state.mode === "floating" ? "undo" : "floating")
        }
    }
    fullRepresentation: Chooser {
        Layout.minimumWidth: Kirigami.Units.gridUnit * 19
        Layout.minimumHeight: Kirigami.Units.gridUnit * 15
        Layout.preferredWidth: Kirigami.Units.gridUnit * 21
        Layout.preferredHeight: Kirigami.Units.gridUnit * 16
        client: backend
        choices: root.choices
    }
}
