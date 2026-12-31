#include "MpvConfig.h"

#include <QDir>

namespace mitemite {

QString mitemiteStateDir()
{
    QString base = qEnvironmentVariable("XDG_STATE_HOME");
    if (base.isEmpty() || !QDir::isAbsolutePath(base))
        base = QDir::homePath() + QStringLiteral("/.local/state");
    return base + QStringLiteral("/hx-mitemite");
}

QString mitemiteConfigDir()
{
    QString base = qEnvironmentVariable("XDG_CONFIG_HOME");
    if (base.isEmpty() || !QDir::isAbsolutePath(base))
        base = QDir::homePath() + QStringLiteral("/.config");
    return base + QStringLiteral("/hx-mitemite");
}

QList<std::pair<QByteArray, QByteArray>> parseMpvConf(const QString &text)
{
    QList<std::pair<QByteArray, QByteArray>> out;
    for (QString line : text.split(u'\n')) {
        line = line.trimmed();
        if (line.isEmpty() || line.startsWith(u'#'))
            continue;
        const qsizetype eq = line.indexOf(u'=');
        QString key = (eq < 0 ? line : line.left(eq)).trimmed();
        QString value = eq < 0 ? QStringLiteral("yes") : line.mid(eq + 1).trimmed();
        if (key.startsWith(QLatin1String("--")))
            key = key.mid(2);
        if (value.size() >= 2 && (value.front() == u'"' || value.front() == u'\'') && value.back() == value.front())
            value = value.mid(1, value.size() - 2);
        if (!key.isEmpty())
            out.append({key.toUtf8(), value.toUtf8()});
    }
    return out;
}

} // namespace mitemite
