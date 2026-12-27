// QML registration of the core types and the shared image services
#pragma once

class QQmlEngine;

namespace miru {

class ImagePipeline;
class Thumbnailer;

// HxMiru.Core 1.0: DirModel, MpvItem, Classifier, AnimeLibrary, and singletons MiruImages (ImagePipeline) and
// MiruThumbnails (Thumbnailer). Call after QGuiApplication exists and before loading QML
void registerQmlTypes();

// Adds image://miru/... to engine, fed by the shared pipeline and thumbnailer
void installImageProvider(QQmlEngine *engine);

// Process-wide instances, parented to the application object
ImagePipeline *sharedPipeline();
Thumbnailer *sharedThumbnailer();
class SeekPreview;
SeekPreview *sharedSeekPreview();

} // namespace miru
