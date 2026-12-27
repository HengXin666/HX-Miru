// HX-Miru window: viewer, grid, player and anime list in one frameless window; also the shot script hooks
import QtQuick
import QtQuick.Window
import HxUi
import HxMiru.Core
import HxMiru.App

AppWindow {
    id: win
    property string mode: "anime" // viewer | grid | player | anime
    property string backMode: "grid"
    readonly property bool fullscreen: visibility === Window.FullScreen
    readonly property string viewerPath: viewer.path
    property alias viewer: viewer
    property alias grid: grid
    property alias anime: anime
    property alias classify: classify
    readonly property var player: playerLoader.item
    property point shotHover: Qt.point(-1, -1) // the shooter moves the pointer here (hover shots)
    signal imageShown(string path, string layer)

    function open(path) {
        const f = App.fileInfo(path);
        if (!f.exists) {
            toast("找不到 " + path, "error");
            showAnime();
        } else if (f.isDir) {
            openFolder(path);
        } else if (f.isVideo) {
            playVideo(path);
        } else {
            showImage(path);
        }
    }
    function ensureFolder(d) { if (dir.folder !== d) dir.folder = d; }
    function showImage(p) {
        stopPlayer();
        ensureFolder(App.dirOf(p));
        viewer.path = p;
        mode = "viewer";
        viewer.forceActiveFocus();
    }
    function openFolder(d) {
        stopPlayer();
        ensureFolder(d);
        mode = "grid";
        grid.grid.forceActiveFocus();
    }
    function showGrid() {
        if (!dir.folder)
            return;
        if (mode === "viewer")
            grid.focusPath(viewer.path);
        stopPlayer();
        mode = "grid";
        grid.grid.forceActiveFocus();
    }
    function showAnime() {
        stopPlayer();
        anime.refresh();
        mode = "anime";
        anime.forceActiveFocus();
    }
    function playVideo(p) {
        if (mode !== "player")
            backMode = mode === "anime" || !dir.folder ? "anime" : "grid";
        playerLoader.active = true;
        player.path = p;
        mode = "player";
        player.forceActiveFocus();
    }
    function stopPlayer() {
        if (player && mode === "player") {
            player.saveProgress();
            player.path = "";
        }
    }
    function back() {
        if (backMode === "grid") showGrid(); else showAnime();
    }
    function toggleFullscreen() {
        if (fullscreen) showNormal(); else showFullScreen();
    }
    function screenKey() { return screen.name + "@" + screen.width + "x" + screen.height; }
    function restoreGeometry() {
        const g = App.windowGeometry(screenKey());
        if (!g.width)
            return;
        width = g.width;
        height = g.height;
        if (Qt.platform.pluginName === "xcb") { x = g.x; y = g.y; } // Wayland places windows itself
        if (g.maximized)
            showMaximized();
    }
    function updateTarget() {
        MiruImages.targetSize = Qt.size(Math.round(width * Screen.devicePixelRatio), Math.round(height * Screen.devicePixelRatio));
    }

    // hooks the C++ Shooter drives
    function shotList() { return shots.list(); }
    function prepareShot(s) { shots.prepare(s); }
    function finishShot(s) { shots.finish(s); }
    function refreshShot() { if (player && mode === "player") player.mpv.update(); }

    width: App.shooting ? 1280 : 1320
    height: App.shooting ? 800 : 860
    visible: true
    title: mode === "viewer" && viewer.path ? viewer.path.split("/").pop() + " - HX-Miru" : "HX-Miru"
    titleText: mode === "viewer" ? (viewer.path.split("/").pop() + (viewer.imageCount ? "   " + viewer.imageIndex + " / " + viewer.imageCount : ""))
             : mode === "grid" ? dir.folder : mode === "anime" ? "番剧" : ""
    showTitleBar: !fullscreen && mode !== "player"
    toastPosition: mode === "player" ? "top" : "bottom"
    titleActions: [
        IconButton { iconName: "info"; visible: win.mode === "viewer"; active: viewer.infoShown; tip: "信息 (I)"; onClicked: viewer.infoShown = !viewer.infoShown },
        IconButton { iconName: "layout-dashboard"; visible: dir.folder !== ""; active: win.mode === "grid"; tip: "网格 (Enter)"; onClicked: win.mode === "grid" && viewer.path ? win.showImage(viewer.path) : win.showGrid() },
        IconButton { iconName: "library"; active: win.mode === "anime"; tip: "番剧"; onClicked: win.showAnime() },
        IconButton { id: settingsButton; iconName: "sliders-horizontal"; tip: "设置"; onClicked: settingsMenu.popup(settingsButton, 0, settingsButton.height + 4) },
        IconButton { iconName: Theme.dark ? "sun" : "moon"; tip: Theme.dark ? "亮色" : "暗色"; onClicked: App.theme = Theme.dark ? "light" : "dark" }
    ]

    Component.onCompleted: {
        Theme.mode = App.theme;
        if (!App.shooting)
            restoreGeometry();
        updateTarget();
        if (App.startMode === "anime") showAnime(); else open(App.startPath);
    }
    Connections { target: App; function onSettingsChanged() { Theme.mode = App.theme; } }
    Connections {
        target: win
        function onClosing() {
            win.stopPlayer();
            if (!win.fullscreen && !App.shooting)
                App.saveWindowGeometry(win.screenKey(), Qt.rect(win.x, win.y, win.width, win.height), win.visibility === Window.Maximized);
        }
    }
    onWidthChanged: targetTimer.restart()
    onHeightChanged: targetTimer.restart()
    Timer { id: targetTimer; interval: 250; onTriggered: win.updateTarget() } // not every frame of a resize

    DirModel { id: dir }
    MediaListModel { id: media; dirModel: dir }

    ViewerPane {
        id: viewer
        anchors.fill: parent
        visible: win.mode === "viewer"
        active: visible && !classify.opened
        host: win
        dirModel: dir
        mediaModel: media
        onShown: (p, layer) => win.imageShown(p, layer)
        onGridRequested: win.showGrid()
        onVideoRequested: p => win.playVideo(p)
        onFullscreenRequested: win.toggleFullscreen()
    }
    GridPane {
        id: grid
        anchors.fill: parent
        visible: win.mode === "grid"
        active: visible && !classify.opened
        host: win
        dirModel: dir
        mediaModel: media
        onOpenRequested: p => win.open(p)
        onClassifyRequested: classify.show(dir.folder)
    }
    AnimePane {
        id: anime
        anchors.fill: parent
        visible: win.mode === "anime"
        host: win
        onPlayRequested: p => win.playVideo(p)
        onFolderRequested: p => win.openFolder(p)
    }
    Loader {
        id: playerLoader
        anchors.fill: parent
        active: false // mpv starts on the first video
        visible: win.mode === "player"
        sourceComponent: PlayerPane {
            host: win
            active: visible
            onBackRequested: win.back()
            onFullscreenRequested: win.toggleFullscreen()
        }
    }
    ClassifyDialog { id: classify; host: win }
    Shots { id: shots; win: win }

    Menu {
        id: settingsMenu
        MenuItem { text: "滚轮翻页 (Ctrl+滚轮缩放)"; checkable: true; checked: App.wheelNavigates; onTriggered: App.wheelNavigates = checked }
        MenuItem { text: "到头后循环"; checkable: true; checked: App.wrapAround; onTriggered: App.wrapAround = checked }
    }

    Shortcut { sequences: ["F", "F11"]; enabled: !classify.opened && win.mode !== "anime"; onActivated: win.toggleFullscreen() }
    Shortcut { sequence: "Esc"; enabled: win.fullscreen && win.mode !== "player"; onActivated: win.showNormal() }
    Shortcut { sequences: [StandardKey.Quit]; onActivated: win.close() }
}
