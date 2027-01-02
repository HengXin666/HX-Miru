#include "OfflineRefine.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcessEnvironment>
#include <QStandardPaths>

namespace mitemite {

namespace {

QString xdg(const char *var, const QString &fallback)
{
    const QString v = qEnvironmentVariable(var);
    return v.isEmpty() ? QDir::homePath() + u'/' + fallback : v;
}

// the child gets the user's environment without what the AppImage's embedded Python may have put there
QProcessEnvironment childEnvironment()
{
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    for (const char *var : {"PYTHONHOME", "PYTHONPATH", "PYTHONNOUSERSITE"})
        env.remove(QString::fromLatin1(var));
    return env;
}

} // namespace

OfflineRefine::OfflineRefine(QObject *parent)
    : QObject(parent)
    , m_program(findProgram())
{
    if (!m_program.isEmpty())
        m_state = QStringLiteral("none");
    m_poll.setInterval(kPollMs);
    connect(&m_poll, &QTimer::timeout, this, &OfflineRefine::refresh);
    m_heartbeat.setInterval(kHeartbeatMs);
    connect(&m_heartbeat, &QTimer::timeout, this, &OfflineRefine::beat);
}

OfflineRefine::~OfflineRefine()
{
    stopBeating();
    if (m_proc) {
        m_proc->disconnect(this);
        m_proc->kill();
        m_proc->waitForFinished(1000);
    }
}

QString OfflineRefine::findProgram()
{
    const QString env = qEnvironmentVariable("HX_REFINE");
    if (!env.isEmpty() && QFileInfo(env).isExecutable())
        return env;
    const QString onPath = QStandardPaths::findExecutable(QStringLiteral("hx-refine"));
    if (!onPath.isEmpty())
        return onPath;
    const QString venv = xdg("XDG_DATA_HOME", QStringLiteral(".local/share")) + QStringLiteral("/hx-refine/venv/bin/hx-refine");
    return QFileInfo(venv).isExecutable() ? venv : QString();
}

QString OfflineRefine::heartbeatPath()
{
    const QString run = qEnvironmentVariable("XDG_RUNTIME_DIR");
    const QString dir = run.isEmpty() ? xdg("XDG_STATE_HOME", QStringLiteral(".local/state")) + QStringLiteral("/hx-refine/run")
                                      : run + QStringLiteral("/hx-refine");
    return dir + QStringLiteral("/player-playing");
}

QVariantMap OfflineRefine::parseJob(const QByteArray &json)
{
    QJsonParseError error{};
    const QJsonDocument doc = QJsonDocument::fromJson(json, &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject())
        return {{QStringLiteral("state"), QStringLiteral("failed")},
                {QStringLiteral("message"), QStringLiteral("hx-refine 的输出读不懂")}};
    const QJsonObject o = doc.object();
    static const QStringList known = {QStringLiteral("none"), QStringLiteral("queued"), QStringLiteral("running"),
                                      QStringLiteral("paused"), QStringLiteral("done"), QStringLiteral("failed"),
                                      QStringLiteral("cancelled")};
    QString state = o.value(QStringLiteral("state")).toString();
    QString message = o.value(QStringLiteral("message")).toString();
    QString final = o.value(QStringLiteral("final_path")).toString();
    if (!known.contains(state)) {
        message = QStringLiteral("未知状态 ") + state;
        state = QStringLiteral("failed");
    }
    if (state == u"done" && (final.isEmpty() || !QFileInfo(final).isFile())) {
        state = QStringLiteral("failed");
        message = QStringLiteral("精修文件不见了");
        final.clear();
    }
    if (state != u"done")
        final.clear();
    return {{QStringLiteral("state"), state},
            {QStringLiteral("progress"), qBound(0.0, o.value(QStringLiteral("progress")).toDouble(), 1.0)},
            {QStringLiteral("message"), message},
            {QStringLiteral("finalPath"), final}};
}

void OfflineRefine::setPath(const QString &path)
{
    if (path == m_path)
        return;
    m_path = path;
    emit pathChanged();
    m_poll.stop();
    m_kicked = false;
    if (available())
        setState(QStringLiteral("none"), 0, {}, {});
    refresh();
}

void OfflineRefine::setProgram(const QString &program)
{
    if (program == m_program)
        return;
    m_program = program;
    setState(available() ? QStringLiteral("none") : QStringLiteral("unavailable"), 0, {}, {});
    refresh();
}

void OfflineRefine::setPlaying(bool on)
{
    if (on == m_playing)
        return;
    m_playing = on;
    emit playingChanged();
    if (on && available()) {
        beat();
        m_heartbeat.start();
    } else {
        stopBeating();
    }
}

void OfflineRefine::beat()
{
    const QString file = heartbeatPath();
    if (!QDir().mkpath(QFileInfo(file).absolutePath()))
        return;
    QFile f(file);
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        f.setFileTime(QDateTime::currentDateTime(), QFileDevice::FileModificationTime);
}

void OfflineRefine::stopBeating()
{
    if (!m_heartbeat.isActive())
        return;
    m_heartbeat.stop();
    QFile::remove(heartbeatPath()); // the runner may go on right away
}

bool OfflineRefine::unfinished() const
{
    return m_state == u"queued" || m_state == u"running" || m_state == u"paused";
}

void OfflineRefine::refresh()
{
    if (!available() || m_path.isEmpty())
        return;
    if (m_proc) {
        m_pendingRefresh = true;
        return;
    }
    call(Call::Status, {QStringLiteral("status"), m_path, QStringLiteral("--json")});
}

void OfflineRefine::enqueue()
{
    if (!available()) {
        emit enqueueFailed(QStringLiteral("没装 hx-refine (tools/hx-refine/install.sh)"));
        return;
    }
    if (m_path.isEmpty())
        return;
    if (QProcess *old = m_proc) {
        // a status call still running: drop its answer, let it end on its own
        old->disconnect(this);
        connect(old, &QProcess::finished, old, &QObject::deleteLater);
        old->kill();
        m_proc = nullptr;
        m_pendingRefresh = false;
    }
    setState(QStringLiteral("queued"), 0, {}, {});
    call(Call::Enqueue, {QStringLiteral("enqueue"), m_path, QStringLiteral("--json")});
}

void OfflineRefine::call(Call kind, const QStringList &args)
{
    auto *p = new QProcess(this);
    m_proc = p;
    p->setProcessEnvironment(childEnvironment());
    const QString forPath = m_path;
    auto *timeout = new QTimer(p);
    timeout->setSingleShot(true);
    connect(timeout, &QTimer::timeout, p, [p] { p->kill(); });
    connect(p, &QProcess::finished, this, [this, p, kind, forPath](int code, QProcess::ExitStatus status) {
        p->deleteLater();
        if (m_proc == p)
            m_proc = nullptr;
        if (forPath == m_path)
            finished(kind, code, status, p->readAllStandardOutput(), p->readAllStandardError());
        if (m_pendingRefresh) {
            m_pendingRefresh = false;
            refresh();
        }
    });
    connect(p, &QProcess::errorOccurred, this, [this, p, kind, forPath](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart)
            return; // the rest end in finished()
        p->deleteLater();
        if (m_proc == p)
            m_proc = nullptr;
        if (forPath == m_path)
            finished(kind, -1, QProcess::CrashExit, {}, QByteArrayLiteral("hx-refine 启动不了"));
    });
    timeout->start(kCallTimeoutMs);
    p->start(m_program, args);
}

void OfflineRefine::finished(Call kind, int exitCode, QProcess::ExitStatus status, const QByteArray &out,
                             const QByteArray &err)
{
    if (status != QProcess::NormalExit || exitCode != 0) {
        const QString why = QString::fromUtf8(err).trimmed().section(u'\n', -1);
        setState(QStringLiteral("failed"), 0, why.isEmpty() ? QStringLiteral("hx-refine 出错") : why, {});
        if (kind == Call::Enqueue)
            emit enqueueFailed(m_message);
        return;
    }
    apply(parseJob(out));
    // a job left queued or paused (the runner stopped, the machine restarted) goes on once per file opened
    if (unfinished() && (kind == Call::Enqueue || !m_kicked)) {
        m_kicked = true;
        startRunner();
    }
}

void OfflineRefine::apply(const QVariantMap &job)
{
    setState(job.value(QStringLiteral("state")).toString(), job.value(QStringLiteral("progress")).toDouble(),
             job.value(QStringLiteral("message")).toString(), job.value(QStringLiteral("finalPath")).toString());
    if (unfinished())
        m_poll.start();
    else
        m_poll.stop();
}

void OfflineRefine::setState(const QString &state, double progress, const QString &message, const QString &final)
{
    if (state == m_state && qFuzzyCompare(progress + 1, m_progress + 1) && message == m_message && final == m_final)
        return;
    m_state = state;
    m_progress = progress;
    m_message = message;
    m_final = final;
    emit stateChanged();
}

void OfflineRefine::startRunner()
{
    // one runner works the whole queue (it holds a lock, so a second start just exits); low priority, and it waits
    // out a pause instead of exiting
    QProcess runner;
    runner.setProcessEnvironment(childEnvironment());
    const QString nice = QStandardPaths::findExecutable(QStringLiteral("nice"));
    if (nice.isEmpty()) {
        runner.setProgram(m_program);
        runner.setArguments({QStringLiteral("run"), QStringLiteral("--wait")});
    } else {
        runner.setProgram(nice);
        runner.setArguments({QStringLiteral("-n"), QStringLiteral("19"), m_program, QStringLiteral("run"), QStringLiteral("--wait")});
    }
    runner.setStandardOutputFile(QProcess::nullDevice());
    runner.setStandardErrorFile(QProcess::nullDevice());
    runner.startDetached();
}

} // namespace mitemite
