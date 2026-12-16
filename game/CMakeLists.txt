cmake_minimum_required(VERSION 3.20)
project(rengoku LANGUAGES CXX)

if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/generated/dispatch.cpp" OR
   NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/platform/macos/platform.cpp")
  message(FATAL_ERROR
    "The game build requires a prepared private workspace. See the repository README. "
    "To build the standalone launcher, configure the launcher directory.")
endif()

option(RGL_DESKTOP_DIALOGS "Build Qt system dialogs for desktop targets" OFF)
if(RGL_DESKTOP_DIALOGS)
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
# Add game-specific hooks to private build copies. Keep the recompiler and
# original generated files unchanged, including when using native unity builds.
set(hooks_dir "${CMAKE_CURRENT_BINARY_DIR}/combat")
file(MAKE_DIRECTORY "${hooks_dir}")
function(rgl_hook function_id label module callback)
  set(name "func_${function_id}.cpp")
  set(source "${CMAKE_CURRENT_SOURCE_DIR}/src/generated/${name}")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${source}")
  file(READ "${source}" body)
  if(NOT body MATCHES "pc_${label}:;")
    message(FATAL_ERROR "Missing ${callback} hook in ${name}")
  endif()
  string(REPLACE "pc_${label}:;" "pc_${label}:; ::rengoku::${module}::${callback}(state);" body "${body}")
  file(CONFIGURE OUTPUT "${hooks_dir}/${name}"
    CONTENT "#include <rengoku_runtime/${module}.hpp>\n${body}" @ONLY)
  set(hook_names ${hook_names} "${name}" PARENT_SCOPE)
  if(NOT PSPRECOMP_NATIVE_UNITY)
    list(REMOVE_ITEM PSPRECOMP_GENERATED "${source}")
    list(APPEND PSPRECOMP_GENERATED "${hooks_dir}/${name}")
    set(PSPRECOMP_GENERATED "${PSPRECOMP_GENERATED}" PARENT_SCOPE)
  endif()
endfunction()
rgl_hook(000065e8 000065e8 intro advance)
rgl_hook(00006418 00006418 intro hideLogos)
rgl_hook(0006e160 0006e160 cheats refill)
rgl_hook(00091de8 00091e88 cheats cooldown)
rgl_hook(00091ea8 00091efc cheats consume)
rgl_hook(00092e78 0009306c cheats damage)
foreach(unit IN LISTS PSPRECOMP_NATIVE_UNITY)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${unit}")
  file(READ "${unit}" includes)
  foreach(hook IN LISTS hook_names)
    string(FIND "${includes}" "${hook}" found)
    if(found EQUAL -1)
      continue()
    endif()
    get_filename_component(name "${unit}" NAME)
    configure_file("${unit}" "${hooks_dir}/${name}" COPYONLY)
    list(REMOVE_ITEM PSPRECOMP_GENERATED "${unit}")
    list(APPEND PSPRECOMP_GENERATED "${hooks_dir}/${name}")
    break()
  endforeach()
endforeach()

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
  # Hydration emits a shared desktop adapter under platform/macos.
  set(PSPRECOMP_PLATFORM
    platform/macos/main.cpp
    platform/macos/platform.cpp)
else()
  message(FATAL_ERROR "No native platform adapter for ${CMAKE_SYSTEM_NAME}")
endif()

option(RGL_USE_FFMPEG "Enable FFmpeg-backed PSMF/H.264 decoding" ON)
set(RGL_PREBUILT_RUNTIME_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../prebuilt" CACHE PATH "Bundled runtime libraries")
set(runtime_dir "${CMAKE_CURRENT_SOURCE_DIR}/runtime")
if(NOT EXISTS "${runtime_dir}/CMakeLists.txt")
  set(runtime_dir "${CMAKE_CURRENT_SOURCE_DIR}/build/psprism-runtime")
endif()
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND
   EXISTS "${RGL_PREBUILT_RUNTIME_DIR}/libRengokuRuntime.a" AND
   EXISTS "${RGL_PREBUILT_RUNTIME_DIR}/librengoku_atrac.a")
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2)
  find_library(RGL_OPENGL_LIBRARY NAMES OpenGL GL REQUIRED)
  add_library(rengoku_atrac STATIC IMPORTED GLOBAL)
  set_target_properties(rengoku_atrac PROPERTIES
    IMPORTED_LOCATION "${RGL_PREBUILT_RUNTIME_DIR}/librengoku_atrac.a"
    INTERFACE_INCLUDE_DIRECTORIES "${runtime_dir}/third_party/at3_standalone")
  add_library(RengokuRuntime STATIC IMPORTED GLOBAL)
  set_target_properties(RengokuRuntime PROPERTIES
    IMPORTED_LOCATION "${RGL_PREBUILT_RUNTIME_DIR}/libRengokuRuntime.a"
    INTERFACE_INCLUDE_DIRECTORIES "${runtime_dir}/include;${runtime_dir}/include/pspsdk")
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
elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/runtime/CMakeLists.txt")
  add_subdirectory(runtime)
else()
  add_subdirectory(build/psprism-runtime runtime)
  target_include_directories(RengokuRuntime PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include")
endif()
add_executable(rengoku
  ${PSPRECOMP_GENERATED}
  ${PSPRECOMP_PATCHES}
  ${PSPRECOMP_PLATFORM})
if(DEFINED RGL_GAME_OUTPUT_DIRECTORY)
  set_target_properties(rengoku PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${RGL_GAME_OUTPUT_DIRECTORY}")
endif()
set_target_properties(rengoku PROPERTIES
  BUILD_RPATH "$ORIGIN/sdk/usr/lib"
  INSTALL_RPATH "$ORIGIN/sdk/usr/lib")
target_include_directories(rengoku PRIVATE
  . include src/generated patches platform platform/linux)
target_link_libraries(rengoku PRIVATE RengokuRuntime)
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

# The game runs inside .support, separately from the launcher's Qt DLLs.
if(WIN32 AND MINGW)
  foreach(dll libgcc_s_seh-1.dll libstdc++-6.dll libwinpthread-1.dll)
    execute_process(COMMAND "${CMAKE_CXX_COMPILER}" "-print-file-name=${dll}"
      OUTPUT_VARIABLE path OUTPUT_STRIP_TRAILING_WHITESPACE)
    if(NOT IS_ABSOLUTE "${path}")
      get_filename_component(compiler_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
      unset(runtime_dll)
      find_file(runtime_dll "${dll}" PATHS "${compiler_dir}" "/usr/x86_64-w64-mingw32/bin" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH REQUIRED NO_CACHE)
      set(path "${runtime_dll}")
    endif()
    add_custom_command(TARGET rengoku POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different "${path}" "$<TARGET_FILE_DIR:rengoku>")
  endforeach()
endif()
