cmake_minimum_required(VERSION 3.22)

# Must be set before project(): the plugin runs on macOS 11 and later (as Cymbalis).
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")

project(Modalis VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(MODALIS_BUILD_PLUGIN "Build the JUCE plugin (VST3/AU)" ON)

# The shared job pool, from the Cymbalis submodule (third_party/cymbalis, pinned to a Cymbalis
# commit Kris has heard; docs/BUILDS.md "The Cymbalis submodule"; never edited here; its self-test
# dhpool_selftest comes with it), then the engine and console tools (no JUCE).
add_subdirectory(third_party/cymbalis/shared/dhpool)
add_subdirectory(plugin/dsp)
add_subdirectory(tools/modalis_render)

if(NOT MODALIS_BUILD_PLUGIN)
    return()
endif()

include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        7.0.12
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(JUCE)

if(APPLE)
    set(MODALIS_FORMATS VST3 AU)
else()
    set(MODALIS_FORMATS VST3)   # Linux is only used for local compile checks
endif()

juce_add_plugin(Modalis
    COMPANY_NAME                "DHammers"
    BUNDLE_ID                   "com.dhammers.modalis"
    PLUGIN_MANUFACTURER_CODE    Dham
    PLUGIN_CODE                 Mdls
    PRODUCT_NAME                "Modalis"
    FORMATS                     ${MODALIS_FORMATS}
    IS_SYNTH                    TRUE
    NEEDS_MIDI_INPUT            TRUE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     FALSE
    VST3_CATEGORIES             Instrument Drum
    AU_MAIN_TYPE                kAudioUnitType_MusicDevice
)

# The baked kit. The JSON bakes in resources/bake/ (tools/bake_kit.py) are the source; at build
# time tools/pack_bake packs each into the compact form the plugin embeds (plugin/PackedBake.h,
# docs/BUILDS.md), as Cymbalis does with its presets.
juce_add_console_app(ModalisPackBake PRODUCT_NAME "modalis_pack_bake")
target_sources(ModalisPackBake PRIVATE tools/pack_bake/main.cpp plugin/PackedBake.cpp)
target_include_directories(ModalisPackBake PRIVATE plugin)
target_compile_definitions(ModalisPackBake PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(ModalisPackBake
    PRIVATE
        modalis_engine
        juce::juce_core
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)

# The kit's engine drums (tools/bake_kit.py KIT): Snare 3 and snare3_off are the Snare at PICCOLO.
set(MODALIS_BAKE_KEYS kit kick1 kick2 snare1 snare2 snare4 snare4_off tom1 tom2 tom3 tom4 tom5 tom6 gong octo1 octo2 octo3 octo4 snare3 snare3_off)
set(MODALIS_RESOURCES)
foreach(key ${MODALIS_BAKE_KEYS})
    set(json "${CMAKE_CURRENT_SOURCE_DIR}/resources/bake/${key}.bake.json")
    set(packed "${CMAKE_CURRENT_BINARY_DIR}/bake/${key}.bake.pack")
    add_custom_command(OUTPUT "${packed}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/bake"
        COMMAND ModalisPackBake "${json}" "${packed}"
        DEPENDS ModalisPackBake "${json}"
        COMMENT "Packing ${key}.bake.json"
        VERBATIM)
    list(APPEND MODALIS_RESOURCES "${packed}")
endforeach()

# The editor's artwork and fonts (docs/UI.md).
list(APPEND MODALIS_RESOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/resources/ui/MODALIS_Background.png"
    "${CMAKE_CURRENT_SOURCE_DIR}/resources/ui/Carlito-Regular.ttf"
    "${CMAKE_CURRENT_SOURCE_DIR}/resources/ui/PinyonScript-Regular.ttf"
)

juce_add_binary_data(ModalisBinaryData
    HEADER_NAME BinaryData.h
    NAMESPACE BinaryData
    SOURCES ${MODALIS_RESOURCES}
)
set_target_properties(ModalisBinaryData PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_sources(Modalis PRIVATE
    plugin/PluginProcessor.cpp
    plugin/PackedBake.cpp
    plugin/PluginEditor.cpp
    plugin/ui/UiAssets.cpp
    plugin/ui/DrumModel.cpp
    plugin/ui/WireRaster.cpp
    plugin/ui/WireView.cpp
)
target_include_directories(Modalis PRIVATE plugin)

target_compile_definitions(Modalis PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    # No "Made with JUCE" splash on load (Kris, 2026-11-25; as Cymbalis). The JUCE licence that
    # allows it is Kris's to settle (docs/BUILDS.md).
    JUCE_DISPLAY_SPLASH_SCREEN=0
)

# Rosetta 2 cannot run AVX: keep the x86_64 slice at SSE4.1 (as Cymbalis).
if(APPLE)
    target_compile_options(Modalis PRIVATE -Xarch_x86_64 -msse4.1)
endif()

target_link_libraries(Modalis
    PRIVATE
        ModalisBinaryData
        modalis_engine
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

# Console host for the processor checks, the CPU figure and renders through processBlock.
juce_add_console_app(ModalisHostTest PRODUCT_NAME "modalis_hosttest")
target_sources(ModalisHostTest PRIVATE tools/modalis_hosttest/main.cpp)
target_include_directories(ModalisHostTest PRIVATE plugin)
target_compile_definitions(ModalisHostTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(ModalisHostTest
    PRIVATE
        Modalis
        modalis_engine
        juce::juce_audio_formats
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)

# Renders the editor's pages to PNG files (docs/UI.md), for checking the UI.
juce_add_console_app(ModalisSnapshot PRODUCT_NAME "modalis_snapshot")
target_sources(ModalisSnapshot PRIVATE tools/modalis_snapshot/main.cpp)
target_include_directories(ModalisSnapshot PRIVATE plugin)
target_compile_definitions(ModalisSnapshot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(ModalisSnapshot
    PRIVATE
        Modalis
        modalis_engine
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)
