# HX-MiteMite: image viewer and anime player. mitemitecore is the core library, hx-mitemite the Qt Quick app on HX-UI-Qt
cmake_minimum_required(VERSION 3.21)
project(hx-mitemite VERSION 0.2.0 LANGUAGES CXX
    DESCRIPTION "Image viewer and anime player for KDE")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Concurrent Network Qml Quick OpenGL)
qt_standard_project_setup(REQUIRES 6.8)

find_package(PkgConfig REQUIRED)
pkg_check_modules(MPV REQUIRED IMPORTED_TARGET mpv)
pkg_check_modules(VIPS REQUIRED IMPORTED_TARGET vips)

option(MITEMITE_BUILD_TESTS "Build the Qt Test suite" ${PROJECT_IS_TOP_LEVEL})
option(MITEMITE_BUILD_BENCH "Build the decode benchmark" ${PROJECT_IS_TOP_LEVEL})
option(MITEMITE_BUILD_APP "Build the hx-mitemite app" ON)

if(MITEMITE_BUILD_TESTS)
    find_package(Qt6 6.8 REQUIRED COMPONENTS Test)
    enable_testing()
endif()

# mitemitecore links HxUi::UpdateCore (versioned state files); without the app only that library is built
if(NOT MITEMITE_BUILD_APP)
    set(HXUI_UPDATE_CORE_ONLY ON)
endif()
include(cmake/HxUiQt.cmake)
include(cmake/BuildInfo.cmake)
add_subdirectory(src/core)
add_subdirectory(src/desktop)

if(MITEMITE_BUILD_APP)
    add_subdirectory(src/ui)
endif()

if(MITEMITE_BUILD_TESTS)
    add_subdirectory(tests)
endif()

if(MITEMITE_BUILD_BENCH)
    add_subdirectory(bench)
endif()
