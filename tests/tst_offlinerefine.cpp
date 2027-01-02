// OfflineRefine: the player's side of hx-refine, against a fake hx-refine script; every failure is a state, never a crash
#include "OfflineRefine.h"

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

using mitemite::OfflineRefine;

class TstOfflineRefine : public QObject
{
    Q_OBJECT

    QTemporaryDir m_dir;
    QString m_fake;
    QString m_status;
    QString m_video;

    void setStatus(const QByteArray &json)
    {
        QFile f(m_status);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write(json);
    }

private slots:
    void initTestCase()
    {
        QVERIFY(m_dir.isValid());
        qputenv("XDG_RUNTIME_DIR", m_dir.filePath(QStringLiteral("run")).toUtf8());
        qputenv("XDG_DATA_HOME", m_dir.filePath(QStringLiteral("data")).toUtf8());
        qputenv("HX_REFINE", QByteArray());
        m_status = m_dir.filePath(QStringLiteral("status.json"));
        m_video = m_dir.filePath(QStringLiteral("v.mp4"));
        QFile(m_video).open(QIODevice::WriteOnly);
        m_fake = m_dir.filePath(QStringLiteral("hx-refine"));
        QFile f(m_fake);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("#!/bin/sh\n"
                "echo \"$*\" >> \"$(dirname \"$0\")/calls.log\"\n"
                "case \"$1\" in\n"
                "  enqueue) echo '{\"state\": \"queued\", \"progress\": 0}' ;;\n"
                "  status) cat \"$(dirname \"$0\")/status.json\" ;;\n"
                "  run) exit 0 ;;\n"
                "esac\n");
        f.close();
        QVERIFY(QFile::setPermissions(m_fake, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
    }

    void parseJob()
    {
        QCOMPARE(OfflineRefine::parseJob("not json").value("state").toString(), QStringLiteral("failed"));
        QCOMPARE(OfflineRefine::parseJob(R"({"state":"weird"})").value("state").toString(), QStringLiteral("failed"));
        const QVariantMap gone = OfflineRefine::parseJob(R"({"state":"done","final_path":"/no/such/final.mkv"})");
        QCOMPARE(gone.value("state").toString(), QStringLiteral("failed"));
        QVERIFY(gone.value("finalPath").toString().isEmpty());
        const QVariantMap run = OfflineRefine::parseJob(R"({"state":"running","progress":1.7,"final_path":"/x"})");
        QCOMPARE(run.value("progress").toDouble(), 1.0);
        QVERIFY(run.value("finalPath").toString().isEmpty());
        const QVariantMap done =
            OfflineRefine::parseJob(QStringLiteral(R"({"state":"done","progress":1,"final_path":"%1"})").arg(m_video).toUtf8());
        QCOMPARE(done.value("finalPath").toString(), m_video);
    }

    void notInstalledIsAState()
    {
        OfflineRefine r;
        r.setProgram({});
        QCOMPARE(r.state(), QStringLiteral("unavailable"));
        QSignalSpy failed(&r, &OfflineRefine::enqueueFailed);
        r.setPath(m_video);
        r.enqueue();
        QCOMPARE(failed.size(), 1);
        r.setPlaying(true);
        QVERIFY(!QFile::exists(OfflineRefine::heartbeatPath()));
    }

    void statusThenReady()
    {
        setStatus(QStringLiteral(R"({"state":"done","progress":1,"final_path":"%1"})").arg(m_video).toUtf8());
        OfflineRefine r;
        r.setProgram(m_fake);
        r.setPath(m_video);
        QTRY_COMPARE(r.state(), QStringLiteral("done"));
        QCOMPARE(r.finalPath(), m_video);
    }

    void enqueuePollsUntilDone()
    {
        setStatus(R"({"state":"running","progress":0.5})");
        OfflineRefine r;
        r.setProgram(m_fake);
        r.setPath(m_video);
        QTRY_COMPARE(r.state(), QStringLiteral("running"));
        r.enqueue();
        QTRY_COMPARE_WITH_TIMEOUT(r.progress(), 0.5, 5000);
        setStatus(QStringLiteral(R"({"state":"done","progress":1,"final_path":"%1"})").arg(m_video).toUtf8());
        QTRY_COMPARE_WITH_TIMEOUT(r.state(), QStringLiteral("done"), OfflineRefine::kPollMs * 3);
        QTRY_VERIFY(QFile(m_dir.filePath(QStringLiteral("calls.log"))).size() > 0);
        QFile log(m_dir.filePath(QStringLiteral("calls.log")));
        QVERIFY(log.open(QIODevice::ReadOnly));
        const QByteArray calls = log.readAll();
        QVERIFY(calls.contains("enqueue " + m_video.toUtf8() + " --json"));
        QVERIFY(calls.contains("run --wait"));
    }

    void brokenProgramIsAState()
    {
        const QString bad = m_dir.filePath(QStringLiteral("bad"));
        QFile f(bad);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("#!/bin/sh\necho 'hx-refine: boom' >&2\nexit 1\n");
        f.close();
        QVERIFY(QFile::setPermissions(bad, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        OfflineRefine r;
        r.setProgram(bad);
        QSignalSpy failed(&r, &OfflineRefine::enqueueFailed);
        r.setPath(m_video);
        r.enqueue();
        QTRY_COMPARE(failed.size(), 1);
        QCOMPARE(r.state(), QStringLiteral("failed"));
        QCOMPARE(r.message(), QStringLiteral("hx-refine: boom"));

        OfflineRefine missing;
        missing.setProgram(m_dir.filePath(QStringLiteral("no-such-program")));
        missing.setPath(m_video);
        QTRY_COMPARE(missing.state(), QStringLiteral("failed"));
        QVERIFY(missing.finalPath().isEmpty());
    }

    void heartbeatFollowsPlaying()
    {
        OfflineRefine r;
        r.setProgram(m_fake);
        r.setPlaying(true);
        QVERIFY(QFile::exists(OfflineRefine::heartbeatPath()));
        r.setPlaying(false);
        QVERIFY(!QFile::exists(OfflineRefine::heartbeatPath()));
        r.setPlaying(true);
    }

    void heartbeatGoneWithThePlayer() { QVERIFY(!QFile::exists(OfflineRefine::heartbeatPath())); }
};

QTEST_GUILESS_MAIN(TstOfflineRefine)
#include "tst_offlinerefine.moc"
