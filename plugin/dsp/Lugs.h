// Lugs.h: per-lug tuning (Kris, 2026-12-25; docs/LUGS.md), the C++ port of tools/fit/lugs/perlug.py. No JUCE.
//
// Each lug of a tom's batter and bottom heads turned on its own, in turns (+ tighter). The batter's lugs set up a
// stress field in the head (a disc's in-plane stress for each angular harmonic of the rim's tension); that couples
// the ideal membrane modes the recording's slots are labelled with (Rayleigh-Ritz on their shapes), so the modes
// shift, split and mix. Each slot becomes up to four tones: the new modes it projects onto, shared at each hit as
// the stick at its angle drives each. The bottom head is in the models only as the fundamental's coupled partner, so
// its lugs move that pair. An uneven head damps its modes by their exposure to the unevenness (the slack term).
// Zero turns everywhere: no tones (the drum plays as recorded, bit for bit).
//
// Port notes (deliberate differences from the prototype, which builds a whole model for each hit's angle):
//   - The tones are chosen once per lug setting, by their largest share where the stick lands (kStrikeAngle give or
//     take two of its wanders; at least kKeep, the four largest a slot), and the 64 extra tones kept by the slot's energy times that share; each hit then shares
//     the slot between its tones at the hit's angle. The prototype chose them at each hit's angle.
//   - Each tone's decay is its slot's times a factor worked out on the middle head layer (the prototype: each layer).
//   - The model's slots are labelled from the head's middle layer, as the prototype does.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace tympanis
{
struct DrumData;

namespace lugs
{

constexpr int kMaxLugs = 10;
constexpr int kMaxExtraTones = 64;   // the cap: at most this many tones more than the model has
constexpr double kKeep = 0.03;       // a tone kept when its share reaches this at some stick angle
constexpr double kTurnQ = 0.5;       // one turn = half the calibration's quarter turn (about 10 % of that lug's tension)
constexpr double kSlackQuarter = 0.15, kSlackMax = 1.0;   // the slack term, as rendered (set by ear)
// the tight term: a head rings longer where its lugs are tighter than as recorded (pressed onto the bearing edge: less
// loss there), every tone's decay rate down by kTightMax (1 - exp(-T / kTightTurns)), T the head's lugs' mean turns
// tighter (looser lugs count 0): 5 % more ring with every lug a turn up, 8 % at 2, 11 % at 4 (a little exaggerated)
constexpr double kTightMax = 0.11, kTightTurns = 1.76;
// the two heads (Kris, 2026-12-26, research item 1, every drum with lugs): the batter and the bottom head coupled by the
// shell's air (the two-mass model; Rossing). Each recording shows the bottom head's partner tone close to the fundamental
// (0.92-1.10 x, the stronger side; at least kPartnerMin of the two groups' energy): the toms 1.03-1.09 x above, the piccolo
// and the copper about 0.95-0.97 x below, the main Snare 1.05 x wires off. From the two groups' pitches and levels: each
// head's own pitch and their coupling. Lugs move each head's own pitch; the fundamental's tones move together, by the two
// coupled modes' pitches weighted by how the hit shares between them (levels as recorded), and ring by the match
// (kRadShare). A drum with no partner: the bottom head reaches the fundamental by kResoShare of its own move (cents)
constexpr double kPartnerMin = 0.005, kResoShare = 0.2;
// the ring from the match (Yamaha: the heads at one pitch ring longest, either way shorter): in the lower mode the heads
// move together, so the drum radiates as a dipole, (cos t - sin t)^2 of a single head's breathing; in the upper mode
// apart, (cos t + sin t)^2. kRadShare: the share of a single head's (0, 1) damping that is radiation (set by ear; 0.5
// shortened the fundamental's tail up to 13 dB on one batter turn, 0 leaves the ring to the tight and slack terms); the
// fundamental's ring follows the hit's two modes' ring times, weighted by their shares. The recordings read as heads
// fairly close in pitch (a well-tuned kit), so turning either head apart mostly shortens it a little
constexpr double kRadShare = 0.15;
// the second tone (Kris, 2026-12-26: "Lets see if we can do the second beating tone"): when the turns bring the two heads
// closer in pitch than the recording has them, the weaker coupled mode gets stronger; each tone of the fundamental gets a
// twin at that mode's pitch, starting in phase (the hit's start as recorded), beating with it. Its share: the weaker
// mode's amplitude share now less the recording's, at most kTwinMax of the hit (about 8 dB of swell, never a null:
// Kris, 2026-11-26, even shares "cancel out a lot of modes")
constexpr double kTwinMax = 0.3;
constexpr double kStrikeAngle = 3.141592653589793;        // the stick toward 6 o'clock (lugs from 12, clockwise)
constexpr double kAngleWander = 0.15;                      // each hit's angle wanders this much (rad, sd)
constexpr double kDetuneMaxTurns = 4.0;                    // LUG DETUNE at 1: its pattern's largest lug this many turns

// One lug setting's tones for the engine (Drum::setLugTones): read on the audio thread, never changed once made.
struct Tones
{
    int K = 0;                             // the model's slots
    // per slot: its main tone's pitch ratio, decay rate factor and level factor; its angular order and its main
    // tone's share quadratic form, (Pcc cos^2 + Pss sin^2 + 2 Pcs cos sin) of m x the stick's angle; its extra tones
    // [first[k], first[k + 1])
    std::vector<double> ratio, dq, amp;
    std::vector<int> m;
    std::vector<double> pcc, pss, pcs;
    std::vector<int> first;
    std::vector<uint8_t> plain;            // 1: one tone, its share always 1 (the hit's own maths skipped)
    // per extra tone: its slot, pitch ratio, decay factor and share form
    std::vector<int> slot;
    std::vector<double> tratio, tdq, tcc, tss, tcs;
    double fundCents = 0;                  // the fundamental's move (cents), for the LUGS page's readout
};

struct Info
{
    double fundCents = 0, bottomCents = 0, bottomDamp = 0;
    int tones = 0;                         // the model's slots plus the extra tones
};

class Model
{
public:
    Model();
    ~Model();
    Model(Model&&) noexcept;
    Model& operator=(Model&&) noexcept;
    // From a drum's head layers (the middle one labels its slots) with `lugs` lugs a head. False: no model (no head).
    // off: a snare's wires-off model on the same slots (or null): the extra tones are ranked by each slot's larger
    // energy of the two, so a tone the wires-off model sounds more splits too. singleHead: a drum with one head (the
    // gong drum, the octobans, Kris 2026-12-26; the roto-toms, 2026-12-28): no bottom head, so no two heads (its tones
    // near the fundamental, which its recording has too, move with the batter) and no bottom lugs
    bool build(const DrumData& d, int lugs, const DrumData* off = nullptr, bool singleHead = false);
    bool valid() const noexcept;
    // the fundamental taken as the batter and the bottom head's coupled pair (its recording has the second tone: kPairShare)
    bool hasPair() const noexcept;
    int lugs() const noexcept;
    // The tones for these turns (lugs() each, top and bottom heads; may be fractions); null when every turn is 0.
    std::unique_ptr<Tones> solve(const double* top, const double* bottom, Info* info = nullptr) const;

private:
    struct Impl;
    std::unique_ptr<Impl> p;
};

// LUG DETUNE's random lug turns at 1 turn for a model and lug count (LugTables.h, from the prototype), the top or
// the bottom head; null for a model it has none for.
const double* detunePattern(const std::string& model, int lugs, bool bottom);

// Bessel function of the first kind, integer order (Miller's backward recurrence), for the membrane's mode shapes.
double besselJ(int n, double x);

} // namespace lugs
} // namespace tympanis
