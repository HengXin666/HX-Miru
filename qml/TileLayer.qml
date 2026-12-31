// Native-resolution tiles over the fit image while zoomed past it; lives in source pixel coordinates
import QtQuick
import HxMiteMite.Core
import "tiles.js" as Tiles

Item {
    id: layer
    property string path
    property rect sourceRect: Qt.rect(0, 0, 0, 0) // visible part, source pixels
    property real devZoom: 1 // device px per source px
    property bool active: false
    readonly property int maxTiles: 96

    function update() {
        if (!active || !path) {
            tiles.clear();
            return;
        }
        const rows = Tiles.wanted(MiteMiteImages, path, sourceRect, devZoom, width, height);
        Tiles.sync(tiles, rows.length <= maxTiles ? rows : []);
    }
    onActiveChanged: Qt.callLater(update)
    onSourceRectChanged: Qt.callLater(update)
    onPathChanged: { tiles.clear(); Qt.callLater(update); }

    ListModel { id: tiles }
    Repeater {
        model: tiles
        delegate: Image {
            required property string url
            required property real px
            required property real py
            required property real pw
            required property real ph
            x: px
            y: py
            width: pw
            height: ph
            source: url
            asynchronous: true
            cache: false
            smooth: true
            opacity: status === Image.Ready ? 1 : 0
        }
    }
}
