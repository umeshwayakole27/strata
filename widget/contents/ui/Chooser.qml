pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import org.kde.plasma.components as PC
import org.kde.kirigami as Kirigami

ColumnLayout {
    id: chooser
    required property var client
    required property var choices
    readonly property var current: client.state
    readonly property bool online: !!current.mode
    readonly property bool usable: online && !current.paused
    spacing: Kirigami.Units.smallSpacing
    RowLayout {
        PC.Label {
            text: chooser.online ? chooser.current.output : qsTr("Strata is offline")
            font.bold: true
            elide: Text.ElideRight
            Layout.fillWidth: true
        }
        PC.Label {
            visible: chooser.online
            opacity: 0.72
            text: chooser.current.paused ? qsTr("Paused") : chooser.current.mode === "floating" ?
                qsTr("Free movement") : qsTr("%1 managed").arg(chooser.current.count || 0)
        }
        PC.ToolButton {
            icon.name: "configure"
            text: qsTr("Settings")
            display: PC.AbstractButton.IconOnly
            onClicked: chooser.client.configure()
        }
    }
    GridLayout {
        columns: 3
        Layout.fillWidth: true
        Layout.fillHeight: true
        enabled: chooser.usable
        Repeater {
            model: chooser.choices
            delegate: PC.Button {
                id: tile
                required property var modelData
                readonly property bool currentMode: chooser.current.mode === modelData.id
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: 100
                Layout.preferredHeight: 78
                Accessible.name: modelData.name
                Accessible.description: currentMode ? qsTr("Current layout") : ""
                onClicked: chooser.client.run(modelData.id)
                contentItem: ColumnLayout {
                    spacing: 5
                    Glyph {
                        Layout.alignment: Qt.AlignHCenter
                        Layout.preferredWidth: 40
                        Layout.preferredHeight: 26
                        mode: tile.modelData.id
                        selected: tile.currentMode
                    }
                    PC.Label {
                        Layout.alignment: Qt.AlignHCenter
                        text: tile.modelData.name
                        font.bold: tile.currentMode
                    }
                }
            }
        }
    }
    PC.Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        visible: text.length > 0
        text: !chooser.online ? qsTr("Run stratactl load to try Strata in this session.") : chooser.client.error
    }
    RowLayout {
        visible: chooser.online
        PC.ToolButton {
            icon.name: "go-previous"
            text: qsTr("Previous")
            enabled: chooser.usable && chooser.current.mode !== "floating"
            onClicked: chooser.client.run("left")
        }
        PC.ToolButton {
            icon.name: "go-next"
            text: qsTr("Next")
            enabled: chooser.usable && chooser.current.mode !== "floating"
            onClicked: chooser.client.run("right")
        }
        Item { Layout.fillWidth: true }
        PC.Button {
            text: chooser.current.paused ? qsTr("Resume") : qsTr("Pause")
            onClicked: chooser.client.run(chooser.current.paused ? "resume" : "suspend")
        }
    }
}
