# With an Amiga toolchain file this builds the libraries, their tests and the release
# archive. Without one it builds the portable core and tests it on the host.
# See "Building" in README.md, and CMakePresets.json.
cmake_minimum_required(VERSION 3.21)

# library/version.h has the version, for the libraries as well.
file(STRINGS library/version.h version_lines REGEX "^#define LIB_(VERSION|REVISION) ")
list(TRANSFORM version_lines REPLACE "^#define LIB_[A-Z]+ +([0-9]+).*" "\\1")
list(JOIN version_lines "." version)

if(DEFINED M68K_CPU AND NOT CMAKE_TOOLCHAIN_FILE AND NOT DEFINED ENV{CMAKE_TOOLCHAIN_FILE})
    message(FATAL_ERROR "The Amiga build needs a toolchain file. Run this with tools/crosstools.")
endif()
project(lzma.library VERSION ${version} LANGUAGES C)

enable_testing()

# CMake's own -O3 and -DNDEBUG are not wanted: the targets have their own flags.
set(CMAKE_C_FLAGS_RELEASE "")
set(CMAKE_CXX_FLAGS_RELEASE "")

# The parts of liblzma that are built: all but threads and the hardware queries.
file(GLOB LZMA_SOURCES CONFIGURE_DEPENDS upstream/liblzma/*/*.c)
list(FILTER LZMA_SOURCES EXCLUDE REGEX
     "_mt\\.c$|/outqueue\\.c$|/hardware_physmem\\.c$|/hardware_cputhreads\\.c$|_small\\.c$")
set(LZMA_API ${PROJECT_SOURCE_DIR}/upstream/liblzma/api)
# For liblzma's own files. Object-like macros, because it has a struct member called
# free, too.
set(LZMA_OPTIONS -std=gnu11 -DHAVE_CONFIG_H -DTUKLIB_SYMBOL_PREFIX=lzma_ -DLZMA_API_STATIC
                 -Dmalloc=lzmac_malloc -Dcalloc=lzmac_calloc -Dfree=lzmac_free)
set(LZMA_INCLUDES ${PROJECT_SOURCE_DIR}/core ${PROJECT_SOURCE_DIR}/upstream/common ${LZMA_API})
foreach(dir common check lz rangecoder lzma delta simple)
    list(APPEND LZMA_INCLUDES ${PROJECT_SOURCE_DIR}/upstream/liblzma/${dir})
endforeach()

if(AMIGA)
    include(cmake/amiga.cmake)
else()
    include(cmake/host.cmake)
endif()
