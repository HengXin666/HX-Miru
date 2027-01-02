// What keeps 画质增强 from taking the player down: a check of a shader's passes, and a marker that outlives a crash
#pragma once

#include <QByteArray>
#include <QString>

namespace mitemite::enhance {

// The first pass that writes a video plane (LUMA, CHROMA, ALPHA, RGB, XYZ) back with more components than the plane
// holds, as "<DESC>: <plane> <n> 分量"; empty when every pass fits. vo_gpu packs the planes' components into one vec4
// and aborts the process past 4 (video.c copy_image), so such a chain must not reach mpv
QString planeOverflow(const QByteArray &glsl);

// A marker in the state directory while a newly set chain has not yet drawn for a few seconds. Found at the next
// start with its process gone, the player died on that chain: this version then plays the original until the user
// turns 画质增强 off and on again
class CrashGuard
{
public:
    // stateDir empty: mitemiteStateDir(); version: the build, so a new release tries enhancement again
    explicit CrashGuard(const QString &stateDir = {}, const QString &version = {});

    bool tripped() const { return m_tripped; }
    void arm();    // a new chain was just set
    void disarm(); // it drew, or the player is closing
    void reset();  // the user turned 画质增强 off: the next chain is tried again

private:
    QString m_armed;
    QString m_trippedFile;
    QString m_version;
    bool m_tripped = false;
};

} // namespace mitemite::enhance
