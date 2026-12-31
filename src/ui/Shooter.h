// Drives the window through the shots its QML root lists (shotList / prepareShot / finishShot) and saves grabs
#pragma once

#include <QObject>
#include <QVariantList>

class QQuickWindow;

namespace mitemite {

class Shooter : public QObject
{
    Q_OBJECT

public:
    Shooter(QQuickWindow *window, QString dir, QObject *parent = nullptr);
    void start();

signals:
    void finished(int failures);

private:
    void next();

    QQuickWindow *m_window;
    QString m_dir;
    QVariantList m_shots;
    int m_index = 0;
    int m_failures = 0;
};

} // namespace mitemite
