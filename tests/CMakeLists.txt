# Qt Test suite for mirucore; each tst_*.cpp is one executable and one ctest entry
set(MIRU_TESTS
    tst_naturalsort
    tst_dirmodel
    tst_classifier
    tst_episodes
    tst_thumbnails
    tst_pipeline
    tst_mpv
    tst_videogeometry
    tst_enhance
    tst_audiofx
)
foreach(name IN LISTS MIRU_TESTS)
    add_executable(${name} ${name}.cpp testutil.h)
    target_link_libraries(${name} PRIVATE mirucore Qt6::Test PkgConfig::VIPS PkgConfig::MPV)
    set_target_properties(${name} PROPERTIES AUTOMOC ON)
    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 120)
endforeach()
