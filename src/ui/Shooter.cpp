#include "Shooter.h"

#include <QDir>
#include <QImage>
#include <QQuickWindow>
#include <QTimer>
#include <QVariantMap>

namespace miru {

Shooter::Shooter(QQuickWindow *window, QString dir, QObject *parent)
    : QObject(parent), m_window(window), m_dir(std::move(dir))
{
}

void Shooter::start()
{
    QDir().mkpath(m_dir);
    QVariant list;
    QMetaObject::invokeMethod(m_window, "shotList", Q_RETURN_ARG(QVariant, list));
    m_shots = list.toList();
    QTimer::singleShot(1200, this, &Shooter::next); // first frame, fonts, thumbnails
}

void Shooter::next()
{
    if (m_index >= m_shots.size()) {
        qInfo("[shooter] %d shots, %d failed", int(m_shots.size()), m_failures);
        emit finished(m_failures);
        return;
    }
    const QVariantMap shot = m_shots.at(m_index).toMap();
    QMetaObject::invokeMethod(m_window, "prepareShot", Q_ARG(QVariant, shot));
    QTimer::singleShot(shot.value(QStringLiteral("wait"), 900).toInt(), this, [this, shot] {
        const QImage img = m_window->grabWindow();
        const QString path = m_dir + u'/' + shot.value(QStringLiteral("file")).toString() + QStringLiteral(".png");
        if (img.isNull() || !img.save(path)) {
            ++m_failures;
            qWarning("[shooter] failed: %s", qPrintable(path));
        } else {
            qInfo("[shooter] %s", qPrintable(path));
        }
        QMetaObject::invokeMethod(m_window, "finishShot", Q_ARG(QVariant, shot));
        ++m_index;
        QTimer::singleShot(150, this, &Shooter::next);
    });
}

} // namespace miru
