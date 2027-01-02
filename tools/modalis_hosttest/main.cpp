// modalis_hosttest — drives the plugin's processor the way a host does (no audio device).
//
//   modalis_hosttest checks           run the processor checks (exit code 1 on failure)
//   modalis_hosttest checks --cymbals the kit cymbals' checks only (and theirs in the MIDI maps)
//   modalis_hosttest bench [--seconds S] [--one-thread] [--shell X] [--calf]
//                                      CPU use with every drum ringing: the one-thread table,
//                                      then per block, paced, at 1-3 threads (S s per case, 4);
//                                      --one-thread: the one-thread table only;
//                                      --shell X: every drum's Shell Resonance at X (default 0, off)
//                                      --calf: Heads at Calftone (the snares, toms and bass drums), the bass drums' Beater at Felt
//   modalis_hosttest render SEQ OUT   play SEQ (JSON: sample_rate, duration, block,
//                                      events [[time_s, row_id, velocity 1..127], ...]; a kit cymbal's
//                                      row as "ride/BELL"; optional "pedal": [[time_s, 0..127], ...],
//                                      "kit_cymbals": { key: { on, preset, chain, volume_db, ... } })
//                                      through processBlock and write a 24-bit stereo WAV
//                                      (optional "params": { parameter_id: value, ... };
//                                      "automation": [[time_s, parameter_id, value], ...],
//                                      each set before the block it falls in;
//                                      "velocity_maps": { drum_key: { "strength": [[vel, vel], ...],
//                                      "strike": [[vel, offset], ...], "rim_from": vel }, ... })
//                         [--raw OUT.f32]  also the float samples, L then R (md5sum)
//                         [--threads N]    the drums through a pool of N threads (test only)
//                         [--session-out F] write the session after the render (getStateInformation)
//                                      (optional "session": a saved session's file, loaded first)
//                                      (optional "add_drums": [[type, name], ...]: drums added, e.g. the
//                                      roto-toms, their rows on notes from 65 up; events "<name>",
//                                      "<name>_rim", "<name>_side" (a side stick row), settings "<name>_<setting>")
#include "PluginProcessor.h"
#include "PackedBake.h"
#include "SessionState.h"
#include "dsp/Shell.h"
#include "PluginEditor.h"
#include "ui/EditorSize.h"
#include "ui/CymbalTab.h"
#include "ui/CymbalWire.h"
#include "dsp/Json.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <chrono>
#include <cmath>
#include <iostream>
#include <sstream>
#include <fstream>
#include <functional>
#include <algorithm>
#include <atomic>
#include <thread>
#include <map>
#include <set>

using namespace tympanis;

namespace
{
int failures = 0;
void check(bool ok, const juce::String& what)
{
    std::cout << (ok ? "  ok    " : "  FAIL  ") << what << "\n";
    if (! ok) ++failures;
}
// (Held checks, reported but not counted while what they check is reworked on Kris's word: none since 2026-12-24, when the
// Snare's Wire Tension and Wood Hoops checks, held from 2026-12-22 for its refitted models, were reworked for them.)

// The kit cymbals' MIDI as before General MIDI became their default (2026-12-10): kit cymbals 1-9
// on channels 1-9 with Cymbalis's default notes. The checks of how kit cymbals play, learn, route
// and save were written against it; they set it on every Host they make (they test behaviour, not
// the defaults, which the first block of cymbalChecks checks).
bool gCymbalisLayout = false;
void useCymbalisLayout(TympanisProcessor& p)
{
    for (int k = 0; k < 9; ++k)
    {
        p.setKitCymbalChannel(k, k + 1);
        for (int q = 0; q < cymbalis::kNumPresets; ++q)
            if (q == 0 || cymbalis::kPresets[(size_t) q].ownNotes)
                for (int r = 0; r < kCymbalRows; ++r)
                    p.setKitCymbalPresetNote(k, q, r, cymbalis::defaultNote(q, r));
    }
}

struct Host
{
    std::unique_ptr<TympanisProcessor> p;
    double sr;
    int block;
    // threads > 1: the drums through a pool (the processor's test-only setting, before prepare)
    Host(double sampleRate, int blockSize, int threads = 1, int timingSamples = 0) : sr(sampleRate), block(blockSize)
    {
        p.reset(static_cast<TympanisProcessor*>(createPluginFilter()));
        p->setRenderThreadsForTesting(threads, timingSamples);
        p->setPlayConfigDetails(0, 2, sr, block);
        p->prepareToPlay(sr, block);
        if (gCymbalisLayout)
            useCymbalisLayout(*p);
    }
    std::vector<float> lastRight;
    // the kit cymbals' hit events taken from the processor (cymbalHits), not yet asked for
    std::array<std::vector<cymbalis::HitEvent>, kNumKitCymbals> cymbalHitsPending;
    void set(const char* id, float v)
    {
        auto* prm = p->parameter(id);
        if (prm == nullptr) { std::cout << "  FAIL  no parameter " << id << "\n"; ++failures; return; }
        prm->setValueNotifyingHost(prm->convertTo0to1(v));
        p->solveLugsNow();   // a tom's lug turns or LUG DETUNE solved now (the plugin's solver does it within 40 ms)
    }
    // Plays (sample, note, velocity) events for n samples in blocks of `blk`; returns the left
    // channel (the right one is in lastRight).
    // onBlock(s), if set, is called before each block, with its first sample (parameter moves).
    std::vector<float> play(const std::vector<std::tuple<int64_t, int, int>>& ev, int64_t n, int blk, int channel = 10,
                            const std::function<void(int64_t)>& onBlock = {})
    {
        std::vector<float> out((size_t) n);
        lastRight.assign((size_t) n, 0.0f);
        juce::AudioBuffer<float> buf(2, blk);
        size_t ei = 0;
        for (int64_t s = 0; s < n; s += blk)
        {
            const int len = (int) std::min<int64_t>(blk, n - s);
            buf.setSize(2, len, false, false, true);
            juce::MidiBuffer midi;
            if (onBlock) onBlock(s);
            while (ei < ev.size() && std::get<0>(ev[ei]) < s + len)
            {
                midi.addEvent(juce::MidiMessage::noteOn(channel, std::get<1>(ev[ei]), (juce::uint8) std::get<2>(ev[ei])),
                              (int) (std::get<0>(ev[ei]) - s));
                ++ei;
            }
            p->processBlock(buf, midi);
            std::copy(buf.getReadPointer(0), buf.getReadPointer(0) + len, out.begin() + s);
            std::copy(buf.getReadPointer(1), buf.getReadPointer(1) + len, lastRight.begin() + s);
        }
        return out;
    }
    // Plays any MIDI messages (sample, message) for n samples in blocks of `blk`, as play() does.
    std::vector<float> playMidi(std::vector<std::pair<int64_t, juce::MidiMessage>> ev, int64_t n, int blk,
                                const std::function<void(int64_t)>& onBlock = {})
    {
        std::stable_sort(ev.begin(), ev.end(), [](const auto& x, const auto& y) { return x.first < y.first; });
        std::vector<float> out((size_t) n);
        lastRight.assign((size_t) n, 0.0f);
        juce::AudioBuffer<float> buf(2, blk);
        size_t ei = 0;
        for (int64_t s = 0; s < n; s += blk)
        {
            const int len = (int) std::min<int64_t>(blk, n - s);
            buf.setSize(2, len, false, false, true);
            juce::MidiBuffer midi;
            if (onBlock) onBlock(s);
            for (; ei < ev.size() && ev[ei].first < s + len; ++ei) midi.addEvent(ev[ei].second, (int) (ev[ei].first - s));
            p->processBlock(buf, midi);
            std::copy(buf.getReadPointer(0), buf.getReadPointer(0) + len, out.begin() + s);
            std::copy(buf.getReadPointer(1), buf.getReadPointer(1) + len, lastRight.begin() + s);
        }
        return out;
    }
};
using MidiEvents = std::vector<std::pair<int64_t, juce::MidiMessage>>;

// A drum's index in kDrums by its key.
int drumIndex(const char* key)
{
    for (size_t d = 0; d < kDrums.size(); ++d)
        if (std::string(kDrums[d].key) == key) return (int) d;
    return 0;
}

// A row's index in kRows by its ID.
int rowIndex(const char* id)
{
    for (size_t r = 0; r < kRows.size(); ++r)
        if (std::string(kRows[r].id) == id) return (int) r;
    std::cout << "  FAIL  no row " << id << "\n";
    ++failures;
    return 0;
}
// The strongest spectral peak of y between lo and hi Hz (its first second, Hann window, 1/8 Hz bins).
double mainPeakHz(const std::vector<float>& y, double sr, double lo, double hi)
{
    const int n = (int) std::min<size_t>(y.size(), (size_t) sr);
    double best = 0, bestF = 0;
    for (double f = lo; f <= hi; f += 0.125)
    {
        double re = 0, im = 0;
        const double w = 2 * 3.14159265358979323846 * f / sr;
        for (int i = 0; i < n; ++i)
        {
            const double win = 0.5 - 0.5 * std::cos(2 * 3.14159265358979323846 * i / (n - 1));
            re += y[(size_t) i] * win * std::cos(w * i);
            im -= y[(size_t) i] * win * std::sin(w * i);
        }
        if (re * re + im * im > best) { best = re * re + im * im; bestF = f; }
    }
    return bestF;
}
// The energy-weighted (geometric) centre of a hit's spectrum between lo and hi Hz over its first 0.5 s: the pitch of
// a main mode that is a cluster (the snares' two heads), where the strongest single peak can jump within it.
double clusterHz(const std::vector<float>& y, double sr, double lo, double hi)
{
    const int n = (int) std::min<size_t>(y.size(), (size_t) (0.5 * sr));
    double sw = 0, sl = 0;
    for (double f = lo; f <= hi; f += 0.5)
    {
        double re = 0, im = 0;
        const double w = 2 * 3.14159265358979323846 * f / sr;
        for (int i = 0; i < n; ++i)
        {
            const double win = 0.5 - 0.5 * std::cos(2 * 3.14159265358979323846 * i / (n - 1));
            re += y[(size_t) i] * win * std::cos(w * i);
            im -= y[(size_t) i] * win * std::sin(w * i);
        }
        const double e = re * re + im * im;
        sw += e;
        sl += e * std::log(f);
    }
    return sw > 0 ? std::exp(sl / sw) : 0.0;
}
// The drum a row plays (KitMap.h index).
int rowDrum(const char* rowId) { return kRows[(size_t) rowIndex(rowId)].drum; }
// The piccolo (a drum of its own since Kris, 2026-12-13: + ADD's PICCOLO SNARE) put in the Snare's slot: the slot
// keeps its key ("snare1"), so its settings and rows (snare1, snare1_rim, snare1_side) are the piccolo's
void piccoloInSnareSlot(Host& h)
{
    if (! h.p->replaceDrum(rowDrum("snare1"), "snarepic")) { std::cout << "  FAIL  the piccolo into the Snare's slot\n"; ++failures; }
    h.play({}, 512, 256);
}

double peak(const std::vector<float>& x, size_t a = 0, size_t b = SIZE_MAX)
{
    double m = 0;
    for (size_t i = a; i < std::min(b, x.size()); ++i) m = std::max(m, (double) std::fabs(x[i]));
    return m;
}
bool finite(const std::vector<float>& x)
{
    for (float v : x) if (! std::isfinite(v)) return false;
    return true;
}

// ---- The kit cymbals (KitCymbals.h; docs/PLUGIN.md, "The kit cymbals")
// The default kit: kit cymbal k plays Cymbalis's preset k (kPresets order) on channel k + 1; kit cymbal 10 is empty.
constexpr int kNova = 0, kStine = 1, kSwish = 3, kAzCrash = 6, kHatKit = 8, kEmptyKit = 9;
// a Cymbalis preset's index by its id (the indices move as Cymbalis adds presets: 18" MEDIUM-THIN CRASH 7 -> 8 and
// 22" RAVEN 4 -> 5 with 20" HEAVY EARTH RIDE and the two new hats, Cymbalis 438003d)
int presetIndexOf(std::string_view id)
{
    for (int p = 0; p < cymbalis::kNumPresets; ++p)
        if (id == cymbalis::kPresets[(size_t) p].id) return p;
    return -1;
}
constexpr int kBell = 0, kBow = 1, kEdge = 2;

juce::MidiMessage noteOn(int ch, int note, int vel) { return juce::MidiMessage::noteOn(ch, note, (juce::uint8) vel); }
juce::MidiMessage controller(int ch, int cc, int value) { return juce::MidiMessage::controllerEvent(ch, cc, value); }

// Every hit event a kit cymbal pushed since the last call: the processor's cymbal hits for the
// editor (it takes each instrument's own every block), kept per kit cymbal until asked for.
std::vector<cymbalis::HitEvent> cymbalHits(Host& h, int k)
{
    TympanisProcessor::CymbalHitEvent e {};
    while (h.p->popCymbalHit(e)) h.cymbalHitsPending[(size_t) e.kitCymbal].push_back(e.hit);
    return std::exchange(h.cymbalHitsPending[(size_t) k], {});
}
void clearCymbalHits(Host& h)
{
    TympanisProcessor::CymbalHitEvent e {};
    while (h.p->popCymbalHit(e)) {}
    for (auto& v : h.cymbalHitsPending) v.clear();
}
bool allZero(const std::vector<float>& x, size_t a = 0, size_t b = SIZE_MAX)
{
    for (size_t i = a; i < std::min(b, x.size()); ++i)
        if (x[i] != 0.0f) return false;
    return true;
}
// The first row of a preset that offers a choice of stick, or -1.
int stickChoiceRow(int preset)
{
    for (int r = 0; r < kCymbalRows; ++r)
        if (cymbalis::hasStickChoice(preset, r)) return r;
    return -1;
}
// A drum row with this default note.
int drumRowWithNote(int note)
{
    for (size_t r = 0; r < kRows.size(); ++r)
        if (kRows[r].defaultNote == note) return (int) r;
    return -1;
}
// A kit cymbal's whole setting, for comparing sessions: its own, and its note map's and chain
// switches for every preset.
juce::String kitCymbalText(TympanisProcessor& p, int k)
{
    auto& nm = p.kitCymbalNoteMapForTesting(k);
    auto& in = p.kitCymbalInstrumentForTesting(k);
    juce::String t;
    t << (p.isKitCymbalOn(k) ? "on" : "off") << " preset " << p.getKitCymbalPreset(k) << " ch " << p.getKitCymbalChannel(k) << " pedal CC "
      << p.getKitCymbalPedalCc(k);
    for (int q = 0; q < cymbalis::kNumPresets; ++q)
    {
        t << " | " << q << " notes";
        for (int r = 0; r < kCymbalRows; ++r) t << " " << nm.slotNote(q, r);
        t << " sticks";
        for (int r = 0; r < kCymbalRows; ++r) t << " " << (int) nm.slotStick(q, r);
        t << " chain " << (int) (in.presetHasChain(q) && in.chainOn(q));
    }
    t << " | values";
    for (size_t v = 0; v < kCymbalValues.size(); ++v) t << " " << p.getKitCymbalValue(k, (CymbalValue) v);
    return t;
}
juce::String allKitCymbalsText(TympanisProcessor& p)
{
    juce::String t;
    for (int k = 0; k < kNumKitCymbals; ++k) t << kitCymbalText(p, k) << "\n";
    return t;
}
// The session with its KitCymbals child edited by `edit` (or removed, with a null edit): sessions
// from before the kit cymbals, and saved values Modalis would not write itself.
juce::MemoryBlock editedSession(TympanisProcessor& p, const std::function<void(juce::ValueTree&)>& edit)
{
    juce::MemoryBlock mb;
    p.getStateInformation(mb);
    auto xml = juce::AudioProcessor::getXmlFromBinary(mb.getData(), (int) mb.getSize());
    auto root = juce::ValueTree::fromXml(*xml);
    auto kc = root.getChildWithName("KitCymbals");
    if (edit) edit(kc);
    else root.removeChild(kc, nullptr);
    juce::MemoryBlock out;
    juce::AudioProcessor::copyXmlToBinary(*root.createXml(), out);
    return out;
}

// A kit cymbal's saved attribute in a session (void when it isn't saved)
juce::var savedKitCymbalAttribute(const juce::MemoryBlock& mb, int k, const char* name)
{
    auto xml = juce::AudioProcessor::getXmlFromBinary(mb.getData(), (int) mb.getSize());
    if (xml == nullptr) return {};
    const auto t = juce::ValueTree::fromXml(*xml).getChildWithName("KitCymbals").getChildWithProperty("key", kKitCymbals[(size_t) k].key);
    return t.hasProperty(name) ? t.getProperty(name) : juce::var();
}

// The kit builder's engine (Kit::init with a list of instances): the list 0 .. N-1 is the kit as
// before, bit for bit; a model listed twice gives two drums of their own (each rings on its own;
// with different salts their hit variation differs).
// The kit builder's drum slots (Kris, 2026-12-10): the default kit as today's 15 drums; drums
// added, duplicated, replaced and removed; their rows, notes and settings; the session.

// When two processors that should play alike don't: what differs (their settings' raw values, the first
// differing sample).
void reportDifference(TympanisProcessor& a, TympanisProcessor& b, const std::vector<float>& ya, const std::vector<float>& yb)
{
    size_t i = 0;
    while (i < ya.size() && i < yb.size() && ya[i] == yb[i]) ++i;
    std::printf("    first differing sample %zu of %zu (%.9g vs %.9g)\n", i, ya.size(), i < ya.size() ? ya[i] : 0.0f, i < yb.size() ? yb[i] : 0.0f);
    int shown = 0;
    for (auto* s : a.drumSettingList())
    {
        const auto* ra = a.parameterRaw(s->getParameterID());
        const auto* rb = b.parameterRaw(s->getParameterID());
        if (ra != nullptr && rb != nullptr && ra->load() != rb->load() && shown++ < 20)
            std::printf("    %s: %.9g vs %.9g\n", s->getParameterID().toRawUTF8(), ra->load(), rb->load());
    }
    for (const char* id : { "main_volume", "snare_buzz" })
        if (auto* ra = a.parameterRaw(id); ra != nullptr && b.parameterRaw(id) != nullptr && ra->load() != b.parameterRaw(id)->load())
            std::printf("    %s: %.9g vs %.9g\n", id, ra->load(), b.parameterRaw(id)->load());
    std::printf("    settings differing: %d; drums %d vs %d\n", shown, a.drumCount(), b.drumCount());
}

void kitSlotChecks()
{
    // a drum put in the Snare's slot after the piccolo was there (Kris, 2026-12-12: REAPER crashed in Drum::strike
    // when the Snare's PICCOLO state outlived it, its hits taking an engine the new drum doesn't have)
    {
        Host h(44100, 256);
        auto& p = *h.p;
        piccoloInSnareSlot(h);
        h.play({ { 10, 38, 100 } }, 4410, 256);                             // the piccolo played
        const int sn = rowDrum("snare1");
        const bool replaced = p.replaceDrum(sn, "roto12");
        int head = -1;
        for (size_t r = 0; r < p.rows().size(); ++r)
            if (p.rows()[r].drum == sn && p.rows()[r].art == tympanis::Art::Head) head = (int) r;
        if (head >= 0 && p.getRowNote(head) == tympanis::kNoteNone) p.setRowNote(head, 38);
        const auto y = head >= 0 ? h.play({ { 10, p.getRowNote(head), 110 } }, 22050, 256) : std::vector<float>();
        check(replaced && head >= 0 && finite(y) && peak(y) > 0.01,
              "a 12\" roto-tom in the Snare's slot after the piccolo was there plays (no piccolo engine taken)");
    }
    // every drum type into the Snare's, Kick 1's, Tom 1's and Floor Tom 1's slots, each first set off its defaults
    // (every Size, Snares, Heads, Hoops and Beater switch on, a velocity map with a rim shot threshold), then every
    // row of the new drum played at velocity 1, 64 and 127, then the slot's own drum back and played: no crash, output
    // finite, the new drum's head sounds (Kris, 2026-12-12: "a more thorough check")
    {
        std::vector<std::string> types;
        for (const auto& t : tympanis::kDrums) types.push_back(t.key);
        for (const auto& t : tympanis::kExtraDrumTypes) types.push_back(t.key);
        Host h(44100, 256);
        auto& p = *h.p;
        int cases = 0, good = 0;
        juce::String bad;
        const auto offDefaults = [&](int d) {
            const juce::String k(p.drumInfo(d).key);
            for (const char* s : { "_size", "_heads", "_hoops", "_beater" })
                if (auto* q = p.parameter(k + s)) q->setValueNotifyingHost(1.0f);
            if (auto* q = p.parameter(k + "_snares")) q->setValueNotifyingHost(0.0f);
            if (auto* q = p.parameter(k + "_wire_tension")) q->setValueNotifyingHost(1.0f);
            tympanis::VelocityMap m;
            m.rimFrom = 90;
            p.setVelocityMap(d, m);
        };
        const auto playAll = [&](int d, bool& sounded) {
            bool ok = true;
            sounded = false;
            for (size_t r = 0; r < p.rows().size(); ++r)
            {
                if (p.rows()[r].drum != d) continue;
                if (p.getRowNote((int) r) == tympanis::kNoteNone) p.setRowNote((int) r, 120 - (int) p.rows()[r].art);
                for (const int vel : { 1, 64, 127 })
                {
                    const auto y = h.play({ { p.getDrumChannel(d), p.getRowNote((int) r), vel } }, 8820, 256);
                    ok = ok && finite(y);
                    if (p.rows()[r].art == tympanis::Art::Head && vel == 127) sounded = peak(y) > 1e-3;
                }
            }
            return ok;
        };
        for (const char* home : { "snare1", "kick1", "tom1", "tom5" })
            for (const auto& t : types)
            {
                const int d = rowDrum(home);
                offDefaults(d);
                h.play({}, 2205, 256);   // applied
                ++cases;
                bool sounded = false, back = false;
                const bool rep = p.replaceDrum(d, t.c_str());
                const bool okNew = rep && playAll(d, sounded);
                offDefaults(d);
                h.play({}, 2205, 256);
                const bool rep2 = p.replaceDrum(d, home);
                const bool okBack = rep2 && playAll(d, back);
                if (okNew && sounded && okBack && back) ++good;
                else bad << " " << home << "->" << t.c_str() << (rep ? "" : "(no replace)") << (okNew ? "" : "(not finite)") << (sounded ? "" : "(silent)") << (back ? "" : "(back silent)");
            }
        check(good == cases, "every drum type into the Snare's, Kick 1's, Tom 1's and Floor Tom 1's slots off their defaults, every row played, "
                             "then back: no crash, finite, heads sound (" + juce::String(good) + " / " + juce::String(cases) + ")" + bad);
    }
    // a bass drum at 18" stays 18" when the kit is rebuilt (an edit elsewhere: new engines, Size applied again)
    {
        Host a(44100, 256), b(44100, 256);
        for (Host* hh : { &a, &b }) { hh->p->parameter("kick1_size")->setValueNotifyingHost(1.0f); hh->play({}, 2205, 256); }
        const int added = b.p->addDrum("tom8");
        const auto ya = a.play({ { 10, 36, 110 } }, 22050, 256), yb = b.play({ { 10, 36, 110 } }, 22050, 256);
        double e = 0, d2 = 0;
        for (size_t i = 0; i < ya.size() && i < yb.size(); ++i) { e += (double) ya[i] * ya[i]; d2 += (double) (ya[i] - yb[i]) * (ya[i] - yb[i]); }
        check(added >= 0 && d2 < 1e-6 * e, "Kick 1 at 18\" plays the same after a drum is added elsewhere (the kit rebuilt): its Size applied again");
    }
    // a drum put in a slot plays with the standard velocity map: the old drum's rim shot threshold doesn't carry over
    {
        Host a(44100, 256), b(44100, 256);
        tympanis::VelocityMap m;
        m.rimFrom = 90;
        a.p->setVelocityMap(rowDrum("snare1"), m);
        a.p->replaceDrum(rowDrum("snare1"), "tom8");
        b.p->replaceDrum(rowDrum("snare1"), "tom8");
        int ra = -1;
        for (size_t r = 0; r < a.p->rows().size(); ++r)
            if (a.p->rows()[r].drum == rowDrum("snare1") && a.p->rows()[r].art == tympanis::Art::Head) ra = (int) r;
        for (Host* hh : { &a, &b }) { hh->p->setRowNote(ra, 38); hh->set("snare1_hit_variation", 0.0f); }
        const auto ya = a.play({ { 10, 38, 120 } }, 22050, 256), yb = b.play({ { 10, 38, 120 } }, 22050, 256);
        check(ra >= 0 && ya == yb, "a drum put in the Snare's slot plays with the standard velocity map (the Snare's rim shot threshold not kept)");
    }

    // kit edits while the host plays (Kris, 2026-12-12: REAPER crashed changing a drum: the audio thread read the new
    // slot's engine numbers against the old kit while it was rebuilt). One thread plays blocks with hits as a host
    // does; this one replaces, adds and removes drums meanwhile (the roto-toms and the copper snare: their engines come last).
    for (const auto& [swapTo, added, what] : { std::tuple<const char*, const char*, const char*> { "roto12", "roto8", "the Snare to a 12\" roto-tom and back, an 8\" roto-tom added and removed" },
                                              { "snarecu", "snarecu", "the Snare to the copper snare and back, a copper snare added and removed" } })
    {
        Host h(44100, 256);
        auto& p = *h.p;
        std::atomic<bool> stop { false };
        std::atomic<int> blocks { 0 };
        std::atomic<bool> finiteOut { true };
        std::thread audio([&] {
            juce::AudioBuffer<float> buf(2, 256);
            int k = 0;
            while (! stop.load())
            {
                juce::MidiBuffer midi;
                if (++k % 8 == 0)
                    for (const int note : { 38, 40, 37, 65, 66, 67 }) midi.addEvent(juce::MidiMessage::noteOn(10, note, (juce::uint8) 110), 7);
                p.processBlock(buf, midi);
                for (int c = 0; c < 2; ++c)
                    for (int i = 0; i < 256; ++i)
                        if (! std::isfinite(buf.getSample(c, i))) finiteOut = false;
                blocks.fetch_add(1);
            }
        });
        const int sn = rowDrum("snare1");
        int edits = 0;
        for (int i = 0; i < 40; ++i)
        {
            edits += p.replaceDrum(sn, swapTo) ? 1 : 0;
            p.parameter(juce::String(p.drumInfo(sn).key) + "_decay")->setValueNotifyingHost(i % 2 ? 0.3f : 0.7f);
            const int a = p.addDrum(added);
            edits += a >= 0 ? 1 : 0;
            edits += p.replaceDrum(sn, "snare1") ? 1 : 0;
            if (a >= 0) edits += p.removeDrum(a) ? 1 : 0;
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        stop = true;
        audio.join();
        check(edits == 160 && blocks.load() > 0 && finiteOut.load(),
              "kit edits while playing (" + juce::String(what) + ", 40 times, "
              "blocks on another thread): no crash, finite output (" + juce::String(blocks.load()) + " blocks)");
    }

    std::cout << "Kit slots\n";
    Host h(44100, 256);
    auto& p = *h.p;
    {
        bool same = p.drumCount() == 15 && p.rows().size() == kRows.size();
        for (size_t d = 0; d < kDrums.size() && same; ++d)
            same = p.drumActive((int) d) && juce::String(p.drumInfo((int) d).key) == kDrums[d].key && juce::String(p.drumInfo((int) d).name) == kDrums[d].name;
        for (size_t r = 0; r < kRows.size() && same; ++r)
            same = juce::String(p.rows()[r].id) == kRows[r].id && p.rows()[r].drum == kRows[r].drum && p.rows()[r].art == kRows[r].art
                   && p.getRowNote((int) r) == kRows[r].defaultNote;
        check(same && ! p.drumActive(15), "the default kit: today's 15 drums in slots 1-15 under their keys, the rows as kRows with their notes");
    }
    // the 8" tom added: slot 16, key drum16, a head and a rim shot on the next free notes (65, 67: the gong drum on 66 since
    // 2026-12-31), its settings
    const int t8 = p.addDrum("tom8");
    {
        int head = -1, rim = -1;
        for (size_t r = 0; r < p.rows().size(); ++r)
            if (p.rows()[r].drum == t8) (p.rows()[r].art == tympanis::Art::Head ? head : rim) = (int) r;
        auto* size = p.parameter("drum16_size");
        const bool range = size != nullptr && std::abs(size->convertFrom0to1(0.0f) - 5.0f) < 1e-4f && std::abs(size->convertFrom0to1(1.0f) - 7.0f) < 1e-4f
                           && std::abs(size->convertFrom0to1(size->getDefaultValue()) - 7.0f) < 1e-4f;
        check(t8 == 15 && juce::String(p.drumInfo(t8).key) == "drum16" && p.drumCount() == 16 && head >= 0 && rim >= 0
                  && p.getRowNote(head) == 65 && p.getRowNote(rim) == 67 && range && p.parameter("drum16_tune") != nullptr && p.getParameters().size() == 2,
              "the 8\" tom added: slot 16 (drum16), its head on 65 and rim shot on 67 (free on channel 10; the gong drum on 66), its own settings, Size 5 .. 7 (7\"); still 2 host parameters");
        const auto y8 = h.play({ { 10, 65, 110 } }, 22050, 256);
        const auto y10 = h.play({ { 10, 50, 110 } }, 22050, 256);    // Tom 1, the 10" it comes from
        check(peak(y8) > 0.01 && peak(y10) > 0.01 && y8 != y10, "the 8\" tom plays on its note, not as Tom 1 does");
    }
    // a duplicate: a 13" tom of its own, tuned on its own
    if (auto* t = p.parameter("tom3_tune")) t->setValueNotifyingHost(t->convertTo0to1(1.5f));
    const int dup = p.duplicateDrum(6);
    {
        auto* tu = p.parameter(juce::String(p.drumInfo(dup).key) + "_tune");
        const bool copied = tu != nullptr && std::abs(tu->convertFrom0to1(tu->getValue()) - 1.5f) < 1e-3f;
        if (tu != nullptr) tu->setValueNotifyingHost(tu->convertTo0to1(-2.0f));
        auto* orig = p.parameter("tom3_tune");
        check(dup == 16 && copied && orig != nullptr && std::abs(orig->convertFrom0to1(orig->getValue()) - 1.5f) < 1e-3f,
              "Tom 3 duplicated: a second 13\" (slot 17) with Tom 3's settings, then tuned on its own");
    }
    // Tom 1 replaced by an 8": its key, name rule and notes kept, its settings its new type's
    {
        const int noteBefore = p.getRowNote(8);   // kRows: Tom 1's head
        const bool ok = p.replaceDrum(4, "tom8");
        auto* size = p.parameter("tom1_size");
        int head = -1;
        for (size_t r = 0; r < p.rows().size(); ++r)
            if (p.rows()[r].drum == 4 && p.rows()[r].art == tympanis::Art::Head) head = (int) r;
        check(ok && juce::String(p.drumInfo(4).key) == "tom1" && juce::String(p.drumInfo(4).name) == "Tom 8\"" && head >= 0 && p.getRowNote(head) == noteBefore
                  && size != nullptr && std::abs(size->convertFrom0to1(1.0f) - 7.0f) < 1e-4f,
              "Tom 1 replaced by an 8\" tom: its key (tom1) and notes kept, named after its type, its Size 5 .. 7");
    }
    // Floor Tom 2 removed: its rows gone, its note silent, its settings gone
    {
        p.removeDrum(9);
        bool rowsGone = true;
        for (const auto& r : p.rows()) rowsGone = rowsGone && r.drum != 9;
        const auto y = h.play({ { 10, 41, 120 } }, 8820, 256);
        check(! p.drumActive(9) && rowsGone && peak(y) < 1e-6 && p.parameter("tom6_tune") == nullptr && p.drumCount() == 16,
              "Floor Tom 2 removed: its rows gone, its note (41) silent, its settings gone");
    }
    // the session keeps the kit
    {
        juce::MemoryBlock mb;
        p.getStateInformation(mb);
        Host b(44100, 256);
        b.p->setStateInformation(mb.getData(), (int) mb.getSize());
        bool same = b.p->drumCount() == p.drumCount() && b.p->rows().size() == p.rows().size();
        for (int d = 0; d < tympanis::kMaxDrums && same; ++d)
            same = b.p->drumActive(d) == p.drumActive(d)
                   && (! p.drumActive(d) || (juce::String(b.p->drumInfo(d).key) == p.drumInfo(d).key && juce::String(b.p->drumInfo(d).type) == p.drumInfo(d).type
                                              && juce::String(b.p->drumInfo(d).name) == p.drumInfo(d).name));
        for (size_t r = 0; r < p.rows().size() && same; ++r) same = b.p->getRowNote((int) r) == p.getRowNote((int) r);
        auto* tu = b.p->parameter(juce::String(p.drumInfo(dup).key) + "_tune");
        check(same && tu != nullptr && std::abs(tu->convertFrom0to1(tu->getValue()) + 2.0f) < 1e-3f,
              "the session keeps the kit: every drum's slot, key, type and name, the rows' notes, an added drum's settings");
        juce::MemoryBlock mb2;
        b.p->getStateInformation(mb2);
        check(mb == mb2, "the session saved again is the same");
    }
    {
        // a session from before the kit builder (no Drums part): the default kit
        juce::MemoryBlock mb;
        p.getStateInformation(mb);
        auto xml = juce::AudioProcessor::getXmlFromBinary(mb.getData(), (int) mb.getSize());
        auto root = juce::ValueTree::fromXml(*xml);
        root.removeChild(root.getChildWithName("Drums"), nullptr);
        juce::MemoryBlock old;
        p.copyXmlToBinary(*root.createXml(), old);
        Host b(44100, 256);
        b.p->addDrum("floor12");
        b.p->setStateInformation(old.getData(), (int) old.getSize());
        check(b.p->drumCount() == 15 && b.p->rows().size() == kRows.size(), "a session from before the kit builder opens the default kit");
    }
    p.resetKit();
    check(p.drumCount() == 15 && p.rows().size() == kRows.size() && p.parameter("tom6_tune") != nullptr && p.parameter("drum16_tune") == nullptr,
          "resetKit: the default kit again");

    // the roto-toms (Kris, 2026-12-11): added with no notes, Tune an octave (-6 .. +6), no Shell Resonance,
    // heads or hoops settings; a head and a rim shot each, an octave of pitch across the Tune range
    {
        Host r(44100, 256);
        auto& q = *r.p;
        // the 6", 14" and 16" made from the 8"'s and 12"'s models (2026-12-29): their main notes as played (the 14"
        // and 16" a little lower by default, Drum::setBaseTune)
        const char* types[] { "roto6", "roto8", "roto10", "roto12", "roto14", "roto16" };
        const double f0[] { 476, 344, 245, 187, 143.6, 110.1 };   // the recorded hits' main modes, the derived sizes'
        for (int i = 0; i < 6; ++i)
        {
            const int d = q.addDrum(types[i]);
            const juce::String k(d >= 0 ? q.drumInfo(d).key : "");
            int head = -1, rim = -1;
            for (size_t rr = 0; rr < q.rows().size(); ++rr)
                if (q.rows()[rr].drum == d) (q.rows()[rr].art == tympanis::Art::Head ? head : rim) = (int) rr;
            auto* tu = q.parameter(k + "_tune");
            const bool range = tu != nullptr && std::abs(tu->convertFrom0to1(0.0f) + 6.0f) < 1e-4f && std::abs(tu->convertFrom0to1(1.0f) - 6.0f) < 1e-4f;
            check(d >= 15 && head >= 0 && rim >= 0 && q.getRowNote(head) == tympanis::kNoteNone && q.getRowNote(rim) == tympanis::kNoteNone && range
                      && q.parameter(k + "_shell") == nullptr && q.parameter(k + "_heads") == nullptr && q.parameter(k + "_hoops") == nullptr
                      && q.parameter(k + "_strike_pos") != nullptr && q.parameter(k + "_lug_detune") != nullptr,
                  juce::String(q.drumInfo(d).name) + " added: a head and a rim shot row with no notes, Tune -6 .. +6 st, no shell, heads or hoops settings");
            if (head < 0 || rim < 0 || tu == nullptr) continue;
            q.setRowNote(head, 65 + 2 * i);
            q.setRowNote(rim, 66 + 2 * i);
            const auto yh = r.play({ { 10, 65 + 2 * i, 127 } }, 44100, 256);
            const auto yr = r.play({ { 10, 66 + 2 * i, 127 } }, 44100, 256);
            const double fh = mainPeakHz(yh, 44100, 0.85 * f0[i], 1.15 * f0[i]);
            tu->setValueNotifyingHost(tu->convertTo0to1(6.0f));
            const double fUp = mainPeakHz(r.play({ { 10, 65 + 2 * i, 100 } }, 44100, 256), 44100, 1.2 * fh, 1.6 * fh);
            tu->setValueNotifyingHost(tu->convertTo0to1(-6.0f));
            const double fDn = mainPeakHz(r.play({ { 10, 65 + 2 * i, 100 } }, 44100, 256), 44100, 0.6 * fh, 0.85 * fh);
            tu->setValueNotifyingHost(tu->convertTo0to1(0.0f));
            const double oct = 12 * std::log2(fUp / fDn);
            std::printf("        %s: head %.1f Hz; +6 st %.1f Hz, -6 st %.1f Hz (%.2f st apart); peaks at 127: head %.1f dBFS, rim shot %.1f dBFS\n",
                        types[i], fh, fUp, fDn, oct, 20 * std::log10(peak(yh)), 20 * std::log10(peak(yr)));
            check(finite(yh) && finite(yr) && peak(yh) > 0.01 && peak(yr) > 0.01 && yh != yr && std::abs(fh / f0[i] - 1) < 0.04 && std::abs(oct - 12) < 0.6,
                  juce::String(types[i]) + ": head and rim shot play on notes given them; the head near its recorded pitch; Tune -6 .. +6 spans an octave");
            // their lugs (Kris, 2026-12-28): one head, the rods as drawn (the 6" 4, the 8" 5, the 10" and 12" 6, the 14"
            // and 16" 8); every rod 2 turns up raises the fundamental as on the gong drum and the octobans (+158-160
            // cents), one rod turned changes the hit
            const int rodsOf[] { 4, 5, 6, 6, 8, 8 };
            const int rods = rodsOf[i];
            const auto id = [&](const char* head, int n) { return (k + "_lug_" + head + "_" + juce::String(n)).toStdString(); };
            const bool counts = q.lugCount(d) == rods && q.lugSingleHead(d) && q.parameter(id("top", rods)) != nullptr
                                && q.parameter(id("top", rods + 1)) == nullptr && q.parameter(id("bottom", 1)) == nullptr;
            // each hit in a host of its own (Hit Variation's generator moves on with every hit)
            const auto fresh = [&](const std::vector<std::pair<int, float>>& turns) {
                Host hr(44100, 256);
                const int dd = hr.p->addDrum(types[i]);
                for (size_t rr = 0; rr < hr.p->rows().size(); ++rr)
                    if (hr.p->rows()[rr].drum == dd && hr.p->rows()[rr].art == tympanis::Art::Head) hr.p->setRowNote((int) rr, 65);
                const juce::String kk(hr.p->drumInfo(dd).key);
                for (const auto& [n, v] : turns) hr.set((kk + "_lug_top_" + juce::String(n)).toRawUTF8(), v);
                return hr.play({ { 10, 65, 100 } }, 44100, 256);
            };
            const auto y0 = fresh({});
            const auto y1 = fresh({ { 1, -2.0f } });
            const bool back = fresh({ { 1, -2.0f }, { 1, 0.0f } }) == y0;
            for (int n = 1; n <= rods; ++n) r.set(id("top", n).c_str(), 2.0f);
            const float up = q.lugFundCents(d);
            for (int n = 1; n <= rods; ++n) r.set(id("top", n).c_str(), 0.0f);
            std::printf("        %s: rods %d, one head %d; one turned %s; back at 0 %s\n", types[i], q.lugCount(d), (int) q.lugSingleHead(d),
                        y1 != y0 ? "changes it" : "SAME", back ? "same bits" : "DIFFERS");
            check(counts && y1 != y0 && back && up > 150.0f && up < 170.0f,
                  juce::String(types[i]) + ": " + juce::String(rods) + " rods on one head; one turned changes the hit, back at 0 the same bits; "
                      "every rod 2 turns up " + juce::String(up, 1) + " cents");
        }
    }

    // the copper snare (Kris, 2026-12-12): added with notes on its head, rim shot and cross stick; the snares'
    // settings, heads and Shell Resonance, no hoops; Tune 0 its medium tuning (main mode about 211 Hz), -4 .. +4 st
    {
        Host r(44100, 256);
        auto& q = *r.p;
        const int d = q.addDrum("snarecu");
        const juce::String k(d >= 0 ? q.drumInfo(d).key : "");
        int rows[3] = { -1, -1, -1 };
        for (size_t rr = 0; rr < q.rows().size(); ++rr)
            if (q.rows()[rr].drum == d) rows[(int) q.rows()[rr].art] = (int) rr;
        auto* tu = q.parameter(k + "_tune");
        const bool range = tu != nullptr && std::abs(tu->convertFrom0to1(0.0f) + 4.0f) < 1e-4f && std::abs(tu->convertFrom0to1(1.0f) - 4.0f) < 1e-4f;
        bool notes = true;
        for (const int rr : rows) notes = notes && rr >= 0 && q.getRowNote(rr) != tympanis::kNoteNone;
        check(d >= 15 && notes && range && q.parameter(k + "_snares") != nullptr && q.parameter(k + "_wire_tension") != nullptr
                  && q.parameter(k + "_heads") != nullptr && q.parameter(k + "_shell") != nullptr && q.parameter(k + "_hoops") == nullptr,
              "the copper snare added: head, rim shot and cross stick rows with notes; Tune -4 .. +4 st; snares, wire tension, heads and shell settings, no hoops");
        {
            // in the Snare's place: the Snare's Wood Hoops on first, the copper snare takes none of it (no setting, the
            // cross stick as the copper's own)
            Host w(44100, 256);
            auto& p2 = *w.p;
            p2.parameter("snare1_hoops")->setValueNotifyingHost(1.0f);
            const bool replaced = p2.replaceDrum(rowDrum("snare1"), "snarecu");
            auto sideOf = [](Host& hh) {
                int rr = -1;
                for (size_t i = 0; i < hh.p->rows().size(); ++i)
                    if (hh.p->rows()[i].drum == rowDrum("snare1") && hh.p->rows()[i].art == tympanis::Art::Side) rr = (int) i;
                return rr < 0 ? std::vector<float>() : hh.play({ { 10, hh.p->getRowNote(rr), 110 } }, 22050, 256);
            };
            Host c(44100, 256);
            c.p->replaceDrum(rowDrum("snare1"), "snarecu");
            const auto yw = sideOf(w), yc = sideOf(c);
            check(replaced && p2.parameter("snare1_hoops") == nullptr && ! yw.empty() && yw == yc,
                  "the copper snare in the Snare's place: no Wood Hoops setting, and the Snare's wood hoops don't reach its cross stick");
        }
        if (notes && tu != nullptr)
        {
            q.parameter(k + "_snares")->setValueNotifyingHost(0.0f);   // wires off: the pitch clean
            const int note = q.getRowNote(rows[0]);
            auto pitchAt = [&](float st) {
                tu->setValueNotifyingHost(tu->convertTo0to1(st));
                const double expect = 211.0 * std::pow(2.0, st / 12.0);
                return clusterHz(r.play({ { 10, note, 110 } }, 44100, 256), 44100, 0.89 * expect, 1.12 * expect);
            };
            const double mid = pitchAt(0.0f), dn = pitchAt(-4.0f), up = pitchAt(4.0f);
            std::printf("        copper snare, wires off: Tune 0 %.1f Hz; -4 st %.1f Hz, +4 st %.1f Hz\n", mid, dn, up);
            const auto st = [](double a, double b) { return 12 * std::log2(a / b); };
            check(std::abs(st(mid, 211.0)) < 0.5 && std::abs(st(dn, mid) + 4) < 0.5 && std::abs(st(up, mid) - 4) < 0.5,
                  "the copper snare's Tune: Tune 0 at its medium tuning (211 Hz), -4 and +4 st around it");
            tu->setValueNotifyingHost(tu->convertTo0to1(0.0f));
            const auto off = r.play({ { 10, note, 110 } }, 44100, 256);
            q.parameter(k + "_snares")->setValueNotifyingHost(1.0f);
            const auto on = r.play({ { 10, note, 110 } }, 44100, 256);
            const auto rim = r.play({ { 10, q.getRowNote(rows[1]), 110 } }, 44100, 256);
            const auto side = r.play({ { 10, q.getRowNote(rows[2]), 110 } }, 44100, 256);
            check(finite(on) && finite(rim) && finite(side) && on != off && on != rim && rim != side && peak(side) > 0.01,
                  "the copper snare: wires on and off differ; head, rim shot and cross stick play");
        }
    }
    // the copper snare's Wire Tension range (Kris, 2026-12-13; Drum::setWireRange): 0 tighter than as fitted, the fit at
    // 0.237, 1 nearly wires off. The range's curve as scipy's PchipInterpolator; the wires' tail (2-12 kHz, 150-300 ms
    // of a hard head hit, hit variation off) longest at the fit, shorter tighter, falling to near the wires-off
    // model's at 1, with no step between neighbouring settings
    {
        bool cubic = true;
        const struct { double v[3], s, y; } ref[] = {
            { { 0, 1, 3 }, 0.1, 0.125333333333 }, { { 0, 1, 3 }, 0.8, 2.064 }, { { 1, 2, 1 }, 0.25, 1.75 }, { { 1, 2, 1 }, 0.8, 1.64 },
            { { 0.5, 0, -2 }, 0.4, 0.1544 }, { { 0.5, 0, -2 }, 0.6, -0.2224 }, { { 0, 0, 0.7 }, 0.25, 0.0 }, { { 0, 0, 0.7 }, 0.8, 0.3024 },
            { { 2, -1, 4 }, 0.1, 0.792 }, { { 2, -1, 4 }, 0.8, 0.944 }, { { 2, -1, 4 }, 0.5, -1.0 } };
        for (const auto& c : ref) cubic = cubic && std::abs(tympanis::Drum::pchip3(c.v[0], c.v[1], c.v[2], c.s) - c.y) < 1e-9;
        check(cubic, "the wire range's curve (Drum::pchip3) as scipy's PchipInterpolator");
        // the 2-12 kHz energy from 150 to 300 ms, dB (Goertzel over the window's bins)
        auto wireTail = [](const std::vector<float>& y) {
            const size_t s0 = (size_t) (0.15 * 44100), n = (size_t) (0.15 * 44100);
            double e = 0;
            for (double fq = 2000; fq < 12000; fq += 44100.0 / (double) n)
            {
                const double w = 2 * juce::MathConstants<double>::pi * fq / 44100, c = 2 * std::cos(w);
                double q1 = 0, q2 = 0;
                for (size_t i = 0; i < n && s0 + i < y.size(); ++i) { const double q0 = y[s0 + i] + c * q1 - q2; q2 = q1; q1 = q0; }
                e += q1 * q1 + q2 * q2 - c * q1 * q2;
            }
            return 10 * std::log10(e + 1e-30);
        };
        auto tailAt = [&](float t, bool wires) {
            Host w(44100, 256);
            const int dc = w.p->addDrum("snarecu");
            const juce::String kc(w.p->drumInfo(dc).key);
            int hr = -1;
            for (size_t rr = 0; rr < w.p->rows().size(); ++rr)
                if (w.p->rows()[rr].drum == dc && w.p->rows()[rr].art == tympanis::Art::Head) hr = (int) rr;
            w.set("snare_buzz", 0.0f);
            w.set((kc + "_hit_variation").toRawUTF8(), 0.0f);
            w.set((kc + "_wire_tension").toRawUTF8(), t);
            w.set((kc + "_snares").toRawUTF8(), wires ? 1.0f : 0.0f);
            return wireTail(w.play({ { 10, w.p->getRowNote(hr), 127 } }, (int64_t) (0.35 * 44100), 256));
        };
        // the Snare's way (Kris, 2026-12-23): tight (0) .. the fit (0.15, the default): longer; the fit .. loose (1): longer
        // still (the wires come up against the head and ring longer); smooth
        const double offT = tailAt(0.0f, false);
        juce::String line;
        std::vector<double> tl;
        for (int i = 0; i <= 20; ++i)
        {
            const float t = i == 3 ? 0.15f : (float) i / 20.0f;   // (0.15 is the default)
            tl.push_back(tailAt(t, true) - offT);
            if (i % 4 == 0 || i == 3) line << juce::String(t, 3) << " " << juce::String(tl.back(), 1) << "  ";
        }
        bool shape = true, smooth = true;
        for (int i = 1; i <= 3; ++i) shape = shape && tl[(size_t) i] > tl[(size_t) i - 1] - 0.3;     // tight .. the fit: longer
        // the tight side is a short travel (0 .. 0.15 holds the old range's tight half): its 0.05 steps up to 4 dB
        double worstT = 0, worstL = 0;
        for (size_t i = 1; i < tl.size(); ++i) (i <= 3 ? worstT : worstL) = std::max(i <= 3 ? worstT : worstL, std::abs(tl[i] - tl[i - 1]));
        smooth = worstT < 4 && worstL < 2.5;
        std::printf("        copper snare's wire tail (2-12 kHz, 150-300 ms) over its wires-off model, dB, by Wire Tension: %s (largest step tight %.1f, loose %.1f)\n",
                    line.trim().toRawUTF8(), worstT, worstL);
        check(shape && smooth && tl[3] - tl[0] > 2 && tl[20] - tl[3] > 3 && tl[12] > tl[3] - 0.5,
              "the copper snare's Wire Tension (the Snare's way): its wire tail longer from 0 (tight) to the default (0.15, as fitted) and "
              "longer still loose (1: 3 dB or more over the default's), no step over 2.5 dB between neighbouring 0.05 settings past the "
              "default, 4 dB on the short tight side");
        {
            // and its default 0.15 (the model as fitted); loose, the head's low ring toward the wires-off model's
            Host w(44100, 256);
            const int dc = w.p->addDrum("snarecu");
            const juce::String kc(w.p->drumInfo(dc).key);
            auto* wt = w.p->parameter(kc + "_wire_tension");
            const bool def = wt != nullptr && std::abs(wt->convertFrom0to1(wt->getDefaultValue()) - 0.15f) < 1e-6f;
            int hr = -1;
            for (size_t rr = 0; rr < w.p->rows().size(); ++rr)
                if (w.p->rows()[rr].drum == dc && w.p->rows()[rr].art == tympanis::Art::Head) hr = (int) rr;
            auto low = [&](float t) {
                Host h(44100, 256);
                const int d2 = h.p->addDrum("snarecu");
                const juce::String k2(h.p->drumInfo(d2).key);
                h.set("snare_buzz", 0.0f);
                h.set((k2 + "_hit_variation").toRawUTF8(), 0.0f);
                h.set((k2 + "_wire_tension").toRawUTF8(), t);
                const auto y = h.play({ { 10, h.p->getRowNote(hr), 127 } }, (int64_t) (1.25 * 44100), 256);
                double e = 0;
                const size_t s0 = (size_t) (0.6 * 44100), n = (size_t) (0.6 * 44100);
                for (double fq = 150; fq < 400; fq += 44100.0 / (double) n)
                {
                    const double om = 2 * juce::MathConstants<double>::pi * fq / 44100, c = 2 * std::cos(om);
                    double q1 = 0, q2 = 0;
                    for (size_t i = 0; i < n && s0 + i < y.size(); ++i) { const double q0 = y[s0 + i] + c * q1 - q2; q2 = q1; q1 = q0; }
                    e += q1 * q1 + q2 * q2 - c * q1 * q2;
                }
                return 10 * std::log10(e + 1e-30);
            };
            const double up = low(1.0f) - low(0.15f);
            check(def && up > 3, "the copper snare's Wire Tension: default 0.15; fully loose its head's low ring (150-400 Hz, 0.6-1.2 s) "
                                 + juce::String(up, 1) + " dB up toward its wires-off model's (3 or more)");
        }
    }
    // the copper snare's rim shots (Kris, 2026-12-13, cap C): its stray 865 / 994 Hz rings capped, so the hardest
    // rim shot's tail 1.5-2.4 s after the hit at least 60 dB under its first 50 ms, wires on and off (before: about 47)
    {
        juce::String tails;
        bool ok = true;
        for (const bool wires : { true, false })
        {
            Host w(44100, 256);
            const int dc = w.p->addDrum("snarecu");
            const juce::String kc(w.p->drumInfo(dc).key);
            int rr = -1;
            for (size_t r2 = 0; r2 < w.p->rows().size(); ++r2)
                if (w.p->rows()[r2].drum == dc && w.p->rows()[r2].art == tympanis::Art::Rim) rr = (int) r2;
            w.set("snare_buzz", 0.0f);
            w.set((kc + "_hit_variation").toRawUTF8(), 0.0f);
            w.set((kc + "_snares").toRawUTF8(), wires ? 1.0f : 0.0f);
            const auto y = w.play({ { 0, w.p->getRowNote(rr), 127 } }, (int64_t) (2.5 * 44100), 256);
            auto ms = [&](double t0, double t1) {
                double e = 0; size_t n = 0;
                for (size_t i = (size_t) (t0 * 44100); i < (size_t) (t1 * 44100) && i < y.size(); ++i, ++n) e += (double) y[i] * y[i];
                return 10 * std::log10(e / (double) std::max<size_t>(n, 1) + 1e-30);
            };
            const double t = ms(1.5, 2.4) - ms(0.0, 0.05);
            ok = ok && t < -60;
            tails << (wires ? "wires on " : "wires off ") << juce::String(t, 1) << " dB  ";
        }
        check(ok, "the copper snare's rim shot: its tail 1.5-2.4 s at least 60 dB under its first 50 ms (" + tails.trim() + ")");
    }
    // CALFTONE on the copper with its wires on (Kris, 2026-12-13, split 3; Drum::setCalfWireSplit): the hardest head
    // hit's attack (0-60 ms) darker at 4-8 kHz than Standard by at least 6 dB (as now 3-5), the body below 1 kHz within 4 dB
    {
        auto bandE = [](const std::vector<float>& y, double t0, double t1, double flo, double fhi) {
            const size_t s0 = (size_t) (t0 * 44100), n = (size_t) ((t1 - t0) * 44100);
            double e = 0;
            for (double fq = flo; fq < fhi; fq += 44100.0 / (double) n)
            {
                const double w = 2 * juce::MathConstants<double>::pi * fq / 44100, c = 2 * std::cos(w);
                double q1 = 0, q2 = 0;
                for (size_t i = 0; i < n && s0 + i < y.size(); ++i) { const double q0 = y[s0 + i] + c * q1 - q2; q2 = q1; q1 = q0; }
                e += q1 * q1 + q2 * q2 - c * q1 * q2;
            }
            return 10 * std::log10(e + 1e-30);
        };
        auto hit = [&](bool calf) {
            Host w(44100, 256);
            const int dc = w.p->addDrum("snarecu");
            const juce::String kc(w.p->drumInfo(dc).key);
            int hr = -1;
            for (size_t r2 = 0; r2 < w.p->rows().size(); ++r2)
                if (w.p->rows()[r2].drum == dc && w.p->rows()[r2].art == tympanis::Art::Head) hr = (int) r2;
            w.set("snare_buzz", 0.0f);
            w.set((kc + "_hit_variation").toRawUTF8(), 0.0f);
            w.set((kc + "_heads").toRawUTF8(), calf ? 1.0f : 0.0f);
            return w.play({ { 0, w.p->getRowNote(hr), 127 } }, (int64_t) (0.3 * 44100), 256);
        };
        const auto st = hit(false), cf = hit(true);
        const double d4 = bandE(cf, 0, 0.06, 2830, 5660) - bandE(st, 0, 0.06, 2830, 5660);
        const double d8 = bandE(cf, 0, 0.06, 5660, 11310) - bandE(st, 0, 0.06, 5660, 11310);
        const double dl = bandE(cf, 0, 0.06, 150, 1000) - bandE(st, 0, 0.06, 150, 1000);
        std::printf("        copper snare, wires on, CALFTONE minus Standard (attack): 4 kHz %.1f dB, 8 kHz %.1f dB, 150-1000 Hz %.1f dB\n", d4, d8, dl);
        // since version C (Kris, 2026-12-24) Calftone keeps the attack's top end on every drum; the copper's wires on (split 3)
        // follow it: the attack at 4-8 kHz within 8 dB of Standard's, the body within 4 dB
        check(d4 > -8 && d4 < 1 && d8 > -8 && d8 < 1 && dl > -4 && dl < 0.5, "the copper snare's CALFTONE with its wires on: the attack's top end kept (4-8 kHz within 8 dB), the body within 4 dB");
    }
    // CALFTONE on the snares (Kris, 2026-12-24: C's loss "too dead just thuds damped, needs to ring more in the right
    // overtones"; Drum::kCalfSnare, kCalfCopper): velocity 110, Hit Variation 0, the ring 100-490 ms against Standard's
    // (Hann window): the body (150-1500 Hz) within 3.5 dB, the overtones (2-12 kHz) 4 dB or more down, wires on and off;
    // the copper, whose own ring is short, keeps more of its overtones than the Snare (wires off, 4 dB or more)
    {
        const auto bandW = [](const std::vector<float>& y, double t0, double t1, double flo, double fhi) {
            const size_t a0 = (size_t) (t0 * 44100), n = (size_t) ((t1 - t0) * 44100);
            const double bin = 44100.0 / (double) n;
            double e = 0;
            for (double fq = std::ceil(flo / bin) * bin; fq < fhi; fq += bin)
            {
                const double w = 2 * juce::MathConstants<double>::pi * fq / 44100, c = 2 * std::cos(w);
                double q1 = 0, q2 = 0;
                for (size_t i = 0; i < n && a0 + i < y.size(); ++i)
                {
                    const double h = 0.5 - 0.5 * std::cos(2 * juce::MathConstants<double>::pi * (double) i / (double) n);
                    const double q0 = h * y[a0 + i] + c * q1 - q2; q2 = q1; q1 = q0;
                }
                e += q1 * q1 + q2 * q2 - c * q1 * q2;
            }
            return 10 * std::log10(e + 1e-30);
        };
        const auto hit = [](bool copper, bool wires, bool calf) {
            Host w(44100, 256);
            juce::String k = "snare1";
            int row = rowIndex("snare1");
            if (copper)
            {
                const int dc = w.p->addDrum("snarecu");
                k = juce::String(w.p->drumInfo(dc).key);
                for (size_t r2 = 0; r2 < w.p->rows().size(); ++r2)
                    if (w.p->rows()[r2].drum == dc && w.p->rows()[r2].art == tympanis::Art::Head) row = (int) r2;
            }
            w.set("snare_buzz", 0.0f);
            w.set((k + "_hit_variation").toRawUTF8(), 0.0f);
            w.set((k + "_snares").toRawUTF8(), wires ? 1.0f : 0.0f);
            w.set((k + "_heads").toRawUTF8(), calf ? 1.0f : 0.0f);
            return w.play({ { 0, copper ? w.p->getRowNote(row) : kRows[(size_t) row].defaultNote, 110 } }, (int64_t) (0.5 * 44100), 256);
        };
        juce::String vals;
        bool ok = true;
        double topOff[2] = { 0, 0 };
        for (const bool copper : { false, true })
            for (const bool wires : { true, false })
            {
                const auto st = hit(copper, wires, false), cf = hit(copper, wires, true);
                const double body = bandW(cf, 0.1, 0.49, 150, 1500) - bandW(st, 0.1, 0.49, 150, 1500);
                const double top = bandW(cf, 0.1, 0.49, 2000, 12000) - bandW(st, 0.1, 0.49, 2000, 12000);
                ok = ok && body > -3.5 && body < 0.5 && top < -4.0;
                if (! wires) topOff[copper ? 1 : 0] = top;
                vals << (copper ? "copper" : "Snare") << (wires ? " wires on " : " wires off ") << juce::String(body, 1) << " / " << juce::String(top, 1) << "  ";
            }
        ok = ok && topOff[1] > topOff[0] + 4.0;
        check(ok, "CALFTONE on the snares: the body rings (150-1500 Hz within 3.5 dB), the overtones down (2-12 kHz 4 dB or more), "
                  "the copper's less than the Snare's (ring 100-490 ms against Standard, body / overtones: " + vals.trim() + " dB)");
    }
    // the copper's rim shot with its wires on (Kris, 2026-12-15, render F; Drum::setRimContact): the stick on the steel
    // hoop, its first 6 ms' top (8-16 kHz) against its crack (125-1000 Hz), mean energy per bin, at least 3 dB under the
    // wires-off rim shot's (as before: about 6 dB hardest, 4.5 dB soft; before the change the two were within 1 dB)
    {
        auto tiltDb = [](const std::vector<float>& y) {
            const int n = (int) (0.006 * 44100);
            auto meanE = [&](double flo, double fhi) {
                double e = 0; int c = 0;
                for (int k = 1; k < n / 2; ++k)
                {
                    const double fq = k * 44100.0 / n;
                    if (fq < flo || fq >= fhi) continue;
                    double re = 0, im = 0;
                    for (int i = 0; i < n && i < (int) y.size(); ++i)
                    {
                        const double a = 2 * juce::MathConstants<double>::pi * k * i / n;
                        re += y[(size_t) i] * std::cos(a); im -= y[(size_t) i] * std::sin(a);
                    }
                    e += re * re + im * im; ++c;
                }
                return e / std::max(c, 1);
            };
            return 10 * std::log10(meanE(8000, 16000) / (meanE(125, 1000) + 1e-30) + 1e-30);
        };
        auto rim = [&](bool wiresOn, int vel) {
            Host w(44100, 256);
            const int dc = w.p->addDrum("snarecu");
            const juce::String kc(w.p->drumInfo(dc).key);
            int rr = -1;
            for (size_t r2 = 0; r2 < w.p->rows().size(); ++r2)
                if (w.p->rows()[r2].drum == dc && w.p->rows()[r2].art == tympanis::Art::Rim) rr = (int) r2;
            w.set("snare_buzz", 0.0f);
            w.set((kc + "_hit_variation").toRawUTF8(), 0.0f);
            w.set((kc + "_snares").toRawUTF8(), wiresOn ? 1.0f : 0.0f);
            return tiltDb(w.play({ { 0, w.p->getRowNote(rr), vel } }, (int64_t) (0.1 * 44100), 256));
        };
        const double h = rim(false, 127) - rim(true, 127), s = rim(false, 40) - rim(true, 40);
        std::printf("        copper snare's rim shot, attack top vs crack, wires off minus on: velocity 127 %.1f dB, 40 %.1f dB\n", h, s);
        check(h > 3 && s > 3, "the copper snare's rim shot with its wires on: the stick on the hoop, its attack's top at least 3 dB darker against its crack than wires off");
    }

    // poses and the kit file
    {
        Host a(44100, 256), b(44100, 256);
        const int t8 = a.p->addDrum("tom8");
        tympanis::Pose pose;
        pose.placed = true; pose.x = -20; pose.y = 18; pose.z = 33; pose.forward = 25; pose.sideways = 8; pose.turn = -10;
        a.p->setDrumPose(t8, pose);
        tympanis::Pose cp = pose;
        cp.x = 40; cp.z = 50;
        a.p->setKitCymbalPose(10, cp);
        a.p->setKitCymbalOn(10, true);
        tympanis::Pose pp;
        pp.placed = true; pp.x = -30; pp.y = 4; pp.turn = 15;
        a.p->setHatPedalPose(8, pp);
        tympanis::HatCable cb;   // the remote hats' cable's three floor points, placed by hand
        cb.placed = true;
        cb.xy = { -30.5, -22.0, -36.0, -15.5, -31.25, -8.0 };
        a.p->setHatCable(8, cb);
        if (auto* tu = a.p->parameter(juce::String(a.p->drumInfo(t8).key) + "_tune")) tu->setValueNotifyingHost(tu->convertTo0to1(-1.25f));
        a.p->removeDrum(9);
        juce::MemoryBlock mb;
        a.p->getStateInformation(mb);
        Host s2(44100, 256);
        s2.p->setStateInformation(mb.getData(), (int) mb.getSize());
        check(s2.p->drumPose(t8) == pose && s2.p->kitCymbalPose(10) == cp && ! s2.p->drumPose(4).placed && s2.p->hatPedalPose(8) == pp
                  && ! s2.p->hatPedalPose(0).placed,
              "poses: a drum's, a kit cymbal's and the hi-hat pedal's saved with the session, the others not placed");
        check(s2.p->hatCable(8) == cb && ! s2.p->hatCable(0).placed, "the remote hats' cable: its handles saved with the session, the others not placed");
        check(tympanis::kNumKitCymbals == 12, "12 kit cymbals");
        const auto json = a.p->kitFileJson();
        if (auto* mv = b.p->parameter("main_volume")) mv->setValueNotifyingHost(0.8f);
        const float mvBefore = b.p->parameter("main_volume")->getValue();
        const bool loaded = b.p->loadKitJson(json);
        auto* tu = b.p->parameter("drum16_tune");
        auto* mv = b.p->parameter("main_volume");
        check(loaded && b.p->drumCount() == 15 && ! b.p->drumActive(9) && b.p->drumActive(t8) && b.p->drumPose(t8) == pose
                  && b.p->kitCymbalPose(10) == cp && b.p->isKitCymbalOn(10) && b.p->hatCable(8) == cb
                  && tu != nullptr && std::abs(tu->convertFrom0to1(tu->getValue()) + 1.25f) < 1e-3f
                  && mv != nullptr && mv->getValue() == mvBefore,
              "the kit file: drums, settings, poses, the hats' cable and kit cymbals load; the Main Volume stays");
        std::vector<std::tuple<int64_t, int, int>> ev { { 0, 65, 100 }, { 3000, 38, 90 }, { 6000, 49, 110 } };
        Host c(44100, 256);   // the Main Volume left alone (its gain glides from where it was)
        c.p->loadKitJson(json);
        for (auto* hh : { &a, &c }) { hh->set("snare1_hit_variation", 0.0f); hh->set("drum16_hit_variation", 0.0f); }
        {
            const auto ya = a.play(ev, 22050, 256), yc = c.play(ev, 22050, 256);
            check(ya == yc, "the kit file: the loaded kit plays as the saved one");
            if (ya != yc) reportDifference(*a.p, *c.p, ya, yc);
        }
        check(! b.p->loadKitJson("{\"format\": \"something else\"}") && b.p->drumCount() == 15, "the kit file: not a Modalis kit, nothing changed");
        check(c.p->kitFileJson() == a.p->kitFileJson(), "the kit file: saved again, the same");
    }
}

void engineInstanceChecks()
{
    std::cout << "Engine instances\n";
    Host h(44100, 256);
    const auto* data = h.p->kitDataForTesting();
    if (data == nullptr) { check(false, "the kit's data"); return; }
    const int n = (int) data->drums.size(), len = 44100;
    const auto play = [&](tympanis::Kit& k, const std::vector<std::pair<int, double>>& hits) {
        k.prepare(44100);
        std::vector<double> out((size_t) len, 0.0);
        for (const auto& [d, v] : hits) k.strike(d, v, tympanis::Art::Head);
        k.render(out.data(), len);
        return out;
    };
    tympanis::Kit a, b;
    a.init(data);
    std::vector<tympanis::Kit::Instance> all((size_t) n);
    for (int i = 0; i < n; ++i) all[(size_t) i].model = i;
    b.init(data, all);
    std::vector<std::pair<int, double>> hits;
    for (int i = 0; i < n; ++i) hits.push_back({ i, 0.4 + 0.5 * i / n });
    check(play(a, hits) == play(b, hits), "a kit of instances 0 .. N-1 renders as the kit did, bit for bit (every drum struck)");
    const int tom1 = 6;   // kEngineDrums: Tom 1's model
    tympanis::Kit one, two;
    one.init(data, { { tom1, 0 } });
    two.init(data, { { tom1, 0 }, { tom1, 1 } });
    const auto x1 = play(one, { { 0, 0.8 } });
    const auto x2 = play(two, { { 0, 0.8 } });
    const auto y2 = play(two, { { 0, 0.8 }, { 1, 0.8 } });
    double diff = 0, peak1 = 0, peak2 = 0;
    for (int i = 0; i < len; ++i) { diff = std::max(diff, std::abs(y2[(size_t) i] - 2 * x1[(size_t) i])); peak1 = std::max(peak1, std::abs(x1[(size_t) i])); peak2 = std::max(peak2, std::abs(y2[(size_t) i])); }
    check(x1 == x2 && peak2 > 1.5 * peak1 && diff > 1e-6,
          "a model listed twice: two drums of their own (one struck plays as the model alone; both struck, louder, and with their own variation, not twice one)");
}

void cymbalChecks()
{
    std::cout << "Kit cymbals\n";
    const double sr = 44100;
    const int blk = 256;
    {
        Host h(sr, blk);
        bool ok = true;
        juce::String bad;
        for (int k = 0; k < kNumKitCymbals; ++k)
        {
            const auto& info = kKitCymbals[(size_t) k];
            const int preset = cymbalPresetIndex(info.preset), q = std::max(0, preset);
            bool good = h.p->isKitCymbalOn(k) == info.on && h.p->getKitCymbalPreset(k) == preset && h.p->getKitCymbalChannel(k) == info.channel
                        && h.p->getKitCymbalPedalCc(k) == kDefaultPedalCc && h.p->getKitCymbalChokeCc(k) == kDefaultChokeCc
                        && ! h.p->getKitCymbalChain(k) && h.p->getKitCymbalLearnRow(k) == -1;
            for (int r = 0; r < kCymbalRows; ++r)
                good = good && h.p->getKitCymbalNote(k, r) == kitCymbalDefaultNote(k, q, r)
                       && h.p->getKitCymbalStick(k, r) == cymbalis::kPresets[(size_t) q].slots[(size_t) r].defaultStick;
            for (size_t v = 0; v < kCymbalValues.size(); ++v) good = good && h.p->getKitCymbalValue(k, (CymbalValue) v) == kCymbalValues[v].def;
            if (! good) bad << " " << info.key;
            ok = ok && good;
        }
        check(ok, "default kit cymbals: the nine presets in Cymbalis's order on kit cymbals 1-9, on channel 10 (General MIDI), kit cymbal 10 empty and off "
                  "(channel 16, Cymbalis's notes); their default notes (kitCymbalDefaultNote), Cymbalis's sticks, pedal CC 4 and CHOKE CC 1 (Cymbalis #135), chains off, "
                  "Velocity Sensitivity 100 %, 0 dB, centre, blends 0" + bad);
        // General MIDI: the main hits on its cymbal notes; every other row in a block of five per kit
        // cymbal from 78; no note shared on channel 10 (with a drum or another row), 44 none
        const auto noteOf = [&](int k, const char* preset, int r) { return kitCymbalDefaultNote(k, cymbalPresetIndex(preset), r); };
        const bool gm = noteOf(0, "nova_ride", kBow) == 51 && noteOf(0, "nova_ride", kBell) == 53 && noteOf(1, "stine_flat_ride", kBow) == 59
                        && noteOf(3, "swish", kEdge) == 52 && noteOf(6, "azcrash", kEdge) == 49 && noteOf(7, "crash18", kEdge) == 57
                        && noteOf(8, "medium_thin_hihats_14", kBow) == 42 && noteOf(8, "medium_thin_hihats_14", kEdge) == 46 && noteOf(1, "stine_flat_ride", 5) == 123
                        && noteOf(0, "nova_ride", kEdge) == 80 && noteOf(5, "paperthin", kBell) == 103 && noteOf(8, "medium_thin_hihats_14", kBell) == 118
                        && noteOf(8, "medium_thin_hihats_14", 4) == 122 && noteOf(8, "nova_ride", kBow) == -1 && noteOf(0, "medium_thin_hihats_14", kBow) == -1;
        // a kit cymbal plays one note set at a time (its preset's): its hi-hat sets (14" MEDIUM-THIN HI HATS and 14" MEDIUM
        // TURK HI HATS since the pin at 01a805a) may share notes with each other, not with a drum, another kit
        // cymbal or another row of the same set
        std::map<int, juce::String> owner;
        bool unique = true;
        juce::String clash;
        for (const auto& r : kRows) owner[r.defaultNote] = r.id;
        for (int k = 0; k < kNumKitCymbals; ++k)
        {
            std::set<int> mine;
            for (int q = 0; q < cymbalis::kNumPresets; ++q)
                if ((q == 0 || cymbalis::kPresets[(size_t) q].ownNotes) && h.p->getKitCymbalChannel(k) == 10)
                {
                    std::set<int> set;
                    for (int r = 0; r < kCymbalRows; ++r)
                        if (const int n = h.p->getKitCymbalPresetNote(k, q, r); n >= 0)
                        {
                            if ((owner.count(n) && ! mine.count(n)) || set.count(n))
                            {
                                unique = false;
                                clash << " " << n << " (" << owner[n] << ", kit cymbal " << k + 1 << ")";
                            }
                            set.insert(n);
                        }
                    for (const int n : set)
                    {
                        owner[n] = "kit cymbal " + juce::String(k + 1);
                        mine.insert(n);
                    }
                }
        }
        check(gm && unique && ! owner.count(44) && h.p->getMidiChannel() == 10,
              "General MIDI by default: ride 51, ride bell 53, ride 2 59, china 52, crashes 49 and 57, hats 42 and 46, the rest in blocks of five from 78; "
              "no note on channel 10 shared by two rows or with a drum; 44 none" + clash);
        // Only what is seen plays (Kris, 2026-12-14): the default kit's kit cymbals on are exactly those the KIT page
        // draws (its default places, CymbalWire.cpp); the 20" PAPER-THIN, 22" SWISH and 22" RAVEN off, their presets
        // and notes kept; General MIDI's china (52) plays nothing until a SWISH is added
        namespace wire = tympanis::ui::wire;
        wire::setKitCymbalPlaces({});
        bool seen = true;
        juce::String unseen;
        for (int k = 0; k < kNumKitCymbals; ++k)
        {
            const bool plays = h.p->isKitCymbalOn(k) && h.p->getKitCymbalPreset(k) >= 0, drawn = wire::positionOfKitCymbal(k) >= 0;
            if (plays != drawn || kitCymbalHasDefaultPlace(k) != drawn) { seen = false; unseen << " kit cymbal " << k + 1; }
        }
        const bool keptOff = ! h.p->isKitCymbalOn(2) && ! h.p->isKitCymbalOn(kSwish) && ! h.p->isKitCymbalOn(4)
                             && h.p->getKitCymbalPreset(2) == cymbalPresetIndex("hammered_thin_ride") && h.p->getKitCymbalPreset(kSwish) == cymbalPresetIndex("swish")
                             && h.p->getKitCymbalPreset(4) == cymbalPresetIndex("raven") && h.p->getKitCymbalNote(kSwish, kEdge) == 52;
        check(seen && keptOff, "the default kit plays only the kit cymbals the KIT page draws: kit cymbals 3, 4 and 5 off, their presets and notes "
                               "kept (the SWISH's EDGE on 52)" + unseen);
        {
            Host g(sr, blk);
            clearCymbalHits(g);
            g.playMidi({ { 10, noteOn(10, 52, 100) } }, 2048, blk);
            bool none = true;
            for (int k = 0; k < kNumKitCymbals; ++k) none = none && cymbalHits(g, k).empty();
            check(none, "the default kit: General MIDI's china (52) plays nothing (the SWISH not in the kit)");
        }
        const auto lib = h.p->cymbalLibraryForTesting();
        juce::String errors;
        for (int k = 0; k < cymbalis::kNumPresets; ++k)
            if (! lib->preset(k).error.empty()) errors << " " << cymbalis::kPresets[(size_t) k].id << ": " << lib->preset(k).error;
        for (int k = 0; k < kNumKitCymbals; ++k)
            if (h.p->getKitCymbalPresetError(k).isNotEmpty()) errors << " kit cymbal " << k << ": " << h.p->getKitCymbalPresetError(k);
        check(errors.isEmpty(), "every preset loads from the packs (the plugin's bundle; here the build's folder); no kit cymbal reports a preset error" + errors);
        check(h.p->getParameters().size() == 2, "the kit cymbals add no host parameters (2)");
    }
    {
        // Packs in the bundle (docs/BUILDS.md): a processor that finds no packs (an empty folder, as a damaged bundle
        // would give) loads without its kit, every preset with its error, and plays nothing without failing; a kit pack
        // missing names it
        const auto empty = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("ModalisHostTestNoPacks");
        empty.deleteRecursively();
        empty.createDirectory();
        TympanisProcessor::setPackFoldersForTools(empty.getFullPathName().toStdString(), empty.getFullPathName().toStdString());
        bool silent = false, errors = true;
        juce::String why;
        {
            Host n(sr, blk);
            for (int k = 0; k < cymbalis::kNumPresets; ++k) errors = errors && ! n.p->cymbalLibraryForTesting()->preset(k).error.empty();
            const auto y = n.playMidi({ { 10, noteOn(10, 38, 120) }, { 20, noteOn(10, 51, 120) } }, 8192, blk);
            silent = allZero(y);
            why = n.p->getLoadError();
            check(! n.p->isKitLoaded() && why.contains("kit.bake.pack") && why.contains("missing") && errors && silent,
                  "no packs found: the kit not loaded (\"" + why + "\"), every preset with its error, a Snare and a ride hit silent, no failure");
        }
        empty.deleteRecursively();
        TympanisProcessor::setPackFoldersForTools(MODALIS_TOOL_KIT_DIR, MODALIS_TOOL_PRESETS_DIR);
    }
    {
        // The kit's shapes (format 2, plugin/PackedBake.h): the kit without its shapes.pack, or with another kit's shapes,
        // does not load, and says why; with them it loads and plays
        const auto kitDir = juce::File(MODALIS_TOOL_KIT_DIR);
        const auto copy = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("ModalisHostTestShapes");
        const auto loads = [&](const char* what, std::function<void()> change) {
            copy.deleteRecursively();
            copy.createDirectory();
            for (const auto& f : kitDir.findChildFiles(juce::File::findFiles, false, "*.pack")) f.copyFileTo(copy.getChildFile(f.getFileName()));
            change();
            TympanisProcessor::setPackFoldersForTools(copy.getFullPathName().toStdString(), MODALIS_TOOL_PRESETS_DIR);
            Host n(sr, blk);
            const bool ok = n.p->isKitLoaded();
            const juce::String why = n.p->getLoadError();
            const double p = peak(n.playMidi({ { 10, noteOn(10, 38, 120) } }, 8192, blk));
            TympanisProcessor::setPackFoldersForTools(MODALIS_TOOL_KIT_DIR, MODALIS_TOOL_PRESETS_DIR);
            std::cout << "        " << what << ": " << (ok ? juce::String("loads") : "\"" + why + "\"") << ", Snare peak " << p << "\n";
            return std::make_tuple(ok, why, p);
        };
        const auto [okAll, whyAll, pAll] = loads("the kit's packs as built", [] {});
        const auto [okNone, whyNone, pNone] = loads("without shapes.pack", [&] { copy.getChildFile("shapes.pack").deleteFile(); });
        const auto [okOther, whyOther, pOther] = loads("another kit's shapes", [&] {
            // the same columns, one number's last bit flipped: other shapes, another checksum
            juce::MemoryBlock b;
            copy.getChildFile("shapes.pack").loadFileAsData(b);
            auto s = tympanis::packed::unpackShapes(b.getData(), b.getSize(), "shapes.pack");
            uint64_t u;
            std::memcpy(&u, &s.values[0], sizeof u);
            u ^= 1;
            std::memcpy(&s.values[0], &u, sizeof u);
            const auto o = tympanis::packed::packShapes(s);
            copy.getChildFile("shapes.pack").replaceWithData(o.getData(), o.getSize());
        });
        copy.deleteRecursively();
        check(okAll && pAll > 1e-3 && ! okNone && whyNone.contains("shapes.pack") && whyNone.contains("missing") && pNone == 0.0
                  && ! okOther && whyOther.contains("other shapes") && pOther == 0.0,
              "the kit's shapes: the kit loads with its shapes.pack; without it, or with other shapes, it does not load, and says why");
    }
    {
        // The tuning files in the bundle (Cymbalis #142, read by its shared/cymbal_tuning): a tuning folder with
        // nova_ride.tuning.json (OUTPUT GAIN -40 dB) plays the ride at least 20 dB quieter in a new instance; a refused
        // file (another preset's under its name) leaves the bake (within 0.01 dB), named as refused; no folder: the bakes
        const auto folder = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("ModalisHostTestTuning");
        folder.deleteRecursively();
        folder.createDirectory();
        const auto file = folder.getChildFile("nova_ride.tuning.json");
        const auto tuningFile = [&](const char* preset) {
            file.replaceWithText(juce::String("{\"format\": \"cymbalis-tuning\", \"version\": 1, \"preset\": \"") + preset
                                 + "\", \"bake_format_version\": 1, \"producer\": \"modalis_hosttest\", \"cymbal\": "
                                   "{\"output_gain_db\": -40.0, \"fixed_phases\": true, \"spaced_stereo\": true}}\n");
        };
        const auto ridePeak = [&](std::vector<std::string>* applied, std::vector<std::string>* refused) {
            Host t(sr, blk);
            if (applied != nullptr) *applied = t.p->bundleTuningApplied();
            if (refused != nullptr) *refused = t.p->bundleTuningRefused();
            return peak(t.playMidi({ { 4410, noteOn(10, 51, 110) } }, 44100, blk));
        };
        const double built = ridePeak(nullptr, nullptr);
        tuningFile("nova_ride");
        TympanisProcessor::setPackFoldersForTools(MODALIS_TOOL_KIT_DIR, MODALIS_TOOL_PRESETS_DIR, folder.getFullPathName().toStdString());
        std::vector<std::string> applied, refused, applied2, refused2;
        const double tuned = ridePeak(&applied, &refused);
        tuningFile("stine_flat_ride"); // another preset's file under nova_ride's name: refused
        const double kept = ridePeak(&applied2, &refused2);
        TympanisProcessor::setPackFoldersForTools(MODALIS_TOOL_KIT_DIR, MODALIS_TOOL_PRESETS_DIR);
        folder.deleteRecursively();
        const double db = 20 * std::log10(std::max(tuned, 1e-12) / built), keptDb = 20 * std::log10(std::max(kept, 1e-12) / built);
        check(built > 1e-3 && db <= -20.0 && applied.size() == 1 && applied[0] == "nova_ride.tuning.json" && refused.empty()
                  && std::abs(keptDb) <= 0.01 && applied2.empty() && refused2.size() == 1,
              "a tuning file in the bundle's tuning folder (nova_ride.tuning.json, OUTPUT GAIN -40 dB) plays the ride " + juce::String(db, 1)
                  + " dB against its bake; a refused one (another preset's) leaves the bake (" + juce::String(keptDb, 2) + " dB" + (refused2.empty() ? juce::String() : ": " + juce::String(refused2[0])) + ")");
    }
    gCymbalisLayout = true; // the checks below: how kit cymbals play (useCymbalisLayout)
    {
        // Present but not struck: the drums' output bit for bit as with every kit cymbal off (a busy
        // drum sequence, every row, snare buzz up, levels moving).
        std::vector<std::tuple<int64_t, int, int>> ev;
        juce::Random rnd(20261208);
        for (int64_t t = 300; t < 44100 * 3; t += 300 + rnd.nextInt(5000))
            ev.emplace_back(t, kRows[(size_t) rnd.nextInt((int) kRows.size())].defaultNote, 20 + rnd.nextInt(108));
        std::vector<float> ref, refR;
        bool same = true, active = true;
        for (int pass = 0; pass < 2; ++pass)
        {
            Host h(sr, blk);
            h.set("snare_buzz", 0.8f);
            if (pass == 1)
                for (int k = 0; k < kNumKitCymbals; ++k) h.p->setKitCymbalOn(k, false);
            const auto y = h.play(ev, 44100 * 3, blk, 10, [&](int64_t s) {
                if (s % 16384 < blk) h.set("tom1_level", -6.0f + (float) (s / 16384 % 4) * 2.0f);
            });
            if (pass == 0)
            {
                ref = y;
                refR = h.lastRight;
                for (int k = 0; k < kNumKitCymbals; ++k) active = active && h.p->kitCymbalActiveForTesting(k) == kKitCymbals[(size_t) k].on;
            }
            else
                same = y == ref && h.lastRight == refR;
        }
        check(active, "the nine default kit cymbals run every block; the empty one is never called");
        check(same, "default kit cymbals present but not struck: the drums bit for bit as with every kit cymbal off");
    }
    {
        // Through the processor at 0 dB, centre and Main Volume 0 dB: exactly the instrument's output,
        // as a CymbalInstrument driven directly with the same strikes gives it. Then Volume, Pan and
        // Main Volume follow the formula (Cymbalis's output stage, CymbalOutput.h).
        const int ride = cymbalPresetIndex("nova_ride");
        const int64_t n = (int64_t) (sr * 1.5);
        MidiEvents ev;
        const int notes[] = { 62, 60, 64, 62, 62, 64, 60, 62 }; // Cymbalis's default notes: BELL 60, BOW 62, EDGE 64
        const int vels[] = { 100, 60, 127, 30, 90, 110, 1, 75 };
        for (int i = 0; i < 8; ++i) ev.push_back({ (int64_t) (sr * 0.05) + i * 7777 + i * i * 13, noteOn(1, notes[i], vels[i]) });
        Host h(sr, blk);
        const auto y = h.playMidi(ev, n, blk);
        const auto yR = h.lastRight;

        cymbalis::CymbalInstrument in(h.p->cymbalLibraryForTesting());
        in.setPreset(ride);
        in.prepare(sr);
        std::vector<float> dL((size_t) n), dR((size_t) n);
        size_t e = 0;
        for (int64_t s = 0; s < n; s += blk)
        {
            const int len = (int) std::min<int64_t>(blk, n - s);
            in.loaderTick();                           // as the processor's loader thread: denormals not flushed
            const juce::ScopedNoDenormals noDenormals; // the block as processBlock renders it: denormals flushed (Cymbalis's too)
            in.beginBlock(dL.data() + s, dR.data() + s, len, {});
            for (; e < ev.size() && ev[e].first < s + len; ++e)
            {
                const int note = ev[e].second.getNoteNumber();
                const int row = note == 60 ? kBell : note == 62 ? kBow : kEdge;
                in.strikeRow(row, cymbalis::kPresets[(size_t) ride].slots[(size_t) row].defaultStick, ev[e].second.getVelocity() / 127.0,
                             (int) (ev[e].first - s));
            }
            in.endBlock();
        }
        // Main Volume's default as the host reads it (0 dB, through the parameter's normalised range,
        // which on some platforms lands a hair off 0 dB): the cymbal goes out x its gain, as the drums do
        const float mainDb = h.p->parameterRaw("main_volume")->load();
        const float mainGain = (float) std::pow(10.0, mainDb / 20.0);
        bool same = peak(y) > 0.01;
        size_t first = SIZE_MAX;
        double worst = 0;
        for (size_t i = 0; i < (size_t) n; ++i)
        {
            const float l = dL[i] * mainGain, r = dR[i] * mainGain;
            if (y[i] != l || yR[i] != r)
            {
                same = false;
                if (first == SIZE_MAX) first = i;
                worst = std::max(worst, (double) std::max(std::fabs(y[i] - l), std::fabs(yR[i] - r)));
            }
        }
        check(same, "20\" MEDIUM NOVA RIDE (kit cymbal 1, channel 1) through processBlock at 0 dB, centre: bit for bit the instrument's own "
                    "output x Main Volume (" + juce::String(mainDb, 9) + " dB, gain " + juce::String(mainGain, 9) + "; peak " + juce::String(peak(y), 3)
                    + (same ? juce::String(")") : "; first difference at sample " + juce::String((juce::int64) first) + ", largest " + juce::String(worst, 12) + ")"));

        Host g(sr, blk);
        g.p->setKitCymbalValue(kNova, CymbalValue::volumeDb, -6.0f);
        g.p->setKitCymbalValue(kNova, CymbalValue::pan, 0.4f);
        g.set("main_volume", -3.0f);
        const auto z = g.playMidi(ev, n, blk);
        const auto zR = g.lastRight;
        float pg[4];
        cymbal_output::panGains(0.4f, pg);
        const double vol = juce::Decibels::decibelsToGain(-6.0f, -1000.0f), main = std::pow(10.0, -3.0 / 20.0);
        double err = 0;
        for (size_t i = (size_t) (sr * 0.05); i < (size_t) n; ++i)
        {
            err = std::max(err, std::fabs(z[i] - (dL[i] * pg[0] + dR[i] * pg[1]) * vol * main));
            err = std::max(err, std::fabs(zR[i] - (dL[i] * pg[2] + dR[i] * pg[3]) * vol * main));
        }
        check(err < 1e-5 * peak(dL) + 1e-7, "at -6 dB, pan 0.4 right, Main Volume -3 dB: (instrument x Volume x Pan) x Main Volume, Cymbalis's law "
                                            "(largest difference " + juce::String(err, 9) + ")");

        // WIDTH inside PAN (Cymbalis #145, with the pin move to 01a805a): before Pan, the middle (L + R) / 2 as it is and the
        // side (L - R) / 2 x the width; at 1 the same bits (above), at 0 both channels the same bits (after its 20 ms glide
        // from 1); a session keeps it, saved only when not 1, and a session without it opens at 1
        bool widthOk = true;
        juce::String wbad;
        for (const float w : { 0.0f, 0.5f, 1.6f, 2.0f })
        {
            Host q(sr, blk);
            q.p->setKitCymbalWidth(kNova, w);
            const auto a = q.playMidi(ev, n, blk);
            const auto aR = q.lastRight;
            double e = 0;
            bool equal = true;
            for (size_t i = (size_t) (sr * 0.05); i < (size_t) n; ++i)
            {
                const double mid = 0.5 * ((double) dL[i] + dR[i]) * mainGain, side = 0.5 * ((double) dL[i] - dR[i]) * mainGain * w;
                e = std::max(e, std::max(std::fabs(a[i] - (mid + side)), std::fabs(aR[i] - (mid - side))));
                equal = equal && (w != 0.0f || a[i] == aR[i]);
            }
            if (e > 1e-5 * peak(dL) + 1e-7 || ! equal) { widthOk = false; wbad << " " << w << ": " << juce::String(e, 9) << (equal ? "" : " (channels differ)"); }
        }
        Host s1(sr, blk);
        s1.p->setKitCymbalWidth(kNova, 1.6f);
        juce::MemoryBlock m1;
        s1.p->getStateInformation(m1);
        Host s2(sr, blk);
        s2.p->setStateInformation(m1.getData(), (int) m1.getSize());
        Host s3(sr, blk);
        juce::MemoryBlock m3;
        s3.p->getStateInformation(m3);
        const bool kept = juce::exactlyEqual(s2.p->getKitCymbalWidth(kNova), 1.6f) && juce::exactlyEqual(s2.p->getKitCymbalWidth(kStine), 1.0f)
                          && savedKitCymbalAttribute(m1, kNova, "width").toString() == "1.60" && savedKitCymbalAttribute(m3, kNova, "width").isVoid()
                          && savedKitCymbalAttribute(m1, kStine, "width").isVoid();
        s1.p->setKitCymbalWidth(kNova, 2.7f);
        const bool clamped = juce::exactlyEqual(s1.p->getKitCymbalWidth(kNova), 2.0f);
        check(widthOk && kept && clamped, "a kit cymbal's WIDTH (0 .. 2, inside PAN as Cymbalis's): the side x the width before Pan (0, 0.5, 1.6, 2), "
                                          "0 both channels the same, kept by the session only when not 1, an old session at 1" + wbad);
    }
    {
        // The hats' pedal values under the VELOCITY MAP's FOOT and SPLASH curves (Cymbalis #152, with the pin move to 01a805a):
        // each kit cymbal its own per hi-hat preset, its instrument's tuning; saved with its settings where not the start
        // value; a session without them opens at the start values
        Host h(44100, 256);
        const int hats = h.p->getKitCymbalPreset(kHatKit);
        const double start = h.p->kitCymbalPedalStart(hats, 4), startRearm = h.p->kitCymbalPedalStart(hats, 0);
        const bool atStart = h.p->getKitCymbalPedalValue(kHatKit, hats, 4) == start && h.p->getKitCymbalPedalValue(kHatKit, hats, 0) == startRearm
                             && cymbalis::kPresets[(size_t) hats].pedal;
        juce::MemoryBlock plain;
        h.p->getStateInformation(plain);
        h.p->setKitCymbalPedalValue(kHatKit, hats, 4, -12.0);
        h.p->setKitCymbalPedalValue(kHatKit, hats, 0, 40.0);
        const bool applied = h.p->getKitCymbalPedalValue(kHatKit, hats, 4) == -12.0 && h.p->getKitCymbalPedalValue(1, hats, 4) == start;
        juce::MemoryBlock mb;
        h.p->getStateInformation(mb);
        Host b(44100, 256);
        b.p->setStateInformation(mb.getData(), (int) mb.getSize());
        const bool kept = b.p->getKitCymbalPedalValue(kHatKit, hats, 4) == -12.0 && b.p->getKitCymbalPedalValue(kHatKit, hats, 0) == 40.0
                          && b.p->getKitCymbalPedalValue(kHatKit, hats, 2) == b.p->kitCymbalPedalStart(hats, 2);
        b.p->setStateInformation(plain.getData(), (int) plain.getSize());
        const bool back = b.p->getKitCymbalPedalValue(kHatKit, hats, 4) == start && b.p->getKitCymbalPedalValue(kHatKit, hats, 0) == startRearm
                          && savedKitCymbalAttribute(plain, kHatKit, "hh_splash_soften_db_medium_thin_hihats_14").isVoid()
                          && (double) savedKitCymbalAttribute(mb, kHatKit, "hh_splash_soften_db_medium_thin_hihats_14") == -12.0
                          && savedKitCymbalAttribute(mb, kHatKit, "hh_splash_window_ms_medium_thin_hihats_14").isVoid()
                          && savedKitCymbalAttribute(mb, 1, "hh_splash_soften_db_medium_thin_hihats_14").isVoid();
        check(atStart && applied && kept && back, "the hats' FOOT and SPLASH pedal values (the VELOCITY MAP's sliders): per kit cymbal, at their start "
                                                  "values by default (SPLASH SOFTEN " + juce::String(start, 1) + " dB), kept by the session only where changed");
    }
    {
        // Routing, as Cymbalis's note map: each kit cymbal's default notes on its own channel strike
        // the rows of its preset on that note, and nothing else.
        Host h(sr, blk);
        clearCymbalHits(h);
        bool ok = true;
        juce::String bad;
        for (int k = 0; k < kNumKitCymbals; ++k)
        {
            const int preset = h.p->getKitCymbalPreset(k);
            if (! h.p->isKitCymbalOn(k) || preset < 0) continue;
            for (int r = 0; r < kCymbalRows; ++r)
            {
                const int note = h.p->getKitCymbalNote(k, r);
                if (note < 0 || ! cymbalis::rowPlays(preset, r)) continue;
                h.playMidi({ { 10, noteOn(h.p->getKitCymbalChannel(k), note, 100) } }, 512, blk);
                size_t want = 0;
                for (int q = 0; q < kCymbalRows; ++q) want += h.p->getKitCymbalNote(k, q) == note && cymbalis::rowPlays(preset, q) ? 1 : 0;
                for (int j = 0; j < kNumKitCymbals; ++j)
                {
                    const auto hits = cymbalHits(h, j);
                    bool good = j == k ? hits.size() == want : hits.empty();
                    for (const auto& e : hits) good = good && h.p->getKitCymbalNote(k, e.slot) == note;
                    if (! good) bad << " note " << note << " ch " << h.p->getKitCymbalChannel(k) << " kit cymbal " << j << " (" << (int) hits.size() << " hits)";
                    ok = ok && good;
                }
            }
        }
        TympanisProcessor::HitEvent he {};
        int drumHits = 0;
        while (h.p->popHit(he)) ++drumHits;
        check(ok, "each kit cymbal's default notes on its own channel strike its own rows, once each" + bad);
        check(drumHits == 0 && h.p->selectedDrum() == 8, "cymbal hits push no drum hit events and leave the selected drum alone ("
                                                             + juce::String(drumHits) + " drum events)");
        h.playMidi({ { 10, noteOn(11, 62, 100) }, { 300, juce::MidiMessage::noteOff(1, 62) }, { 400, noteOn(1, 62, 0) },
                     { 500, controller(1, 62, 100) } },
                   1024, blk);
        bool none = true;
        for (int j = 0; j < kNumKitCymbals; ++j) none = none && cymbalHits(h, j).empty();
        check(none, "a cymbal note on a channel no kit cymbal is on, a note-off, a note-on at velocity 0 and other messages do nothing");

        // several rows on one note all strike, in row order (Cymbalis's note map)
        h.p->setKitCymbalNote(kNova, kBell, 62);
        h.playMidi({ { 10, noteOn(1, 62, 100) } }, 512, blk);
        const auto two = cymbalHits(h, kNova);
        check(two.size() == 2 && two[0].slot == kBell && two[1].slot == kBow, "two rows on one note both strike, in row order, as in Cymbalis");
        h.p->setKitCymbalNote(kNova, kBell, cymbalis::defaultNote(0, kBell));
    }
    {
        // Sticks, kept per preset as in Cymbalis; a row offering a choice plays the chosen stick.
        Host h(sr, blk);
        const int nova = cymbalPresetIndex("nova_ride"), hat = cymbalPresetIndex("medium_thin_hihats_14"), row = stickChoiceRow(nova);
        if (row >= 0)
        {
            h.p->setKitCymbalStick(kNova, row, cymbalis::Stick::shoulder);
            clearCymbalHits(h);
            h.playMidi({ { 10, noteOn(1, h.p->getKitCymbalNote(kNova, row), 100) } }, 512, blk);
            bool played = false;
            for (const auto& e : cymbalHits(h, kNova)) played = played || (e.slot == row && e.stick == (int8_t) cymbalis::Stick::shoulder);
            check(played, "SHOULDER chosen on " + juce::String(cymbalis::kSlots[(size_t) row].label) + " plays SHOULDER");
            h.p->setKitCymbalPreset(kNova, hat);
            bool hatDefaults = true;
            for (int r = 0; r < kCymbalRows; ++r)
                hatDefaults = hatDefaults && h.p->getKitCymbalStick(kNova, r) == cymbalis::kPresets[(size_t) hat].slots[(size_t) r].defaultStick;
            h.p->setKitCymbalPreset(kNova, nova);
            check(hatDefaults && h.p->getKitCymbalStick(kNova, row) == cymbalis::Stick::shoulder,
                  "each preset keeps its own sticks: the hi-hat chosen shows its own, the ride chosen again keeps SHOULDER");
        }
        int fixedRow = -1;
        for (int r = 0; r < kCymbalRows && fixedRow < 0; ++r)
            if (! cymbalis::hasStickChoice(nova, r)) fixedRow = r;
        if (fixedRow >= 0)
        {
            const auto before = h.p->getKitCymbalStick(kNova, fixedRow);
            h.p->setKitCymbalStick(kNova, fixedRow, before == cymbalis::Stick::tip ? cymbalis::Stick::shoulder : cymbalis::Stick::tip);
            check(h.p->getKitCymbalStick(kNova, fixedRow) == before, "a stick is chosen only where the preset offers the choice");
        }
    }
    {
        // MIDI learn takes the channel too (Kris, 2026-12-09): the next note-on on any channel goes to the
        // row (its preset's note set) and moves the kit cymbal to that channel, its other rows keeping
        // their notes; it plays. On its own channel as in Cymbalis.
        Host h(sr, blk);
        h.p->setKitCymbalOn(kSwish, true); // off in the default kit (no place there)
        clearCymbalHits(h);
        std::vector<int> others;
        for (int r = 0; r < kCymbalRows; ++r) others.push_back(h.p->getKitCymbalNote(kSwish, r));
        h.p->startKitCymbalLearn(kSwish, kBow);
        h.playMidi({ { 10, noteOn(1, 100, 90) }, { 200, noteOn(4, 100, 90) } }, 1024, blk);
        auto hits = cymbalHits(h, kSwish);
        bool kept = true;
        for (int r = 0; r < kCymbalRows; ++r) kept = kept && (r == kBow || h.p->getKitCymbalNote(kSwish, r) == others[(size_t) r]);
        check(h.p->getKitCymbalNote(kSwish, kBow) == 100 && h.p->getKitCymbalChannel(kSwish) == 1 && h.p->getKitCymbalLearnRow(kSwish) == -1 && kept
                  && hits.size() == 1 && hits[0].slot == kBow,
              "MIDI learn on a kit cymbal's row, a note-on on another channel (1): the row takes the note, the kit cymbal moves to channel 1 (its other "
              "rows keep their notes), it plays; then its old channel (4) no longer reaches it");
        clearCymbalHits(h);
        h.p->startKitCymbalLearn(kSwish, kEdge);
        h.playMidi({ { 10, noteOn(1, 101, 90) } }, 1024, blk);
        hits = cymbalHits(h, kSwish);
        check(h.p->getKitCymbalNote(kSwish, kEdge) == 101 && h.p->getKitCymbalChannel(kSwish) == 1 && h.p->getKitCymbalLearnRow(kSwish) == -1
                  && hits.size() == 1 && hits[0].slot == kEdge,
              "MIDI learn on the kit cymbal's own channel: as in Cymbalis");
    }
    {
        // MIDI learn replaces (Kris, 2026-12-14): a note learned is taken from whatever played it, drum or kit cymbal,
        // on that channel; the learner's own other rows too
        const int tom1Head = rowIndex("tom1"), tom2Head = rowIndex("tom2"), snareHead = rowIndex("snare1");
        constexpr int kCrash18 = 7;
        Host h(sr, blk);
        for (const int k : { kNova, kAzCrash, kCrash18 }) h.p->setKitCymbalChannel(k, 10); // on the drums' channel
        const int rideBow = h.p->getKitCymbalNote(kNova, kBow);
        clearCymbalHits(h);
        h.p->startMidiLearn(tom1Head);
        h.play({ { 10, rideBow, 100 } }, 2048, blk, 10);
        const auto learnHits = cymbalHits(h, kNova);
        h.play({ { 10, rideBow, 100 } }, 2048, blk, 10);
        check(h.p->getRowNote(tom1Head) == rideBow && h.p->getKitCymbalNote(kNova, kBow) == -1 && learnHits.empty() && cymbalHits(h, kNova).empty(),
              "learn replaces: a drum row learned onto a kit cymbal's note (the ride's BOW, both on channel 10) takes it; the ride's row loses it and doesn't play, "
              "on the learn's note-on either");
        {
            // in a kit of its own: nothing else rings when its output is checked for silence
            Host q(sr, blk);
            q.p->setKitCymbalChannel(kAzCrash, 10);
            const int sn = q.p->getRowNote(snareHead);
            clearCymbalHits(q);
            q.p->startKitCymbalLearn(kAzCrash, kEdge);
            q.play({ { 10, sn, 100 } }, 2048, blk, 10);
            const bool crashTook = sn >= 0 && q.p->getKitCymbalNote(kAzCrash, kEdge) == sn && q.p->getRowNote(snareHead) == kNoteNone
                                   && cymbalHits(q, kAzCrash).size() == 1;
            // the note again: the crash plays it, no drum does (counted by the drums' hit events, not by silence: the
            // crash's own ring is in the output)
            TympanisProcessor::HitEvent he {};
            while (q.p->popHit(he)) {}
            q.play({ { 10, sn, 127 } }, 4096, blk, 10);
            int drumHits = 0;
            while (q.p->popHit(he)) ++drumHits;
            const auto again = cymbalHits(q, kAzCrash);
            check(crashTook && drumHits == 0 && again.size() == 1 && again[0].slot == kEdge,
                  "learn replaces: a kit cymbal row learned onto a drum's note (the Snare's head) takes it; the drum's row loses it, and the note "
                  "plays the crash, no drum");
        }
        h.p->startKitCymbalLearn(kAzCrash, kEdge);
        h.play({ { 10, 38, 100 } }, 2048, blk, 10);
        const int crashEdge = 38, crash18Edge = h.p->getKitCymbalNote(kCrash18, kEdge);
        clearCymbalHits(h);
        h.p->startKitCymbalLearn(kCrash18, kEdge);
        h.play({ { 10, crashEdge, 100 } }, 2048, blk, 10);
        h.play({ { 10, crashEdge, 100 } }, 2048, blk, 10);
        check(h.p->getKitCymbalNote(kCrash18, kEdge) == crashEdge && h.p->getKitCymbalNote(kAzCrash, kEdge) == -1 && crash18Edge != crashEdge
                  && cymbalHits(h, kCrash18).size() == 2 && cymbalHits(h, kAzCrash).empty(),
              "learn replaces: a kit cymbal row learned onto another kit cymbal's note takes it; the other's row loses it and doesn't play");
        const int rideBell = h.p->getKitCymbalNote(kNova, kBell);
        h.p->setKitCymbalNote(kNova, kBow, 70);
        clearCymbalHits(h);
        h.p->startKitCymbalLearn(kNova, kBell);
        h.play({ { 10, 70, 100 } }, 2048, blk, 10);
        const auto rideHits = cymbalHits(h, kNova);
        check(h.p->getKitCymbalNote(kNova, kBell) == 70 && h.p->getKitCymbalNote(kNova, kBow) == -1 && rideBell != 70
                  && rideHits.size() == 1 && rideHits[0].slot == kBell,
              "learn replaces: a row learned onto its own kit cymbal's other row's note takes it (one row plays, not both)");
        // a learn that moves the kit cymbal to another channel: its other notes take their places there too
        Host m(sr, blk);
        m.p->setKitCymbalOn(kSwish, true);
        const int swishBow = m.p->getKitCymbalNote(kSwish, kBow);
        m.p->setKitCymbalChannel(kSwish, 4);
        m.p->setRowNote(tom2Head, swishBow);
        m.p->startKitCymbalLearn(kSwish, kEdge);
        m.play({ { 10, 100, 100 } }, 2048, blk, 10);
        check(m.p->getKitCymbalChannel(kSwish) == 10 && m.p->getKitCymbalNote(kSwish, kEdge) == 100 && m.p->getKitCymbalNote(kSwish, kBow) == swishBow
                  && m.p->getRowNote(tom2Head) == kNoteNone,
              "learn replaces: a kit cymbal moved to the drums' channel by learn keeps its other notes, and a drum row on one of them loses it");
        // note boxes as before: a kit cymbal and a drum may share a note set by hand (the channels' check below)
    }
    {
        // Channels: SETTINGS' channel sets the drums only; a kit cymbal on the drums' channel plays
        // beside the drums (no note rule between them), both on a shared note.
        Host h(sr, blk);
        std::vector<int> before;
        for (int k = 0; k < kNumKitCymbals; ++k) before.push_back(h.p->getKitCymbalChannel(k));
        h.p->setMidiChannel(3);
        bool kept = true;
        for (int k = 0; k < kNumKitCymbals; ++k) kept = kept && h.p->getKitCymbalChannel(k) == before[(size_t) k];
        bool drums = true;
        for (size_t d = 0; d < kDrums.size(); ++d) drums = drums && h.p->getDrumChannel((int) d) == 3;
        check(kept && drums, "SETTINGS' MIDI channel sets every drum's channel (3) and no kit cymbal's");
        Host g(sr, blk);
        const int oct = drumRowWithNote(60);
        g.p->setKitCymbalChannel(kNova, 10);
        clearCymbalHits(g);
        g.playMidi({ { 10, noteOn(10, 60, 100) } }, 512, blk);
        TympanisProcessor::HitEvent he {};
        int drumHits = 0;
        while (g.p->popHit(he)) drumHits += he.row == oct ? 1 : 0;
        check(g.p->getKitCymbalChannel(kNova) == 10 && g.p->getRowNote(oct) == 60 && g.p->getKitCymbalNote(kNova, kBell) == 60 && drumHits == 1
                  && cymbalHits(g, kNova).size() == 1,
              "a kit cymbal moved onto the drums' channel keeps its notes and so do the drums: a shared note plays both");
    }
    {
        // The hi-hat pedal, as in Cymbalis: its kit cymbal's pedal CC (4 since Cymbalis #135) on any channel opens and
        // closes it, 127 closed and 0 open (Cymbalis #148, with the pin move to 01a805a; 0 closed before). Its closing
        // fires FOOT (Cymbalis's engine), so the pedal alone sounds.
        auto pedalRun = [&](Host& h, int cc, int ch) {
            return h.playMidi({ { 2000, controller(ch, cc, 0) }, { 22050, controller(ch, cc, cymbalis::kPedalClosedCc) } }, 44100, blk);
        };
        Host h(sr, blk);
        float openMid = 0;
        const auto y = h.playMidi({ { 2000, controller(1, 4, 0) }, { 22050, controller(1, 4, cymbalis::kPedalClosedCc) } }, 44100, blk, [&](int64_t s) {
            if (s == 80 * blk) openMid = h.p->kitCymbalInstrumentForTesting(kHatKit).pedalOpenness();
        });
        const float openEnd = h.p->kitCymbalInstrumentForTesting(kHatKit).pedalOpenness();
        check(openMid > 0.5f && openEnd < 0.05f && allZero(y, 0, 22050) && peak(y, 22050) > 1e-4,
              "the pedal (CC 4, channel 1: 0 open, 127 closed) opens and closes the hi-hat (openness " + juce::String(openMid, 2) + " then " + juce::String(openEnd, 2)
                  + "); silent while it opens, FOOT as it closes (peak " + juce::String(peak(y, 22050), 4) + ")");
        Host g(sr, blk);
        g.p->setKitCymbalPedalCc(kHatKit, 11);
        const auto y1 = pedalRun(g, 4, 10);
        const float o1 = g.p->kitCymbalInstrumentForTesting(kHatKit).pedalOpenness();
        const auto y4 = pedalRun(g, 11, 16);
        check(g.p->getKitCymbalPedalCc(kHatKit) == 11 && allZero(y1) && o1 < 0.05f && peak(y4, 22050) > 1e-4,
              "the hi-hat's pedal CC set to 11: CC 4 does nothing, CC 11 (channel 16) plays the pedal");
        // other kit cymbals: the same crash with the pedal moving and without (the hi-hat off)
        std::vector<float> ref;
        bool same = true;
        for (int pass = 0; pass < 2; ++pass)
        {
            Host c(sr, blk);
            c.p->setKitCymbalOn(kHatKit, false);
            MidiEvents ev { { 1000, noteOn(7, 64, 120) } };
            if (pass == 1)
                for (int m = 0; m < 100; ++m) ev.push_back({ 441 * m, controller(7, kDefaultPedalCc, (m * 37) % 128) });
            const auto yc = c.playMidi(ev, 44100, blk);
            if (pass == 0) ref = yc;
            else same = yc == ref && peak(yc) > 0.01;
        }
        check(same, "the pedal CC does nothing to a kit cymbal playing another preset (16\" THIN CRASH bit for bit with and without it)");
        // The CHOKE (Cymbalis #135), as in Cymbalis: its CC (1) on any channel chokes a preset with a CHOKE row (the crash
        // rings shorter: its last half second quieter than without); a CC chosen for it, the old one does nothing; the
        // hi-hats have none (the pedal chokes them), so CC 1 leaves them bit for bit
        const auto crash = [&](int chokeCc, int ccSent) {
            Host c(sr, blk);
            c.p->setKitCymbalOn(kHatKit, false);
            c.p->setKitCymbalChokeCc(kAzCrash, chokeCc);
            MidiEvents ev { { 1000, noteOn(7, 64, 120) } };
            if (ccSent > 0) ev.push_back({ 11025, controller(3, ccSent, 127) });
            return c.playMidi(ev, 44100, blk);
        };
        const auto tailRms = [](const std::vector<float>& y) {
            double e = 0;
            for (size_t i = y.size() / 2; i < y.size(); ++i) e += (double) y[i] * y[i];
            return std::sqrt(e / (double) (y.size() / 2));
        };
        const auto open = crash(kDefaultChokeCc, 0), choked = crash(kDefaultChokeCc, 1), moved = crash(12, 1), moved12 = crash(12, 12);
        const bool hatsHaveNone = ! cymbalis::presetHasChoke(cymbalis::presetIndexOfId("medium_thin_hihats_14"));
        std::vector<float> hatRef;
        bool hatSame = true;
        for (int pass = 0; pass < 2; ++pass)
        {
            Host c(sr, blk);
            MidiEvents ev { { 1000, noteOn(kHatKit + 1, cymbalis::defaultNote(cymbalis::presetIndexOfId("medium_thin_hihats_14"), kBow), 110) } };
            if (pass == 1) ev.push_back({ 11025, controller(kHatKit + 1, kDefaultChokeCc, 127) });
            const auto yh = c.playMidi(ev, 44100, blk);
            if (pass == 0) hatRef = yh;
            else hatSame = yh == hatRef && peak(yh) > 1e-3;
        }
        check(tailRms(choked) < 0.5 * tailRms(open) && moved == open && tailRms(moved12) < 0.5 * tailRms(open) && hatsHaveNone && hatSame,
              "the CHOKE (CC 1, any channel) chokes the 16\" THIN CRASH (its last half second " + juce::String(20 * std::log10(tailRms(choked) / tailRms(open)), 1)
                  + " dB); on CC 12, CC 1 does nothing and CC 12 chokes it; the hi-hats have none (CC 1 leaves 14\" MEDIUM-THIN HI HATS bit for bit)");
        // the session (Cymbalis's attributes): the CHOKE CC kept per kit cymbal (written only when not 1), the jingle switches
        // per preset; a session from before (the pedal on CC 1, no choke) opens the pedal on CC 4 (Kris, 2026-12-26)
        {
            const int stack = cymbalPresetIndex("primal_stack");
            Host a(sr, blk);
            a.p->setKitCymbalChokeCc(kAzCrash, 9);
            a.p->setKitCymbalPedalCc(kHatKit, 11);
            a.p->setKitCymbalPreset(kNova, stack);
            a.p->setKitCymbalJinglesOn(kNova, stack, 1, true);
            juce::MemoryBlock mb;
            a.p->getStateInformation(mb);
            Host b(sr, blk);
            b.p->setStateInformation(mb.getData(), (int) mb.getSize());
            const bool kept = b.p->getKitCymbalChokeCc(kAzCrash) == 9 && b.p->getKitCymbalChokeCc(kStine) == kDefaultChokeCc
                              && b.p->getKitCymbalPedalCc(kHatKit) == 11 && ! b.p->getKitCymbalJinglesOn(kNova, stack, 0)
                              && b.p->getKitCymbalJinglesOn(kNova, stack, 1);
            Host o(sr, blk);
            const auto old = editedSession(*o.p, [](juce::ValueTree& kc) {
                for (int i = 0; i < kc.getNumChildren(); ++i)
                {
                    auto t = kc.getChild(i);
                    t.setProperty("pedalCc", 1, nullptr);
                    t.removeProperty("chokeCc", nullptr);
                }
            });
            Host n(sr, blk);
            n.p->setStateInformation(old.getData(), (int) old.getSize());
            const bool moved = n.p->getKitCymbalPedalCc(kHatKit) == kDefaultPedalCc && n.p->getKitCymbalChokeCc(kAzCrash) == kDefaultChokeCc;
            check(kept && moved, "the session keeps each kit cymbal's CHOKE CC and its jingle switches per preset; one from before the CHOKE "
                                 "(the pedal on CC 1) opens the pedal on CC 4, the CHOKE on CC 1");
        }
    }
    {
        // On and off. An off kit cymbal plays nothing. Switched off while ringing it fades out over
        // 30 ms (a preset switch's fade, Cymbalis's), then is left idle; switched on again it starts silent.
        const auto crash = noteOn(7, 64, 127); // 16" THIN CRASH, kit cymbal 7, channel 7, EDGE
        Host h(sr, blk);
        h.p->setKitCymbalOn(kAzCrash, false);
        clearCymbalHits(h);
        const auto y = h.playMidi({ { 1000, crash } }, 8192, blk);
        check(allZero(y) && allZero(h.lastRight) && cymbalHits(h, kAzCrash).empty() && ! h.p->kitCymbalActiveForTesting(kAzCrash),
              "an off kit cymbal plays nothing");

        const int64_t n = (int64_t) sr * 2, offAt = (int64_t) (sr * 0.3);
        Host a(sr, blk), b(sr, blk);
        const MidiEvents ev { { 1000, crash } };
        const auto ya = a.playMidi(ev, n, blk);
        int64_t idleAt = -1;
        const auto yb = b.playMidi(ev, n, blk, [&](int64_t s) {
            if (s >= offAt && b.p->isKitCymbalOn(kAzCrash)) b.p->setKitCymbalOn(kAzCrash, false);
            if (s >= offAt && idleAt < 0)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(2)); // the loader thread builds the parking preset
                if (! b.p->kitCymbalActiveForTesting(kAzCrash)) idleAt = s;
            }
        });
        size_t d = 0;
        while (d < (size_t) n && ya[d] == yb[d] && a.lastRight[d] == b.lastRight[d]) ++d;
        size_t z = (size_t) n;
        while (z > 0 && yb[z - 1] == 0.0f && b.lastRight[z - 1] == 0.0f) --z;
        const double fadeMs = 1000.0 * (double) (z - d) / sr, startMs = 1000.0 * (double) ((int64_t) d - offAt) / sr;
        check(d >= (size_t) offAt && fadeMs > 25.0 && fadeMs < 31.0 && peak(yb, d, z) <= peak(ya, d, z) * 1.0001 && idleAt > 0,
              "switched off while ringing: fades out over " + juce::String(fadeMs, 1) + " ms (" + juce::String(startMs, 1)
                  + " ms after, the loader's build), no cut; then idle");
        b.p->setKitCymbalOn(kAzCrash, true);
        const auto yc = b.playMidi({ { 22050, noteOn(7, 64, 100) } }, 44100, blk, [&](int64_t) { std::this_thread::sleep_for(std::chrono::microseconds(500)); });
        const bool ghost = allZero(yc, 0, 22050) && allZero(b.lastRight, 0, 22050) && peak(yc, 22050) > 0.01;
        check(ghost, "switched on again: silent until struck (no ghost of the last ring), then it plays");
    }
    {
        // Sessions: every kit cymbal setting round-trips (its note map's as Cymbalis saves it); a session
        // from before the kit cymbals opens the defaults; saved presets fall back as Cymbalis's do.
        const int hammered = cymbalPresetIndex("hammered_thin_ride");
        Host a(sr, blk);
        a.p->setKitCymbalOn(kAzCrash, false);
        a.p->setKitCymbalPreset(kNova, hammered);
        a.p->setKitCymbalChannel(kNova, 12);
        a.p->setKitCymbalNote(kNova, kBow, 70);
        if (const int r = stickChoiceRow(hammered); r >= 0) a.p->setKitCymbalStick(kNova, r, cymbalis::Stick::shoulder);
        a.p->setKitCymbalChain(kNova, true);
        a.p->setKitCymbalValue(kNova, CymbalValue::velocitySensitivity, 0.7f);
        a.p->setKitCymbalValue(kNova, CymbalValue::volumeDb, -4.5f);
        a.p->setKitCymbalValue(kNova, CymbalValue::pan, -0.3f);
        a.p->setKitCymbalValue(kNova, CymbalValue::blend1, 0.2f);
        a.p->setKitCymbalValue(kNova, CymbalValue::blend2, 0.9f);
        a.p->setKitCymbalOn(kEmptyKit, true);
        a.p->setKitCymbalPreset(kEmptyKit, cymbalPresetIndex("raven"));
        a.p->setKitCymbalNote(kEmptyKit, kBow, 55);
        {
            Pose placed;
            placed.placed = true;
            placed.x = 30;
            placed.y = 10;
            placed.z = 50;
            a.p->setKitCymbalPose(kEmptyKit, placed);
        }
        a.p->setKitCymbalPreset(kStine, -1);
        a.p->setKitCymbalPedalCc(kHatKit, 11);
        a.p->setKitCymbalNote(kHatKit, kEdge, 90);
        juce::MemoryBlock mb;
        a.p->getStateInformation(mb);
        Host b(sr, blk);
        b.p->setStateInformation(mb.getData(), (int) mb.getSize());
        juce::MemoryBlock mb2;
        b.p->getStateInformation(mb2);
        check(allKitCymbalsText(*a.p) == allKitCymbalsText(*b.p) && mb == mb2,
              "session: every kit cymbal's on/off, preset (or none), channel, pedal CC, notes, sticks and chains per preset, and five values, round-trip");
        // Only what is seen plays (Kris, 2026-12-14): a session (or kit file) with a kit cymbal on but no place on the
        // KIT page (one from before) opens it off, its preset and notes kept; placed, it opens on
        Host u(sr, blk);
        u.p->setKitCymbalOn(kSwish, true);
        u.p->setKitCymbalNote(kSwish, kBow, 71);
        juce::MemoryBlock mu;
        u.p->getStateInformation(mu);
        Host v(sr, blk);
        v.p->setStateInformation(mu.getData(), (int) mu.getSize());
        Host w(sr, blk);
        w.p->loadKitJson(u.p->kitFileJson());
        check(! v.p->isKitCymbalOn(kSwish) && v.p->getKitCymbalPreset(kSwish) == cymbalPresetIndex("swish") && v.p->getKitCymbalNote(kSwish, kBow) == 71
                  && ! w.p->isKitCymbalOn(kSwish) && w.p->getKitCymbalNote(kSwish, kBow) == 71 && b.p->isKitCymbalOn(kEmptyKit) && v.p->isKitCymbalOn(kNova),
              "a session or kit file with a kit cymbal on but nowhere on the KIT page opens it off (preset and notes kept); placed, or in a default place, on");

        gCymbalisLayout = false;
        Host c(sr, blk);
        gCymbalisLayout = true;
        const juce::String defaults = allKitCymbalsText(*c.p);
        const auto old = editedSession(*a.p, nullptr);
        b.p->setStateInformation(old.getData(), (int) old.getSize());
        check(allKitCymbalsText(*b.p) == defaults, "a session from before the kit cymbals opens the default kit cymbals");

        const int stine = cymbalPresetIndex("stine_flat_ride"), stineRow = stickChoiceRow(stine);
        const auto fb = editedSession(*c.p, [&](juce::ValueTree& kc) {
            auto first = kc.getChildWithProperty("key", "cymbal1");
            first.setProperty("preset", "smoke_flat_ride", nullptr);
            if (stineRow >= 0)
            {
                // a session from before the rename has the old id's stick keys only
                first.removeProperty(juce::Identifier(cymbalis::session::stickKey(stine, stineRow)), nullptr);
                first.setProperty(juce::String("stick_smoke_flat_ride_") + cymbalis::kSlots[(size_t) stineRow].label, "SHOULDER", nullptr);
            }
            auto second = kc.getChildWithProperty("key", "cymbal2");
            second.setProperty("preset", "konstan", nullptr);
            second.setProperty("note_EDGE", 99, nullptr);
            second.setProperty("chain_konstan", 1, nullptr);
            kc.getChildWithProperty("key", "cymbal4").setProperty("volume_db", 99.0, nullptr);
            kc.getChildWithProperty("key", "cymbal5").removeProperty("preset", nullptr);
        });
        b.p->setStateInformation(fb.getData(), (int) fb.getSize());
        const int nova = cymbalPresetIndex("nova_ride");
        bool sticksDefault = true;
        for (int r = 0; r < kCymbalRows; ++r)
            sticksDefault = sticksDefault && b.p->getKitCymbalStick(kStine, r) == cymbalis::kPresets[(size_t) nova].slots[(size_t) r].defaultStick;
        check(b.p->getKitCymbalPreset(kNova) == stine && (stineRow < 0 || b.p->getKitCymbalStick(kNova, stineRow) == cymbalis::Stick::shoulder),
              "a saved former preset (smoke_flat_ride) opens stine_flat_ride with the old id's sticks");
        check(b.p->getKitCymbalPreset(kStine) == nova && sticksDefault && ! b.p->getKitCymbalChain(kStine) && b.p->getKitCymbalNote(kStine, kEdge) == 99,
              "an unknown saved preset (konstan) opens the first preset (nova_ride), its sticks default, chain off, the notes kept");
        check(b.p->getKitCymbalValue(kSwish, CymbalValue::volumeDb) == 6.0f, "a saved value out of range is kept in range (+99 dB opens at +6 dB)");
        check(b.p->getKitCymbalPreset(4) == -1, "a kit cymbal saved without a preset opens without one");
    }
    {
        // The sizzle chain: each preset keeps its own switch, and it reaches the cymbal (20" MEDIUM NOVA RIDE has a chain).
        std::vector<float> off;
        bool differ = false, perPreset = false;
        for (int pass = 0; pass < 2; ++pass)
        {
            Host h(sr, blk);
            h.p->setKitCymbalChain(kNova, pass == 1);
            const auto y = h.playMidi({ { 1000, noteOn(1, 62, 120) } }, 22050, blk);
            if (pass == 0) off = y;
            else
            {
                differ = y != off && h.p->kitCymbalInstrumentForTesting(kNova).chainOn(cymbalPresetIndex("nova_ride"));
                h.p->setKitCymbalPreset(kNova, cymbalPresetIndex("azcrash"));
                const bool other = ! h.p->getKitCymbalChain(kNova);
                h.p->setKitCymbalPreset(kNova, cymbalPresetIndex("nova_ride"));
                perPreset = other && h.p->getKitCymbalChain(kNova);
            }
        }
        check(differ, "the sizzle chain switched on reaches the cymbal (nova_ride sounds with it)");
        check(perPreset, "each preset keeps its own chain switch, as in Cymbalis");
    }
}

// ---- The kit cymbals in the MIDI maps (docs/PLUGIN.md, "MIDI maps"; map version 2)
// The whole kit's MIDI as text, for comparing: the drums' channels and notes, and each kit cymbal's
// channel, pedal CC and notes in both note sets (the cymbals' shared set, preset 0's; the hi-hat's own).
juce::String drumMidiText(TympanisProcessor& p)
{
    juce::String t;
    t << "all " << p.getMidiChannel() << " ch";
    for (size_t d = 0; d < kDrums.size(); ++d) t << " " << p.getDrumChannel((int) d);
    t << " notes";
    for (size_t r = 0; r < kRows.size(); ++r) t << " " << p.getRowNote((int) r);
    return t;
}
juce::String kitCymbalMidiText(TympanisProcessor& p, int k)
{
    juce::String t;
    t << "ch " << p.getKitCymbalChannel(k) << " cc " << p.getKitCymbalPedalCc(k) << " choke " << p.getKitCymbalChokeCc(k) << " cymbals";
    for (int r = 0; r < kCymbalRows; ++r) t << " " << p.getKitCymbalPresetNote(k, 0, r);
    t << " hi-hat";
    for (int r = 0; r < kCymbalRows; ++r) t << " " << p.getKitCymbalPresetNote(k, cymbalPresetIndex("medium_thin_hihats_14"), r);
    return t;
}
juce::String allCymbalMidiText(TympanisProcessor& p)
{
    juce::String t;
    for (int k = 0; k < kNumKitCymbals; ++k) t << kitCymbalMidiText(p, k) << "\n";
    return t;
}
// A kit cymbal's sound settings, which a map leaves alone: on, preset, sticks and chain of every
// preset, its five values.
juce::String kitCymbalSoundText(TympanisProcessor& p, int k)
{
    auto& nm = p.kitCymbalNoteMapForTesting(k);
    auto& in = p.kitCymbalInstrumentForTesting(k);
    juce::String t;
    t << (p.isKitCymbalOn(k) ? "on" : "off") << " preset " << p.getKitCymbalPreset(k);
    for (int q = 0; q < cymbalis::kNumPresets; ++q)
    {
        t << " |";
        for (int r = 0; r < kCymbalRows; ++r) t << " " << (int) nm.slotStick(q, r);
        t << " chain " << (int) (in.presetHasChain(q) && in.chainOn(q));
    }
    for (size_t v = 0; v < kCymbalValues.size(); ++v) t << " " << p.getKitCymbalValue(k, (CymbalValue) v);
    return t;
}
// A map's text made version 1: its drums only, as maps were saved before the kit cymbals.
juce::String asVersion1(const juce::String& json)
{
    auto v = juce::JSON::parse(json);
    if (auto* o = v.getDynamicObject())
    {
        o->removeProperty("cymbals");
        o->setProperty("version", 1);
    }
    return juce::JSON::toString(v);
}
// A map's text edited: `edit` gets its root object.
juce::String editedMap(const juce::String& json, const std::function<void(juce::DynamicObject&)>& edit)
{
    auto v = juce::JSON::parse(json);
    if (auto* o = v.getDynamicObject()) edit(*o);
    return juce::JSON::toString(v);
}
juce::DynamicObject* mapObject(const juce::var& v, const char* key) { return v.getProperty(key, juce::var()).getDynamicObject(); }

void cymbalMapChecks()
{
    gCymbalisLayout = false; // the maps' checks: the real defaults (General MIDI)
    std::cout << "Kit cymbals in the MIDI maps\n";
    const double sr = 44100;
    const int blk = 256;
    const int snareHead = rowIndex("snare1"), kickHead = rowIndex("kick1");
    const int snare = drumIndex("snare1");
    const int hat = cymbalPresetIndex("medium_thin_hihats_14"); // the hi-hat preset (the preset with notes of its own)
    const auto dir = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("ModalisHostTestCymbalMaps");
    dir.deleteRecursively();
    dir.createDirectory();
    const juce::String fresh = [&] { Host h(sr, blk); return allCymbalMidiText(*h.p); }();
    {
        // Saving writes version 2: the drums as before, and per kit cymbal its channel, pedal CC and
        // notes under Cymbalis's session keys; nothing of the kit's sound.
        Host h(sr, blk);
        const auto v = juce::JSON::parse(h.p->mapToJson());
        const auto* cym = mapObject(v, "cymbals");
        bool shape = v.getProperty("format", "").toString() == "Modalis MIDI map" && (int) v.getProperty("version", 0) == 2
                     && v.getProperty("drum_channels", juce::var()).isObject() && v.getProperty("notes", juce::var()).isObject()
                     && cym != nullptr && cym->getProperties().size() == kNumKitCymbals;
        juce::String keys;
        if (shape)
            for (int k = 0; k < kNumKitCymbals; ++k)
            {
                const auto c = cym->getProperty(kKitCymbals[(size_t) k].key);
                const auto* o = c.getDynamicObject();
                const auto* n = mapObject(c, "notes");
                shape = shape && o != nullptr && o->getProperties().size() == 3 && (int) c["channel"] == kKitCymbals[(size_t) k].channel
                        && (int) c["pedal_cc"] == kDefaultPedalCc && ! o->hasProperty("choke_cc") && n != nullptr;
                if (k == 0 && n != nullptr)
                    for (int i = 0; i < n->getProperties().size(); ++i)
                    {
                        const auto val = n->getProperties().getValueAt(i);
                        keys << " " << n->getProperties().getName(i).toString() << "=" << (val.isVoid() ? juce::String("null") : val.toString());
                    }
            }
        const juce::String want = " note_BELL=53 note_BOW=51 note_EDGE=80 note_BELL2=81 note_BOW2=82 note_RIM=null"
                                  " note_medium_thin_hihats_14_BELL=null note_medium_thin_hihats_14_BOW=null note_medium_thin_hihats_14_EDGE=null"
                                  " note_medium_thin_hihats_14_BELL2=null note_medium_thin_hihats_14_BOW2=null"
                                  " note_medium_turk_hihats_14_BELL=null note_medium_turk_hihats_14_BOW=null note_medium_turk_hihats_14_EDGE=null"
                                  " note_medium_turk_hihats_14_BELL2=null note_medium_turk_hihats_14_BOW2=null";
        check(shape && keys == want,
              "map version 2: per kit cymbal its channel (10, 16), pedal CC 4 (no choke_cc at its default, 1) and notes for every note set "
              "(the cymbals' and the two hi-hats') under Cymbalis's keys, null for none"
              " (nothing else: no preset, on, sticks, chain or values):" + keys);
        check(h.p->mapToJson() == TympanisProcessor::generalMidiJson() && h.p->mapName() == "General MIDI" && ! h.p->mapModified(),
              "a new instance: GENERAL MIDI, unchanged, the kit cymbals at their default MIDI");
    }
    {
        // Round trip: save, load into a fresh processor; the kit cymbals' notes in both note sets, their
        // channels and pedal CCs; the drums as before; two cymbal rows on one note, a cymbal row on a
        // drum's channel and note; the kit's sound is not touched by a load.
        Host a(sr, blk);
        a.p->setDrumChannel(snare, 2);
        a.p->setRowNote(kickHead, 33);
        a.p->setKitCymbalChannel(kNova, 11);
        a.p->setKitCymbalPedalCc(kNova, 9);
        a.p->setKitCymbalChokeCc(kAzCrash, 7);                     // written as choke_cc (not 1)
        a.p->setKitCymbalNote(kNova, kBell, 70);                   // nova plays the shared set
        a.p->setKitCymbalNote(kNova, kEdge, -1);
        a.p->setKitCymbalPresetNote(kNova, hat, kBow, 44);     // its hi-hat set, not playing
        a.p->setKitCymbalPresetNote(kNova, hat, 3, 52);
        a.p->setKitCymbalChannel(kHatKit, 12);
        a.p->setKitCymbalNote(kHatKit, kEdge, 47);                 // the hi-hat plays its own set
        a.p->setKitCymbalPresetNote(kHatKit, 0, kBow, 72);
        a.p->setKitCymbalChannel(kEmptyKit, 15);
        a.p->setKitCymbalNote(kEmptyKit, kBow, 61);                // BELL2's default too: two rows on one note
        a.p->setKitCymbalChannel(kSwish, 10);
        a.p->setKitCymbalNote(kSwish, kBell, 33);                  // Kick 1's note on its channel
        const auto f = dir.getChildFile("Kit A.json");
        const bool wrote = a.p->saveMapFile(f);
        const auto saved = a.p->mapToJson();
        Host b(sr, blk);
        b.p->setKitCymbalPreset(kStine, kNova);
        b.p->setKitCymbalOn(kAzCrash, false);
        b.p->setKitCymbalValue(kSwish, CymbalValue::volumeDb, -9.0f);
        b.p->setKitCymbalChain(kNova, true);
        if (const int r = stickChoiceRow(kNova); r >= 0) b.p->setKitCymbalStick(kNova, r, cymbalis::Stick::shoulder);
        juce::String sound;
        for (int k = 0; k < kNumKitCymbals; ++k) sound << kitCymbalSoundText(*b.p, k) << "\n";
        const bool loaded = b.p->loadMapFile(f);
        juce::String soundAfter;
        for (int k = 0; k < kNumKitCymbals; ++k) soundAfter << kitCymbalSoundText(*b.p, k) << "\n";
        check(wrote && loaded && drumMidiText(*b.p) == drumMidiText(*a.p) && allCymbalMidiText(*b.p) == allCymbalMidiText(*a.p)
                  && b.p->mapToJson() == saved && b.p->mapName() == "Kit A" && ! b.p->mapModified(),
              "map version 2 round trip: the drums, and each kit cymbal's channel, pedal CC, CHOKE CC and notes in both note sets, load into a fresh "
              "processor as saved (named after the file, unchanged)");
        check(sound == soundAfter, "loading a map leaves the kit's sound alone: each kit cymbal's on, preset, sticks, chain switches and five values");
        check(b.p->getKitCymbalNote(kEmptyKit, kBow) == 61 && b.p->getKitCymbalNote(kEmptyKit, 3) == 61 && b.p->getKitCymbalNote(kSwish, kBell) == 33
                  && b.p->getRowNote(kickHead) == 33 && b.p->getKitCymbalChannel(kSwish) == b.p->getDrumChannel(drumIndex("kick1")),
              "a map loads two cymbal rows on one note as they are, and a cymbal row on a drum's note (the drums' note rule leaves cymbal notes alone)");
        // the notes survive preset changes after loading: each note set is the kit cymbal's, whatever it plays
        b.p->setKitCymbalPreset(kNova, hat);
        const bool hatSet = b.p->getKitCymbalNote(kNova, kBow) == 44 && b.p->getKitCymbalNote(kNova, 3) == 52 && b.p->getKitCymbalNote(kNova, kEdge) == kitCymbalDefaultNote(kNova, hat, kEdge);
        b.p->setKitCymbalPreset(kNova, kAzCrash);
        const bool crash = b.p->getKitCymbalNote(kNova, kBell) == 70 && b.p->getKitCymbalNote(kNova, kEdge) == -1 && b.p->getKitCymbalNote(kNova, kBow) == kitCymbalDefaultNote(kNova, 0, kBow);
        b.p->setKitCymbalPreset(kNova, kNova);
        check(hatSet && crash && ! b.p->mapModified(),
              "after loading, a kit cymbal's notes follow its preset's note set (the hi-hat's, the cymbals'), as in Cymbalis; a preset change is "
              "not a map change");
        // and they play: kit cymbal 1 on channel 11, BELL on 70
        clearCymbalHits(b);
        b.playMidi({ { 22050, noteOn(11, 70, 100) }, { 30000, noteOn(1, 70, 100) } }, 44100, blk,
                   [](int64_t) { std::this_thread::sleep_for(std::chrono::microseconds(500)); });
        const auto hits = cymbalHits(b, kNova);
        check(hits.size() == 1 && hits[0].slot == kBell, "the loaded map plays: kit cymbal 1's BELL on note 70 on channel 11 (not on channel 1)");
        // MIDI learn after loading changes the map
        b.p->startKitCymbalLearn(kHatKit, kBow);
        b.playMidi({ { 1000, noteOn(12, 41, 90) } }, 4096, blk, [](int64_t) { std::this_thread::sleep_for(std::chrono::microseconds(500)); });
        check(b.p->getKitCymbalNote(kHatKit, kBow) == 41 && b.p->mapModified() && b.p->mapName() == "Kit A",
              "MIDI learn on a kit cymbal changes the map: the PRESET box shows \"Kit A *\"");
    }
    {
        // A version 1 map (drums only, from before the kit cymbals): its drums load as before, and
        // every kit cymbal takes its default MIDI (a map describes the whole kit's MIDI).
        Host a(sr, blk);
        a.p->setDrumChannel(snare, 3);
        a.p->setRowNote(snareHead, 39);
        const auto v1 = asVersion1(a.p->mapToJson());
        const auto f = dir.getChildFile("Old.json");
        f.replaceWithText(v1);
        Host c(sr, blk);
        c.p->setKitCymbalChannel(kNova, 14);
        c.p->setKitCymbalPedalCc(kHatKit, 64);
        c.p->setKitCymbalNote(kAzCrash, kEdge, 80);
        c.p->setKitCymbalPresetNote(kNova, hat, kEdge, 81);
        const bool loaded = c.p->loadMapFile(f);
        const auto now = juce::JSON::parse(c.p->mapToJson());
        check(loaded && drumMidiText(*c.p) == drumMidiText(*a.p) && allCymbalMidiText(*c.p) == fresh && (int) now.getProperty("version", 0) == 2
                  && c.p->mapName() == "Old" && ! c.p->mapModified(),
              "a version 1 map loads its drums as before and sets every kit cymbal to its default MIDI (General MIDI on channel 10, kit cymbal 10 Cymbalis's on 16, CC 1)");
    }
    {
        // GENERAL MIDI: the drums' General MIDI notes on channel 10, every kit cymbal's default MIDI.
        Host g(sr, blk);
        g.p->setDrumChannel(snare, 5);
        g.p->setRowNote(kickHead, 34);
        g.p->setKitCymbalChannel(kAzCrash, 3);
        g.p->setKitCymbalPedalCc(kHatKit, 4);
        g.p->setKitCymbalNote(kHatKit, kBow, 43);
        g.p->setKitCymbalPresetNote(kAzCrash, 0, cymbalis::kRimSlot, 66);
        Host ref(sr, blk);
        g.p->useGeneralMidi();
        check(drumMidiText(*g.p) == drumMidiText(*ref.p) && allCymbalMidiText(*g.p) == fresh && g.p->mapToJson() == TympanisProcessor::generalMidiJson()
                  && g.p->mapName() == "General MIDI" && ! g.p->mapModified(),
              "GENERAL MIDI: the drums' General MIDI notes on channel 10 and every kit cymbal's default MIDI");
    }
    {
        // The drums' note rule when a map loads: the drum rows only. Two drum rows on one note and channel:
        // the first keeps it; a kit cymbal row on the same note and channel keeps its note.
        Host h(sr, blk);
        const auto json = editedMap(h.p->mapToJson(), [&](juce::DynamicObject& o) {
            if (auto* n = mapObject(juce::var(&o), "notes")) n->setProperty(kRows[(size_t) snareHead].id, kRows[(size_t) kickHead].defaultNote);   // Kick 1's
            if (auto* c = mapObject(juce::var(&o), "cymbals"))
                if (auto* k = c->getProperty("cymbal7").getDynamicObject())
                {
                    k->setProperty("channel", 10);
                    if (auto* n = k->getProperty("notes").getDynamicObject()) n->setProperty("note_EDGE", kRows[(size_t) kickHead].defaultNote);
                }
        });
        const bool ok = h.p->applyMapJson(json);
        check(ok && h.p->getRowNote(kickHead) == kRows[(size_t) kickHead].defaultNote && h.p->getRowNote(snareHead) == kNoteNone && h.p->getKitCymbalChannel(kAzCrash) == 10
                  && h.p->getKitCymbalNote(kAzCrash, kEdge) == kRows[(size_t) kickHead].defaultNote,
              "a map's drum rows sharing a note on a channel: the first keeps it; a kit cymbal row on that note and channel keeps it too");
        // out of range and missing values: Cymbalis's ranges; what a version 2 map lacks takes its default
        const auto odd = editedMap(TympanisProcessor::generalMidiJson(), [&](juce::DynamicObject& o) {
            auto* c = mapObject(juce::var(&o), "cymbals");
            if (c == nullptr) return;
            if (auto* k = c->getProperty("cymbal1").getDynamicObject())
            {
                k->setProperty("channel", 40);
                k->setProperty("pedal_cc", 0);
                if (auto* n = k->getProperty("notes").getDynamicObject())
                {
                    n->setProperty("note_BOW", 200);
                    n->setProperty("note_EDGE", -7);
                    n->removeProperty("note_BELL");
                }
            }
            c->removeProperty("cymbal2");
        });
        Host r(sr, blk);
        r.p->setKitCymbalChannel(kStine, 13);
        r.p->setKitCymbalNote(kNova, kBell, 99);
        const bool ok2 = r.p->applyMapJson(odd);
        check(ok2 && r.p->getKitCymbalChannel(kNova) == 16 && r.p->getKitCymbalPedalCc(kNova) == 1 && r.p->getKitCymbalNote(kNova, kBow) == 127
                  && r.p->getKitCymbalNote(kNova, kEdge) == -1 && r.p->getKitCymbalNote(kNova, kBell) == kitCymbalDefaultNote(kNova, 0, kBell)
                  && kitCymbalMidiText(*r.p, kStine) == juce::StringArray::fromLines(fresh)[kStine],
              "a map's values out of Cymbalis's ranges are brought into them; a missing note or kit cymbal takes its default");
    }
    {
        // Refusal: a file that is not a Modalis map changes nothing.
        Host h(sr, blk);
        h.p->setKitCymbalChannel(kNova, 6);
        h.p->setKitCymbalNote(kHatKit, kBow, 43);
        h.p->setRowNote(kickHead, 35);
        const auto drums = drumMidiText(*h.p), cymbals = allCymbalMidiText(*h.p);
        const auto json = h.p->mapToJson();
        bool refused = true;
        int n = 0;
        for (const juce::String& text : { juce::String("{ \"hello\": 1 }"), juce::String("not json at all"),
                                         editedMap(json, [](juce::DynamicObject& o) { o.setProperty("format", "Cymbalis tuning"); }),
                                         editedMap(json, [](juce::DynamicObject& o) { o.removeProperty("notes"); }) })
        {
            const auto f = dir.getChildFile("junk" + juce::String(n++) + ".json");
            f.replaceWithText(text);
            refused = refused && ! h.p->loadMapFile(f);
        }
        check(refused && drumMidiText(*h.p) == drums && allCymbalMidiText(*h.p) == cymbals && h.p->mapToJson() == json
                  && h.p->mapName() == "General MIDI" && h.p->mapModified(),
              "files that are not Modalis maps are refused and change nothing (drums, kit cymbals, the map's name)");
    }
    {
        // The map's name and " *" follow the kit cymbals' MIDI, and only their MIDI.
        Host h(sr, blk);
        bool soundNot = true;
        h.p->setKitCymbalPreset(kNova, kSwish);
        h.p->setKitCymbalOn(kStine, false);
        h.p->setKitCymbalChain(kNova, true);
        h.p->setKitCymbalStick(kAzCrash, kBell, cymbalis::Stick::shoulder);
        h.p->setKitCymbalValue(kAzCrash, CymbalValue::pan, 0.5f);
        soundNot = ! h.p->mapModified();
        bool each = true;
        juce::String which;
        const std::vector<std::pair<const char*, std::function<void(bool)>>> edits {
            { "note", [&, was = h.p->getKitCymbalNote(kAzCrash, kBow)](bool on) { h.p->setKitCymbalNote(kAzCrash, kBow, on ? 90 : was); } },
            { "hi-hat set note", [&, was = h.p->getKitCymbalPresetNote(kAzCrash, hat, kEdge)](bool on) { h.p->setKitCymbalPresetNote(kAzCrash, hat, kEdge, on ? 90 : was); } },
            { "channel", [&, was = h.p->getKitCymbalChannel(kAzCrash)](bool on) { h.p->setKitCymbalChannel(kAzCrash, on ? 14 : was); } },
            { "pedal CC", [&](bool on) { h.p->setKitCymbalPedalCc(kHatKit, on ? 11 : kDefaultPedalCc); } },
            { "CHOKE CC", [&](bool on) { h.p->setKitCymbalChokeCc(kAzCrash, on ? 11 : kDefaultChokeCc); } },
        };
        for (const auto& [name, edit] : edits)
        {
            edit(true);
            const bool changed = h.p->mapModified();
            edit(false);
            const bool back = ! h.p->mapModified();
            if (! (changed && back)) which << " " << name;
            each = each && changed && back;
        }
        check(soundNot && each, "the PRESET box's \" *\" follows a kit cymbal's notes (both note sets), channel, pedal CC and CHOKE CC, and goes when they "
                                "are back; not its preset, on, chain, sticks or values" + which);
    }
    {
        // Sessions: the map as loaded is saved and restored with the kit cymbals' MIDI; a session from
        // before the kit cymbals were in the maps (its map text version 1) opens with the same " *".
        const auto f = dir.getChildFile("Stage.json");
        Host a(sr, blk);
        a.p->setKitCymbalChannel(kAzCrash, 13);
        a.p->setRowNote(snareHead, 39);
        a.p->saveMapFile(f);
        juce::MemoryBlock clean, changed;
        a.p->getStateInformation(clean);
        a.p->setKitCymbalNote(kAzCrash, kEdge, 77);
        a.p->getStateInformation(changed);
        Host b(sr, blk), c(sr, blk);
        b.p->setStateInformation(clean.getData(), (int) clean.getSize());
        c.p->setStateInformation(changed.getData(), (int) changed.getSize());
        check(b.p->mapName() == "Stage" && ! b.p->mapModified() && c.p->mapName() == "Stage" && c.p->mapModified()
                  && allCymbalMidiText(*c.p) == allCymbalMidiText(*a.p),
              "state: the map's name and its \" *\" restored with the kit cymbals' MIDI (\"Stage\", \"Stage *\")");
        // the same sessions as written before this version: the map text without the kit cymbals
        const auto older = [](const juce::MemoryBlock& mb) {
            auto xml = juce::AudioProcessor::getXmlFromBinary(mb.getData(), (int) mb.getSize());
            if (auto* map = xml != nullptr ? xml->getChildByName("MidiMap") : nullptr)
                map->setAttribute("base", asVersion1(map->getStringAttribute("base")));
            juce::MemoryBlock out;
            if (xml != nullptr) juce::AudioProcessor::copyXmlToBinary(*xml, out);
            return out;
        };
        const auto oldClean = older(clean);
        Host d(sr, blk);
        d.p->setStateInformation(oldClean.getData(), (int) oldClean.getSize());
        // and one whose drums changed after its map was loaded: still " *"
        Host e0(sr, blk);
        e0.p->setStateInformation(oldClean.getData(), (int) oldClean.getSize());
        e0.p->setRowNote(snareHead, 40);
        juce::MemoryBlock drumsChanged;
        e0.p->getStateInformation(drumsChanged);
        const auto oldDrums = older(drumsChanged);
        Host e(sr, blk);
        e.p->setStateInformation(oldDrums.getData(), (int) oldDrums.getSize());
        check(d.p->mapName() == "Stage" && ! d.p->mapModified() && allCymbalMidiText(*d.p) == allCymbalMidiText(*b.p) && e.p->mapModified()
                  && e.p->mapName() == "Stage",
              "state: a session from before the kit cymbals were in the maps opens with the same name and \" *\" (its kit cymbals as saved)");
    }
    dir.deleteRecursively();
}

// ---- The kit cymbals' hits for the editor (docs/PLUGIN.md, "The cymbal hit events")
void cymbalHitChecks()
{
    gCymbalisLayout = true;
    std::cout << "Kit cymbals' hit events\n";
    const int blk = 256;
    Host h(44100, blk);
    h.p->clearHits();
    // the first row the crash plays
    int crashRow = 0;
    while (crashRow < kCymbalRows && ! cymbalis::rowPlays(h.p->getKitCymbalPreset(kAzCrash), crashRow)) ++crashRow;
    const int bowNote = h.p->getKitCymbalNote(kNova, kBow), crashNote = h.p->getKitCymbalNote(kAzCrash, crashRow);
    h.playMidi({ { 10, noteOn(kNova + 1, bowNote, 100) }, { 300, noteOn(kAzCrash + 1, crashNote, 64) } }, 2048, blk);
    std::vector<TympanisProcessor::CymbalHitEvent> got;
    TympanisProcessor::CymbalHitEvent e {};
    while (h.p->popCymbalHit(e)) got.push_back(e);
    TympanisProcessor::HitEvent he {};
    int drumHits = 0;
    while (h.p->popHit(he)) ++drumHits;
    const bool one = got.size() == 2 && got[0].kitCymbal == kNova && got[0].hit.slot == kBow && got[1].kitCymbal == kAzCrash
                     && got[1].hit.slot == crashRow && got[0].hit.velocity > got[1].hit.velocity && got[1].hit.velocity > 0.0f;
    check(one && drumHits == 0, "cymbal hits for the editor: one event per strike, with its kit cymbal and row (kit cymbal 1's BOW, kit cymbal 7's row "
                                    + juce::String(crashRow + 1) + "; " + juce::String((int) got.size()) + " events, " + juce::String(drumHits)
                                    + " drum events)");
    // a full FIFO drops events, never blocks: 100 strikes in one block, 64 kept; read, it takes new ones
    std::vector<std::pair<int64_t, juce::MidiMessage>> many;
    for (int i = 0; i < 100; ++i) many.push_back({ i, noteOn(kNova + 1, bowNote, 100) });
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    h.playMidi(many, blk, blk);
    const auto ms = juce::Time::getMillisecondCounterHiRes() - t0;
    int n = 0;
    while (h.p->popCymbalHit(e)) ++n;
    h.playMidi({ { 10, noteOn(kNova + 1, bowNote, 100) } }, blk, blk);
    const bool again = h.p->popCymbalHit(e) && e.kitCymbal == kNova && ! h.p->popCymbalHit(e);
    check(n == TympanisProcessor::cymbalHitFifoSize && again,
          "cymbal hits: a full FIFO keeps " + juce::String(TympanisProcessor::cymbalHitFifoSize) + " and drops the rest (" + juce::String(n)
              + "), then takes new ones; the block took " + juce::String(ms, 1) + " ms");
    // clearHits() drops them (the editor opening)
    h.playMidi({ { 10, noteOn(kNova + 1, bowNote, 100) } }, blk, blk);
    h.p->clearHits();
    check(! h.p->popCymbalHit(e), "cymbal hits: clearHits() drops the waiting ones");
}

// A click at a point of the editor's page (design units): mouse down and up on the component there.
bool clickAt(juce::Component& page, juce::Point<int> at)
{
    auto* b = page.getComponentAt(at);
    if (b == nullptr || b == &page) return false;
    const auto pos = b->getLocalPoint(&page, at).toFloat();
    const auto now = juce::Time::getCurrentTime();
    const juce::MouseEvent ev(juce::Desktop::getInstance().getMainMouseSource(), pos, juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier), 0.0f,
                              0.0f, 0.0f, 0.0f, 0.0f, b, b, now, pos, now, 1, false);
    b->mouseDown(ev);
    b->mouseUp(ev);
    return true;
}

// Every kit cymbal's whole setting but kit cymbal k's.
juce::String otherKitCymbalsText(TympanisProcessor& p, int k)
{
    juce::String t;
    for (int j = 0; j < kNumKitCymbals; ++j)
        if (j != k) t << kitCymbalText(p, j) << "\n";
    return t;
}

// ---- The CYMBAL tab (docs/UI.md, "CYMBAL"): the selected kit cymbal, its list, its controls, its hits
void cymbalTabChecks()
{
    gCymbalisLayout = true;
    std::cout << "The CYMBAL tab\n";
    using Content = tympanis::ui::Content;
    using KnobId = cymbalis::ui::CymbalPageModel::KnobId;
    cymbalis::ui::CymbalView::setOpenGLAllowed(false); // drawn without a context (no window here)
    {
        // the selected kit cymbal: 1 at first, never an empty one, kept with the session
        Host h(44100, 256);
        bool ok = h.p->selectedKitCymbal() == kNova;
        h.p->setSelectedKitCymbal(kEmptyKit);
        ok = ok && h.p->selectedKitCymbal() == kNova;
        h.p->setSelectedKitCymbal(-1);
        h.p->setSelectedKitCymbal(kNumKitCymbals);
        check(ok && h.p->selectedKitCymbal() == kNova, "the selected kit cymbal: kit cymbal 1 at first; an empty one or none is never selected");
        h.p->setSelectedKitCymbal(kHatKit);
        juce::MemoryBlock mb;
        h.p->getStateInformation(mb);
        Host b(44100, 256);
        b.p->setStateInformation(mb.getData(), (int) mb.getSize());
        check(b.p->selectedKitCymbal() == kHatKit, "the selected kit cymbal is saved and restored with the session (kit cymbal 9)");
        // a session from before it (no "cymbal" in Editor) opens on kit cymbal 1
        auto xml = juce::AudioProcessor::getXmlFromBinary(mb.getData(), (int) mb.getSize());
        auto root = juce::ValueTree::fromXml(*xml);
        auto ui = root.getChildWithName("Editor");
        const auto load = [&] {
            juce::MemoryBlock m;
            juce::AudioProcessor::copyXmlToBinary(*root.createXml(), m);
            b.p->setSelectedKitCymbal(kStine);
            b.p->setStateInformation(m.getData(), (int) m.getSize());
            return b.p->selectedKitCymbal();
        };
        ui.removeProperty("cymbal", nullptr);
        const bool before = ui.isValid() && load() == kNova;
        // one naming an empty kit cymbal, or none Modalis has: the first with a preset
        ui.setProperty("cymbal", kKitCymbals[(size_t) kEmptyKit].key, nullptr);
        const bool noEmpty = load() == kNova;
        ui.setProperty("cymbal", "cymbal99", nullptr);
        check(before && noEmpty && load() == kNova, "a session from before the CYMBAL tab opens on kit cymbal 1; one naming an empty or unknown kit cymbal too");
        // its preset taken away: the first kit cymbal with one
        h.p->setKitCymbalPreset(kHatKit, -1);
        const bool moved = h.p->selectedKitCymbal() == kNova;
        for (int k = 0; k < kNumKitCymbals; ++k) h.p->setKitCymbalPreset(k, -1);
        h.p->setKitCymbalPreset(kSwish, kSwish);
        check(moved && h.p->selectedKitCymbal() == kSwish, "its preset taken away, the first kit cymbal with a preset is selected");
    }
    {
        // Cymbalis #114 (pin 2857609): the editor opened on the KIT page builds no cymbal for the hidden
        // CYMBAL tab, not even with kit cymbals played there; shown, it builds the selected one's; each
        // preset's cymbal built once, however often it is shown again
        Host k(44100, 256);
        k.p->setEditorPage(Content::kitPage);
        std::unique_ptr<TympanisEditor> e(dynamic_cast<TympanisEditor*>(k.p->createEditor()));
        auto& kc = e->content();
        kc.refresh();
        auto& view = kc.cymbalTabForTest().page().cymbal();
        for (int kk : { kHatKit, kAzCrash, kStine, kNova })
        {
            k.playMidi({ { 10, noteOn(k.p->getKitCymbalChannel(kk), k.p->getKitCymbalNote(kk, kBow), 100) } }, 512, 256);
            kc.refresh();
        }
        const bool none = view.presetsBuilt() == 0 && k.p->selectedKitCymbal() == kNova;
        kc.showPage(Content::cymbalPage);
        kc.refresh();
        const bool one = view.presetsBuilt() == 1;
        for (int round = 0; round < 2; ++round)
            for (int kk : { kHatKit, kAzCrash, kStine, kNova })
            {
                kc.selectKitCymbal(kk);
                kc.refresh();
            }
        check(none && one && view.presetsBuilt() == 4,
              "the editor opened on the KIT page: the hidden CYMBAL tab builds no cymbal, kit cymbals played or not; shown, the selected one's; "
              "each preset's cymbal built once (" + juce::String(view.presetsBuilt()) + " for 4 presets shown twice)");
    }
    {
        // SETTINGS' MIDI MAP lists the kit cymbals (Kris, 2026-12-14): a row per kit cymbal on with a preset, a box per
        // row its preset plays, the hi-hat's pedal CC; the rows follow a preset chosen for a kit cymbal
        Host mm(44100, 256);
        mm.p->setEditorPage(Content::settingsPage);
        std::unique_ptr<TympanisEditor> e(dynamic_cast<TympanisEditor*>(mm.p->createEditor()));
        auto& mc = e->content();
        mc.refresh();
        size_t want = 0;
        for (int k = 0; k < kNumKitCymbals; ++k)
            if (mm.p->isKitCymbalOn(k) && mm.p->getKitCymbalPreset(k) >= 0)
            {
                const int pr = mm.p->getKitCymbalPreset(k);
                for (int s = 0; s < cymbalis::kNumSlots; ++s) want += cymbalis::rowPlays(pr, s) ? 1 : 0;
                want += cymbalis::kPresets[(size_t) pr].pedal ? 1 : 0;
                want += cymbalis::presetHasChoke(pr) ? 1 : 0;
            }
        auto cells = mc.cymGridCellsForTest();
        int pedals = 0, chokes = 0, chokesWanted = 0;
        for (const auto& [k, s] : cells)
        {
            pedals += s == -1 && k == kHatKit ? 1 : 0;
            chokes += s == -2 ? 1 : 0;
        }
        for (int k = 0; k < kNumKitCymbals; ++k)
            chokesWanted += mm.p->isKitCymbalOn(k) && mm.p->getKitCymbalPreset(k) >= 0 && cymbalis::presetHasChoke(mm.p->getKitCymbalPreset(k)) ? 1 : 0;
        check(cells.size() == want && want > 0 && pedals == 1 && chokes == chokesWanted && chokes == 5,
              "SETTINGS' MIDI MAP: a box for every row each kit cymbal's preset plays (" + juce::String((int) cells.size()) + "), the hi-hat's pedal CC one more, "
              "a CHOKE box on every preset with a CHOKE row (" + juce::String(chokes) + ": the default kit's five but the hats)");
        const int stack = cymbalPresetIndex("primal_stack");
        mm.p->setKitCymbalPreset(kNova, stack);
        mc.refresh();
        cells = mc.cymGridCellsForTest();
        int ride = 0;
        for (const auto& [k, s] : cells) ride += k == kNova ? 1 : 0;
        mm.p->setKitCymbalOn(kEmptyKit, false);
        mm.p->setKitCymbalOn(kStine, false);
        mc.refresh();
        int stine = 0;
        for (const auto& [k, s] : mc.cymGridCellsForTest()) stine += k == kStine ? 1 : 0;
        check(ride == 6 && stine == 0, "SETTINGS' MIDI MAP follows the kit cymbals: PRIMAL STACK chosen in kit cymbal 1's place gives its six rows; "
                                       "a kit cymbal switched off leaves the map");
    }
    Host h(44100, 256);
    h.p->setEditorPage(Content::cymbalPage);
    std::unique_ptr<TympanisEditor> ed(dynamic_cast<TympanisEditor*>(h.p->createEditor()));
    auto& c = ed->content();
    c.refresh();
    auto& tab = c.cymbalTabForTest();
    auto& page = tab.page();
    auto& m = tab.model();
    {
        const bool places = page.cymbal().getBounds() == juce::Rectangle<int>(400, 40, 780, 710)
                            && page.knobs().getBounds() == juce::Rectangle<int>(344, 760, 840, 224)
                            && page.rows().getBounds() == juce::Rectangle<int>(1192, 88, 344, 896)
                            && page.pedal().getBounds() == juce::Rectangle<int>(34, 661, 324, 125)
                            && page.jingles().getBounds() == juce::Rectangle<int>(19, 554, 312, 310)
                            && page.sizzle().getBounds() == juce::Rectangle<int>(19, 554, 312, 310);
        check(places, "the cymbal page's groups at Cymbalis's places (the cymbal at 400,40, the knob row 344,760, the rows 1192,88), the pedal at 34,661 "
                      "(Cymbalis's remote pedal, its ink on the left column's edge, centred between VELOCITY MAP and the logo), JINGLES and SIZZLE at 19,554");
        check(tab.kitCymbal() == kNova && page.isShown() && page.cymbal().isVisible() && page.rows().isVisible() && page.knobs().isVisible()
                  && ! page.pedal().isVisible() && m.presetIndex() == kNova,
              "the CYMBAL tab shows kit cymbal 1's page (the ride: no pedal)");
        c.selectKitCymbal(kHatKit);
        c.refresh();
        check(tab.kitCymbal() == kHatKit && h.p->selectedKitCymbal() == kHatKit && page.pedal().isVisible() && m.presetIndex() == cymbalPresetIndex("medium_thin_hihats_14"),
              "a kit cymbal selected: its page (the hi-hat's, with its pedal)");
        c.selectKitCymbal(kEmptyKit);
        check(tab.kitCymbal() == kHatKit, "an empty kit cymbal is never selected from the editor");
        c.showPage(Content::kitPage);
        check(! page.isShown() && ! page.cymbal().isVisible() && ! page.rows().isVisible() && ! page.knobs().isVisible() && ! page.pedal().isVisible(),
              "on another page the cymbal page's groups are hidden");
        c.showPage(Content::cymbalPage);
    }
    {
        // the VELOCITY MAP (Cymbalis's window, Cymbalis #123; Kris, 2026-12-17): VELOCITY MAP  > opens it over the cymbal, on
        // the CYMBAL tab only; it edits the selected kit cymbal's map for that kit cymbal's preset (its instrument keeps one per
        // preset), saved with its settings as Cymbalis saves its own (velmap_<id>, none when standard)
        c.selectKitCymbal(kNova);
        c.refresh();
        c.setCymbalMapOpen(true);
        const bool opens = c.cymbalMapOpen();
        c.showPage(Content::kitPage);
        const bool closes = ! c.cymbalMapOpen();
        c.setCymbalMapOpen(true);
        const bool onlyHere = ! c.cymbalMapOpen();
        c.showPage(Content::cymbalPage);
        check(opens && closes && onlyHere, "the CYMBAL tab's VELOCITY MAP  > opens Cymbalis's window; it closes with the page and opens on no other");
        const bool standard = m.velocityMap().isStandard() && h.p->getKitCymbalVelocityMap(kHatKit, kHatKit).isStandard();
        cymbalis::CymbalVelocityMap edited;
        edited.strength[1] = { { 1.0f, 20.0f }, { 64.0f, 90.0f }, { 127.0f, 127.0f } };   // the BOW row's (per row since Cymbalis #144)
        m.setVelocityMap(edited);
        const bool here = h.p->getKitCymbalVelocityMap(kNova, kNova) == edited && m.velocityMap() == edited
                          && h.p->getKitCymbalVelocityMap(kNova, kStine).isStandard() && h.p->getKitCymbalVelocityMap(1, kNova).isStandard();
        juce::MemoryBlock mb;
        h.p->getStateInformation(mb);
        Host b(44100, 256);
        b.p->setStateInformation(mb.getData(), (int) mb.getSize());
        const bool kept = b.p->getKitCymbalVelocityMap(kNova, kNova) == edited && b.p->getKitCymbalVelocityMap(kHatKit, kHatKit).isStandard();
        m.setVelocityMap({});
        juce::MemoryBlock mb2;
        h.p->getStateInformation(mb2);
        b.p->setStateInformation(mb2.getData(), (int) mb2.getSize());
        const bool back = b.p->getKitCymbalVelocityMap(kNova, kNova).isStandard() && ! mb2.toString().contains("velmap_");
        check(standard && here && kept && back, "a kit cymbal's VELOCITY MAP: standard by default; an edit is that kit cymbal's, for its preset only; "
                                                "the session keeps it, and a standard map saves nothing (velmap_) and loads back standard");
    }
    {
        // the DRUM box's list (mockup Modalis_DRUM_dropdown_groups, Kris 2026-12-10): the drums by kind,
        // SNARE DRUM, BASS DRUM, RACK TOM, FLOOR TOM, PERCUSSION (Kris, 2026-12-16); every line choosable, choosing that
        // drum. Past y 960 it scrolls (Kris, 2026-12-16): the default kit's is 631 tall, shown 554 (406 to 960)
        c.showPage(Content::drumPage);
        c.refresh();
        const std::vector<std::vector<const char*>> kinds { { "snare1", "snare4" }, { "kick1", "kick2" },
                                                            { "tom1", "tom2", "tom3", "tom4" }, { "tom5", "tom6" },
                                                            { "octo1", "octo2", "octo3", "octo4", "gong" } };
        std::vector<std::pair<int, int>> lines; // drum, ink
        int y = 0;
        size_t listed = 0;
        for (size_t g = 0; g < kinds.size(); ++g)
        {
            if (g > 0) y += 19;
            y += g == 0 ? 17 : 13;
            y += 28;
            for (const char* key : kinds[g]) { lines.push_back({ drumIndex(key), y }); y += 32; ++listed; }
            y -= 32;
        }
        const int listH = y + 26, shownH = std::min(listH, 960 - 406);
        bool shape = true, picks = true;
        juce::String bad;
        for (const auto& [d, ink] : lines)
        {
            clickAt(c, { 174, 373 }); // the DRUM box
            auto* list = c.popupForTest();
            const bool ok = list != nullptr && list->getBounds() == juce::Rectangle<int>(36, 406, 277, shownH);
            if (! ok) { bad << " not open or at " << (list != nullptr ? list->getBounds().toString() : juce::String("-")); shape = false; break; }
            const int off = c.popupScrollForTest(std::max(0, ink - shownH / 2)); // the line scrolled into view
            clickAt(c, { 120, 406 + ink - off + 5 });
            c.refresh();
            const bool chose = h.p->selectedDrum() == d && c.popupForTest() == nullptr;
            if (! chose) bad << " " << kDrums[(size_t) d].key;
            picks = picks && chose;
        }
        check(listed == kDrums.size() && listH == 631 && shownH == 554 && shape,
              "the DRUM box opens the drums by kind below it (36,406, 277 wide; 631 tall, shown to y 960 and scrolling): all "
                  + juce::String((int) kDrums.size()) + bad);
        check(picks, "each line of the DRUM list selects its drum and closes the list" + bad);
        c.showPage(Content::cymbalPage);
        c.refresh();
    }
    {
        // the CYMBAL box's list (mockup Modalis_CYMBAL_dropdown_all): every preset under its type's
        // header; the kit cymbal's own type choosable, each line choosing its own; the other types'
        // lines do nothing (like replaces like)
        // one column, past y 960 scrolling (Kris, 2026-12-16)
        std::vector<int> inkOf((size_t) cymbalis::kNumPresets, -1);
        int listH = 0;
        {
            int y = 0;
            bool first = true;
            for (int t = 0; t < (int) kCymbalTypes.size(); ++t)
            {
                bool any = false;
                for (int q = 0; q < cymbalis::kNumPresets; ++q) any = any || (int) cymbalType(q) == t;
                if (! any) continue;
                if (! first) y += 19;
                y += first ? 17 : 13;
                first = false;
                y += 28;
                for (int q = 0; q < cymbalis::kNumPresets; ++q)
                    if ((int) cymbalType(q) == t) { inkOf[(size_t) q] = y; y += 32; }
                y -= 32;
            }
            listH = y + 26;
        }
        const int shownH = std::min(listH, 960 - 406);
        int nOf[6] {};
        for (int q = 0; q < cymbalis::kNumPresets; ++q)
            ++nOf[(size_t) cymbalType(q)];
        const bool names = kCymbalTypes.size() == 6 && juce::String(kCymbalTypes[0].name) == "RIDE" && juce::String(kCymbalTypes[1].name) == "CRASH"
                           && juce::String(kCymbalTypes[2].name) == "HI HAT" && juce::String(kCymbalTypes[3].name) == "MULTI"
                           && juce::String(kCymbalTypes[4].name) == "CHINA" && juce::String(kCymbalTypes[5].name) == "SPLASH";
        check(names && nOf[0] == 7 && nOf[1] == 3 && nOf[2] == 2 && nOf[3] == 3 && nOf[4] == 2 && nOf[5] == 3
                  && cymbalType(cymbalPresetIndex("swish")) == CymbalType::china
                  && cymbalType(cymbalPresetIndex("heavy_earth_ride")) == CymbalType::ride
                  && cymbalType(cymbalPresetIndex("medium_turk_ride_21")) == CymbalType::ride
                  && cymbalType(cymbalPresetIndex("medium_turk_hihats_14")) == CymbalType::hiHats && cymbalType(cymbalPresetIndex("china_18_low")) == CymbalType::china
                  && cymbalType(cymbalPresetIndex("splash_10")) == CymbalType::splash && cymbalType(cymbalPresetIndex("splash_8")) == CymbalType::splash
                  && cymbalType(cymbalPresetIndex("splash_6")) == CymbalType::splash
                  && cymbalType(cymbalPresetIndex("primal_stack")) == CymbalType::multi && cymbalType(cymbalPresetIndex("chime_stack_9_6")) == CymbalType::multi
                  && cymbalType(cymbalPresetIndex("chime_stack_10_7")) == CymbalType::multi
                  && cymbalType(cymbalPresetIndex("thin_dark_crash_18")) == CymbalType::crash && listH == 819 && shownH == 554,
              "the types, in the singular (Kris, 2026-12-16): RIDE seven (20\" HEAVY EARTH RIDE since the pin at 438003d, 21\" MEDIUM TURK RIDE since 01a805a), "
              "CRASH three (18\" THIN DARK CRASH since Cymbalis #120), HI HAT two (14\" MEDIUM-THIN and 14\" MEDIUM TURK HI HATS since the pin at 01a805a), "
              "MULTI three (PRIMAL STACK and the two "
              "CHIME STACKS), CHINA two (the SWISH and 18\" CHINA LOW), SPLASH three; the list " + juce::String(listH) + " tall, shown to y 960 and scrolling");
        // every preset has its own type line, the type Cymbalis gives it (its categories, Cymbalis #122), by the same name: a
        // preset added in Cymbalis without its line here fails this at the pin move
        {
            bool lines = true, same = true;
            for (int q = 0; q < cymbalis::kNumPresets; ++q)
            {
                lines = lines && kPresetTypes[(size_t) q].preset != nullptr
                        && std::string_view(kPresetTypes[(size_t) q].preset) == cymbalis::kPresets[(size_t) q].id;
                same = same && (int) cymbalType(q) == (int) cymbalis::presetCategory(q)
                       && juce::String(kCymbalTypes[(size_t) cymbalType(q)].name) == cymbalis::categoryName(cymbalis::presetCategory(q));
            }
            check(lines && same, "every preset's type line in Cymbalis's preset order, its type and name as Cymbalis's category");
        }
        // the kit builder's SELECTED list (Kris, 2026-12-13): a stack takes a ride's or a crash's place, never the hats'; a china
        // or a splash anything's but the hats' (Kris, 2026-12-16)
        {
            bool ok = true;
            for (int a = 0; a < (int) kCymbalTypes.size(); ++a)
                for (int b = 0; b < (int) kCymbalTypes.size(); ++b)
                {
                    const auto from = (CymbalType) a, to = (CymbalType) b;
                    const auto never = [](CymbalType t) { return t == CymbalType::multi || t == CymbalType::china || t == CymbalType::splash; };
                    const bool want = ! ((from == CymbalType::hiHats && never(to)) || (never(from) && to == CymbalType::hiHats));
                    ok = ok && cymbalCanReplace(from, to) == want;
                }
            check(ok && cymbalCanReplace(CymbalType::ride, CymbalType::splash) && cymbalCanReplace(CymbalType::china, CymbalType::crash)
                      && cymbalCanReplace(CymbalType::splash, CymbalType::multi) && cymbalCanReplace(CymbalType::hiHats, CymbalType::ride)
                      && ! cymbalCanReplace(CymbalType::hiHats, CymbalType::china) && ! cymbalCanReplace(CymbalType::splash, CymbalType::hiHats),
                  "the builder: MULTI, CHINA and SPLASH take any cymbal's place and give it back, never the hats' (SELECTED's list)");
        }
        // the CYMBAL box's list since 2026-12-19 (Kris, mockup MOCK_CYMBAL_LIST): the kit's cymbals (on, with a preset)
        // under their type, in kit order, as the DRUM box's drums; a line shows its kit cymbal, nothing in the kit
        // changes. The kit cymbal added on the KIT page (here: switched on with a preset) is listed, one off is not.
        const auto kitText = [&] {
            juce::String t;
            for (int j = 0; j < kNumKitCymbals; ++j)
                t << kitCymbalText(*h.p, j) << "\n";
            return t;
        };
        const auto kitList = [&] (std::vector<int>& ink, std::vector<int>& order) {
            ink.assign((size_t) kNumKitCymbals, -1);
            order.clear();
            int y = 0;
            bool first = true;
            for (int t = 0; t < (int) kCymbalTypes.size(); ++t)
            {
                std::vector<int> ks;
                for (int j = 0; j < kNumKitCymbals; ++j)
                    if (const int pr = h.p->getKitCymbalPreset(j); h.p->isKitCymbalOn(j) && pr >= 0 && (int) cymbalType(pr) == t)
                        ks.push_back(j);
                if (ks.empty()) continue;
                if (! first) y += 19;
                y += first ? 17 : 13;
                first = false;
                y += 28;
                for (int j : ks) { ink[(size_t) j] = y; order.push_back(j); y += 32; }
                y -= 32;
            }
            return y + 26;
        };
        bool lists = true, shows = true, follows = true;
        juce::String bad;
        const auto pickAll = [&] (const char* tag) {
            std::vector<int> ink, order;
            const int kh = kitList(ink, order), sh = std::min(kh, 960 - 406);
            for (int j : order)
            {
                const auto before = kitText();
                clickAt(c, { 174, 373 }); // the CYMBAL box
                auto* list = c.popupForTest();
                const bool shape = list != nullptr && list->getBounds() == juce::Rectangle<int>(36, 406, 348, sh);
                if (! shape) { bad << " " << tag << (list != nullptr ? " at " + list->getBounds().toString() : juce::String(" not open")); lists = false; break; }
                const int off = c.popupScrollForTest(std::max(0, ink[(size_t) j] - sh / 2));
                clickAt(c, { 156, 406 + ink[(size_t) j] - off + 5 });
                c.refresh();
                const bool ok = h.p->selectedKitCymbal() == j && tab.kitCymbal() == j && c.popupForTest() == nullptr && kitText() == before;
                if (! ok) bad << " " << tag << " k" << j + 1;
                shows = shows && ok;
            }
            return order;
        };
        const auto shown = pickAll("default");
        bool listed = shown.size() >= 3;
        for (int k : { kNova, kAzCrash, kHatKit })
            listed = listed && std::find(shown.begin(), shown.end(), k) != shown.end();
        // a kit cymbal added (on, with a preset) is listed and shown; switched off, it is not
        {
            const bool wasOn = h.p->isKitCymbalOn(kSwish);
            h.p->setKitCymbalOn(kSwish, true);
            const auto withSwish = pickAll("added");
            follows = std::find(withSwish.begin(), withSwish.end(), kSwish) != withSwish.end() && withSwish.size() == shown.size() + 1;
            h.p->setKitCymbalOn(kSwish, false);
            c.selectKitCymbal(kNova);
            c.refresh();
            const auto without = pickAll("removed");
            follows = follows && std::find(without.begin(), without.end(), kSwish) == without.end() && without.size() == shown.size();
            h.p->setKitCymbalOn(kSwish, wasOn);
        }
        check(lists && listed, "the CYMBAL box opens the kit's cymbals below it by type (36,406, 348 wide), as the DRUM box its drums" + bad);
        check(shows, "each line shows its kit cymbal and closes the list; no kit cymbal's preset, notes or channel change" + bad);
        check(follows, "a kit cymbal switched on with a preset (added on the KIT page) is listed; switched off, it is not" + bad);
    }
    {
        // every control edits the selected kit cymbal only
        const int k = kSwish;
        h.p->setKitCymbalOn(k, true); // off in the default kit (no place there)
        c.selectKitCymbal(k);
        c.refresh();
        bool only = true;
        juce::String which;
        const auto step = [&](const char* what, const std::function<void()>& act) {
            const auto others = otherKitCymbalsText(*h.p, k), mine = kitCymbalText(*h.p, k);
            act();
            c.refresh();
            const bool good = others == otherKitCymbalsText(*h.p, k) && mine != kitCymbalText(*h.p, k);
            if (! good) which << " " << what;
            only = only && good;
        };
        const int sr = stickChoiceRow(h.p->getKitCymbalPreset(k));
        step("note", [&] { m.setSlotNote(kBow, 99); });
        step("learn", [&] {
            m.startMidiLearn(kBell);
            h.playMidi({ { 10, noteOn(h.p->getKitCymbalChannel(k), 98, 100) } }, 256, 256); // on its own channel
        });
        step("stick", [&] { m.setSlotStick(sr, m.slotStick(sr) == cymbalis::Stick::tip ? cymbalis::Stick::shoulder : cymbalis::Stick::tip); });
        step("pedal CC", [&] { m.setPedalCc(7); });
        for (auto knob : { KnobId::velocitySensitivity, KnobId::volume, KnobId::pan, KnobId::blendPosition1, KnobId::blendPosition2 })
            step("knob", [&] {
                auto& prm = m.knobParameter(knob);
                prm.setValueNotifyingHost(prm.getValue() > 0.5f ? 0.2f : 0.8f);
            });
        step("MIDI CHANNEL", [&] {
            clickAt(c, { 1440, 48 });
            if (auto* menu = c.popupForTest()) clickAt(c, menu->getBounds().getTopLeft() + juce::Point<int>(8 + 61 * 2 + 30, 8 + 40 * 2 + 20)); // 11
        });
        check(only && h.p->getKitCymbalChannel(k) == 11 && h.p->getKitCymbalNote(k, kBow) == 99 && h.p->getKitCymbalNote(k, kBell) == 98
                  && h.p->getKitCymbalPedalCc(k) == 7,
              "the tab's controls (a note, MIDI learn, a stick, the pedal CC, the five knobs, MIDI CHANNEL) edit the selected kit cymbal only" + which);
        // the knobs show the selected kit cymbal's values, and follow a new selection
        const float volK = h.p->getKitCymbalValue(k, CymbalValue::volumeDb);
        auto& vol = m.knobParameter(KnobId::volume);
        c.selectKitCymbal(kNova);
        c.refresh();
        const bool shows1 = std::abs(vol.convertFrom0to1(vol.getValue()) - h.p->getKitCymbalValue(kNova, CymbalValue::volumeDb)) < 1e-3f;
        c.selectKitCymbal(k);
        c.refresh();
        check(shows1 && std::abs(vol.convertFrom0to1(vol.getValue()) - volK) < 1e-3f && std::abs(volK) > 0.1f,
              "the knobs show the selected kit cymbal's values, and follow a new selection");
        check(h.p->getParameters().size() == 2, "the CYMBAL tab adds no host parameters (2)");
    }
    {
        // hits: the selected kit cymbal's to its page; on the KIT page a kit cymbal played is selected, never a drum
        c.selectKitCymbal(kNova);
        c.refresh();
        const int taken = tab.hitsTaken();
        h.playMidi({ { 10, noteOn(kNova + 1, h.p->getKitCymbalNote(kNova, kBow), 100) },
                     { 20, noteOn(kStine + 1, h.p->getKitCymbalNote(kStine, kBow), 100) },
                     { 30, noteOn(kNova + 1, h.p->getKitCymbalNote(kNova, kBell), 90) } },
                   512, 256);
        c.refresh();
        check(tab.hitsTaken() - taken == 2 && tab.kitCymbal() == kNova, "on the CYMBAL tab the selected kit cymbal's hits go to its page (2 of 3), another's don't");
        c.showPage(Content::kitPage);
        const int drum = h.p->selectedDrum();
        int crashRow = 0;
        while (crashRow < kCymbalRows && ! cymbalis::rowPlays(h.p->getKitCymbalPreset(kAzCrash), crashRow)) ++crashRow;
        h.playMidi({ { 10, noteOn(kAzCrash + 1, h.p->getKitCymbalNote(kAzCrash, crashRow), 100) } }, 512, 256);
        c.refresh();
        check(h.p->selectedKitCymbal() == kAzCrash && tab.kitCymbal() == kAzCrash && h.p->selectedDrum() == drum,
              "on the KIT page a kit cymbal played becomes the selected kit cymbal; the selected drum stays");
    }
}

// ---- The KIT page's cymbals (docs/UI.md, "The KIT page's cymbals"): the clearance check, what is
// drawn, selection by playing and clicking, a preset changed, the hats and their pedal
void kitCymbalChecks()
{
    {
        // + ADD gives back an off kit cymbal that kept the preset (Kris, 2026-12-14): the default kit's 22" SWISH is kit
        // cymbal 4, off; added, it is on, placed, drawn, on its own notes (General MIDI's china, 52), and plays there
        Host a(44100, 256);
        a.p->setEditorPage(tympanis::ui::Content::kitPage);
        std::unique_ptr<TympanisEditor> e(dynamic_cast<TympanisEditor*>(a.p->createEditor()));
        auto& ac = e->content();
        ac.refresh();
        const int edge = a.p->getKitCymbalNote(kSwish, kEdge), channel = a.p->getKitCymbalChannel(kSwish);
        ac.addCymbalForTest(cymbalPresetIndex("swish"));
        ac.refresh();
        for (int wait = 0; wait < 400 && a.p->kitCymbalInstrumentForTesting(kSwish).playingPreset() != cymbalPresetIndex("swish"); ++wait)
        {
            a.playMidi({}, 256, 256);   // the loader builds it off the audio thread
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        clearCymbalHits(a);
        a.playMidi({ { 10, noteOn(channel, edge, 100) } }, 2048, 256);
        int swishes = 0;
        for (int k = 0; k < kNumKitCymbals; ++k)
            swishes += a.p->isKitCymbalOn(k) && a.p->getKitCymbalPreset(k) == cymbalPresetIndex("swish") ? 1 : 0;
        const auto hits = cymbalHits(a, kSwish);
        check(a.p->isKitCymbalOn(kSwish) && swishes == 1 && a.p->kitCymbalPose(kSwish).placed && tympanis::ui::wire::positionOfKitCymbal(kSwish) >= 0
                  && edge >= 0 && a.p->getKitCymbalNote(kSwish, kEdge) == edge
                  && a.p->getKitCymbalChannel(kSwish) == channel && hits.size() == 1 && hits[0].slot == kEdge,
              "+ ADD SWISH on the default kit: kit cymbal 4 again (one SWISH), placed and drawn, on the notes it kept (General MIDI's china "
              "by default); its EDGE note plays it");
    }
    gCymbalisLayout = true;
    std::cout << "The KIT page's cymbals\n";
    {
        // The hats: the bottom cymbal, then the top one hiding it, then the clutch and rod over both in a layer of their
        // own, their solids hiding the top cymbal's lines too (as Cymbalis's view; until 2026-12-30 the top's showed
        // through the clutch); closed and open, both hi-hat presets
        namespace wire = tympanis::ui::wire;
        bool ok = true;
        juce::String bad;
        for (const char* id : { "medium_thin_hihats_14", "medium_turk_hihats_14" })
            for (const double op : { 0.0, 1.0 })
            {
                wire::KitCymbalWire w(wire::cymbalPositions()[0], cymbalPresetIndex(id), wire::kitCamera());
                wire::CymbalDrawing d;
                w.draw(nullptr, 0, 0.0, op, 0.0, d);
                const bool layers = w.hiHat() && d.hides.size() == 1 && ! d.segments.empty() && d.clears.size() == 1 && ! d.segments2.empty()
                                    && d.more.size() == 1 && d.more[0].clears.size() == cymbalis::ui::wire::hiHatHardware().solids.size()
                                    && d.more[0].segments.size() == cymbalis::ui::wire::hiHatHardware().lines.size();
                // a top cymbal line's end inside the clutch body's outline: under the clutch, not over it
                bool under = false;
                if (layers)
                {
                    const auto& body = d.more[0].clears[1];   // the clutch body (hiHatHardware's solids: felt, body, nut, rod)
                    const auto inside = [&body](wire::Pt q) {
                        bool in = false;
                        for (size_t a = 0, b = body.size() - 1; a < body.size(); b = a++)
                            if ((body[a].y > q.y) != (body[b].y > q.y)
                                && q.x < (body[b].x - body[a].x) * (q.y - body[a].y) / (body[b].y - body[a].y) + body[a].x)
                                in = ! in;
                        return in;
                    };
                    for (const auto& sg : d.segments2)
                        under = under || inside(sg.a) || inside(sg.b);
                }
                if (! layers || ! under) { ok = false; bad << " " << id << (op > 0 ? " open" : " closed"); }
            }
        check(ok, "the hats on the KIT page: the bottom cymbal, the top one hiding it, then the clutch and rod over both, their solids "
                  "hiding the top cymbal's lines behind them (both hi-hat presets, closed and open)" + bad);
    }
    {
        namespace wire = tympanis::ui::wire;
        // 20" 13" 9" PRIMAL STACK (Cymbalis #115): its four pieces drawn bottom up, each hiding the pieces under it,
        // the hardware on its bell; each row's hit on its own piece; its size its 20" china's
        const int stackPreset = cymbalPresetIndex("primal_stack");
        const auto& shape = *cymbalis::kPresets[(size_t) stackPreset].shape;
        wire::KitCymbalWire w(wire::cymbalPositions()[0], stackPreset, wire::kitCamera());
        wire::CymbalDrawing d;
        w.draw(nullptr, 0, 0.0, 0.0, 0.0, d);
        bool layers = d.more.size() == 4 && ! d.segments.empty() && ! d.segments2.empty() && d.clears.size() == 1;
        for (const auto& l : d.more) layers = layers && ! l.segments.empty() && ! l.clears.empty();
        check(w.stack() && ! w.hiHat() && d.hides.size() == 5 && layers && std::abs(wire::cymbalRadius(shape) - 11.0) < 1e-9,
              "PRIMAL STACK on the KIT page: the 22\" china (Cymbalis's drawing since the pin at 438003d), the 20\" china, both hats and the bell, "
              "each over the ones under it, the hardware last; 22\" across");
        {
            // its jingle rings (Cymbalis #134), as Cymbalis's page draws them: each switched on a layer of its own after its
            // piece (the 20" china's, the top hat's: every piece above the first then a layer too), its band and jingles
            // hiding what is under them (48 quads, ten jingles); off, the drawing as before; shaking, it moves
            wire::KitCymbalWire j(wire::cymbalPositions()[0], stackPreset, wire::kitCamera());
            const std::array<float, 10> rest {}, shaking { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 };
            j.setJingles({ true, true }, rest);
            wire::CymbalDrawing dj;
            const bool still = ! j.draw(nullptr, 0, 0.0, 0.0, 0.0, dj);
            int rings = 0;
            for (const auto& l : dj.more) rings += l.clears.size() == 58 ? 1 : 0;
            j.setJingles({ false, false }, rest);
            wire::CymbalDrawing doff;
            j.draw(nullptr, 0, 0.0, 0.0, 0.0, doff);
            j.setJingles({ true, false }, shaking);
            wire::CymbalDrawing dshake;
            const bool shakes = j.draw(nullptr, 0, 0.0, 0.0, 0.0, dshake);
            check(still && dj.more.size() == 7 && dj.segments2.empty() && rings == 2 && doff.more.size() == d.more.size()
                      && doff.segments.size() == d.segments.size() && dshake.more.size() == 6 && shakes,
                  "PRIMAL STACK's jingle rings on the KIT page: each on, a layer after its piece (the 20\" china's, the top hat's: "
                  + juce::String((int) dj.more.size()) + " layers), its band and jingles hiding what is under them; off, drawn as before; shaking, it moves");
        }
        bool pieces = true;
        for (int row = 0; row < 6; ++row)
            pieces = pieces && (int) w.makeHit(0.5, 1.0, false, false, 0.0, 0.5, row).piece == shape.stackRows[(size_t) row].piece;
        const auto edge = w.makeHit(0.0, 1.0, false, false, 0.0, 0.5, 1); // CHINA EDGE
        wire::CymbalDrawing hit;
        const bool moving = w.draw(&edge, 1, 100.0, 0.0, 0.0, hit);
        check(pieces && edge.piece == 3 && moving && hit.flashes.size() == 1,
              "PRIMAL STACK: each row strikes its own piece (CHINA on the china, HATS on the top hat, CHIME on the bell); a hit moves it and flashes");
        // the CHIME STACKS (Cymbalis #116): one piece under the top, yet a stack (its rows), never hats with a pedal
        bool chimes = true;
        juce::String chimesBad;
        for (const char* id : { "chime_stack_9_6", "chime_stack_10_7" })
        {
            const int cp = cymbalPresetIndex(id);
            const auto& cs = *cymbalis::kPresets[(size_t) cp].shape;
            wire::KitCymbalWire cw(wire::cymbalPositions()[1], cp, wire::kitCamera());
            wire::CymbalDrawing cd;
            cw.draw(nullptr, 0, 0.0, 0.0, 0.0, cd);
            bool rows = true;
            for (int row = 0; row < 4; ++row) rows = rows && (int) cw.makeHit(0.5, 1.0, false, false, 0.0, 0.5, row).piece == cs.stackRows[(size_t) row].piece;
            const bool ok = cw.stack() && ! cw.hiHat() && cd.hides.size() == 2 && ! cd.segments.empty() && ! cd.segments2.empty() && rows
                            && std::abs(wire::cymbalRadius(cs) - cs.lower[0]->R) < 1e-9;
            if (! ok) chimesBad << " " << id;
            chimes = chimes && ok;
        }
        check(chimes, "the CHIME STACKS on the KIT page: drawn as stacks (the larger chime, the smaller over it), not as hi-hats (no pedal); "
                      "each row on its chime; as wide as the larger chime" + chimesBad);
    }
    {
        // the drawing order (Kris, 2026-12-14, his Offset3 kits): a drum in front of a rack tom is drawn over it (a rack tom
        // was drawn as if 25" nearer, under the snare and floor tom in front of it); a bass drum under the toms resting on it
        using Content = tympanis::ui::Content;
        const auto drumOf = [](const char* key) { for (size_t i = 0; i < kDrums.size(); ++i) if (std::string(kDrums[i].key) == key) return (int) i; return -1; };
        const auto order = [](Host& h) {
            h.p->setEditorPage(Content::kitPage);
            std::unique_ptr<TympanisEditor> e(dynamic_cast<TympanisEditor*>(h.p->createEditor()));
            e->content().refresh();
            e->content().kitViewForTest().renderNow(1.0f);
            return e->content().kitViewForTest().drumDrawOrderForTest();
        };
        const auto before = [](const std::vector<int>& o, int a, int b) {
            const auto ia = std::find(o.begin(), o.end(), a), ib = std::find(o.begin(), o.end(), b);
            return ia != o.end() && ib != o.end() && ia < ib;
        };
        const int k1 = drumOf("kick1"), k2 = drumOf("kick2"), sn = drumOf("snare1"), t1 = drumOf("tom1"), t4 = drumOf("tom4"), f16 = drumOf("tom5");
        Host d(44100, 256);
        const auto o0 = order(d);
        bool kicks = true;
        for (const char* t : { "tom1", "tom2", "tom3", "tom4" })
            kicks = kicks && before(o0, k1, drumOf(t)) && before(o0, k2, drumOf(t));
        Host h(44100, 256);
        const auto pose = [](double x, double y, double z, double fwd, double side) { Pose p; p.placed = true; p.x = x; p.y = y; p.z = z; p.forward = fwd; p.sideways = side; return p; };
        h.p->setDrumPose(sn, pose(-3, -2.5, 30, 13, 3));     // 12.5" in front of the rack tom
        h.p->setDrumPose(t1, pose(-7, 10, 30.5, 24, 8));
        h.p->setDrumPose(t4, pose(23.5, -3.5, 29, 18, -8));
        h.p->setDrumPose(f16, pose(27, -16.5, 33, 9, -12));  // 13" in front of the rack tom
        const auto o1 = order(h);
        check(kicks && before(o1, t1, sn) && before(o1, t4, f16),
              "the drawing order: the default kit's rack toms over their bass drums; a snare 12.5\" and a floor tom 13\" in front of a rack tom drawn over it");
    }
    {
        // no perspective (Kris, 2026-12-14): the KIT page and BEHIND draw a piece at one scale wherever it stands; the side
        // views (LEFT, RIGHT) draw back / front across and height up at the ABOVE plan's scale, the same from either side
        // but mirrored, a piece's left / right not moving it
        namespace wire = tympanis::ui::wire;
        const auto kc = wire::kitCamera();
        const auto w = [&kc](double y) { const auto a = kc.project({ 0, y, 30 }), b = kc.project({ 10, y, 30 }); return b.x - a.x; };
        const auto r = wire::kitSideCamera(1), l = wire::kitSideCamera(-1);
        const auto pr = [](const wire::Camera& c, double x, double y, double z) { return c.project({ x, y, z }); };
        const auto r0 = pr(r, 0, 0, 0), r1 = pr(r, 40, 6, 6), l1 = pr(l, -40, 6, 6), l0 = pr(l, 0, 0, 0);
        const bool scale = std::abs(w(-40) - w(40)) < 1e-3;
        const bool side = std::abs((r1.x - r0.x) - 6 * 6.6) < 1e-3 && std::abs((r1.y - r0.y) + 6 * 6.6) < 1e-3
                          && std::abs((l1.x - l0.x) + 6 * 6.6) < 1e-3 && std::abs((l1.y - l0.y) + 6 * 6.6) < 1e-3;
        Host v(44100, 256);
        v.p->setEditorPage(tympanis::ui::Content::kitPage);
        std::unique_ptr<TympanisEditor> e(dynamic_cast<TympanisEditor*>(v.p->createEditor()));
        e->content().setEditingForTest(true, false, -1);
        const int left = e->content().kitViewForTest().sideView();
        e->content().setEditingForTest(true, false, 1);
        const int right = e->content().kitViewForTest().sideView();
        e->content().setEditingForTest(true, false, 0);
        const int behind = e->content().kitViewForTest().sideView();
        check(scale && side && left == -1 && right == 1 && behind == 0,
              "no perspective: a drum drawn as wide 40\" back as 40\" forward; LEFT and RIGHT draw 6\" back / front and 6\" of height as one 6\" square of "
              "the plan (39.6), mirrored, left / right not moving a piece; the edit mode's LEFT, RIGHT and BEHIND switch the view");
    }
    {
        // the gong drum and the octobans (Kris, 2026-12-14): the gong hides only its shell and its head ring on the KIT page
        // (its whole outline, 0.9" past the shell, darkened a band beside its head over the ride behind it, as the floor
        // toms' did before 2026-11-28); an open end facing the camera shows the inside, within the opening (the RIGHT
        // view's gong was a black hole below its arch)
        namespace wire = tympanis::ui::wire;
        const auto itemOf = [](const char* key) {
            for (size_t i = 0; i < kDrums.size(); ++i)
                if (std::string(kDrums[i].key) == key)
                    return wire::kitLayout()[(size_t) wire::kitItemForDrum((int) i)];
            return wire::kitLayout()[0];
        };
        bool within = true;
        int openSeen = 0, openShown = 0, insideOnly = 0;
        for (const char* key : { "gong", "octo1", "tom5" })
        {
            const auto item = itemOf(key);
            for (const auto& cam : { wire::kitCamera(), wire::kitEditCamera(), wire::kitSideCamera(1), wire::kitSideCamera(-1) })
            {
                const auto d = wire::drawDrum(item.spec, cam);
                // the gong: no more than 2 units (0.2" on the KIT page, 0.3" in the side views) past its lines (its old
                // outline reached 7 to 11)
                if (std::string(key) == "gong")
                    for (const auto& h : d.hides)
                        for (const auto& q : h)
                            within = within && q.x >= d.x0 - 2 && q.x <= d.x1 + 2 && q.y >= d.y0 - 2 && q.y <= d.y1 + 2;
                if (std::string(key) == "tom5")
                    insideOnly += d.inside.empty() && d.opening.empty() ? 0 : 1;
                else if (! d.opening.empty())
                {
                    ++openSeen;
                    openShown += d.inside.size() > 20 ? 1 : 0;
                }
            }
        }
        check(within && openSeen >= 2 && openShown == openSeen && insideOnly == 0,
              "the gong drum and the octobans: the gong hides on the KIT page no further than its lines; an open end facing the camera "
              "(the gong in RIGHT, the octobans in LEFT) shows its inside; a drum with two heads has none");
    }
    {
        // the kit area (Kris, 2026-12-14; to-do 4o: a piece dragged in BEHIND back past the throne froze the plugin): every
        // pose kept inside it, however it comes (KitMap.h's inKitArea)
        using Content = tympanis::ui::Content;
        Host h(44100, 256);
        const auto drumOf = [](const char* key) { for (size_t i = 0; i < kDrums.size(); ++i) if (std::string(kDrums[i].key) == key) return (int) i; return -1; };
        const int sn = drumOf("snare1");
        Pose far; far.placed = true; far.x = -500; far.y = -500; far.z = 500;
        h.p->setDrumPose(sn, far);
        const auto a = h.p->drumPose(sn);
        Pose bad; bad.placed = true; bad.x = std::nan(""); bad.y = std::numeric_limits<double>::infinity(); bad.z = 30; bad.turn = 999;
        h.p->setKitCymbalPose(kNova, bad);
        const auto c = h.p->kitCymbalPose(kNova);
        check(a.x == kKitXMin && a.y == kKitYMin && a.z == kKitZMax && c.x == 0.0 && c.y == 0.0 && c.z == 30 && c.turn == 180,
              "the kit area: a pose set past its edges is held at them (left, back at the plan's bottom edge, 96\" up); not a number (or infinite) is 0");
        // a cymbal's area is a drum's (ABOVE a true plan, Kris 2026-12-14): back to the plan's bottom edge at any height
        Pose swish; swish.placed = true; swish.x = 33; swish.y = -200; swish.z = 50;
        h.p->setKitCymbalPose(kSwish, swish);
        const auto sw = h.p->kitCymbalPose(kSwish);
        Pose low = swish; low.z = 10;
        h.p->setKitCymbalPose(kSwish, low);
        const auto lo = h.p->kitCymbalPose(kSwish);
        check(sw.y == kKitYMin && lo.y == kKitYMin, "the kit area: a cymbal 50\" up and one 10\" up both go back to the plan's bottom edge");
        // a kit file (or a session) with a pose outside: loaded inside
        Pose near; near.placed = true; near.y = -14; near.z = 25;
        h.p->setDrumPose(sn, near);
        const auto json = h.p->kitFileJson().replace("0.000 -14.000 25.000", "0.000 -300.000 25.000");
        Host g(44100, 256);
        const bool loaded = g.p->loadKitJson(json);
        check(loaded && g.p->drumPose(sn).y == kKitYMin, "the kit area: a kit file with a piece behind it loads with that piece on its edge (the plan's bottom edge)");
        // + ADD (Kris, 2026-12-16): two columns, the drums (262 wide: BASS DRUM, SNARE DRUM, RACK TOM, FLOOR TOM, PERCUSSION,
        // 823 tall) and the cymbals (348 wide, 691 tall), each cut at y 960 and scrolling, as the DRUM page's list
        {
            Host ad(44100, 256);
            ad.p->setEditorPage(Content::kitPage);
            std::unique_ptr<TympanisEditor> ae(dynamic_cast<TympanisEditor*>(ad.p->createEditor()));
            auto& ac = ae->content();
            ac.refresh();
            ac.setEditingForTest(true, false);
            ac.openAddMenuForTest();
            auto* panel = ac.popupForTest();
            check(panel != nullptr && panel->getBounds() == juce::Rectangle<int>(330, 376, 262 + 8 + 348, 960 - 376) && panel->getNumChildComponents() == 2,
                  "+ ADD: two columns, the drums and the cymbals, both to y 960 and scrolling (" + (panel != nullptr ? panel->getBounds().toString() : juce::String("not open")) + ")");
        }
        // dragging the whole kit toward the throne in the edit mode: it stops as one when the first piece reaches the edge
        Host d(44100, 256);
        d.p->setEditorPage(Content::kitPage);
        std::unique_ptr<TympanisEditor> e(dynamic_cast<TympanisEditor*>(d.p->createEditor()));
        auto& kc = e->content();
        kc.refresh();
        kc.setEditingForTest(true, false);
        kc.selectAllForTest();
        const auto before = kc.posesForTest();
        kc.editDragForTest(0, -500, 0, 0);
        kc.refresh();
        const auto after = kc.posesForTest();
        double minY = 1e9, shift = 1e9;
        bool same = before.size() == after.size();
        for (size_t i = 0; same && i < after.size(); ++i)
        {
            const double dy = after[i].second.y - before[i].second.y, dx = after[i].second.x - before[i].second.x;
            if (dy == 0 && dx == 0) continue;   // not in the selection (a kit cymbal not drawn, a pedal of no hats)
            minY = std::min(minY, after[i].second.y);
            if (shift > 1e8) shift = dy;
            // every piece by the same move (a drag puts each on the half inch: within 0.5")
            same = same && std::abs(dy - shift) <= 0.5 && std::abs(dx) <= 0.5;
        }
        check(same && shift < 0 && std::abs(minY - kKitYMin) <= 0.5,
              "the kit area: the whole kit dragged toward the throne stops as one (shape kept) when its first piece (the gong drum in the default kit) reaches the "
              "plan's bottom edge; moved " + juce::String(shift, 1) + "\"");
    }
    {
        // DRAWN SIZE (Kris, 2026-12-14): a piece drawn smaller or larger on the KIT page, its hits and head with it
        namespace wire = tympanis::ui::wire;
        Host h(44100, 256);
        const auto drumOf = [](const char* key) { for (size_t i = 0; i < kDrums.size(); ++i) if (std::string(kDrums[i].key) == key) return (int) i; return -1; };
        const int sn = drumOf("snare1");
        Pose p; p.placed = true; p.y = -14; p.z = 25; p.size = 0.8;
        h.p->setDrumPose(sn, p);
        Host g(44100, 256);
        g.p->loadKitJson(h.p->kitFileJson());
        Host o(44100, 256);
        o.p->loadKitJson(h.p->kitFileJson().replace("0.000 -14.000 25.000 0.000 0.000 0.000 0.800", "0.000 -14.000 25.000 0.000 0.000 0.000"));
        Pose big = p; big.size = 3.0;
        h.p->setDrumPose(sn, big);
        check(g.p->drumPose(sn).size == 0.8 && o.p->drumPose(sn).placed && o.p->drumPose(sn).size == 1.0 && h.p->drumPose(sn).size == kDrawnSizeMax,
              "DRAWN SIZE: saved with the pose (a kit file keeps 80 %); a pose from before it loads at 100 %; held to 50 .. 150 %");
        // a cymbal and a drum drawn at 80 %: 80 % across, their hits' flashes 80 % as far from their centres
        const auto cam = wire::kitCamera();
        const auto& pos = wire::cymbalPositions()[1];   // the 20" ride's place (not the hats)
        const int preset = h.p->getKitCymbalPreset(pos.kitCymbal);
        wire::KitCymbalWire full(pos, preset, cam), small(pos, preset, cam.scaledAbout(pos.centre, 0.8));
        wire::CymbalDrawing df, ds;
        const auto hf = full.makeHit(0.9, 1.0, false, false, 0.0, 0.5), hs = small.makeHit(0.9, 1.0, false, false, 0.0, 0.5);
        full.draw(&hf, 1, 50.0, 0.0, 0.0, df);
        small.draw(&hs, 1, 50.0, 0.0, 0.0, ds);
        const auto c0 = cam.project(pos.centre);
        const auto dist = [&](const wire::CymbalDrawing& d) { return d.flashes.empty() ? -1.0 : std::hypot(d.flashes[0].centre.x - c0.x, d.flashes[0].centre.y - c0.y); };
        const double wRatio = (ds.x1 - ds.x0) / (df.x1 - df.x0), fRatio = dist(ds) / dist(df);
        auto spec = wire::kitLayout()[(size_t) wire::kitItemForDrum(sn)].spec;
        const auto drumF = wire::drawDrum(spec, cam), drumS = wire::drawDrum(spec, cam.scaledAbout(spec.C, 0.8));
        std::vector<wire::Segment> segs;
        std::vector<wire::HeadMesh::Flash> ff, fs;
        const wire::Hit hit { 0.02, 1.0, 0.8, 0.5 };
        drumF.head.draw(&hit, 1, segs, ff);
        drumS.head.draw(&hit, 1, segs, fs);
        const auto cd = cam.project(spec.C);
        const auto fd = [&](const std::vector<wire::HeadMesh::Flash>& f) { return f.empty() ? -1.0 : std::hypot(f[0].centre.x - cd.x, f[0].centre.y - cd.y); };
        const double dw = (drumS.x1 - drumS.x0) / (drumF.x1 - drumF.x0), df2 = fd(fs) / fd(ff);
        check(std::abs(wRatio - 0.8) < 0.05 && std::abs(fRatio - 0.8) < 0.05 && std::abs(dw - 0.8) < 0.05 && std::abs(df2 - 0.8) < 0.05,
              "DRAWN SIZE: a cymbal and a drum drawn at 80 % are 80 % across, and their hits flash 80 % as far from their centres (cymbal "
              + juce::String(wRatio, 3) + ", " + juce::String(fRatio, 3) + "; drum " + juce::String(dw, 3) + ", " + juce::String(df2, 3) + ")");
    }
    namespace wire = tympanis::ui::wire;
    using Content = tympanis::ui::Content;
    cymbalis::ui::CymbalView::setOpenGLAllowed(false);
    const auto& positions = wire::cymbalPositions();
    const auto drumName = [](int d) { return d >= 0 ? juce::String(kDrums[(size_t) d].name) : juce::String("-"); };
    const auto inches = [](double x) { return juce::String(x, 2) + "\""; };
    {
        // every default cymbal at its position clears every drum, at rest and swung 10 degrees any way
        // (1" for the bell and bend; the drums' radius + 1.3" for hoops and lugs), and each other
        Host h(44100, 256);
        std::vector<int> preset;
        for (const auto& pos : positions) preset.push_back(h.p->getKitCymbalPreset(pos.kitCymbal));
        bool drums = true, pairs = true;
        juce::String bad;
        for (size_t i = 0; i < positions.size(); ++i)
        {
            const auto r = wire::clearanceFromDrums(positions[i], preset[i]);
            std::cout << "        " << positions[i].name << ", " << cymbalis::kPresets[(size_t) preset[i]].name << ": from the drums " << inches(r.rest)
                      << " at rest (" << drumName(r.nearestRest) << "), " << inches(r.swung) << " swung (" << drumName(r.nearestSwung) << ")\n";
            if (r.rest <= 0.0 || r.swung <= 0.0) bad << " " << positions[i].name;
            drums = drums && r.rest > 0.0 && r.swung > 0.0;
        }
        for (size_t i = 0; i < positions.size(); ++i)
            for (size_t j = i + 1; j < positions.size(); ++j)
            {
                const double d = wire::clearanceBetween(positions[i], preset[i], positions[j], preset[j]);
                std::cout << "        " << positions[i].name << " and " << positions[j].name << ": " << inches(d) << "\n";
                if (d <= 0.0) bad << " " << positions[i].name << "/" << positions[j].name;
                pairs = pairs && d > 0.0;
            }
        check(drums, "clearance: the six default cymbals clear every drum, at rest and swung 10 degrees" + bad);
        check(pairs, "clearance: the six default cymbals clear each other" + bad);
        // reported, not checked: every other preset of the same type at each position
        std::cout << "        every other preset of its type at each position (reported):\n";
        for (size_t i = 0; i < positions.size(); ++i)
            for (int q = 0; q < cymbalis::kNumPresets; ++q)
            {
                if (q == preset[i] || cymbalType(q) != cymbalType(preset[i])) continue;
                const auto r = wire::clearanceFromDrums(positions[i], q);
                double near = 1.0e9;
                juce::String nearName;
                for (size_t j = 0; j < positions.size(); ++j)
                    if (j != i)
                        if (const double d = wire::clearanceBetween(positions[i], q, positions[j], preset[j]); d < near)
                            near = d, nearName = positions[j].name;
                std::cout << "        " << (r.swung > 0.0 && near > 0.0 ? "clear " : "TOUCHES ") << positions[i].name << ", "
                          << cymbalis::kPresets[(size_t) q].name << ": from the drums " << inches(r.rest) << " at rest (" << drumName(r.nearestRest)
                          << "), " << inches(r.swung) << " swung (" << drumName(r.nearestSwung) << "); from the cymbals " << inches(near) << " ("
                          << nearName << ")\n";
            }
    }
    Host h(44100, 256);
    h.p->setEditorPage(Content::kitPage);
    std::unique_ptr<TympanisEditor> ed(dynamic_cast<TympanisEditor*>(h.p->createEditor()));
    auto& c = ed->content();
    c.refresh();
    auto& v = c.kitViewForTest();
    v.renderNow(1.0f);
    const auto drawnAsSet = [&] {
        for (int k = 0; k < kNumKitCymbals; ++k)
        {
            const int pr = h.p->isKitCymbalOn(k) ? h.p->getKitCymbalPreset(k) : -1;
            if (v.cymbalPresetDrawn(k) != (wire::positionOfKitCymbal(k) >= 0 ? pr : -1)) return false;
        }
        return true;
    };
    {
        bool places = true;
        for (int k : { 2, 3, 4, 9 }) places = places && wire::positionOfKitCymbal(k) < 0;
        for (int k : { 8, 0, 6, 7, 1, 5 }) places = places && wire::positionOfKitCymbal(k) >= 0;
        check(places && positions.size() == 6 && drawnAsSet() && v.cymbalPresetDrawn(kNova) == kNova && v.cymbalPresetDrawn(kHatKit) == presetIndexOf("medium_thin_hihats_14"),
              "the six positions draw kit cymbals 9, 1, 7, 8, 2 and 6 with their presets; kit cymbals 3, 4, 5 and 10 are not drawn");
    }
    {
        // played on the KIT page: a cymbal becomes the selected kit cymbal and SELECTED shows it, it moves;
        // a drum played after it: the selected drum, SELECTED shows the drum, the kit cymbal stays selected
        h.playMidi({ { 10, noteOn(kNova + 1, h.p->getKitCymbalNote(kNova, kBow), 100) } }, 512, 256);
        c.refresh();
        check(h.p->selectedKitCymbal() == kNova && c.kitShownCymbalForTest() == kNova && v.movingCymbals() == 1 && ! v.cymbalHighlighted(kNova),
              "a cymbal played on the KIT page: selected, SELECTED shows it, it moves (not highlighted, as a drum played)");
        // each position's kit cymbal played: selected, and the CYMBAL tab then shows it
        bool each = true;
        juce::String which;
        for (int k : { kHatKit, kNova, 6, 7, 1, 5 })
        {
            h.playMidi({ { 10, noteOn(h.p->getKitCymbalChannel(k), h.p->getKitCymbalNote(k, kBow), 100) } }, 512, 256);
            c.refresh();
            const bool one = h.p->selectedKitCymbal() == k && c.kitShownCymbalForTest() == k && c.cymbalTabForTest().kitCymbal() == k;
            if (! one) which << " " << k + 1;
            each = each && one;
        }
        check(each, "each KIT position's kit cymbal played is selected; the CYMBAL tab shows it" + which);
        h.playMidi({ { 10, noteOn(kNova + 1, h.p->getKitCymbalNote(kNova, kBow), 100) } }, 512, 256);
        c.refresh();
        int row = -1;
        for (size_t r = 0; r < kRows.size() && row < 0; ++r)
            if (juce::String(kDrums[(size_t) kRows[r].drum].key) == "tom2" && kRows[r].art == Art::Head) row = (int) r;
        h.play({ { 10, kRows[(size_t) row].defaultNote, 100 } }, 512, 256);
        c.refresh();
        check(row >= 0 && h.p->selectedDrum() == kRows[(size_t) row].drum && c.kitShownCymbalForTest() == -1 && h.p->selectedKitCymbal() == kNova,
              "a drum played after it: the selected drum, SELECTED shows the drum; the selected kit cymbal stays");
    }
    {
        // a click inside a cymbal's outline selects it: the CYMBAL tab's kit cymbal, SELECTED, highlighted
        bool ok = true;
        juce::String bad;
        for (int k : { kHatKit, kStine, 5, kAzCrash, 7, kNova })
        {
            const auto at = v.cymbalPoint(k).roundToInt();
            clickAt(c, at);
            c.refresh();
            const bool one = h.p->selectedKitCymbal() == k && c.kitShownCymbalForTest() == k && v.cymbalHighlighted(k);
            if (! one) bad << " " << k + 1 << " at " << at.toString();
            ok = ok && one;
        }
        c.selectDrum(h.p->selectedDrum());
        bool none = c.kitShownCymbalForTest() == -1;
        for (int k = 0; k < kNumKitCymbals; ++k) none = none && ! v.cymbalHighlighted(k);
        check(ok, "a click on a cymbal (inside its outline) selects it: the CYMBAL tab shows it, SELECTED shows it, highlighted" + bad);
        check(none, "a drum clicked after it: SELECTED shows the drum, no cymbal highlighted");
    }
    {
        // off, or no preset: not drawn; a preset changed (as the CYMBAL tab does): the new one at its place
        h.p->setKitCymbalOn(kAzCrash, false);
        c.refresh();
        v.renderNow(1.0f);
        const bool off = v.cymbalPresetDrawn(kAzCrash) == -1 && drawnAsSet();
        h.p->setKitCymbalOn(kAzCrash, true);
        h.p->setKitCymbalPreset(7, -1);
        c.refresh();
        v.renderNow(1.0f);
        const bool none = v.cymbalPresetDrawn(7) == -1 && v.cymbalPresetDrawn(kAzCrash) == presetIndexOf("azcrash") && drawnAsSet();
        h.p->setKitCymbalPreset(7, presetIndexOf("crash18"));
        check(off && none, "a kit cymbal off, or with no preset, is not drawn (the 16\" crash off, the 18\" with none)");
        const auto before = v.cymbalPoint(kStine);
        h.p->setKitCymbalPreset(kStine, presetIndexOf("raven")); // the 22" RAVEN in the 20" THIN FLAT RIDE's place
        c.refresh();
        v.renderNow(1.0f);
        const bool changed = v.cymbalPresetDrawn(kStine) == presetIndexOf("raven") && drawnAsSet() && v.cymbalPoint(kStine).getDistanceFrom(before) < 40.0f;
        h.p->setKitCymbalPreset(kStine, kStine);
        c.refresh();
        v.renderNow(1.0f);
        check(changed && v.cymbalPresetDrawn(kStine) == kStine, "a preset changed on the CYMBAL tab: its position draws the new one, at the same place");
    }
    {
        // the hats: the pedal's CC opens and closes them; the top cymbal and the pedal's toe follow
        // the smoothed opening; the hats off: neither they nor their pedal drawn
        const int ch = h.p->getKitCymbalChannel(kHatKit), cc = h.p->getKitCymbalPedalCc(kHatKit);
        bool follows = true;
        std::vector<float> seen;
        for (int value : { 127, 0, 64 })
        {
            h.playMidi({ { 0, controller(ch, cc, value) } }, 22050, 256);
            c.refresh();
            v.renderNow(1.0f);
            const float o = h.p->getKitCymbalPedalOpenness(kHatKit);
            follows = follows && std::abs(v.cymbalOpeningDrawn(kHatKit) - o) < 1.0e-3f && std::abs(v.hiHatPedalOpeningDrawn() - o) < 1.0e-3f;
            seen.push_back(o);
        }
        const auto [lo, hi] = std::minmax_element(seen.begin(), seen.end());
        check(follows && *hi - *lo > 0.9f, "the hats' top cymbal and their pedal follow the pedal's opening (CC 127, 0, 64: "
                                               + juce::String(seen[0], 2) + ", " + juce::String(seen[1], 2) + ", " + juce::String(seen[2], 2) + ")");
        h.p->setKitCymbalOn(kHatKit, false);
        c.refresh();
        v.renderNow(1.0f);
        check(v.hiHatPedalOpeningDrawn() < 0.0f && v.cymbalPresetDrawn(kHatKit) == -1, "the hats off: neither they nor their pedal are drawn");
        h.p->setKitCymbalOn(kHatKit, true);
    }
    {
        // the level of detail: at each of the editor's sizes from 960 x 640 at 1x to 1536 x 1024 on
        // Retina, every cymbal's kept rings and spokes about 2 device pixels apart or more, and as
        // many kept as that allows; the full mesh at 1536 x 1024 on Retina
        bool spaced = true, full = true;
        juce::String bad;
        for (const auto& pos : positions)
        {
            wire::KitCymbalWire w(pos, h.p->getKitCymbalPreset(pos.kitCymbal), wire::kitCamera());
            for (const double px : { 960.0 / 1536.0, 1104.0 / 1536.0, 1.0, 2.0 * 960.0 / 1536.0, 2.0 * 1104.0 / 1536.0, 2.0 })
            {
                w.setDetail(px);
                const auto fits = [&](double gap, int n) {
                    const bool apart = gap * n * px >= wire::kMeshMinGapPx - 1.0e-9;
                    const bool fewest = n == 1 || gap * (n - 1) * px < wire::kMeshMinGapPx;
                    return apart && fewest;
                };
                if (! fits(w.ringGap(), w.ringStride()) || ! fits(w.spokeGap(), w.spokeStride()))
                {
                    spaced = false;
                    bad << " " << pos.name << " at " << juce::String(px, 2);
                }
                if (px > 1.99 && (w.ringStride() != 1 || w.spokeStride() != 1)) full = false;
            }
        }
        check(spaced, "level of detail: at every size, 960 x 640 at 1x to 1536 x 1024 on Retina, each cymbal's rings and spokes kept about 2 device pixels apart or more, as many as that allows" + bad);
        check(full, "level of detail: the full mesh at 1536 x 1024 on Retina");
    }
    {
        // the moving drums and cymbals drawn at once on the drawing threads: the same frame as drawn
        // one after another on the message thread (every cymbal and four drums moving, at 2x)
        const auto drumOf = [](const char* key) {
            for (size_t d = 0; d < kDrums.size(); ++d)
                if (juce::String(kDrums[d].key) == key) return (int) d;
            return -1;
        };
        int moving = 0;
        const auto frameAt = [&](bool threads) {
            std::unique_ptr<TympanisEditor> e(dynamic_cast<TympanisEditor*>(h.p->createEditor()));
            e->content().refresh();
            auto& w = e->content().kitViewForTest();
            w.setClockForTest(1.0e6);
            w.setDrawingThreadsForTest(threads);
            w.renderNow(1.0f);
            w.strike(drumOf("kick1"), 1.0f, 0.3, 0.04, true, 0.0);
            w.strike(drumOf("snare1"), 0.9f, 0.2, 0.06, false, 0.1);
            w.strike(drumOf("tom1"), 0.8f, 0.4, 0.08, false, -0.2);
            w.strike(drumOf("floortom1"), 1.0f, 0.5, 0.1, false, 0.3);
            for (const auto& pos : positions)
                w.strikeCymbal(pos.kitCymbal, 0.0f, 1.0f, true, false, 0.05 + 0.02 * pos.kitCymbal, 0.5);
            w.renderNow(2.0f);
            moving = w.movingCymbals();
            return w.frameForTest().createCopy();
        };
        const auto a = frameAt(true), b = frameAt(false);
        int differ = 0;
        if (a.getBounds() == b.getBounds())
        {
            const juce::Image::BitmapData da(a, juce::Image::BitmapData::readOnly), db(b, juce::Image::BitmapData::readOnly);
            for (int y = 0; y < a.getHeight(); ++y)
                for (int x = 0; x < a.getWidth(); ++x)
                    differ += da.getPixelColour(x, y) != db.getPixelColour(x, y) ? 1 : 0;
        }
        check(a.isValid() && a.getBounds() == b.getBounds() && differ == 0 && moving == (int) positions.size(),
              "every cymbal and four drums moving, at 2x: the frame drawn on the drawing threads is the one drawn on one thread ("
                  + juce::String(differ) + " pixels differ)");
    }
    check(h.p->getParameters().size() == 2, "the KIT page's cymbals add no host parameters (2)");
}

// The headroom check (a group of its own, so it can run alone: checks --headroom)
void headroomChecks()
{
    // headroom (Kris, 2026-11-24; -2.5 dBFS since 2026-12-18, the big toms with less glide, Kris: "we are going to need
    // to do this anyways"): no row's full-velocity hit peaks above kHeadroomDb at the
    // default settings (4 hits a row, the model varies hit to hit; kRowTrims holds the 4 hot rows),
    // nor with every drum's Shell Resonance at 0.5, as heard in render 68 (kShellTrims follow it;
    // higher, as with Level up, the toms' heads can go over: Tom 1's to -1.4 dBFS at 1); the
    // piccolo's rows too (in the Snare's slot)
    constexpr double kHeadroomDb = -2.5;
    const double kHeadroom = std::pow(10.0, kHeadroomDb / 20.0);
    for (const float shellSet : { 0.0f, 0.5f })
    {
    double worst = 0;
    juce::String worstRow;
    std::ostringstream over;   // the rows at kHeadroomDb or over, with their peaks
    for (size_t r = 0; r < kRows.size(); ++r)
        for (const bool pic : { false, true })
        {
            const auto& info = kDrums[(size_t) kRows[r].drum];
            if (pic && std::string_view(info.key) != "snare1") continue;
            Host h(44100, 512);
            if (pic) piccoloInSnareSlot(h);
            if (shellSet > 0) h.set((juce::String(info.key) + "_shell").toRawUTF8(), shellSet);
            std::vector<std::tuple<int64_t, int, int>> ev;
            for (int i = 0; i < 4; ++i) ev.push_back({ (int64_t) i * 44100, kRows[r].defaultNote, 127 });
            const auto y = h.play(ev, 4 * 44100, 512);
            const double p = std::max(peak(y), peak(h.lastRight));
            const juce::String name = juce::String(kRows[r].name) + (pic ? " (Piccolo)" : "");
            if (p > worst) { worst = p; worstRow = name; }
            if (p >= kHeadroom) over << " " << kRows[r].id << (pic ? " piccolo " : " ") << juce::String(20 * std::log10(p), 1) << ";";
        }
    // the roto-toms' rows (not in the default kit: added, their notes given them)
    for (const char* type : { "roto6", "roto8", "roto10", "roto12", "roto14", "roto16" })
        for (const auto art : { tympanis::Art::Head, tympanis::Art::Rim })
        {
            Host h(44100, 512);
            const int d = h.p->addDrum(type);
            int row = -1;
            for (size_t rr = 0; rr < h.p->rows().size(); ++rr)
                if (h.p->rows()[rr].drum == d && h.p->rows()[rr].art == art) row = (int) rr;
            if (row < 0) continue;
            if (shellSet > 0) continue;   // no shell
            h.p->setRowNote(row, 70);
            const int hits = std::getenv("MODALIS_ROTO_HITS") != nullptr ? std::atoi(std::getenv("MODALIS_ROTO_HITS")) : 4;
            std::vector<std::tuple<int64_t, int, int>> ev;
            for (int i = 0; i < hits; ++i) ev.push_back({ (int64_t) i * 44100, 70, 127 });
            const auto y = h.play(ev, hits * 44100, 512);
            const double p = std::max(peak(y), peak(h.lastRight));
            const juce::String name = juce::String(h.p->drumInfo(d).name) + (art == tympanis::Art::Rim ? " Rim Shot" : "");
            if (std::getenv("MODALIS_ROTO_HITS") != nullptr) std::printf("        %s: %.2f dBFS\n", name.toRawUTF8(), 20 * std::log10(p));
            if (p > worst) { worst = p; worstRow = name; }
            if (p >= kHeadroom) over << " " << type << (art == tympanis::Art::Rim ? "_rim " : " ") << juce::String(20 * std::log10(p), 1) << ";";
        }
    // the kit builder's other added drums' rows (the 8" and 15" toms, the 12"-14" floor toms, the 24" kicks; Shell
    // Resonance too): the 8"'s and the floor toms' rim shots had no trims of their own (2027-01-01: up to +7 dBFS)
    for (const char* type : { "tom8", "tom15", "floor12", "floor13", "floor14", "kick3", "kick4" })
        for (const auto art : { tympanis::Art::Head, tympanis::Art::Rim, tympanis::Art::Side })
        {
            Host h(44100, 512);
            const int d = h.p->addDrum(type);
            int row = -1;
            for (size_t rr = 0; rr < h.p->rows().size(); ++rr)
                if (h.p->rows()[rr].drum == d && h.p->rows()[rr].art == art) row = (int) rr;
            if (row < 0) continue;
            const juce::String k(h.p->drumInfo(d).key);
            if (shellSet > 0 && h.p->parameter(k + "_shell") == nullptr) continue;
            if (shellSet > 0) h.set((k + "_shell").toRawUTF8(), (float) shellSet);
            h.p->setRowNote(row, 70);
            std::vector<std::tuple<int64_t, int, int>> ev;
            for (int i = 0; i < 4; ++i) ev.push_back({ (int64_t) i * 44100, 70, 127 });
            const auto y = h.play(ev, 4 * 44100, 512);
            const double p = std::max(peak(y), peak(h.lastRight));
            const char* an = art == tympanis::Art::Rim ? "_rim" : art == tympanis::Art::Side ? "_side" : "";
            const juce::String name = juce::String(h.p->drumInfo(d).name) + an;
            if (p > worst) { worst = p; worstRow = name; }
            if (p >= kHeadroom) over << " " << type << an << " " << juce::String(20 * std::log10(p), 1) << ";";
        }
    // the copper snare's rows (added; Shell Resonance too), at Tune 0 and at the ends of its range
    for (const float tune : { 0.0f, -4.0f, 4.0f })
        for (const auto art : { tympanis::Art::Head, tympanis::Art::Rim, tympanis::Art::Side })
        {
            Host h(44100, 512);
            const int d = h.p->addDrum("snarecu");
            int row = -1;
            for (size_t rr = 0; rr < h.p->rows().size(); ++rr)
                if (h.p->rows()[rr].drum == d && h.p->rows()[rr].art == art) row = (int) rr;
            if (row < 0) continue;
            const juce::String k(h.p->drumInfo(d).key);
            if (shellSet > 0) h.set((k + "_shell").toRawUTF8(), (float) shellSet);
            if (auto* tu = h.p->parameter(k + "_tune")) tu->setValueNotifyingHost(tu->convertTo0to1(tune));
            h.p->setRowNote(row, 70);
            const int hits = std::getenv("MODALIS_ROTO_HITS") != nullptr ? std::atoi(std::getenv("MODALIS_ROTO_HITS")) : 4;
            std::vector<std::tuple<int64_t, int, int>> ev;
            for (int i = 0; i < hits; ++i) ev.push_back({ (int64_t) i * 44100, 70, 127 });
            const auto y = h.play(ev, hits * 44100, 512);
            const double p = std::max(peak(y), peak(h.lastRight));
            const char* an = art == tympanis::Art::Rim ? "_rim" : art == tympanis::Art::Side ? "_side" : "";
            const juce::String name = "Copper Snare" + juce::String(an) + " (Tune " + juce::String(tune, 2) + ")";
            if (std::getenv("MODALIS_ROTO_HITS") != nullptr) std::printf("        %s: %.2f dBFS\n", name.toRawUTF8(), 20 * std::log10(p));
            if (p > worst) { worst = p; worstRow = name; }
            if (p >= kHeadroom) over << " snarecu" << an << " (" << juce::String(tune, 2) << ") " << juce::String(20 * std::log10(p), 1) << ";";
        }
    check(worst < kHeadroom, "headroom" + (shellSet > 0 ? ", Shell Resonance " + juce::String(shellSet, 1) : juce::String())
          + ": every row's velocity-127 hit peaks below " + juce::String(kHeadroomDb, 1) + " dBFS (loudest "
          + worstRow + ", " + juce::String(20 * std::log10(worst), 1) + " dBFS)" + (over.str().empty() ? juce::String() : ", over:" + juce::String(over.str())));
    }
    // the octobans 4 dB down at Level 0 (Kris, 2026-11-27): Level +4 dB plays them as before
    for (const char* key : { "octo1", "octo2", "octo3", "octo4" })
    {
        double trim = 0;
        for (const auto& t : kRowTrims)
            if (juce::String(t.row) == key) trim = t.db;
        check(std::abs(trim + 4.0) < 1e-9, juce::String(key) + " trimmed 4 dB");
    }
}

int runChecks()
{
    std::cout << "Processor checks\n";
    {
        Host h(44100, 256);
        check(h.p->isKitLoaded(), "baked kit loads" + (h.p->isKitLoaded() ? juce::String() : ": " + h.p->getLoadError()));
        check(h.p->getParameters().size() == 2 && h.p->drumSettingList().size() == 322,
              "2 host parameters (snare buzz, main volume); 322 drum settings, not the host's (15 x tune, lug detune, decay, size, shell resonance, level, pan, width, velocity sensitivity; 13 x strike position, hit variation; 10 x heads; 2 x beater height, beater; "
              "2 x snares on/off, wire tension; 7 x wood hoops (the Snare, the toms); 136 lug turns: the toms 6 or 8 a head and the Snare and the Popcorn Snare 8, "
              "both heads, the gong drum 8 and the octobans 4, one head): "
                  + juce::String(h.p->getParameters().size()) + ", " + juce::String((int) h.p->drumSettingList().size()));
        check(h.p->parameter("kick1_strike_pos") == nullptr && h.p->parameter("tom1_strike_pos") != nullptr,
              "no strike position on the bass drums");
        {
            // Beater Height (Kris, 2026-11-29): the bass drums only, -2 .. 0" (today's height, the
            // default); lowered, the beater lands nearer the centre: the kick's tone changes subtly
            auto* bh = h.p->parameter("kick1_beater_height");
            check(bh != nullptr && h.p->parameter("kick2_beater_height") != nullptr && h.p->parameter("tom1_beater_height") == nullptr
                      && std::abs(bh->convertFrom0to1(bh->getDefaultValue())) < 1e-6f && std::abs(bh->convertFrom0to1(0.0f) + 2.0f) < 1e-6f,
                  "Beater Height on the bass drums only: -2 .. 0\" (default 0)");
            auto kickAt = [](float height) {
                Host hh(44100, 256);
                hh.set("kick1_beater_height", height);
                hh.set("snare_buzz", 0.0f);
                return hh.play({ { 100, kRows[(size_t) rowIndex("kick1")].defaultNote, 110 } }, 44100, 256);
            };
            const auto y0 = kickAt(0.0f), y2 = kickAt(-2.0f);
            Host plain(44100, 256);
            plain.set("snare_buzz", 0.0f);
            const auto yd = plain.play({ { 100, kRows[(size_t) rowIndex("kick1")].defaultNote, 110 } }, 44100, 256);
            double e0 = 0, e2 = 0, ed = 0;
            for (size_t i = 0; i < y0.size(); ++i) { e0 += (double) y0[i] * y0[i]; e2 += (double) y2[i] * y2[i]; ed += (double) (y2[i] - y0[i]) * (y2[i] - y0[i]); }
            check(y0 == yd, "Beater Height at 0 plays the kick as before");
            check(y2 != y0 && std::abs(10 * std::log10(e2 / e0)) < 3.0,
                  "Beater Height 2\" lower changes Kick 1 subtly (level " + juce::String(10 * std::log10(e2 / e0), 2) + " dB, the difference "
                      + juce::String(10 * std::log10(ed / e0), 1) + " dB under it)");
        }
        {
            // Hit Variation (Kris, 2026-11-29): the snares and toms (not the bass drums), 0 .. 100 %,
            // default 25 % (the hardwired spread it replaced); only where each hit lands: round the
            // Strike Position toward the centre or rim, and round the head from the lugs
            int with = 0;
            for (const auto& d : kDrums)
                if (h.p->parameter(juce::String(d.key) + "_hit_variation") != nullptr) ++with;
            auto* hv = h.p->parameter("tom3_hit_variation");
            check(with == 13 && h.p->parameter("kick1_hit_variation") == nullptr && h.p->parameter("kick2_hit_variation") == nullptr
                      && hv != nullptr && std::abs(hv->convertFrom0to1(hv->getDefaultValue()) - 0.25f) < 1e-6f,
                  "Hit Variation on the 13 snares and toms, not the bass drums (default 25%)");
            // where 40 Tom 3 hits land (the editor's hit events carry it), Strike Position 0.35
            auto landed = [](float v, double& sdR, double& maxAngle, std::vector<float>* out = nullptr) {
                Host hh(44100, 256);
                hh.set("tom3_hit_variation", v);
                hh.set("tom3_lug_detune", 0.5f);
                hh.p->clearHits();
                std::vector<std::tuple<int64_t, int, int>> ev;
                for (int i = 0; i < 40; ++i) ev.push_back({ 100 + i * 2000, kRows[(size_t) rowIndex("tom3")].defaultNote, 100 });
                const auto y = hh.play(ev, 40 * 2000 + 2000, 256);
                if (out != nullptr) *out = y;
                TympanisProcessor::HitEvent e {};
                double s = 0, s2 = 0;
                int n = 0;
                maxAngle = 0;
                while (hh.p->popHit(e)) { s += e.rpos - 0.35; s2 += (double) (e.rpos - 0.35f) * (e.rpos - 0.35f); maxAngle = std::max(maxAngle, (double) std::abs(e.angle)); ++n; }
                sdR = n > 1 ? std::sqrt(s2 / n) : -1.0;
                return n;
            };
            double sd0, sd25, sd100, a0, a25, a100;
            std::vector<float> y0, y25, y100;
            const int n0 = landed(0.0f, sd0, a0, &y0), n25 = landed(0.25f, sd25, a25, &y25), n100 = landed(1.0f, sd100, a100, &y100);
            check(n0 == 40 && sd0 < 1e-6 && a0 < 1e-9, "Hit Variation 0%: every Tom 3 hit lands on its Strike Position, at the same angle");
            // the same draws each run (one seed), so the spreads scale exactly: 25 % is N(0, 0.015) round
            // the Strike Position as before; 100 % N(0, 0.3 / 6.5) on the 13" (about 0.3"), and round the
            // head 0.6 rad (the stick's own wander 0.15: Tom 3's Lug Detune turns its lugs since 2026-12-25, the old
            // character's wider wander, 0.15 + 0.45 x 0.5, off)
            check(n25 == 40 && sd25 > 0.008 && sd25 < 0.03 && a25 > 0.05 && a25 < 1.2,
                  "Hit Variation 25%: as before (radius spread " + juce::String(sd25, 4) + " over 40 hits, N(0, 0.015); angle up to " + juce::String(a25, 2) + " rad)");
            check(n100 == 40 && std::abs(sd100 / sd25 - (0.3 / 6.5) / 0.015) < 0.01 && std::abs(a100 / a25 - 0.6 / 0.15) < 0.01,
                  "Hit Variation 100%: radius spread " + juce::String(sd100 / sd25, 3) + "x 25%'s (0.3\" on the 13\": " + juce::String((0.3 / 6.5) / 0.015, 3)
                      + "x), angle " + juce::String(a100 / a25, 3) + "x");
            // the level: at the default 25 % as without it; at 100 % the scatter (about 0.3" on the 13") lands hits off the
            // Strike Position, where they are quieter on average (main, 2026-12-26: -2.3 dB with Lug Detune 0; until Lug Detune
            // turned the lugs, its old character's louder split overtones made up for it at 0.5: -0.2 dB)
            double e0 = 0, e25 = 0, e1 = 0;
            for (size_t i = 0; i < y0.size(); ++i) { e0 += (double) y0[i] * y0[i]; e25 += (double) y25[i] * y25[i]; e1 += (double) y100[i] * y100[i]; }
            check(y0 != y100 && std::abs(10 * std::log10(e25 / e0)) < 0.5 && std::abs(10 * std::log10(e1 / e0)) < 2.5,
                  "Hit Variation changes the hits, not the level (25 % " + juce::String(10 * std::log10(e25 / e0), 2) + " dB, 100 % "
                      + juce::String(10 * std::log10(e1 / e0), 2) + " dB)");
        }
        {
            // the VELOCITY MAP (Kris, 2026-12-06; plugin/VelocityMap.h): per drum, saved with the session,
            // no parameters; Rim Shots by Velocity's switch removed, its threshold in the map
            bool none = true;
            for (const auto& d : kDrums)
                none = none && h.p->parameter(juce::String(d.key) + "_rim_by_vel") == nullptr;
            bool standard = true;
            for (size_t d = 0; d < kDrums.size(); ++d)
                standard = standard && h.p->getVelocityMap((int) d).isStandard();
            check(none && standard, "velocity map: no Rim Shots by Velocity parameters; every drum's map standard by default");

            using tympanis::VelocityMap;
            const int sn = rowIndex("snare1"), snRim = rowIndex("snare1_rim");
            const int snDrum = kRows[(size_t) sn].drum;
            // plays one note on a fresh processor with the Snare's map set; the RIM SHOT / HEAD row it lit
            auto hit = [&](const char* row, int vel, const VelocityMap* m = nullptr, float velSens = 1.0f, int* gotRow = nullptr, float* landed = nullptr) {
                Host hh(44100, 256);
                if (m != nullptr) hh.p->setVelocityMap(snDrum, *m);
                hh.set("snare1_vel_sens", velSens);
                hh.set("snare1_hit_variation", 0.0f);
                hh.p->clearHits();
                auto y = hh.play({ { 100, kRows[(size_t) rowIndex(row)].defaultNote, vel } }, 22050, 256);
                TympanisProcessor::HitEvent e {};
                const bool got = hh.p->popHit(e);
                if (gotRow != nullptr) *gotRow = got ? e.row : -1;
                if (landed != nullptr) *landed = got ? e.rpos : -1.0f;
                return y;
            };
            // a map set and reset to standard plays exactly as one never set
            {
                VelocityMap m;
                m.strength = { { 1, 40 }, { 127, 127 } };
                Host a(44100, 256), b(44100, 256);
                a.p->setVelocityMap(snDrum, m);
                a.p->setVelocityMap(snDrum, VelocityMap {});
                for (auto* hh : { &a, &b }) hh->set("snare1_hit_variation", 0.0f);
                const std::vector<std::tuple<int64_t, int, int>> ev { { 100, kRows[(size_t) sn].defaultNote, 37 }, { 9000, kRows[(size_t) sn].defaultNote, 127 } };
                check(a.play(ev, 22050, 256) == b.play(ev, 22050, 256), "velocity map: set back to standard, the Snare plays bit for bit as before");
            }
            // the rim-shot threshold: a head note at it and up plays the rim shot at that velocity
            {
                VelocityMap m;
                m.rimFrom = 120;
                int r127 = -1, r120 = -1, r119 = -1, rOff = -1;
                const auto on127 = hit("snare1", 127, &m, 1.0f, &r127), rim127 = hit("snare1_rim", 127);
                const auto on120 = hit("snare1", 120, &m, 1.0f, &r120), rim120 = hit("snare1_rim", 120);
                const auto on119 = hit("snare1", 119, &m, 1.0f, &r119), head119 = hit("snare1", 119);
                const auto off127 = hit("snare1", 127, nullptr, 1.0f, &rOff);
                check(on127 == rim127 && on120 == rim120 && r127 == snRim && r120 == snRim,
                      "velocity map, rim shot from 120: the Snare's head note at 120 and 127 plays exactly its rim shot (the RIM SHOT row lights)");
                check(on119 == head119 && r119 == sn && off127 != rim127 && rOff == sn, "velocity map, rim shot from 120: 119 plays the head; off, 127 plays the head");
                m.rimFrom = 64;
                check(hit("snare1", 64, &m) == hit("snare1_rim", 64) && hit("snare1", 63, &m) == hit("snare1", 63),
                      "velocity map: the threshold moves (from 64: 64 the rim shot, 63 the head)");
                m.rimFrom = 120;
                check(hit("snare1", 124, &m, 0.5f) == hit("snare1_rim", 124, nullptr, 0.5f),
                      "velocity map: the threshold reads the note's velocity, before Velocity Sensitivity");
            }
            // the editor's hit events carry the note's own velocity (the window lights it there), with
            // the velocity played after the curve, and the rim shot's row from the threshold
            {
                VelocityMap m;
                m.strength = { { 1, 1 }, { 64, 100 }, { 127, 127 } };
                m.rimFrom = 120;
                Host hh(44100, 256);
                hh.p->setVelocityMap(snDrum, m);
                hh.p->clearHits();
                const int note = kRows[(size_t) sn].defaultNote;
                hh.play({ { 100, note, 64 }, { 2000, note, 124 } }, 4000, 256);
                TympanisProcessor::HitEvent e1 {}, e2 {};
                const bool ok = hh.p->popHit(e1) && hh.p->popHit(e2) && e1.velocityIn == 64 && std::abs(e1.velocity * 127.0f - 100.0f) < 1e-3f
                                && e1.row == sn && e2.velocityIn == 124 && e2.row == snRim;
                check(ok, "velocity map: the editor's hit events carry the note's velocity (64, played as 100; 124, the rim shot's row)");
            }
            // the strength curve: the velocity struck with, then Velocity Sensitivity on it
            {
                VelocityMap m;
                m.strength = { { 1, 1 }, { 64, 100 }, { 127, 127 } };
                check(hit("snare1", 64, &m) == hit("snare1", 100) && hit("snare1", 127, &m) == hit("snare1", 127),
                      "velocity map, strength: a point at 64 -> 100 plays velocity 64 exactly as a note at 100; 127 as played");
                check(hit("snare1", 64, &m, 0.5f) == hit("snare1", 100, nullptr, 0.5f),
                      "velocity map, strength: Velocity Sensitivity shapes the curve's velocity as it shapes a note's");
                VelocityMap lift;
                lift.strength = { { 1, 48 }, { 127, 127 } };
                const auto soft = hit("snare1", 20), lifted = hit("snare1", 20, &lift);
                double e0 = 0, e1 = 0;
                for (size_t i = 0; i < soft.size(); ++i) { e0 += (double) soft[i] * soft[i]; e1 += (double) lifted[i] * lifted[i]; }
                check(10 * std::log10(e1 / e0) > 3.0, "velocity map, strength: soft notes lifted play louder (velocity 20: +" + juce::String(10 * std::log10(e1 / e0), 1) + " dB)");
            }
            // the strike curve: where the stick lands, the Strike Position knob (0.35) moving the whole curve
            {
                VelocityMap m;
                m.strike = { { 1, 0.45f }, { 64, 0.0f }, { 127, -0.25f } };
                float lSoft = -1, lMid = -1, lHard = -1, lStd = -1;
                hit("snare1", 1, &m, 1.0f, nullptr, &lSoft);
                hit("snare1", 64, &m, 1.0f, nullptr, &lMid);
                hit("snare1", 127, &m, 1.0f, nullptr, &lHard);
                hit("snare1", 64, nullptr, 1.0f, nullptr, &lStd);
                check(std::abs(lSoft - 0.80f) < 1e-5f && std::abs(lMid - 0.35f) < 1e-6f && std::abs(lHard - 0.10f) < 1e-5f && std::abs(lStd - 0.35f) < 1e-6f,
                      "velocity map, strike: velocity 1 lands at 0.80 (near the edge), 64 at the knob's 0.35, 127 at 0.10 (" + juce::String(lSoft, 3) + ", "
                          + juce::String(lMid, 3) + ", " + juce::String(lHard, 3) + ")");
                // the knob moves the whole curve; past the edge it stops there
                Host hh(44100, 256);
                hh.p->setVelocityMap(snDrum, m);
                hh.set("snare1_hit_variation", 0.0f);
                hh.set("snare1_strike_pos", 0.65f);
                hh.p->clearHits();
                const int note = kRows[(size_t) sn].defaultNote;
                hh.play({ { 100, note, 1 }, { 4000, note, 127 } }, 8000, 256);
                TympanisProcessor::HitEvent e1 {}, e2 {};
                const bool g1 = hh.p->popHit(e1), g2 = hh.p->popHit(e2);
                // and a curve set back to flat lands on the knob again
                hh.p->setVelocityMap(snDrum, VelocityMap {});
                hh.p->clearHits();
                hh.play({ { 100, note, 1 } }, 4000, 256);
                TympanisProcessor::HitEvent e3 {};
                const bool g3 = hh.p->popHit(e3);
                check(g1 && g2 && g3 && std::abs(e1.rpos - 0.95f) < 1e-6f && std::abs(e2.rpos - 0.40f) < 1e-5f && std::abs(e3.rpos - 0.65f) < 1e-6f,
                      "velocity map, strike: the knob at 0.65 moves the curve (127 at 0.40), velocity 1 stops at the edge (0.95); flat again, the knob's 0.65");
                const auto hard = hit("snare1", 127, &m), hardStd = hit("snare1", 127);
                check(hard != hardStd, "velocity map, strike: the hit sounds different where it lands");
                // a rim shot from the threshold follows the strike curve as a rim shot follows the knob
                // (the rim articulation's strike gains): curve +0.3 on the knob's 0.35 = the knob at 0.65
                VelocityMap rm;
                rm.strike = { { 1, 0.3f }, { 127, 0.3f } };
                rm.rimFrom = 100;
                VelocityMap rimOnly;
                rimOnly.rimFrom = 100;
                const auto viaMap = hit("snare1", 120, &rm), plainRim = hit("snare1", 120, &rimOnly);
                Host hk(44100, 256);
                hk.set("snare1_strike_pos", 0.65f);
                hk.set("snare1_hit_variation", 0.0f);
                const auto viaKnob = hk.play({ { 100, kRows[(size_t) snRim].defaultNote, 120 } }, 22050, 256);
                double ed = 0, er = 0;
                for (size_t i = 0; i < viaKnob.size(); ++i) { ed += ((double) viaMap[i] - viaKnob[i]) * ((double) viaMap[i] - viaKnob[i]); er += (double) viaKnob[i] * viaKnob[i]; }
                check(viaMap != plainRim && 10 * std::log10(ed / er + 1e-30) < -80.0,
                      "velocity map, strike: a rim shot from the threshold follows the curve as the rim shot follows the knob (curve +0.3 = knob 0.65: "
                          + juce::String(10 * std::log10(ed / er + 1e-30), 0) + " dB apart)");
            }
            // drums without: the bass drums take no strike curve, drums without a rim shot no threshold
            {
                VelocityMap m;
                m.strike = { { 1, 0.3f }, { 127, 0.3f } };
                m.rimFrom = 100;
                Host hh(44100, 256);
                hh.p->setVelocityMap(rowDrum("kick1"), m);
                hh.p->setVelocityMap(rowDrum("gong"), m);
                const auto k = hh.p->getVelocityMap(rowDrum("kick1")), gd = hh.p->getVelocityMap(rowDrum("gong"));
                check(k.strikeIsFlat() && k.rimFrom == 0 && ! gd.strikeIsFlat() && gd.rimFrom == 0,
                      "velocity map: no strike curve on the bass drums; no rim-shot threshold where there is no rim shot (the gong drum)");
            }
            // tidied: points sorted, whole velocities, one per velocity, the ends at 1 and 127, values in range
            {
                VelocityMap m;
                m.strength = { { 90.4f, 200 }, { 30, 10 }, { 30, 20 } };
                m.strike = { { 50, -3 } };
                m.rimFrom = 300;
                Host hh(44100, 256);
                hh.p->setVelocityMap(snDrum, m);
                const auto t = hh.p->getVelocityMap(snDrum);
                const bool ok = t.strength.size() == 4 && tympanis::sameValue(t.strength[0].x, 1) && tympanis::sameValue(t.strength[1].x, 30)
                                && tympanis::sameValue(t.strength[1].y, 10) && tympanis::sameValue(t.strength[2].x, 90) && tympanis::sameValue(t.strength[2].y, 127)
                                && tympanis::sameValue(t.strength[3].x, 127) && t.strike.size() == 3 && tympanis::sameValue(t.strike[1].y, -VelocityMap::kStrikeMax)
                                && t.rimFrom == 127;
                check(ok, "velocity map: a map is tidied (sorted, whole velocities, one point per velocity, ends at 1 and 127, in range)");
            }
            // saved with the session; a standard map writes nothing; a session from before with Rim Shots
            // by Velocity on opens with the rim shot from 120
            {
                VelocityMap m;
                m.strength = { { 1, 48 }, { 64, 92 }, { 127, 127 } };
                m.strike = { { 1, 0.45f }, { 38, 0.37f }, { 88, -0.19f }, { 127, -0.23f } };
                m.rimFrom = 112;
                Host sa(44100, 256), sb(44100, 256);
                sa.p->setVelocityMap(snDrum, m);
                juce::MemoryBlock mb;
                sa.p->getStateInformation(mb);
                sb.p->setStateInformation(mb.getData(), (int) mb.getSize());
                auto xml = juce::AudioProcessor::getXmlFromBinary(mb.getData(), (int) mb.getSize());
                const auto* maps = xml != nullptr ? xml->getChildByName("VelocityMaps") : nullptr;
                check(sb.p->getVelocityMap(snDrum) == sa.p->getVelocityMap(snDrum) && maps != nullptr && maps->getNumChildElements() == 1,
                      "velocity map: saved and restored with the session (only the drums whose map is not standard written)");
                const int note = kRows[(size_t) sn].defaultNote;
                const std::vector<std::tuple<int64_t, int, int>> ev { { 100, note, 20 }, { 6000, note, 70 }, { 12000, note, 118 } };
                for (auto* hh : { &sa, &sb }) hh->set("snare1_hit_variation", 0.0f);
                {
                    const auto ya = sa.play(ev, 22050, 256), yb = sb.play(ev, 22050, 256);
                    check(ya == yb, "velocity map: the restored map plays the same");
                    if (ya != yb) reportDifference(*sa.p, *sb.p, ya, yb);
                }
                // a session without maps puts every map back to standard
                Host sc(44100, 256);
                juce::MemoryBlock plain;
                sc.p->getStateInformation(plain);
                sb.p->setStateInformation(plain.getData(), (int) plain.getSize());
                check(sb.p->getVelocityMap(snDrum).isStandard(), "velocity map: a session without one opens standard");
                // before the map: Rim Shots by Velocity saved on (the Snare) and off (Tom 3)
                auto old = juce::AudioProcessor::getXmlFromBinary(plain.getData(), (int) plain.getSize());
                if (old != nullptr)
                    if (auto* prms = old->getChildByName("TympanisParams"))
                    {
                        auto* a = prms->createNewChildElement("PARAM");
                        a->setAttribute("id", "snare1_rim_by_vel");
                        a->setAttribute("value", 1.0);
                        auto* b2 = prms->createNewChildElement("PARAM");
                        b2->setAttribute("id", "tom3_rim_by_vel");
                        b2->setAttribute("value", 0.0);
                    }
                juce::MemoryBlock ob;
                if (old != nullptr) juce::AudioProcessor::copyXmlToBinary(*old, ob);
                Host sd(44100, 256);
                sd.p->setStateInformation(ob.getData(), (int) ob.getSize());
                juce::MemoryBlock resaved;
                sd.p->getStateInformation(resaved);
                check(sd.p->getVelocityMap(snDrum).rimFrom == 120 && sd.p->getVelocityMap(rowDrum("tom3")).rimFrom == 0
                          && ! resaved.toString().contains("rim_by_vel") && sd.p->getParameters().size() == 2,
                      "velocity map: a session saved with Rim Shots by Velocity on opens with the rim shot from 120 (off: off); the old setting is not saved again");
            }
        }
        check(h.p->getMidiChannel() == kDefaultMidiChannel, "default MIDI channel " + juce::String(kDefaultMidiChannel));
        {
            // Size is the shell's depth: -4 .. +2" in 1" steps (Kris, 2026-11-25)
            auto* t3 = h.p->parameter("tom3_size");
            const auto r = t3->getNormalisableRange();
            check(std::abs(t3->convertFrom0to1(t3->getDefaultValue()) - 10.0f) < 1e-3f && std::abs(r.start - 6.0f) < 1e-3f
                      && std::abs(r.end - 12.0f) < 1e-3f && std::abs(r.interval - 1.0f) < 1e-3f,
                  "Tom 3 Size is its shell depth: 10\" (6\" .. 12\", 1\" steps)");
            auto* t1 = h.p->parameter("tom1_size");
            const auto r1 = t1->getNormalisableRange();
            check(std::abs(t1->convertFrom0to1(t1->getDefaultValue()) - 10.0f) < 1e-3f && std::abs(r1.start - 6.0f) < 1e-3f
                      && std::abs(r1.end - 12.0f) < 1e-3f,
                  "Tom 1 Size: 10\" x 10\" (6\" .. 12\")");
            // the floor toms only go shallower (Kris, 2026-11-28): 16" down to 8" (Kris, 2026-12-06; 10" before)
            for (const char* ft : { "tom5_size", "tom6_size" })
            {
                auto* f = h.p->parameter(ft);
                const auto r = dynamic_cast<juce::RangedAudioParameter*>(f)->getNormalisableRange();
                check(std::abs(f->convertFrom0to1(f->getDefaultValue()) - 16.0f) < 1e-3f && juce::exactlyEqual(r.start, 8.0f) && juce::exactlyEqual(r.end, 16.0f),
                      juce::String(ft) + ": 16\" deep, 8\" .. 16\" (shallower only)");
            }
            {
                // and shallower rings higher, on down to 8" (the enclosed air: Drum::setDepth)
                auto f0At = [](float depth) {
                    Host hh(48000, 256);
                    hh.set("tom5_size", depth);
                    auto y = hh.play({ { 100, kRows[(size_t) rowIndex("tom5")].defaultNote, 100 } }, 48000, 256);
                    return mainPeakHz(y, 48000, 50.0, 200.0);
                };
                const double f16 = f0At(16), f10 = f0At(10), f8 = f0At(8);
                check(f8 > f10 && f10 > f16, "Floor Tom 1 at 8\" rings higher than at 10\" and 16\" (" + juce::String(f8, 1) + " / " + juce::String(f10, 1) + " / "
                                                 + juce::String(f16, 1) + " Hz)");
            }
            {
                // the bass drums' Size: the head's diameter, 22" (the default) or 18" (Kris, 2026-12-06)
                bool ok = true;
                for (const char* k : { "kick1_size", "kick2_size" })
                {
                    auto* p = h.p->parameter(k);
                    ok = ok && dynamic_cast<juce::AudioParameterBool*>(p) != nullptr && p->getDefaultValue() < 0.5f
                         && p->getText(0.0f, 16) == "22\"" && p->getText(1.0f, 16) == "18\"";
                }
                check(ok, "the bass drums' Size: a switch, 22\" (default) / 18\"");
                // at 18": every mode x 22/18 and the fundamental's group 3 % more (less air loading), the 18" depth kept
                auto kick = [](bool small, float shell = 0.0f, bool back = false) {
                    Host hh(48000, 256);
                    hh.set("kick1_size", small ? 1.0f : 0.0f);
                    hh.set("kick1_shell", shell);
                    if (back) { hh.play({}, 512, 256); hh.set("kick1_size", 0.0f); }
                    return hh.play({ { 100, kRows[(size_t) rowIndex("kick1")].defaultNote, 100 } }, 48000, 256);
                };
                const auto k22 = kick(false), k18 = kick(true), kBack = kick(true, 0.0f, true);
                const double f22 = mainPeakHz(k22, 48000, 25.0, 120.0), f18 = mainPeakHz(k18, 48000, 25.0, 120.0);
                check(std::abs(f18 / f22 - 22.0 / 18.0 * 1.03 * 0.99) < 0.03,
                      "Kick 1 at 18\": the fundamental " + juce::String(f22, 1) + " -> " + juce::String(f18, 1) + " Hz (x " + juce::String(f18 / f22, 3)
                          + "; 22/18 x 1.03 air loading x 0.99 the 18\" depth)");
                check(kBack == k22, "Kick 1 switched to 18\" and back to 22\" plays bit for bit as 22\"");
                check(kick(true, 0.5f) != kick(false, 0.5f) && kick(true, 0.5f) != k18, "Kick 1 at 18\": its Shell Resonance rings in the 18\" shell's own modes");
                // the shell's circumferential modes (their first axial order) x (22/18)^2 (wall over radius squared)
                // and the 8 lugs' lighter loading: every 22" one has its 18" one (those still under 6 kHz)
                const auto* ks = tympanis::shell::findSpec("kick1");
                const double ratio = (11.0 / 9.0) * (11.0 / 9.0) * std::sqrt((1 + 0.012 * 10) / (1 + 0.012 * 8));
                const auto m22 = tympanis::shell::modes(*ks), m18 = tympanis::shell::modes(*ks, 0, 18, 8);
                int matched = 0;
                for (const auto& a22 : m22)
                    for (const auto& a18 : m18)
                        if (std::abs(a18.f / (a22.f * ratio) - 1) < 1e-9) ++matched;
                check(matched >= 3, "the 18\" bass drum's shell modes x (22/18)^2 x the lugs' loading (" + juce::String(matched) + " modes matched)");
                // a session saved before the switch held the bass drums' unused depth (18): it opens at 22"
                Host so(48000, 256);
                juce::MemoryBlock mb;
                so.p->getStateInformation(mb);
                auto xml = juce::AudioProcessor::getXmlFromBinary(mb.getData(), (int) mb.getSize());
                if (xml != nullptr)
                    for (auto* e : xml->getChildIterator())
                        for (auto* prm : e->getChildIterator())
                            if (prm->getStringAttribute("id") == "kick1_size") prm->setAttribute("value", 18.0);
                juce::MemoryBlock old;
                if (xml != nullptr) juce::AudioProcessor::copyXmlToBinary(*xml, old);
                Host sn(48000, 256);
                sn.set("kick1_size", 1.0f);
                sn.p->setStateInformation(old.getData(), (int) old.getSize());
                check(sn.p->parameter("kick1_size")->getValue() < 0.5f, "state: a bass drum's old Size (18, its depth) opens at 22\"");
            }
            auto* o4 = h.p->parameter("octo4_size");
            check(std::abs(o4->convertFrom0to1(o4->getDefaultValue()) - 23.5f) < 1e-3f, "Octoban 4 Size: its 23.5\" length");
            auto* s4 = h.p->parameter("snare4_size");
            check(std::abs(s4->convertFrom0to1(s4->getDefaultValue()) - 5.0f) < 1e-3f, "Popcorn Snare Size: its 5\" depth");
        }
        {
            // Snares On/Off (Kris, 2026-11-26): on the Snare and the Popcorn Snare only, default on;
            // Snare 2 and Snare 3 are no longer drums of the plugin
            int switches = 0;
            for (const auto& d : kDrums)
                switches += h.p->parameter(juce::String(d.key) + "_snares") != nullptr ? 1 : 0;
            auto* sn = h.p->parameter("snare1_snares");
            auto* pc = h.p->parameter("snare4_snares");
            check(switches == 2 && sn != nullptr && pc != nullptr && sn->getDefaultValue() > 0.5f && pc->getDefaultValue() > 0.5f
                      && sn->getName(64) == "Snare Snares" && pc->getName(64) == "Popcorn Snare Snares",
                  "Snares On/Off on the Snare and the Popcorn Snare only, default on");
            check(h.p->parameter("snare2_tune") == nullptr && h.p->parameter("snare3_tune") == nullptr,
                  "no Snare 2 or Snare 3 parameters");
            {
                // Snare Wood Hoops (Kris, 2026-11-28): the Snare only, die-cast by default
                auto* wh = h.p->parameter("snare1_hoops");
                check(wh != nullptr && wh->getDefaultValue() < 0.5f && wh->getName(64) == "Snare Wood Hoops"
                          && h.p->parameter("snare4_hoops") == nullptr,
                      "Snare Wood Hoops on the Snare (not the Popcorn Snare), die-cast by default");
                // the toms' Wood Hoops (Kris, 2026-12-05): purpleheart, the rack and floor toms only, die-cast by default
                int toms = 0;
                bool tomsOk = true;
                for (const auto& d : kDrums)
                {
                    auto* th = h.p->parameter(juce::String(d.key) + "_hoops");
                    if (juce::String(d.key).startsWith("tom"))
                    {
                        toms += th != nullptr ? 1 : 0;
                        tomsOk = tomsOk && th != nullptr && th->getDefaultValue() < 0.5f && th->getText(1.0f, 32) == "Purpleheart"
                                 && th->getName(64) == juce::String(d.name) + " Wood Hoops";
                    }
                    else if (juce::String(d.key) != "snare1")
                        tomsOk = tomsOk && th == nullptr;
                }
                check(toms == 6 && tomsOk, "Wood Hoops (Purpleheart) on the 6 rack and floor toms, die-cast by default; none on the gong drum, octobans, kicks, Popcorn Snare");
            }
            // Snare Wire Tension (Kris, 2026-11-26): the same two drums, 0 tight (as recorded, default) .. 1 loose
            int wires = 0;
            for (const auto& d : kDrums)
                wires += h.p->parameter(juce::String(d.key) + "_wire_tension") != nullptr ? 1 : 0;
            auto* wn = h.p->parameter("snare1_wire_tension");
            auto* wp = h.p->parameter("snare4_wire_tension");
            // the Snare's own default (Kris, 2026-12-22) and the Popcorn Snare's (2026-12-23): 0.15, the model as fitted, a short
            // travel tighter
            check(wires == 2 && wn != nullptr && wp != nullptr && std::abs(wn->getDefaultValue() - 0.15f) < 1e-6f && std::abs(wp->getDefaultValue() - 0.15f) < 1e-6f
                      && wn->getName(64) == "Snare Snare Wire Tension" && wp->getName(64) == "Popcorn Snare Snare Wire Tension",
                  "Snare Wire Tension on the Snare and the Popcorn Snare only, both default 0.15 (the model as fitted)");
        }
        // every row plays on its default note
        for (size_t r = 0; r < kRows.size(); ++r)
        {
            Host one(44100, 256);
            const auto y = one.play({ { 100, kRows[r].defaultNote, 127 } }, 22050, 256);
            check(finite(y) && peak(y) > 0.01, juce::String("row ") + kRows[r].name + " plays (peak " + juce::String(peak(y), 3) + ")");
        }
        // Snares Off: the Snare and the Popcorn Snare play their wires-off models; a hit that rings
        // keeps ringing when the switch flips (it picks the model of the next hit only)
        for (const char* key : { "snare1", "snare4" })
        {
            int note = 0;
            for (const auto& r : kRows)
                if (juce::String(r.id) == key) note = r.defaultNote;
            Host on(44100, 256), off(44100, 256), flip(44100, 256);
            const juce::String sw = juce::String(key) + "_snares";
            off.set(sw.toRawUTF8(), 0.0f);
            const auto yOn = on.play({ { 100, note, 110 } }, 22050, 256);
            const auto yOff = off.play({ { 100, note, 110 } }, 22050, 256);
            const auto yFlip = flip.play({ { 100, note, 110 } }, 22050, 256, 10, [&](int64_t s) {
                if (s == 2560) flip.set(sw.toRawUTF8(), 0.0f);
            });
            check(peak(yOff) > 0.01 && yOn != yOff, juce::String(key) + " with its snares off plays its wires-off model");
            // the hit rings on; only the snares' ring along with it drops (kWiresOffSym, 2026-11-29)
            double eOn = 0, eFlip = 0;
            for (size_t i = 4410; i < yOn.size(); ++i) { eOn += (double) yOn[i] * yOn[i]; eFlip += (double) yFlip[i] * yFlip[i]; }
            const double flipDb = 10 * std::log10(eFlip / eOn);
            // since 2026-12-27 the switch also throws the wires (Drum::throwWires): the hit is not cut, the throw adds its own sound
            check(flipDb > -1.0, juce::String(key) + ": flipping the switch leaves a ringing hit ringing (" + juce::String(flipDb, 2) + " dB, the wires' throw added)");
            {
                // the wires thrown (Kris, 2026-12-27): moving the switch while the plugin plays sounds the snare with no hit; a
                // switch set before playing (a loaded session or kit) throws nothing
                Host q(44100, 256), pre(44100, 256);
                pre.set(sw.toRawUTF8(), 0.0f);
                const auto quiet = pre.play({}, 44100, 256);
                const auto thrown = q.play({}, 66150, 256, 10, [&](int64_t s) {
                    if (s == 2560) q.set(sw.toRawUTF8(), 0.0f);
                    if (s == 33280) q.set(sw.toRawUTF8(), 1.0f);
                });
                const double pOff = peak(thrown, 2560, 33280), pOn = peak(thrown, 33280, thrown.size());
                check(peak(quiet) == 0.0 && pOff > 0.003 && pOff < 0.2 && pOn > 0.003 && pOn < 0.2,
                      juce::String(key) + ": the switch moved while playing throws the wires (off peak " + juce::String(juce::Decibels::gainToDecibels(pOff), 1)
                          + " dB, on " + juce::String(juce::Decibels::gainToDecibels(pOn), 1) + " dB); set before playing, none (silent: "
                          + (peak(quiet) == 0.0 ? "yes" : "no") + ")");
            }
            // Snare Wire Tension: looser rings longer with the snares on (the tail 0.2 .. 1 s up);
            // with them off it changes nothing (the wires-off model has no wires)
            Host loose(44100, 256), looseOff(44100, 256);
            const juce::String wt = juce::String(key) + "_wire_tension";
            loose.set(wt.toRawUTF8(), 1.0f);
            looseOff.set(wt.toRawUTF8(), 1.0f);
            looseOff.set(sw.toRawUTF8(), 0.0f);
            const auto yLoose = loose.play({ { 100, note, 110 } }, 44100, 256);
            Host tight(44100, 256);
            const auto yTight = tight.play({ { 100, note, 110 } }, 44100, 256);
            Host off2(44100, 256);
            off2.set(sw.toRawUTF8(), 0.0f);
            auto tailDb = [](const std::vector<float>& x) {
                double e = 0;
                for (size_t i = 8820; i < std::min<size_t>(x.size(), 44100); ++i) e += (double) x[i] * x[i];
                return 10 * std::log10(e + 1e-30);
            };
            const double gain = tailDb(yLoose) - tailDb(yTight);
            // the Snare (held 2026-12-22 to 12-24): its refitted loose side (V3 to the default, the crossfade to its wires-off
            // model past it, the loose wires kept, 2026-12-24) rings 2.7 dB longer at 1 than at the default: checked at 2 dB
            check(gain > (std::string_view(key) == "snare1" ? 2.0 : 3.0), juce::String(key) + ": Wire Tension loose rings longer (tail +" + juce::String(gain, 1) + " dB)");
            check(looseOff.play({ { 100, note, 110 } }, 44100, 256) == off2.play({ { 100, note, 110 } }, 44100, 256),
                  juce::String(key) + ": Wire Tension leaves the snares-off model as it is");
        }
        // other channels are ignored
        Host other(44100, 256);
        const auto y = other.play({ { 100, 38, 127 } }, 4410, 256, 1);
        check(peak(y) < 1e-30, "a note on channel 1 plays nothing");
    }
    {
        // the snare buzz's wire tone (Kris, 2026-11-28, render 99 E): the low drums rattle the wires
        // too (Floor Tom 2 and Kick 1, under the snare head's modes); the snare alone heard (the
        // others at -inf), its wire band against Tom 1's
        auto wires = [](const char* row, float buzz) {
            Host hh(44100, 256);
            for (const auto& d : kDrums)
                if (juce::String(d.key) != "snare1") hh.set((juce::String(d.key) + "_level").toRawUTF8(), TympanisProcessor::kLevelMinDb);
            hh.set("snare_buzz", buzz);
            const auto y = hh.play({ { 100, kRows[(size_t) rowIndex(row)].defaultNote, 120 } }, 44100, 256);
            double e = 0;   // a 2nd-difference high-pass: the wires' band
            for (size_t i = 2; i < y.size(); ++i) { const double d2 = (double) y[i] - 2.0 * y[i - 1] + y[i - 2]; e += d2 * d2; }
            return 10 * std::log10(e + 1e-30);
        };
        // with the tone (Linux): Floor Tom 2 -9.0 dB (its air at 0.9: -7.8 at 1), Kick 1 -16.8 at the buzz of render 102 D (2026-11-29;
        // -7.2 and -8.8 at render 99 E's, -3.8 for Kick 1 before its air was halved);
        // the wire band alone measured 9 and 13 dB under Tom 1's before the tone (render 93 A)
        const double t1 = wires("tom1", 0.5f), ft2 = wires("tom6", 0.5f) - t1, k1 = wires("kick1", 0.5f) - t1;
        check(ft2 > -11.0, "Floor Tom 2 rattles the Snare's wires at the default buzz (wire band " + juce::String(ft2, 1) + " dB against Tom 1's)");
        check(k1 > -20.0 && k1 < ft2, "Kick 1 rattles them too, less than Floor Tom 2 (a fifth of its air; wire band " + juce::String(k1, 1) + " dB against Tom 1's)");
        // the Snares switch off: the Snare rings along very low (Kris, 2026-11-29; kWiresOffSym):
        // the Snare alone, Floor Tom 2 driving it, its whole output with the wires off against on
        auto alone = [](bool wiresOn) {
            Host hh(44100, 256);
            for (const auto& d : kDrums)
                if (juce::String(d.key) != "snare1") hh.set((juce::String(d.key) + "_level").toRawUTF8(), TympanisProcessor::kLevelMinDb);
            hh.set("snare1_snares", wiresOn ? 1.0f : 0.0f);
            const auto y = hh.play({ { 100, kRows[(size_t) rowIndex("tom6")].defaultNote, 120 } }, 44100, 256);
            double e = 0;
            for (const float v : y) e += (double) v * v;
            return 10 * std::log10(e + 1e-30);
        };
        // since 2026-12-27 only the model that plays rings along: off, the snares-off drum at kWiresOffSym (-20 dB) and the
        // snares-on drum's wires at kWiresOffBuzz (-6 dB; Kris: "commit the changes with -6 for snares off"); 6.3 dB lower then
        const double offDb = alone(false) - alone(true);
        check(offDb < -4.0 && offDb > -10.0, "the Snare's wires off: it rings along with the kit " + juce::String(-offDb, 1) + " dB lower (its wires at -6 dB)");
    }
    {
        // The piccolo, a drum of its own (Kris, 2026-12-13): + ADD's PICCOLO SNARE (Snare 3 and its derived wires-off
        // model), not in the default kit; the Snare has no Size switch (neither snare resizes); the piccolo, die-cast hoops
        Host hs(44100, 256);
        bool picDefault = false;
        for (const auto& d : kDrums) picDefault = picDefault || std::string_view(d.key) == "snarepic";
        const auto* pt = tympanis::findDrumType("snarepic");
        check(pt != nullptr && ! picDefault && pt->engineOff >= 0 && ! pt->depth && juce::String(pt->name) == "Piccolo Snare"
                  && dynamic_cast<juce::AudioParameterBool*>(hs.p->parameter("snare1_size")) == nullptr,
              "the piccolo: its own drum type, not in the default kit; the Snare has no Size switch");
        piccoloInSnareSlot(hs);
        check(hs.p->parameter("snare1_hoops") == nullptr && hs.p->parameter("snare1_snares") != nullptr
                  && hs.p->parameter("snare1_wire_tension") != nullptr,
              "the piccolo: Snares and Wire Tension, no Wood Hoops (die-cast)");
        auto play = [](bool pic, bool snaresOn, const char* row, int vel) {
            Host hh(44100, 256);
            if (pic) piccoloInSnareSlot(hh);
            hh.set("snare1_snares", snaresOn ? 1.0f : 0.0f);
            return hh.play({ { 100, kRows[(size_t) rowIndex(row)].defaultNote, vel } }, 44100, 256);
        };
        for (const char* row : { "snare1", "snare1_rim", "snare1_side" })
        {
            const auto st = play(false, true, row, 110), pc = play(true, true, row, 110), pcOff = play(true, false, row, 110);
            check(finite(pc) && peak(pc) > 0.01 && pc != st, juce::String(row) + ": the piccolo plays (peak " + juce::String(peak(pc), 3) + ")");
            check(finite(pcOff) && peak(pcOff) > 0.01 && pcOff != pc && pcOff != play(false, false, row, 110),
                  juce::String(row) + ": the piccolo with the snares off plays its wires-off model");
        }
        // the piccolo's wires: Wire Tension loose rings longer
        auto tail = [](float wt) {
            Host hh(44100, 256);
            piccoloInSnareSlot(hh);
            hh.set("snare1_wire_tension", wt);
            const auto y = hh.play({ { 100, kRows[(size_t) rowIndex("snare1")].defaultNote, 110 } }, 44100, 256);
            double e = 0;
            for (size_t i = 8820; i < y.size(); ++i) e += (double) y[i] * y[i];
            return 10 * std::log10(e + 1e-30);
        };
        const double wg = tail(1.0f) - tail(0.0f);
        check(wg > 3.0, "Piccolo: Wire Tension loose rings longer (tail +" + juce::String(wg, 1) + " dB)");
        // Wire Tension's loose end backs the wires off the head (Kris, 2026-11-30, render 93 b): fully
        // loose, each snare's wire noise (3-12 kHz against its tone, 150-500 Hz, 0.05-0.4 s after one
        // hit at 120) goes about half of the way from tight to its wires-off level (43, 56, 47 %;
        // before: 19, 15 and -4 %, the wires as loud or louder loose)
        {
            auto pw = [](const std::vector<float>& y, double a, double b, double f) {
                const size_t s0 = (size_t) (a * 44100), n = (size_t) ((b - a) * 44100);
                const double w = 2 * juce::MathConstants<double>::pi * f / 44100, c = 2 * std::cos(w);
                double q1 = 0, q2 = 0;
                for (size_t i = 0; i < n && s0 + i < y.size(); ++i)
                {
                    const double h = 0.5 - 0.5 * std::cos(2 * juce::MathConstants<double>::pi * (double) i / (double) n);
                    const double q0 = h * y[s0 + i] + c * q1 - q2;
                    q2 = q1; q1 = q0;
                }
                return q1 * q1 + q2 * q2 - c * q1 * q2;
            };
            auto wiresUnderTone = [&](const char* drum, bool piccolo, float wt, bool wiresOn) {
                Host hh(44100, 256);
                if (piccolo) piccoloInSnareSlot(hh);
                hh.set((juce::String(drum) + "_wire_tension").toRawUTF8(), wt);
                hh.set((juce::String(drum) + "_snares").toRawUTF8(), wiresOn ? 1.0f : 0.0f);
                const auto y = hh.play({ { 100, kRows[(size_t) rowIndex(drum)].defaultNote, 120 } }, 22050, 256);
                const double t0 = 100.0 / 44100.0;
                double hiE = 0, loE = 0;
                const double bin = 44100.0 / std::floor(0.35 * 44100);   // every bin of the 0.35 s window
                for (double f = std::ceil(3000 / bin) * bin; f < 12000; f += bin) hiE += pw(y, t0 + 0.05, t0 + 0.4, f);
                for (double f = std::ceil(150 / bin) * bin; f < 500; f += bin) loE += pw(y, t0 + 0.05, t0 + 0.4, f);
                return 10 * std::log10(hiE / loE);
            };
            for (const auto& [drum, pic, name] : { std::tuple<const char*, bool, const char*> { "snare1", false, "the Snare" },
                                                   { "snare1", true, "the piccolo" }, { "snare4", false, "the Popcorn Snare" } })
            {
                // the Snare's way (the Snare 2026-12-22, the piccolo and the Popcorn Snare 2026-12-23): looser, the wires come up
                // against the tone (until then the loose end backed them off toward the wires-off sound)
                const double dflt = wiresUnderTone(drum, pic, 0.15f, true), loose = wiresUnderTone(drum, pic, 1.0f, true),
                             off = wiresUnderTone(drum, pic, 0.15f, false);
                // the piccolo's wires come up least in this measure (2.7 dB as approved, 2026-12-23; the Snare 3.5, the
                // Popcorn Snare 8.6), so its floor is 2 dB
                const double rise = pic ? 2.0 : 3.0;
                // the Snare since V3 (Kris, 2026-12-23): loose, the rattle doesn't rise against the head (the head comes
                // forward and the wires' low noise gives way to the wires-off drum's), so its wires stay within 2 dB of the
                // default's here (1.4 dB up at V3)
                // the main Snare since its crossfade (Kris, 2026-12-24, "I dont hear any wires"): its loose wires come up to the
                // head's loudness fully loose while the head becomes its wires-off model, so here they rise (5.0 dB at the crossfade)
                const bool xfade = ! pic && juce::String(drum) == "snare1";
                const bool v3 = ! xfade;   // V3 on the piccolo and the Popcorn Snare (2026-12-23)
                juce::ignoreUnused(rise);
                check((v3 ? loose - dflt < 2.0 : (loose - dflt > 2.0 && loose - dflt < 8.0)) && dflt - off > 10.0,
                      juce::String("Wire Tension (the Snare's way): ") + name + (v3 ? "'s wires no higher against its tone loose (" : "'s wires come up against its tone loose, 2 to 8 dB (")
                          + juce::String(dflt, 1) + " dB at the default 0.15, " + juce::String(loose, 1) + " loose; "
                          + juce::String(off, 1) + " with the wires off)");
            }
        }
        // the 10" tom's image steady across velocity (Kris, 2026-12-24; tools/steady_image.py), and so the 8"'s, which
        // plays its model: at Pan 0, softest to hardest layer, the attack (0-30 ms) within 2.5 dB of centre and the
        // body (30-400 ms) within 1 dB (before: the attack 4.8 dB right to 4.8 left, the body 2.5 right to 1.5 left)
        for (const bool eight : { false, true })
        {
            double worstA = 0, worstB = 0;
            for (const int vin : { 21, 42, 64, 85, 106, 127 })
            {
                Host hh(44100, 256);
                if (eight && ! hh.p->replaceDrum(rowDrum("tom1"), "tom8")) { worstA = 99; break; }
                hh.set("tom1_pan", 0.0f);
                hh.set("tom1_hit_variation", 0.0f);
                hh.set("tom1_vel_sens", 1.0f);
                hh.set("snare_buzz", 0.0f);
                const auto yl = hh.play({ { 100, kRows[(size_t) rowIndex("tom1")].defaultNote, vin } }, 22050, 256);
                const auto& yr = hh.lastRight;
                const auto bal = [&](int a, int b) {
                    double eL = 0, eR = 0;
                    for (int k = 100 + a; k < 100 + b && k < (int) yl.size(); ++k) { eL += (double) yl[(size_t) k] * yl[(size_t) k]; eR += (double) yr[(size_t) k] * yr[(size_t) k]; }
                    return 10 * std::log10(eR / eL);
                };
                worstA = std::max(worstA, std::abs(bal(0, 1323)));
                worstB = std::max(worstB, std::abs(bal(1323, 17640)));
            }
            check(worstA <= 2.5 && worstB <= 1.0, juce::String(eight ? "the 8\" tom" : "the 10\" tom") + "'s image steady across velocity at Pan 0 (worst attack "
                                                   + juce::String(worstA, 1) + " dB, body " + juce::String(worstB, 1) + " dB off centre)");
        }
        // the Snare's Wire Tension keeps the level (V3, Kris 2026-12-23: "at any given velocity, default, tight, and fully loose and
        // anywhere in-between should be relatively the same level"; the processor's level table, from snare_wires.py): each hit's
        // energy over its first 0.4 s within 1.5 dB of the default's, head and rim shot, hard to soft, tight to loose
        {
            auto energy = [](const char* drum, bool pic, int row, int vel, float wt) {
                Host hh(44100, 256);
                if (pic) piccoloInSnareSlot(hh);
                hh.set((juce::String(drum) + "_wire_tension").toRawUTF8(), wt);
                hh.set((juce::String(drum) + "_hit_variation").toRawUTF8(), 0.0f);
                const auto y = hh.play({ { 100, kRows[(size_t) row].defaultNote, vel } }, 100 + 17640, 256);
                double e = 0;
                for (size_t i = 100; i < y.size(); ++i) e += (double) y[i] * y[i] + (double) hh.lastRight[i] * hh.lastRight[i];
                return 10 * std::log10(e + 1e-30);
            };
            for (const auto& [drum, pic, name] : { std::tuple<const char*, bool, const char*> { "snare1", false, "the Snare" },
                                                   { "snare1", true, "the piccolo" }, { "snare4", false, "the Popcorn Snare" } })
            {
                double worst = 0;
                juce::String at;
                for (const char* art : { "", "_rim" })
                    for (int vel : { 127, 100, 70, 40 })
                    {
                        const int row = rowIndex((juce::String(drum) + art).toRawUTF8());
                        const double e0 = energy(drum, pic, row, vel, 0.15f);
                        for (float wt : { 0.0f, 0.05f, 0.3f, 0.5f, 0.75f, 1.0f })
                        {
                            const double d = energy(drum, pic, row, vel, wt) - e0;
                            if (std::fabs(d) > std::fabs(worst)) { worst = d; at = juce::String(*art ? "rim shot" : "head") + " " + juce::String(vel) + " at " + juce::String(wt, 2); }
                        }
                    }
                check(std::fabs(worst) < 2.0, juce::String("Wire Tension keeps ") + name + "'s level, tight to loose (worst " + juce::String(worst, 1) + " dB: " + at + ")");
            }
        }
        // the kit's snare buzz: the piccolo in the Snare's slot rings along with another drum, as itself
        auto tomBuzz = [](bool pic) {
            Host hh(44100, 256);
            if (pic) piccoloInSnareSlot(hh);
            hh.set("snare_buzz", 1.0f);
            return hh.play({ { 100, kRows[(size_t) rowIndex("tom3")].defaultNote, 120 } }, 44100, 256);
        };
        check(tomBuzz(false) != tomBuzz(true), "the snare buzz: the piccolo, not the Snare, rings along with Tom 3 in the Snare's slot");
        // a drum's models ring along with the rest of the kit, not with each other (Kris, 2026-11-30):
        // the Snare struck alone, the Popcorn Snare unheard, gets nothing from Snare Buzz
        // (before, its wires-off model rang along with it, about -16 dB under the hit). Until 2026-12-27 the Popcorn
        // Snare's wires off kept it out; since then its wires buzz at -6 dB with them off (kWiresOffBuzz), so its level
        for (const bool wiresOn : { true, false })
        {
            auto alone = [wiresOn](float buzz) {
                Host hh(44100, 256);
                hh.set("snare_buzz", buzz);
                hh.set("snare4_level", TympanisProcessor::kLevelMinDb);
                hh.set("snare1_snares", wiresOn ? 1.0f : 0.0f);
                return hh.play({ { 100, kRows[(size_t) rowIndex("snare1")].defaultNote, 120 } }, 44100, 256);
            };
            const auto a0 = alone(0.0f), a1 = alone(1.0f);
            double e0 = 0, ed = 0;
            for (size_t i = 0; i < a0.size(); ++i) { e0 += (double) a0[i] * a0[i]; ed += (double) (a1[i] - a0[i]) * (a1[i] - a0[i]); }
            const double rel = 10 * std::log10(ed / e0 + 1e-30);
            check(rel < -45.0, juce::String("the Snare struck alone (wires ") + (wiresOn ? "on" : "off")
                                   + ") does not ring along with itself (Snare Buzz full adds " + juce::String(rel, 1) + " dB)");
        }
        {
            // every tom's glide as its model (Kris, 2026-12-20, the new toms: glide at 1x, as fitted from the recordings;
            // before, from 2026-12-18, Tom 4 and Floor Tom 1 at half and Floor Tom 2 at a quarter)
            Host gl(44100, 256);
            bool all1 = true;
            juce::String off;
            for (const int d : gl.p->activeDrumIndices())
            {
                const double g = gl.p->drumGlideForTesting(d);
                if (g != 1.0) { all1 = false; off << " " << gl.p->drumInfo(d).key << " " << juce::String(g, 2) << ";"; }
            }
            check(all1, "every drum's glide as its model (the toms at 1x, as fitted)" + (off.isEmpty() ? juce::String() : ", off:" + off));
        }
        // stray long rings evened out (Kris, 2026-11-30): the piccolo's
        // bend at loose wires, the note its tail rings on, its rim shot layers' balance
        {
            // power at f Hz over [a, b) s of y, Hann-windowed (Goertzel)
            auto pw = [](const std::vector<float>& y, double sr, double a, double b, double f) {
                const size_t s0 = (size_t) (a * sr), n = (size_t) ((b - a) * sr);
                const double w = 2 * juce::MathConstants<double>::pi * f / sr, c = 2 * std::cos(w);
                double q1 = 0, q2 = 0;
                for (size_t i = 0; i < n && s0 + i < y.size(); ++i)
                {
                    const double h = 0.5 - 0.5 * std::cos(2 * juce::MathConstants<double>::pi * (double) i / (double) n);
                    const double q0 = h * y[s0 + i] + c * q1 - q2;
                    q2 = q1; q1 = q0;
                }
                return q1 * q1 + q2 * q2 - c * q1 * q2;
            };
            auto band = [&](const std::vector<float>& y, double a, double b, double lo, double hi, double step) {
                double e = 0;
                for (double f = lo; f < hi; f += step) e += pw(y, 44100, a, b, f);
                return e;
            };
            auto centroid = [&](const std::vector<float>& y, double a, double b, double lo, double hi, double step) {
                double e = 0, fe = 0;
                for (double f = lo; f < hi; f += step) { const double p = pw(y, 44100, a, b, f); e += p; fe += f * p; }
                return fe / e;
            };
            auto peakHz = [&](const std::vector<float>& y, double a, double b, double lo, double hi) {
                double best = 0, bf = lo;
                for (double f = lo; f < hi; f += 1.0) { const double p = pw(y, 44100, a, b, f); if (p > best) { best = p; bf = f; } }
                return bf;
            };
            auto hit = [](std::initializer_list<std::pair<const char*, float>> ps, const char* row, int vel, int len) {
                Host hh(44100, 256);
                piccoloInSnareSlot(hh);
                for (const auto& [id, v] : ps) hh.set(id, v);
                // both channels (the piccolo is in faux stereo since 2026-12-23: each channel a little off the mono balance)
                auto y = hh.play({ { 100, kRows[(size_t) rowIndex(row)].defaultNote, vel } }, len, 256);
                for (size_t i = 0; i < y.size() && i < hh.lastRight.size(); ++i) y[i] = 0.5f * (y[i] + hh.lastRight[i]);
                return y;
            };
            const double t0 = 100.0 / 44100.0;
            const auto pl = hit({ { "snare1_wire_tension", 1.0f } }, "snare1", 127, 44100);
            const double c1 = centroid(pl, t0 + 0.1, t0 + 0.2, 190, 300, 2), c2 = centroid(pl, t0 + 0.4, t0 + 0.6, 190, 300, 2);
            const double drift = 12 * std::log2(c2 / c1);
            // held 2026-12-23 (fully loose, the piccolo's head comes halfway to its wires-off model, the Snare's way); counted
            // again since 2026-12-24: it holds (-0.04 semitones on 31b3885)
            check(std::abs(drift) < 0.35, "the piccolo, loose wires: its fundamental holds its pitch (0.1-0.2 s to 0.4-0.6 s: "
                                              + juce::String(drift, 2) + " semitones)");
            const auto pt = hit({}, "snare1", 127, 44100);
            const double note = peakHz(pt, t0 + 0.15, t0 + 0.6, 600, 1000);
            check(note > 690 && note < 740, "the piccolo's hard hit rings out on its 706-725 Hz mode (" + juce::String(juce::roundToInt(note)) + " Hz)");
            double lo = 1e9, hi = 0, tailLo = 1e9, tailHi = 0;
            for (const int v : { 60, 75, 90, 105, 118, 127 })
            {
                const auto r = hit({}, "snare1_rim", v, 35280);
                const double c = centroid(r, t0 + 0.005, t0 + 0.15, 150, 2000, 10);
                lo = std::min(lo, c); hi = std::max(hi, c);
                const double tn = peakHz(r, t0 + 0.15, t0 + 0.6, 150, 1500);
                tailLo = std::min(tailLo, tn); tailHi = std::max(tailHi, tn);
            }
            check(hi - lo < 95, "the piccolo's rim shots: the attack's balance even across velocities (centroid spread "
                                    + juce::String(juce::roundToInt(hi - lo)) + " Hz)");
            check(tailLo > 690 && tailHi < 740, "the piccolo's rim shots ring out on the head's 706-725 Hz mode, not the fundamental ("
                                                    + juce::String(juce::roundToInt(tailLo)) + " .. " + juce::String(juce::roundToInt(tailHi)) + " Hz)");
        }
        // the piccolo rings along at the Snare's level (Kris, 2026-11-29; kPiccoloSymRing): in the Snare's
        // slot, alone, every other drum but the octobans hit in turn driving it, within 1.5 dB over all
        auto alongDb = [](bool pic) {
            Host hh(44100, 256);
            if (pic) piccoloInSnareSlot(hh);
            for (const auto& d : kDrums)
                if (juce::String(d.key) != "snare1") hh.set((juce::String(d.key) + "_level").toRawUTF8(), TympanisProcessor::kLevelMinDb);
            std::vector<std::tuple<int64_t, int, int>> ev;
            int64_t t = 100;
            for (const char* r : { "kick1", "kick2", "tom1", "tom2", "tom3", "tom4", "tom5", "tom6", "gong", "snare4" })
            {
                ev.push_back({ t, kRows[(size_t) rowIndex(r)].defaultNote, 110 });
                t += 44100;
            }
            const auto y = hh.play(ev, t + 22050, 256);
            double e = 0;
            for (const float v : y) e += (double) v * v;
            return 10 * std::log10(e + 1e-30);
        };
        const double picDb = alongDb(true) - alongDb(false);
        check(std::abs(picDb) < 1.5, "the piccolo rings along with the kit at the Snare's level (" + juce::String(picDb, 1) + " dB)");
    }
    {
        // Heads and Beater (Kris, 2026-12-05): STANDARD and PLASTIC by default; CALFTONE darkens the
        // attack without a step at the hit's start; FELT darkens the kick; switching fades
        bool names = true;
        for (size_t d = 0; d < kDrums.size(); ++d)
        {
            Host hh(44100, 256);
            auto* hp = hh.p->parameter(juce::String(kDrums[d].key) + "_heads");
            auto* bp = hh.p->parameter(juce::String(kDrums[d].key) + "_beater");
            names = names && (hasHeadChoice((int) d) ? (hp != nullptr && hp->getDefaultValue() < 0.5f && hp->getName(64) == juce::String(kDrums[d].name) + " Heads")
                                                     : hp == nullptr)
                    && (kDrums[d].strikePos ? bp == nullptr : (bp != nullptr && bp->getDefaultValue() < 0.5f));
            if (! names) break;
        }
        check(names, "Heads on the snares, toms and bass drums (Standard by default; none on the gong drum and octobans), Beater on the bass drums (Plastic by default)");
        auto play = [](const char* row, int vel, bool calf, bool felt, int64_t n = 22050, bool wiresOff = false) {
            Host hh(44100, 256);
            const juce::String key = juce::String(row).upToFirstOccurrenceOf("_", false, false);
            hh.set((key + "_heads").toRawUTF8(), calf ? 1.0f : 0.0f);
            if (felt) hh.set((key + "_beater").toRawUTF8(), 1.0f);
            if (wiresOff) hh.set((key + "_snares").toRawUTF8(), 0.0f);
            hh.set("snare_buzz", 0.0f);
            return hh.play({ { 100, kRows[(size_t) rowIndex(row)].defaultNote, vel } }, n, 256);
        };
        // the share of the first 50 ms above f, dB (Hann window, every bin: the low end can't leak in)
        auto hiShare = [](const std::vector<float>& y, double f) {
            const size_t s0 = 100, n = 2205;
            auto pw = [&](double fq) {
                const double w = 2 * juce::MathConstants<double>::pi * fq / 44100, c = 2 * std::cos(w);
                double q1 = 0, q2 = 0;
                for (size_t i = 0; i < n && s0 + i < y.size(); ++i)
                {
                    const double h = 0.5 - 0.5 * std::cos(2 * juce::MathConstants<double>::pi * (double) i / (double) n);
                    const double q0 = h * y[s0 + i] + c * q1 - q2;
                    q2 = q1; q1 = q0;
                }
                return q1 * q1 + q2 * q2 - c * q1 * q2;
            };
            const double bin = 44100.0 / (double) n;
            double eh = 0, et = 0;
            for (double fq = bin; fq < 20000; fq += bin) { const double e = pw(fq); et += e; if (fq >= f) eh += e; }
            return 10 * std::log10(eh / et + 1e-30);
        };
        // the start: the first 0.5 ms's largest sample-to-sample step, dB
        auto startStep = [](const std::vector<float>& y) {
            double st = 1e-12;
            for (size_t i = 100; i < 100 + 22; ++i) st = std::max(st, (double) std::abs(y[i] - y[i - 1]));
            return 20 * std::log10(st);
        };
        juce::String darker, steps;
        bool okDark = true, okStep = true;
        for (const char* row : { "tom1", "tom2", "tom6", "kick1", "kick2", "snare1", "snare4" })
        {
            // (the snares with their wires off: above 3 kHz the wires, which follow the head's motion,
            // not its contact)
            const bool sn = juce::String(row).startsWith("snare");
            const auto s0 = play(row, 100, false, false, 22050, sn), s1 = play(row, 100, true, false, 22050, sn);
            // version C (Kris, 2026-12-24): the attack's top end kept (3-12 kHz, the first 20 ms, within 10 dB of Standard's)
            // and the ring's overtones down (2-12 kHz, 100-490 ms, 12 dB or more): the warmth in the head's loss (Hann
            // window, every bin: the low end can't leak in; unwindowed, it filled the quiet top of the ring)
            const auto bandE = [](const std::vector<float>& y, double t0, double t1, double flo, double fhi) {
                const size_t a0 = (size_t) (t0 * 44100), n = (size_t) ((t1 - t0) * 44100);
                double e = 0;
                for (double fq = flo; fq < fhi; fq += 44100.0 / (double) n)
                {
                    const double w = 2 * juce::MathConstants<double>::pi * fq / 44100, c = 2 * std::cos(w);
                    double q1 = 0, q2 = 0;
                    for (size_t i = 0; i < n && a0 + i < y.size(); ++i)
                    {
                        const double h = 0.5 - 0.5 * std::cos(2 * juce::MathConstants<double>::pi * (double) i / (double) n);
                        const double q0 = h * y[a0 + i] + c * q1 - q2; q2 = q1; q1 = q0;
                    }
                    e += q1 * q1 + q2 * q2 - c * q1 * q2;
                }
                return 10 * std::log10(e + 1e-30);
            };
            const double t0 = 100.0 / 44100;
            const double att = bandE(s1, t0, t0 + 0.02, 3000, 12000) - bandE(s0, t0, t0 + 0.02, 3000, 12000);
            const double ring = bandE(s1, t0 + 0.1, t0 + 0.49, 2000, 12000) - bandE(s0, t0 + 0.1, t0 + 0.49, 2000, 12000);
            okDark = okDark && att > -10.0 && att < 1.0 && ring < -12.0;
            darker << row << " " << juce::String(att, 1) << " / " << juce::String(ring, 1) << "  ";
            for (const int v : { 20, 40 })
            {
                const auto q0 = play(row, v, false, false), q1 = play(row, v, true, false);
                const double a0 = startStep(q0), a1 = startStep(q1);
                // (or below -60 dBFS: the contact's own decay, a smooth rise from rest, may be a little
                // steeper than a very soft Standard start without being a click)
                okStep = okStep && a1 < std::max(a0 + 0.5, -60.0);
                steps << row << " v" << v << " " << juce::String(a1 - a0, 1) << "  ";
            }
        }
        check(okDark, "Calftone: the attack's top end kept, the ring's overtones down (the snares with their wires off; attack 3-12 kHz / ring 2-12 kHz: " + darker.trim() + " dB)");
        check(okStep, "Calftone: a soft hit's start no sharper than Standard's or below -60 dBFS (largest step in the first 0.5 ms against Standard's: " + steps.trim() + " dB)");
        // the Standard plays as before: a drum with Calftone set back plays the same samples
        {
            Host ha(44100, 256), hb(44100, 256);
            hb.set("tom3_heads", 1.0f);
            hb.set("tom3_heads", 0.0f);
            const auto ya = ha.play({ { 100, kRows[(size_t) rowIndex("tom3")].defaultNote, 100 } }, 22050, 256);
            const auto yb = hb.play({ { 100, kRows[(size_t) rowIndex("tom3")].defaultNote, 100 } }, 22050, 256);
            check(ya == yb, "Heads back at Standard: the drum plays the same samples");
        }
        // the snare's wires follow the head's motion, not the stick's contact: the calf snare's top end
        // (8-16 kHz, the wires) far less darkened than its head
        {
            const auto s0 = play("snare1", 100, false, false), s1 = play("snare1", 100, true, false);
            const double top = hiShare(s1, 8000) - hiShare(s0, 8000);
            check(top > -14, "Calftone on the Snare: its wires softened less than its head (above 8 kHz " + juce::String(top, 1) + " dB)");
        }
        // the felt beater: the kick's attack above 1 kHz darker, the more on soft hits
        {
            const double h0 = hiShare(play("kick1", 110, false, false), 1000), h1 = hiShare(play("kick1", 110, false, true), 1000);
            const double s0 = hiShare(play("kick1", 40, false, false), 1000), s1 = hiShare(play("kick1", 40, false, true), 1000);
            check(h1 - h0 < -3 && s1 - s0 < h1 - h0, "Felt beater: the kick's attack above 1 kHz darker (v110 " + juce::String(h1 - h0, 1)
                                                        + " dB, v40 " + juce::String(s1 - s0, 1) + " dB)");
        }
        // the felt beater on noise still running (2026-12-24, Kick 3 and 4's click): a hit at 100 one second after one at
        // 127 starts as cleanly as the same hit alone, its first 4 ms' largest second difference against its peak within
        // 3 dB (before the noise fade: 24-31 dB more, the noise bands stepping in mid-swing)
        {
            const auto rough = [](const char* type, bool first) {
                Host w(44100, 256);
                const int dc = w.p->addDrum(type);
                const juce::String k = juce::String(w.p->drumInfo(dc).key);
                int row = -1;
                for (size_t r2 = 0; r2 < w.p->rows().size(); ++r2)
                    if (w.p->rows()[r2].drum == dc && w.p->rows()[r2].art == tympanis::Art::Head) row = (int) r2;
                w.set("snare_buzz", 0.0f);
                w.set((k + "_beater").toRawUTF8(), 1.0f);
                const int note = w.p->getRowNote(row);
                const int64_t at = 100 + 44100;
                std::vector<std::tuple<int64_t, int, int>> ev;
                if (first) ev.emplace_back((int64_t) 100, note, 127);
                ev.emplace_back(at, note, 100);
                const auto y = w.play(ev, at + 8820, 256);
                double pk = 1e-12, dd = 1e-12;
                for (size_t i = (size_t) at; i < y.size(); ++i) pk = std::max(pk, (double) std::fabs(y[i]));
                for (size_t i = (size_t) at; i < (size_t) at + 176 && i < y.size(); ++i)
                    dd = std::max(dd, std::fabs((double) y[i] - 2.0 * y[i - 1] + y[i - 2]));
                return 20 * std::log10(dd / pk);
            };
            juce::String vals;
            bool ok = true;
            for (const char* t : { "kick3", "kick4" })
            {
                const double after = rough(t, true), alone = rough(t, false);
                ok = ok && after - alone < 3.0;
                vals << t << " " << juce::String(after, 1) << " / " << juce::String(alone, 1) << "  ";
            }
            check(ok, "Felt beater: a hit on an earlier hit's noise starts as cleanly as the hit alone (first 4 ms' roughness, after a hit / alone: "
                          + vals.trim() + " dB)");
        }
        // switched while a drum rings: no step (the change waits for the next hit)
        {
            Host hh(44100, 256);
            hh.set("snare_buzz", 0.0f);
            const int64_t at = 4410;
            const auto y = hh.play({ { 100, kRows[(size_t) rowIndex("tom2")].defaultNote, 120 } }, 13230, 64, 10, [&](int64_t s) {
                if (s == at) hh.set("tom2_heads", 1.0f);
            });
            double before = 0, after = 0;
            for (int64_t i = at - 441; i < at; ++i) before = std::max(before, (double) std::abs(y[(size_t) i] - y[(size_t) i - 1]));
            for (int64_t i = at; i < at + 441; ++i) after = std::max(after, (double) std::abs(y[(size_t) i] - y[(size_t) i - 1]));
            check(after <= before * 1.05, "Calftone switched on a ringing drum: no step (largest sample step after "
                                             + juce::String(after / before, 2) + " x before)");
        }
    }
    {
        // The cross stick drives the head under it (Kris, 2026-12-31, renders XStick3 D): the Snare's and the Popcorn
        // Snare's main note rings round with the stick at the centre, little of it at the edge, and the Strike Position
        // moves which of the head's tones ring (the overtones toward 0.65)
        const auto play = [](const char* row, float pos) {
            Host hh(44100, 256);
            const std::string drum = std::string(row).substr(0, std::string(row).find('_'));
            hh.set((drum + "_hit_variation").c_str(), 0.0f);
            hh.set((drum + "_strike_pos").c_str(), pos);
            hh.set("snare_buzz", 0.0f);
            return hh.play({ { 100, kRows[(size_t) rowIndex(row)].defaultNote, 100 } }, 44100, 256);
        };
        const auto pw = [](const std::vector<float>& y, double f) {   // Goertzel, 0.05 .. 0.45 s
            const size_t s0 = (size_t) (0.05 * 44100), n = (size_t) (0.4 * 44100);
            const double w = 2 * juce::MathConstants<double>::pi * f / 44100, c = 2 * std::cos(w);
            double q1 = 0, q2 = 0;
            for (size_t i = 0; i < n && s0 + i < y.size(); ++i)
            {
                const double h = 0.5 - 0.5 * std::cos(2 * juce::MathConstants<double>::pi * (double) i / (double) n);
                const double q0 = h * y[s0 + i] + c * q1 - q2;
                q2 = q1; q1 = q0;
            }
            return q1 * q1 + q2 * q2 - c * q1 * q2;
        };
        const auto bandDb = [&](const std::vector<float>& y, double lo, double hi) {
            double e = 1e-30;
            for (double f = lo; f < hi; f += 2.5) e += pw(y, f);
            return 10 * std::log10(e);
        };
        bool ok = true;
        juce::String got;
        for (const auto& [row, fMain] : { std::pair<const char*, double> { "snare1_side", 194.4 }, { "snare4_side", 265.7 } })
        {
            const auto c = play(row, 0.0f), m = play(row, 0.65f), e = play(row, 0.95f);
            const double mainC = bandDb(c, 0.9 * fMain, 1.12 * fMain), mainE = bandDb(e, 0.9 * fMain, 1.12 * fMain);
            // the overtones (1.3 .. 2.7 x the main note) against the main note: more of them at 0.65 than at the centre
            const double overC = bandDb(c, 1.3 * fMain, 2.7 * fMain) - mainC, overM = bandDb(m, 1.3 * fMain, 2.7 * fMain) - bandDb(m, 0.9 * fMain, 1.12 * fMain);
            ok = ok && mainC - mainE > 12 && overM - overC > 3;
            got << " " << row << ": the main note " << juce::String(mainC - mainE, 1) << " dB over the edge's, the overtones "
                << juce::String(overM - overC, 1) << " dB up at 0.65;";
        }
        check(ok, "the cross stick drives the head under it, by the Strike Position:" + got);
    }
    {
        // Snare Wood Hoops (Kris, 2026-11-28, render 79 D): wood changes the Snare's cross stick, at
        // about its die-cast loudness
        auto play = [](bool wood, const char* row, int vel, bool wiresOff = false) {
            Host hh(44100, 256);
            hh.set("snare1_hoops", wood ? 1.0f : 0.0f);
            if (wiresOff) hh.set("snare1_snares", 0.0f);
            return hh.play({ { 100, kRows[(size_t) rowIndex(row)].defaultNote, vel } }, 44100, 256);
        };
        const auto side0 = play(false, "snare1_side", 100), side1 = play(true, "snare1_side", 100);
        double e0 = 0, e1 = 0;
        for (size_t i = 0; i < side0.size(); ++i) { e0 += (double) side0[i] * side0[i]; e1 += (double) side1[i] * side1[i]; }
        const double ddb = 10 * std::log10(e1 / e0);
        check(side0 != side1 && std::abs(ddb) < 1.0, "Wood Hoops: the Snare's cross stick changes, at its die-cast loudness ("
                                                         + juce::String(ddb, 2) + " dB)");
        // the rim shot and the head on wood (Kris, 2026-11-30, render 85 B): the rim shot's metal ring
        // (1.5-3 kHz) down at its die-cast loudness, the head a little darker at its loudness
        {
            auto pw = [](const std::vector<float>& y, double a, double b, double f) {
                const size_t s0 = (size_t) (a * 44100), n = (size_t) ((b - a) * 44100);
                const double w = 2 * juce::MathConstants<double>::pi * f / 44100, c = 2 * std::cos(w);
                double q1 = 0, q2 = 0;
                for (size_t i = 0; i < n && s0 + i < y.size(); ++i)
                {
                    const double h = 0.5 - 0.5 * std::cos(2 * juce::MathConstants<double>::pi * (double) i / (double) n);
                    const double q0 = h * y[s0 + i] + c * q1 - q2;
                    q2 = q1; q1 = q0;
                }
                return q1 * q1 + q2 * q2 - c * q1 * q2;
            };
            auto bandDb = [&](const std::vector<float>& y, double lo, double hi) {
                const double t0 = 100.0 / 44100.0, bin = 44100.0 / std::floor(0.4 * 44100);
                double e = 0;
                for (double f = std::ceil(lo / bin) * bin; f < hi; f += bin) e += pw(y, t0, t0 + 0.4, f);
                return 10 * std::log10(e);
            };
            auto rms = [](const std::vector<float>& y) { double e = 0; for (const float v : y) e += (double) v * v; return 10 * std::log10(e); };
            double lvlRim = 0, ringRim = 0, lvlHead = 0, hiHead = 0;
            const int vels[] = { 60, 90, 120 };
            for (const int v : vels)
            {
                const auto r0 = play(false, "snare1_rim", v), r1 = play(true, "snare1_rim", v);
                lvlRim += (rms(r1) - rms(r0)) / 3;
                ringRim += ((bandDb(r1, 1500, 3000) - rms(r1)) - (bandDb(r0, 1500, 3000) - rms(r0))) / 3;
                const auto h0 = play(false, "snare1", v, true), h1 = play(true, "snare1", v, true);
                lvlHead += (rms(h1) - rms(h0)) / 3;
                hiHead += ((bandDb(h1, 1500, 3000) - rms(h1)) - (bandDb(h0, 1500, 3000) - rms(h0))) / 3;
            }
            // a check again since 2026-12-24 (kWoodTone's crack and noise for the refitted Snare: -7.8 dB at 0.3 dB)
            check(std::abs(lvlRim) < 1.5 && ringRim < -1.5, "Wood Hoops: the Snare's rim shot without the metal ring (1.5-3 kHz "
                                                                + juce::String(ringRim, 1) + " dB) at its die-cast loudness ("
                                                                + juce::String(lvlRim, 2) + " dB)");
            // the head with the wires off since 2026-12-24 (held since 2026-12-22): wood darkens the head's own tones; with
            // the refitted Snare's wires on, their noise carries its 1.5-3 kHz and the change is -0.01 dB (wires off -1.6 dB)
            check(std::abs(lvlHead) < 0.5 && hiHead < -0.5, "Wood Hoops: the Snare's head a little darker, wires off (1.5-3 kHz "
                                                                + juce::String(hiHead, 2) + " dB) at its loudness ("
                                                                + juce::String(lvlHead, 2) + " dB)");
            // the toms' purpleheart from its material (Kris, 2027-01-01, ladders *_RimShot_Purpleheart_NEW; Drum::setHoopMaterial):
            // each tom's rim shot darker on top where its crack is (the softer contact: 3-12 kHz over its first 5 ms, L + R, 60/90/120;
            // over 30 ms the head's own attack fills it since the rim shot's head part is the head hit, setTomRim)
            // at about its die-cast loudness (nothing trimmed: it comes out so), and its head hits as on die-cast, bit for bit
            auto attackDb = [&](const std::vector<float>& y, double lo, double hi) {
                const double t0 = 100.0 / 44100.0, bin = 25.0;   // finer than the window's bins: its spectrum as a whole
                double e = 0;
                for (double f = std::ceil(lo / bin) * bin; f < hi; f += bin) e += pw(y, t0, t0 + 0.005, f);
                return 10 * std::log10(e);
            };
            juce::String tomLv;
            bool tomOk = true;
            for (const char* t : { "tom1", "tom2", "tom3", "tom4", "tom5", "tom6" })
            {
                double lv = 0, top = 0;
                bool headSame = true;
                for (const int v : vels)
                {
                    auto playT = [&](bool wood, bool rim) {
                        Host hh(44100, 256);
                        hh.set((juce::String(t) + "_hoops").toRawUTF8(), wood ? 1.0f : 0.0f);
                        hh.set((juce::String(t) + "_hit_variation").toRawUTF8(), 0.0f);
                        auto y = hh.play({ { 100, kRows[(size_t) rowIndex((juce::String(t) + (rim ? "_rim" : "")).toRawUTF8())].defaultNote, v } }, 44100, 256);
                        for (size_t i = 0; i < y.size() && i < hh.lastRight.size(); ++i) y[i] += hh.lastRight[i];   // both channels
                        return y;
                    };
                    const auto r0 = playT(false, true), r1 = playT(true, true);
                    lv += (rms(r1) - rms(r0)) / 3;
                    top += (attackDb(r1, 3000, 12000) - attackDb(r0, 3000, 12000)) / 3;
                    headSame = headSame && playT(false, false) == playT(true, false);
                }
                tomOk = tomOk && headSame && std::abs(lv) < 1.0 && top < -1.5;
                tomLv << t << " " << juce::String(top, 1) << " at " << juce::String(lv, 2) << (headSame ? "" : " head differs") << "  ";
            }
            // the toms' rim shots (Kris, 2027-01-01, Drum::setTomRim): the drum's tone in a rim shot (60-1200 Hz, 30-300 ms)
            // follows the head hit's from velocity to velocity (its steps 42 -> 127 and 85 -> 127 within 2 dB of the head's)
            {
                auto ringDb = [&](const std::vector<float>& y) {
                    const double t0 = 100.0 / 44100.0 + 0.03, bin = 44100.0 / std::floor(0.27 * 44100);
                    double e = 0;
                    for (double f = std::ceil(60 / bin) * bin; f < 1200; f += bin) e += pw(y, t0, t0 + 0.27, f);
                    return 10 * std::log10(e);
                };
                juce::String got;
                bool ok = true;
                for (const char* t : { "tom1", "tom2", "tom3", "tom4", "tom5", "tom6" })
                {
                    double rim[3] = {}, head[3] = {};
                    const int vs[3] = { 42, 85, 127 };
                    for (int i = 0; i < 3; ++i)
                        for (const bool isRim : { false, true })
                        {
                            Host hh(44100, 256);
                            hh.set((juce::String(t) + "_hit_variation").toRawUTF8(), 0.0f);
                            const auto y = hh.play({ { 100, kRows[(size_t) rowIndex((juce::String(t) + (isRim ? "_rim" : "")).toRawUTF8())].defaultNote, vs[i] } }, 44100, 256);
                            (isRim ? rim : head)[i] = ringDb(y);
                        }
                    const double d42 = (rim[0] - rim[2]) - (head[0] - head[2]), d85 = (rim[1] - rim[2]) - (head[1] - head[2]);
                    ok = ok && std::abs(d42) < 2.0 && std::abs(d85) < 2.0 && rim[0] < rim[1] && rim[1] < rim[2];
                    got << t << " " << juce::String(d42, 1) << "/" << juce::String(d85, 1) << "  ";
                }
                check(ok, "the toms' rim shots: the drum's tone rises with velocity as the head hit's (42/85 against 127, "
                              "rim shot less head: " + got.trim() + " dB)");
            }
            check(tomOk, "Wood Hoops: each tom's purpleheart rim shot darker on top (3-12 kHz, its first 5 ms) at its die-cast loudness, its head as on die-cast ("
                             + tomLv.trim() + " dB)");
        }
    }
    {
        // Tune +/-4 (Kris, 2026-12-06): the range, and a retuned head's decay and glide following its
        // tension: tighter rings shorter, slacker longer (the tail 0.5-1.0 s against the first 0.1 s)
        Host h0(44100, 256);
        const auto* rp = dynamic_cast<juce::RangedAudioParameter*>(h0.p->parameter("tom3_tune"));
        check(rp != nullptr && rp->getNormalisableRange().start == -4.0f && rp->getNormalisableRange().end == 4.0f,
              "Tune: -4 .. +4 semitones");
        auto tail = [](float semi) {
            Host h(44100, 256);
            h.set("tom3_tune", semi);
            h.set("tom3_hit_variation", 0.0f);
            const auto x = h.play({ { 100, kRows[(size_t) rowIndex("tom3")].defaultNote, 100 } }, 44100, 256);
            double a = 0, b = 0;
            for (int64_t i = 100; i < 100 + 4410; ++i) a += x[(size_t) i] * x[(size_t) i];
            for (int64_t i = 100 + 22050; i < 100 + 44100 && i < (int64_t) x.size(); ++i) b += x[(size_t) i] * x[(size_t) i];
            return 10 * std::log10((b + 1e-30) / (a + 1e-30));
        };
        const double tLo = tail(-4.0f), t0 = tail(0.0f), tHi = tail(4.0f);
        check(tHi < t0 - 1.0 && tLo > t0 + 1.0, "Tune: Tom 3's ring follows its tension (tail against attack " + juce::String(tLo, 1) + " / "
                                                    + juce::String(t0, 1) + " / " + juce::String(tHi, 1) + " dB at -4 / 0 / +4)");
    }
    {
        // Lug Detune (Kris, 2026-11-27): the toms and snares change, the bass drums don't, 0 is as before
        auto hit = [](const char* param, float v, int note) {
            Host h(44100, 256);
            h.set(param, v);
            return h.play({ { 100, note, 120 } }, 44100, 256);
        };
        const int tomNote = kRows[(size_t) rowIndex("tom3")].defaultNote, kickNote = kRows[(size_t) rowIndex("kick1")].defaultNote;
        const int gongNote = kRows[(size_t) rowIndex("gong")].defaultNote;
        check(hit("tom3_lug_detune", 1.0f, tomNote) != hit("tom3_lug_detune", 0.0f, tomNote)
                  && hit("gong_lug_detune", 1.0f, gongNote) != hit("gong_lug_detune", 0.0f, gongNote),
              "Lug Detune changes Tom 3 and the gong drum");
        check(hit("kick1_lug_detune", 1.0f, kickNote) == hit("kick1_lug_detune", 0.0f, kickNote),
              "Lug Detune leaves Kick 1 as it is (the bass drums don't get it)");
    }
    {
        // Per-lug tuning (Kris, 2026-12-25; plugin/dsp/Lugs.h, docs/LUGS.md): each tom lug of both heads, whole turns
        Host h(44100, 256);
        const int t3 = rowDrum("tom3"), t5 = rowDrum("tom5"), sn = rowDrum("snare1"), gd = rowDrum("gong"), o1 = rowDrum("octo1"), k1 = rowDrum("kick1");
        check(h.p->lugCount(t3) == 6 && h.p->lugCount(t5) == 8 && h.p->lugCount(sn) == 8 && h.p->lugCount(gd) == 8 && h.p->lugCount(o1) == 4
                  && h.p->lugCount(k1) == 0 && h.p->parameter("tom3_lug_top_6") != nullptr
                  && h.p->parameter("tom3_lug_bottom_6") != nullptr && h.p->parameter("tom3_lug_top_7") == nullptr
                  && h.p->parameter("tom5_lug_top_8") != nullptr && h.p->parameter("snare1_lug_bottom_8") != nullptr
                  && h.p->parameter("gong_lug_top_8") != nullptr && h.p->parameter("gong_lug_bottom_1") == nullptr
                  && h.p->parameter("octo1_lug_top_4") != nullptr && h.p->parameter("octo1_lug_bottom_1") == nullptr
                  && h.p->lugSingleHead(gd) && h.p->lugSingleHead(o1) && ! h.p->lugSingleHead(t3) && h.p->parameter("kick1_lug_top_1") == nullptr,
              "Lug turns: the toms' and the snares' lugs, top and bottom heads (Tom 3 6 a head, Floor Tom 1 8, the Snare 8); "
              "the gong drum's 8 and the octobans' 4, one head; none on the bass drums");
        auto play = [](const std::vector<std::pair<const char*, float>>& set) {
            Host hh(44100, 256);
            for (const auto& [id, v] : set) hh.set(id, v);
            return hh.play({ { 100, kRows[(size_t) rowIndex("tom3")].defaultNote, 110 } }, 44100, 256);
        };
        const auto y0 = play({});
        check(play({ { "tom3_lug_top_3", -2.0f }, { "tom3_lug_top_3", 0.0f } }) == y0,
              "Lug turns: turned and back to 0 before a hit, Tom 3 plays bit for bit as before");
        check(play({ { "tom3_lug_top_3", -2.0f } }) != y0, "Lug turns: one of Tom 3's lugs turned changes it");
        // the fundamental's move (the LUGS page's readout): the two heads' model (Lugs.cpp, 2026-12-26, d511344; Kris by ear)
        // -36 cents for the 5 o'clock lug 2 turns down on the 13", +13.5 for the bottom head's 7 o'clock lug (the bottom
        // head loosened passes through the batter's pitch, so the coupled fundamental can rise). The prototype (tools/fit/lugs,
        // one head with a flat share of the bottom) gave -20 and -15.4 until then
        h.set("tom3_lug_top_3", -2.0f);
        const float down = h.p->lugFundCents(t3);
        h.set("tom3_lug_top_3", 0.0f);
        h.set("tom3_lug_bottom_4", -2.0f);
        const float bottom = h.p->lugFundCents(t3);
        h.set("tom3_lug_bottom_4", 0.0f);
        const float none = h.p->lugFundCents(t3);
        check(std::abs(down + 36.1f) < 3.0f && std::abs(bottom - 13.5f) < 1.5f && std::abs(none) < 1e-6f,
              "Lug turns: Tom 3's fundamental moves as the two heads' model gives (one top lug 2 turns down " + juce::String(down, 1)
                  + " cents, one bottom lug " + juce::String(bottom, 1) + ", none 0)");
        // LUG DETUNE on a tom: its lugs turned by its random pattern (zero mean: the pitch stays within a few cents)
        h.set("tom3_lug_detune", 1.0f);
        const float rnd = h.p->lugFundCents(t3);
        h.set("tom3_lug_detune", 0.0f);
        check(std::abs(rnd) < 5.0f, "LUG DETUNE turns Tom 3's lugs at random, its pitch about where it was (" + juce::String(rnd, 1) + " cents)");
    }
    {
        // Shell Resonance (Kris, 2026-11-28; render 68, mockup 69): every drum has it, 0 .. 1, off by default
        Host h(44100, 256);
        bool all = true;
        for (const auto& info : kDrums)
        {
            auto* prm = h.p->parameter(juce::String(info.key) + "_shell");
            all = all && prm != nullptr && std::abs(prm->getNormalisableRange().start) < 1e-6f
                  && std::abs(prm->getNormalisableRange().end - 1.0f) < 1e-6f
                  && std::abs(prm->convertFrom0to1(prm->getDefaultValue())) < 1e-6f;
        }
        check(all, "Shell Resonance on all 15 drums, 0 .. 1, off (0) by default");
        bool asBefore = true;
        for (const auto& row : kRows)
        {
            double before = 0;
            for (const auto& t : kRowTrims)
                if (std::string(t.row) == row.id) before = t.db;
            asBefore = asBefore && rowTrimDb(row.id, 0.0) == before;
        }
        check(asBefore, "Shell Resonance off: every row's trim as before (kShellTrims add nothing)");
        auto hit = [](const char* key, float v) {
            Host hh(44100, 256);
            hh.set((juce::String(key) + "_shell").toRawUTF8(), v);
            return hh.play({ { 100, kRows[(size_t) rowIndex(key)].defaultNote, 120 } }, 44100, 256);
        };
        bool changes = true;
        for (const char* key : { "kick1", "snare1", "snare4", "tom3", "tom5", "gong", "octo2" })
            changes = changes && hit(key, 0.5f) != hit(key, 0.0f);
        check(changes, "Shell Resonance changes the bass drums, the snares, the toms, the gong drum and the octobans");

        // the engine: 0 is the drum alone, bit for bit; 0.5 puts the shell about 9 dB under a tom's
        // full-velocity hit and far lower on a bass drum; the ring ends (exact zeros once the drum has)
        const tympanis::KitData* kd = h.p->kitDataForTesting();
        if (kd != nullptr)
        {
            auto render = [&](int e, double setting, bool call, int n) {
                tympanis::Kit kit;
                kit.init(kd, true, false);
                kit.prepare(48000);
                // only the default kit's snares ring along (the copper snare's models, not in it, would add
                // their own sympathetic ring to the drum's sound and move the ratio)
                for (int m = 0; m < (int) kEngineDrums.size(); ++m)
                    if (std::string_view(kEngineDrums[(size_t) m].key).substr(0, 7) == "snarecu") kit.setSymActive(m, false);
                if (call) kit.setShellResonance(e, setting);
                kit.strike(e, 1.0, tympanis::Art::Head);
                std::vector<double> y((size_t) n);
                kit.render(y.data(), n);
                return y;
            };
            auto shellDb = [&](int e) {
                const auto dry = render(e, 0.0, false, 144000), wet = render(e, 0.5, true, 144000);
                double a = 0, b = 0;
                for (size_t i = 0; i < dry.size(); ++i) { a += (wet[i] - dry[i]) * (wet[i] - dry[i]); b += dry[i] * dry[i]; }
                return 10 * std::log10(a / b);
            };
            const int tom3 = kDrums[(size_t) drumIndex("tom3")].engine, kick1 = kDrums[(size_t) drumIndex("kick1")].engine;
            check(render(tom3, 0.0, true, 48000) == render(tom3, 0.0, false, 48000), "Shell Resonance 0: Tom 3 bit for bit as without it");
            const double t = shellDb(tom3), k = shellDb(kick1);
            check(t > -10.5 && t < -7.5, "Shell Resonance 0.5: Tom 3's shell " + juce::String(t, 1) + " dB under the drum (about -9)");
            check(k < -19.0, "Shell Resonance 0.5: Kick 1's shell " + juce::String(k, 1) + " dB under the drum (far less than a tom's)");
            const auto longer = render(tom3, 1.0, true, 48000 * 40);
            bool quiet = true;
            for (size_t i = longer.size() - 4800; i < longer.size(); ++i) quiet = quiet && longer[i] == 0.0;
            check(quiet, "Shell Resonance 1: Tom 3's shell stops ringing (exact zeros 40 s after the hit)");
        }
    }
    {
        // the layer blend (Kris, 2026-11-27): the attack's high end moves smoothly with velocity on
        // every drum, through the layers' midpoints and edges (the prototype's way jumped by up to
        // 15 dB there: the octobans' clicks); the plugin turns it on
        Host h(44100, 256);
        const tympanis::KitData* kd = h.p->kitDataForTesting();
        check(kd != nullptr, "the kit's data is loaded");
        if (kd != nullptr)
        {
            // the high end of the first 10 ms (second difference), re the hit's peak, in dB
            auto sweep = [&](int e, bool blend) {
                std::vector<double> att;
                tympanis::Kit kit;
                kit.init(kd, true, false);
                kit.prepare(44100);
                kit.setNoiseless(true);
                kit.drum(e).setLayerBlend(blend);
                std::vector<double> y(13230);
                for (double v = 0.02; v <= 1.0001; v += 0.005)
                {
                    kit.drum(e).reset();
                    kit.strike(e, v, tympanis::Art::Head);
                    std::fill(y.begin(), y.end(), 0.0);
                    kit.render(y.data(), (int) y.size());
                    double pk = 1e-30, hf = 0;
                    for (size_t i = 0; i < y.size(); ++i) pk = std::max(pk, std::abs(y[i]));
                    for (size_t i = 2; i < 441; ++i) hf = std::max(hf, std::abs(y[i] - 2 * y[i - 1] + y[i - 2]));
                    att.push_back(20 * std::log10(hf / pk + 1e-30));
                }
                double worst = 0;
                for (size_t i = 1; i < att.size(); ++i) worst = std::max(worst, std::abs(att[i] - att[i - 1]));
                return worst;
            };
            for (int e = 0; e < (int) kd->drums.size(); ++e)
            {
                const juce::String key = kd->drums[(size_t) e].key;
                if (key == "gong") continue;      // a gentle 5 dB step of its own, not the blend's
                const double off = sweep(e, false), on = sweep(e, true);
                check(on < 3.0, key + ": the attack moves smoothly with velocity (worst step " + juce::String(on, 1)
                                    + " dB; " + juce::String(off, 1) + " dB the prototype's way)");
            }
        }
    }
    {
        // the MIDI map (Kris, 2026-11-26): a channel per drum, notes per channel, map files
        auto drumOf = [](const char* key) {
            for (size_t d = 0; d < kDrums.size(); ++d)
                if (juce::String(kDrums[d].key) == key) return (int) d;
            return -1;
        };
        const int snare = drumOf("snare1"), kick = drumOf("kick1"), tom1 = drumOf("tom1");
        const int snareHead = rowIndex("snare1"), kickHead = rowIndex("kick1"), tom1Head = rowIndex("tom1");
        Host m(44100, 256);
        bool all10 = true;
        for (size_t d = 0; d < kDrums.size(); ++d) all10 = all10 && m.p->getDrumChannel((int) d) == 10;
        check(all10 && m.p->mapName() == "General MIDI" && ! m.p->mapModified() && m.p->mapFile() == juce::File()
                  && m.p->mapToJson() == TympanisProcessor::generalMidiJson(),
              "MIDI map: every drum on channel 10, General MIDI, unchanged");
        // a drum on its own channel plays there only; the others stay on 10
        m.p->setDrumChannel(snare, 2);
        const bool snareOn2 = peak(m.play({ { 100, 38, 110 } }, 4410, 256, 2)) > 0.01;
        Host m10(44100, 256);
        m10.p->setDrumChannel(snare, 2);
        const bool snareOn10 = peak(m10.play({ { 100, 38, 110 } }, 4410, 256, 10)) > 1e-6;
        const bool kickOn10 = peak(m10.play({ { 100, 36, 110 } }, 4410, 256, 10)) > 0.01;
        check(snareOn2 && ! snareOn10 && kickOn10 && m.p->mapModified(),
              "MIDI map: the Snare on channel 2 plays there and not on 10; Kick 1 still on 10; the map shows changed");
        // the same note on two channels: two drums
        Host sh(44100, 256);
        sh.p->setDrumChannel(tom1, 3);
        sh.p->setRowNote(tom1Head, kRows[(size_t) kickHead].defaultNote);
        check(sh.p->getRowNote(kickHead) == kRows[(size_t) kickHead].defaultNote && sh.p->getRowNote(tom1Head) == kRows[(size_t) kickHead].defaultNote,
              "MIDI map: Tom 1 on channel 3 can share Kick 1's note");
        // moving Tom 1 back to 10: it keeps the note, Kick 1's goes to none (the drum moved keeps its notes)
        sh.p->setDrumChannel(tom1, 10);
        check(sh.p->getRowNote(tom1Head) == kRows[(size_t) kickHead].defaultNote && sh.p->getRowNote(kickHead) == kNoteNone,
              "MIDI map: moving a drum onto a channel, its notes win a clash there");
        // SETTINGS: one channel for all overrides every drum's own; the first row keeps a clashed note
        Host all(44100, 256);
        all.p->setDrumChannel(tom1, 3);
        all.p->setRowNote(tom1Head, kRows[(size_t) kickHead].defaultNote);
        all.p->setMidiChannel(5);
        bool all5 = true;
        for (size_t d = 0; d < kDrums.size(); ++d) all5 = all5 && all.p->getDrumChannel((int) d) == 5;
        check(all5 && all.p->getMidiChannel() == 5 && all.p->getRowNote(kickHead) == kRows[(size_t) kickHead].defaultNote && all.p->getRowNote(tom1Head) == kNoteNone,
              "MIDI map: setting the channel for all puts every drum on it; the first row keeps a shared note");
        // MIDI learn takes the channel too (Kris, 2026-12-09): a note-on on any channel sets the row's
        // note and moves its drum there, its other rows keeping their notes; the note rule then clears
        // another drum's row on that channel and note; on the drum's own channel as before
        const int snareRim = rowIndex("snare1_rim"), snareSide = rowIndex("snare1_side");
        Host ln(44100, 256);
        ln.p->setDrumChannel(snare, 2);
        const int rim = ln.p->getRowNote(snareRim), side = ln.p->getRowNote(snareSide);
        ln.p->startMidiLearn(snareHead);
        const auto ly = ln.play({ { 100, 90, 100 } }, 4410, 256, 7);
        check(ln.p->midiLearnRow() == -1 && ln.p->getRowNote(snareHead) == 90 && ln.p->getDrumChannel(snare) == 7
                  && ln.p->getRowNote(snareRim) == rim && ln.p->getRowNote(snareSide) == side && peak(ly) > 0.01 && ln.p->mapModified(),
              "MIDI learn on another channel: the row takes the note, its drum moves to that channel (its other rows keep their notes), it plays; the map shows \" *\"");
        ln.p->setDrumChannel(snare, 2);
        ln.p->startMidiLearn(snareHead);
        ln.play({ { 100, kRows[(size_t) kickHead].defaultNote, 100 } }, 2048, 256, 10); // Kick 1's note on its channel
        check(ln.p->getDrumChannel(snare) == 10 && ln.p->getRowNote(snareHead) == kRows[(size_t) kickHead].defaultNote && ln.p->getRowNote(kickHead) == kNoteNone,
              "MIDI learn on another channel: the note rule clears another drum's row on that channel and note");
        ln.p->startMidiLearn(snareHead);
        ln.play({ { 100, 91, 100 } }, 2048, 256, 10);
        check(ln.p->getRowNote(snareHead) == 91 && ln.p->getDrumChannel(snare) == 10 && ln.p->midiLearnRow() == -1, "MIDI learn on the drum's own channel: as before");
        // session state: the drums' channels and the map's name
        Host sa(44100, 256);
        sa.p->setDrumChannel(snare, 4);
        sa.p->setRowNote(snareHead, 40);
        juce::MemoryBlock mb;
        sa.p->getStateInformation(mb);
        Host sb(44100, 256);
        sb.p->setStateInformation(mb.getData(), (int) mb.getSize());
        check(sb.p->getDrumChannel(snare) == 4 && sb.p->getDrumChannel(kick) == 10 && sb.p->getRowNote(snareHead) == 40
                  && sb.p->mapName() == "General MIDI" && sb.p->mapModified(),
              "state: each drum's channel and the map restored (General MIDI, changed)");
        // a session from before the drums' own channels: every drum on its saved channel
        auto xml = juce::AudioProcessor::getXmlFromBinary(mb.getData(), (int) mb.getSize());
        if (auto* map = xml != nullptr ? xml->getChildByName("MidiMap") : nullptr)
        {
            for (const auto& d : kDrums) map->removeAttribute(juce::String("ch_") + d.key);
            map->setAttribute("channel", 7);
            for (const char* a : { "name", "file", "base" }) map->removeAttribute(a);
        }
        juce::MemoryBlock old;
        if (xml != nullptr) juce::AudioProcessor::copyXmlToBinary(*xml, old);
        Host sc(44100, 256);
        sc.p->setStateInformation(old.getData(), (int) old.getSize());
        bool all7 = true;
        for (size_t d = 0; d < kDrums.size(); ++d) all7 = all7 && sc.p->getDrumChannel((int) d) == 7;
        check(all7 && sc.p->getMidiChannel() == 7 && sc.p->mapName() == "General MIDI",
              "state: an older session puts every drum on its saved channel");
        // map files: save, change, load back; a file that is not a map changes nothing
        const auto dir = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("ModalisHostTestMaps");
        dir.deleteRecursively();
        dir.createDirectory();
        const auto f = dir.getChildFile("Studio B.json");
        Host fm(44100, 256);
        fm.p->setDrumChannel(snare, 2);
        fm.p->setRowNote(kickHead, 33);
        const auto saved = fm.p->mapToJson();
        const bool wrote = fm.p->saveMapFile(f);
        const bool clean = wrote && ! fm.p->mapModified() && fm.p->mapName() == "Studio B" && fm.p->mapFile() == f;
        fm.p->useGeneralMidi();
        const bool gm = fm.p->mapToJson() == TympanisProcessor::generalMidiJson() && fm.p->mapName() == "General MIDI";
        const bool loaded = fm.p->loadMapFile(f);
        check(clean && gm && loaded && fm.p->mapToJson() == saved && fm.p->getDrumChannel(snare) == 2 && fm.p->getRowNote(kickHead) == 33
                  && ! fm.p->mapModified() && fm.p->mapName() == "Studio B",
              "MIDI map files: saved, General MIDI, loaded back the same (named after the file)");
        const auto junk = dir.getChildFile("not a map.json");
        junk.replaceWithText("{ \"hello\": 1 }");
        check(! fm.p->loadMapFile(junk) && fm.p->mapToJson() == saved && fm.p->mapName() == "Studio B",
              "MIDI map files: a file that is not a map is refused and changes nothing");
        dir.deleteRecursively();
    }
    {
        // block sizes: the same hits must give (nearly) the same audio at any host block size
        std::vector<std::tuple<int64_t, int, int>> ev;
        for (int k = 0; k < 24; ++k) ev.emplace_back(1000 + k * 3001, kRows[(size_t) (k * 7) % kRows.size()].defaultNote, 40 + (k * 13) % 88);
        std::vector<std::vector<float>> outs;
        for (int blk : { 1, 7, 64, 333, 512, 4096 })
        {
            Host h(48000, 512);
            outs.push_back(h.play(ev, 96000, blk));
            check(finite(outs.back()), "block size " + juce::String(blk) + ": finite output");
        }
        // the bank's 32-sample coefficient blocks and the noise draws follow the host's block
        // split, so compare the level (RMS in 10 ms windows) rather than the waveform
        auto rmsDb = [](const std::vector<float>& x, size_t a, size_t w) {
            double e = 0;
            for (size_t i = a; i < a + w; ++i) e += (double) x[i] * x[i];
            return 10 * std::log10(e / (double) w + 1e-30);
        };
        double worst = 0;
        const size_t w = 4800;   // 100 ms
        for (size_t i = 1; i < outs.size(); ++i)
            for (size_t a = 0; a + w <= outs[0].size(); a += w)
            {
                const double r = rmsDb(outs[0], a, w);
                if (r > -50) worst = std::max(worst, std::fabs(rmsDb(outs[i], a, w) - r));
            }
        check(worst < 0.5, "block sizes 1..4096: same level in every 100 ms window above -50 dBFS (max difference " + juce::String(worst, 3) + " dB)");
    }
    {
        // saved state: parameters, MIDI channel and notes
        Host a(44100, 256);
        a.p->setMidiChannel(3);
        a.p->setRowNote(0, 70);
        a.p->setRowNote(5, kNoteNone);
        if (auto* prm = a.p->parameter("tom2_tune")) prm->setValueNotifyingHost(prm->convertTo0to1(-1.25f));
        if (auto* prm = a.p->parameter("snare1_lug_detune")) prm->setValueNotifyingHost(0.75f);
        if (auto* prm = a.p->parameter("snare_buzz")) prm->setValueNotifyingHost(0.2f);
        juce::MemoryBlock mb;
        a.p->getStateInformation(mb);
        Host b(44100, 256);
        b.p->setStateInformation(mb.getData(), (int) mb.getSize());
        check(b.p->getMidiChannel() == 3, "state: MIDI channel restored");
        check(b.p->getRowNote(0) == 70 && b.p->getRowNote(5) == kNoteNone && b.p->getRowNote(2) == kRows[2].defaultNote, "state: notes restored (incl. NONE)");
        check(std::abs(b.p->parameterRaw("tom2_tune")->load() + 1.25f) < 1e-3f, "state: tom 2 tune restored");
        check(std::abs(b.p->parameterRaw("snare1_lug_detune")->load() - 0.75f) < 1e-3f, "state: the Snare's lug detune restored");
        check(std::abs(b.p->parameterRaw("snare_buzz")->load() - 0.2f) < 1e-3f, "state: snare buzz restored");
        const auto y = b.play({ { 10, 70, 127 } }, 4410, 256, 3);
        check(peak(y) > 0.01, "state: kick 1 plays on its new note and channel");
        Host c(44100, 256);
        c.p->setStateInformation(mb.getData(), (int) mb.getSize());
        const auto z = c.play({ { 10, kRows[5].defaultNote, 127 } }, 4410, 256, 3);
        check(peak(z) < 1e-30, "state: a row set to NONE plays nothing");
    }
    {
        // a note belongs to one row
        Host h(44100, 256);
        h.p->setRowNote(3, 38);                      // the Snare's rim shot takes the Snare's note
        check(h.p->getRowNote(3) == 38 && h.p->getRowNote(2) == kNoteNone, "a note given to another row moves (the old row is set to none)");
        const auto y = h.play({ { 10, 38, 127 } }, 8820, 256);
        check(peak(y) > 0.01, "the moved note plays its new row");
        // a saved state where two rows share a note: the first row keeps it
        juce::ValueTree root("ModalisState");
        root.appendChild(h.p->params.copyState(), nullptr);
        juce::ValueTree map("MidiMap");
        map.setProperty("channel", 10, nullptr);
        map.setProperty("tom1", 50, nullptr);
        map.setProperty("tom2", 50, nullptr);
        root.appendChild(map, nullptr);
        juce::MemoryBlock mb;
        h.p->copyXmlToBinary(*root.createXml(), mb);
        Host b(44100, 256);
        b.p->setStateInformation(mb.getData(), (int) mb.getSize());
        check(b.p->getRowNote(rowIndex("tom1")) == 50 && b.p->getRowNote(rowIndex("tom2")) == kNoteNone, "a saved state with a shared note: the first row keeps it");
    }
    {
        // Velocity Sensitivity (as Cymbalis): v = vf + s (v_in - vf), vf = 100/127
        const int note = kRows[2].defaultNote;    // the Snare
        auto hit = [note](float sens, int vel) {
            Host h(44100, 256);
            h.set("snare_buzz", 0.0f);
            h.set("snare1_vel_sens", sens);
            return h.play({ { 10, note, vel } }, 22050, 256);
        };
        Host d(44100, 256);
        auto* vs = d.p->parameter("snare1_vel_sens");
        check(vs != nullptr && std::abs(vs->getDefaultValue() - 1.0f) < 1e-6f && vs->getText(vs->getDefaultValue(), 8) == "100%",
              "velocity sensitivity per drum, default 100%");
        const double full127 = peak(hit(1.0f, 127)), full40 = peak(hit(1.0f, 40));
        const auto zero1 = hit(0.0f, 1), zero127 = hit(0.0f, 127), full100 = hit(1.0f, 100);
        double diff = 0;
        for (size_t i = 0; i < zero1.size(); ++i) diff = std::max(diff, (double) std::abs(zero1[i] - zero127[i]));
        check(diff < 1e-6 * peak(zero127), "velocity sensitivity 0%: velocity 1 and 127 play the same");
        double d100 = 0;
        for (size_t i = 0; i < zero1.size(); ++i) d100 = std::max(d100, (double) std::abs(zero127[i] - full100[i]));
        check(d100 < 1e-6 * peak(full100), "velocity sensitivity 0%: every hit plays as velocity 100");
        const double r100 = 20 * std::log10(full127 / full40);
        const double r50 = 20 * std::log10(peak(hit(0.5f, 127)) / peak(hit(0.5f, 40)));
        check(r100 > 6.0 && r50 > 0.5 && r50 < r100 - 1.0,
              "velocity sensitivity narrows the dynamics (velocity 127 vs 40: " + juce::String(r100, 1) + " dB at 100%, "
                  + juce::String(r50, 1) + " dB at 50%)");
        Host o(44100, 256);
        o.set("kick1_vel_sens", 0.0f);
        o.p->clearHits();
        o.play({ { 10, kRows[0].defaultNote, 20 }, { 300, kRows[2].defaultNote, 20 } }, 1024, 256);
        TympanisProcessor::HitEvent e1 {}, e2 {};
        const bool got = o.p->popHit(e1) && o.p->popHit(e2);
        check(got && std::abs(e1.velocity - 100.0f / 127.0f) < 1e-5f && std::abs(e2.velocity - 20.0f / 127.0f) < 1e-5f,
              "velocity sensitivity is per drum, and the editor sees the velocity played");
    }
    {
        // mixer: level, pan, main volume
        const int note = kRows[2].defaultNote;    // the Snare
        Host ref(44100, 256);
        ref.set("snare_buzz", 0.0f);
        const auto y0 = ref.play({ { 10, note, 127 } }, 22050, 256);
        const double p0 = peak(y0);
        // centred, a drum keeps its own image, each side at 0 dB: a roto-tom added to the kit, centred and at half pan
        // either way, where the near side gets sqrt(2 / (1 + r^2)), r = 10^(-4 x 0.5 / 20) (Kit::setDrumImage), and
        // nothing else. (Until 2026-12-26 a mono drum, the same on both sides at the centre: the roto-toms are faux
        // stereo since then, as every drum, so there is no mono drum left; before them the Popcorn Snare.)
        auto monoHost = [](Host& hm) {
            const int dr = hm.p->addDrum("roto10");
            int nn = -1;
            for (size_t rr = 0; rr < hm.p->rows().size(); ++rr)
                if (hm.p->rows()[rr].drum == dr && hm.p->rows()[rr].art == tympanis::Art::Head) nn = hm.p->getRowNote((int) rr);
            hm.set((juce::String(hm.p->drumInfo(dr).key) + "_pan").toRawUTF8(), 0.0f);
            if (nn < 0)   // an added drum's rows may have no note yet: give its head the first free one used here (65)
                for (size_t rr = 0; rr < hm.p->rows().size(); ++rr)
                    if (hm.p->rows()[rr].drum == dr && hm.p->rows()[rr].art == tympanis::Art::Head) { hm.p->setRowNote((int) rr, 65); nn = 65; }
            return std::make_pair(nn, juce::String(hm.p->drumInfo(dr).key));
        };
        std::vector<float> centreL, centreR;
        {
            Host refM(44100, 256);
            refM.set("snare_buzz", 0.0f);
            const int monoNote = monoHost(refM).first;
            centreL = refM.play({ { 10, monoNote, 127 } }, 22050, 256);
            centreR = refM.lastRight;
            const double pM = std::max(peak(centreL), peak(centreR));
            const double r = std::pow(10.0, -4.0 * 0.5 / 20.0), k = std::sqrt(2.0 / (1.0 + r * r));
            double dnear = 0;
            for (const float pan : { -0.5f, 0.5f })
            {
                Host hp(44100, 256);
                hp.set("snare_buzz", 0.0f);
                const auto mh = monoHost(hp);
                hp.set((mh.second + "_pan").toRawUTF8(), pan);
                const auto yl = hp.play({ { 10, mh.first, 127 } }, 22050, 256);
                const auto& nearY = pan < 0 ? yl : hp.lastRight;
                const auto& own = pan < 0 ? centreL : centreR;
                for (size_t i = 0; i < own.size() && i < nearY.size(); ++i) dnear = std::max(dnear, std::abs((double) nearY[i] - k * own[i]));
            }
            check(pM > 0.01 && dnear < 1e-5 * pM,
                  "centre pan: a drum's own image, each side at 0 dB (half pan's near side the centre's x " + juce::String(k, 4)
                      + ", max difference " + juce::String(dnear / pM, 9) + " of the peak)");
        }
        Host off(44100, 256);
        off.set("snare1_level", -60.0f);
        off.set("snare_buzz", 0.0f);                 // else the other snare models buzz along, on their own channels
        check(peak(off.play({ { 10, note, 127 } }, 22050, 256)) < 1e-30, "level at the bottom (-inf): the drum is silent");
        Host left(44100, 256);
        left.set("snare1_pan", -1.0f);
        left.set("snare_buzz", 0.0f);
        const auto yl = left.play({ { 10, note, 127 } }, 22050, 256);
        {
            // the player's image (Kris, 2026-11-27): hard left still reaches the right, about 4 dB down
            // (a little more with the far side's high cut), 0.4 ms later; the left +1.6 dB (power kept)
            const auto& yr = left.lastRight;
            auto rms = [](const std::vector<float>& x) { double e = 0; for (float v : x) e += (double) v * v; return std::sqrt(e / (double) x.size()); };
            auto onset = [](const std::vector<float>& x, double thr) { for (size_t i = 0; i < x.size(); ++i) if (std::abs(x[i]) > thr) return (int) i; return -1; };
            // a stereo drum (the Snare): its own R / L balance at the centre taken out, so the check reads the pan alone
            Host mid(44100, 256);
            mid.set("snare1_pan", 0.0f);
            mid.set("snare_buzz", 0.0f);
            const auto ym = mid.play({ { 10, note, 127 } }, 22050, 256);
            const double ownDb = 20 * std::log10(rms(mid.lastRight) / rms(ym));
            const double farDb = 20 * std::log10(rms(yr) / rms(yl)) - ownDb;
            const int lag = onset(yr, 1e-3 * peak(yr)) - onset(yl, 1e-3 * peak(yl));
            check(farDb < -4.0 && farDb > -6.5, "hard left: the right channel " + juce::String(farDb, 2) + " dB under the left (4 dB, plus the far side's high cut; the drum's own balance "
                                                     + juce::String(ownDb, 2) + " dB taken out)");
            check(std::abs(lag - 18) <= 2, "hard left: the right channel " + juce::String(lag) + " samples later (0.4 ms at 44.1 kHz: 18)");
            check(std::abs(20 * std::log10(peak(yl) / p0) - 1.56) < 0.3, "hard left: the left +1.6 dB (" + juce::String(20 * std::log10(peak(yl) / p0), 2) + " dB)");
        }
        {
            // each drum's default pan, from the player's seat (KitMap.h kDefaultPans, render 58)
            Host dflt(44100, 256);
            bool all = true;
            for (const auto& dp : kDefaultPans)
                if (auto* prm = dflt.p->parameter(juce::String(dp.drum) + "_pan"))
                    all = all && std::abs(prm->convertFrom0to1(prm->getDefaultValue()) - dp.pan) < 1e-4f
                              && std::abs(prm->convertFrom0to1(prm->getValue()) - dp.pan) < 1e-4f;
                else
                    all = false;
            check(all && defaultPan("tom1") < 0 && defaultPan("tom5") > 0 && defaultPan("snare1") == 0.0f,
                  "default pans: every drum where the player hears it (Tom 1 left, Floor Tom 1 right, the Snare centred)");
        }
        {
            // a centred pan that arrives with a float residue is the centre exactly
            Host tiny(44100, 256);
            tiny.set("snare_buzz", 0.0f);
            const auto mh = monoHost(tiny);
            tiny.set((mh.second + "_pan").toRawUTF8(), 1e-6f);
            const auto yt = tiny.play({ { 10, mh.first, 127 } }, 22050, 256);
            double dt = 0;
            for (size_t i = 0; i < yt.size() && i < centreL.size(); ++i)
                dt = std::max({ dt, (double) std::abs(yt[i] - centreL[i]), (double) std::abs(tiny.lastRight[i] - centreR[i]) });
            check(dt == 0.0 && yt.size() == centreL.size(), "a pan of 1e-6 is the centre: the same bits as centred (max difference " + juce::String(dt, 12) + ")");
        }
        {
            // WIDTH (Kris, 2026-12-27, mockup WIDTH_in_PAN E; Kit::setDrumWidth): the drum's side times the width before the
            // pan, its middle as it is. 100 % the same bits as before (the default); 0 % mono (L and R the same bits); 200 %
            // twice the side; 50 % half; and panned, the narrowed image placed by the pan as before (at 0 % both channels
            // carry the middle, the far one 4 dB down at hard pan as a mono drum's)
            const auto widthRun = [&](float w, float pan) {
                Host hw(44100, 256);
                hw.set("snare_buzz", 0.0f);
                const auto m = monoHost(hw);
                hw.set((m.second + "_width").toRawUTF8(), w);
                hw.set((m.second + "_pan").toRawUTF8(), pan);
                auto y = hw.play({ { 10, m.first, 127 } }, 22050, 256);
                return std::make_pair(y, hw.lastRight);
            };
            const auto w1 = widthRun(1.0f, 0.0f), w0 = widthRun(0.0f, 0.0f), w2 = widthRun(2.0f, 0.0f), wh = widthRun(0.5f, 0.0f);
            const bool same = w1.first == centreL && w1.second == centreR;
            double dMid = 0, d2 = 0, dh = 0, side1 = 0;
            for (size_t i = 0; i < w1.first.size(); ++i)
            {
                const double m1 = 0.5 * ((double) w1.first[i] + w1.second[i]), s1 = 0.5 * ((double) w1.first[i] - w1.second[i]);
                dMid = std::max({ dMid, std::abs(0.5 * ((double) w2.first[i] + w2.second[i]) - m1), std::abs((double) w0.first[i] - m1) });
                d2 = std::max(d2, std::abs(0.5 * ((double) w2.first[i] - w2.second[i]) - 2 * s1));
                dh = std::max(dh, std::abs(0.5 * ((double) wh.first[i] - wh.second[i]) - 0.5 * s1));
                side1 = std::max(side1, std::abs(s1));
            }
            const bool mono = w0.first == w0.second;
            const auto p0w = widthRun(0.0f, 1.0f);
            double nearE = 0, farE = 0;
            for (size_t i = 0; i < p0w.first.size(); ++i) { farE += (double) p0w.first[i] * p0w.first[i]; nearE += (double) p0w.second[i] * p0w.second[i]; }
            const double farDb = 10 * std::log10(farE / nearE);
            check(same && mono && side1 > 1e-3 && dMid < 1e-6 && d2 < 1e-6 && dh < 1e-6 && std::abs(farDb + 4.0) < 1.5,
                  "WIDTH: 100 % the same bits as before; 0 % mono (L and R the same bits); 200 % twice the side, 50 % half, the middle as "
                  "it is (largest differences " + juce::String(dMid, 9) + ", " + juce::String(d2, 9) + ", " + juce::String(dh, 9)
                      + "); 0 % at hard right: the far channel " + juce::String(farDb, 1) + " dB, as a mono drum's");
            // kept with the session
            Host a(44100, 256);
            a.set("tom3_width", 1.37f);
            juce::MemoryBlock mb;
            a.p->getStateInformation(mb);
            Host b(44100, 256);
            b.p->setStateInformation(mb.getData(), (int) mb.getSize());
            const auto* wb = b.p->parameter("tom3_width");
            check(wb != nullptr && std::abs(wb->convertFrom0to1(wb->getValue()) - 1.37f) < 0.006f && b.p->parameter("tom1_width") != nullptr
                      && std::abs(b.p->parameter("tom1_width")->convertFrom0to1(b.p->parameter("tom1_width")->getValue()) - 1.0f) < 1e-6f,
                  "WIDTH is kept with the session (Tom 3 at 137 %, the others at 100 %)");
        }
        Host vol(44100, 256);
        vol.set("main_volume", -6.0f);
        vol.set("snare_buzz", 0.0f);
        vol.set("snare1_level", -6.0f);
        const double r = peak(vol.play({ { 10, note, 127 } }, 22050, 256)) / p0;
        check(std::abs(20 * std::log10(r) + 12.0) < 1.0, "main volume -6 dB and level -6 dB: -12 dB (" + juce::String(20 * std::log10(r), 2) + " dB)");
    }
    {
        // drum controls act on the sound
        auto crossings = [](const std::vector<float>& x, size_t a, size_t b) {
            int c = 0;
            for (size_t i = a + 1; i < b; ++i) c += (x[i - 1] < 0) != (x[i] < 0);
            return c;
        };
        auto energy = [](const std::vector<float>& x, size_t a, size_t b) {
            double e = 0;
            for (size_t i = a; i < b; ++i) e += (double) x[i] * x[i];
            return e;
        };
        const int tom3 = kRows[(size_t) rowIndex("tom3")].defaultNote;
        Host a(44100, 256), big(44100, 256), longd(44100, 256), centre(44100, 256), rim(44100, 256), shallow(44100, 256);
        big.set("tom3_size", 12.0f);
        shallow.set("tom3_size", 6.0f);
        longd.set("tom3_decay", 3.0f);
        centre.set("tom3_strike_pos", 0.05f);
        rim.set("tom3_strike_pos", 0.85f);
        const auto ya = a.play({ { 0, tom3, 110 } }, 66150, 256);
        const auto yb = big.play({ { 0, tom3, 110 } }, 66150, 256);
        const auto yd = longd.play({ { 0, tom3, 110 } }, 66150, 256);
        const auto yc = centre.play({ { 0, tom3, 110 } }, 66150, 256);
        const auto yr = rim.play({ { 0, tom3, 110 } }, 66150, 256);
        const auto ys = shallow.play({ { 0, tom3, 110 } }, 66150, 256);
        // the ring after the attack: the fundamental's group (its pitch follows the depth)
        check(crossings(ys, 22050, 66150) > crossings(ya, 22050, 66150) && crossings(ya, 22050, 66150) > crossings(yb, 22050, 66150),
              "tom 3 depth 6\" / 10\" / 12\": its ring lower as the shell deepens (zero crossings " + juce::String(crossings(ys, 22050, 66150)) + ", "
                  + juce::String(crossings(ya, 22050, 66150)) + ", " + juce::String(crossings(yb, 22050, 66150)) + ")");
        check(energy(yd, 22050, 66150) > 2.0 * energy(ya, 22050, 66150), "tom 3 decay 3x: more sound 0.5..1.5 s after the hit");
        check(crossings(yr, 441, 22050) > crossings(yc, 441, 22050),
              "tom 3 strike near the rim is brighter than at the centre (zero crossings " + juce::String(crossings(yr, 441, 22050)) + " vs " + juce::String(crossings(yc, 441, 22050)) + ")");
    }
    {
        // strike position by frequency (Kris, 2026-12-29; plugin/dsp/StrikeShapes.h): each snare's edge hit (0.95) against
        // its centre hit (0), the first 300 ms, wires on and off: soft (velocity 40) about level to 2 dB under, hard (127)
        // about 5 dB under; the toms, the octobans and the roto-toms the same (no wires; not the gong drum, its edge as
        // approved); the default's bits as without the tables (the same-bits renders)
        for (const char* type : { "snare1", "snare4", "snarepic", "snarecu", "tom1", "tom2", "tom3", "tom4", "tom5", "tom6", "tom15",
                                  "octo1", "octo2", "octo3", "octo4", "roto8", "roto10", "roto12" })
            for (const int wires : { 1, 0 })
            {
                const bool snare = std::string(type).rfind("snare", 0) == 0;
                if (! snare && wires == 0) continue;
                double lv[2][2] {};
                for (int pi = 0; pi < 2; ++pi)
                    for (int vi = 0; vi < 2; ++vi)
                    {
                        Host hh(44100, 256);
                        const int d = hh.p->addDrum(type);
                        int head = -1;
                        for (size_t rr = 0; rr < hh.p->rows().size(); ++rr)
                            if (hh.p->rows()[rr].drum == d && hh.p->rows()[rr].art == tympanis::Art::Head) head = (int) rr;
                        if (head < 0) continue;
                        hh.p->setRowNote(head, 65);
                        const juce::String k(hh.p->drumInfo(d).key);
                        hh.set((k + "_strike_pos").toRawUTF8(), pi == 0 ? 0.0f : 0.95f);
                        hh.set((k + "_hit_variation").toRawUTF8(), 0.0f);
                        if (snare) hh.set((k + "_snares").toRawUTF8(), (float) wires);
                        hh.set("snare_buzz", 0.0f);
                        const auto y = hh.play({ { 0, 65, vi == 0 ? 40 : 127 } }, 13230, 256);
                        double e = 0;
                        for (size_t i = 0; i < y.size(); ++i) e += (double) y[i] * y[i] + (double) hh.lastRight[i] * hh.lastRight[i];
                        lv[pi][vi] = 10 * std::log10(e + 1e-30);
                    }
                const double soft = lv[1][0] - lv[0][0], hard = lv[1][1] - lv[0][1];
                check(soft > -3.0 && soft < 0.5 && hard > -6.5 && hard < -3.5,
                      juce::String(type) + (! snare ? "" : wires ? " wires on" : " wires off") + ": the edge hit under the centre's, velocity 40 "
                          + juce::String(soft, 1) + " dB, 127 " + juce::String(hard, 1) + " dB (strike position by frequency)");
            }
    }
    {
        // tail: the kit falls silent, 29 s after the hits. With Shell Resonance at 0.5 Floor Tom 2's
        // tail rings longer (a head mode on one of its shell's; Kris, 2026-11-28, kept as heard
        // in render 68): 39 s.
        Host h(44100, 512);
        const auto y = h.play({ { 0, 41, 127 }, { 0, 36, 127 }, { 0, 64, 127 } }, 44100 * 30, 512);
        check(peak(y, y.size() - 44100) < 2e-5, "silent 29 s after a hit, below -94 dBFS (" + juce::String(20 * std::log10(peak(y, y.size() - 44100) + 1e-30), 1) + " dBFS)");
        Host hs(44100, 512);
        for (const char* p : { "tom6_shell", "kick1_shell", "gong_shell" }) hs.set(p, 0.5f);
        const auto ys = hs.play({ { 0, 41, 127 }, { 0, 36, 127 }, { 0, 64, 127 } }, 44100 * 40, 512);
        check(peak(ys, ys.size() - 44100) < 2e-5, "silent 39 s after a hit with Shell Resonance 0.5, below -94 dBFS (" + juce::String(20 * std::log10(peak(ys, ys.size() - 44100) + 1e-30), 1) + " dBFS)");
    }
    headroomChecks();
    {
        // the editor's hits: one event per strike, the row and velocity
        Host h(44100, 256);
        h.p->clearHits();
        h.play({ { 10, kRows[(size_t) rowIndex("tom3")].defaultNote, 100 }, { 300, kRows[(size_t) rowIndex("tom3_rim")].defaultNote, 64 }, { 400, 120, 127 } }, 2048, 256);
        TympanisProcessor::HitEvent e {};
        std::vector<TympanisProcessor::HitEvent> got;
        while (h.p->popHit(e)) got.push_back(e);
        check(got.size() == 2 && got[0].row == rowIndex("tom3") && got[1].row == rowIndex("tom3_rim") && std::abs(got[0].velocity - 100.0f / 127.0f) < 1e-3f,
              "hits for the editor: one per strike, with its row and velocity (" + juce::String((int) got.size()) + " events)");
        // a full FIFO drops events, never blocks
        std::vector<std::tuple<int64_t, int, int>> many;
        for (int i = 0; i < 100; ++i) many.push_back({ i, kRows[0].defaultNote, 100 });
        h.play(many, 256, 256);
        int n = 0;
        while (h.p->popHit(e)) ++n;
        check(n == TympanisProcessor::hitFifoSize, "hits: a full FIFO keeps " + juce::String(TympanisProcessor::hitFifoSize) + " (" + juce::String(n) + ")");
    }
    {
        // MIDI learn: the next note-on goes to the row, and plays it
        Host h(44100, 256);
        h.p->startMidiLearn(20);
        const auto y = h.play({ { 10, 99, 127 } }, 4410, 256);
        check(h.p->getRowNote(20) == 99 && h.p->midiLearnRow() == -1 && peak(y) > 0.01, "MIDI learn: the next note goes to the row and plays it");
        h.p->startMidiLearn(20);
        h.play({ { 10, 98, 127 } }, 256, 256, 1);
        check(h.p->getRowNote(20) == 98 && h.p->midiLearnRow() == -1 && h.p->getDrumChannel(kRows[20].drum) == 1,
              "MIDI learn: a note on another channel is learned too, and moves the drum to it");
    }
    {
        // the editor's state: page, drum and size are saved with the session
        Host a(44100, 256);
        check(a.p->editorPage() == 1, "a new instance opens on the KIT page");
        a.p->setEditorPage(2);
        a.p->setSelectedDrum(11);
        a.p->setEditorSize(1200, 800);
        juce::MemoryBlock mb;
        a.p->getStateInformation(mb);
        Host b(44100, 256);
        b.p->setStateInformation(mb.getData(), (int) mb.getSize());
        check(b.p->editorPage() == 2 && b.p->selectedDrum() == 11 && b.p->editorSize() == juce::Point<int>(1200, 800),
              "state: the editor's page, drum and size restored");
        {
            // SETTINGS (page 3) and the shells' finish: saved with the session, not a parameter
            Host c(44100, 256);
            check(c.p->drumFinish() == 0, "the shells' finish starts green");
            const int nParams = c.p->getParameters().size();
            c.p->setEditorPage(3);
            c.p->setDrumFinish(1);
            juce::MemoryBlock mc;
            c.p->getStateInformation(mc);
            Host d(44100, 256);
            d.p->setStateInformation(mc.getData(), (int) mc.getSize());
            check(d.p->editorPage() == 3 && d.p->drumFinish() == 1 && d.p->getParameters().size() == nParams,
                  "state: the SETTINGS page and Antique Maple restored (no parameter added)");
            {
                // Brown Fade (Kris, 2026-11-28): saved and restored too
                c.p->setDrumFinish(2);
                juce::MemoryBlock mf;
                c.p->getStateInformation(mf);
                Host f(44100, 256);
                f.p->setStateInformation(mf.getData(), (int) mf.getSize());
                check(f.p->drumFinish() == 2, "state: Brown Fade restored");
                // Violet Shade (Kris, 2026-11-28, mockup 101 A)
                c.p->setDrumFinish(3);
                juce::MemoryBlock mv;
                c.p->getStateInformation(mv);
                Host v(44100, 256);
                v.p->setStateInformation(mv.getData(), (int) mv.getSize());
                check(v.p->drumFinish() == 3, "state: Violet Shade restored");
            }
            // a session saved before the finish existed: green
            auto xml = juce::AudioProcessor::getXmlFromBinary(mc.getData(), (int) mc.getSize());
            if (auto* ui = xml != nullptr ? xml->getChildByName("Editor") : nullptr) ui->removeAttribute("finish");
            juce::MemoryBlock old;
            if (xml != nullptr) juce::AudioProcessor::copyXmlToBinary(*xml, old);
            b.p->setDrumFinish(1);
            b.p->setStateInformation(old.getData(), (int) old.getSize());
            check(b.p->drumFinish() == 0, "state: a session with no finish saved opens green");
            d.p->setEditorPage(7);
            d.p->setDrumFinish(5);
            check(d.p->editorPage() == 4 && d.p->drumFinish() == 3, "editor page and finish are clamped to 0-4 (4: CYMBAL) and 0-3");
            d.p->setDrumFinish(1);
            d.p->setEditorPage(3);
            std::unique_ptr<juce::AudioProcessorEditor> de(d.p->createEditor());
            auto* te = dynamic_cast<TympanisEditor*>(de.get());
            using tympanis::ui::Content;
            check(te != nullptr && te->content().wireView(Content::drumPage)->currentFinish() == tympanis::ui::wire::Finish::natural
                      && te->content().wireView(Content::kitPage)->currentFinish() == tympanis::ui::wire::Finish::natural
                      && te->content().wireView(Content::tuningPage)->currentFinish() == tympanis::ui::wire::Finish::natural,
                  "the editor opens with the saved finish on every page");
            // the edit mode's FINISH (Kris, 2026-12-17): the four finishes as tiles, 240 x 214, beside + ADD; a click chooses
            {
                te->content().showPage(Content::kitPage);
                te->content().setEditingForTest(true, false);
                te->content().openFinishMenuForTest();
                auto* fp = te->content().popupForTest();
                const bool shape = fp != nullptr && fp->getBounds() == juce::Rectangle<int>(330, 376, 12 + 4 * 240 + 3 * 20 + 12, 238);
                if (fp != nullptr)
                    clickAt(te->content(), { 330 + 12 + 3 * 260 + 120, 376 + 12 + 200 });   // VIOLET SHADE's name
                check(shape && d.p->drumFinish() == 3 && te->content().popupForTest() == nullptr,
                      "the edit mode's FINISH: four tiles beside + ADD (330,376, 1044 x 238); a click chooses the finish and closes");
                te->content().setEditingForTest(false, false);
                te->content().showPage(Content::settingsPage);
            }
            te->content().setFinish(2);
            check(d.p->drumFinish() == 2 && te->content().wireView(Content::kitPage)->currentFinish() == tympanis::ui::wire::Finish::fade,
                  "choosing Brown Fade on SETTINGS sets it for the session and the drawings");
            te->content().setFinish(0);
            check(d.p->drumFinish() == 0 && te->content().wireView(Content::kitPage)->currentFinish() == tympanis::ui::wire::Finish::green,
                  "choosing a finish on SETTINGS sets it for the session and the drawings");
        }
        {
            // the KIT page: a drum played becomes the selected drum; on the DRUM page it does not
            Host k(44100, 256);
            k.p->setEditorPage(1);
            k.p->setSelectedDrum(8);
            std::unique_ptr<juce::AudioProcessorEditor> ke(k.p->createEditor());
            auto* kt = dynamic_cast<TympanisEditor*>(ke.get());
            const int row = rowIndex("tom1"), tom1 = tympanis::kRows[(size_t) row].drum;
            k.play({ { 10, k.p->getRowNote(row), 100 } }, 2048, 256);
            kt->content().refresh();
            const bool kitSel = k.p->selectedDrum() == tom1;
            kt->content().showPage(tympanis::ui::Content::drumPage);
            const int gongRow = rowIndex("gong");
            k.play({ { 10, k.p->getRowNote(gongRow), 100 } }, 2048, 256);
            kt->content().refresh();
            check(kitSel && k.p->selectedDrum() == tom1, "KIT page: playing a drum selects it; the DRUM page keeps its drum");
        }
        // the editor opens, on the saved page, and closes
        std::unique_ptr<juce::AudioProcessorEditor> ed(b.p->createEditor());
        check(ed != nullptr && ed->getWidth() == 1200 && ed->getHeight() == 800, "the editor opens at the saved size");
        // with no saved size: 1104 x 736, smaller on a small screen (as Cymbalis)
        using tympanis::ui::editorOpeningWidth;
        check(editorOpeningWidth(1920, 1080, 1536) == 1104 && editorOpeningWidth(2560, 1440, 1536) == 1104
                  && editorOpeningWidth(1440, 900, 1536) == 1050 && editorOpeningWidth(1280, 800, 1536) == 960,
              "opening size with no saved size: 1104 wide, smaller on small screens, never below 960 ("
                  + juce::String(editorOpeningWidth(1440, 900, 1536)) + " on 1440 x 900)");
        {
            Host fresh(44100, 256);
            std::unique_ptr<juce::AudioProcessorEditor> fe(fresh.p->createEditor());
            check(fe != nullptr && fe->getWidth() * 2 == fe->getHeight() * 3 && fe->getWidth() <= 1104 && fe->getWidth() >= 960,
                  "a new editor opens at most 1104 x 736, at 3:2: " + juce::String(fe ? fe->getWidth() : 0) + " x " + juce::String(fe ? fe->getHeight() : 0));
        }
        ed.reset();
        check(b.p->getParameters().size() == 2, "the editor adds no parameters (2)");
    }
    {
        // The drums through a pool (test-only thread count): the same bits as one thread, over a busy
        // sequence (every row, groups on one sample, flams a few samples apart, rolls) with the
        // snare buzz up, uneven lug tension and levels and pans moving (the gains ramping), at
        // 64-sample blocks (several runs per block) and 256.
        std::vector<std::tuple<int64_t, int, int>> ev;
        juce::Random rnd(20261125);
        for (int64_t t = 441; t < 44100 * 3; t += 441 + rnd.nextInt(6000))
        {
            const int kind = rnd.nextInt(4);
            const int hits = kind == 0 ? 3 + rnd.nextInt(6) : kind == 1 ? 2 : 1;
            for (int k = 0; k < hits; ++k)
                ev.emplace_back(t + (kind == 1 ? k * (1 + rnd.nextInt(40)) : 0), kRows[(size_t) rnd.nextInt((int) kRows.size())].defaultNote,
                                30 + rnd.nextInt(98));
        }
        std::stable_sort(ev.begin(), ev.end(), [](auto& x, auto& y) { return std::get<0>(x) < std::get<0>(y); });
        for (int blk : { 64, 256 })
        {
            std::vector<float> ref, refR;
            bool same = true;
            juce::String detail;
            for (int threads : { 1, 2, 3 })
            {
                Host h(44100, blk, threads);
                h.set("snare_buzz", 0.9f);
                h.set("tom3_lug_detune", 0.7f);
                h.set("snare1_lug_detune", 0.5f);
                int moves = 0;
                const auto y = h.play(ev, 44100 * 3, blk, 10, [&](int64_t s) {
                    if (s % 8192 < blk)
                    {
                        const char* d = (moves % 3 == 0) ? "snare1" : (moves % 3 == 1) ? "kick1" : "tom2";
                        h.set((juce::String(d) + (moves % 2 ? "_pan" : "_level")).toRawUTF8(), moves % 2 ? (float) ((moves % 5) - 2) * 0.4f : -12.0f + (float) (moves % 7) * 2.0f);
                        ++moves;
                    }
                });
                if (threads == 1) { ref = y; refR = h.lastRight; continue; }
                const bool eq = y == ref && h.lastRight == refR;
                same = same && eq;
                const auto st = h.p->renderPoolForTesting().stats();
                detail += juce::String(threads) + " threads: " + (eq ? "same" : "DIFFERENT") + " (" + juce::String((juce::int64) st.sharedRuns) + " shared runs); ";
            }
            check(same, "drums through a pool: bit-identical to one thread at " + juce::String(blk) + "-sample blocks: " + detail.dropLastCharacters(2));
        }
    }
    engineInstanceChecks();
    kitSlotChecks();
    cymbalChecks();
    cymbalHitChecks();
    cymbalMapChecks();
    cymbalTabChecks();
    kitCymbalChecks();
    std::cout << (failures ? "FAILED: " + std::to_string(failures) : std::string("all passed")) << "\n";
    return failures ? 1 : 0;
}

// The bench's hits: every 250 ms, alternate halves of the rows (row r when r + k is even, k the
// 250 ms step), velocities 64-127, so all 15 drums keep ringing (the snares' wires-on models:
// the switches at their default).
std::vector<std::tuple<int64_t, int, int>> benchHits(double sr, int64_t n)
{
    std::vector<std::tuple<int64_t, int, int>> ev;
    for (int64_t t = 0, k = 0; t < n; t += (int64_t) (sr * 0.25), ++k)
        for (size_t r = 0; r < kRows.size(); r += 1)
            if ((r + (size_t) k) % 2 == 0) ev.emplace_back(t, kRows[r].defaultNote, 64 + (int) ((r * 17 + (size_t) k) % 64));
    return ev;
}

// A kit cymbal for the bench: on, playing `preset`, on channel 10, a note of its own on each row the
// preset plays (from `nextNote` on, 78 and up: no drum's; returned in `notes`), none on the others.
void benchCymbal(Host& h, int k, int preset, std::vector<int>& notes, int& nextNote)
{
    h.p->setKitCymbalPreset(k, preset);
    h.p->setKitCymbalOn(k, true);
    h.p->setKitCymbalChannel(k, 10);
    for (int r = 0; r < kCymbalRows; ++r)
    {
        const int note = cymbalis::rowPlays(preset, r) && nextNote <= 127 ? nextNote++ : kNoteNone;
        h.p->setKitCymbalNote(k, r, note);
        if (note != kNoteNone) notes.push_back(note);
    }
}
// cymbalis_bench's strikes on one kit cymbal's notes (its rows): a strike every 1/8 s cycling through
// them, velocities 0.3 .. 1.0, a second strike every 0.5 s on another; the pedal CC every 10 ms,
// opening and closing every 1.5 s, if `pedal`. From `offset` seconds on.
void cymbalBenchEvents(MidiEvents& ev, double sr, int64_t n, const std::vector<int>& notes, double offset, bool pedal)
{
    if (notes.empty()) return;
    const double vel[] = { 0.3, 0.45, 0.6, 0.75, 0.9, 1.0, 0.5 };
    const size_t rows = notes.size();
    int k = 0;
    for (double t = offset; t * sr < (double) n; t += 0.125, ++k)
    {
        const auto s = (int64_t) (t * sr);
        ev.push_back({ s, noteOn(10, notes[(size_t) k % rows], (int) std::lround(vel[k % 7] * 127.0)) });
        if (k % 4 == 0) ev.push_back({ s, noteOn(10, notes[(size_t) (k / 4 + 2) % rows], (int) std::lround(vel[(k + 3) % 7] * 127.0)) });
    }
    if (pedal)
        for (int64_t m = 0; (double) m * 0.01 * sr < (double) n; ++m)
        {
            const double o = 0.5 - 0.5 * std::cos(2.0 * 3.14159265358979323846 * (double) m * 0.01 / 1.5);
            ev.push_back({ (int64_t) ((double) m * 0.01 * sr), controller(1, 1, (int) std::lround(127.0 * o)) });
        }
}

double quantile(std::vector<float> v, double q)
{
    if (v.empty()) return 0;
    std::sort(v.begin(), v.end());
    return v[(size_t) std::min<double>((double) v.size() - 1, q * (double) (v.size() - 1) + 0.5)];
}

int runBench(double pacedSeconds, bool oneThread, float shell, bool calf)
{
    auto shells = [shell, calf](Host& h) {
        if (shell > 0)
            for (const auto& info : kDrums) h.set((juce::String(info.key) + "_shell").toRawUTF8(), shell);
        if (calf)
            for (size_t d = 0; d < kDrums.size(); ++d)
            {
                const auto& info = kDrums[d];
                if (hasHeadChoice((int) d)) h.set((juce::String(info.key) + "_heads").toRawUTF8(), 1.0f);
                if (! info.strikePos) h.set((juce::String(info.key) + "_beater").toRawUTF8(), 1.0f);
            }
    };
    const auto benchStart = std::chrono::steady_clock::now();
    bool gateFailed = false;
    const auto gate = [&gateFailed](double sr, double x) {
        if (sr < 50000.0 && x < 3.0) gateFailed = true;
        return sr < 50000.0 && x < 3.0 ? "   BELOW 3x" : "";
    };
    std::cout << "CPU on one thread: every 250 ms alternate halves of the rows are struck (all 15 drums ringing), snare buzz 0.5,\n"
                 "20 s rendered back to back (the default kit cymbals present, not struck)\n";
    if (shell > 0) std::printf("every drum's Shell Resonance at %.2f\n", shell);
    if (calf) std::printf("Heads at Calftone on the snares, toms and bass drums, the bass drums' Beater at Felt\n");
    std::cout << "sample rate  block   x real time   % of one core\n";
    for (double sr : { 44100.0, 48000.0, 96000.0 })
        for (int blk : { 64, 256 })
        {
            Host h(sr, blk);
            shells(h);
            const int64_t n = (int64_t) (sr * 20);
            const auto ev = benchHits(sr, n);
            const auto t0 = std::chrono::steady_clock::now();
            h.play(ev, n, blk);
            const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            std::printf("%8.0f   %5d   %10.1f   %11.1f%s\n", sr, blk, 20.0 / secs, 100.0 * secs / 20.0, gate(sr, 20.0 / secs));
        }

    // The kit cymbals (no threads yet: all on the audio thread, after the drums). Gated: each preset
    // alone on one kit cymbal, struck as Cymbalis's bench strikes it. Reported, not gated: the busy
    // kit with six cymbals, and the worst case, 15 drums and 10 cymbals.
    std::cout << "\nEach cymbal alone, on one kit cymbal, every other kit cymbal off, no drums: struck as cymbalis_bench does (a strike every\n"
                 "1/8 s cycling through its rows, velocities 0.3 .. 1.0, a second strike every 0.5 s; the hi-hat's pedal CC every 10 ms,\n"
                 "opening and closing every 1.5 s), 20 s rendered back to back\n";
    std::cout << "preset               sample rate  block   x real time   % of one core\n";
    for (int preset = 0; preset < cymbalis::kNumPresets; ++preset)
        for (double sr : { 44100.0, 48000.0, 96000.0 })
            for (int blk : { 64, 256 })
            {
                Host h(sr, blk);
                const int64_t n = (int64_t) (sr * 20);
                MidiEvents ev;
                std::vector<int> notes;
                int nextNote = 78;
                for (int k = 0; k < kNumKitCymbals; ++k) h.p->setKitCymbalOn(k, false);
                benchCymbal(h, 0, preset, notes, nextNote);
                cymbalBenchEvents(ev, sr, n, notes, 0.0, cymbalis::kPresets[(size_t) preset].pedal);
                const auto t0 = std::chrono::steady_clock::now();
                h.playMidi(ev, n, blk);
                const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
                std::printf("%-20s %8.0f   %5d   %10.1f   %11.1f%s\n", cymbalis::kPresets[(size_t) preset].id, sr, blk, 20.0 / secs,
                            100.0 * secs / 20.0, gate(sr, 20.0 / secs));
            }

    std::cout << "\nReported, not gated: the drums' hits above with the kit cymbals struck as above, each from its own offset\n"
                 "  busy kit + 6 cymbals: medium_thin_hihats_14, azcrash, crash18, nova_ride, swish and stine_flat_ride\n"
                 "  worst case: 15 drums + 10 cymbals, the nine presets and nova_ride again\n";
    std::cout << "case                 sample rate  block   x real time   % of one core\n";
    for (int worst = 0; worst < 2; ++worst)
        for (double sr : { 44100.0, 48000.0, 96000.0 })
            for (int blk : { 64, 256 })
            {
                Host h(sr, blk);
                shells(h);
                const int64_t n = (int64_t) (sr * 20);
                MidiEvents ev;
                for (const auto& [t, note, vel] : benchHits(sr, n)) ev.push_back({ t, noteOn(10, note, vel) });
                // busy: hi-hat, two crashes, a ride, a china and a second ride; worst: the nine presets and NOVA again
                const char* busy[] = { "medium_thin_hihats_14", "azcrash", "crash18", "nova_ride", "swish", "stine_flat_ride" };
                const int count = worst ? kNumKitCymbals : 6;
                int nextNote = 78;
                bool pedalSent = false;
                for (int k = 0; k < kNumKitCymbals; ++k) h.p->setKitCymbalOn(k, false);
                for (int k = 0; k < count; ++k)
                {
                    const int preset = worst ? (k < cymbalis::kNumPresets ? k : cymbalPresetIndex("nova_ride")) : cymbalPresetIndex(busy[k]);
                    std::vector<int> notes;
                    benchCymbal(h, k, preset, notes, nextNote);
                    const bool pedal = cymbalis::kPresets[(size_t) preset].pedal && ! pedalSent;
                    pedalSent = pedalSent || pedal;
                    cymbalBenchEvents(ev, sr, n, notes, 0.0137 * k, pedal);
                }
                const auto t0 = std::chrono::steady_clock::now();
                h.playMidi(ev, n, blk);
                const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
                std::printf("%-20s %8.0f   %5d   %10.1f   %11.1f\n", worst ? "15 drums + 10 cymb." : "busy kit + 6 cymb.", sr, blk, 20.0 / secs,
                            100.0 * secs / 20.0);
            }
    std::printf("\n%s\n", gateFailed ? "FAILED: below 3x real time at 44.1/48 kHz (drums-only or a cymbal alone)"
                                       : "3x rule: drums-only and each cymbal alone at least 3x real time at 44.1/48 kHz");
    if (oneThread)
    {
        std::printf("\nbench time: %.0f s\n", std::chrono::duration<double>(std::chrono::steady_clock::now() - benchStart).count());
        return gateFailed ? 1 : 0;
    }

    // Per block, paced: the same hits, each block started at its deadline (one block's duration
    // after the last) on a real-time thread, as a host does, and timed. The drums through the
    // pool at 2 and 3 threads (the processor's test-only setting; the plugin uses one).
    std::printf("\nPer block, paced to each block's deadline on a real-time thread (%.0f s after a 1 s lead, same hits)\n", pacedSeconds);
    std::printf("block time as %% of the block: mean, p99, worst, blocks over 100%%; runs: pool runs per block (2 or more drums sounding);\n"
                "caller wait (median / p99 / max, us); wake-up (median / p99, us; %% from sleep); workers' CPU (%% of one core)\n");
    std::printf("  rate block thr |  mean   p99  worst >100%% | runs/blk | caller wait           | wake-up            | workers\n");
    for (double sr : { 44100.0, 48000.0, 96000.0 })
        for (int blk : { 64, 256 })
            for (int threads : { 1, 2, 3 })
            {
                Host h(sr, blk, threads, threads > 1 ? 400000 : 0);
                shells(h);
                auto& pool = h.p->renderPoolForTesting();
                const int64_t lead = (int64_t) sr / blk * blk, n = lead + (int64_t) (sr * pacedSeconds) / blk * blk; // whole blocks
                const auto ev = benchHits(sr, n);
                const double periodMs = 1000.0 * blk / sr;
                std::vector<float> pct;
                double cpu0 = 0, cpu1 = 0;
                uint64_t runs0 = 0, runs = 0;
                std::thread t([&] {
                    dhpool::JobPool::makeRealtime(periodMs);
                    juce::AudioBuffer<float> buf(2, blk);
                    size_t ei = 0;
                    auto deadline = std::chrono::steady_clock::now();
                    const auto period = std::chrono::nanoseconds((int64_t) (periodMs * 1.0e6));
                    for (int64_t s = 0; s < n; s += blk)
                    {
                        if (s == lead)
                        {
                            // the lead rendered back to back; then the workers asleep, the counts reset
                            pool.waitIdle(100.0);
                            pool.resetStats();
                            runs0 = pool.stats().runs;
                            cpu0 = pool.workerCpuSeconds();
                            deadline = std::chrono::steady_clock::now();
                        }
                        juce::MidiBuffer midi;
                        while (ei < ev.size() && std::get<0>(ev[ei]) < s + blk)
                        {
                            midi.addEvent(juce::MidiMessage::noteOn(10, std::get<1>(ev[ei]), (juce::uint8) std::get<2>(ev[ei])), (int) (std::get<0>(ev[ei]) - s));
                            ++ei;
                        }
                        if (s >= lead)
                        {
                            std::this_thread::sleep_until(deadline);
                            deadline += period;
                        }
                        const auto a = std::chrono::steady_clock::now();
                        h.p->processBlock(buf, midi);
                        if (s >= lead)
                            pct.push_back((float) (100.0 * std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count() / periodMs));
                    }
                    cpu1 = pool.workerCpuSeconds();
                    runs = pool.stats().runs - runs0;
                });
                t.join();
                double mean = 0;
                int over = 0;
                for (float v : pct) { mean += v; over += v > 100.0f; }
                mean /= std::max<size_t>(1, pct.size());
                const double worst = pct.empty() ? 0.0 : *std::max_element(pct.begin(), pct.end());
                std::printf("%6.1fk %5d %3d | %5.1f %5.1f %6.1f %5d |", sr / 1000, blk, threads, mean, quantile(pct, 0.99), worst, over);
                if (threads == 1)
                {
                    std::printf("        - |                     - |                  - |       -\n");
                    continue;
                }
                const auto st = pool.stats();
                uint64_t wakes = 0, fromSleep = 0;
                for (const auto& w : st.workers) { wakes += w.wakes; fromSleep += w.wakesFromSleep; }
                const auto waits = pool.callerWaitsMicros();
                const auto wakeUs = pool.wakeDelaysMicros();
                const double maxWait = waits.empty() ? 0.0 : *std::max_element(waits.begin(), waits.end());
                std::printf("   %6.2f | %5.1f / %6.1f / %6.0f | %5.1f / %6.1f %3.0f%% | %6.1f\n", (double) runs / std::max<size_t>(1, pct.size()),
                            quantile(waits, 0.5), quantile(waits, 0.99), maxWait, quantile(wakeUs, 0.5), quantile(wakeUs, 0.99),
                            wakes ? 100.0 * (double) fromSleep / (double) wakes : 0.0, 100.0 * (cpu1 - cpu0) / pacedSeconds);
            }
    std::printf("\nbench time: %.0f s\n", std::chrono::duration<double>(std::chrono::steady_clock::now() - benchStart).count());
    return gateFailed ? 1 : 0;
}

int runRender(const std::string& seqPath, const std::string& outPath, const std::string& rawPath, int threads, const std::string& sessionOut)
{
    const auto seq = json::parseFile(seqPath);
    const double sr = seq.at("sample_rate").number();
    const int blk = (int) seq.at("block").number();
    const int64_t n = (int64_t) (seq.at("duration").number() * sr);
    std::map<std::string, int> note;
    for (const auto& r : kRows) note[r.id] = r.defaultNote;
    Host h(sr, blk, threads);
    // "session": a saved session (the plugin's state, as getStateInformation writes it) loaded first
    if (const auto* ss = seq.find("session"))
    {
        juce::MemoryBlock mb;
        if (! juce::File(ss->string()).loadFileAsData(mb)) { std::cerr << "cannot read " << ss->string() << "\n"; return 1; }
        h.p->setStateInformation(mb.getData(), (int) mb.getSize());
    }
    // "add_drums": [[type, name], ...]: drums added to the kit (the kit builder's types, e.g. "roto8"), their head and
    // rim shot rows given notes from 65 up (two each; three with a side stick row, "<name>_side", e.g. the copper
    // snare), skipping a note another row has on channel 10 (the gong drum's 66); events name them "<name>" and "<name>_rim", and params and
    // automation "<name>_<setting>" (e.g. "roto8_tune")
    std::map<std::string, std::string> addedKey;   // name -> the slot's key (drum16, ...)
    if (const auto* ad = seq.find("add_drums"))
    {
        int next = 65;
        const auto taken = [&h](int n) {
            for (size_t r = 0; r < h.p->rows().size(); ++r)
                if (h.p->getRowNote((int) r) == n && h.p->getDrumChannel(h.p->rows()[r].drum) == 10) return true;
            return false;
        };
        for (const auto& e : ad->array())
        {
            const std::string type = e.array()[0].string(), name = e.array()[1].string();
            const int d = h.p->addDrum(type);
            if (d < 0) { std::cerr << "cannot add " << type << "\n"; return 1; }
            addedKey[name] = h.p->drumInfo(d).key;
            // its rows' notes: the next free ones from `next` (its own rows cleared first, so they don't count)
            for (size_t r = 0; r < h.p->rows().size(); ++r)
                if (h.p->rows()[r].drum == d) h.p->setRowNote((int) r, kNoteNone);
            int nn[3] = { -1, -1, -1 };
            for (int a = 0; a < 3; ++a)
            {
                while (taken(next)) ++next;
                nn[a] = next++;
            }
            bool side = false;
            for (size_t r = 0; r < h.p->rows().size(); ++r)
                if (h.p->rows()[r].drum == d)
                {
                    const auto art = h.p->rows()[r].art;
                    const int n = nn[art == tympanis::Art::Rim ? 1 : art == tympanis::Art::Side ? 2 : 0];
                    h.p->setRowNote((int) r, n);
                    note[art == tympanis::Art::Rim ? name + "_rim" : art == tympanis::Art::Side ? name + "_side" : name] = n;
                    side = side || art == tympanis::Art::Side;
                }
            if (! side) next = nn[2];   // two rows: the third note stays free for the next drum
        }
    }
    const auto settingId = [&addedKey](std::string id) {
        for (const auto& [name, key] : addedKey)
            if (id.rfind(name + "_", 0) == 0) return key + id.substr(name.size());
        return id;
    };
    if (const auto* ps = seq.find("params"))
        for (const auto& [id, v] : ps->object())
            if (auto* prm = h.p->parameter(settingId(id))) prm->setValueNotifyingHost(prm->convertTo0to1((float) v.number()));
    h.p->solveLugsNow();   // the lug turns (<key>_lug_top_N, _lug_bottom_N, LUG DETUNE) solved before the first block
    if (const auto* vm = seq.find("velocity_maps"))
        for (const auto& [key, m] : vm->object())
            for (size_t d = 0; d < kDrums.size(); ++d)
                if (key == kDrums[d].key)
                {
                    tympanis::VelocityMap map;
                    const auto points = [&m](const char* what, std::vector<tympanis::VelPoint>& out) {
                        if (const auto* pts = m.find(what))
                        {
                            out.clear();
                            for (const auto& q : pts->array()) out.push_back({ (float) q.array()[0].number(), (float) q.array()[1].number() });
                        }
                    };
                    points("strength", map.strength);
                    points("strike", map.strike);
                    if (const auto* r = m.find("rim_from")) map.rimFrom = (int) r->number();
                    h.p->setVelocityMap((int) d, map);
                }
    // "kit_cymbals": { kit cymbal key (cymbal1 ..): { "on": bool, "preset": id or "", "chain": bool, "volume_db": dB, "pan": -1..1,
    //                  "velocity_sensitivity": 0..1, "blend_1": 0..1, "blend_2": 0..1 }, ... } (the rest as default)
    if (const auto* kc = seq.find("kit_cymbals"))
        for (const auto& [key, c] : kc->object())
            for (int k = 0; k < kNumKitCymbals; ++k)
                if (key == kKitCymbals[(size_t) k].key)
                {
                    if (const auto* v = c.find("on")) h.p->setKitCymbalOn(k, v->boolean());
                    if (const auto* v = c.find("preset")) h.p->setKitCymbalPreset(k, cymbalPresetIndex(v->string().c_str()));
                    if (const auto* v = c.find("chain")) h.p->setKitCymbalChain(k, v->boolean());
                    for (size_t i = 0; i < kCymbalValues.size(); ++i)
                        if (const auto* v = c.find(kCymbalValues[i].key)) h.p->setKitCymbalValue(k, (CymbalValue) i, (float) v->number());
                }
    // events: a drum row's ID, or a kit cymbal's row as "<kit cymbal key>/<ROW>" (e.g. "cymbal1/BELL"), on its note
    // and channel; "pedal": [[time_s, 0..127], ...], the pedal CC of the first kit cymbal playing the hi-hat, on channel 10
    const auto cymbalRow = [&h](const std::string& id, int& rowNote, int& ch) {
        const auto slash = id.find('/');
        if (slash == std::string::npos) return false;
        for (int k = 0; k < kNumKitCymbals; ++k)
            if (id.compare(0, slash, kKitCymbals[(size_t) k].key) == 0)
                for (int r = 0; r < kCymbalRows; ++r)
                    if (id.substr(slash + 1) == cymbalis::kSlots[(size_t) r].label)
                    {
                        rowNote = h.p->getKitCymbalNote(k, r);
                        ch = h.p->getKitCymbalChannel(k);
                        return rowNote != kNoteNone;
                    }
        std::cerr << "no cymbal row " << id << " (or it has no note)\n";
        return false;
    };
    MidiEvents ev;
    for (const auto& e : seq.at("events").array())
    {
        const auto& a = e.array();
        const auto t = (int64_t) (a[0].number() * sr);
        int cn = 0, ch = 10;
        if (cymbalRow(a[1].string(), cn, ch)) ev.push_back({ t, noteOn(ch, cn, (int) a[2].number()) });
        else if (a[1].string().find('/') == std::string::npos) ev.push_back({ t, noteOn(10, note.at(a[1].string()), (int) a[2].number()) });
    }
    if (const auto* pd = seq.find("pedal"))
        for (const auto& e : pd->array())
        {
            int cc = kDefaultPedalCc;
            for (int k = kNumKitCymbals - 1; k >= 0; --k)
                if (const int q = h.p->getKitCymbalPreset(k); q >= 0 && cymbalis::kPresets[(size_t) q].pedal) cc = h.p->getKitCymbalPedalCc(k);
            ev.push_back({ (int64_t) (e.array()[0].number() * sr), controller(10, cc, (int) e.array()[1].number()) });
        }
    // "automation": [[time_s, parameter id, value], ...], each set before the block it falls in
    std::vector<std::tuple<int64_t, std::string, double>> au;
    if (const auto* a = seq.find("automation"))
        for (const auto& e : a->array())
            au.emplace_back((int64_t) (e.array()[0].number() * sr), settingId(e.array()[1].string()), e.array()[2].number());
    std::stable_sort(au.begin(), au.end(), [](auto& x, auto& y) { return std::get<0>(x) < std::get<0>(y); });
    size_t ai = 0;
    const auto y = h.playMidi(ev, n, blk, [&](int64_t s) {
        while (ai < au.size() && std::get<0>(au[ai]) < s + blk)
        {
            if (auto* prm = h.p->parameter(std::get<1>(au[ai])))
                prm->setValueNotifyingHost(prm->convertTo0to1((float) std::get<2>(au[ai])));
            else
                std::cerr << "unknown parameter " << std::get<1>(au[ai]) << "\n";
            ++ai;
        }
    });
    juce::AudioBuffer<float> buf(2, (int) n);
    std::copy(y.begin(), y.end(), buf.getWritePointer(0));
    std::copy(h.lastRight.begin(), h.lastRight.end(), buf.getWritePointer(1));
    juce::File f(outPath);
    f.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w(wav.createWriterFor(new juce::FileOutputStream(f), sr, 2, 24, {}, 0));
    if (! w) { std::cerr << "cannot write " << outPath << "\n"; return 1; }
    w->writeFromAudioSampleBuffer(buf, 0, buf.getNumSamples());
    std::cout << "peak " << juce::Decibels::gainToDecibels(std::max(peak(y), peak(h.lastRight))) << " dBFS\n";
    // the float output (L then R) as raw samples, for bit-for-bit comparisons (md5sum)
    if (! rawPath.empty())
    {
        std::ofstream f(rawPath, std::ios::binary);
        f.write((const char*) y.data(), (std::streamsize) (y.size() * sizeof(float)));
        f.write((const char*) h.lastRight.data(), (std::streamsize) (h.lastRight.size() * sizeof(float)));
    }
    // the session as the plugin saves it after the render
    if (! sessionOut.empty())
    {
        juce::MemoryBlock mb;
        h.p->getStateInformation(mb);
        juce::File(sessionOut).replaceWithData(mb.getData(), mb.getSize());
    }
    return 0;
}
} // namespace

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    // not in a plugin bundle: the build's packed kit and presets (CMakeLists.txt; docs/BUILDS.md, "Packs in the bundle")
    TympanisProcessor::setPackFoldersForTools(MODALIS_TOOL_KIT_DIR, MODALIS_TOOL_PRESETS_DIR);
    const std::string mode = argc > 1 ? argv[1] : "checks";
    if (mode == "checks" && argc > 2 && std::string(argv[2]) == "--kit")
    {
        engineInstanceChecks();
        kitSlotChecks();
        std::cout << (failures == 0 ? "all passed\n" : "FAILED: " + std::to_string(failures) + "\n");
        return failures == 0 ? 0 : 1;
    }
    if (mode == "checks" && argc > 2 && std::string(argv[2]) == "--cymbals")
    {
        cymbalChecks();
        cymbalHitChecks();
        cymbalMapChecks();
        std::cout << (failures ? "FAILED: " + std::to_string(failures) : std::string("all passed")) << "\n";
        return failures ? 1 : 0;
    }
    if (mode == "checks" && argc > 2 && std::string(argv[2]) == "--headroom")
    {
        headroomChecks();
        std::cout << (failures ? "FAILED: " + std::to_string(failures) : std::string("all passed")) << "\n";
        return failures ? 1 : 0;
    }
    if (mode == "checks" && argc > 2 && std::string(argv[2]) == "--kit-cymbals")
    {
        kitCymbalChecks();
        std::cout << (failures ? "FAILED: " + std::to_string(failures) : std::string("all passed")) << "\n";
        return failures ? 1 : 0;
    }
    if (mode == "checks") return runChecks();
    if (mode == "peaks")
    {
        // the kit builder's added drums, each row's loudest of 32 hits at 127 (both channels), at 44.1 and 48 kHz, with
        // Shell Resonance 0 and 0.5 where it has one: what their kRowTrims / kShellTrims lines are set from
        const std::vector<std::string> types = argc > 2 ? std::vector<std::string> (argv + 2, argv + argc)
                                                        : std::vector<std::string> { "tom8", "tom15", "floor12", "floor13", "floor14", "kick3", "kick4" };
        for (const auto& type : types)
            for (const auto art : { tympanis::Art::Head, tympanis::Art::Rim, tympanis::Art::Side })
                for (const float shellSet : { 0.0f, 0.5f })
                {
                    double worst = 0;
                    bool has = false;
                    for (const double sr : { 44100.0, 48000.0 })
                    {
                        Host h(sr, 512);
                        const int d = h.p->addDrum(type.c_str());
                        int row = -1;
                        for (size_t rr = 0; rr < h.p->rows().size(); ++rr)
                            if (h.p->rows()[rr].drum == d && h.p->rows()[rr].art == art) row = (int) rr;
                        if (row < 0) continue;
                        const juce::String k(h.p->drumInfo(d).key);
                        if (shellSet > 0 && h.p->parameter(k + "_shell") == nullptr) continue;
                        if (shellSet > 0) h.set((k + "_shell").toRawUTF8(), shellSet);
                        has = true;
                        h.p->setRowNote(row, 70);
                        std::vector<std::tuple<int64_t, int, int>> ev;
                        for (int i = 0; i < 32; ++i) ev.push_back({ (int64_t) (i * sr * 0.75), 70, 127 });
                        const auto y = h.play(ev, (int) (32 * sr * 0.75), 512);
                        worst = std::max(worst, std::max(peak(y), peak(h.lastRight)));
                    }
                    if (has)
                        std::printf("%-8s %-5s shell %.1f: %+.2f dBFS\n", type.c_str(),
                                    art == tympanis::Art::Rim ? "rim" : art == tympanis::Art::Side ? "side" : "head", shellSet, 20 * std::log10(worst + 1e-30));
                }
        return 0;
    }
    if (mode == "bench")
    {
        double seconds = 4.0;
        bool oneThread = false;
        float shell = 0;
        bool calf = false;
        for (int i = 2; i < argc; ++i)
        {
            if (std::string(argv[i]) == "--seconds" && i + 1 < argc) seconds = std::atof(argv[++i]);
            else if (std::string(argv[i]) == "--one-thread") oneThread = true;
            else if (std::string(argv[i]) == "--shell" && i + 1 < argc) shell = (float) std::atof(argv[++i]);
            else if (std::string(argv[i]) == "--calf") calf = true;
        }
        return runBench(seconds, oneThread, shell, calf);
    }
    if (mode == "render" && argc > 3)
    {
        std::string raw, sessionOut;
        int threads = 1;
        for (int i = 4; i + 1 < argc; i += 2)
        {
            if (std::string(argv[i]) == "--raw") raw = argv[i + 1];
            if (std::string(argv[i]) == "--threads") threads = std::max(1, std::atoi(argv[i + 1]));
            if (std::string(argv[i]) == "--session-out") sessionOut = argv[i + 1];
        }
        return runRender(argv[2], argv[3], raw, threads, sessionOut);
    }
    if (mode == "rowpeaks")
    {
        // each default-kit row's worst peak (dBFS, both channels) over N velocity-127 hits, Shell Resonance X, as
        // the headroom check plays them (its trims applied): what the level trims (KitMap.h kRowTrims,
        // kShellTrims) are set from. modalis_hosttest rowpeaks [--hits N] [--shell X] [--prefix tom]
        int hits = 32;
        float shellSet = 0;
        std::string prefix;
        for (int i = 2; i + 1 < argc; i += 2)
        {
            if (std::string(argv[i]) == "--hits") hits = std::max(1, std::atoi(argv[i + 1]));
            if (std::string(argv[i]) == "--shell") shellSet = (float) std::atof(argv[i + 1]);
            if (std::string(argv[i]) == "--prefix") prefix = argv[i + 1];
        }
        for (size_t r = 0; r < kRows.size(); ++r)
        {
            if (std::string(kRows[r].id).rfind(prefix, 0) != 0) continue;
            const auto& info = kDrums[(size_t) kRows[r].drum];
            Host h(44100, 512);
            if (shellSet > 0) h.set((juce::String(info.key) + "_shell").toRawUTF8(), shellSet);
            std::vector<std::tuple<int64_t, int, int>> ev;
            for (int i = 0; i < hits; ++i) ev.push_back({ (int64_t) i * 44100, kRows[r].defaultNote, 127 });
            const auto y = h.play(ev, (int64_t) hits * 44100, 512);
            const double p = std::max(peak(y), peak(h.lastRight));
            size_t at = 0;
            for (size_t i = 0; i < y.size(); ++i)
                if (std::max(std::abs(y[i]), std::abs(h.lastRight[i])) > std::max(std::abs(y[at]), std::abs(h.lastRight[at]))) at = i;
            std::printf("%-12s %7.2f dBFS (trim %+.1f dB) at %.3f s\n", kRows[r].id, 20 * std::log10(p), rowTrimDb(kRows[r].id, shellSet), at / 44100.0);
        }
        return 0;
    }
    std::cerr << "usage: modalis_hosttest checks [--cymbals | --kit-cymbals] | bench | render SEQ.json OUT.wav [--raw OUT.f32] [--threads N] [--session-out FILE] | rowpeaks [--hits N] [--shell X] [--prefix P]\n";
    return 2;
}
