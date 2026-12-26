// "miru" async image provider: image://miru/fit/<id>, tile/<level>/<tx>/<ty>/<id>, thumb/<id>, exif/<id>
#pragma once

#include <QQuickAsyncImageProvider>
#include <QString>

namespace miru {

class ImagePipeline;
class Thumbnailer;

// Path as unpadded base64url of its UTF-8, so no URL escaping can change it
QString encodePathId(const QString &path);
QString decodePathId(QStringView id);

struct ProviderRequest
{
    enum Kind { Invalid, Fit, Tile, Thumb, Exif } kind = Invalid;
    QString path;
    int level = 0;
    int tx = 0;
    int ty = 0;
};

ProviderRequest parseProviderId(const QString &id);

class MiruImageProvider : public QQuickAsyncImageProvider
{
public:
    // Neither is owned; both must outlive the engine the provider is added to
    MiruImageProvider(ImagePipeline *pipeline, Thumbnailer *thumbnailer);

    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &requestedSize) override;

private:
    ImagePipeline *m_pipeline;
    Thumbnailer *m_thumbnailer;
};

} // namespace miru
