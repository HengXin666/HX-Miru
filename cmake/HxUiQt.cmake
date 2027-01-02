# HX-UI-Qt pinned by tag (for now the modern-UI commit, see TODO(pin) below). It lives next to HX-MiteMite under the same GitHub owner: the URL comes from this repo's
# origin, so no owner name is written here. CI passes -DHXUI_GIT; a local checkout: -DFETCHCONTENT_SOURCE_DIR_HXUIQT=...
# found here, before HX-UI-Qt, so its targets are not defined twice
find_package(Qt6 6.8 REQUIRED COMPONENTS Network Quick QuickControls2)

set(_hxui_default "")
find_package(Git QUIET)
if(GIT_FOUND)
    execute_process(COMMAND ${GIT_EXECUTABLE} remote get-url origin
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        OUTPUT_VARIABLE _origin OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET RESULT_VARIABLE _rc)
    # the last path segment of origin swapped for HX-UI-Qt, so a clone under this or an earlier repo name works
    if(_rc EQUAL 0 AND _origin MATCHES "[/:][^/:]+$")
        string(REGEX REPLACE "[^/:]+$" "HX-UI-Qt.git" _hxui_default "${_origin}")
    endif()
endif()
set(HXUI_GIT "${_hxui_default}" CACHE STRING "git URL of HX-UI-Qt (default: origin with its repo name -> HX-UI-Qt)")
if(HXUI_GIT STREQUAL "" AND NOT FETCHCONTENT_SOURCE_DIR_HXUIQT)
    message(FATAL_ERROR "cannot derive the HX-UI-Qt URL from git origin; pass -DHXUI_GIT=<url>")
endif()

include(FetchContent)
FetchContent_Declare(HxUiQt
    GIT_REPOSITORY ${HXUI_GIT}
    # TODO(pin): feat/modern-ui (HX-UI-Qt #60, 0.25.0 "modern UI phase 1") until its release tag exists; then the tag
    # and GIT_SHALLOW TRUE again. A bare commit cannot be fetched shallow, so the whole history is cloned meanwhile
    GIT_TAG        f9fa25518d250596bcd6c1f93836908fa0960f3a
    GIT_SHALLOW    FALSE)
FetchContent_MakeAvailable(HxUiQt)
