# Cross-compile CMake targets for Windows using Zig's bundled clang/lld.
# Pass -DZIG=/path/to/zig -DZIG_TARGET=x86_64-windows.win7-gnu (or x86-windows.win7-gnu).
# The .win7 target pins _WIN32_WINNT to 0x0601 for Zig's bundled libc++ as well,
# so std::chrono does not import GetSystemTimePreciseAsFileTime (Windows 8+).

if(NOT ZIG)
   if(DEFINED ENV{ZIG})
      set(ZIG "$ENV{ZIG}")
   else()
      find_program(ZIG zig REQUIRED)
   endif()
endif()

if(NOT ZIG_TARGET)
   set(ZIG_TARGET x86_64-windows.win7-gnu)
endif()

if(ZIG_TARGET MATCHES "^x86_64-windows[.-]")
   set(CMAKE_SYSTEM_PROCESSOR AMD64)
   set(_srs_cpu_args "")
elseif(ZIG_TARGET MATCHES "^x86-windows[.-]")
   set(CMAKE_SYSTEM_PROCESSOR X86)
   if(NOT ZIG_CPU)
      set(ZIG_CPU pentium4)
   endif()
   set(_srs_cpu_args "-mcpu=${ZIG_CPU}")
else()
   message(FATAL_ERROR "Unsupported ZIG_TARGET: ${ZIG_TARGET}")
endif()

set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_VERSION 6.1)

set(_srs_tool_dir "${CMAKE_BINARY_DIR}/zig-tools")
file(MAKE_DIRECTORY "${_srs_tool_dir}")

if(CMAKE_HOST_WIN32)
   # Windows cannot execute the POSIX wrapper scripts below.  Drive the Zig
   # driver directly: ARG1 selects the "cc"/"c++" subcommand and the target
   # flags are prepended to every compile and link command.
   set(CMAKE_C_COMPILER "${ZIG}")
   set(CMAKE_CXX_COMPILER "${ZIG}")
   set(CMAKE_C_COMPILER_ARG1 "cc")
   set(CMAKE_CXX_COMPILER_ARG1 "c++")
   set(CMAKE_C_FLAGS_INIT "-target ${ZIG_TARGET} ${_srs_cpu_args}")
   set(CMAKE_CXX_FLAGS_INIT "-target ${ZIG_TARGET} ${_srs_cpu_args}")
else()
   # CMake needs an executable path for each compiler, so wrap the two Zig
   # driver subcommands with tiny scripts.  Quoting handles spaces in ZIG.
   file(WRITE "${_srs_tool_dir}/zig-cc.sh"
      "#!/bin/sh\nexec \"${ZIG}\" cc -target ${ZIG_TARGET} ${_srs_cpu_args} \"$@\"\n")
   file(WRITE "${_srs_tool_dir}/zig-cxx.sh"
      "#!/bin/sh\nexec \"${ZIG}\" c++ -target ${ZIG_TARGET} ${_srs_cpu_args} \"$@\"\n")
   file(CHMOD "${_srs_tool_dir}/zig-cc.sh" "${_srs_tool_dir}/zig-cxx.sh"
      PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)

   set(CMAKE_C_COMPILER "${_srs_tool_dir}/zig-cc.sh")
   set(CMAKE_CXX_COMPILER "${_srs_tool_dir}/zig-cxx.sh")
endif()
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
