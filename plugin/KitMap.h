// KitMap.h — the drums (host parameters) and the note rows (MIDI map) of the plugin.
//
// Every articulation is its own row with its own MIDI note, played on its drum's one shared
// resonator bank (snares: head, rim shot, side stick; toms: head, rim shot; kicks, gong drum and
// octobans: head). Notes and the MIDI channel are session state, not host parameters.
//
// The Snare and the Popcorn Snare each have two models, wires on and wires off, behind their
// Snares On/Off switch (Kris, 2026-11-26): the switch picks which one a new hit plays, and every
// other setting is shared. The Snare's are Snare 1's and Snare 2's models (each exactly as
// before); the Popcorn Snare's are Snare 4's and its derived wires-off model (tools/snares_off.py).
// The Snare has two sizes behind its Size switch (Kris, 2026-11-28): STANDARD, 14 x 6.5" (Snare 1
// and 2), and PICCOLO, 14 x 3" (Snare 3, wires on, and its derived wires-off model): the switch
// picks which pair a new hit plays, one main snare or the other, never both; every other setting
// is shared, but Wood Hoops is the Standard's only (the piccolo has die-cast hoops).
//
// The default notes follow General MIDI (Kris, 2026-11-24, "default to GM for now"): GM's bass
// drums, snare, side stick and six toms where GM has the sound (the Snare's rim shot on GM's
// electric snare, 40, as most GM-compatible drum maps); the rows GM has no sound for on notes
// below GM's range (24..32) and on GM's bongo/conga and whistle/guiro/claves/wood-block notes
// (60..64, 72..77), away from its cymbals. A note belongs to at most one row (Kris, 2026-11-24):
// giving a row a note another row has clears that row.
#pragma once

#include "dsp/KitData.h"

#include <array>
#include <string_view>

namespace tympanis
{

// The engine's drums: the baked kit, in tools/bake_kit.py KIT order (the engine's drum index;
// resources/bake/kit.bake.json "drums"), with each one's catalog head diameter as baked.
struct EngineDrum
{
    const char* key;     // bake key (resources/bake/<key>.bake.json)
    double sizeIn;       // the bake's native_in
};
// A bass drum's Beater Height (Kris, 2026-11-29): its beater lands 4.6" above a 22" head's centre
// at the default height (the pedal as drawn: its axle 7.3" up, the shaft 8.4" long, the hit 9
// degrees past upright); lowered dropIn, nearer the centre. The strike radius as a fraction of
// the default's.
inline double kickStrikeScale(double dropIn, double headDiameterIn = 22.0)
{
    const double up = 7.3 + 8.4 * 0.98768834059513777 - 0.5 * headDiameterIn;   // cos 9 degrees
    return (up - dropIn) / up;
}

constexpr std::array<EngineDrum, 28> kEngineDrums { {
    { "kick1", 22 }, { "kick2", 22 }, { "snare1", 14 }, { "snare2", 14 }, { "snare4", 10 }, { "snare4_off", 10 },
    { "tom1", 10 }, { "tom2", 12 }, { "tom3", 13 }, { "tom4", 14 }, { "tom5", 16 }, { "tom6", 18 },
    { "gong", 22 }, { "octo1", 6 }, { "octo2", 6 }, { "octo3", 6 }, { "octo4", 6 },
    { "snare3", 14 }, { "snare3_off", 14 },
    { "roto8", 8 }, { "roto10", 10 }, { "roto12", 12 },
    { "snarecu", 14 }, { "snarecu_off", 14 }, { "snarecu_lo", 14 }, { "snarecu_lo_off", 14 }, { "snarecu_hi", 14 }, { "snarecu_hi_off", 14 },
} };

// Where a drum or kit cymbal stands in the kit (the kit builder's edit mode; Kris, 2026-12-10): its
// position in inches (x right of the snare, y away from the drummer, z up: a drum's batter head's centre,
// a cymbal's centre) and its angles in degrees: tilted forward (toward the drummer) from level, then
// sideways (to the right), then turned about the vertical. Not placed: drawn where the default kit has
// it (a drum added: where the editor puts it). Message thread; saved with the kit.
struct Pose
{
    bool placed = false;
    double x = 0, y = 0, z = 0, forward = 0, sideways = 0, turn = 0;
    bool operator== (const Pose& o) const noexcept
    {
        return placed == o.placed && x == o.x && y == o.y && z == o.z && forward == o.forward && sideways == o.sideways && turn == o.turn;
    }
};

struct DrumInfo
{
    const char* key;     // parameter ID prefix and saved-state key (the wires-on model's bake key)
    const char* name;    // display name
    double sizeIn;       // catalog head diameter (inches), as baked (the bake's native_in)
    bool strikePos;      // has a Strike Position parameter (not the bass drums: fixed beater, as sampled)
    double depthIn;      // shell depth (inches), as drawn: the Size parameter's default
    bool depth;          // Size (the shell's depth) plays: Toms 1-4 and the floor toms; greyed out on the others
    int engine;          // its engine drum (index into kEngineDrums); the wires-on model on the snares
    int engineOff;       // the wires-off model behind the Snares switch, or -1 (no switch)
    // The Snare's PICCOLO size, behind its Size switch: its wires-on and wires-off models, or -1
    // (no Size switch: Size is the shell's depth in inches)
    int enginePic = -1, enginePicOff = -1;
    double depthPicIn = 0;   // the piccolo's shell depth (inches), as drawn
    // The kit builder (Kris, 2026-12-10). A drum in the kit is a slot holding a drum type: its key is
    // the slot's own (settings ids, rows), its type the catalog entry it was made from (null: key is
    // the type, as in the default kit). A type may play its model at another head diameter (playIn >
    // 0: Drum::setSize, the 18" bass drum's method) with lugs of its own (0: as its model's drum),
    // and a depth range of its own (below 0: the rule for its kind).
    const char* type = nullptr;
    double playIn = 0;
    int lugs = 0;
    double depthDownOverride = -1, depthUpOverride = -1;
    // Tuning points (the copper snare, Kris 2026-12-12): models fitted at other tunings, their wires-on and
    // wires-off pairs, and where each sits on the Tune scale (semitones; engine / engineOff at 0). A new hit
    // plays the point nearest the Tune, retuned by the rest (tunePointOf). -1: none.
    int engineLo = -1, engineLoOff = -1, engineHi = -1, engineHiOff = -1;
    double tuneLoSt = 0, tuneHiSt = 0;
};

// Every engine drum a drum plays (-1: none): its wires-on and wires-off models, the piccolo's pair, the
// lower and higher tuning points' pairs; and which a field is, for the kit's rebuild.
constexpr int kEnginesPerDrum = 8;
inline std::array<int, kEnginesPerDrum> enginesOf(const DrumInfo& d)
{
    return { d.engine, d.engineOff, d.enginePic, d.enginePicOff, d.engineLo, d.engineLoOff, d.engineHi, d.engineHiOff };
}
inline int& engineField(DrumInfo& d, int w)
{
    int* f[kEnginesPerDrum] = { &d.engine, &d.engineOff, &d.enginePic, &d.enginePicOff, &d.engineLo, &d.engineLoOff, &d.engineHi, &d.engineHiOff };
    return *f[w];
}
// A drum with tuning points: the point a hit at Tune `tune` plays (-1 lower, 0 the drum's own, +1 higher): the
// nearest; and the Tune each point's models are set to so that the hit sounds at `tune`.
inline bool hasTunePoints(const DrumInfo& d) { return d.engineLo >= 0 && d.engineHi >= 0; }
inline int tunePointOf(const DrumInfo& d, double tune)
{
    if (! hasTunePoints(d)) return 0;
    if (tune <= 0.5 * d.tuneLoSt) return -1;
    if (tune >= 0.5 * d.tuneHiSt) return 1;
    return 0;
}
inline double tuneForPoint(const DrumInfo& d, int point, double tune)
{
    return point < 0 ? tune - d.tuneLoSt : point > 0 ? tune - d.tuneHiSt : tune;
}

// A drum's type key (its catalog entry: a kDrums or kExtraDrumTypes key).
inline std::string_view typeKey(const DrumInfo& d) { return d.type != nullptr ? d.type : d.key; }

// The kit builder's limits (Kris, 2026-12-10): 24 drums and 12 cymbals in one instance.
constexpr int kMaxDrums = 24;
// rows per drum: head, rim shot, side stick
constexpr int kArtsPerDrum = 3;

// The Size parameter is the shell's depth (Kris, 2026-11-25): its default -4 .. +2 inches, in 1" steps.
// The Snare's Size is its STANDARD / PICCOLO switch instead (Kris, 2026-11-28; enginePic).
// The floor toms only go shallower (Kris, 2026-11-28), and further: their 16" down to 8" (Kris, 2026-12-06;
// 10" before, the same depth ratio, 1.6, as a rack tom at its shallowest). The bass drums' Size is their head's
// diameter, a 22" / 18" switch (Kris, 2026-12-06; PluginProcessor.cpp).
constexpr double kDepthDownIn = 4, kDepthUpIn = 2;

// The drums the plugin shows: their parameters, rows and drawings. Sizes as prototype/engine.py
// NATIVE_IN, except the Popcorn Snare (Snare 4), a 10" snare (Kris, 2026-11-24; tools/bake_kit.py
// CATALOG_IN). Depths as drawn (plugin/ui/DrumModel.cpp drumLook, which must agree).
constexpr std::array<DrumInfo, 15> kDrums { {
    { "kick1", "Kick 1", 22, false, 18, false, 0, -1 },         { "kick2", "Kick 2", 22, false, 18, false, 1, -1 },
    { "snare1", "Snare", 14, true, 6.5, false, 2, 3, 17, 18, 3 },           { "snare4", "Popcorn Snare", 10, true, 5, false, 4, 5 },
    { "tom1", "Tom 1", 10, true, 10, true, 6, -1 },              { "tom2", "Tom 2", 12, true, 9, true, 7, -1 },
    { "tom3", "Tom 3", 13, true, 10, true, 8, -1 },              { "tom4", "Tom 4", 14, true, 11, true, 9, -1 },
    { "tom5", "Floor Tom 1", 16, true, 16, true, 10, -1 },       { "tom6", "Floor Tom 2", 18, true, 16, true, 11, -1 },
    { "gong", "Gong Drum", 22, true, 14, false, 12, -1 },
    { "octo1", "Octoban 1", 6, true, 17.5, false, 13, -1 },     { "octo2", "Octoban 2", 6, true, 18.5, false, 14, -1 },
    { "octo3", "Octoban 3", 6, true, 21, false, 15, -1 },       { "octo4", "Octoban 4", 6, true, 23.5, false, 16, -1 },
} };

// How much shallower and deeper than drawn Size goes: the floor toms stand on their legs and only
// go shallower, 6" (16" to 10").
inline bool isFloorTom(const DrumInfo& d)
{
    const auto t = typeKey(d);
    return t == "tom5" || t == "tom6" || t.substr(0, 5) == "floor";
}
inline double depthDownIn(const DrumInfo& d) { return d.depthDownOverride >= 0 ? d.depthDownOverride : isFloorTom(d) ? 8.0 : kDepthDownIn; }
inline double depthUpIn(const DrumInfo& d) { return d.depthUpOverride >= 0 ? d.depthUpOverride : isFloorTom(d) ? 0.0 : kDepthUpIn; }

// The drums the kit builder adds beside the default kit's (Kris, 2026-12-10), each from a recorded
// model (an engine drum index): the 8" rack tom, Tom 1's 10" model at 8" (8" x 7", 4 lugs, its depth
// down to 5"; the prototype, render Tom8_*), and the recorded 12", 13" and 14" toms in a floor tom's
// place (Toms 2-4's models as they are; placed and drawn as the floor toms, only shallower).
constexpr std::array<DrumInfo, 8> kExtraDrumTypes { {
    { "tom8", "Tom 8\"", 8, true, 7, true, 6, -1, -1, -1, 0, nullptr, 8.0, 4, 2.0, 0.0 },
    { "floor12", "Floor Tom 12\"", 12, true, 9, true, 7, -1, -1, -1, 0, nullptr, 0.0, 0, 4.0, 0.0 },
    { "floor13", "Floor Tom 13\"", 13, true, 10, true, 8, -1, -1, -1, 0, nullptr, 0.0, 0, 4.0, 0.0 },
    { "floor14", "Floor Tom 14\"", 14, true, 11, true, 9, -1, -1, -1, 0, nullptr, 0.0, 0, 4.0, 0.0 },
    // the roto-toms (Kris, 2026-12-11): their own models (engine drums 19-21), no shell (Size and Shell
    // Resonance left out), clear heads on a cast frame; depth: the frame as drawn, down to its lower hub
    { "roto8", "Roto-Tom 8\"", 8, true, 4.9, false, 19, -1 },
    { "roto10", "Roto-Tom 10\"", 10, true, 4.9, false, 20, -1 },
    { "roto12", "Roto-Tom 12\"", 12, true, 4.9, false, 21, -1 },
    // the copper snare 14" x 7" (Kris, 2026-12-12; docs/ENGINE.md, "The copper snare"): fitted to recordings at
    // two tunings, LOW (main mode 175.5 Hz) and HIGH (231 Hz), wires on and off; Tune 0 their morph half way
    // (201.3 Hz), LOW at -2.38 st, HIGH at +2.38 st; 10 lugs, no Size, no wood hoops
    { "snarecu", "Copper Snare", 14, true, 7, false, 22, 23, -1, -1, 0, nullptr, 0.0, 10, -1, -1,
      24, 25, 26, 27, -2.3785, 2.3785 },
} };

// A drum type by key: a default kit drum's (kDrums) or an added one's (kExtraDrumTypes); null: none.
inline const DrumInfo* findDrumType(std::string_view key)
{
    for (const auto& d : kDrums)
        if (key == d.key) return &d;
    for (const auto& d : kExtraDrumTypes)
        if (key == d.key) return &d;
    return nullptr;
}

// The kinds the DRUM list and + ADD group drums by.
enum class KitKind { bass, snare, rack, floor, roto, percussion };
inline KitKind drumKind(const DrumInfo& d)
{
    const auto t = typeKey(d);
    if (t.substr(0, 4) == "kick") return KitKind::bass;
    if (t.substr(0, 4) == "roto") return KitKind::roto;
    if (t.substr(0, 5) == "snare") return KitKind::snare;
    if (isFloorTom(d)) return KitKind::floor;
    if (t.substr(0, 3) == "tom") return KitKind::rack;
    return KitKind::percussion;
}

struct NoteRow
{
    const char* id;      // stable ID for the saved state
    const char* name;
    int drum;            // index into kDrums
    Art art;
    int defaultNote;     // General MIDI, see above
};

constexpr std::array<NoteRow, 25> kRows { {
    { "kick1",       "Kick 1",              0, Art::Head, 36 },
    { "kick2",       "Kick 2",              1, Art::Head, 35 },
    { "snare1",      "Snare",                    2, Art::Head, 38 },
    { "snare1_rim",  "Snare Rim Shot",           2, Art::Rim,  40 },
    { "snare1_side", "Snare Side Stick",         2, Art::Side, 37 },
    { "snare4",      "Popcorn Snare",            3, Art::Head, 30 },
    { "snare4_rim",  "Popcorn Snare Rim Shot",   3, Art::Rim,  31 },
    { "snare4_side", "Popcorn Snare Side Stick", 3, Art::Side, 32 },
    { "tom1",        "Tom 1",                    4, Art::Head, 50 },
    { "tom1_rim",    "Tom 1 Rim Shot",           4, Art::Rim,  72 },
    { "tom2",        "Tom 2",                    5, Art::Head, 48 },
    { "tom2_rim",    "Tom 2 Rim Shot",           5, Art::Rim,  73 },
    { "tom3",        "Tom 3",                    6, Art::Head, 47 },
    { "tom3_rim",    "Tom 3 Rim Shot",           6, Art::Rim,  74 },
    { "tom4",        "Tom 4",                    7, Art::Head, 45 },
    { "tom4_rim",    "Tom 4 Rim Shot",           7, Art::Rim,  75 },
    { "tom5",        "Floor Tom 1",              8, Art::Head, 43 },
    { "tom5_rim",    "Floor Tom 1 Rim Shot",     8, Art::Rim,  76 },
    { "tom6",        "Floor Tom 2",              9, Art::Head, 41 },
    { "tom6_rim",    "Floor Tom 2 Rim Shot",     9, Art::Rim,  77 },
    { "gong",        "Gong Drum",               10, Art::Head, 64 },
    { "octo1",       "Octoban 1",               11, Art::Head, 60 },
    { "octo2",       "Octoban 2",               12, Art::Head, 61 },
    { "octo3",       "Octoban 3",               13, Art::Head, 62 },
    { "octo4",       "Octoban 4",               14, Art::Head, 63 },
} };

// Each drum's default Pan: where it sits from the player's seat at the Snare (Kris, 2026-11-27, render
// 58): measured on the KIT page's layout (the sideways share of each drum's direction), then by ear:
// the bass drums just off centre, the sides brought in, the octobans by the Popcorn Snare. -1 left,
// +1 right; L/R as the PAN knob reads them.
struct DrumPan
{
    const char* drum;   // a kDrums key
    float pan;
};
constexpr std::array<DrumPan, 15> kDefaultPans { {
    { "kick1", -0.15f }, { "kick2", 0.15f }, { "snare1", 0.0f }, { "snare4", -0.68f },
    { "tom1", -0.44f }, { "tom2", -0.19f }, { "tom3", 0.10f }, { "tom4", 0.39f },
    { "tom5", 0.58f }, { "tom6", 0.64f }, { "gong", 0.67f },
    { "octo1", -0.74f }, { "octo2", -0.70f }, { "octo3", -0.66f }, { "octo4", -0.62f },
} };

// The drums with a HOOPS choice of purpleheart wood (Kris, 2026-12-05): the rack and floor toms
// (not the gong drum or the octobans for now). The Snare's maple wood hoops are its own switch.
inline bool hasTomWoodHoops(const DrumInfo& d)
{
    const auto k = drumKind(d);
    return k == KitKind::rack || k == KitKind::floor;
}
inline bool hasTomWoodHoops(int drum) { return hasTomWoodHoops(kDrums[(size_t) drum]); }

// A drum's rim shot row, or -1 (the drums with one: the snares and the toms).
// Heads (Kris, 2026-12-05): the snares, toms and bass drums choose STANDARD or CALFTONE; the gong drum,
// the octobans and the roto-toms don't.
inline bool hasHeadChoice(const DrumInfo& d)
{
    const auto t = typeKey(d);
    return t != "gong" && t.substr(0, 4) != "octo" && t.substr(0, 4) != "roto";
}

// The roto-toms (Kris, 2026-12-11): no shell, so no Shell Resonance; no MIDI notes when added (their rows
// are there to be given notes); Tune an octave, -6 .. +6 semitones (the other drums -4 .. +4).
inline bool hasShell(const DrumInfo& d) { return drumKind(d) != KitKind::roto; }
inline bool notesWhenAdded(const DrumInfo& d) { return drumKind(d) != KitKind::roto; }
inline float tuneRangeSt(const DrumInfo& d) { return drumKind(d) == KitKind::roto ? 6.0f : 4.0f; }
inline bool hasHeadChoice(int drum) { return hasHeadChoice(kDrums[(size_t) drum]); }

inline int rimRowOf(int drum)
{
    for (size_t r = 0; r < kRows.size(); ++r)
        if (kRows[r].drum == drum && kRows[r].art == Art::Rim) return (int) r;
    return -1;
}

// Rim Shots by Velocity (Kris, 2026-11-29): with it on, a head note at velocity 120 .. 127 plays the
// drum's rim shot instead, at the same velocity; below 120 the head as played.
constexpr int kRimFromVelocity = 120;

inline float defaultPan(const char* drum)
{
    for (const auto& p : kDefaultPans)
        if (std::string_view(p.drum) == drum) return p.pan;
    return 0.0f;
}

// Level trims (dB) for the rows whose full-velocity hits peak far above the rest (Kris,
// 2026-11-24): with the output gain raised 6 dB to Cymbalis's loudness, each is turned down so
// its loudest hit at velocity 127 (worst of 32) peaks at or below -3 dBFS at the default
// settings, rounded down to 0.5 dB. The octobans are 4 dB down so their Level has room to come
// up (Kris, 2026-11-27: Level 0 dB, the default, is now 4 dB under their level before). Every
// other row: 0 dB.
struct RowTrim
{
    const char* row;   // a kRows id, or an added type's row (<type>, <type>_rim: the roto-toms)
    double db;
};
constexpr std::array<RowTrim, 13> kRowTrims { {
    { "tom2_rim", -6.0 },   // -3.7 dBFS before, +2.3 with the 6 dB; -6.0 (was -5.5) with the louder rim shot ring (kRimRing, 2026-12-05)
    { "tom3_rim", -8.0 },   // -1.4 dBFS before, +4.6 with the 6 dB
    { "tom5_rim", -3.5 },   // -6.8 dBFS before, -0.7 with the 6 dB; -3.5 (was -2.5) with its pan at R 58 (2026-11-27)
    { "tom6_rim", -4.0 },   // -5.6 dBFS before, +0.4 with the 6 dB; -4.0 (was -3.5) with the louder snare buzz (2026-11-28, render 99 E)
    { "octo1", -4.0 },      // the octobans (Kris, 2026-11-27)
    { "octo2", -4.0 },
    { "octo3", -4.0 },
    { "octo4", -4.0 },
    // the roto-toms (2026-12-11; worst of 32 hits at 127, pan centre): the 8" -2.5 dBFS, its rim shot -1.0;
    // the 10" and 12" rim shots +2.6 and +2.2 (their heads -3.4 and -3.4: no trim)
    { "roto8", -0.5 },
    { "roto8_rim", -2.5 },
    { "roto10_rim", -6.0 },
    { "roto12_rim", -5.5 },
    // the copper snare's rim shot (2026-12-12): its click turned to add to the ring (round 6), the hardest at HIGH
    // -0.5 dBFS (Shell Resonance 0.5; LOW -2.9)
    { "snarecu_rim", -3.0 },
} };

// Extra trims (dB) that follow Shell Resonance (Kris, 2026-11-28): the shell makes the drums
// louder, so these rows come down with it to keep the -3 dBFS headroom above: this much at the
// shell's 0.5 (each row's worst of 32 velocity-127 hits at or under -3 dBFS there, rounded down
// to 0.5 dB), in proportion to the setting (twice at 1), nothing at 0, so the shell off is
// exactly as before.
constexpr std::array<RowTrim, 8> kShellTrims { {
    { "tom1_rim", -3.0 },   // -0.6 dBFS at 0.5 without it
    { "tom2", -1.5 },       // -2.0
    { "tom2_rim", -2.5 },   // -0.7
    { "tom3_rim", -3.0 },   // -0.6
    { "tom4_rim", -1.0 },   // -2.5
    { "tom5_rim", -3.0 },   // -0.4
    { "tom6", -2.0 },       // -1.8
    { "tom6_rim", -4.0 },   // +0.4
} };

// A row's trim in dB at Shell Resonance `shell` (0 .. 1): kRowTrims plus kShellTrims x shell / 0.5.
inline double rowTrimDb(const char* row, double shell)
{
    double db = 0;
    for (const auto& t : kRowTrims)
        if (std::string_view(t.row) == row) db += t.db;
    for (const auto& t : kShellTrims)
        if (std::string_view(t.row) == row) db += t.db * shell / 0.5;
    return db;
}

constexpr int kDefaultMidiChannel = 10;   // Kris, 2026-11-24
constexpr int kNoteNone = -1;

} // namespace tympanis
