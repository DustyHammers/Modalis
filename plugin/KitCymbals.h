// KitCymbals.h — the kit cymbals: Cymbalis's cymbals playing in Modalis's kit (plan step 3; Kris,
// 2026-12-08). Each kit cymbal is one cymbalis::CymbalInstrument, all of them sharing one preset
// library (third_party/cymbalis, docs/INSTRUMENT.md there), and its MIDI works exactly as in
// Cymbalis: each has its own cymbalis::NoteMap (Cymbalis's default notes, a note per row of each
// note set, MIDI learn, the hi-hat pedal's CC read on every channel, the sticks per preset) on its
// own MIDI channel. A kit cymbal is on or off, and an on kit cymbal plays one of Cymbalis's presets;
// these, its note map's settings, its sizzle-chain switches and its five values are session state
// (docs/PLUGIN.md, "The kit cymbals").
//
// Names: in Cymbalis a "slot" is a row (BELL, BOW, EDGE, BELL2, BOW2, RIM: cymbalis::kSlots); in
// Modalis the kit's cymbal positions are kit cymbals.
#pragma once

#include "KitMap.h"
#include "SlotTable.h" // Cymbalis's presets and rows (third_party/cymbalis/shared/cymbal)

#include <array>
#include <string_view>

namespace tympanis
{

constexpr int kNumKitCymbals = 10;
constexpr int kCymbalRows = cymbalis::kNumSlots; // BELL, BOW, EDGE, BELL2, BOW2, RIM

struct KitCymbalInfo
{
    const char* key;    // saved-state key
    const char* preset; // its default preset (a cymbalis::kPresets id), nullptr: none
    bool on;            // on by default
    int channel;        // its default MIDI channel
};

// The default kit (Kris, 2026-12-08): all nine presets, one per kit cymbal in Cymbalis's preset
// order, on channels 1-9 in kit order; kit cymbal 10 empty (no preset, off) on Cymbalis's default
// channel (16). The drums stay on channel 10. Every kit cymbal starts with Cymbalis's default
// notes (BELL 60, BOW 62, EDGE 64, BELL2 61, BOW2 63, RIM 65; the hi-hat its own), so each needs a
// channel of its own.
static_assert(cymbalis::kNumPresets == 9, "the default kit has one kit cymbal per preset");
constexpr std::array<KitCymbalInfo, kNumKitCymbals> kKitCymbals { {
    { "cymbal1", "nova_ride", true, 1 },
    { "cymbal2", "stine_flat_ride", true, 2 },
    { "cymbal3", "hammered_thin_ride", true, 3 },
    { "cymbal4", "swish", true, 4 },
    { "cymbal5", "raven", true, 5 },
    { "cymbal6", "paperthin", true, 6 },
    { "cymbal7", "azcrash", true, 7 },
    { "cymbal8", "crash18", true, 8 },
    { "cymbal9", "hihat", true, 9 },
    { "cymbal10", nullptr, false, cymbalis::kDefaultMidiChannel },
} };

// The hi-hat pedal's CC (exactly as Cymbalis: the mod wheel by default, any CC can be chosen,
// read on every channel), one per kit cymbal (its note map's); session state.
constexpr int kDefaultPedalCc = cymbalis::kDefaultPedalCc;

// A preset's index in cymbalis::kPresets by its id, or -1 (nullptr or not a preset).
inline int cymbalPresetIndex(const char* id)
{
    if (id == nullptr) return -1;
    for (size_t k = 0; k < cymbalis::kPresets.size(); ++k)
        if (std::string_view(cymbalis::kPresets[k].id) == id) return (int) k;
    return -1;
}

// A kit cymbal's five values (session state, not host parameters): Cymbalis's five parameters,
// with their ranges and defaults (Cymbalis's docs/UI_SPEC.md section 9) and their parameter IDs as
// saved-state keys.
enum class CymbalValue
{
    velocitySensitivity, // 0 .. 1 (100 %)
    volumeDb,            // -60 .. +6 dB (0 dB)
    pan,                 // -1 (left) .. +1 (right) (centre)
    blend1,              // Blend Position 1, 0 .. 1 (0)
    blend2               // Blend Position 2, 0 .. 1 (0)
};
struct CymbalValueInfo
{
    const char* key;
    float min, max, def;
};
constexpr std::array<CymbalValueInfo, 5> kCymbalValues { {
    { "velocity_sensitivity", 0.0f, 1.0f, 1.0f },
    { "volume_db", -60.0f, 6.0f, 0.0f },
    { "pan", -1.0f, 1.0f, 0.0f },
    { "blend_1", 0.0f, 1.0f, 0.0f },
    { "blend_2", 0.0f, 1.0f, 0.0f },
} };

// The cymbals' types (Kris, 2026-12-09): the CYMBAL tab's dropdown lists the presets of the selected
// kit cymbal's type, under the type's name; the line under it names the type. One line per preset, by
// its id (a preset with none is a ride): the 22" SWISH is a ride for now (whether it gets a china type
// of its own is Kris's to decide).
enum class CymbalType { ride, crash, hiHats };
struct CymbalTypeInfo
{
    const char* name;   // the line under the dropdown: "RIDE  ·  KIT CYMBAL 1"
    const char* plural; // the dropdown's header
};
constexpr std::array<CymbalTypeInfo, 3> kCymbalTypes { {
    { "RIDE", "RIDES" },
    { "CRASH", "CRASHES" },
    { "HI HATS", "HI HATS" },
} };
struct PresetTypeLine
{
    const char* preset; // a cymbalis::kPresets id
    CymbalType type;
};
constexpr std::array<PresetTypeLine, cymbalis::kNumPresets> kPresetTypes { {
    { "nova_ride", CymbalType::ride },          // 20" MEDIUM NOVA RIDE
    { "stine_flat_ride", CymbalType::ride },    // 20" THIN FLAT RIDE
    { "hammered_thin_ride", CymbalType::ride }, // 20" PAPER-THIN RIDE
    { "swish", CymbalType::ride },              // 22" SWISH (a ride for now)
    { "raven", CymbalType::ride },              // 22" RAVEN MEDIUM-THIN RIDE
    { "paperthin", CymbalType::ride },          // 24" EXTRA PAPER-THIN RIDE
    { "azcrash", CymbalType::crash },           // 16" THIN CRASH
    { "crash18", CymbalType::crash },           // 18" MEDIUM-THIN CRASH
    { "hihat", CymbalType::hiHats },            // 14" HI HATS
} };

// A preset's type (kPresetTypes; a preset with no line there is a ride).
inline CymbalType cymbalType(int preset)
{
    if (preset < 0 || preset >= cymbalis::kNumPresets) return CymbalType::ride;
    for (const auto& line : kPresetTypes)
        if (std::string_view(line.preset) == cymbalis::kPresets[(size_t) preset].id) return line.type;
    return CymbalType::ride;
}

} // namespace tympanis
