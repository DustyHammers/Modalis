// KitData.h — the baked kit (resources/bake/*.bake.json, written by tools/bake_kit.py).
//
// Everything here is read-only after loading. The engine (Engine.h) keeps its own run-time state.
#pragma once

#include "Json.h"

#include <array>
#include <complex>
#include <memory>
#include <string>
#include <vector>

namespace tympanis
{

enum class Art { Head = 0, Rim = 1, Side = 2 };
constexpr int kNumArts = 3;
const char* artName(Art a);

enum class DrumKind { Kick, Snare, Tom, Octoban };

struct Layer
{
    std::vector<double> freq, decay, amp, phase;
    std::vector<double> glideW;            // empty: every slot glides fully (weight 1)
    std::vector<double> edge;              // strike position's edge tones (head layers; empty: none)
    double glideG = 0, glideTau = 0.05, glideG2 = 0, glideTau2 = 1.0;
    std::vector<double> noisePeak, noiseDecay;              // per noise band
    std::vector<std::array<double, 4>> trModes;             // modelled contact transient: f, d, a, phase
    std::vector<std::array<double, 3>> trPulses;            // Ricker pulses: centre time, peak freq, amp
    std::vector<std::array<double, 3>> trBurst;             // per burst band: peak, time to peak, decay
};

struct LugTable
{
    int count = 0;
    std::vector<int> slots;                 // slots that get a twin oscillator
    std::vector<double> rel, phi;           // per twin: |eps_2m| / 4, eigen-angle
    std::vector<int> m;                     // per twin: angular order
    double theta = 0, sigma = 0.05;         // strike angle relative to the lugs; tension error at lug_detune 1
};

struct SymBank                              // snares: the head modes the other drums drive (snare buzz)
{
    std::vector<double> freq, decay, w, noisePeak;
    double href = 1;
};

struct DrumData
{
    std::string key, model;
    // the model whose name seeds this drum's noise, burst noise and hit variation (Engine.cpp), when not its own: the
    // main Snare's shared-bank models keep their source models' (tools/fit/main_snare_shared/share_bank.py)
    std::string seedModel;
    const std::string& seedName() const { return seedModel.empty() ? model : seedModel; }
    DrumKind kind = DrumKind::Tom;
    int K = 0;
    double nativeIn = 14, fMain = 100, fref = 200, r0 = 0.35, glideGmax = 0;
    // > 0: the model's layers carry its recorded level steps, matched to this velocity range (the redone toms: 30 dB);
    // the drum plays at it whatever the kit's range (Drum::setVelRangeDb). 0: the kit's range sets the dynamics.
    double velRangeDb = 0;
    double edgeAlpha = 0;                   // the low modes' shorter ring toward the rim (with the edge tones)
    double edgeRimDb = 0;                   // the whole hit this much quieter at the rim, by the edge weight (the gong drum)
    std::vector<std::array<double, 2>> bands;          // noise bands lo, hi
    std::vector<double> bandNormCorr;
    std::array<std::vector<Layer>, kNumArts> arts;     // empty vector: articulation not available
    LugTable lug;
    std::vector<unsigned char> tubeCluster;            // octobans: air-column (main pitch) slots
    double gridStep = 0.01;
    std::array<std::vector<std::vector<double>>, kNumArts> strikeGainGrid;   // per articulation: [radius index][slot]; empty: none
    std::vector<std::vector<double>> shape2Grid;       // [radius index][slot]
    bool hasSym = false;
    SymBank sym;
    // A stereo drum (the redone toms, 2026-12-20; prototype/engine.py's stereo drums): one mode bank heard in L
    // and R. This DrumData's layers hold the bank in its basis (each slot as its louder channel hears it, the
    // shared amplitude times that channel's image weight) and its L channel's noise layer and contact transient;
    // bankOutL / bankOutR read each slot's state into L and R (the louder channel's weight exactly 1, the
    // other's at most 1 in size). `right` is the R channel: its own noise layer and transient, and its slot
    // amplitudes as R hears them (for R's per-hit calculations only: it rings no bank of its own). Everything
    // derived (lug twins, strike and shape grids, f_main) is shared. Null / empty: a mono drum.
    std::shared_ptr<const DrumData> right;
    // A snare's Wire Tension target (the Snare, Kris 2026-12-22): its wires-off sound on this model's slots and layers
    // (bake "wire_target"; Drum::setWireContact), null for the others
    std::shared_ptr<const DrumData> wireTarget;
    std::vector<std::complex<double>> bankOutL, bankOutR;
    std::vector<double> bankScale;          // a stereo drum: each slot's |u_dom| (the layers' amplitudes = shared x it)

    bool hasArt(Art a) const { return ! arts[(size_t) a].empty(); }
};

struct KitData
{
    std::vector<DrumData> drums;
    std::vector<std::array<double, 2>> burstBands;
    std::vector<double> burstNormCorr;
};

// Loaders. Throw std::runtime_error (or json::ParseError) on malformed data. The tree forms take
// a bake's JSON tree as parsed, or as unpacked from the plugin's packed form (plugin/PackedBake.h).
DrumData parseDrum(const std::string& jsonText);
DrumData parseDrum(const json::Value& tree);
void parseKitHeader(const std::string& jsonText, KitData& kit, std::vector<std::string>& drumKeys);
void parseKitHeader(const json::Value& tree, KitData& kit, std::vector<std::string>& drumKeys);
KitData loadKitFromDirectory(const std::string& bakeDir);

// Snare wire tension: each slot's share of its decay rate that the wires add, from a snare's
// snares-on model and its snares-off model (Kris, 2026-11-26). Slots under 1.5 kHz in the
// snares-on model's last head layer are compared with the snares-off model's head slots within
// a sixth of an octave (any layer, amplitude over 1e-4; at least two):
// share = clamp(1 - median(their decay rates) / its decay rate, 0, 0.85). Others: 0.
std::vector<double> wireShares(const DrumData& on, const DrumData& off);

} // namespace tympanis
