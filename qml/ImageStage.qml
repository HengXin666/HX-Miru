// One image in a ZoomPanView: EXIF thumbnail, then freedesktop thumbnail, then the fit decode (at once for a
// first image, while stepping only once it pauses for settleMs), then native tiles past the fit zoom; each layer
// shows as soon as it is ready. R turns the view, not the file
import QtQuick
import QtQuick.Window
import HxUi
import HxMiteMite.Core
import HxMiteMite.App
import "tiles.js" as Tiles

Item {
    id: stage
    property string path
    property int turn: 0
    property int settleMs: 120
    property alias view: view
    property bool doubleClickZooms: false
    readonly property size source: path ? MiteMiteImages.sourceSize(path) : Qt.size(0, 0)
    readonly property bool animated: path !== "" && MiteMiteImages.isAnimated(path)
    readonly property bool failed: path !== "" && (source.width <= 0 || fit.failedPath === path)
    // which layer shows the current file: fit > thumb > exif; empty while none has it yet
    readonly property string best: animated && movie.status === Image.Ready ? "movie"
                                 : fit.frontPath === path && path ? "fit"
                                 : thumb.frontPath === path && path ? "thumb"
                                 : exif.frontPath === path && path ? "exif" : ""
    property string lastBest: ""
    property real lastChange: 0
    signal shown(string path, string layer)
    signal settled(string path)
    signal doubleClicked()

    function requestFit() {
        if (!path)
            return;
        if (!animated)
            fit.load(MiteMiteImages.fitUrl(path), path);
        stage.settled(path);
    }

    onPathChanged: {
        turn = 0;
        if (!path) {
            exif.clear(); thumb.clear(); fit.clear();
            return;
        }
        if (animated) {
            settle.restart();
            return;
        }
        if (MiteMiteImages.hasFit(path)) {
            fit.load(MiteMiteImages.fitUrl(path), path); // cached: shows at once, even while a key is held
        } else {
            if (MiteMiteImages.hasExifThumbnail(path))
                exif.load(MiteMiteImages.exifUrl(path), path);
            thumb.load(MiteMiteImages.previewUrl(path), path);
        }
        // the first image, or one picked after a pause, decodes now; while stepping, only once it settles
        const now = Date.now();
        const stepping = now - lastChange < settleMs;
        lastChange = now;
        if (stepping) settle.restart(); else requestFit();
    }
    onBestChanged: {
        if (best === "")
            return;
        lastBest = best;
        stage.shown(path, best);
    }

    Timer { id: settle; interval: stage.settleMs; onTriggered: stage.requestFit() }

    ZoomPanView {
        id: view
        anchors.fill: parent
        contentWidth: stage.turn % 180 ? stage.source.height : stage.source.width
        contentHeight: stage.turn % 180 ? stage.source.width : stage.source.height
        doubleClickZooms: stage.doubleClickZooms
        maxZoom: 16
        onDoubleClicked: stage.doubleClicked()

        Item {
            anchors.fill: parent
            Item {
                id: turned
                anchors.centerIn: parent
                width: stage.source.width
                height: stage.source.height
                rotation: stage.turn
                readonly property bool showLast: stage.best === ""

                ImageLayer {
                    id: exif
                    anchors.fill: parent
                    visible: stage.best === "exif" || (turned.showLast && stage.lastBest === "exif")
                }
                ImageLayer {
                    id: thumb
                    anchors.fill: parent
                    sourceSize: Qt.size(512, 512)
                    visible: stage.best === "thumb" || (stage.best === "fit" && fit.opacity < 1)
                             || (turned.showLast && stage.lastBest === "thumb")
                }
                ImageLayer {
                    id: fit
                    anchors.fill: parent
                    readonly property bool on: stage.best === "fit" || (turned.showLast && stage.lastBest === "fit")
                    visible: opacity > 0
                    opacity: on ? 1 : 0
                    // fades in over the thumbnail; leaves at once when the next file takes over
                    Behavior on opacity {
                        enabled: !Theme.reducedMotion && fit.on
                        NumberAnimation { duration: Theme.durBase; easing.type: Easing.BezierSpline; easing.bezierCurve: Theme.easeOut }
                    }
                }
                AnimatedImage {
                    id: movie
                    anchors.fill: parent
                    visible: stage.animated
                    source: stage.animated ? App.toUrl(stage.path) : ""
                    asynchronous: true
                    cache: false
                    fillMode: Image.PreserveAspectFit
                }
                TileLayer {
                    anchors.fill: parent
                    path: stage.path
                    devZoom: view.zoom * Screen.devicePixelRatio
                    sourceRect: Tiles.toSource(view.visibleRect, stage.turn, stage.source.width, stage.source.height)
                    // only where the fit decode is coarser than the screen
                    active: stage.best === "fit" && fit.frontImage.implicitWidth > 0
                            && devZoom > 1.05 * fit.frontImage.implicitWidth / Math.max(1, stage.source.width)
                }
            }
        }
    }

    EmptyState {
        anchors.centerIn: parent
        visible: stage.failed
        iconName: "image-off"
        title: "无法打开这张图片"
        text: stage.path.split("/").pop()
    }
}
