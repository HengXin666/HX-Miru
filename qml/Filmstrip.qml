// One row of thumbnails along the viewer's bottom edge (files only, no folders); follows the image once
// stepping settles. Rows are the model's, so it speaks in paths
import QtQuick
import HxUi

Rectangle {
    id: strip
    property alias model: grid.model
    signal picked(string path)

    function follow(path) {
        const row = grid.model ? grid.model.rowOfPath(path) : -1;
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
        onCurrentIndexChanged: if (!priv.following && currentIndex >= 0) strip.picked(model.pathAt(currentIndex))
        onActivated: i => strip.picked(model.pathAt(i))
    }
}
