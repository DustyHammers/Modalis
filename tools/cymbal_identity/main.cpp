// modalis_cymbal_identity — the cymbals bit for bit as Cymbalis plays them (docs/BUILDS.md, "The
// cymbals' identity check"). Modalis's own source; no JUCE.
//
//   modalis_cymbal_identity PRESETS_DIR [--full]
//
// PRESETS_DIR holds Cymbalis's nine packed presets (<id>.bake.pack, as Cymbalis's packer,
// CymbalisPackBake, makes them in Modalis's build: build/presets). For every preset, at 44.1 kHz in
// blocks of 37 and 4096 samples and at 96 kHz in blocks of 128 (--full: 44.1 and 96 kHz in blocks
// of 1, 37, 64, 128 and 4096), it plays a fixed script through a cymbalis::CymbalInstrument (a new
// one for each case, all sharing one preset library) and prints a hash (64-bit FNV-1a) of every
// output sample's bits, left then right, sample by sample. The script:
//  - 0 - 3 s: every row the preset plays, with each stick it offers there, at velocities 1, 40, 80,
//    110 and 127; Velocity Sensitivity 100 %; the two blend knobs moving all the time;
//  - 3 - 4 s at Velocity Sensitivity 50 %, 4 - 5 s at 0 %: the rows in turn, velocities across the range;
//  - the hi-hat pedal (a CC value) every 10 ms, closing and opening every 1.5 s: the hats play it; the
//    other presets keep it (18" MEDIUM-THIN CRASH's switch to the hats takes it where it is);
//  - the sizzle chain on at 1.0 s, off at 2.2 s, on at 3.5 s, off at 4.6 s (the presets with one);
//  - a hard hit at 5 s and, at the next block, a switch to the next preset while it rings (the
//    loader run between blocks, on this thread), then the new preset's rows in turn to 6 s.
// Two builds of this program print the same if they compile and load the cymbals the same way: CI
// builds it in Modalis's tree and against Cymbalis's own root build, and compares. Denormals are
// flushed to zero as in the plugins (juce::ScopedNoDenormals). The time each preset's cymbal takes
// to build goes to stderr (not compared).
#include "CymbalInstrument.h"
#include "PresetLibrary.h"
#include "SlotTable.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <string>
#include <vector>

#if defined(__x86_64__) || defined(_M_X64)
#include <xmmintrin.h>
#endif

namespace
{
void noDenormals()
{
#if defined(__x86_64__) || defined(_M_X64)
    _mm_setcsr(_mm_getcsr() | 0x8040); // FTZ | DAZ
#elif defined(__aarch64__)
    uint64_t fpcr;
    asm volatile("mrs %0, fpcr" : "=r"(fpcr));
    asm volatile("msr fpcr, %0" : : "r"(fpcr | (uint64_t(1) << 24))); // FZ
#endif
}

struct Fnv
{
    uint64_t h = 1469598103934665603ull;
    void add(const void* p, size_t n)
    {
        const auto* b = static_cast<const unsigned char*>(p);
        for (size_t i = 0; i < n; ++i)
        {
            h ^= b[i];
            h *= 1099511628211ull;
        }
    }
};

constexpr double kPi = 3.14159265358979323846;

struct Strike
{
    int64_t sample;
    int row;          // -1: the pedal, at value `velocity`
    cymbalis::Stick stick;
    int velocity;     // MIDI 1 .. 127 (the pedal: 0 .. 127)
};

// The rows the preset plays, and with which sticks.
std::vector<std::pair<int, cymbalis::Stick>> rowsAndSticks(int preset)
{
    std::vector<std::pair<int, cymbalis::Stick>> out;
    for (int r = 0; r < cymbalis::kNumSlots; ++r)
    {
        if (! cymbalis::rowPlays(preset, r)) continue;
        out.push_back({ r, cymbalis::Stick::tip });
        if (cymbalis::hasStickChoice(preset, r)) out.push_back({ r, cymbalis::Stick::shoulder });
    }
    return out;
}

struct Case
{
    double sr;
    int block;
};

// One case: the preset `k` at sr in blocks of `block`. Returns the hash; strikes counts the strikes played.
uint64_t runCase(const std::shared_ptr<const cymbalis::PresetLibrary>& lib, int k, const Case& cs, int& strikes, float& peak, bool& finite)
{
    const double sr = cs.sr;
    const int next = (k + 1) % cymbalis::kNumPresets;
    auto at = [sr](double t) { return (int64_t) std::llround(t * sr); };

    std::vector<Strike> ev;
    const auto rs = rowsAndSticks(k);
    const int vels[] = { 1, 40, 80, 110, 127 };
    const double step = 2.9 / (double) (rs.size() * 5);
    double t = 0.02;
    for (const auto& [row, stick] : rs)
        for (const int v : vels)
        {
            ev.push_back({ at(t), row, stick, v });
            t += step;
        }
    const int cycle[] = { 20, 60, 100, 127, 45, 90, 8 };
    int i = 0;
    for (double u = 3.0; u < 4.95; u += 0.1, ++i)
    {
        const auto& [row, stick] = rs[(size_t) i % rs.size()];
        ev.push_back({ at(u), row, stick, cycle[i % 7] });
    }
    ev.push_back({ at(5.0), rs[0].first, rs[0].second, 127 });
    const auto rn = rowsAndSticks(next);
    i = 0;
    for (double u = 5.1; u < 5.95; u += 0.1, ++i)
    {
        const auto& [row, stick] = rn[(size_t) i % rn.size()];
        ev.push_back({ at(u), row, stick, cycle[(i + 3) % 7] });
    }
    for (int m = 0; m * 0.01 < 6.0; ++m)
    {
        const double o = 0.5 - 0.5 * std::cos(2.0 * kPi * (m * 0.01) / 1.5);
        ev.push_back({ at(m * 0.01), -1, cymbalis::Stick::none, (int) std::lround(127.0 * o) });
    }
    std::stable_sort(ev.begin(), ev.end(), [](const Strike& a, const Strike& b) { return a.sample < b.sample; });
    const bool chain = lib->hasChain(k);
    const int64_t chainAt[] = { at(1.0), at(2.2), at(3.5), at(4.6) };
    const int64_t switchAt = at(5.0) + 1;   // the block after the hard hit's

    auto inst = std::make_unique<cymbalis::CymbalInstrument>(lib);
    inst->setPreset(k);
    inst->prepare(sr);

    const int64_t total = at(6.0);
    std::vector<float> L((size_t) cs.block), R((size_t) cs.block);
    Fnv h;
    size_t e = 0;
    int chainStep = 0;
    bool switched = false;
    strikes = 0;
    for (int64_t s = 0; s < total; s += cs.block)
    {
        const int n = (int) std::min<int64_t>(cs.block, total - s);
        const double tb = (double) s / sr;
        // between blocks: the chain switch, the preset switch and the loader
        while (chain && chainStep < 4 && chainAt[chainStep] <= s) inst->setChainOn(k, chainStep++ % 2 == 0);
        if (! switched && s >= switchAt)
        {
            inst->setPreset(next);
            switched = true;
        }
        inst->loaderTick();
        const double vs = tb < 3.0 ? 1.0 : tb < 4.0 ? 0.5 : tb < 5.0 ? 0.0 : 1.0;
        inst->beginBlock(L.data(), R.data(), n,
                         { vs, 0.5 - 0.5 * std::cos(2.0 * kPi * tb / 3.0), 0.5 - 0.5 * std::cos(2.0 * kPi * tb / 2.2) });
        for (; e < ev.size() && ev[e].sample < s + n; ++e)
        {
            const int pos = (int) (ev[e].sample - s);
            if (ev[e].row < 0)
                inst->setPedal(ev[e].velocity, pos);
            else if (inst->strikeRow(ev[e].row, ev[e].stick, ev[e].velocity / 127.0, pos))
                ++strikes;
        }
        inst->endBlock();
        for (int j = 0; j < n; ++j)
        {
            h.add(&L[(size_t) j], sizeof(float));
            h.add(&R[(size_t) j], sizeof(float));
            finite = finite && std::isfinite(L[(size_t) j]) && std::isfinite(R[(size_t) j]);
            peak = std::max({ peak, std::fabs(L[(size_t) j]), std::fabs(R[(size_t) j]) });
        }
    }
    return h.h;
}
} // namespace

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::fprintf(stderr, "usage: modalis_cymbal_identity PRESETS_DIR [--full]\n");
        return 2;
    }
    noDenormals();
    const std::string dir = argv[1];
    const bool full = argc > 2 && std::string(argv[2]) == "--full";

    std::map<std::string, std::vector<char>> files;
    const auto t0 = std::chrono::steady_clock::now();
    const auto lib = cymbalis::PresetLibrary::load([&](const std::string& name, std::size_t& size) -> const void* {
        std::ifstream f(dir + "/" + name, std::ios::binary);
        if (! f)
        {
            size = 0;
            return nullptr;
        }
        auto& bytes = files[name];
        bytes.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
        size = bytes.size();
        return bytes.data();
    });
    std::fprintf(stderr, "library loaded in %.0f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    bool ok = true;
    for (int k = 0; k < cymbalis::kNumPresets; ++k)
        if (! lib->preset(k).error.empty())
        {
            std::printf("%s failed to load: %s\n", cymbalis::kPresets[(size_t) k].id, lib->preset(k).error.c_str());
            ok = false;
        }
    if (! ok) return 1;

    // how long a preset's cymbal takes to build and prepare (stderr only: it varies)
    for (int k = 0; k < cymbalis::kNumPresets; ++k)
    {
        cymbalis::CymbalInstrument inst(lib);
        inst.prepare(48000.0);
        const auto b0 = std::chrono::steady_clock::now();
        inst.setPreset(k);
        inst.loaderTick();
        std::fprintf(stderr, "%-20s built at 48 kHz in %6.1f ms\n", cymbalis::kPresets[(size_t) k].id,
                     std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - b0).count());
    }

    std::vector<Case> cases;
    if (full)
    {
        for (const double sr : { 44100.0, 96000.0 })
            for (const int b : { 1, 37, 64, 128, 4096 }) cases.push_back({ sr, b });
    }
    else
        cases = { { 44100.0, 37 }, { 44100.0, 4096 }, { 96000.0, 128 } };

    Fnv all;
    for (int k = 0; k < cymbalis::kNumPresets; ++k)
        for (const auto& cs : cases)
        {
            int strikes = 0;
            float peak = 0.0f;
            bool finite = true;
            const uint64_t h = runCase(lib, k, cs, strikes, peak, finite);
            char line[200];
            std::snprintf(line, sizeof line, "%-20s %6.0f Hz %5d  %016llx  %3d strikes  peak %.6f%s\n", cymbalis::kPresets[(size_t) k].id, cs.sr,
                          cs.block, (unsigned long long) h, strikes, (double) peak, finite ? "" : "  NOT FINITE");
            std::fputs(line, stdout);
            all.add(line, std::strlen(line));
            ok = ok && finite && strikes > 0;
        }
    std::printf("all cases  %016llx\n", (unsigned long long) all.h);
    return ok ? 0 : 1;
}
