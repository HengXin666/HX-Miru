// App-wide state for QML: what was opened, settings, trash with undo, clipboard, window geometry per screen
#pragma once

#include <QHash>
#include <QObject>
#include <QQmlEngine>
#include <QRect>
#include <QSettings>
#include <QVariantMap>
#include <QWindow>

namespace mitemite {

struct StartOptions
{
    QString path;           // file or directory from the command line, absolute; empty: none
    QString theme;          // dark | light; empty: the saved one
    bool shooting = false;  // --screenshot-all
    QString shotDataDir;    // fixtures for the shooter
};

class MiteMiteApp : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(App)
    QML_SINGLETON
    Q_PROPERTY(QString startPath READ startPath CONSTANT)
    Q_PROPERTY(QString startMode READ startMode CONSTANT)
    Q_PROPERTY(bool shooting READ shooting CONSTANT)
    Q_PROPERTY(QString shotDataDir READ shotDataDir CONSTANT)
    Q_PROPERTY(QString screenshotDir READ screenshotDir CONSTANT)
    Q_PROPERTY(QString theme READ theme WRITE setTheme NOTIFY settingsChanged)
    Q_PROPERTY(QString animeRoot READ animeRoot WRITE setAnimeRoot NOTIFY settingsChanged)
    Q_PROPERTY(bool wheelNavigates READ wheelNavigates WRITE setWheelNavigates NOTIFY settingsChanged)
    Q_PROPERTY(bool wrapAround READ wrapAround WRITE setWrapAround NOTIFY settingsChanged)
    Q_PROPERTY(bool fitWindowToVideo READ fitWindowToVideo WRITE setFitWindowToVideo NOTIFY settingsChanged)
    Q_PROPERTY(QString homePage READ homePage WRITE setHomePage NOTIFY settingsChanged)
    Q_PROPERTY(QString homeFolder READ homeFolder WRITE setHomeFolder NOTIFY settingsChanged)
    Q_PROPERTY(bool animeEnabled READ animeEnabled WRITE setAnimeEnabled NOTIFY settingsChanged)
    Q_PROPERTY(bool animeReady READ animeReady NOTIFY settingsChanged)

public:
    explicit MiteMiteApp(const StartOptions &options, QObject *parent = nullptr);

    // The instance main() made; QML gets it through create()
    static void setInstance(MiteMiteApp *app);
    static MiteMiteApp *create(QQmlEngine *, QJSEngine *);

    QString startPath() const { return m_start.path; }
    // viewer (an image) | player (a video) | grid (a directory) | homeView() (nothing given)
    QString startMode() const;
    bool shooting() const { return m_start.shooting; }
    QString shotDataDir() const { return m_start.shotDataDir; }
    QString screenshotDir() const;
    QString theme() const;
    void setTheme(const QString &theme);
    // Saved root, else ~/Videos/Anime when it exists, else empty
    QString animeRoot() const;
    void setAnimeRoot(const QString &dir);
    bool wheelNavigates() const;
    void setWheelNavigates(bool on);
    bool wrapAround() const;
    void setWrapAround(bool on);
    // resize the window to each video as it opens, as mpv and IINA do
    bool fitWindowToVideo() const;
    void setFitWindowToVideo(bool on);
    // 主页: folder (default) | recent | anime; where a bare launch and the home button go
    QString homePage() const;
    void setHomePage(const QString &page);
    // The folder 文件夹浏览 opens; empty: the last folder shown
    QString homeFolder() const;
    void setHomeFolder(const QString &dir);
    // 番剧 can be hidden; animeReady: shown and its root is set (saved or ~/Videos/Anime)
    bool animeEnabled() const;
    void setAnimeEnabled(bool on);
    bool animeReady() const;
    // The pane home opens: grid | recent | anime. 番剧 picked but hidden or without a root falls back to grid
    Q_INVOKABLE QString homeView() const;
    // The folder home opens: homeFolder, else the last folder, else Pictures, else $HOME; always an existing dir
    Q_INVOKABLE QString homeDir() const;
    // Remembered for homeDir(); the window calls it on every folder it shows
    Q_INVOKABLE void rememberFolder(const QString &dir);
    // The settings page's groups: every SettingsGroup*.qml of this QML module, as qrc URLs, sorted by name.
    // Adding a group is adding such a file; it carries its own title, icon and order (see SettingsSection.qml)
    Q_INVOKABLE QStringList settingsGroupFiles() const;

    // {name, dir, size, sizeText, modified, exists, isDir, isVideo, isImage}
    Q_INVOKABLE QVariantMap fileInfo(const QString &path) const;
    Q_INVOKABLE QString dirOf(const QString &path) const;
    // The folder above dir; empty at the root
    Q_INVOKABLE QString parentDir(const QString &dir) const;
    // Window geometry for a video of display size `video`: content fit to 90% of the window's screen (see
    // video::fitWindow) plus frameMargin on each side, centred in the screen's available area
    Q_INVOKABLE QRect videoWindowRect(QSize video, QWindow *window, int frameMargin) const;
    // video::zoomAt / panBy over {zoom, panX, panY} maps, for the player's Ctrl+wheel and drag
    Q_INVOKABLE QVariantMap videoZoomAt(const QVariantMap &state, double deltaZoom, QPointF cursor, QSizeF video,
                                        QSizeF view) const;
    Q_INVOKABLE QVariantMap videoPanBy(const QVariantMap &state, QPointF delta, QSizeF video, QSizeF view) const;
    Q_INVOKABLE QString toLocalPath(const QUrl &url) const;
    Q_INVOKABLE QUrl toUrl(const QString &path) const;
    // Moves path to the trash; {ok, token, error}; restore(token) puts it back
    Q_INVOKABLE QVariantMap trash(const QString &path);
    Q_INVOKABLE bool restore(int token);
    // Full image plus its file URL on the clipboard
    Q_INVOKABLE bool copyImage(const QString &path);
    // screenshotDir()/<base>-<time>.png, creating the directory
    Q_INVOKABLE QString newScreenshotPath(const QString &baseName) const;
    Q_INVOKABLE void saveWindowGeometry(const QString &screenKey, const QRect &rect, bool maximized);
    // {x, y, width, height, maximized} or empty
    Q_INVOKABLE QVariantMap windowGeometry(const QString &screenKey) const;
    Q_INVOKABLE QString formatSize(qint64 bytes) const;
    // "anime" under the anime root or a folder named like one (番剧, 001-番, アニメ, anime ...), else "video"
    Q_INVOKABLE QString videoKind(const QString &path) const;
    // The 画质增强 preset last picked for a kind; anime starts on "anime", other videos on "live"
    Q_INVOKABLE QString enhanceFor(const QString &kind) const;
    Q_INVOKABLE void setEnhanceFor(const QString &kind, const QString &preset);
    // The 音效 preset last picked for a kind of video; both kinds start on "off" (原声)
    Q_INVOKABLE QString audioFxFor(const QString &kind) const;
    Q_INVOKABLE void setAudioFxFor(const QString &kind, const QString &preset);
    // The rest of the 画质 popup per video kind: "level" (standard | high) and "interpolation" (off | x2 | display)
    Q_INVOKABLE QString pictureFor(const QString &kind, const QString &setting) const;
    Q_INVOKABLE void setPictureFor(const QString &kind, const QString &setting, const QString &value);

    // Another launch handed this one a file (single instance); token: its XDG activation token, if any
    void handOff(const QString &path, const QString &activationToken);

signals:
    void settingsChanged();
    // path: what to open, empty to only raise the window
    void openRequested(const QString &path);

private:
    struct Trashed
    {
        QString original;
        QString inTrash;
    };

    StartOptions m_start;
    mutable QSettings m_settings;
    QHash<int, Trashed> m_trashed;
    int m_nextToken = 1;
};

} // namespace mitemite
