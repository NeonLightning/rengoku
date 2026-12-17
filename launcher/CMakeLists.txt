cmake_minimum_required(VERSION 3.20)
project(RengokuLauncher LANGUAGES CXX)

find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets)
find_package(SDL2 CONFIG REQUIRED)
find_package(ZLIB REQUIRED)
set(disc_manifest "${CMAKE_CURRENT_SOURCE_DIR}/../game/project.toml")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${disc_manifest}")
file(STRINGS "${disc_manifest}" disc_line REGEX "^input_sha256 = ")
string(REGEX REPLACE "^input_sha256 = \"([0-9a-f]+)\"$" "\\1" disc_hash "${disc_line}")
string(LENGTH "${disc_hash}" hash_len)
if(NOT hash_len EQUAL 64)
  message(FATAL_ERROR "Missing verified disc SHA-256")
endif()

add_executable(rengoku-launcher tools/launcher.cpp)
if(WIN32)
  set_target_properties(rengoku-launcher PROPERTIES
    WIN32_EXECUTABLE TRUE
    OUTPUT_NAME "Rengoku Launcher")
endif()
target_compile_features(rengoku-launcher PRIVATE cxx_std_20)
target_link_libraries(rengoku-launcher PRIVATE Qt6::Widgets SDL2::SDL2 ZLIB::ZLIB)
target_compile_definitions(rengoku-launcher PRIVATE RGL_DISC_SHA256="${disc_hash}")
qt_add_resources(rengoku-launcher launcher_art PREFIX "/" FILES tools/sentinel.png)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  set_target_properties(rengoku-launcher PROPERTIES
    BUILD_RPATH "$ORIGIN/.support/sdk/usr/lib")
  target_link_options(rengoku-launcher PRIVATE "-Wl,--disable-new-dtags")
endif()
