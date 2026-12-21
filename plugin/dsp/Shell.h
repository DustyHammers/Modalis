// Shell resonance (plugin only, not in the prototype; Kris, 2026-11-28, render 68 and mockup 69).
//
// Each drum's maple shell rings in its own bending modes, driven by the drum's sound: a bank of
// unit-gain band-pass resonators fed by the drum's output and added back to it (Kit::setShellResonance).
// The modes are a thin ring's (Soedel), the axial variant of each beside it:
//
//   f_n = c_b h / (2 pi R^2) * n (n^2 - 1) / sqrt(n^2 + 1) / sqrt(1 + 0.012 lugs),  n = 2 .. 10
//   axial: f_n * sqrt(1 + 24 (1 - nu) R^2 / (n^2 L^2)) at half the gain
//
// with c_b = sqrt(E / (12 rho (1 - nu^2))) for cross-laminated maple (E 6.5 GPa, rho 650 kg/m^3,
// nu 0.3), R the shell's radius, L its depth (the Size parameter's, where it plays) and h its
// wall. The lugs and hardware load the shell, about 6-10 % lower. Modes between 120 Hz and 6 kHz;
// Q = 1 / (0.018 + 4e-6 f) (the wood and the lugs: the higher modes die sooner); gain 1 / sqrt(n - 1).
//
// Each drum's coupling scales its bank: the toms and snares so that setting 0.5 puts the shell
// 9 dB under the drum's own full-velocity hit (tools/shell_coupling.py --check); the bass drums
// 3.0 and the single-headed gong drum and octobans 2.4 (half and four tenths of a typical tom's 6),
// as heard in render 68.
#pragma once

#include <cmath>
#include <string>
#include <vector>

namespace tympanis
{
namespace shell
{
struct Spec
{
    const char* key;      // the engine drum (resources/bake)
    double diamIn;        // shell diameter, inches (the gong drum's 20" shell under its 22" head)
    double depthIn;       // shell depth, inches, as drawn (the Size parameter's default)
    double wallMm;        // shell wall
    int lugs;
    double coupling;      // the bank's gain at setting 0.5 is coupling x the modes' own
    bool copper = false;  // a seamless copper shell (the copper snare): copper's constants and loss, below
};

// KitMap.h's engine order. The snares' wires-off models (snare2, snare4_off, snare3_off) have their
// own coupling: the drum without the wires is quieter, its shell the same. Snare 3 and snare3_off:
// the Snare at PICCOLO, a 14 x 3" shell with 8 lugs (Kris, 2026-11-28).
inline constexpr Spec kSpecs[] = {
    { "kick1", 22, 18, 7, 10, 3.00 },      { "kick2", 22, 18, 7, 10, 3.00 },
    { "snare1", 14, 6.5, 5, 10, 3.32 },    { "snare2", 14, 6.5, 5, 10, 4.19 },
    { "snare4", 10, 5, 5, 8, 1.73 },       { "snare4_off", 10, 5, 5, 8, 1.16 },
    // the redone toms (2026-12-20), by the rule on their new models (tools/shell_coupling.py); the SP toms' were
    // 4.77, 6.29, 6.41, 6.06, 5.20, 9.42
    { "tom1", 10, 10, 5, 6, 4.17 },        { "tom2", 12, 9, 5, 6, 1.82 },
    { "tom3", 13, 10, 5, 6, 2.86 },        { "tom4", 14, 11, 5, 6, 6.59 },
    { "tom5", 16, 16, 5, 8, 8.23 },        { "tom6", 18, 16, 5, 8, 8.50 },
    { "gong", 20, 14, 5, 10, 2.40 },
    { "octo1", 6, 17.5, 5, 4, 2.40 },      { "octo2", 6, 18.5, 5, 4, 2.40 },
    { "octo3", 6, 21, 5, 4, 2.40 },        { "octo4", 6, 23.5, 5, 4, 2.40 },
    { "snare3", 14, 3, 5, 8, 2.40 },       { "snare3_off", 14, 3, 5, 8, 4.10 },
    // the copper snare 14 x 7" (Kris, 2026-12-12): a seamless copper shell, 2 mm wall, 10 lugs; its couplings
    // the maple rule's less 15 dB (tools/shell_coupling.py: about 5.5x the mass per area, so the head moves it
    // about 15 dB less), its rings far narrower and longer (Q about 500: copper's low loss, as the shell's own
    // tones in the recordings, 883 and 1118 Hz, ring)
    { "snarecu", 14, 7, 2, 10, 2.51, true },       { "snarecu_off", 14, 7, 2, 10, 2.62, true },
    { "tom15", 15, 14, 5, 8, 7.83 },       // the new 15 x 14" rack tom (2026-12-20), 8 lugs; by the rule
};

inline const Spec* findSpec(const std::string& key)
{
    for (const auto& s : kSpecs)
        if (key == s.key) return &s;
    return nullptr;
}

struct Mode { double f, Q, g; };   // Hz, Q, gain at setting 0.5 (the coupling included)

// The shell's modes at depth depthIn and diameter diamIn with lugs lugs (0: as drawn; the 18" bass drum: 18", 8).
inline std::vector<Mode> modes(const Spec& s, double depthIn = 0, double diamIn = 0, int lugs = 0)
{
    constexpr double kPi = 3.14159265358979323846;
    // maple, or copper (E 125 GPa, rho 8900 kg/m^3, nu 0.35)
    const double E = s.copper ? 125e9 : 6.5e9, rho = s.copper ? 8900.0 : 650.0, nu = s.copper ? 0.35 : 0.3;
    const double cb = std::sqrt(E / (12 * rho * (1 - nu * nu)));
    const double R = (diamIn > 0 ? diamIn : s.diamIn) * 0.0254 / 2, L = (depthIn > 0 ? depthIn : s.depthIn) * 0.0254, h = s.wallMm / 1000;
    const double base = cb * h / (2 * kPi * R * R) / std::sqrt(1 + 0.012 * (lugs > 0 ? lugs : s.lugs));
    std::vector<Mode> out;
    for (int n = 2; n <= 10; ++n)
    {
        const double f0 = base * n * (n * n - 1) / std::sqrt((double) n * n + 1);
        const double fac[2] = { 1.0, std::sqrt(1 + 24 * (1 - nu) * R * R / ((double) n * n * L * L)) };
        const double g[2] = { 1.0, 0.5 };
        for (int m = 0; m < 2; ++m)
        {
            const double f = f0 * fac[m];
            if (f < 120 || f > 6000) continue;
            // Q: maple 1 / (0.018 + 4e-6 f); copper 1 / (0.0015 + 4e-7 f), about 530 at 1 kHz (the recordings' 883
            // and 1118 Hz shell tones: Q 480-600)
            const double Q = s.copper ? 1 / (0.0015 + 4e-7 * f) : 1 / (0.018 + 4e-6 * f);
            out.push_back({ f, Q, s.coupling * g[m] / std::sqrt(n - 1.0) });
        }
    }
    return out;
}
} // namespace shell
} // namespace tympanis
