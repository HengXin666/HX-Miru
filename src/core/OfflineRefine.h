// 离线精修: the player's side of hx-refine (tools/hx-refine), a separate process it never links. Queues the file,
// polls its job, says when the refined video is ready, and touches hx-refine's heartbeat while playing so the runner
// pauses. Every failure (not installed, crashed, bad output) only shows as a state; playback never depends on it
#pragma once

#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QString>
#include <QTimer>
#include <QVariantMap>

namespace mitemite {

class OfflineRefine : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString path READ path WRITE setPath NOTIFY pathChanged)
    Q_PROPERTY(bool playing READ playing WRITE setPlaying NOTIFY playingChanged)
    // the hx-refine executable; found on its own (findProgram), settable for tests
    Q_PROPERTY(QString program READ program WRITE setProgram NOTIFY stateChanged)
    Q_PROPERTY(bool available READ available NOTIFY stateChanged)
    // unavailable | none | queued | running | paused | done | failed | cancelled
    Q_PROPERTY(QString state READ state NOTIFY stateChanged)
    Q_PROPERTY(double progress READ progress NOTIFY stateChanged)
    Q_PROPERTY(QString message READ message NOTIFY stateChanged)
    // the refined file, only while the job is done and the file is there
    Q_PROPERTY(QString finalPath READ finalPath NOTIFY stateChanged)

public:
    explicit OfflineRefine(QObject *parent = nullptr);
    ~OfflineRefine() override;

    QString path() const { return m_path; }
    void setPath(const QString &path);
    bool playing() const { return m_playing; }
    void setPlaying(bool on);
    QString program() const { return m_program; }
    void setProgram(const QString &program);
    bool available() const { return !m_program.isEmpty(); }
    QString state() const { return m_state; }
    double progress() const { return m_progress; }
    QString message() const { return m_message; }
    QString finalPath() const { return m_final; }

    Q_INVOKABLE void enqueue();
    Q_INVOKABLE void refresh();

    // $HX_REFINE, hx-refine on PATH, then the venv tools/hx-refine/install.sh makes; empty when none
    static QString findProgram();
    // $XDG_RUNTIME_DIR/hx-refine/player-playing (hx_refine.pause reads it)
    static QString heartbeatPath();
    // hx-refine's JSON for one job -> {state, progress, message, finalPath}; state "failed" for anything unreadable
    static QVariantMap parseJob(const QByteArray &json);

    // how often the job is polled while it is not finished, and how long one call may take
    static constexpr int kPollMs = 3000;
    static constexpr int kCallTimeoutMs = 15000;
    static constexpr int kHeartbeatMs = 5000;

signals:
    void pathChanged();
    void playingChanged();
    void stateChanged();
    void enqueueFailed(const QString &message);

private:
    enum class Call { Status, Enqueue };
    void call(Call kind, const QStringList &args);
    void finished(Call kind, int exitCode, QProcess::ExitStatus status, const QByteArray &out, const QByteArray &err);
    void apply(const QVariantMap &job);
    void setState(const QString &state, double progress, const QString &message, const QString &final);
    void startRunner();
    void beat();
    void stopBeating();
    bool unfinished() const;

    QString m_path;
    QString m_program;
    bool m_playing = false;
    QString m_state = QStringLiteral("unavailable");
    double m_progress = 0;
    QString m_message;
    QString m_final;
    QPointer<QProcess> m_proc; // one call at a time
    bool m_pendingRefresh = false;
    bool m_kicked = false; // a runner was started for this path's unfinished job
    QTimer m_poll;
    QTimer m_heartbeat;
};

} // namespace mitemite
