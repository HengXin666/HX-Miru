// Drag and drop onto the window: a video, an image or a folder opens as the 打开 dialogs would. Subtitle files
// (ass, srt ...) are not opened here: they go to subtitlesDropped for the player to load
import QtQuick
import HxUi
import HxMiteMite.App

DropArea {
    id: drop
    signal openRequested(string path)
    signal subtitlesDropped(var paths)
    readonly property var subtitleSuffixes: ["ass", "ssa", "srt", "vtt", "sub", "sup", "idx"]
    function isSubtitle(p) { return subtitleSuffixes.indexOf(p.split(".").pop().toLowerCase()) >= 0; }

    keys: ["text/uri-list"]
    onDropped: d => {
        const paths = d.urls.map(u => App.toLocalPath(u)).filter(p => p.startsWith("/"));
        const subs = paths.filter(p => isSubtitle(p));
        const rest = paths.filter(p => !isSubtitle(p));
        if (subs.length)
            subtitlesDropped(subs);
        if (rest.length)
            openRequested(rest[0]);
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
