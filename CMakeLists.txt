cmake_minimum_required(VERSION 3.21)
project(SRSWOW-Wrapper-VST3 VERSION 1.0.0 LANGUAGES C CXX)

if(NOT WIN32)
   message(FATAL_ERROR "This project cross-compiles the Windows VST3 wrapper; use the Zig toolchain file.")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

set(SRS_OUTPUT_DIR "${CMAKE_BINARY_DIR}" CACHE PATH "Output directory for SRSWOW-Wrapper.vst3")
set(CLAP_SDK_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/third_party/clap" CACHE PATH "CLAP SDK root")
set(VST3_SDK_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/third_party/vst3sdk" CACHE PATH "VST3 SDK root")

set(CLAP_WRAPPER_OUTPUT_NAME "SRSWOW-Wrapper" CACHE STRING "")
set(CLAP_WRAPPER_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(CLAP_WRAPPER_BUILD_AUV2 OFF CACHE BOOL "" FORCE)
set(CLAP_WRAPPER_BUILD_AUV3 OFF CACHE BOOL "" FORCE)
set(CLAP_WRAPPER_BUILD_AAX OFF CACHE BOOL "" FORCE)
set(CLAP_WRAPPER_BUILD_STANDALONE OFF CACHE BOOL "" FORCE)
set(CLAP_WRAPPER_DOWNLOAD_DEPENDENCIES OFF CACHE BOOL "" FORCE)
set(CLAP_WRAPPER_COPY_AFTER_BUILD OFF CACHE BOOL "" FORCE)
set(CLAP_SUPPORTS_ALL_NOTE_EXPRESSIONS OFF CACHE BOOL "" FORCE)

add_subdirectory(third_party/clap-wrapper clap-wrapper)

# The CLAP plugin sources are also linked into the VST3 module.  clap_entry is
# exported from that module and discovered by clap-wrapper as a static entry.
add_library(srswow_clap_impl OBJECT
   src/engine_tables.cpp
   src/engine.cpp
   src/plugin.cpp
   src/gui_win32.cpp
)
target_include_directories(srswow_clap_impl PRIVATE
   "${CMAKE_CURRENT_SOURCE_DIR}/src"
   "${CLAP_SDK_ROOT}/include"
)
target_compile_options(srswow_clap_impl PRIVATE
   -std=c++17 -O2 -fno-exceptions -fno-rtti
   -Wall -Wextra -Wno-unused-parameter
)

add_library(SRSWOW_VST3 MODULE)
target_add_vst3_wrapper(
   TARGET SRSWOW_VST3
   OUTPUT_NAME "SRSWOW-Wrapper"
   SUPPORTS_ALL_NOTE_EXPRESSIONS OFF
   BUNDLE_IDENTIFIER "com.srswow.wrapper.vst3"
   BUNDLE_VERSION "${PROJECT_VERSION}"
   WINDOWS_FOLDER_VST3 FALSE
   ASSET_OUTPUT_DIRECTORY "${SRS_OUTPUT_DIR}"
)
target_sources(SRSWOW_VST3 PRIVATE $<TARGET_OBJECTS:srswow_clap_impl>)
target_link_libraries(SRSWOW_VST3 PRIVATE ole32 user32 gdi32 comdlg32 comctl32 version)
if(CMAKE_SIZEOF_VOID_P EQUAL 4)
   # 32-bit VST3 hosts look up the undecorated name of the stdcall factory export.
   target_sources(SRSWOW_VST3 PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/cmake/vst3-x86.def")
endif()
set_target_properties(SRSWOW_VST3 PROPERTIES PREFIX "")
