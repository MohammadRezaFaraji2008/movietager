cmake_minimum_required(VERSION 3.20)
project(MovieTaggerShell LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(MovieTaggerShell SHARED
  src/dllmain.cpp src/Common.cpp src/Thumb.cpp src/Command.cpp exports.def)

target_compile_definitions(MovieTaggerShell PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(MovieTaggerShell PRIVATE /W4 /EHa /permissive- /utf-8)
target_link_libraries(MovieTaggerShell PRIVATE
  mfplat mfreadwrite mfuuid propsys shlwapi gdiplus winsqlite3 shell32 ole32 oleaut32 advapi32 runtimeobject uuid)

# Static CRT: no VC++ redistributable needed inside dllhost/explorer.
set_target_properties(MovieTaggerShell PROPERTIES
  OUTPUT_NAME "MovieTagger.Shell"
  MSVC_RUNTIME_LIBRARY "MultiThreaded")
