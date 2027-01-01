#include "PlaybackError.h"

#include <mpv/client.h>

namespace mitemite {

QVariantMap PlaybackError::toMap() const
{
    if (isEmpty())
        return {};
    return {{QStringLiteral("title"), title}, {QStringLiteral("hint"), hint}, {QStringLiteral("detail"), detail}};
}

PlaybackError describePlaybackError(int mpvError, const QString &log)
{
    PlaybackError e;
    e.detail = QString::fromUtf8(mpv_error_string(mpvError));
    if (!log.isEmpty())
        e.detail += QStringLiteral("\n") + log;
    // the OS error in the log is more precise than "loading failed"
    if (log.contains(QLatin1String("No such file or directory"))) {
        e.title = QStringLiteral("找不到这个文件");
        e.hint = QStringLiteral("它可能被移动, 改名或删除了");
        return e;
    }
    if (log.contains(QLatin1String("Permission denied"))) {
        e.title = QStringLiteral("没有权限读取这个文件");
        e.hint = QStringLiteral("检查文件的权限, 或它所在的磁盘是否挂载为可读");
        return e;
    }
    switch (mpvError) {
    case MPV_ERROR_UNKNOWN_FORMAT:
        e.title = QStringLiteral("无法识别的文件格式");
        e.hint = QStringLiteral("文件可能已损坏, 没下载完, 或者其实不是视频");
        break;
    case MPV_ERROR_LOADING_FAILED:
        e.title = QStringLiteral("文件打不开");
        e.hint = QStringLiteral("文件可能已损坏或没下载完整");
        break;
    case MPV_ERROR_NOTHING_TO_PLAY:
        e.title = QStringLiteral("没有能播放的画面或声音");
        e.hint = QStringLiteral("文件可能已损坏, 或用了不支持的编码");
        break;
    case MPV_ERROR_AO_INIT_FAILED:
        e.title = QStringLiteral("没有可用的音频输出");
        e.hint = QStringLiteral("检查声音设备, 或 PipeWire / PulseAudio 是否在运行");
        break;
    case MPV_ERROR_VO_INIT_FAILED:
        e.title = QStringLiteral("无法显示画面");
        e.hint = QStringLiteral("显卡驱动或 OpenGL 出了问题, 可以在设置里把硬件解码改成兼容或关闭再试");
        break;
    case MPV_ERROR_UNSUPPORTED:
        e.title = QStringLiteral("不支持的格式或编码");
        e.hint = QStringLiteral("可以换一个版本的文件试试");
        break;
    default:
        e.title = QStringLiteral("播放出错");
        e.hint = QStringLiteral("详情里是播放器给出的原因");
        break;
    }
    return e;
}

} // namespace mitemite
