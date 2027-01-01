// QML registration of the core types and the shared image services
#pragma once

class QQmlEngine;

namespace mitemite {

class ImagePipeline;
class Thumbnailer;

// HxMiteMite.Core 1.0: DirModel, MpvItem, Classifier, AnimeLibrary, SkipPlanner, and singletons MiteMiteImages
// (ImagePipeline), MiteMiteThumbnails (Thumbnailer), ChapterNav and SkipStore. Call after QGuiApplication exists and
// before loading QML
void registerQmlTypes();

// Adds image://mitemite/... to engine, fed by the shared pipeline and thumbnailer
void installImageProvider(QQmlEngine *engine);

// Process-wide instances, parented to the application object
ImagePipeline *sharedPipeline();
Thumbnailer *sharedThumbnailer();
class SeekPreview;
SeekPreview *sharedSeekPreview();

} // namespace mitemite
