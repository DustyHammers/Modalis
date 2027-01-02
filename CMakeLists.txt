cmake_minimum_required(VERSION 3.22)

# Must be set before project(): the plugin runs on macOS 11 and later (as Cymbalis).
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")

project(Modalis VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(MODALIS_BUILD_PLUGIN "Build the JUCE plugin (VST3/AU)" ON)

# The shared job pool, from the Cymbalis submodule (third_party/cymbalis, pinned to a Cymbalis
# commit Kris has heard; docs/BUILDS.md "The Cymbalis submodule"; never edited here; its self-test
# dhpool_selftest comes with it), then the cymbals from the same submodule (below), then the
# drum engine and console tools (no JUCE).
set(MODALIS_CYMBALIS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/cymbalis")
add_subdirectory(third_party/cymbalis/shared/dhpool)
# dhbundle (Cymbalis's shared/dhbundle, since the pin at 438003d): the packed kit and presets are files in each
# plugin bundle's resources folder, found from the plugin's own code (docs/BUILDS.md, "Packs in the bundle").
# Its self-test is Cymbalis's (run in Cymbalis's CI), not built here.
set(DHBUNDLE_BUILD_TESTS OFF)
add_subdirectory(third_party/cymbalis/shared/dhbundle)

# The cymbals: Cymbalis's engine (plugin/dsp: cymbalis_engine, cymbalis_fast) and its instrument
# layer (shared/cymbal: cymbalis_instrument, which links the system zlib), in that order after
# dhpool, as Cymbalis's docs/INSTRUMENT.md section 7 says. With the tuning hand-over, as
# Cymbalis's default build (CYMBALIS_TUNING, a public definition of cymbalis_fast). Their compiler
# rules come with their targets and are not overridden here. Only what Modalis links is built
# (EXCLUDE_FROM_ALL: not Cymbalis's profiling engine, its engine pool or its layer test).
set(CYMBALIS_WITH_TUNING ON)
set(CYMBALIS_INSTRUMENT_TESTS OFF)
add_subdirectory(third_party/cymbalis/plugin/dsp EXCLUDE_FROM_ALL)
add_subdirectory(third_party/cymbalis/shared/cymbal EXCLUDE_FROM_ALL)

add_subdirectory(plugin/dsp)
add_subdirectory(tools/modalis_render)
# The cymbals bit for bit as Cymbalis plays them (docs/BUILDS.md, "The cymbals' identity check"):
# a driver of Modalis's own, without JUCE, built here and against Cymbalis's own root build.
add_subdirectory(tools/cymbal_identity)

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

# The cymbal page as shared components, from the same submodule (shared/cymbal_ui:
# cymbalis_cymbal_ui; Cymbalis's docs/CYMBAL_PAGE.md): after shared/cymbal, whose instrument layer
# it needs, and after JUCE. An INTERFACE library: its sources compile inside the target that links
# it (the plugin, below), with that target's JUCE modules and flags, as in Cymbalis's own build.
add_subdirectory(third_party/cymbalis/shared/cymbal_ui)
# The tuning files in the bundle (Cymbalis #142, its shared/cymbal_tuning: cymbalis_tuning_files; Cymbalis's
# docs/TUNING.md, "Tuning files in the bundle"): a tuning file saved by Cymbalis's TUNING page in a Modalis bundle's
# Contents/Resources/tuning overrides that preset's bake in the kit cymbals, read by Cymbalis's own code. An INTERFACE
# library: its sources compile inside the target that links it (the plugin), as the cymbal page's.
add_subdirectory(third_party/cymbalis/shared/cymbal_tuning)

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
# time tools/pack_bake packs the whole kit into the compact form the plugin reads (plugin/PackedBake.h,
# format 2, docs/BUILDS.md): <build>/bake/<key>.bake.pack for each and <build>/bake/shapes.pack, the kit's
# grids' columns stored once (since 2026-12-28), copied into each plugin bundle's Contents/Resources/kit
# (below; compiled into the code until 2026-12-26).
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

# The kit's engine drums (tools/bake_kit.py KIT): Snare 3 and snare3_off are the Snare at PICCOLO; the roto-toms last.
set(MODALIS_BAKE_KEYS kit kick1 kick2 snare1 snare2 snare4 snare4_off tom1 tom2 tom3 tom4 tom5 tom6 gong octo1 octo2 octo3 octo4 snare3 snare3_off roto8 roto10 roto12 snarecu snarecu_off tom15 kick3 kick4)
# One packer run makes them all: the shapes are the whole kit's, so every pack follows every bake.
set(MODALIS_BAKE_JSONS)
set(MODALIS_PACKED_KIT "${CMAKE_CURRENT_BINARY_DIR}/bake/shapes.pack")
foreach(key ${MODALIS_BAKE_KEYS})
    list(APPEND MODALIS_BAKE_JSONS "${CMAKE_CURRENT_SOURCE_DIR}/resources/bake/${key}.bake.json")
    list(APPEND MODALIS_PACKED_KIT "${CMAKE_CURRENT_BINARY_DIR}/bake/${key}.bake.pack")
endforeach()
add_custom_command(OUTPUT ${MODALIS_PACKED_KIT}
    COMMAND ModalisPackBake --kit "${CMAKE_CURRENT_BINARY_DIR}/bake" ${MODALIS_BAKE_JSONS}
    DEPENDS ModalisPackBake ${MODALIS_BAKE_JSONS}
    COMMENT "Packing the kit (its bakes and shapes)"
    VERBATIM)

# The cymbals' presets: Cymbalis's JSON bakes, from the submodule, packed by Cymbalis's own
# packer (its tools/pack_bake and plugin/PackedBake.cpp, built here as Cymbalis builds it: a JUCE
# console app, CymbalisPackBake) into the form Cymbalis embeds, which the instrument layer unpacks
# (docs/BUILDS.md, "The cymbals' presets"). Never copies of the bakes. ModalisPackBake (above)
# stays the drums' packer.
juce_add_console_app(CymbalisPackBake PRODUCT_NAME "cymbalis_pack_bake")
target_sources(CymbalisPackBake PRIVATE "${MODALIS_CYMBALIS}/tools/pack_bake/main.cpp" "${MODALIS_CYMBALIS}/plugin/PackedBake.cpp")
target_include_directories(CymbalisPackBake PRIVATE "${MODALIS_CYMBALIS}/plugin")
target_compile_definitions(CymbalisPackBake PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(CymbalisPackBake
    PRIVATE
        cymbalis_engine
        juce::juce_core
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)

# Cymbalis's presets (its kPresets, shared/cymbal/SlotTable.h; modalis_hosttest checks every one
# loads): one bake each, and a preset made of parts one bake per part (Cymbalis's partBakeFile: 20" 13"
# 9" PRIMAL STACK's three since Cymbalis #117, the two CHIME STACKS' two each, #116; the three SPLASHES and 18" CHINA LOW, #118 and #119;
# 20" HEAVY EARTH RIDE, #136; 14" MEDIUM-THIN HI HATS, 14" MEDIUM TURK HI HATS and 21" MEDIUM TURK RIDE, #149, #151, #153;
# 14" HI HATS, 15" RAVEN HIHATS and 14" THIN DARK HI HATS gone, #152), the list Cymbalis's own CMakeLists.txt packs.
# A part delta (the chime stacks' chimes: Cymbalis's plugin/dsp/PartDelta.h) is
# packed as it is, checked against the base bake it names, and packed again when either changes, as
# Cymbalis does. Their packed names (nova_ride.bake.pack, ...) are files in <build>/presets, copied into each
# plugin bundle's Contents/Resources/presets (below), a folder apart from the drums'; none may be a drum's all the same.
set(MODALIS_CYMBAL_PRESETS nova_ride stine_flat_ride hammered_thin_ride swish raven paperthin azcrash crash18
    primal_stack_china primal_stack_hats primal_stack_chime
    chime_stack_9_6_chime_9 chime_stack_9_6_chime_6 chime_stack_10_7_chime_10 chime_stack_10_7_chime_7
    splash_10 splash_8 splash_6 china_18_low thin_dark_crash_18
    medium_thin_hihats_14 medium_turk_hihats_14
    heavy_earth_ride medium_turk_ride_21)
set(MODALIS_PACKED_PRESETS)
foreach(preset ${MODALIS_CYMBAL_PRESETS})
    if(preset IN_LIST MODALIS_BAKE_KEYS)
        message(FATAL_ERROR "Cymbalis preset ${preset} has a drum's packed name (${preset}.bake.pack)")
    endif()
    set(json "${MODALIS_CYMBALIS}/resources/presets/${preset}.bake.json")
    set(packed "${CMAKE_CURRENT_BINARY_DIR}/presets/${preset}.bake.pack")
    set(base_json)
    file(READ "${json}" head LIMIT 200)
    if(head MATCHES "\"format\": *\"cymbalis-part-delta\"")
        file(READ "${json}" delta_text)
        string(JSON base_file GET "${delta_text}" base file)
        set(base_json "${MODALIS_CYMBALIS}/resources/presets/${base_file}")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${json}")
    endif()
    add_custom_command(OUTPUT "${packed}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/presets"
        COMMAND CymbalisPackBake "${json}" "${packed}"
        DEPENDS CymbalisPackBake "${json}" ${base_json}
        COMMENT "Packing Cymbalis's ${preset}.bake.json"
        VERBATIM)
    list(APPEND MODALIS_PACKED_PRESETS "${packed}")
endforeach()
add_custom_target(ModalisPacks DEPENDS ${MODALIS_PACKED_KIT} ${MODALIS_PACKED_PRESETS})

# The editor's artwork and fonts (docs/UI.md): the only data compiled into the code.
set(MODALIS_RESOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/resources/ui/MODALIS_Background.png"
    "${CMAKE_CURRENT_SOURCE_DIR}/resources/ui/Jost-Regular.ttf"
    "${CMAKE_CURRENT_SOURCE_DIR}/resources/ui/Jost-Light.ttf"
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
    plugin/ui/CymbalTab.cpp
    plugin/ui/CymbalWire.cpp
    plugin/ui/DrumModel.cpp
    plugin/ui/FaceOn.cpp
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
        dhbundle # the packs' folder in the plugin's bundle (Cymbalis's shared/dhbundle)
        cymbalis_tuning_files # the tuning files in the bundle (Cymbalis's shared/cymbal_tuning)
        modalis_engine
        cymbalis_cymbal_ui # the cymbal page's sources (shared/cymbal_ui), before the instrument layer it needs
        cymbalis_instrument # the cymbals (it links cymbalis_fast, Cymbalis's engine)
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

# The packs in each format's bundle (docs/BUILDS.md, "Packs in the bundle"; Cymbalis #141's way): the drums' kit in
# <bundle>/Contents/Resources/kit, the kit cymbals' presets in <bundle>/Contents/Resources/presets, one copy for every
# architecture, beside the code (Contents/MacOS on macOS, Contents/<arch>-linux on Linux), not compiled into it (where
# a universal binary carried them once per architecture). Each format's copy step runs before its plugin target, so
# its ad-hoc signature (JUCE's, and CI's) covers them, and again whenever a pack changes; the folders are emptied
# first, so a pack no longer built doesn't stay. The same step makes the bundle's empty tuning folder,
# Contents/Resources/tuning (Cymbalis's docs/TUNING.md, "Tuning files in the bundle"), where Kris puts a tuning file
# saved in Cymbalis to override that preset's bake in the kit cymbals; nothing is copied into it and it is never emptied.
foreach(format IN LISTS MODALIS_FORMATS)
    set(plugin_target Modalis_${format})
    set(kit_dest "$<TARGET_FILE_DIR:${plugin_target}>/../Resources/kit")
    set(presets_dest "$<TARGET_FILE_DIR:${plugin_target}>/../Resources/presets")
    set(tuning_dest "$<TARGET_FILE_DIR:${plugin_target}>/../Resources/tuning")
    set(stamp "${CMAKE_CURRENT_BINARY_DIR}/bake/${format}.copied")
    add_custom_command(OUTPUT "${stamp}"
        COMMAND "${CMAKE_COMMAND}" -E rm -rf "${kit_dest}" "${presets_dest}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${kit_dest}" "${presets_dest}" "${tuning_dest}"
        COMMAND "${CMAKE_COMMAND}" -E copy ${MODALIS_PACKED_KIT} "${kit_dest}"
        COMMAND "${CMAKE_COMMAND}" -E copy ${MODALIS_PACKED_PRESETS} "${presets_dest}"
        COMMAND "${CMAKE_COMMAND}" -E touch "${stamp}"
        DEPENDS ${MODALIS_PACKED_KIT} ${MODALIS_PACKED_PRESETS}
        COMMENT "Copying the packed kit and presets into the ${format} bundle (its tuning folder made)"
        VERBATIM)
    add_custom_target(${plugin_target}_Packs DEPENDS "${stamp}")
    add_dependencies(${plugin_target} ${plugin_target}_Packs)
endforeach()

# The tools that link the processor run outside a plugin bundle: they read the build's folders, handed to the
# processor at start (TympanisProcessor::setPackFoldersForTools), never set in the plugin.
set(MODALIS_TOOL_DEFINITIONS
    MODALIS_TOOL_KIT_DIR="${CMAKE_CURRENT_BINARY_DIR}/bake"
    MODALIS_TOOL_PRESETS_DIR="${CMAKE_CURRENT_BINARY_DIR}/presets")

# Console host for the processor checks, the CPU figure and renders through processBlock.
juce_add_console_app(ModalisHostTest PRODUCT_NAME "modalis_hosttest")
target_sources(ModalisHostTest PRIVATE tools/modalis_hosttest/main.cpp)
target_include_directories(ModalisHostTest PRIVATE plugin)
target_compile_definitions(ModalisHostTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 ${MODALIS_TOOL_DEFINITIONS})
add_dependencies(ModalisHostTest ModalisPacks)
target_link_libraries(ModalisHostTest
    PRIVATE
        Modalis
        modalis_engine
        cymbalis_instrument
        cymbalis_cymbal_ui
        juce::juce_audio_formats
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)

# The editor in a real window, timed: idle, busy, a resize drag, OpenGL (docs/UI.md, "Drawing times").
juce_add_gui_app(ModalisUiTiming PRODUCT_NAME "modalis_uitiming")
target_sources(ModalisUiTiming PRIVATE tools/modalis_uitiming/main.cpp)
target_include_directories(ModalisUiTiming PRIVATE plugin)
target_compile_definitions(ModalisUiTiming PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 ${MODALIS_TOOL_DEFINITIONS})
add_dependencies(ModalisUiTiming ModalisPacks)
target_link_libraries(ModalisUiTiming
    PRIVATE
        Modalis
        modalis_engine
        cymbalis_instrument
        cymbalis_cymbal_ui
        juce::juce_audio_utils
        juce::juce_opengl
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)

# Renders the editor's pages to PNG files (docs/UI.md), for checking the UI.
juce_add_console_app(ModalisSnapshot PRODUCT_NAME "modalis_snapshot")
target_sources(ModalisSnapshot PRIVATE tools/modalis_snapshot/main.cpp)
target_include_directories(ModalisSnapshot PRIVATE plugin)
target_compile_definitions(ModalisSnapshot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 ${MODALIS_TOOL_DEFINITIONS})
add_dependencies(ModalisSnapshot ModalisPacks)
target_link_libraries(ModalisSnapshot
    PRIVATE
        Modalis
        modalis_engine
        cymbalis_instrument
        cymbalis_cymbal_ui
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)

# modalis_bundlecheck: a built bundle carries the build's packed kit and presets and plays from them, the bundle hosted
# with JUCE's plugin hosting (tools/modalis_bundlecheck/main.cpp; docs/BUILDS.md, "Packs in the bundle"). CI runs it
# on both formats of every build, after signing.
juce_add_console_app(ModalisBundleCheck PRODUCT_NAME "modalis_bundlecheck")
target_sources(ModalisBundleCheck PRIVATE tools/modalis_bundlecheck/main.cpp)
target_compile_definitions(ModalisBundleCheck PRIVATE
    JUCE_PLUGINHOST_VST3=1
    JUCE_PLUGINHOST_AU=1
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
)
if(APPLE)
    target_compile_options(ModalisBundleCheck PRIVATE -Xarch_x86_64 -msse4.1)
endif()
target_link_libraries(ModalisBundleCheck
    PRIVATE
        juce::juce_audio_processors
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)
