cmake_minimum_required(VERSION 3.20)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  project(rengoku_runtime LANGUAGES CXX)
endif()

option(RGL_DESKTOP_DIALOGS "Build Qt system dialogs for desktop targets" ON)
option(RGL_USE_FFMPEG "Enable FFmpeg-backed PSMF/H.264 decoding" ON)
set(RGL_FFMPEG_ROOT "" CACHE PATH
  "Optional FFmpeg installation prefix (containing include, lib and bin)")

set(RGL_ATRAC_SOURCES
  third_party/at3_standalone/atrac.cpp
  third_party/at3_standalone/atrac3.cpp
  third_party/at3_standalone/atrac3plus.cpp
  third_party/at3_standalone/atrac3plusdec.cpp
  third_party/at3_standalone/atrac3plusdsp.cpp
  third_party/at3_standalone/get_bits.cpp
  third_party/at3_standalone/compat.cpp
  third_party/at3_standalone/fft.cpp
  third_party/at3_standalone/mem.cpp
)

add_library(rengoku_atrac STATIC ${RGL_ATRAC_SOURCES})
target_compile_features(rengoku_atrac PUBLIC cxx_std_20)
target_include_directories(rengoku_atrac PUBLIC third_party/at3_standalone)

set(RGL_SOURCES
  src/runtime.cpp
  src/utility_data.cpp
  src/psp_sdk_bridge.cpp
  src/host/audio_engine.cpp
  src/host/common.cpp
  src/stubs/mpeg/media_engine.cpp
)

if(APPLE)
  enable_language(OBJCXX)
  list(APPEND RGL_SOURCES
    src/host/macos.cpp
    src/host/macos_frontend.mm)
  set(RGL_PLATFORM_LIBRARIES
    "-framework AppKit"
    "-framework AudioToolbox"
    "-framework GameController"
    "-framework Metal"
    "-framework MetalKit")
elseif(WIN32)
  find_package(SDL2 CONFIG REQUIRED)
  list(APPEND RGL_SOURCES
    src/host/windows.cpp
    src/host/linux_frontend.cpp)
  set(RGL_PLATFORM_LIBRARIES SDL2::SDL2 opengl32 xaudio2_9 user32 shell32 ole32)
  get_target_property(_rgl_sdl_dll SDL2::SDL2 IMPORTED_LOCATION)
  if(NOT _rgl_sdl_dll)
    get_target_property(_rgl_sdl_dll SDL2::SDL2 IMPORTED_LOCATION_RELEASE)
  endif()
  if(_rgl_sdl_dll)
    set_property(GLOBAL APPEND PROPERTY RGL_WINDOWS_RUNTIME_FILES "${_rgl_sdl_dll}")
  endif()
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2)
  find_package(OpenGL REQUIRED)
  list(APPEND RGL_SOURCES
    src/host/linux.cpp
    src/host/linux_frontend.cpp)
  set(RGL_PLATFORM_LIBRARIES PkgConfig::SDL2 OpenGL::GL)
else()
  message(FATAL_ERROR
    "runtime has no host backend for ${CMAKE_SYSTEM_NAME}. "
    "Add one under src/host and select it in runtime/CMakeLists.txt.")
endif()

if(RGL_DESKTOP_DIALOGS)
  set(_RGL_QT_HINTS /opt/homebrew/opt/qtbase)
  if(WIN32)
    if(CMAKE_VS_PLATFORM_NAME MATCHES "^[Aa][Rr][Mm]64$")
      file(GLOB _RGL_QT_WINDOWS_PREFIXES LIST_DIRECTORIES true
        "C:/Qt/*/msvc*_arm64")
      if(NOT DEFINED QT_HOST_PATH)
        file(GLOB _RGL_QT_WINDOWS_HOSTS LIST_DIRECTORIES true
          "C:/Qt/*/msvc*_64")
        list(FILTER _RGL_QT_WINDOWS_HOSTS EXCLUDE REGEX "arm64")
        list(SORT _RGL_QT_WINDOWS_HOSTS COMPARE NATURAL ORDER DESCENDING)
        if(_RGL_QT_WINDOWS_HOSTS)
          list(GET _RGL_QT_WINDOWS_HOSTS 0 _RGL_QT_WINDOWS_HOST)
          set(QT_HOST_PATH "${_RGL_QT_WINDOWS_HOST}" CACHE PATH
            "Qt host tools used by the Windows ARM64 target")
        endif()
      endif()
    else()
      file(GLOB _RGL_QT_WINDOWS_PREFIXES LIST_DIRECTORIES true
        "C:/Qt/*/msvc*_64")
      list(FILTER _RGL_QT_WINDOWS_PREFIXES EXCLUDE REGEX "arm64")
    endif()
    list(SORT _RGL_QT_WINDOWS_PREFIXES
      COMPARE NATURAL ORDER DESCENDING)
    list(APPEND _RGL_QT_HINTS ${_RGL_QT_WINDOWS_PREFIXES})
  endif()
  find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets
    HINTS ${_RGL_QT_HINTS})
  list(APPEND RGL_SOURCES src/host/desktop_dialogs.cpp)
endif()

add_library(RengokuRuntime STATIC ${RGL_SOURCES})

target_compile_features(RengokuRuntime PUBLIC cxx_std_20)
target_include_directories(RengokuRuntime
  PUBLIC include
  PUBLIC include/pspsdk
  PRIVATE src "${CMAKE_CURRENT_LIST_DIR}/../include"
)
if(MSVC)
  target_compile_options(RengokuRuntime PRIVATE /W4 /permissive- /EHsc)
else()
  target_compile_options(RengokuRuntime PRIVATE -Wall -Wextra -Wpedantic)
endif()
if(APPLE)
  target_compile_options(RengokuRuntime PRIVATE
    $<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>)
endif()
target_link_libraries(RengokuRuntime PUBLIC ${RGL_PLATFORM_LIBRARIES})
target_link_libraries(RengokuRuntime PRIVATE rengoku_atrac)
if(RGL_USE_FFMPEG)
  set(_RGL_FFMPEG_HINTS
    ${RGL_FFMPEG_ROOT}
    $ENV{FFMPEG_ROOT}
    /opt/homebrew/opt/ffmpeg
    /usr/local/opt/ffmpeg
    C:/ffmpeg)
  find_path(RGL_FFMPEG_INCLUDE_DIR libavcodec/avcodec.h
    HINTS ${_RGL_FFMPEG_HINTS} PATH_SUFFIXES include REQUIRED)
  foreach(_library avcodec avformat avutil swscale)
    string(TOUPPER "${_library}" _library_upper)
    find_library(RGL_${_library_upper}_LIBRARY NAMES ${_library}
      HINTS ${_RGL_FFMPEG_HINTS} PATH_SUFFIXES lib bin REQUIRED)
    target_link_libraries(RengokuRuntime PRIVATE ${RGL_${_library_upper}_LIBRARY})
    if(WIN32)
      get_filename_component(_RGL_FFMPEG_LIBRARY_DIR
        "${RGL_${_library_upper}_LIBRARY}" DIRECTORY)
      get_filename_component(_RGL_FFMPEG_PREFIX
        "${_RGL_FFMPEG_LIBRARY_DIR}" DIRECTORY)
      file(GLOB _RGL_FFMPEG_DLLS CONFIGURE_DEPENDS
        "${_RGL_FFMPEG_PREFIX}/bin/av*.dll"
        "${_RGL_FFMPEG_PREFIX}/bin/sw*.dll")
      set_property(GLOBAL APPEND PROPERTY RGL_WINDOWS_RUNTIME_FILES
        ${_RGL_FFMPEG_DLLS})
    endif()
  endforeach()
  target_include_directories(RengokuRuntime PRIVATE ${RGL_FFMPEG_INCLUDE_DIR})
  target_compile_definitions(RengokuRuntime PRIVATE RGL_HAS_FFMPEG=1)
endif()
if(RGL_DESKTOP_DIALOGS)
  target_compile_definitions(RengokuRuntime PRIVATE RGL_HAS_DESKTOP_DIALOGS=1)
  get_filename_component(RGL_QT_PREFIX "${Qt6_DIR}/../../.." ABSOLUTE)
  if(WIN32)
    set(RGL_QT_PLATFORM_PLUGIN_PATH
      "${RGL_QT_PREFIX}/plugins/platforms")
  else()
    set(RGL_QT_PLATFORM_PLUGIN_PATH
      "${RGL_QT_PREFIX}/share/qt/plugins/platforms")
  endif()
  target_compile_definitions(RengokuRuntime PRIVATE
    "RGL_QT_PLATFORM_PLUGIN_PATH=\"${RGL_QT_PLATFORM_PLUGIN_PATH}\"")
  target_link_libraries(RengokuRuntime PRIVATE Qt6::Widgets)
endif()

# Generated projects call this after creating their executable. It keeps the
# Windows output self-contained: Qt's platform plugin and all dynamically
# linked FFmpeg libraries are copied beside the game automatically.
function(rengoku_runtime_deploy target)
  if(NOT TARGET ${target})
    message(FATAL_ERROR "rengoku_runtime_deploy: unknown target ${target}")
  endif()
  if(WIN32 AND RGL_DESKTOP_DIALOGS)
    find_program(RGL_WINDEPLOYQT_EXECUTABLE NAMES windeployqt
      HINTS "${RGL_QT_PREFIX}/bin" REQUIRED)
    add_custom_command(TARGET ${target} POST_BUILD
      COMMAND "${RGL_WINDEPLOYQT_EXECUTABLE}"
        --no-translations "$<TARGET_FILE:${target}>"
      COMMENT "Deploying Qt runtime for ${target}")
  endif()
  if(WIN32)
    get_property(_RGL_RUNTIME_FILES GLOBAL PROPERTY
      RGL_WINDOWS_RUNTIME_FILES)
    list(REMOVE_DUPLICATES _RGL_RUNTIME_FILES)
    foreach(_runtime_file IN LISTS _RGL_RUNTIME_FILES)
      add_custom_command(TARGET ${target} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
          "${_runtime_file}" "$<TARGET_FILE_DIR:${target}>")
    endforeach()
  endif()
endfunction()
