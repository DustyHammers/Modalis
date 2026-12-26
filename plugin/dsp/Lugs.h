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
// the reso (bottom head; Kris, 2026-12-25): taken as the fundamental's coupled partner (the pair) only where the recording
// has it, the fundamental's tones at about 1.05 x holding at least kPairShare of the two groups' energy (Tom 1 and Tom 3);
// elsewhere (the snares, whose reso sits a third to a fifth up, and the other toms) its lugs move the fundamental's tones
// by kResoShare of its own (0, 1) move (cents), and its slack and tight terms reach them by that share
constexpr double kPairShare = 0.25, kResoShare = 0.2;
// the pair's tones can start opposite in phase in a recording (Tom 3's layers 3-4, 148 and 176 degrees: a quiet start
// that blooms); moving the hit onto one of them would take that cancellation away (7-10 dB louder). So each hit keeps
// the pair's energy over its first kPairHoldS (seconds, the cross terms counted) as the recording plays it
constexpr double kPairHoldS = 0.25;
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
    // the coupled pair's slots (the fundamental's two groups, when the model takes the pair): the engine holds their
    // loudness over a hit's first kPairHoldS as recorded at that velocity (Drum::strike)
    std::vector<int> pair;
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
    // energy of the two, so a tone the wires-off model sounds more splits too
    bool build(const DrumData& d, int lugs, const DrumData* off = nullptr);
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
