// Drag and drop onto the window: the dropped paths go to pathsDropped, where a video, an image or a folder opens as
// the 打开 dialogs would and the player takes subtitle and audio files; isSubtitle tells a subtitle file outside it
import QtQuick
import HxUi
import HxMiteMite.App

DropArea {
    id: drop
    signal pathsDropped(var paths)
    readonly property var subtitleSuffixes: ["ass", "ssa", "srt", "vtt", "sub", "sup", "idx"]
    function isSubtitle(p) { return subtitleSuffixes.indexOf(p.split(".").pop().toLowerCase()) >= 0; }

    keys: ["text/uri-list"]
    onDropped: d => {
        const paths = d.urls.map(u => App.toLocalPath(u)).filter(p => p.startsWith("/"));
        if (paths.length)
            pathsDropped(paths);
        d.acceptProposedAction();
    }

    Rectangle {
        anchors.fill: parent
        anchors.margins: Theme.space3
        visible: drop.containsDrag
        radius: Theme.radiusLg
        color: Theme.dark ? "#66000000" : "#66ffffff"
        border.color: Theme.brand
        border.width: 2
        Text {
            anchors.centerIn: parent
            text: "松开打开"
            color: Theme.foreground
            font.pixelSize: Theme.fontTitle
        }
    }
}
