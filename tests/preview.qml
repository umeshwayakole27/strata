import QtQuick
import org.kde.kirigami as Kirigami
import org.example.strata 1.0
import "../widget/contents/ui"
Rectangle {
    id: preview
    width: 420
    height: 318
    color: Kirigami.Theme.backgroundColor
    StrataClient { id: dbusClient }
    QtObject {
        id: fixture
        property var state: ({mode: "dwindle", count: 4, output: "eDP-1", paused: false})
        property string error: ""
        function run(a) {
            if (a === "resume" || a === "suspend")
                state = Object.assign({},state,{paused:a === "suspend"})
            else if (a !== "left" && a !== "right")
                state = Object.assign({},state,{mode:a})
        }
        function configure() { dbusClient.configure() }
    }
    Chooser {
        anchors.fill: parent
        anchors.margins: 14
        client: fixture
        choices: [{id:"floating",name:"Floating"},{id:"dwindle",name:"Dwindle"},
            {id:"scrolling",name:"Scrolling"},{id:"master",name:"Master"},
            {id:"grid",name:"Grid"},{id:"monocle",name:"Monocle"}]
    }
}
