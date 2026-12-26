pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import org.kde.plasma.components as PC

GridLayout {
    id: strip
    required property var backend
    required property var choices
    required property bool vertical
    signal openMenu
    readonly property int unit: Math.max(24, Math.min(40, strip.vertical ? width : height))
    columns: strip.vertical ? 1 : 4
    rowSpacing: 0
    columnSpacing: 0
    Layout.minimumWidth: strip.vertical ? 20 : 4 * unit
    Layout.minimumHeight: strip.vertical ? 4 * unit : 20
    Repeater {
        model: strip.choices.slice(0, 3)
        delegate: PC.ToolButton {
            required property var modelData
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredWidth: strip.unit
            Layout.preferredHeight: strip.unit
            enabled: !!strip.backend.state.mode && !strip.backend.state.paused
            Accessible.name: modelData.name
            PC.ToolTip.text: modelData.name
            PC.ToolTip.visible: hovered
            onClicked: strip.backend.run(modelData.id)
            contentItem: Item {
                Glyph {
                    anchors.centerIn: parent
                    mode: modelData.id
                    width: Math.max(14, strip.unit * 0.62)
                    height: width * 0.72
                    selected: strip.backend.state.mode === mode
                }
            }
        }
    }
    PC.ToolButton {
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.preferredWidth: strip.unit
        Layout.preferredHeight: strip.unit
        text: strip.backend.state.paused ? "Ⅱ" : "•••"
        font.bold: true
        font.pixelSize: 11
        Accessible.name: qsTr("All layouts")
        onClicked: strip.openMenu()
    }
    WheelHandler {
        onWheel: event => {
            if (event.angleDelta.y !== 0 && strip.backend.state.mode && !strip.backend.state.paused) {
                strip.backend.run(event.angleDelta.y < 0 ? "next" : "previous");
                event.accepted = true;
            }
        }
    }
    TapHandler {
        acceptedButtons: Qt.MiddleButton
        onTapped: {
            if (strip.backend.state.mode && !strip.backend.state.paused)
                strip.backend.run("toggle-floating");
        }
    }
}
