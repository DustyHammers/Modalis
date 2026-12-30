// Strike position's level and ring by frequency (Kris, 2026-12-29; plugin only): the snares' change from the centre
// to the edge as a recording of another snare's centre and edge hits gives it (tools/fit/strike/edge_cal.py), its
// level kept within about 2 dB. A table per model (StrikeShapes.h); Drum::setStrikeShape.
#pragma once

namespace tympanis
{
struct StrikeShape
{
    static constexpr int kBands = 8, kVels = 6;
    // the octave bands' centres (Hz, the model's own frequencies) and the velocities the table holds
    static constexpr double kBandHz[kBands] = { 125, 250, 500, 1000, 2000, 4000, 8000, 16000 };
    static constexpr double kVel[kVels] = { 1 / 127.0, 20 / 127.0, 40 / 127.0, 64 / 127.0, 90 / 127.0, 1.0 };
    const char* key;                       // the model (kEngineDrums' key)
    double edgeDb[kVels][kBands];          // a head hit aimed at the edge (0.95): each band's change, dB, against r0
    double centreDb[kVels][kBands];        // aimed at the centre (0)
    double edgeRing[kBands];               // the ring's length at the edge: ln of its factor (> 0 longer)
    double centreRing[kBands];
};
}
