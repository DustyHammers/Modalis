# modalis_render — console renderer (engine checks and the CPU figure; no JUCE).

add_executable(modalis_render main.cpp)
target_link_libraries(modalis_render PRIVATE modalis_engine)

if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(modalis_render PRIVATE -O2 -Wall -Wextra)
endif()
if(APPLE)
    target_compile_options(modalis_render PRIVATE "SHELL:-Xarch_x86_64 -msse4.1")
endif()
