// HX-MiteMite window: viewer, grid, player and anime list in one frameless window; also the shot script hooks
import QtQuick
import QtQuick.Window
import HxUi
import HxMiteMite.Core
import HxMiteMite.App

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
            if (!dir.folder)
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
    // focusPath: the cell to land on, e.g. the folder just left by going up
    function openFolder(d, focusPath) {
        stopPlayer();
        ensureFolder(d);
        mode = "grid";
        grid.focusPath(focusPath || "");
    }
    // back to the folder of what was open, on its cell
    function showGrid() {
        if (!dir.folder)
            return;
        const from = mode === "viewer" ? viewer.path : mode === "player" && player ? player.path : "";
        stopPlayer();
        mode = "grid";
        grid.focusPath(from);
    }
    function goUp() {
        const parent = App.parentDir(dir.folder);
        if (parent)
            openFolder(parent, dir.folder);
    }
    function showAnime() {
        stopPlayer();
        anime.refresh();
        mode = "anime";
        anime.forceActiveFocus();
    }
    // fromShelf: started from 番剧, so back returns there; anything else returns to the video's folder
    function playVideo(p, fromShelf) {
        if (mode !== "player") {
            backMode = fromShelf ? "anime" : "grid";
            playerReturn = fullscreen || win.visibility === Window.Maximized ? Qt.rect(0, 0, 0, 0) : Qt.rect(x, y, width, height);
        }
        if (!fromShelf)
            ensureFolder(App.dirOf(p));
        playerLoader.active = true;
        player.path = p;
        mode = "player";
        player.forceActiveFocus();
    }
    function stopPlayer() {
        if (player && mode === "player") {
            player.saveProgress();
            player.path = "";
            restoreAfterPlayer();
        }
    }
    function back() {
        if (backMode === "grid" && dir.folder) showGrid(); else showAnime();
    }
    // ---- window fit to the video, as mpv and IINA open each video at its size (within 90% of the screen) ----
    property rect playerReturn: Qt.rect(0, 0, 0, 0) // window before the player resized it; empty: leave as is
    property bool playerResized: false
    function fitToVideo(size) {
        if (!App.fitWindowToVideo || App.shooting || fullscreen || win.visibility === Window.Maximized || size.width <= 0)
            return;
        const r = App.videoWindowRect(size, win, win.frameMargin);
        if (r.width <= 0)
            return;
        width = r.width;
        height = r.height;
        if (Qt.platform.pluginName === "xcb") { x = r.x; y = r.y; } // Wayland places windows itself
        playerResized = true;
    }
    function restoreAfterPlayer() {
        if (!playerResized || fullscreen || win.visibility === Window.Maximized || playerReturn.width <= 0)
            return;
        width = playerReturn.width;
        height = playerReturn.height;
        if (Qt.platform.pluginName === "xcb") { x = playerReturn.x; y = playerReturn.y; }
        playerResized = false;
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
        MiteMiteImages.targetSize = Qt.size(Math.round(width * Screen.devicePixelRatio), Math.round(height * Screen.devicePixelRatio));
    }

    // hooks the C++ Shooter drives
    function shotList() { return shots.list(); }
    function prepareShot(s) { shots.prepare(s); }
    function finishShot(s) { shots.finish(s); }
    function refreshShot() { if (player && mode === "player") player.mpv.update(); }

    width: App.shooting ? 1280 : 1320
    height: App.shooting ? 800 : 860
    visible: true
    title: mode === "viewer" && viewer.path ? viewer.path.split("/").pop() + " - HX-MiteMite" : "HX-MiteMite"
    titleText: mode === "viewer" ? (viewer.path.split("/").pop() + (viewer.imageCount ? "   " + viewer.imageIndex + " / " + viewer.imageCount : ""))
             : mode === "grid" ? dir.folder : mode === "anime" ? "番剧" : ""
    showTitleBar: !fullscreen && mode !== "player"
    toastPosition: mode === "player" ? "top" : "bottom"
    titleLeading: [
        IconButton { iconName: "arrow-left"; visible: win.mode === "viewer"; tip: "返回文件夹 (Esc)"; onClicked: win.showGrid() },
        IconButton { iconName: "arrow-up"; visible: win.mode === "grid" && App.parentDir(dir.folder) !== ""; tip: "上一级 (Backspace)"; onClicked: win.goUp() }
    ]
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
    Connections {
        target: App
        function onSettingsChanged() { Theme.mode = App.theme; }
        // a second launch handed its file over (single instance)
        function onOpenRequested(path) {
            if (path)
                win.open(path);
            if (win.visibility === Window.Minimized)
                win.showNormal();
            win.raise();
            win.requestActivate();
        }
    }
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

    DirModel { id: dir; showDirs: true }
    // only the shown pane asks for thumbnails
    MediaListModel { id: media; dirModel: dir; active: win.mode === "grid" }
    MediaListModel { id: files; dirModel: dir; filesOnly: true; active: win.mode === "viewer" } // the filmstrip: no folders

    ViewerPane {
        id: viewer
        anchors.fill: parent
        visible: win.mode === "viewer"
        active: visible && !classify.opened
        host: win
        dirModel: dir
        mediaModel: files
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
        onUpRequested: win.goUp()
        onClassifyRequested: classify.show(dir.folder)
    }
    AnimePane {
        id: anime
        anchors.fill: parent
        visible: win.mode === "anime"
        host: win
        onPlayRequested: p => win.playVideo(p, true)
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
            onVideoSizeKnown: size => win.fitToVideo(size)
        }
    }
    ClassifyDialog { id: classify; host: win }
    Shots { id: shots; win: win }

    Menu {
        id: settingsMenu
        MenuItem { text: "滚轮翻页 (Ctrl+滚轮缩放)"; checkable: true; checked: App.wheelNavigates; onTriggered: App.wheelNavigates = checked }
        MenuItem { text: "到头后循环"; checkable: true; checked: App.wrapAround; onTriggered: App.wrapAround = checked }
        MenuItem { text: "窗口贴合视频尺寸"; checkable: true; checked: App.fitWindowToVideo; onTriggered: App.fitWindowToVideo = checked }
    }

    Shortcut { sequences: ["F", "F11"]; enabled: !classify.opened && win.mode !== "anime"; onActivated: win.toggleFullscreen() }
    Shortcut { sequence: "Esc"; enabled: win.fullscreen && win.mode !== "player"; onActivated: win.showNormal() }
    Shortcut { sequences: [StandardKey.Quit]; onActivated: win.close() }
}
