# mirucore: models, image pipeline, thumbnails, libmpv item, classifier and anime progress
add_library(mirucore STATIC
    AudioEffect.cpp AudioEffect.h
    AnimeLibrary.cpp AnimeLibrary.h
    ByteLruCache.h
    Classifier.cpp Classifier.h
    DirModel.cpp DirModel.h
    DirScan.cpp DirScan.h
    EpisodeParser.cpp EpisodeParser.h
    ImageDecoder.cpp ImageDecoder.h
    ImageMeta.cpp ImageMeta.h
    ImagePipeline.cpp ImagePipeline.h
    Interpolation.cpp Interpolation.h
    MediaTypes.cpp MediaTypes.h
    MiruImageProvider.cpp MiruImageProvider.h
    MiruTypes.cpp MiruTypes.h
    MpvConfig.cpp MpvConfig.h
    MpvCore.cpp MpvCore.h MpvCoreFilters.cpp
    MpvFrameGrab.cpp MpvFrameGrab.h
    MpvItem.cpp MpvItem.h
    MpvNode.cpp MpvNode.h
    NaturalSort.cpp NaturalSort.h
    ProgressStore.cpp ProgressStore.h
    SeekPreview.cpp SeekPreview.h
    Thumbnailer.cpp Thumbnailer.h
    ThumbnailPaths.cpp ThumbnailPaths.h
    VideoEnhance.cpp VideoEnhance.h
    VideoGeometry.cpp VideoGeometry.h
    VipsInclude.h
)
add_library(Miru::Core ALIAS mirucore)

target_include_directories(mirucore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(mirucore PRIVATE MIRU_SOURCE_SHADER_DIR="${PROJECT_SOURCE_DIR}/third_party/shaders"
    MIRU_SOURCE_SOFA_DIR="${PROJECT_SOURCE_DIR}/third_party/sofa")
target_link_libraries(mirucore
    PUBLIC Qt6::Core Qt6::Gui Qt6::Concurrent Qt6::Qml Qt6::Quick Qt6::OpenGL
    PRIVATE PkgConfig::MPV PkgConfig::VIPS ${CMAKE_DL_LIBS})
set_target_properties(mirucore PROPERTIES AUTOMOC ON POSITION_INDEPENDENT_CODE ON)
target_compile_options(mirucore PRIVATE
    $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall -Wextra -Wpedantic>)
