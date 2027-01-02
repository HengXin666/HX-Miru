// HX-MiteMite window: viewer, grid, player, anime list, recent and settings in one frameless window; also the shot hooks
import QtQuick
import QtQuick.Dialogs
import QtQuick.Window
import HxUi
import HxMiteMite.Core
import HxMiteMite.App

AppWindow {
    id: win
    property string mode: "grid" // viewer | grid | player | anime | recent | settings | welcome
    property string backMode: "grid" // where the player returns: grid | anime | recent
    property string settingsReturn: "grid" // the mode the settings page was opened from (player included)
    readonly property bool fullscreen: visibility === Window.FullScreen
    readonly property string viewerPath: viewer.path
    property alias viewer: viewer
    property alias grid: grid
    property alias anime: anime
    property alias recent: recent
    property alias settings: settings
    property alias classify: classify
    property alias actionPalette: actionPalette
    readonly property var player: playerLoader.item
    property point shotHover: Qt.point(-1, -1) // the shooter moves the pointer here (hover shots)
    property var shotUpdater: null // the shooter's stand-in for Updater (a source build has nothing to offer)
    signal imageShown(string path, string layer)

    function open(path) {
        const f = App.fileInfo(path);
        if (!f.exists) {
            toast("找不到 " + path, "error");
            if (!dir.folder)
                goHome();
        } else if (f.isDir) {
            openFolder(path);
        } else if (f.isVideo) {
            playVideo(path);
        } else {
            showImage(path);
        }
    }
    function ensureFolder(d) {
        if (dir.folder !== d)
            dir.folder = d;
        App.rememberFolder(d);
    }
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
    function showRecent() {
        stopPlayer();
        recent.refresh();
        mode = "recent";
        recent.forceActiveFocus();
    }
    // 主页 as picked in 设置 → 通用 (App.homeView falls back to the folder when 番剧 is off or unset)
    function goHome() {
        const v = App.homeView();
        if (v === "anime")
            showAnime();
        else if (v === "recent")
            showRecent();
        else
            openFolder(App.homeDir());
    }
    // from the player too: the video pauses and stays loaded, back returns to it
    function openSettings(group) {
        if (mode === "settings")
            return;
        if (mode === "player" && player) {
            player.saveProgress();
            player.mpv.pause();
        }
        settingsReturn = mode;
        settings.show(group);
        mode = "settings";
        settings.forceActiveFocus();
    }
    function closeSettings() {
        if (settingsReturn === "player" && player && player.path) {
            mode = "player";
            player.forceActiveFocus();
        } else if (settingsReturn === "anime" && !App.animeEnabled)
            goHome();
        else if (settingsReturn === "anime")
            showAnime();
        else if (settingsReturn === "recent")
            showRecent();
        else if (settingsReturn === "viewer" && viewer.path)
            showImage(viewer.path);
        else if (dir.folder)
            showGrid();
        else
            goHome();
    }
    // 设置 → 更新 on 更新日志 (0) or 版本对比 (1)
    function showReleaseNotes(tab) {
        openSettings("更新");
        const g = settings.groups.find(x => x.title === "更新");
        if (g)
            g.tab = tab;
    }
    // from: "anime" or "recent" when started from that shelf, so back returns there; else back to the video's folder
    function playVideo(p, from) {
        if (player && player.path === p) { // already open (a second launch, the file manager): on where it is
            if (mode !== "player") {
                mode = "player";
                player.forceActiveFocus();
            }
            player.reopened();
            return;
        }
        if (mode !== "player") {
            backMode = from === "anime" || from === "recent" ? from : "grid";
            playerReturn = fullscreen || win.visibility === Window.Maximized ? Qt.rect(0, 0, 0, 0) : Qt.rect(x, y, width, height);
        }
        if (from !== "anime")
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
        if (backMode === "anime" && App.animeEnabled)
            showAnime();
        else if (backMode === "recent")
            showRecent();
        else if (dir.folder)
            showGrid();
        else
            goHome();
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
             : mode === "grid" ? dir.folder : mode === "anime" ? "番剧" : mode === "recent" ? "最近播放"
             : mode === "settings" ? "设置" : mode === "welcome" ? "HX-MiteMite" : ""
    showTitleBar: !fullscreen && mode !== "player"
    toastPosition: mode === "player" ? "top" : "bottom"
    titleLeading: [
        TitleBarButton { iconName: "arrow-left"; visible: win.mode === "viewer"; tip: "返回文件夹 (Esc)"; onClicked: win.showGrid() },
        TitleBarButton { iconName: "arrow-left"; visible: win.mode === "settings"; tip: "返回 (Esc)"; onClicked: win.closeSettings() },
        TitleBarButton { iconName: "arrow-up"; visible: win.mode === "grid" && App.parentDir(dir.folder) !== ""; tip: "上一级 (Backspace)"; onClicked: win.goUp() }
    ]
    titleActions: [
        TitleBarButton { iconName: "info"; visible: win.mode === "viewer"; active: viewer.infoShown; tip: "信息 (I)"; onClicked: viewer.infoShown = !viewer.infoShown },
        TitleBarButton { iconName: "layout-dashboard"; visible: dir.folder !== ""; active: win.mode === "grid"; tip: "网格 (Enter)"; onClicked: win.mode === "grid" && viewer.path ? win.showImage(viewer.path) : win.showGrid() },
        TitleBarButton { iconName: "house"; visible: win.mode !== "settings"; tip: "主页 (Alt+Home)"; onClicked: win.goHome() },
        TitleBarButton { iconName: "clock"; active: win.mode === "recent"; tip: "最近播放"; onClicked: win.showRecent() },
        TitleBarButton {
            iconName: "library"; visible: App.animeEnabled; active: win.mode === "anime"
            tip: App.animeReady ? "番剧" : "番剧 (还没设目录)"; onClicked: win.showAnime()
        },
        TitleBarButton { iconName: "settings"; active: win.mode === "settings"; tip: "设置 (Ctrl+,)"; onClicked: win.mode === "settings" ? win.closeSettings() : win.openSettings() },
        TitleBarButton { iconName: Theme.dark ? "sun" : "moon"; tip: Theme.dark ? "亮色" : "暗色"; onClicked: App.theme = Theme.dark ? "light" : "dark" }
    ]

    Component.onCompleted: {
        // 设置 → 外观 (ThemeEditor: preset, material, accent, density) is kept by the theme engine; screenshots use the
        // defaults and save nothing
        Theme.engine.persistent = !App.shooting;
        Theme.mode = App.theme;
        if (!App.shooting)
            restoreGeometry();
        updateTarget();
        if (App.startPath)
            open(App.startPath);
        else if (App.firstRun && !App.shooting)
            mode = "welcome";
        else if (!App.shooting) // the shooter shows its own views
            goHome();
        if (!App.shooting)
            Updater.checkOnStartup();
    }
    // 立即重启: close as the user would (the player saves its progress); main.cpp then starts the new build
    Connections {
        target: Updater
        function onRestartRequested() { win.close(); }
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
        onPlayRequested: p => win.playVideo(p, "anime")
        onFolderRequested: p => win.openFolder(p)
    }
    RecentPane {
        id: recent
        anchors.fill: parent
        visible: win.mode === "recent"
        host: win
        onPlayRequested: p => win.playVideo(p, "recent")
        onFolderRequested: p => win.openFolder(p)
    }
    SettingsPane {
        id: settings
        anchors.fill: parent
        visible: win.mode === "settings"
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
    // 有新版 / 下载中 / 重启生效, floating over the top of the page on HX-UI-Qt's floating surface (liquid glass under
    // the Liquid Glass material); never over the player
    PopupSurface {
        anchors.top: parent.top
        anchors.topMargin: Theme.space3
        anchors.horizontalCenter: parent.horizontalCenter
        width: Math.min(parent.width - 2 * Theme.space4, 760)
        height: banner.implicitHeight
        visible: banner.shown && win.mode !== "player" // not banner.visible: that is false while this is hidden
        radius: Theme.radiusLg
        elevation: 1
        liquid: true
        UpdateBanner {
            id: banner
            anchors.left: parent.left
            anchors.right: parent.right
            radius: Theme.radiusLg
            color: "transparent"
            updater: win.shotUpdater || Updater
            onNotesRequested: win.showReleaseNotes(1)
        }
    }
    WelcomePane {
        anchors.fill: parent
        visible: win.mode === "welcome"
        onOpenFileRequested: openDialogs.openFile()
        onOpenFolderRequested: openDialogs.openFolder()
        onBrowseRequested: win.goHome()
    }
    OpenDialogs { id: openDialogs; folder: dir.folder; onOpened: p => win.open(p) }
    // drag and drop: videos, images and folders open; subtitle files go to the player
    DropOpen {
        id: dropOpen
        anchors.fill: parent
        enabled: !classify.opened && win.mode !== "settings"
        // in the player a subtitle or audio file joins the tracks (PlayerPane.loadExternalTrack); what it does not take opens
        onPathsDropped: paths => {
            const player = win.mode === "player" ? win.player : null;
            const rest = player ? paths.filter(p => !player.loadExternalTrack(p)) : paths.filter(p => !dropOpen.isSubtitle(p));
            if (!player && rest.length < paths.length)
                win.toast("先打开视频, 再把字幕拖进来", "info");
            if (rest.length)
                win.open(rest[0]);
        }
    }
    ClassifyDialog { id: classify; host: win }
    Shots { id: shots; win: win }

    PlayerActions { pane: win.player }
    // 命令面板: HX-UI-Qt's CommandPalette over the action table (Actions): the actions that can run on this page, by
    // group, each with its keys as keycaps; fuzzy search over title, group, id and keys. AppWindow's own Ctrl+K opens it
    // (commandPaletteRequested), the window.palette action Ctrl+Shift+P
    CommandPalette {
        id: actionPalette
        placeholderText: "搜索动作: 截图, 字幕, 全屏, 倍速…"
        function show(text) {
            model = Actions.entries.filter(a => a.enabled && a.id !== "window.palette").map(a => ({
                group: a.group,
                title: a.title,
                icon: a.checkable ? (a.checked ? "check" : "") : a.iconName,
                shortcut: a.keys.length ? a.keys[0] : "",
                keywords: a.id + " " + a.keys.join(" "),
                // after the palette has closed, so the action sees the page without it
                action: () => Qt.callLater(() => Actions.trigger(a.id))
            }));
            open(text || "");
        }
    }
    onCommandPaletteRequested: if (!classify.opened && !actionPalette.opened) actionPalette.show()
    component WinAction: AppAction { group: "窗口" }
    readonly property list<string> pageScopes: ["grid", "viewer", "anime", "recent", "settings"]
    WinAction {
        actionId: "window.palette"; title: "命令面板"; iconName: "search"; defaultKeys: ["Ctrl+Shift+P"] // Ctrl+K: AppWindow's
        enabled: !classify.opened && !actionPalette.opened; onActivated: actionPalette.show()
    }
    WinAction {
        actionId: "window.openFile"; title: "打开文件…"; iconName: "folder-open"; defaultKeys: ["Ctrl+O"]
        enabled: !classify.opened && !openDialogs.busy; onActivated: openDialogs.openFile()
    }
    WinAction {
        actionId: "window.openFolder"; title: "打开文件夹…"; iconName: "folder"; defaultKeys: ["Ctrl+Shift+O"]
        enabled: !classify.opened && !openDialogs.busy; onActivated: openDialogs.openFolder()
    }
    WinAction {
        actionId: "window.fullscreen"; title: "全屏"; iconName: "maximize"; defaultKeys: ["F", "F11"]; scopes: ["grid", "viewer", "player"]
        checkable: true; checked: win.fullscreen
        enabled: !classify.opened && win.mode !== "anime" && win.mode !== "recent" && win.mode !== "settings"; onActivated: win.toggleFullscreen()
    }
    WinAction {
        actionId: "window.exitFullscreen"; title: "退出全屏"; iconName: "minimize"; defaultKeys: ["Esc"]; scopes: ["grid", "anime"]
        enabled: win.fullscreen && (win.mode === "grid" || win.mode === "anime"); onActivated: win.showNormal()
    }
    WinAction {
        actionId: "window.settings"; title: "设置"; iconName: "settings"; defaultKeys: ["Ctrl+,"]
        enabled: !classify.opened; onActivated: win.mode === "settings" ? win.closeSettings() : win.openSettings()
    }
    WinAction {
        actionId: "window.keys"; title: "自定义快捷键"; iconName: "keyboard"
        enabled: !classify.opened; onActivated: win.openSettings("快捷键")
    }
    WinAction {
        actionId: "window.closeSettings"; title: "关闭设置"; iconName: "arrow-left"; defaultKeys: ["Esc"]; scopes: ["settings"]
        enabled: win.mode === "settings"; onActivated: win.closeSettings()
    }
    WinAction {
        actionId: "window.home"; title: "主页"; iconName: "house"; defaultKeys: ["Alt+Home"]; scopes: win.pageScopes
        enabled: !classify.opened && win.mode !== "player"; onActivated: win.goHome()
    }
    WinAction {
        actionId: "window.recent"; title: "最近播放"; iconName: "clock"
        enabled: !classify.opened; onActivated: win.showRecent()
    }
    WinAction {
        actionId: "window.anime"; title: "番剧"; iconName: "library"
        enabled: !classify.opened && App.animeEnabled; onActivated: win.showAnime()
    }
    WinAction {
        actionId: "window.theme"; title: "切换亮色 / 暗色"; iconName: Theme.dark ? "sun" : "moon"
        onActivated: App.theme = Theme.dark ? "light" : "dark"
    }
    WinAction { actionId: "window.quit"; title: "退出"; iconName: "log-out"; defaultKeys: ["Ctrl+Q"]; onActivated: win.close() }
}
