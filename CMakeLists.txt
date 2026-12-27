# HX-Miru: image viewer and anime player. mirucore is the core library, hx-miru the Qt Quick app on HX-UI-Qt
cmake_minimum_required(VERSION 3.21)
project(hx-miru VERSION 0.1.0 LANGUAGES CXX
    DESCRIPTION "Image viewer and anime player for KDE")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Concurrent Network Qml Quick OpenGL)
qt_standard_project_setup(REQUIRES 6.8)

find_package(PkgConfig REQUIRED)
pkg_check_modules(MPV REQUIRED IMPORTED_TARGET mpv)
pkg_check_modules(VIPS REQUIRED IMPORTED_TARGET vips)

option(MIRU_BUILD_TESTS "Build the Qt Test suite" ${PROJECT_IS_TOP_LEVEL})
option(MIRU_BUILD_BENCH "Build the decode benchmark" ${PROJECT_IS_TOP_LEVEL})
option(MIRU_BUILD_APP "Build the hx-miru app" ON)

if(MIRU_BUILD_TESTS)
    find_package(Qt6 6.8 REQUIRED COMPONENTS Test)
    enable_testing()
endif()

add_subdirectory(src/core)

if(MIRU_BUILD_APP)
    include(cmake/HxUiQt.cmake)
    add_subdirectory(src/ui)
endif()

if(MIRU_BUILD_TESTS)
    add_subdirectory(tests)
endif()

if(MIRU_BUILD_BENCH)
    add_subdirectory(bench)
endif()
