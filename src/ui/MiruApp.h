// App-wide state for QML: what was opened, settings, trash with undo, clipboard, window geometry per screen
#pragma once

#include <QHash>
#include <QObject>
#include <QQmlEngine>
#include <QRect>
#include <QSettings>
#include <QVariantMap>

namespace miru {

struct StartOptions
{
    QString path;           // file or directory from the command line, absolute; empty: none
    QString theme;          // dark | light; empty: the saved one
    bool shooting = false;  // --screenshot-all
    QString shotDataDir;    // fixtures for the shooter
};

class MiruApp : public QObject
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

public:
    explicit MiruApp(const StartOptions &options, QObject *parent = nullptr);

    // The instance main() made; QML gets it through create()
    static void setInstance(MiruApp *app);
    static MiruApp *create(QQmlEngine *, QJSEngine *);

    QString startPath() const { return m_start.path; }
    // viewer (an image) | player (a video) | grid (a directory) | anime (nothing given)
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

    // {name, dir, size, sizeText, modified, exists, isDir, isVideo, isImage}
    Q_INVOKABLE QVariantMap fileInfo(const QString &path) const;
    Q_INVOKABLE QString dirOf(const QString &path) const;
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

signals:
    void settingsChanged();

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

} // namespace miru
