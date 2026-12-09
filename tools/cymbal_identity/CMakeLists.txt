# modalis_cymbal_identity — the cymbals bit for bit as Cymbalis builds and plays them (docs/BUILDS.md,
# "The cymbals' identity check"): a fixed script on every preset through cymbalis::CymbalInstrument,
# printing a hash of every output sample's bits. Plain C++17, no JUCE: Cymbalis's instrument layer only.
#
# One source, built two ways (CI builds both in one job and compares what they print):
#  - in Modalis's build tree: the root CMakeLists.txt adds this directory after the cymbal targets;
#  - on its own, against Cymbalis's own root CMakeLists.txt, without its plugin and so without JUCE:
#        cmake -S tools/cymbal_identity -B build-cymref -DCYMBALIS_BUILD_PLUGIN=OFF [the same options]
#    which adds third_party/cymbalis exactly as Cymbalis builds itself.
cmake_minimum_required(VERSION 3.22)

if(NOT TARGET cymbalis_instrument)
    # on its own: Cymbalis's root, as Cymbalis's own CI configures it for its JUCE-free build
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
    project(ModalisCymbalIdentity LANGUAGES C CXX)
    set(CMAKE_CXX_STANDARD 17)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    option(CYMBALIS_BUILD_PLUGIN "Cymbalis's plugin (JUCE): off here" OFF)
    if(CYMBALIS_BUILD_PLUGIN)
        message(FATAL_ERROR "build this against Cymbalis without its plugin: -DCYMBALIS_BUILD_PLUGIN=OFF")
    endif()
    add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../../third_party/cymbalis" cymbalis EXCLUDE_FROM_ALL)
endif()

add_executable(modalis_cymbal_identity main.cpp)
target_link_libraries(modalis_cymbal_identity PRIVATE cymbalis_instrument)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(modalis_cymbal_identity PRIVATE -O2 -fno-fast-math -Wall -Wextra)
endif()
if(APPLE)
    target_compile_options(modalis_cymbal_identity PRIVATE "SHELL:-Xarch_x86_64 -msse4.1")
endif()
