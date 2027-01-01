// Marks drawn over the player bar's SeekBar: the A-B 循环 span and its A / B ticks, and a dot per 书签. It fills the SeekBar it is put
// in (parent: bar.seekBar) and takes no input, so hover, preview and seeking stay the bar's. Times in seconds; a
// point not set is NaN.
import QtQuick
import HxUi

Item {
    id: marks
    required property Item seekBar
    property real duration: 0
    property real loopA: NaN
    property real loopB: NaN
    property var bookmarks: [] // [{ time, note }]
    // PlayerBar's SeekBar: 3 px at rest, 5 px lit
    readonly property real track: seekBar.hovered || seekBar.pressed || seekBar.activeFocus ? 5 : 3
    function xAt(t) { return duration > 0 ? Math.max(0, Math.min(1, t / duration)) * width : 0; }

    parent: seekBar
    anchors.fill: parent
    visible: duration > 0

    Rectangle {
        visible: !isNaN(marks.loopA) && !isNaN(marks.loopB)
        x: marks.xAt(marks.loopA)
        width: Math.max(1, marks.xAt(marks.loopB) - x)
        anchors.verticalCenter: parent.verticalCenter
        height: marks.track + 4
        radius: 2
        color: Theme.mediaInk
        opacity: 0.3
    }
    Repeater {
        model: [marks.loopA, marks.loopB]
        delegate: Rectangle {
            required property real modelData
            visible: !isNaN(modelData)
            x: Math.round(marks.xAt(modelData)) - 1
            anchors.verticalCenter: parent.verticalCenter
            width: 2
            height: marks.track + 8
            radius: 1
            color: Theme.mediaInk
        }
    }
    Repeater {
        model: marks.bookmarks
        delegate: Rectangle {
            required property var modelData
            x: Math.round(marks.xAt(modelData.time) - width / 2)
            anchors.verticalCenter: parent.verticalCenter
            width: marks.track + 4
            height: width
            radius: width / 2
            color: Theme.warning
            border.width: 1
            border.color: Theme.mediaScrim
        }
    }
}
