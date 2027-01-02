#include "EnhanceGuard.h"

#include "MpvConfig.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

#include <optional>

namespace mitemite::enhance {
namespace {

// Components a plane keeps after the hook: the planes are packed into one vec4, alpha and chroma beside luma
std::optional<int> planeCapacity(const QByteArray &name)
{
    if (name == "LUMA" || name == "ALPHA")
        return 1;
    if (name == "CHROMA")
        return 2;
    if (name == "RGB" || name == "XYZ")
        return 3;
    return std::nullopt;
}

struct Pass
{
    QByteArray desc;
    QList<QByteArray> hooks;
    QByteArray save;
    int components = 0; // 0: the hooked texture's own
};

QString check(const Pass &p)
{
    for (const QByteArray &hook : p.hooks) {
        const auto capacity = planeCapacity(hook);
        const bool writesBack = p.save.isEmpty() || p.save == hook;
        if (capacity && writesBack && p.components > *capacity)
            return QStringLiteral("%1: %2 %3 分量")
                .arg(QString::fromUtf8(p.desc.isEmpty() ? QByteArray("?") : p.desc), QString::fromLatin1(hook))
                .arg(p.components);
    }
    return {};
}

QByteArray readAll(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

bool write(const QString &path, const QByteArray &text)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(text) == text.size() && f.commit();
}

bool alive(qint64 pid)
{
    return pid > 0 && pid != QCoreApplication::applicationPid() && QFileInfo::exists(QStringLiteral("/proc/%1").arg(pid));
}

} // namespace

QString planeOverflow(const QByteArray &glsl)
{
    Pass pass;
    bool inHeader = false;
    for (QByteArray line : glsl.split('\n')) {
        line = line.trimmed();
        if (!line.startsWith("//!")) {
            inHeader = false;
            continue;
        }
        if (!inHeader) { // a new block of //! lines starts the next pass
            if (const QString bad = check(pass); !bad.isEmpty())
                return bad;
            pass = {};
            inHeader = true;
        }
        const int space = line.indexOf(' ');
        const QByteArray key = line.mid(3, space < 0 ? -1 : space - 3);
        const QByteArray arg = space < 0 ? QByteArray() : line.mid(space + 1).trimmed();
        if (key == "DESC")
            pass.desc = arg;
        else if (key == "HOOK")
            pass.hooks << arg;
        else if (key == "SAVE")
            pass.save = arg;
        else if (key == "COMPONENTS")
            pass.components = arg.toInt();
    }
    return check(pass);
}

CrashGuard::CrashGuard(const QString &stateDir, const QString &version)
    : m_version(version.isEmpty() ? QCoreApplication::applicationVersion() : version)
{
    const QString dir = stateDir.isEmpty() ? mitemiteStateDir() : stateDir;
    m_armed = dir + QStringLiteral("/enhance-armed");
    m_trippedFile = dir + QStringLiteral("/enhance-crashed");
    // "<pid>": the process that set a chain and had not drawn it yet. Still running, it is another player window
    if (QFileInfo::exists(m_armed)) {
        const qint64 pid = readAll(m_armed).trimmed().toLongLong();
        if (!alive(pid)) {
            write(m_trippedFile, m_version.toUtf8());
            QFile::remove(m_armed);
        }
    }
    m_tripped = QFileInfo::exists(m_trippedFile) && readAll(m_trippedFile).trimmed() == m_version.toUtf8();
}

void CrashGuard::arm()
{
    write(m_armed, QByteArray::number(QCoreApplication::applicationPid()));
}

void CrashGuard::disarm()
{
    if (readAll(m_armed).trimmed().toLongLong() == QCoreApplication::applicationPid())
        QFile::remove(m_armed);
}

void CrashGuard::reset()
{
    m_tripped = false;
    QFile::remove(m_trippedFile);
}

} // namespace mitemite::enhance
