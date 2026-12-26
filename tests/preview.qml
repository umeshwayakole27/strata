import QtQuick
import org.kde.kirigami as Kirigami
import org.stratawm.controls 1.0
import "../widget/contents/ui"

Rectangle {
    id: preview
    width: 460
    height: 520
    color: Kirigami.Theme.backgroundColor
    StrataClient {
        id: dbusClient
    }
    QtObject {
        id: fixture
        property var state: ({
                mode: "scrolling",
                inner: 8, outer: 8,
                column: 2, columns: 4,
                columnInfo: [{width: 47, count: 1, visible: false}, {width: 47, count: 2, visible: true}, {width: 47, count: 1, visible: true}, {width: 50, count: 1, visible: false}],
                canUndo: true, canRedo: false,
                count: 5,
                output: "eDP-1",
                paused: false
            })
        property string error: ""
        function run(a) {
            if (a === "resume" || a === "suspend")
                state = Object.assign({}, state, {
                    paused: a === "suspend"
                });
            else if (a !== "left" && a !== "right")
                state = Object.assign({}, state, {
                    mode: a
                });
        }
        function refresh() {}
        function load() {}
        function configure() {
            dbusClient.configure();
        }
    }
    Strip {
        id: panel
        anchors.top: parent.top
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.topMargin: 8
        height: 40
        width: 160
        backend: fixture
        choices: panelChooser.choices
        vertical: false
    }
    Rectangle {
        y: 54
        width: parent.width
        height: 1
        color: Qt.alpha(Kirigami.Theme.textColor, 0.16)
    }
    Chooser {
        id: panelChooser
        anchors.fill: parent
        anchors.margins: 14
        anchors.topMargin: 68
        client: fixture
        choices: [
            {
                id: "floating",
                name: "Floating"
            },
            {
                id: "dwindle",
                name: "Dwindle"
            },
            {
                id: "scrolling",
                name: "Scrolling"
            },
            {
                id: "master",
                name: "Master"
            },
            {
                id: "grid",
                name: "Grid"
            },
            {
                id: "monocle",
                name: "Monocle"
            },
            {id: "columns", name: "Columns"},
            {id: "rows", name: "Rows"},
            {id: "centered", name: "Centered"}
        ]
    }
}
