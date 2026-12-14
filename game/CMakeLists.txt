cmake_minimum_required(VERSION 3.20)
project(rengoku LANGUAGES CXX)

if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/generated/dispatch.cpp" OR
   NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/platform/linux/platform.cpp")
  message(FATAL_ERROR
    "The game build requires a prepared private workspace. See the repository README. "
    "To build the standalone launcher, configure the launcher directory.")
endif()

option(RGL_BUILD_LAUNCHER "Build the Qt desktop launcher" ON)
option(RGL_DESKTOP_DIALOGS "Build Qt system dialogs for desktop targets" ON)
set(CMAKE_AUTOMOC ${RGL_BUILD_LAUNCHER})
if(RGL_BUILD_LAUNCHER OR RGL_DESKTOP_DIALOGS)
  find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

file(GLOB PSPRECOMP_NATIVE_UNITY CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/src/generated/native_unity_*.cpp")
if(PSPRECOMP_NATIVE_UNITY)
  set(PSPRECOMP_GENERATED ${PSPRECOMP_NATIVE_UNITY}
    src/generated/dispatch.cpp)
else()
  file(GLOB PSPRECOMP_FUNCTIONS CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/generated/func_*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/generated/shard_*.cpp")
  set(PSPRECOMP_GENERATED ${PSPRECOMP_FUNCTIONS}
    src/generated/dispatch.cpp)
endif()
file(GLOB PSPRECOMP_PATCHES CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/patches/*.cpp")

if(WIN32)
  set(PSPRECOMP_PLATFORM
    platform/windows/main.cpp
    platform/windows/platform.cpp)
elseif(APPLE)
  set(PSPRECOMP_PLATFORM
    platform/macos/main.cpp
    platform/macos/platform.cpp)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  set(PSPRECOMP_PLATFORM
    platform/linux/main.cpp
    platform/linux/platform.cpp)
else()
  message(FATAL_ERROR "No native platform adapter for ${CMAKE_SYSTEM_NAME}")
endif()

option(RGL_USE_FFMPEG "Enable FFmpeg-backed PSMF/H.264 decoding" ON)
set(RGL_PREBUILT_RUNTIME_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../prebuilt")
if(EXISTS "${RGL_PREBUILT_RUNTIME_DIR}/libRengokuRuntime.a" AND
   EXISTS "${RGL_PREBUILT_RUNTIME_DIR}/librengoku_atrac.a")
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2)
  find_library(RGL_OPENGL_LIBRARY NAMES OpenGL GL REQUIRED)
  add_library(rengoku_atrac STATIC IMPORTED GLOBAL)
  set_target_properties(rengoku_atrac PROPERTIES
    IMPORTED_LOCATION "${RGL_PREBUILT_RUNTIME_DIR}/librengoku_atrac.a"
    INTERFACE_INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/runtime/third_party/at3_standalone")
  add_library(RengokuRuntime STATIC IMPORTED GLOBAL)
  set_target_properties(RengokuRuntime PROPERTIES
    IMPORTED_LOCATION "${RGL_PREBUILT_RUNTIME_DIR}/libRengokuRuntime.a"
    INTERFACE_INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/runtime/include;${CMAKE_CURRENT_SOURCE_DIR}/runtime/include/pspsdk")
  target_link_libraries(RengokuRuntime INTERFACE
    rengoku_atrac PkgConfig::SDL2 ${RGL_OPENGL_LIBRARY})
  if(RGL_USE_FFMPEG)
    pkg_check_modules(AVCODEC REQUIRED IMPORTED_TARGET libavcodec)
    pkg_check_modules(AVFORMAT REQUIRED IMPORTED_TARGET libavformat)
    pkg_check_modules(AVUTIL REQUIRED IMPORTED_TARGET libavutil)
    pkg_check_modules(SWSCALE REQUIRED IMPORTED_TARGET libswscale)
    target_link_libraries(RengokuRuntime INTERFACE
      PkgConfig::AVCODEC PkgConfig::AVFORMAT PkgConfig::AVUTIL PkgConfig::SWSCALE)
  endif()
  if(RGL_DESKTOP_DIALOGS)
    target_link_libraries(RengokuRuntime INTERFACE Qt6::Widgets)
  endif()
else()
  add_subdirectory(runtime)
endif()
add_executable(rengoku
  ${PSPRECOMP_GENERATED}
  ${PSPRECOMP_PATCHES}
  ${PSPRECOMP_PLATFORM})
if(DEFINED RGL_GAME_OUTPUT_DIRECTORY)
  set_target_properties(rengoku PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${RGL_GAME_OUTPUT_DIRECTORY}")
endif()
set_target_properties(rengoku PROPERTIES
  BUILD_RPATH "$ORIGIN/.support/sdk/usr/lib"
  INSTALL_RPATH "$ORIGIN/.support/sdk/usr/lib")
target_include_directories(rengoku PRIVATE
  . include src/generated patches platform)
target_link_libraries(rengoku PRIVATE RengokuRuntime)
if(WIN32)
  set_target_properties(rengoku PROPERTIES WIN32_EXECUTABLE TRUE)
endif()
if(MSVC)
  target_compile_options(rengoku PRIVATE /W4 /EHsc /permissive-)
  target_compile_definitions(rengoku PRIVATE _CRT_SECURE_NO_WARNINGS)
  if(WIN32)
    target_link_options(rengoku PRIVATE /ENTRY:mainCRTStartup)
  endif()
else()
  target_compile_options(rengoku PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(APPLE)
  set(PSPRECOMP_RESOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/src/generated/guest_image.bin
    ${CMAKE_CURRENT_SOURCE_DIR}/src/generated/relocations.bin)
  set_source_files_properties(${PSPRECOMP_RESOURCES} PROPERTIES
    MACOSX_PACKAGE_LOCATION Resources)
  target_sources(rengoku PRIVATE ${PSPRECOMP_RESOURCES})
  set_target_properties(rengoku PROPERTIES
    MACOSX_BUNDLE TRUE
    MACOSX_BUNDLE_BUNDLE_NAME "Rengoku: The Tower of Purgatory"
    MACOSX_BUNDLE_GUI_IDENTIFIER dev.psprecomp.rengoku)
else()
  add_custom_command(TARGET rengoku POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
      ${CMAKE_CURRENT_SOURCE_DIR}/src/generated/guest_image.bin
      $<TARGET_FILE_DIR:rengoku>
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
      ${CMAKE_CURRENT_SOURCE_DIR}/src/generated/relocations.bin
      $<TARGET_FILE_DIR:rengoku>)
endif()

if(COMMAND rengoku_runtime_deploy)
  rengoku_runtime_deploy(rengoku)
endif()

if(RGL_BUILD_LAUNCHER)
  add_executable(rengoku-launcher tools/launcher.cpp)
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set_target_properties(rengoku-launcher PROPERTIES BUILD_RPATH "$ORIGIN/.support/sdk/usr/lib")
    target_link_options(rengoku-launcher PRIVATE "-Wl,--disable-new-dtags")
  endif()
  qt_add_resources(rengoku-launcher launcher_art PREFIX "/" FILES tools/sentinel.png)
  target_compile_features(rengoku-launcher PRIVATE cxx_std_20)
  target_link_libraries(rengoku-launcher PRIVATE Qt6::Widgets)
endif()
