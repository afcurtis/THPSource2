cmake_minimum_required(VERSION 3.20)

# The native x86-64 Linux build of the standalone game (docs/LINUX.md): the programs of src/hooks/kits/CMakeLists.txt's 64-bit standalone (opentony_standalone,
# opentony_spike, opentony_spike_video, opentony) and the launcher (THPSource2) as ELF shared objects and executables. Same sources (one list for both builds:
# cmake/opentony_standalone_sources.cmake), same process layout: the spike reserves the guest arena and dlopen()s the standalone and the video object beside it,
# as the Windows build LoadLibrary()s its DLLs. The OS differences are in src/platform (ot_os.hpp) behind `#ifdef _WIN32` in the shared sources; the Microsoft
# keywords in src/platform/posix_compat.h, a forced include.
#
#   tony linux build      (the pinned sysroot, SDL3, FFmpeg and zlib: cmake/toolchains/linux-x86_64.cmake, re/config/linux.yml)
#
# SDL3 and FFmpeg are loaded at run time (dlopen, as the Windows build loads their DLLs) from Build/, where the release puts the pinned builds: only their
# headers are needed to compile. The launcher links SDL3 and finds it through its runpath ($ORIGIN/Build).
project(OpenTonyLinux LANGUAGES C CXX)

if(WIN32 OR NOT CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64|amd64")
    message(FATAL_ERROR "src/linux builds the x86-64 Linux standalone only")
endif()

get_filename_component(OPENTONY_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
include("${OPENTONY_ROOT}/cmake/opentony_sources.cmake")
include("${OPENTONY_ROOT}/cmake/opentony_standalone_sources.cmake")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)   # the runtime archive is linked into a shared object

find_package(Threads REQUIRED)

set(OPENTONY_SDL3_INCLUDE "" CACHE PATH "directory holding SDL3/SDL.h (tony linux build passes the pinned build's)")
set(OPENTONY_SDL3_LIBRARY "" CACHE FILEPATH "libSDL3.so.0 the launcher links (tony linux build passes the pinned build's)")
set(OPENTONY_FFMPEG_INCLUDE "" CACHE PATH "directory holding libavcodec/avcodec.h (tony linux build passes the pinned build's)")
set(OPENTONY_ZLIB_SOURCE "" CACHE PATH "the pinned zlib source directory (tony linux build passes it)")
set(OPENTONY_IMGUI_SOURCE "" CACHE PATH "the pinned Dear ImGui source directory (tony linux build passes it)")
foreach(needed "${OPENTONY_SDL3_INCLUDE}/SDL3/SDL.h" "${OPENTONY_FFMPEG_INCLUDE}/libavcodec/avcodec.h" "${OPENTONY_SDL3_LIBRARY}")
    if(NOT EXISTS "${needed}")
        message(FATAL_ERROR "'${needed}' is missing: build with `tony linux build` (it runs `tony setup linux`)")
    endif()
endforeach()

# every target: the Microsoft keywords of the shared sources (C and C++)
add_compile_options("SHELL:-include ${OPENTONY_ROOT}/src/platform/posix_compat.h")
set(OT_WARNINGS -Wall -Wextra)
set(KITS "${OPENTONY_ROOT}/src/hooks/kits")
set(HAL "${OPENTONY_ROOT}/src/hal")

opentony_add_zlib("${OPENTONY_ZLIB_SOURCE}")

# ---- the platform layer ----
add_library(opentony_platform STATIC "${OPENTONY_ROOT}/src/platform/ot_os_posix.cpp" "${OPENTONY_ROOT}/src/platform/win32_posix.cpp")
target_include_directories(opentony_platform PUBLIC "${OPENTONY_ROOT}/src/platform")
target_compile_options(opentony_platform PRIVATE ${OT_WARNINGS})
target_link_libraries(opentony_platform PUBLIC ${CMAKE_DL_LIBS})

# ---- the reconstruction, production flavour (docs/PORT64_AUDIT.md D3: the arena backend only) ----
set(OPENTONY_KIT_LIBRARY_SOURCES ${OPENTONY_ASSETS_SOURCES} ${OPENTONY_TRG_SOURCES} ${OPENTONY_RUNTIME_SOURCES})
list(TRANSFORM OPENTONY_KIT_LIBRARY_SOURCES PREPEND "${OPENTONY_ROOT}/")
add_library(opentony_kits_runtime STATIC ${OPENTONY_KIT_LIBRARY_SOURCES})
target_compile_definitions(opentony_kits_runtime PUBLIC OPENTONY_GUEST_MEMORY_FLAT=1)
target_compile_options(opentony_kits_runtime PRIVATE ${OPENTONY_KITS_RUNTIME_OPTIONS})
target_include_directories(opentony_kits_runtime PUBLIC
    "${OPENTONY_ROOT}/src/runtime"
    "${OPENTONY_ROOT}/src/trg"
    "${OPENTONY_ROOT}/src/assets"
    "${OPENTONY_ROOT}/src/camera"
    "${OPENTONY_ROOT}/src"
)
target_link_libraries(opentony_kits_runtime PUBLIC opentony_zlib)
# hidden: the shared object exports only its ot_* entry points (dllexport in posix_compat.h)
set_target_properties(opentony_kits_runtime PROPERTIES CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)

# ---- the movie and music decoder (FFmpeg, dlopen()ed) ----
add_library(opentony_movie_source STATIC "${HAL}/ffmpeg/movie_source.cpp")
target_include_directories(opentony_movie_source PUBLIC "${HAL}" "${HAL}/ffmpeg")
target_include_directories(opentony_movie_source SYSTEM PUBLIC "${OPENTONY_FFMPEG_INCLUDE}")
target_compile_options(opentony_movie_source PRIVATE ${OT_WARNINGS})
target_link_libraries(opentony_movie_source PUBLIC opentony_platform)
set_target_properties(opentony_platform opentony_movie_source opentony_zlib PROPERTIES C_VISIBILITY_PRESET hidden CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)

# ---- opentony_standalone.so: the Kits over every native by retail address, and the seams ----
add_library(opentony_standalone SHARED ${OPENTONY_STANDALONE_SOURCES})
target_compile_definitions(opentony_standalone PRIVATE OPENTONY_STANDALONE=1)
target_include_directories(opentony_standalone PRIVATE "${KITS}" "${OPENTONY_ROOT}/src/hooks" "${OPENTONY_ROOT}/src/capture/win32")
target_link_libraries(opentony_standalone PRIVATE opentony_kits_runtime opentony_movie_source opentony_platform opentony_zlib)
target_compile_options(opentony_standalone PRIVATE ${OT_WARNINGS})
set_target_properties(opentony_standalone PROPERTIES PREFIX "" OUTPUT_NAME opentony_standalone CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
# its own definitions first (the spike defines some of the same names, e.g. arena::base()), and no undefined symbol left for run time
target_link_options(opentony_standalone PRIVATE -Wl,-Bsymbolic -Wl,--no-undefined)

# ---- opentony_spike_video.so: the window, input, sound and the draw path's GPU backend (SDL3, dlopen()ed) ----
add_library(opentony_spike_video SHARED ${OPENTONY_SPIKE_VIDEO_MAIN} ${OPENTONY_SPIKE_VIDEO_DIAG_POSIX} ${OPENTONY_SPIKE_VIDEO_SOURCES})
target_include_directories(opentony_spike_video PRIVATE "${KITS}" "${OPENTONY_ROOT}/src/hooks" "${OPENTONY_ROOT}/src" "${HAL}")
target_include_directories(opentony_spike_video SYSTEM PRIVATE "${OPENTONY_SDL3_INCLUDE}" "${OPENTONY_IMGUI_SOURCE}")   # Dear ImGui: imstb_truetype.h only
target_compile_options(opentony_spike_video PRIVATE ${OT_WARNINGS})
target_link_libraries(opentony_spike_video PRIVATE opentony_platform opentony_zlib)   # zlib: the screenshot key's PNG
set_target_properties(opentony_spike_video PROPERTIES PREFIX "" OUTPUT_NAME opentony_spike_video CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
target_link_options(opentony_spike_video PRIVATE -Wl,-Bsymbolic -Wl,--no-undefined)

# ---- opentony_spike: the program that holds the guest arena and runs the standalone ----
add_executable(opentony_spike ${OPENTONY_SPIKE_SOURCES})
target_include_directories(opentony_spike PRIVATE "${KITS}" "${OPENTONY_ROOT}/src/hooks")
target_compile_options(opentony_spike PRIVATE ${OT_WARNINGS})
target_link_libraries(opentony_spike PRIVATE opentony_platform Threads::Threads)
add_dependencies(opentony_spike opentony_standalone opentony_spike_video)

# ---- opentony: the one-time reads of the player's files, then the spike ----
add_executable(opentony ${OPENTONY_RUNNER_SOURCES})
target_include_directories(opentony PRIVATE "${OPENTONY_ROOT}/src")
target_compile_options(opentony PRIVATE ${OT_WARNINGS})
target_link_libraries(opentony PRIVATE opentony_platform opentony_zlib)
add_dependencies(opentony opentony_spike)

# ---- THPSource2: the player's launcher (docs/LAUNCHER.md), Dear ImGui on SDL3 ----
opentony_add_imgui("${OPENTONY_IMGUI_SOURCE}" "${OPENTONY_SDL3_INCLUDE}")
set(LAUNCHER "${OPENTONY_ROOT}/src/launcher/thpsource2")
# resources 1 (the window icon) and 2 (the header picture), as launcher.rc links them into the Windows program
set(LAUNCHER_RESOURCES "${CMAKE_CURRENT_BINARY_DIR}/launcher_resources.cpp")
add_custom_command(OUTPUT "${LAUNCHER_RESOURCES}"
    COMMAND "${CMAKE_COMMAND}" -DOUTPUT=${LAUNCHER_RESOURCES} "-DRESOURCES=1=${LAUNCHER}/app/icon.png\;2=${LAUNCHER}/app/header.png"
            -P "${OPENTONY_ROOT}/cmake/embed_resources.cmake"
    DEPENDS "${LAUNCHER}/app/icon.png" "${LAUNCHER}/app/header.png" "${OPENTONY_ROOT}/cmake/embed_resources.cmake"
    COMMENT "launcher resources")
add_executable(THPSource2 ${OPENTONY_LAUNCHER_MAIN} "${LAUNCHER}/app/platform_posix.cpp" "${LAUNCHER_RESOURCES}" ${OPENTONY_LAUNCHER_SOURCES})
target_include_directories(THPSource2 PRIVATE "${OPENTONY_ROOT}/src" "${LAUNCHER}/core" "${LAUNCHER}/app" "${OPENTONY_FONT_HINTS_INCLUDE}")
target_compile_options(THPSource2 PRIVATE ${OT_WARNINGS})
target_link_libraries(THPSource2 PRIVATE opentony_imgui opentony_movie_source "${OPENTONY_SDL3_LIBRARY}" opentony_zlib Threads::Threads)
# the launcher sits in the install folder and libSDL3.so.0 in its Build folder (as SDL3.dll on Windows)
# (BUILD_WITH_INSTALL_RPATH: no path of the machine that built it is left in the program the release ships)
set_target_properties(THPSource2 PROPERTIES BUILD_WITH_INSTALL_RPATH ON INSTALL_RPATH "$ORIGIN/Build")
add_dependencies(THPSource2 opentony)
