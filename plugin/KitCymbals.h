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
#include "Jingles.h"   // Cymbalis's jingle rings: which presets' parts carry one (third_party/cymbalis/shared/cymbal)

#include <array>
#include <string_view>

namespace tympanis
{

constexpr int kNumKitCymbals = 12; // 12 (the kit builder, Kris 2026-12-10; 10 before)
constexpr int kCymbalRows = cymbalis::kNumSlots; // BELL, BOW, EDGE, BELL2, BOW2, RIM

struct KitCymbalInfo
{
    const char* key;    // saved-state key
    const char* preset; // its default preset (a cymbalis::kPresets id), nullptr: none
    bool on;            // on by default
    int channel;        // its default MIDI channel
};

// The default kit (Kris, 2026-12-08): all nine presets, one per kit cymbal in Cymbalis's preset
// order; kit cymbal 10 empty (no preset, off) on Cymbalis's default channel (16) with Cymbalis's
// default notes. General MIDI by default (Kris, 2026-12-10): kit cymbals 1-9 on channel 10 with the
// drums, on the notes of kitCymbalDefaultNote below, so a General MIDI kit plays drums and cymbals;
// each keeps a channel of its own to change, and MIDI learn.
// Cymbalis's first nine presets, one per kit cymbal; the tenth, 20" 13" 9" PRIMAL STACK (Cymbalis #115, 2026-12-12), is
// not in the default kit (Kris, 2026-12-13: the kit builder's MULTI)
// The two CHIME STACKS (Cymbalis #116, 2026-12-14: 9" 6" and 10" 7") the eleventh and twelfth, MULTI too, not in the
// default kit (Kris, 2026-12-14).
// The three SPLASHES (Cymbalis #118: 10", 8", 6") and 18" CHINA LOW (Cymbalis #119), 2026-12-16: the thirteenth to the
// sixteenth, not in the default kit. 18" THIN DARK CRASH (Cymbalis #120), 2026-12-17: the seventeenth, a crash, not in
// the default kit. 20" HEAVY EARTH RIDE (Cymbalis #136), 15" RAVEN HIHATS (#132, #139) and 14" THIN DARK HI HATS (#139),
// with the pin move to Cymbalis 438003d (2026-12-26): presets of the kit builder, not in the default kit (Kris).
// With the pin move to Cymbalis 01a805a (2026-12-30): 14" HI HATS, 15" RAVEN HIHATS and 14" THIN DARK HI HATS gone
// (Cymbalis #152), 14" MEDIUM-THIN HI HATS (#149), 14" MEDIUM TURK HI HATS (#151) and 21" MEDIUM TURK RIDE (#153) new;
// the default kit's hi-hat 14" MEDIUM-THIN HI HATS (Kris, 2026-12-30), the other two kit builder presets.
static_assert(cymbalis::kNumPresets == 20, "Cymbalis's 20 presets: the default kit names its nine by id");
// Only what is seen plays (Kris, 2026-12-14): kit cymbals 3, 4 and 5 have no place on the KIT page in the default
// kit, so they are off; each keeps its preset and its notes, which + ADD gives back when that preset is added.
constexpr std::array<KitCymbalInfo, kNumKitCymbals> kKitCymbals { {
    { "cymbal1", "nova_ride", true, 10 },
    { "cymbal2", "stine_flat_ride", true, 10 },
    { "cymbal3", "hammered_thin_ride", false, 10 },   // off: no place on the KIT page (below)
    { "cymbal4", "swish", false, 10 },
    { "cymbal5", "raven", false, 10 },
    { "cymbal6", "paperthin", true, 10 },
    { "cymbal7", "azcrash", true, 10 },
    { "cymbal8", "crash18", true, 10 },
    { "cymbal9", "medium_thin_hihats_14", true, 10 },
    { "cymbal10", nullptr, false, cymbalis::kDefaultMidiChannel },
    { "cymbal11", nullptr, false, cymbalis::kDefaultMidiChannel },
    { "cymbal12", nullptr, false, cymbalis::kDefaultMidiChannel },
} };

// A kit cymbal the KIT page draws with no pose of its own (the default kit's places, CymbalWire.cpp): exactly the
// ones on by default. Any other kit cymbal is seen only once placed (Pose::placed), and plays only then.
constexpr bool kitCymbalHasDefaultPlace(int k) { return k >= 0 && k < kNumKitCymbals && kKitCymbals[(size_t) k].on; }

// A kit cymbal's default note for a row of a preset's note set (Kris, 2026-12-10, General MIDI on
// channel 10). The main hits on General MIDI's cymbal notes: kit cymbal 1's BOW 51 and BELL 53 (ride
// and ride bell), 2's BOW 59 (ride 2), 4's EDGE 52 (china), 7's EDGE 49 and 8's EDGE 57 (crashes 1
// and 2), the hats' BOW 42 and EDGE 46 (closed and open, Cymbalis's own; how open still follows the
// pedal CC). Every other row in a block of five notes per kit cymbal from 78, in kit cymbal order,
// the same place in each block (BELL, BOW, EDGE, BELL2, BOW2: kit cymbal k's from 78 + 5 (k - 1)),
// a row on a General MIDI note leaving its place empty; kit cymbal 2's RIM (the 20" THIN FLAT
// RIDE's) on 123. A kit cymbal's notes go with the kit cymbal, whichever preset of its type it
// plays; the note set its type can't play (the hats' for 1-8, the others' for 9) has none, so no
// unused note sits on channel 10. General MIDI 44 (the pedal hi-hat) has none: Cymbalis plays FOOT
// from the pedal CC only (a Cymbalis addition, the merge plan). Kit cymbal 10: Cymbalis's defaults.
// No drum's default note is among these (the drums: 30-32, 35-38, 40-50, 60-63, 66, 72-77).
inline int kitCymbalDefaultNote (int kitCymbal, int preset, int row) noexcept
{
    if (kitCymbal < 0 || kitCymbal >= 9)
        return cymbalis::defaultNote (preset, row);
    const bool hatSet = cymbalis::kPresets[(size_t) preset].ownNotes;
    if (hatSet != (kitCymbal == 8))
        return -1;
    if (row == 5) // RIM
        return kitCymbal == 1 ? 123 : -1;
    struct Gm { int k, row, note; };
    constexpr Gm gm[] { { 0, 1, 51 }, { 0, 0, 53 }, { 1, 1, 59 }, { 3, 2, 52 }, { 6, 2, 49 }, { 7, 2, 57 }, { 8, 1, 42 }, { 8, 2, 46 } };
    for (const auto& g : gm)
        if (g.k == kitCymbal && g.row == row)
            return g.note;
    return 78 + 5 * kitCymbal + row;
}

// The hi-hat pedal's CC (exactly as Cymbalis: CC 4 by default since Cymbalis #135, the mod wheel before; any CC can be
// chosen, read on every channel), one per kit cymbal (its note map's); session state. The CHOKE's on CC 1 (Cymbalis's
// kDefaultChokeCc). A session or map file from before that stored the pedal on CC 1 opens it on 4 (Kris, 2026-12-26:
// "HiHats will be on 4 in Modalis"), so the pedal and the CHOKE never share CC 1 (kitCymbalPedalCcFrom).
constexpr int kDefaultPedalCc = cymbalis::kDefaultPedalCc;
constexpr int kDefaultChokeCc = cymbalis::kDefaultChokeCc;
constexpr int kitCymbalPedalCcFrom(int stored, int choke) noexcept
{
    return stored == 1 && choke == 1 ? kDefaultPedalCc : stored;
}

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
// its id (a preset with none is a ride).
// MULTI (Kris, 2026-12-13): a preset of several cymbals on one stand (20" 13" 9" PRIMAL STACK).
// CHINA and SPLASH (Kris, 2026-12-16): 18" CHINA LOW, with the 22" SWISH moved there from the rides; the three
// splashes. Every type named in the singular, as the lists' headers (Kris, 2026-12-16: no plurals), in this order.
enum class CymbalType { ride, crash, hiHats, multi, china, splash };
struct CymbalTypeInfo
{
    const char* name;   // the lists' header, and the line under the dropdown: "RIDE  ·  KIT CYMBAL 1"
};
constexpr std::array<CymbalTypeInfo, 6> kCymbalTypes { {
    { "RIDE" },
    { "CRASH" },
    { "HI HAT" },
    { "MULTI" },
    { "CHINA" },
    { "SPLASH" },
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
    { "heavy_earth_ride", CymbalType::ride },   // 20" HEAVY EARTH RIDE
    { "medium_turk_ride_21", CymbalType::ride }, // 21" MEDIUM TURK RIDE
    { "swish", CymbalType::china },             // 22" SWISH (a china, Kris 2026-12-16)
    { "raven", CymbalType::ride },              // 22" RAVEN MEDIUM-THIN RIDE
    { "paperthin", CymbalType::ride },          // 24" EXTRA PAPER-THIN RIDE
    { "azcrash", CymbalType::crash },           // 16" THIN CRASH
    { "crash18", CymbalType::crash },           // 18" MEDIUM-THIN CRASH
    { "primal_stack", CymbalType::multi },      // 20" 13" 9" PRIMAL STACK (a china, hats and a chime on one stand)
    { "chime_stack_9_6", CymbalType::multi },   // 9" 6" CHIME STACK (two chimes, bell to bell)
    { "chime_stack_10_7", CymbalType::multi },  // 10" 7" CHIME STACK
    { "splash_10", CymbalType::splash },        // 10" SPLASH
    { "splash_8", CymbalType::splash },         // 8" SPLASH
    { "splash_6", CymbalType::splash },         // 6" SPLASH
    { "china_18_low", CymbalType::china },      // 18" CHINA LOW
    { "thin_dark_crash_18", CymbalType::crash }, // 18" THIN DARK CRASH
    { "medium_thin_hihats_14", CymbalType::hiHats }, // 14" MEDIUM-THIN HI HATS
    { "medium_turk_hihats_14", CymbalType::hiHats }, // 14" MEDIUM TURK HI HATS
} };

// A preset's type (kPresetTypes; a preset with no line there is a ride).
inline CymbalType cymbalType(int preset);
// The kit builder's SELECTED list (Kris, 2026-12-13): any cymbal can take another's place, but a stack (MULTI) never
// the hats' and the hats never a stack's; a china or a splash likewise anything's but the hats' (Kris, 2026-12-16).
constexpr bool cymbalNeverHats(CymbalType t)
{
    return t == CymbalType::multi || t == CymbalType::china || t == CymbalType::splash;
}
constexpr bool cymbalCanReplace(CymbalType from, CymbalType to)
{
    return ! ((from == CymbalType::hiHats && cymbalNeverHats(to)) || (cymbalNeverHats(from) && to == CymbalType::hiHats));
}
inline CymbalType cymbalType(int preset)
{
    if (preset < 0 || preset >= cymbalis::kNumPresets) return CymbalType::ride;
    for (const auto& line : kPresetTypes)
        if (std::string_view(line.preset) == cymbalis::kPresets[(size_t) preset].id) return line.type;
    return CymbalType::ride;
}

} // namespace tympanis
