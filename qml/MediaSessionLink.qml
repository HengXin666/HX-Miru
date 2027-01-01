// Hands the player page to MediaSession (main.cpp), which the desktop sees through MPRIS2 (media keys, the Plasma
// media widget, the lock screen, HX-Island), the idle inhibition and org.hx.MiteMite1: the video while the page
// shows one, its title (第 3 話 or the file name) and anime folder, and whether there is a next or previous episode.
// Next, previous and stop from outside go through the page like its own buttons
import QtQuick
import HxMiteMite.App

QtObject {
    id: link
    required property var pane // PlayerPane
    readonly property bool live: pane.visible && pane.path !== ""

    property list<QtObject> bindings: [
        Binding { target: MediaSession; property: "player"; value: link.live ? link.pane.mpv : null },
        Binding {
            target: MediaSession; property: "title"
            value: link.pane.episode ? link.pane.episodeLabel(link.pane.episode) + (link.pane.episodeTitle ? "  " + link.pane.episodeTitle : "")
                                     : link.pane.fileName.replace(/\.[^.]+$/, "")
        },
        Binding { target: MediaSession; property: "album"; value: link.pane.episode ? App.dirOf(link.pane.path).split("/").pop() : "" },
        Binding { target: MediaSession; property: "canNext"; value: link.live && link.pane.nextEpisode !== null },
        Binding { target: MediaSession; property: "canPrevious"; value: link.live && link.pane.prevEpisode !== null },
        Connections {
            target: MediaSession
            enabled: link.live
            function onNextRequested() { link.pane.openEpisode(1); }
            function onPreviousRequested() { link.pane.openEpisode(-1); }
            function onStopRequested() { link.pane.leave(); }
        }
    ]
}
