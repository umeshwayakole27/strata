pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Window
import org.kde.plasma.plasmoid
import org.kde.plasma.core as Core
import org.kde.plasma.components as PC
import org.kde.kirigami as Kirigami
import org.stratawm.controls 1.0

PlasmoidItem {
    id: root
    readonly property bool vertical: Plasmoid.formFactor === Core.Types.Vertical
    readonly property var choices: [
        {
            id: "floating",
            name: qsTr("Floating")
        },
        {
            id: "dwindle",
            name: qsTr("Dwindle")
        },
        {
            id: "scrolling",
            name: qsTr("Scrolling")
        },
        {
            id: "master",
            name: qsTr("Master")
        },
        {
            id: "grid",
            name: qsTr("Grid")
        },
        {
            id: "monocle",
            name: qsTr("Monocle")
        },
        {id: "columns", name: qsTr("Columns")},
        {id: "rows", name: qsTr("Rows")},
        {id: "centered", name: qsTr("Centered")}
    ]
    readonly property alias connection: backend
    StrataClient {
        id: backend
        screen: root.Screen.name
    }
    toolTipMainText: backend.state.paused ? qsTr("Strata paused") : qsTr("Strata · %1").arg(backend.state.mode || qsTr("Offline"))
    toolTipSubText: backend.state.output || qsTr("Start the Strata KWin plugin")
    preferredRepresentation: compactRepresentation
    compactRepresentation: Strip {
        backend: root.connection
        choices: root.choices
        vertical: root.vertical
        onOpenMenu: root.expanded = !root.expanded
    }
    fullRepresentation: Chooser {
        Layout.minimumWidth: Kirigami.Units.gridUnit * 19
        Layout.minimumHeight: Kirigami.Units.gridUnit * 21
        Layout.preferredWidth: Kirigami.Units.gridUnit * 24
        Layout.preferredHeight: Kirigami.Units.gridUnit * 23
        client: backend
        choices: root.choices
    }
}
