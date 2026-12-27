#include "MiruTypes.h"

#include "AnimeLibrary.h"
#include "Classifier.h"
#include "DirModel.h"
#include "ImagePipeline.h"
#include "MiruImageProvider.h"
#include "MpvItem.h"
#include "SeekPreview.h"
#include "Thumbnailer.h"

#include <QCoreApplication>
#include <QQmlEngine>

namespace miru {

ImagePipeline *sharedPipeline()
{
    static ImagePipeline *p = new ImagePipeline(QCoreApplication::instance());
    return p;
}

Thumbnailer *sharedThumbnailer()
{
    static Thumbnailer *t = new Thumbnailer(QCoreApplication::instance());
    return t;
}

SeekPreview *sharedSeekPreview()
{
    // joined at exit; the worker only sleeps on a condition while unused
    static SeekPreview preview;
    return &preview;
}

void registerQmlTypes()
{
    constexpr const char *uri = "HxMiru.Core";
    qmlRegisterType<DirModel>(uri, 1, 0, "DirModel");
    qmlRegisterType<MpvItem>(uri, 1, 0, "MpvItem");
    qmlRegisterType<Classifier>(uri, 1, 0, "Classifier");
    qmlRegisterType<AnimeLibrary>(uri, 1, 0, "AnimeLibrary");
    qmlRegisterSingletonInstance(uri, 1, 0, "MiruImages", sharedPipeline());
    qmlRegisterSingletonInstance(uri, 1, 0, "MiruThumbnails", sharedThumbnailer());
}

void installImageProvider(QQmlEngine *engine)
{
    engine->addImageProvider(QStringLiteral("miru"), new MiruImageProvider(sharedPipeline(), sharedThumbnailer(), sharedSeekPreview()));
}

} // namespace miru
