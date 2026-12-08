# modalis_render — console renderer (engine checks and the CPU figure; no JUCE).

add_executable(modalis_render main.cpp)
target_link_libraries(modalis_render PRIVATE modalis_engine)
# the engine's headers as dsp/... (as the plugin includes them), so no other engine's Engine.h or
# Json.h can be picked up by name (the Cymbalis submodule has files of the same names)
target_include_directories(modalis_render PRIVATE ${PROJECT_SOURCE_DIR}/plugin)

if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(modalis_render PRIVATE -O2 -Wall -Wextra)
endif()
if(APPLE)
    target_compile_options(modalis_render PRIVATE "SHELL:-Xarch_x86_64 -msse4.1")
endif()
