#include "Shooter.h"

#include <QCoreApplication>
#include <QDir>
#include <QImage>
#include <QMouseEvent>
#include <QQuickWindow>
#include <QTimer>
#include <QVariantMap>

#include <algorithm>

namespace mitemite {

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
    // MITEMITE_SHOT_ONLY=player,anime: only the shots whose file name contains one of the words
    const QStringList only = qEnvironmentVariable("MITEMITE_SHOT_ONLY").split(u',', Qt::SkipEmptyParts);
    if (!only.isEmpty())
        m_shots.removeIf([&only](const QVariant &v) {
            const QString f = v.toMap().value(QStringLiteral("file")).toString();
            return std::none_of(only.begin(), only.end(), [&f](const QString &w) { return f.contains(w); });
        });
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
    QEvent leave(QEvent::Leave); // drop the hover a previous hover shot left behind
    QCoreApplication::sendEvent(m_window, &leave);
    QMetaObject::invokeMethod(m_window, "prepareShot", Q_ARG(QVariant, shot));
    // hover shots: after hoverAt ms move the pointer to the window's shotHover point (set by prepareShot)
    if (shot.contains(QStringLiteral("hoverAt")))
        QTimer::singleShot(shot.value(QStringLiteral("hoverAt")).toInt(), this, [this] {
            const QPointF p = m_window->property("shotHover").toPointF();
            if (p.x() < 0)
                return;
            for (const QPointF q : {p - QPointF(6, 0), p}) { // two moves: enter, then a real move
                QMouseEvent move(QEvent::MouseMove, q, m_window->mapToGlobal(q), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
                QCoreApplication::sendEvent(m_window, &move);
            }
        });
    const int wait = shot.value(QStringLiteral("wait"), 900).toInt();
    // a last repaint of the video before the grab: with llvmpipe a grab right after mpv's newest frame can read
    // an FBO that is not drawn yet
    for (const int before : {900, 300})
        QTimer::singleShot(std::max(0, wait - before), this, [this] { QMetaObject::invokeMethod(m_window, "refreshShot"); });
    QTimer::singleShot(wait, this, [this, shot] {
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

} // namespace mitemite
