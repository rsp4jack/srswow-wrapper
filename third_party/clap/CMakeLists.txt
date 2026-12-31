cmake_minimum_required(VERSION 3.16)
project(clap LANGUAGES C)

# Header-only CLAP SDK target consumed by clap-wrapper.
add_library(clap INTERFACE)
target_include_directories(clap INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_compile_features(clap INTERFACE c_std_11)
