// 对比 over the picture: a vertical line the user drags (paused too) with the original on one side and the enhanced
// picture on the other; mpv splits the frame itself (MpvItem.compareX), this only draws the line and its labels.
// The handle swaps the sides on click and shows the original everywhere while pressed and held. When the
// enhancement is not running the line stays, with the reason on top, so an unchanged picture explains itself
import QtQuick
import HxUi

Item {
    id: root
    required property var mpv
    property string blockedText: "" // why the enhancement does not run now; empty while it runs
    property real topInset: 0 // the title row while it shows
    readonly property bool swapped: mpv.compareSwap
    readonly property real lineX: Math.max(0, Math.min(width, mpv.compareX))

    visible: mpv.compare
    Component.onCompleted: if (mpv.compareX <= 0) mpv.compareX = width / 2
    onWidthChanged: if (mpv.compareX > width) mpv.compareX = width / 2

    // the line, with a dark edge so it reads on any picture
    Rectangle { x: root.lineX - 2; width: 4; height: parent.height; color: "#66000000" }
    Rectangle { x: root.lineX - 1; width: 2; height: parent.height; color: "white" }

    component Side: Rectangle {
        property alias text: label.text
        y: root.topInset + Theme.space3
        Behavior on y { enabled: !Theme.reducedMotion; NumberAnimation { duration: Theme.durBase } }
        width: label.implicitWidth + Theme.space3 * 2
        height: label.implicitHeight + Theme.space1 * 2
        radius: height / 2
        color: "#99000000"
        Text {
            id: label
            anchors.centerIn: parent
            color: "white"
            font.pixelSize: Theme.fontSmall
            font.weight: Font.Medium
        }
    }
    Side {
        x: Math.max(Theme.space2, root.lineX - width - Theme.space3)
        visible: root.lineX > width + Theme.space4
        text: root.swapped ? "优化后" : "原画"
    }
    Side {
        x: Math.min(root.width - width - Theme.space2, root.lineX + Theme.space3)
        visible: root.width - root.lineX > width + Theme.space4
        text: root.swapped ? "原画" : "优化后"
    }

    // drag anywhere on the line's strip; the round handle swaps on click, shows the original while held
    MouseArea {
        id: strip
        x: root.lineX - 12
        width: 24
        height: parent.height
        cursorShape: Qt.SplitHCursor
        preventStealing: true
        onPositionChanged: m => { if (pressed) root.mpv.compareX = Math.max(0, Math.min(root.width, x + m.x)); }
    }
    Rectangle {
        id: handle
        x: root.lineX - width / 2
        y: (root.height - height) / 2
        width: 36
        height: 36
        radius: 18
        color: hold.pressed ? Theme.brand : "#cc000000"
        border.color: "white"
        border.width: 2
        Row {
            anchors.centerIn: parent
            Icon { name: "chevron-left"; size: 14; color: "white" }
            Icon { name: "chevron-right"; size: 14; color: "white" }
        }
        MouseArea {
            id: hold
            anchors.fill: parent
            cursorShape: Qt.SplitHCursor
            preventStealing: true
            property real pressX
            property bool moved
            onPressed: m => { pressX = m.x; moved = false; }
            onPositionChanged: m => {
                if (!pressed)
                    return;
                if (Math.abs(m.x - pressX) > 3)
                    moved = true;
                if (moved)
                    root.mpv.compareX = Math.max(0, Math.min(root.width, handle.x + m.x));
            }
            onPressAndHold: if (!moved) root.mpv.showOriginal = true
            onReleased: root.mpv.showOriginal = false
            onCanceled: root.mpv.showOriginal = false
            onClicked: if (!moved) root.mpv.compareSwap = !root.mpv.compareSwap
        }
    }

    Rectangle {
        visible: root.blockedText !== ""
        anchors.horizontalCenter: parent.horizontalCenter
        y: root.topInset + Theme.space3 + 36
        width: Math.min(root.width - Theme.space4 * 2, why.implicitWidth + Theme.space4 * 2)
        height: why.implicitHeight + Theme.space2 * 2
        radius: Theme.radiusSm
        color: "#cc000000"
        Text {
            id: why
            anchors.centerIn: parent
            width: Math.min(implicitWidth, parent.width - Theme.space4 * 2)
            text: "画质增强未生效: " + root.blockedText
            color: Theme.warning
            font.pixelSize: Theme.fontSmall
            elide: Text.ElideRight
        }
    }
}
