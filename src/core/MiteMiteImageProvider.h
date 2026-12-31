// "mitemite" async image provider: image://mitemite/fit/<id>, tile/<level>/<tx>/<ty>/<id>, thumb/<id>, exif/<id>,
// frame/<milliseconds>/<width>/<id> (seek preview)
#pragma once

#include <QQuickAsyncImageProvider>
#include <QString>

namespace mitemite {

class ImagePipeline;
class Thumbnailer;
class SeekPreview;

// Path as unpadded base64url of its UTF-8, so no URL escaping can change it
QString encodePathId(const QString &path);
QString decodePathId(QStringView id);

struct ProviderRequest
{
    enum Kind { Invalid, Fit, Tile, Thumb, Exif, Frame } kind = Invalid;
    QString path;
    int level = 0;
    int tx = 0;
    int ty = 0;
    double seconds = 0; // Frame
    int width = 0;      // Frame
    bool urgent = false; // Thumb asked as preview/: the viewer's own image, ahead of the grids
};

ProviderRequest parseProviderId(const QString &id);

class MiteMiteImageProvider : public QQuickAsyncImageProvider
{
public:
    // Neither is owned; both must outlive the engine the provider is added to
    MiteMiteImageProvider(ImagePipeline *pipeline, Thumbnailer *thumbnailer, SeekPreview *preview = nullptr);

    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &requestedSize) override;

private:
    ImagePipeline *m_pipeline;
    Thumbnailer *m_thumbnailer;
    SeekPreview *m_preview;
};

} // namespace mitemite
