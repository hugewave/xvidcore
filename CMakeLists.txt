cmake_minimum_required(VERSION 3.10)
project(xvidcore C)

# Options
option(BUILD_SHARED_LIBS "Build shared libraries" ON)
option(BUILD_VFW "Build VFW frontend (Win32 only)" OFF)

# Set version
set(XVIDCORE_VERSION_MAJOR 1)
set(XVIDCORE_VERSION_MINOR 3)
set(XVIDCORE_VERSION_PATCH 7)
set(XVIDCORE_VERSION "${XVIDCORE_VERSION_MAJOR}.${XVIDCORE_VERSION_MINOR}.${XVIDCORE_VERSION_PATCH}")

# Set output directories
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

if(MSVC)
    include_directories(${CMAKE_CURRENT_SOURCE_DIR}/src)
    add_definitions(-DHAVE_PTHREAD)  
    add_definitions(-DWIN32
    -D_WINDOWS
    -DARCH_IS_64BIT
    -DARCH_IS_GENERIC
    -D_CRT_SECURE_NO_WARNINGS)  
endif(MSVC)

# Add src and submodules
add_subdirectory(src)

# NASM/YASM for assembly
enable_language(ASM_NASM)

# Main library: collect all object files from src and submodules
set(XVIDCORE_OBJ_LIBS
    $<TARGET_OBJECTS:xvidcore_obj>
    $<TARGET_OBJECTS:bitstream_obj>
    $<TARGET_OBJECTS:decoder_obj>
    $<TARGET_OBJECTS:encoder_obj>
    $<TARGET_OBJECTS:motion_obj>
    $<TARGET_OBJECTS:quant_obj>
    $<TARGET_OBJECTS:utils_obj>
    $<TARGET_OBJECTS:x86_asm_obj>
    $<TARGET_OBJECTS:portab_obj>
)

# Do not add_library here. The main library target should be created in the src/CMakeLists.txt.
# This file only collects object libraries and passes control to subdirectories.
# Installation and interface settings should also be handled in src/CMakeLists.txt or appropriate submodules.
# Add examples
add_subdirectory(app)
# VFW frontend (Win32 only)
if(WIN32 AND BUILD_VFW)
    add_subdirectory(vfw)
endif()

# Package config
include(CMakePackageConfigHelpers)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/xvidcoreConfigVersion.cmake"
    VERSION ${XVIDCORE_VERSION}
    COMPATIBILITY AnyNewerVersion
)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/xvidcoreConfigVersion.cmake"
    DESTINATION lib/cmake/xvidcore
)