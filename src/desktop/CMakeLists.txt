# mitemitedesktop: HX-MiteMite on the session bus (MPRIS2, org.hx.MiteMite1), idle inhibition while playing and the
# quit signals; all of it reads and drives one MediaSession (docs/desktop-integration.md)
find_package(Qt6 6.8 REQUIRED COMPONENTS DBus)

add_library(mitemitedesktop STATIC
    ControlBus.cpp ControlBus.h
    DesktopBus.cpp DesktopBus.h
    IdleInhibitor.cpp IdleInhibitor.h
    MediaSession.cpp MediaSession.h
    Mpris.cpp Mpris.h
    MprisAdaptors.cpp MprisAdaptors.h
    QuitGuard.cpp QuitGuard.h
)
add_library(MiteMite::Desktop ALIAS mitemitedesktop)
target_include_directories(mitemitedesktop PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(mitemitedesktop PUBLIC MiteMite::Core Qt6::DBus Qt6::Gui Qt6::Concurrent)
set_target_properties(mitemitedesktop PROPERTIES AUTOMOC ON POSITION_INDEPENDENT_CODE ON)
target_compile_options(mitemitedesktop PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall -Wextra -Wpedantic>)

if(MITEMITE_BUILD_TESTS)
    # every bus test gets a private session bus from dbus-run-session; without it they are skipped, not faked
    find_program(MITEMITE_DBUS_RUN_SESSION dbus-run-session)

    add_executable(tst_desktop ${PROJECT_SOURCE_DIR}/tests/tst_desktop.cpp ${PROJECT_SOURCE_DIR}/tests/testutil.h)
    target_link_libraries(tst_desktop PRIVATE mitemitedesktop Qt6::Test)
    set_target_properties(tst_desktop PROPERTIES AUTOMOC ON)

    # a headless stand-in for the app on the bus (libmpv without a window), driven by tests/dbus/smoke.sh
    add_executable(mitemite-bus-host ${PROJECT_SOURCE_DIR}/tests/dbus/bus_host.cpp)
    target_link_libraries(mitemite-bus-host PRIVATE mitemitedesktop)

    if(MITEMITE_DBUS_RUN_SESSION)
        add_test(NAME tst_desktop COMMAND ${MITEMITE_DBUS_RUN_SESSION} -- $<TARGET_FILE:tst_desktop>)
        add_test(NAME dbus_smoke COMMAND ${MITEMITE_DBUS_RUN_SESSION} --
                 ${PROJECT_SOURCE_DIR}/tests/dbus/smoke.sh $<TARGET_FILE:mitemite-bus-host>)
    else()
        add_test(NAME tst_desktop COMMAND tst_desktop)
    endif()
    set_tests_properties(tst_desktop PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 120)
    if(MITEMITE_DBUS_RUN_SESSION)
        set_tests_properties(dbus_smoke PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 180)
    endif()
endif()
