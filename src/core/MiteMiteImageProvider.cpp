#include "MiteMiteImageProvider.h"

#include "ImageMeta.h"
#include "ImagePipeline.h"
#include "SeekPreview.h"
#include "Thumbnailer.h"

#include <QMutex>
#include <QQuickTextureFactory>

#include <atomic>

namespace mitemite {

QString encodePathId(const QString &path)
{
    return QString::fromLatin1(path.toUtf8().toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
}

QString decodePathId(QStringView id)
{
    const auto r = QByteArray::fromBase64Encoding(id.toLatin1(), QByteArray::Base64UrlEncoding |
                                                                     QByteArray::AbortOnBase64DecodingErrors);
    return r ? QString::fromUtf8(*r) : QString();
}

ProviderRequest parseProviderId(const QString &raw)
{
    // Strip a query or fragment a caller may append to force a reload
    const QString id = raw.section(u'?', 0, 0).section(u'#', 0, 0);
    const QStringList parts = id.split(u'/');
    ProviderRequest r;
    if (parts.size() == 2 && (parts[0] == u"fit" || parts[0] == u"thumb" || parts[0] == u"preview" || parts[0] == u"exif")) {
        r.kind = parts[0] == u"fit"   ? ProviderRequest::Fit
                 : parts[0] == u"exif" ? ProviderRequest::Exif
                                       : ProviderRequest::Thumb;
        r.urgent = parts[0] == u"preview";
        r.path = decodePathId(parts[1]);
    } else if (parts.size() == 5 && parts[0] == u"tile") {
        bool ok[3] = {};
        r.level = parts[1].toInt(&ok[0]);
        r.tx = parts[2].toInt(&ok[1]);
        r.ty = parts[3].toInt(&ok[2]);
        r.path = decodePathId(parts[4]);
        if (ok[0] && ok[1] && ok[2] && r.level >= 0 && r.level <= 8 && r.tx >= 0 && r.ty >= 0)
            r.kind = ProviderRequest::Tile;
    } else if (parts.size() == 4 && parts[0] == u"frame") {
        bool ok[2] = {};
        const qint64 ms = parts[1].toLongLong(&ok[0]);
        r.width = parts[2].toInt(&ok[1]);
        r.seconds = double(ms) / 1000.0;
        r.path = decodePathId(parts[3]);
        if (ok[0] && ok[1] && ms >= 0 && r.width > 0)
            r.kind = ProviderRequest::Frame;
    }
    if (r.path.isEmpty())
        r.kind = ProviderRequest::Invalid;
    return r;
}

namespace {

class Response : public QQuickImageResponse
{
public:
    // Called from a worker thread or inline; finished() is queued so it never fires before Qt connects to it
    void complete(const QImage &image, const QString &error)
    {
        {
            QMutexLocker lock(&m_mutex);
            m_image = image;
            m_error = error;
        }
        finish();
    }

    void setTicket(TicketPtr ticket) { m_ticket = std::move(ticket); }

    QQuickTextureFactory *textureFactory() const override
    {
        QMutexLocker lock(&m_mutex);
        return QQuickTextureFactory::textureFactoryForImage(m_image);
    }

    QString errorString() const override
    {
        QMutexLocker lock(&m_mutex);
        return m_error;
    }

    // Qt waits for finished() after cancel() before it lets the response go
    void cancel() override
    {
        if (m_ticket)
            m_ticket->cancel();
        finish();
    }

    ~Response() override
    {
        if (m_ticket)
            m_ticket->cancel();
    }

private:
    void finish()
    {
        if (!m_finished.exchange(true))
            QMetaObject::invokeMethod(this, &QQuickImageResponse::finished, Qt::QueuedConnection);
    }

    std::atomic_bool m_finished{false};
    mutable QMutex m_mutex;
    QImage m_image;
    QString m_error;
    TicketPtr m_ticket;
};

} // namespace

MiteMiteImageProvider::MiteMiteImageProvider(ImagePipeline *pipeline, Thumbnailer *thumbnailer, SeekPreview *preview)
    : m_pipeline(pipeline), m_thumbnailer(thumbnailer), m_preview(preview)
{
}

QQuickImageResponse *MiteMiteImageProvider::requestImageResponse(const QString &id, const QSize &requestedSize)
{
    auto *response = new Response;
    const ProviderRequest req = parseProviderId(id);
    // The ticket is cancelled in ~Response, so the callback never sees a deleted response
    auto done = [response](const QImage &img, const QString &err) { response->complete(img, err); };
    switch (req.kind) {
    case ProviderRequest::Fit: response->setTicket(m_pipeline->requestFit(req.path, requestedSize, done)); break;
    case ProviderRequest::Tile:
        response->setTicket(m_pipeline->requestTile(req.path, req.level, req.tx, req.ty, done));
        break;
    case ProviderRequest::Exif: {
        // a header read; the provider runs on Qt's image reader thread
        const QImage thumb = decoder::exifThumbnail(req.path);
        response->complete(thumb, thumb.isNull() ? QStringLiteral("no EXIF thumbnail") : QString());
        break;
    }
    case ProviderRequest::Frame:
        if (m_preview) {
            response->setTicket(m_preview->request(req.path, req.seconds, req.width, done));
            break;
        }
        response->complete({}, QStringLiteral("no seek preview"));
        break;
    case ProviderRequest::Thumb:
        if (m_thumbnailer) {
            response->setTicket(m_thumbnailer->request(req.path, requestedSize, done, req.urgent));
            break;
        }
        [[fallthrough]];
    default: response->complete({}, QStringLiteral("bad image id: ") + id);
    }
    return response;
}

} // namespace mitemite
