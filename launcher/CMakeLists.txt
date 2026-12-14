cmake_minimum_required(VERSION 3.20)
project(RengokuLauncher LANGUAGES CXX)

find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets)
set(CMAKE_AUTOMOC ON)

add_executable(rengoku-launcher tools/launcher.cpp)
if(WIN32)
  set_target_properties(rengoku-launcher PROPERTIES
    WIN32_EXECUTABLE TRUE
    OUTPUT_NAME "Rengoku Launcher")
endif()
target_compile_features(rengoku-launcher PRIVATE cxx_std_20)
target_link_libraries(rengoku-launcher PRIVATE Qt6::Widgets)
qt_add_resources(rengoku-launcher launcher_art PREFIX "/" FILES tools/sentinel.png)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  set_target_properties(rengoku-launcher PROPERTIES
    BUILD_RPATH "$ORIGIN/.support/sdk/usr/lib")
  target_link_options(rengoku-launcher PRIVATE "-Wl,--disable-new-dtags")
endif()
