# hx-miru: the app. QML module HxMiru.App (qml/), C++ glue in src/ui, core types from mirucore (HxMiru.Core)
qt_add_executable(hx-miru
    ${PROJECT_SOURCE_DIR}/src/main.cpp
    SelfTest.cpp SelfTest.h
    Shooter.cpp Shooter.h
    SwitchBench.cpp SwitchBench.h
    LoadBench.cpp LoadBench.h
    SingleInstance.cpp SingleInstance.h
)

file(GLOB MIRU_QML CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/qml/*.qml ${PROJECT_SOURCE_DIR}/qml/*.js)
list(SORT MIRU_QML)
foreach(f ${MIRU_QML})
    get_filename_component(n ${f} NAME)
    set_source_files_properties(${f} PROPERTIES QT_RESOURCE_ALIAS ${n})
endforeach()

qt_add_qml_module(hx-miru
    URI HxMiru.App
    VERSION 1.0
    QML_FILES ${MIRU_QML}
    SOURCES
        MiruApp.cpp MiruApp.h
        MediaListModel.cpp MediaListModel.h
        AnimeShelf.cpp AnimeShelf.h
)

target_include_directories(hx-miru PRIVATE ${PROJECT_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(hx-miru PRIVATE MIRU_VERSION="${PROJECT_VERSION}")
target_compile_options(hx-miru PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall -Wextra>)
target_link_libraries(hx-miru PRIVATE Miru::Core PkgConfig::MPV Qt6::Network Qt6::Quick Qt6::QuickControls2)
hxui_link(hx-miru)

include(GNUInstallDirs)
install(TARGETS hx-miru RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(DIRECTORY ${PROJECT_SOURCE_DIR}/third_party/shaders/ DESTINATION ${CMAKE_INSTALL_DATADIR}/hx-miru/shaders)
install(DIRECTORY ${PROJECT_SOURCE_DIR}/third_party/sofa/ DESTINATION ${CMAKE_INSTALL_DATADIR}/hx-miru/sofa)
install(FILES ${PROJECT_SOURCE_DIR}/vs/interpolate.vpy DESTINATION ${CMAKE_INSTALL_DATADIR}/hx-miru/vs)
install(FILES ${PROJECT_SOURCE_DIR}/packaging/hx-miru.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES ${PROJECT_SOURCE_DIR}/packaging/hx-miru.svg
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)

if(MIRU_BUILD_TESTS)
    # the app glue without its QML: sources compiled straight into the test
    add_executable(tst_ui tests/tst_ui.cpp MiruApp.cpp MiruApp.h MediaListModel.cpp MediaListModel.h
        AnimeShelf.cpp AnimeShelf.h SingleInstance.cpp SingleInstance.h)
    target_include_directories(tst_ui PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(tst_ui PRIVATE Miru::Core Qt6::Network Qt6::Quick Qt6::Test)
    set_target_properties(tst_ui PROPERTIES AUTOMOC ON)
    add_test(NAME tst_ui COMMAND tst_ui)
    set_tests_properties(tst_ui PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 120)
endif()
