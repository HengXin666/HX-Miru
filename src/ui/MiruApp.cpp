#include "MiruApp.h"

#include "MediaTypes.h"

#include <QClipboard>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImageReader>
#include <QLocale>
#include <QMimeData>
#include <QStandardPaths>
#include <QUrl>

namespace miru {
namespace {

MiruApp *g_instance = nullptr;

QString settingsKey(const QString &screenKey)
{
    QString k = screenKey;
    k.replace(u'/', u'_').replace(u'\\', u'_');
    return QStringLiteral("window/") + k;
}

} // namespace

MiruApp::MiruApp(const StartOptions &options, QObject *parent)
    : QObject(parent), m_start(options),
      // the shooter must not read or write the user's settings
      m_settings(options.shooting ? QDir::temp().filePath(QStringLiteral("hx-miru-shooter.ini"))
                                  : QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) +
                                        QStringLiteral("/hx-miru.ini"),
                 QSettings::IniFormat)
{
    if (options.shooting)
        m_settings.clear();
    if (!options.theme.isEmpty())
        m_settings.setValue(QStringLiteral("theme"), options.theme);
}

void MiruApp::setInstance(MiruApp *app)
{
    g_instance = app;
}

MiruApp *MiruApp::create(QQmlEngine *, QJSEngine *)
{
    QQmlEngine::setObjectOwnership(g_instance, QQmlEngine::CppOwnership);
    return g_instance;
}

QString MiruApp::startMode() const
{
    if (m_start.path.isEmpty())
        return QStringLiteral("anime");
    const QFileInfo fi(m_start.path);
    if (fi.isDir())
        return QStringLiteral("grid");
    return kindOf(m_start.path) == MediaKind::Video ? QStringLiteral("player") : QStringLiteral("viewer");
}

QString MiruApp::screenshotDir() const
{
    const QString pics = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    return QDir(pics.isEmpty() ? QDir::homePath() : pics).filePath(QStringLiteral("HX-Miru"));
}

QString MiruApp::theme() const
{
    return m_settings.value(QStringLiteral("theme"), QStringLiteral("dark")).toString();
}

void MiruApp::setTheme(const QString &theme)
{
    if (theme == this->theme())
        return;
    m_settings.setValue(QStringLiteral("theme"), theme);
    emit settingsChanged();
}

QString MiruApp::animeRoot() const
{
    const QString saved = m_settings.value(QStringLiteral("animeRoot")).toString();
    if (!saved.isEmpty())
        return saved;
    const QString videos = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
    const QString def = QDir(videos.isEmpty() ? QDir::home().filePath(QStringLiteral("Videos")) : videos)
                            .filePath(QStringLiteral("Anime"));
    return QFileInfo(def).isDir() ? def : QString();
}

void MiruApp::setAnimeRoot(const QString &dir)
{
    m_settings.setValue(QStringLiteral("animeRoot"), dir);
    emit settingsChanged();
}

bool MiruApp::wheelNavigates() const
{
    return m_settings.value(QStringLiteral("wheelNavigates"), false).toBool();
}

void MiruApp::setWheelNavigates(bool on)
{
    m_settings.setValue(QStringLiteral("wheelNavigates"), on);
    emit settingsChanged();
}

bool MiruApp::wrapAround() const
{
    return m_settings.value(QStringLiteral("wrapAround"), false).toBool();
}

void MiruApp::setWrapAround(bool on)
{
    m_settings.setValue(QStringLiteral("wrapAround"), on);
    emit settingsChanged();
}

QVariantMap MiruApp::fileInfo(const QString &path) const
{
    const QFileInfo fi(path);
    const MediaKind kind = fi.isFile() ? kindBySuffix(fi.fileName()) : MediaKind::Other;
    return {{QStringLiteral("name"), fi.fileName()},
            {QStringLiteral("dir"), fi.absolutePath()},
            {QStringLiteral("size"), fi.size()},
            {QStringLiteral("sizeText"), formatSize(fi.size())},
            {QStringLiteral("modified"), QLocale().toString(fi.lastModified(), QStringLiteral("yyyy-MM-dd HH:mm"))},
            {QStringLiteral("exists"), fi.exists()},
            {QStringLiteral("isDir"), fi.isDir()},
            {QStringLiteral("isVideo"), kind == MediaKind::Video},
            {QStringLiteral("isImage"), kind == MediaKind::Image}};
}

QString MiruApp::dirOf(const QString &path) const
{
    const QFileInfo fi(path);
    return fi.isDir() ? fi.absoluteFilePath() : fi.absolutePath();
}

QString MiruApp::toLocalPath(const QUrl &url) const
{
    return url.isLocalFile() ? url.toLocalFile() : url.toString();
}

QUrl MiruApp::toUrl(const QString &path) const
{
    return QUrl::fromLocalFile(path);
}

QVariantMap MiruApp::trash(const QString &path)
{
    QFile f(path);
    if (!f.moveToTrash())
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), f.errorString()}};
    const int token = m_nextToken++;
    m_trashed.insert(token, {QFileInfo(path).absoluteFilePath(), f.fileName()});
    return {{QStringLiteral("ok"), true}, {QStringLiteral("token"), token}};
}

bool MiruApp::restore(int token)
{
    const auto it = m_trashed.constFind(token);
    if (it == m_trashed.constEnd() || QFileInfo::exists(it->original))
        return false;
    if (!QFile::rename(it->inTrash, it->original))
        return false;
    // freedesktop trash: files/<name> has info/<name>.trashinfo beside it
    const QFileInfo inTrash(it->inTrash);
    QFile::remove(inTrash.dir().absoluteFilePath(QStringLiteral("../info/") + inTrash.fileName() +
                                                 QStringLiteral(".trashinfo")));
    m_trashed.erase(it);
    return true;
}

bool MiruApp::copyImage(const QString &path)
{
    QImageReader reader(path);
    reader.setAutoTransform(true);
    const QImage img = reader.read();
    auto *mime = new QMimeData;
    if (!img.isNull())
        mime->setImageData(img);
    mime->setUrls({QUrl::fromLocalFile(path)});
    QGuiApplication::clipboard()->setMimeData(mime);
    return !img.isNull();
}

QString MiruApp::newScreenshotPath(const QString &baseName) const
{
    const QDir dir(screenshotDir());
    dir.mkpath(QStringLiteral("."));
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss-zzz"));
    QString base = QFileInfo(baseName).completeBaseName();
    if (base.isEmpty())
        base = QStringLiteral("shot");
    return dir.filePath(base + u'-' + stamp + QStringLiteral(".png"));
}

void MiruApp::saveWindowGeometry(const QString &screenKey, const QRect &rect, bool maximized)
{
    m_settings.setValue(settingsKey(screenKey) + QStringLiteral("/rect"), rect);
    m_settings.setValue(settingsKey(screenKey) + QStringLiteral("/maximized"), maximized);
}

QVariantMap MiruApp::windowGeometry(const QString &screenKey) const
{
    const QRect r = m_settings.value(settingsKey(screenKey) + QStringLiteral("/rect")).toRect();
    if (!r.isValid())
        return {};
    return {{QStringLiteral("x"), r.x()},
            {QStringLiteral("y"), r.y()},
            {QStringLiteral("width"), r.width()},
            {QStringLiteral("height"), r.height()},
            {QStringLiteral("maximized"), m_settings.value(settingsKey(screenKey) + QStringLiteral("/maximized"))}};
}

QString MiruApp::formatSize(qint64 bytes) const
{
    return QLocale::c().formattedDataSize(bytes, 1, QLocale::DataSizeTraditionalFormat);
}

} // namespace miru
