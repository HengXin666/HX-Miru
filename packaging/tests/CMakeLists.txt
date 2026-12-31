# kde-preferred: the application KDE's double-click picks for a type, for default-apps-test.sh
cmake_minimum_required(VERSION 3.16)
project(kde-preferred LANGUAGES CXX)
find_package(Qt6 REQUIRED COMPONENTS Core)
find_package(KF6Service REQUIRED)
add_executable(kde-preferred kde-preferred.cpp)
target_link_libraries(kde-preferred PRIVATE Qt6::Core KF6::Service)
