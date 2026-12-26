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
    readonly property bool tiled: usable && current.mode !== "floating"
    readonly property bool scrolling: tiled && current.mode === "scrolling"
    spacing: Kirigami.Units.smallSpacing
    RowLayout {
        PC.Label {
            text: chooser.online ? qsTr("Strata  ·  %1").arg(chooser.current.output) : qsTr("Strata is offline")
            font.bold: true
            elide: Text.ElideRight
            Layout.fillWidth: true
        }
        PC.Label {
            visible: chooser.online
            opacity: 0.72
            text: chooser.current.paused ? qsTr("Paused") : chooser.current.mode === "floating" ? qsTr("Free movement") : qsTr("%1 eligible").arg(chooser.current.count || 0)
        }
        PC.ToolButton {
            icon.name: "configure"
            Accessible.name: qsTr("Settings")
            PC.ToolTip.text: qsTr("Settings")
            PC.ToolTip.visible: hovered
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
                Layout.preferredHeight: 70
                Accessible.name: modelData.name
                Accessible.description: currentMode ? qsTr("Current layout") : ""
                onClicked: chooser.client.run(modelData.id)
                contentItem: ColumnLayout {
                    spacing: 5
                    Glyph {
                        Layout.alignment: Qt.AlignHCenter
                        Layout.preferredWidth: 44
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
        text: !chooser.online ? qsTr("Load Strata for this session only. Startup remains unchanged.") + (chooser.client.error ? "\n" + chooser.client.error : "") : chooser.client.error
    }
    RowLayout {
        visible: !chooser.online
        Layout.fillWidth: true
        PC.Button {
            text: qsTr("Load for this session")
            onClicked: chooser.client.load()
        }
        Item { Layout.fillWidth: true }
        PC.ToolButton {
            icon.name: "view-refresh"
            Accessible.name: qsTr("Refresh")
            PC.ToolTip.text: qsTr("Refresh")
            PC.ToolTip.visible: hovered
            onClicked: chooser.client.refresh()
        }
    }
    ColumnLayout {
        visible: chooser.scrolling
        Layout.fillWidth: true
        spacing: 3
        RowLayout {
            Layout.fillWidth: true
            PC.Label {
                Layout.fillWidth: true
                text: qsTr("Column %1 of %2").arg(chooser.current.column || 0).arg(chooser.current.columns || 0)
            }
            PC.Label {
                opacity: 0.7
                text: chooser.current.peek ? qsTr("Experimental peek") : qsTr("Whole columns")
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 4
            Repeater {
                model: chooser.scrolling ? (chooser.current.columnInfo || []).slice(0, 12) : []
                delegate: Rectangle {
                    required property var modelData
                    required property int index
                    Layout.fillWidth: true
                    Layout.preferredWidth: modelData.width || 1
                    Layout.minimumWidth: 4
                    height: 9
                    radius: 3
                    color: index + 1 === chooser.current.column ? Kirigami.Theme.highlightColor :
                           Qt.alpha(Kirigami.Theme.textColor, modelData.visible ? 0.45 : 0.12)
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            PC.Button {
                text: qsTr("Join")
                Layout.fillWidth: true
                enabled: (chooser.current.column || 0) > 1
                onClicked: chooser.client.run("join")
            }
            PC.Button {
                text: qsTr("Detach")
                Layout.fillWidth: true
                enabled: !!(chooser.current.columnInfo || [])[chooser.current.column - 1] &&
                         chooser.current.columnInfo[chooser.current.column - 1].count > 1
                onClicked: chooser.client.run("detach")
            }
            PC.Button {
                text: qsTr("Width preset")
                Layout.fillWidth: true
                onClicked: chooser.client.run("width-next")
            }
        }
    }
    RowLayout {
        visible: chooser.online
        Layout.fillWidth: true
        PC.ToolButton {
            icon.name: "go-previous"
            Accessible.name: qsTr("Previous window")
            PC.ToolTip.text: qsTr("Previous window")
            PC.ToolTip.visible: hovered
            enabled: chooser.tiled
            onClicked: chooser.client.run("previous-window")
        }
        PC.ToolButton {
            icon.name: "go-next"
            Accessible.name: qsTr("Next window")
            PC.ToolTip.text: qsTr("Next window")
            PC.ToolTip.visible: hovered
            enabled: chooser.tiled
            onClicked: chooser.client.run("next-window")
        }
        PC.ToolButton {
            icon.name: "edit-undo"
            Accessible.name: qsTr("Undo")
            PC.ToolTip.text: qsTr("Undo")
            PC.ToolTip.visible: hovered
            enabled: chooser.usable && !!chooser.current.canUndo
            onClicked: chooser.client.run("undo")
        }
        PC.ToolButton {
            icon.name: "edit-redo"
            Accessible.name: qsTr("Redo")
            PC.ToolTip.text: qsTr("Redo")
            PC.ToolTip.visible: hovered
            enabled: chooser.usable && !!chooser.current.canRedo
            onClicked: chooser.client.run("redo")
        }
        Item { Layout.fillWidth: true }
        PC.Button {
            text: chooser.current.paused ? qsTr("Resume") : qsTr("Pause")
            onClicked: chooser.client.run(chooser.current.paused ? "resume" : "suspend")
        }
    }
    RowLayout {
        visible: chooser.usable
        Layout.fillWidth: true
        PC.Label {
            Layout.fillWidth: true
            opacity: 0.75
            text: qsTr("Gaps  %1 / %2 px").arg(chooser.current.inner || 0).arg(chooser.current.outer || 0)
        }
        PC.ToolButton {
            text: "−"
            Accessible.name: qsTr("Decrease gaps")
            onClicked: chooser.client.run("gap-decrease")
        }
        PC.ToolButton {
            text: "+"
            Accessible.name: qsTr("Increase gaps")
            onClicked: chooser.client.run("gap-increase")
        }
        PC.Button {
            text: qsTr("Reset gaps")
            onClicked: chooser.client.run("gap-reset")
        }
    }
}
