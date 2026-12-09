// KitCymbals.h — the kit cymbals: Cymbalis's cymbals playing in Modalis's kit (plan step 3; Kris,
// 2026-12-08). Each kit cymbal is one cymbalis::CymbalInstrument, all of them sharing one preset
// library (third_party/cymbalis, docs/INSTRUMENT.md there). A kit cymbal is on or off, and an on
// kit cymbal plays one of Cymbalis's presets; both are session state, as are its channel, the note
// of each of its rows, its sticks, its sizzle-chain switch and its five values (docs/PLUGIN.md,
// "The kit cymbals").
//
// Names: in Cymbalis a "slot" is a row (BELL, BOW, EDGE, BELL2, BOW2, RIM: cymbalis::kSlots); in
// Modalis the kit's cymbal positions (hi-hat, crash 1, ...) are kit cymbals.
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
    const char* key;      // saved-state key
    const char* name;     // display name
    const char* preset;   // its default preset (a cymbalis::kPresets id), nullptr: none
    bool on;              // on by default
    std::array<int, kCymbalRows> notes; // default note of each row (kNoteNone: none), on the kit channel
};

// The default kit, on General MIDI's cymbal notes, every kit cymbal on the kit channel (10) (Kris,
// 2026-12-08). A row the table doesn't list has no note. GM 44 (pedal hi-hat) and 55 (splash) stay
// free. 20" PAPER-THIN RIDE, 22" RAVEN MEDIUM-THIN RIDE and 24" EXTRA PAPER-THIN RIDE can be
// chosen for any kit cymbal. Rows: BELL, BOW (the hi-hat shows it as TIP), EDGE, BELL2, BOW2, RIM.
constexpr std::array<KitCymbalInfo, kNumKitCymbals> kKitCymbals { {
    { "hihat",    "Hi-hat",    "hihat",           true,  { kNoteNone, 42, 46, kNoteNone, kNoteNone, kNoteNone } },
    { "crash1",   "Crash 1",   "azcrash",         true,  { kNoteNone, kNoteNone, 49, kNoteNone, kNoteNone, kNoteNone } },
    { "crash2",   "Crash 2",   "crash18",         true,  { kNoteNone, kNoteNone, 57, kNoteNone, kNoteNone, kNoteNone } },
    { "ride",     "Ride",      "nova_ride",       true,  { 53, 51, 59, kNoteNone, kNoteNone, kNoteNone } },
    { "china",    "China",     "swish",           true,  { kNoteNone, kNoteNone, 52, kNoteNone, kNoteNone, kNoteNone } },
    { "ride2",    "Ride 2",    "stine_flat_ride", false, { kNoteNone, kNoteNone, kNoteNone, kNoteNone, kNoteNone, kNoteNone } },
    { "cymbal7",  "Cymbal 7",  nullptr,           false, { kNoteNone, kNoteNone, kNoteNone, kNoteNone, kNoteNone, kNoteNone } },
    { "cymbal8",  "Cymbal 8",  nullptr,           false, { kNoteNone, kNoteNone, kNoteNone, kNoteNone, kNoteNone, kNoteNone } },
    { "cymbal9",  "Cymbal 9",  nullptr,           false, { kNoteNone, kNoteNone, kNoteNone, kNoteNone, kNoteNone, kNoteNone } },
    { "cymbal10", "Cymbal 10", nullptr,           false, { kNoteNone, kNoteNone, kNoteNone, kNoteNone, kNoteNone, kNoteNone } },
} };

// The hi-hat pedal's CC (exactly as Cymbalis: the mod wheel by default, any CC can be chosen,
// read on every channel); session state.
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

} // namespace tympanis
