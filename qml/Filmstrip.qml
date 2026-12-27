// One row of thumbnails along the viewer's bottom edge; follows the image once stepping settles
import QtQuick
import HxUi

Rectangle {
    id: strip
    property alias model: grid.model
    signal picked(int row)

    function follow(row) {
        priv.following = true;
        grid.currentIndex = row;
        if (row >= 0)
            grid.positionViewAtIndex(row, GridView.Center);
        priv.following = false;
    }

    height: 92
    radius: Theme.radiusXl
    color: Qt.rgba(Theme.popover.r, Theme.popover.g, Theme.popover.b, 0.92)
    border.color: Theme.borderStrong

    QtObject { id: priv; property bool following: false }

    ThumbnailGrid {
        id: grid
        anchors.fill: parent
        anchors.margins: Theme.space2
        clip: true
        flow: GridView.FlowTopToBottom
        cellHeight: height
        cellWidth: Math.round((height - spacing) / aspect) + spacing
        showTitles: false
        multiSelect: false
        activeFocusOnTab: false
        boundsBehavior: Flickable.StopAtBounds
        onCurrentIndexChanged: if (!priv.following && currentIndex >= 0) strip.picked(currentIndex)
        onActivated: i => strip.picked(i)
    }
}
