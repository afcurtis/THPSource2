# The native x86-64 Linux build (src/linux, docs/LINUX.md), compiled against the pinned Ubuntu 24.04 sysroot (re/config/linux.yml, `tony setup linux`)
# with the host's clang and lld, so the programs need glibc 2.39 and nothing newer whatever this machine runs. libstdc++ and libgcc are linked statically.
#
#   cmake -S src/linux -B build/linux -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/linux-x86_64.cmake -DOPENTONY_LINUX_SYSROOT=.tools/linux/sysroot-noble

set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR x86_64)

if(NOT OPENTONY_LINUX_SYSROOT AND DEFINED ENV{OPENTONY_LINUX_SYSROOT})
    set(OPENTONY_LINUX_SYSROOT "$ENV{OPENTONY_LINUX_SYSROOT}")
endif()
if(NOT OPENTONY_LINUX_SYSROOT OR NOT EXISTS "${OPENTONY_LINUX_SYSROOT}/usr/include/stdio.h")
    message(FATAL_ERROR "OPENTONY_LINUX_SYSROOT must name the pinned sysroot (run `tony setup linux`); got '${OPENTONY_LINUX_SYSROOT}'")
endif()
get_filename_component(OPENTONY_LINUX_SYSROOT "${OPENTONY_LINUX_SYSROOT}" ABSOLUTE)
set(CMAKE_TRY_COMPILE_PLATFORM_VARIABLES OPENTONY_LINUX_SYSROOT)

find_program(OPENTONY_CLANG NAMES clang clang-21 clang-20 clang-19 clang-18 REQUIRED)
find_program(OPENTONY_CLANGXX NAMES clang++ clang++-21 clang++-20 clang++-19 clang++-18 REQUIRED)
set(CMAKE_C_COMPILER "${OPENTONY_CLANG}")
set(CMAKE_CXX_COMPILER "${OPENTONY_CLANGXX}")
set(CMAKE_C_COMPILER_TARGET x86_64-linux-gnu)
set(CMAKE_CXX_COMPILER_TARGET x86_64-linux-gnu)
set(CMAKE_SYSROOT "${OPENTONY_LINUX_SYSROOT}")

set(CMAKE_EXE_LINKER_FLAGS_INIT "-fuse-ld=lld -static-libstdc++ -static-libgcc")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "-fuse-ld=lld -static-libstdc++ -static-libgcc")
set(CMAKE_MODULE_LINKER_FLAGS_INIT "-fuse-ld=lld -static-libstdc++ -static-libgcc")

set(CMAKE_FIND_ROOT_PATH "${OPENTONY_LINUX_SYSROOT}")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)

set(ENV{PKG_CONFIG_SYSROOT_DIR} "${OPENTONY_LINUX_SYSROOT}")
set(ENV{PKG_CONFIG_LIBDIR} "${OPENTONY_LINUX_SYSROOT}/usr/lib/x86_64-linux-gnu/pkgconfig:${OPENTONY_LINUX_SYSROOT}/usr/lib/pkgconfig:${OPENTONY_LINUX_SYSROOT}/usr/share/pkgconfig")
set(ENV{PKG_CONFIG_PATH} "")
