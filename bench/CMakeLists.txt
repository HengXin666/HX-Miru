# decode_bench: first image, warm next image and peak RSS over 30 generated large images
add_executable(decode_bench decode_bench.cpp)
target_link_libraries(decode_bench PRIVATE mitemitecore PkgConfig::VIPS)
set_target_properties(decode_bench PROPERTIES AUTOMOC ON)
