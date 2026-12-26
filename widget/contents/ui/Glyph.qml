pragma ComponentBehavior: Bound
import QtQuick
import org.kde.kirigami as Kirigami

Item {
    id: glyph
    property string mode: "floating"
    property bool selected: false
    readonly property var shapes: ({
            floating: [[0, 0, 67, 68], [32, 32, 68, 68]],
            dwindle: [[0, 0, 47, 100], [55, 0, 45, 45], [55, 55, 20, 45], [82, 55, 18, 45]],
            scrolling: [[0, 0, 17, 100], [25, 0, 50, 100], [83, 0, 17, 45], [83, 55, 17, 45]],
            master: [[0, 0, 61, 100], [69, 0, 31, 27], [69, 37, 31, 26], [69, 73, 31, 27]],
            grid: [[0, 0, 46, 45], [54, 0, 46, 45], [0, 55, 46, 45], [54, 55, 46, 45]],
            monocle: [[0, 0, 100, 100], [16, 18, 68, 64]],
            columns: [[0, 0, 29, 100], [35, 0, 30, 100], [71, 0, 29, 100]],
            rows: [[0, 0, 100, 28], [0, 37, 100, 26], [0, 72, 100, 28]],
            centered: [[0, 0, 20, 100], [26, 0, 48, 100], [80, 0, 20, 100]]
        })
    Repeater {
        model: glyph.shapes[glyph.mode] || []
        delegate: Rectangle {
            required property var modelData
            required property int index
            x: Math.round(modelData[0] * glyph.width / 100)
            y: Math.round(modelData[1] * glyph.height / 100)
            width: Math.round(modelData[2] * glyph.width / 100)
            height: Math.round(modelData[3] * glyph.height / 100)
            radius: Math.min(3, glyph.height / 10)
            readonly property color ink: glyph.selected ? Kirigami.Theme.highlightColor : Kirigami.Theme.textColor
            border.color: ink
            color: Qt.alpha(ink, glyph.selected ? (index === 0 ? 0.58 : 0.32) : 0.12)
        }
    }
}
