// Engine.h — the Tympanis modal drum engine (C++ port of prototype/engine.py, md5 7019defa).
//
// One resonator bank per drum: re-strikes add into the ringing mode states, so each drum is
// polyphonic for free. Everything is physical modelling from the baked modal data; there is no
// recorded audio anywhere. No JUCE, no allocation after prepare().
//
// Port notes (deliberate differences from the Python prototype):
//   - Noise is a different random sequence (the levels and spectra are the same).
//   - The hit-to-hit variation uses its own random generator, seeded per drum.
//   - Strike-position gain (head and rim) and mode shapes come from baked radius grids (step 0.01) and are
//     linearly interpolated; at the grid points they are exact.
//   - A slot that has decayed 140 dB below a full hit is cleared and skipped (CPU); glide below
//     1e-12 is treated as ended, so the poles stop being recomputed.
//   - With lug_detune turned to 0 while twins still ring, the twins keep ringing at the even
//     tension pitch (the prototype froze them and resumed them later).
//   - Transients, pulses and bursts live in fixed pools; the oldest is replaced when full.
#pragma once

#include "Filters.h"
#include "KitData.h"
#include "StrikeShape.h"

#include <atomic>
#include <memory>

#include <cmath>
#include <array>
#include <complex>
#include <cstdint>
#include <vector>

namespace dhpool { class JobPool; } // third_party/dhpool (a copy of Cymbalis's shared/dhpool)

namespace tympanis
{
namespace lugs { struct Tones; }   // Lugs.h

struct DrumParams
{
    double tuneSemi = 0.0;      // -2 .. 2
    double lugDetune = 0.0;     // 0 .. 2 (1: the prototype's lug_detune 1, 5 % RMS tension error)
    double decay = 1.0;         // 0.25 .. 4
    double glideAmt = 1.0;      // 0 .. 3
    double clickMix = 1.0;      // 0 .. 2
    double noiseMix = 1.0;      // 0 .. 2
    double velRangeDb = 30.0;   // 0 .. 48
    double strikePos = -1.0;    // < 0: native (0.35); not on kicks
    double sizeIn = -1.0;       // < 0: catalog size
    double tubeLen = 1.0;       // octobans only
};

class Drum
{
public:
    // salt: added to every seed of its random streams (the noise bands, the bursts, hit variation), so
    // two drums from one model don't vary in step (the kit builder's duplicates); 0: as the prototype
    // chanSeed: added to the noise layer's and the burst's seeds only (the R channel of a stereo drum: its own
    // noise, the same hit variation as its L channel)
    void init(const DrumData* data, const KitData* kit, bool restrikeDamp = true, bool variation = true, int maxBlock = 1024,
              uint32_t salt = 0, uint32_t chanSeed = 0);
    void prepare(double sampleRate);
    void reset();

    void strike(double vel, Art art);
    // Adds n samples to out; a stereo drum: its L channel to out and its R channel to outR (both needed).
    void render(double* out, int n, double* outR = nullptr);
    // A stereo drum (DrumData::right; the redone toms, 2026-12-20): one mode bank, rung here and read into L and
    // R (DrumData::bankOutL / bankOutR), and a second Drum, its R channel's noise layer and contact transient,
    // struck and set with this one (every setter below passes on to it; it rings no bank). Mono drums: none.
    bool stereo() const noexcept { return r_ != nullptr; }

    // Tune, -4 .. +4 semitones (Kris, 2026-12-06; was +/-2): the head's tension. Every mode moves by
    // the same ratio; each decay rate by that ratio to the drum's own loss law (decayN_, init: a tighter
    // head's modes die sooner in seconds, the same number of cycles); a hard hit's glide by its
    // fourth power inverse (strike). At 0 exactly as recorded. The decay and glide parts are plugin
    // only (setTunePhysics; the engine as ported moves the modes alone, as the prototype does).
    void setTune(double semi);
    // A fixed pitch under Tune, in semitones (plugin only: the 14" and 16" roto-toms made from the 12", their default
    // pitch, Kris 2026-12-29). Tune's own range stays around it. 0 (the default): as before.
    void setBaseTune(double semi);
    void setTunePhysics(bool on) { tunePhysics_ = on; tuneDecay_ = on ? std::pow(tune_, decayN_) : 1.0; magDirty_ = true; if (r_) r_->setTunePhysics(on); }
    void setLugDetune(double x);
    // Lug Detune's character (plugin only, not in the prototype; Kris, 2026-11-27, by ear). u, 0 ..
    // 1, goes with setLugDetune(8 u): the split overtones (the lug twins' slots) x 10^(6u/20) at
    // each strike; the fundamental's group (slots within 6 % of the main frequency) moved off them by
    // 1.5 % x u x this drum's own sign and size (0.5 .. 1, from its key); the tension glide x
    // (1 - 0.85 (1 - (1 - u)^2.37)); the strike angle's wander 0.15 + 0.45 u rad. At 0 every factor
    // is exactly 1: bit-identical.
    void setLugCharacter(double u);
    // Per-lug tuning (Kris, 2026-12-25; Lugs.h, docs/LUGS.md): each slot's tones with the drum's lugs turned, worked out
    // off the audio thread (lugs::Model::solve) for this drum's data. From the next hit on: each slot's main tone at its
    // pitch, decay and level factors, and its extra tones in the twins' place, the hit shared between them at its
    // stick angle (Hit Variation's wander); what still rings from before keeps ringing, the old twins cleared. Null:
    // as recorded (the old Lug Detune twins again; bit-identical with Lug Detune at 0). The caller keeps the tones
    // alive until lugTonesApplied() has moved past them (it is read off the audio thread). Stereo: passed on to R.
    void setLugTones(const lugs::Tones* tones);
    const lugs::Tones* lugTonesApplied() const noexcept { return lugApplied_.p.load(std::memory_order_acquire); }
    // Blending between velocity layers (plugin only, not in the prototype; Kris, 2026-11-27). Off,
    // as the prototype: each mode's amplitude is blended in log between the two layers and its
    // phase is the nearer layer's. On: each mode's start state is the straight blend of the two
    // layers' (amplitude and phase together), as the contact transient already is, so each
    // layer's modes and the transient fitted against them stay matched between layers (the
    // attack no longer jumps by up to 15 dB at the layers' midpoints and edges: the octobans'
    // clicks). Off is bit-identical to before.
    void setLayerBlend(bool on) { layerBlend_ = on; if (r_) r_->setLayerBlend(on); }
    // The Snare's maple wood hoops (plugin only, not in the prototype; Kris, 2026-11-28, render 79 D).
    // On, a cross stick (Art::Side) strikes the wood hoop: its contact modes kWoodClickF times as
    // high and kWoodClickDecay times as fast to die (longer), the modes over 2.5 kHz x kWoodBright
    // (the metal's ring off), the contact pulses kWoodContact times later and longer, the noise
    // burst's decay x kWoodClickDecay, and a low knock (the hoop's own modes, kWoodKnockF Hz) at
    // kWoodKnock times the full-velocity click's mode amplitudes. The whole strike is then
    // woodHoopsTrimDb() down, so it is about as loud as the die-cast one at any velocity (it was
    // chosen loudness-matched). The rim shot and the head: kWoodTone below. Off is bit-identical to before.
    static constexpr double kWoodClickF = 0.6, kWoodClickDecay = 0.5, kWoodContact = 1.8, kWoodKnock = 3.0, kWoodBright = 0.6;
    // A rim shot hit right drives the drum harder than the recordings show (Kris, 2026-12-05, render
    // rims_*_A_louder_ring, "rimshots are the loudest most powerful articulation"): every rim shot,
    // die-cast or wood, puts kRimRing x the energy's amplitude into the drum's ring, its partials but
    // the hoop's own (rim-only, from 1.2 kHz) and its wires' noise; the crack, pulses and burst as
    // recorded; the head's decay unchanged (a harder hit, not a longer-ringing head). Plugin only
    // (setRimRing; the engine as ported plays the rim shots as recorded, 1).
    static constexpr double kRimRing = 1.125;
    void setRimRing(double g) { rimRing_ = g; if (r_) r_->setRimRing(g); }
    // The rim shot's stick on the hoop (plugin only; off: as recorded): the stick's shaft meets the steel
    // hoop for a finite time, tau0 s at full velocity and longer as it slows (Hertz contact,
    // tau ~ v^-1/5, the stick's speed as kStickVmin .. kStickVmax), a half-sine force whose spectrum
    // |F(f)| = |cos(pi f tau) / (1 - (2 f tau)^2)| (1 at 0 Hz) scales everything the rim shot starts
    // at f: its partials, click modes, contact pulses (at their peak) and burst bands (at their
    // centre). crackDb: the stick's own bending modes (a hickory stick's ~330, 910, 1800 Hz), its
    // pulses and click modes below crackHz, x this many dB louder.
    void setRimContact(double tau0, double crackDb = 0.0, double crackHz = 2000.0)
    {
        rimTau0_ = tau0; rimCrack_ = std::pow(10.0, crackDb / 20.0); rimCrackHz_ = crackHz;
        if (r_) r_->setRimContact(tau0, crackDb, crackHz);
    }
    static constexpr double kWoodKnockF[5] = { 240, 395, 610, 880, 1270 };    // Hz
    static constexpr double kWoodKnockD[5] = { 62, 78, 98, 130, 170 };        // decay rates, 1/s (40-110 ms)
    static constexpr double kWoodKnockA[5] = { 0.30, 0.26, 0.20, 0.14, 0.10 };
    void setWoodHoops(bool on);   // the Snare's maple (kWoodTone); the toms' purpleheart: setHoopMaterial below
    // The head type and the felt beater (Kris, 2026-12-05; plugin only), modelled physically, no filters
    // (Kris: "All sound changes should be based on physicality in the model engine not effects").
    // The recorded hits are taken as the head's response to a short, hard contact (the stick's tip
    // on a mylar head, the plastic beater on the kick: the recordings show no contact notches, so it
    // is short against the modes' periods). A softer contact is simulated at each hit, a striker of
    // mass m arriving at v0 (from the velocity) on a viscoelastic contact (Hunt-Crossley, F = K d^p
    // (1 + lambda d')), integrated in time until it lets go; its force f(t) (scaled to the same
    // impulse) then drives every part of the head's strike: each mode (pole s, the partials and the
    // click modes) starts with its recorded amplitude x F(s) = integral f(t) e^(-st) dt, and while
    // the contact lasts the modes build up under f exactly (renderOneShot: what the driven modes play
    // before the striker leaves, less what their free ring would); the contact pulses are convolved
    // with f; the burst's and the toms' noise bands scale by |F| at their centre (excited by the
    // force); a snare's wires by the head's change in motion (its partials' amplitude, rms).
    //
    // CALFTONE (setCalf), a calf-style synthetic head against today's (clear on the toms, kicks, gong
    // drum and octobans, coated on the snares):
    //  - a fibrous surface layer: the striker meets it with Hertz contact (p 1.5) of a layer of
    //    Young's modulus padE on the stick's tip (radius kStickTip; the plastic beater's face
    //    kBeaterFace), lambda kPadLambda (firm since 2026-12-24: the top end of the attack a few dB down);
    //  - a heavier head (massRatio x today's, retuned to the same pitch at massRatio x the tension):
    //    the same impulse moves it massRatio times less (every partial / massRatio), and it stretches
    //    less (the pitch bend's glide / massRatio^2);
    //  - more internal loss: each head partial's decay rate + pi x loss x f + lossHi (f / 1 kHz)^lossExp (calfLoss),
    //    the toms' and bass drums' head noise bands too (not a snare's wires);
    //  - a rim shot: the stick's contact is the hoop's, so only the heavier head and its loss (the
    //    hoop's rim-only partials, crack and knock as they are); a cross stick: none.
    // The felt beater (setFeltBeater): a fleece ball (mass kFeltMass) with a stiffening felt law
    // (kFeltK, kFeltP 2.5: softer on soft hits, harder as it compresses), on the head as recorded or,
    // with CALFTONE, in series with its layer; the plastic beater as recorded.
    // Everything from the next hit.
    struct HeadTone
    {
        double massRatio, padE, loss;
        double lossHi, lossExp;   // a loss rising with frequency: + lossHi (f / 1 kHz)^lossExp per second
        double wiresHi, wiresExp; // the wires' noise with the wires on: + wiresHi (f / 4 kHz)^wiresExp per second
    };
    // Kris, 2026-12-05: renders calfB (the firmer layer), ring 4; 2026-12-24, version C (renders Calftone_*): the layer 15 x
    // firmer (200 MPa -> 3 GPa: the stick's attack keeps its top end, as on a coated head) and the warmth in the head's loss,
    // rising with frequency (+ 12 (f / 1 kHz)^1.5 per second), so the high tones ring briefly instead of not at all
    static constexpr HeadTone kCalfHead { 1.12, 3e9, 0.0003, 12.0, 1.5, 0.0, 1.5 };
    // The snares (2026-12-24, ladders Snare_calftone_* and Copper_*_standard_then_calf): C's loss rises more steeply and
    // starts lower (+ 4 (f / 1 kHz)^2: 1 kHz +4, 2 kHz +16, 3 kHz +36 per second), so the body rings and the overtones go;
    // with the wires on, their noise from about 4 kHz shortens too (+ 3 (f / 4 kHz)^1.5, version X). The copper's own ring
    // is short (its overtones 30 dB down in 0.1-0.27 s, the Snare's 0.15-0.4 s): its head loss is 0.6 (f / 1 kHz)^2.
    static constexpr HeadTone kCalfSnare { 1.12, 3e9, 0.0003, 4.0, 2.0, 3.0, 1.5 };
    static constexpr HeadTone kCalfCopper { 1.12, 3e9, 0.0003, 0.6, 2.0, 3.0, 1.5 };
    void setCalf(bool on, const HeadTone& t);
    double calfLoss(double f) const { return kPi * calfT_.loss * f + calfT_.lossHi * std::pow(std::max(f, 0.0) / 1000.0, calfT_.lossExp); }
    // CALFTONE on a snare's wires-on model paired with its wires-off one (setWireRange; plugin only;
    // Kris, 2026-12-13, the copper snare, "split 3"): each noise band split into the wires-off model's
    // band (the drum's own contact and head noise: driven by the softer contact's force at the band and
    // the heavier head, as a drum without wires) and the wires' excess over it, which follows the head's
    // motion: its partials' energy change overall^(1 - local) x within an octave of the band^local (in
    // dB, `local` of the way to the band's own; 0.5 for the copper). Off: every band by the overall change.
    void setCalfWireSplit(bool on, double local) { calfSplit_ = on; calfLocal_ = local; if (r_) r_->setCalfWireSplit(on, local); }
    static constexpr double kStickMass = 0.012, kStickTip = 0.006, kStickVmin = 0.3, kStickVmax = 6.0;   // kg, m, m/s
    static constexpr double kBeaterMass = 0.06, kBeaterFace = 0.03, kBeaterVmin = 0.3, kBeaterVmax = 5.0;
    static constexpr double kEdgeDead = 0.045;   // strike position's edge tones: the dead zone past r0 (prototype EDGE_DEAD)
    // Strike position's level and ring by frequency (plugin only: the snares, Kris 2026-12-29): a head hit aimed off
    // r0 (the Strike Position knob; Hit Variation's scatter adds nothing) scales each tone and noise band at frequency f
    // by the table's change toward the edge (0.95) or the centre (0), w of the way there (linear from r0), at the
    // hit's velocity; its ring the same way. nullptr (the default) or aimed at r0: as before, bit for bit.
    void setStrikeShape(const StrikeShape* s) { strikeShape_ = s; if (r_) r_->setStrikeShape(s); }
    static constexpr double kPadP = 1.5, kPadLambda = 0.3, kPadPoisson = 0.4;
    static constexpr double kFeltMass = 0.06, kFeltK = 1e10, kFeltP = 2.5, kFeltLambda = 0.3;
    void setFeltBeater(bool on) { felt_ = on; if (r_) r_->setFeltBeater(on); }
    // The wood hoops' rim shot and head (Kris, 2026-11-30, render 85 B; plugin only). The rim shot:
    // its rim-only partials from 1.2 kHz (the metal hoop's ring) hoopA as loud and hoopD times as
    // fast to die, its rim-only body partials (150-800 Hz) bodyA, its contact modes clickA as loud,
    // clickF as high, clickD times as fast to die (over 2.5 kHz x bright), the contact pulses
    // contact times longer, and the wood hoop's knock (the cross stick's modes, starting at zero)
    // at knock times the full-velocity contact modes; level-matched to die-cast (woodRimTrimDb).
    // The head: its partials from 1.2 kHz headD times as fast to die, and headHiDb from 3 kHz
    // (from 0 at 1.5 kHz). The cross stick is as above (render 79 D).
    // knockF: the knock's modes (kWoodKnockF) times this (a stiffer hoop rings higher).
    // The rim shot's crack and noise: pulseA, the contact pulses' level; burstHiA, the stick's burst from 1.5 kHz;
    // noiseA and noiseD, the hoop's share of its noise from 1.2 kHz (what the rim shot has beyond the head hit at the
    // same layer: the wires and the head's own noise play in both) noiseA as loud and noiseD times as fast to die.
    struct WoodTone
    {
        double hoopA, hoopD, bodyA, clickA, clickF, clickD, bright, contact, knock, headD, headHiDb, knockF;
        double pulseA, burstHiA, noiseA, noiseD;
    };
    // The Snare's maple (2026-12-24, rim-shot ladders Snare_rimshot_ladders_*, the middle version): the refitted Snare's
    // hoop rings 18-30 dB under its loudest tone (the SP Snare's 6 dB), so its noise and crack carry the metal: the
    // crack's pulses at half their level and 1.5 x wider (contact 1.8 -> 2.7), the burst from 1.5 kHz at half, the hoop's
    // noise 0.55 x and dying 1.4 x as fast, the knock 1.5 x
    static constexpr WoodTone kWoodTone { 0.30, 2.0, 1.12, 0.40, 0.70, 2.0, 0.50, 2.7, 1.5, 1.40, -1.5, 1.0, 0.5, 0.5, 0.55, 1.4 };
    // t: the rim shot's and head's wood tone
    void setWoodHoops(bool on, const WoodTone& t);
    // The hoop from its material (the toms' purpleheart, Kris 2027-01-01, ladders *_RimShot_Purpleheart_NEW: "allows the
    // drum to open up more at higher velocities compared to die cast"; until then kWoodTonePurple, set by ear, 2026-12-05;
    // plugin only; nullptr: as recorded, die-cast zinc). The rim
    // shots were built from a die-cast hoop (the rim-only partials that scale as (14 / D)^2 from 2 kHz on a 14" drum,
    // its bending, and the crack's modes: the hoop; the rim-only partials under that: the shell driven through it; the
    // contact pulses and burst: the stick's contact). Another material changes only those, from its data:
    //  - the stick's contact (Hertz: the stick's shaft across grain, the hoop's top across its grain): tau ~ E*^-2/5,
    //    its force's spectrum (the half-sine's, smoothed: (1 + 0.621 x^4)^-1/2, x = 2 f tau) against die-cast's scales
    //    everything the contact drives at f;
    //  - the hoop's own modes: f x sqrt((E / rho) / (E / rho)zinc) (the same height, the same I / A), as loud as the
    //    lighter hoop moves (x its mass's inverse against die-cast's), their loss the die-cast one's at the same Q
    //    (the mounting's) plus the wood's own (pi f (eta - eta zinc)).
    // The head's partials (shared with head hits) are as recorded: both hoops are rigid and clamp the head alike.
    struct HoopMaterial
    {
        double E, rho, eta;        // along the hoop: Young's modulus (Pa), density (kg/m^3), loss factor
        double eTop, nuTop;        // its top, where the stick lands: Young's modulus (Pa), Poisson's ratio
        double area;               // its section (m^2): 25 mm tall in both
    };
    // die-cast zinc (Zamak 3: E 86 GPa, 6.6 g/cm^3, internal friction about 0.002): a 3.5 mm wall 25 mm tall with its lip
    static constexpr HoopMaterial kHoopZinc { 86e9, 6600, 0.002, 86e9, 0.27, 110e-6 };
    // purpleheart (specific gravity 0.87, E 21.25 GPa along the grain, across it about a tenth; tan delta about 0.006,
    // dense tropical hardwoods' range 0.004 .. 0.019): a solid hoop 20 mm thick, 25 mm tall
    static constexpr HoopMaterial kHoopPurpleheart { 21.25e9, 870, 0.006, 2.1e9, 0.4, 500e-6 };
    // the stick's shaft on the hoop's top: hickory across the grain, crossed cylinders (7 mm shaft, 3 mm edge)
    static constexpr double kRimStickE = 1.5e9, kRimStickNu = 0.4, kRimContactR = 4.6e-3;
    void setHoopMaterial(const HoopMaterial* m) { hoopMat_ = m; if (r_) r_->setHoopMaterial(m); }
    // the contact time at the stick's speed v0 (m/s) on a hoop of this material (Hertz, kStickMass)
    static double rimContactTau(const HoopMaterial& m, double v0);
    // The toms' rim shots (Kris, 2027-01-01, ladders *_RimShot_DieCast_NEW: "sounds better"; plugin only; off: as
    // built). They were built with the head struck at r 0.9 at Snare 2's rim / head level, velocity by velocity, and its
    // hoop and crack at Snare 2's balance, velocity by velocity (tools/fit/toms_stereo/tools/build_rim_stereo.py), so
    // the drum's tone stalled from about velocity 50 to 100 and sat under the crack. In a rim shot the stick's tip
    // strikes the head as a head hit does (the shaft meets the hoop inches up the stick): the head part is the head hit
    // itself, one rim layer per head layer (its slots, tones and noise), so it follows the head at every velocity; the
    // hoop's parts and the crack (from the rim layer at that velocity, between two the harder) follow it at the hardest
    // hit's balance, levels as the modes sound (modalEnergy). Built once per drum from its data.
    void setTomRim(bool on);
    // The level match per engine drum: the Snare's wires-on model -3.0 dB, its wires-off model
    // -3.4 (their wood cross sticks' rms over velocities 0.3 .. 1, variation off); 0 for any other.
    // (The rim shots': woodRimTrimDb.)
    double woodHoopsTrimDb() const;
    void setDecay(double x);
    void setGlideAmt(double x) { glideAmt_ = x; if (r_) r_->setGlideAmt(x); }
    double glideAmt() const noexcept { return glideAmt_; }
    // Hit Variation's spread of where a head hit lands: the standard deviation, as a fraction of the head's radius, for
    // Hit Variation hv (0 .. 1) on a sizeIn" head (0.25: 0.015, as before; 1: 0.3"). The DRUM page draws it too.
    static double hitSpreadR(double hv, double sizeIn) noexcept
    {
        const double rMax = 0.3 / (0.5 * sizeIn);
        return hv <= 0.25 ? 0.015 * (hv / 0.25) : 0.015 + (rMax - 0.015) * ((hv - 0.25) / 0.75);
    }
    void setClickMix(double x) { clickMix_ = x; if (r_) r_->setClickMix(x); }
    // the next hits' gain on everything they make (the main Snare's Wire Tension crossfade, Kris 2026-12-24); 1: as before
    void setHitGain(double g) { hitGain_ = g; if (r_) r_->setHitGain(g); }
    // the main Snare's wires-on model in that crossfade: the next hits' head (tones, stick transient) x headGain, its
    // wires as Wire Tension has them (the loose wires' rattle), no level hold, no target; off: as before
    void setWiresStay(bool on, double headGain, double wiresGain = 1.0)
    {
        stay_ = on; headGain_ = on ? std::max(headGain, 1e-3) : 1.0; wiresGain_ = on ? wiresGain : 1.0;
        if (r_) r_->setWiresStay(on, headGain, wiresGain);
    }
    void setNoiseMix(double x) { noiseMix_ = x; if (r_) r_->setNoiseMix(x); }
    // The cross stick drives the head under it (plugin only: the snares, Kris 2026-12-31: "The crosstalk should excite
    // some of the drum modes underneath it a bit more and strike position should effect this"). A cross stick (Art::Side)
    // also plays the drum's head hit at the same velocity, `share` (amplitude) under it, each of its tones by its own
    // mode's shape where the stick lies (the Strike Position): |phi(pos)| / |phi(r0)| from the shapes grid, at most capDb
    // louder; the centre rings the main note round, further out the overtones, at the edge little of the head. Each tone
    // is energy-added to the cross stick's own in its slot; the head hit's noise bands (the wires, the head's own noise)
    // likewise, as the head's motion (and x noiseTrim). tones: each such slot rings at the head's own pitch and decay by
    // the head's share of it (the models whose cross stick tones are not the head's). contactMs > 0: the head's tones
    // driven by the stick pressed into the head, a soft contact that long (Hertz, p 1.5), the main note as loud.
    // share 0 (the default): off, as recorded.
    struct CrossStickHead
    {
        double share = 0, capDb = 12, contactMs = 0, noiseTrim = 1;
        bool tones = false;
    };
    void setCrossStickHead(const CrossStickHead& c) { xs_ = c; if (r_) r_->setCrossStickHead(c); }
    // The head's noise layer reshaped band by band (plugin only: the roto-toms given the 10"'s head noise, Kris
    // 2026-12-29): a head hit's noise band j x gain[j] as loud and length[j] x as long (its decay rate / length[j]).
    // Empty (the default): as recorded. Rim shots and side sticks as recorded.
    void setHeadNoiseShape(const std::vector<double>& gain, const std::vector<double>& length)
    {
        hnGain_ = gain; hnLen_ = length;
        if (r_) r_->setHeadNoiseShape(gain, length);
    }
    // the kit's velocity range; a model whose layers carry its recorded level steps keeps its own (DrumData::velRangeDb)
    void setVelRangeDb(double x) { velRange_ = d_ != nullptr && d_->velRangeDb > 0 ? d_->velRangeDb : x; if (r_) r_->setVelRangeDb(x); }
    // A fixed level trim for one articulation (gain, 1 = none): scales everything its strikes
    // make (modes, noise, contact transient).
    void setArtTrim(Art a, double gain) { artTrim_[(size_t) a] = gain; if (r_) r_->setArtTrim(a, gain); }
    // The fundamental's group (below 1.3 x the main mode) x this: a smaller head carries relatively less
    // air mass, which pulls a large drum's lowest modes down (plugin only: the 18" bass drum, 1.03)
    void setAirLoadingPitch(double x) { if (x != airPitch_) { airPitch_ = x; polesDirty_ = true; } if (r_) r_->setAirLoadingPitch(x); }
    void setStrikePos(double r);
    // A bass drum's strike: its beater's place on the head, as a fraction of where it lands by
    // default (1: the native strike radius; plugin only, the Beater Height, Kris 2026-11-29). No
    // effect on the other drums.
    void setKickStrike(double scale);
    // Hit Variation (plugin; Kris, 2026-11-29): how far each hit lands from where it is aimed, 0 .. 1.
    // 0.25 (the default): as before (the strike radius N(0, 0.015), the strike angle's wander by Lug
    // Detune); 0: every hit on the spot; 1: the radius N(0, 0.3" / the head's radius), the angle
    // N(0, 0.6 rad); linear between. Velocity and brightness variation stay. The bass drums' radius
    // never moves (their beater). Where the last hit landed: lastStrikePos(), lastStrikeAngle() (rad
    // from where it was aimed; drawn by a separate generator when it does not change the sound).
    void setHitVariation(double x);
    double lastStrikePos() const { return lastPos_; }
    double lastStrikeAngle() const { return lastAngle_; }
    void setSize(double inches);
    void setTubeLen(double x);
    // Shell depth (plugin only, not in the prototype; Kris, 2026-11-25), inches: the recorded
    // shell's and the one played. Equal: nothing changes. See depthPitch() and depthDecay().
    void setDepth(double recordedIn, double depthIn);
    // Snare wire tension (plugin only, not in the prototype; Kris, 2026-11-26). A snare's model
    // was fitted at one strainer setting, the tightest; the wires damp its modes, most of all the
    // low ones. setWireShares gives each slot the wires' share of its decay rate (wireShares()
    // below, from the drum's snares-off model); setWireTension(t), 0 tight (as recorded) .. 1
    // loose, keeps wireDampingKept(t) of that damping (1 at 0: bit-identical) and backs the wires
    // off the head: the wire noise kWireLooseDb (setWireLooseDb) x t^1.5 dB down and its decay rates
    // x (1 - kWireLooseDecay x t), from the next hit (Kris, 2026-11-30, render 93 b; before:
    // x (1 - 0.25 t) and x (1 - 0.6 t)).
    void setWireShares(const std::vector<double>& share);
    void setWireTension(double t);
    // The wires' ring x s: their noise bands' decay rates / s (1 by default: as fitted). The plugin
    // gives the snares' wires-on models kWireSustain (Kris, 2026-11-30, render 89 A: with a snare
    // no longer ringing along with itself, its wires' tail was a little weak; x 1.15 is about the
    // tail it had).
    void setWireSustain(double s) { wireSus_ = s > 0.1 ? s : 0.1; if (r_) r_->setWireSustain(s); }
    static constexpr double kWireSustain = 1.15;
    // Wire Tension's loose end backs the wires off the head (Kris, 2026-11-30, render 93 b): their
    // noise kWireLooseDb x t^1.5 dB down and its decay rates x (1 - kWireLooseDecay x t), so the
    // drum moves toward its wires-off sound as it opens up (before: x (1 - 0.25 t), x (1 - 0.6 t),
    // a long steady sizzle at loose).
    static constexpr double kWireLooseDb = 5.5, kWireLooseDecay = 0.4;
    // the loose end's dB per drum (kWireLooseDb by default): the plugin takes each snare the same
    // share of the way toward its own wires-off sound as the Snare (render 93 b)
    void setWireLooseDb(double db) { looseDb_ = db; if (r_) r_->setWireLooseDb(db); }
    // A smooth Wire Tension range (plugin only; Kris, 2026-12-13, the copper snare, sweep B): t 0 is
    // tighter than recorded ("tight 1"), the model as fitted falls where it does on the knob (the
    // t -> s table), t 1 is nearly the wires-off model (`off`, the same slots and layers). At each
    // strike, per slot and per noise band, three anchors (in log), A at s 0, the fit at s 0.5, C at
    // s 1, and a monotone cubic through them (pchip3, as scipy's PchipInterpolator):
    //  - a slot's decay rate: A x kRangeBodyTight under 600 Hz; C under 1.5 kHz x (off / on)^(1 - kRangeKept),
    //    the wires' damping of the head let go but kRangeKept of it (Wire Tension's fully loose share);
    //  - a band's level: A kRangeTightDb down under 1 kHz; C, where the wires add to the wires-off
    //    model's band, the wires-off band plus kRangeLooseDb less of the wires' excess (power);
    //  - a band's decay rate: A x (1 + k), k kRangeTightK under 1 kHz, to 4 kHz, above (the low buzz
    //    shortest); C, where the wires add, exp(w ln on + (1 - w) ln(off x the wire sustain)), w the
    //    excess's share (the wires' tail not lengthened).
    // The other Wire Tension (the shares, the loose dB and decay) is then off for this drum; the wire
    // sustain applies as before. tools: the copper's `tension3.py` (reference) builds the table.
    void setWireRange(const DrumData* off, std::vector<double> t, std::vector<double> s);
    // the range's loose end: how much of the wires' excess is gone at t 1 (dB, power; kRangeLooseDb by default; the Snare's
    // own, Kris 2026-12-22: its wires came off too soon)
    void setWireRangeLooseDb(double db) { rangeLooseDb_ = db; if (r_) r_->setWireRangeLooseDb(db); }
    // and the share of the wires' damping of the head kept at t 1 (kRangeKept by default)
    void setWireRangeKept(double k) { rangeKept_ = k; if (r_) r_->setWireRangeKept(k); }
    // The Snare's loose wires (plugin only; Kris, 2026-12-22, sweep S32, the loose side reworked 2026-12-23, variant K;
    // tools/fit/new_drums/snare_wires.py is the reference). With setWireRange (its target: data().wireTarget, the wires-off
    // sound on this model's slots; its t -> s table ending at (v0, 0.5)), the knob from v0 (the model as fitted) to 1 is the
    // loose side, L = (t - v0) / (1 - v0):
    //  - the head comes forward: each slot's amplitude and decay rate move to the target's (u = headU L);
    //  - the wires hit the head: kWires groups, each a mass on a spring (fw x 0.85 .. 1.15 Hz, damping 0.02) pulled up to
    //    -pre against the head's motion h (the bank's tones below 3.6 x the main note, (L + R) / 2, / hnorm), a linear
    //    contact (fc Hz, damping 0.3) where a wire is above the head; looser, pre x (1 - L / gap) and fw x (1 - slack L).
    //    The buzz b: the contact force (mean) above 1 kHz; E its rms over kWireEnvT; E_fit the same wires at the default's
    //    preload; x = clip(E / E_fit, 0, 30)^w, w the smoothstep of L / ramp;
    //  - the wires' noise (its tone as fitted) x G = k g, g x smoothed over kWireGainT from 1 at each hit (the level follows
    //    the contact smoothly: S32's 0.3 ms grain gated the noise, which sounded bit-crushed), k per hit from the table
    //    (articulation, velocity, L: the wires' energy over the tones' the default's + xdb L dB);
    //  - the wires' noise bands ring as one, longer: each decay rate rate^(1 - L) median^L (1 - dl L), the median the
    //    layer's (no band outlasting the rest: the tail's "swoosh");
    //  - the target's noise fills in x w (1 - clip(smooth3ms(x k 10^(-xdb L / 20)), 0, 1)).
    // At or below v0 it plays as before. A stereo drum only (the head's motion is the shared bank's).
    // V3 (the Snare, Kris 2026-12-23; snare_wires.py's Snare3): split on, the wires' noise parted at the head's range, each
    // band's weight w 1 below splitLo, 0 above splitHi (log between, at its centre): the low part does not follow the contact,
    // it fades as the wires loosen (x (1 - L)) and the target's noise comes in there (x L); the high part, the rattle,
    // follows the contact as above (k from the rattle's own energy). And the level: each hit x lvl, from a table over
    // articulation, velocity and knob (the knob, not L: the tight side too), keeping its loudness at the default's.
    struct WireContact
    {
        double v0 = 0.15, hnorm = 1, pre = 0.0372, fw = 120, gap = 0.85, slack = 0.5, fc = 3000, ramp = 0.35;
        double headU = 0.5, xdb = 6, dl = 0.25;
        std::vector<double> vels;                          // the table's velocities, descending (1 .. 0)
        std::vector<double> Ls;                            // its L, ascending (0 .. 1)
        std::array<std::vector<double>, kNumArts> k;       // per articulation: k[vel * Ls.size() + L]
        bool split = false;
        double splitLo = 1000, splitHi = 3000;
        std::vector<double> lvlKnobs;                      // the level table's knob points, ascending (empty: no level table)
        std::array<std::vector<double>, kNumArts> lvl;     // per articulation: lvl[vel * lvlKnobs.size() + knob]
    };
    static constexpr int kWires = 8;
    static constexpr double kWireEnvT = 0.010, kWireGainT = 0.008;   // the loose wires' contact level and gain smoothing (s)
    // Hit Variation's amounts at the default 25 % (Kris, 2026-12-23; x hv / 0.25): the strength (velocity, sd), the upper
    // tones' and stick attack's tilt (dB per octave, sd), a rim shot's crack / cross stick's knock (dB, sd), and the
    // outward scatter's edge tones (x the scatter's share of the way to the rim)
    static constexpr double kVarVel = 0.015, kVarTilt = 0.25, kVarCrackDb = 1.0, kVarEdge = 3.0;
    void setWireContact(const WireContact* c) { wc_ = c; if (r_) r_->setWireContact(c); }
    // The kit's snare buzz through this snare's own wires (Kit::setBuzzFromWires; Kris, 2026-12-27: "it has to come from
    // the same wire tension model ... based on the physical snare drum in the kit"). h: the head's motion as the wires see
    // it (1: the head's low tones' peak in a full-velocity hit). Past the wires' seating (kBuzzSeat x the drop of
    // WireContact's preload at the setting), its share (^0.7, full at kBuzzFull) lifts each of this snare's own noise
    // bands toward a full head hit's level at that Wire Tension (Drum::wireImage) x kBuzzLevel, and each band rings down
    // at its wires' decay there. The setting: the knob, or kBuzzWireT where the knob is tighter ("a longer wire buzz
    // setting" for the other drums' resonance). out: this channel's buzz; outR: the R channel's (its own noise and
    // bands, the same share), for a stereo drum. Nothing without WireContact. Plugin only.
    void buzzWires(const double* h, int n, double* out, double* outR);
    void buzzIdle(int n);   // nothing drives the head this block: the wires' bands ring down
    bool hasWires() const noexcept { return wc_ != nullptr; }
    // The wires thrown on or off by the strainer (Kris, 2026-12-27: his recordings of another snare's wires turned off and
    // on at three tensions, "do something like this sound when we do turn wires off or on (modeled sound) but matching the
    // snare"; "It doesn't seem to excite the sound of the open bottom head"). Their shape: the lever moving the wires across
    // the head (a swell kThrowSwellMs up, kThrowSwellDb under the snap), the snap (kThrowSnapMs on, kThrowSnapOffMs off) and
    // its bounces (kThrowBounceMs, kThrowBounceDb). Each is this drum's own noise bands at a head hit of kThrowVel at its
    // Wire Tension: a quick rattle (kThrowFastRate) over its wires' ring at their decay there (kThrowTailDb under, less
    // toward tight; off: kThrowOffRate times faster), the bands above kThrowClickHz a sharp click. The snap knocks the
    // head: the open drum's own tones below kThrowHeadHz (its wires-off model on the same slots, setWireRange, where it has
    // one) at that hit, kThrowHeadDb under it and kThrowHeadTilt per octave up from the main note (the wires slap the
    // snare-side head along their length), ringing as the open drum (off) or as this one (on); less toward tight, none at
    // the tightest. renderThrow adds it while it lasts (L into out, its R channel's noise into outR, the head to both).
    // Plugin only.
    void throwWires(bool on);
    bool throwing() const noexcept { return thLeft_ > 0; }
    void renderThrow(double* out, double* outR, int n);
    static constexpr double kThrowVel = 0.3, kThrowSwellMs = 40, kThrowSwellDb = -4, kThrowSnapMs = 120, kThrowSnapOffMs = 80,
                            kThrowOffRate = 1.3, kThrowClickHz = 3000, kThrowClickRate = 400, kThrowHeadHz = 2000, kThrowHeadDb = -9,
                            kThrowFastRate = 60, kThrowTailDb[2] = { -22, -10 },   // the tail: tightest, fully loose
                            kThrowHeadTilt = 6.0;                                  // dB per octave above the main note
    static constexpr int kThrowBounces = 3;
    static constexpr double kThrowBounceMs[kThrowBounces] = { 32, 70, 115 }, kThrowBounceDb[kThrowBounces] = { -9, -12, -18 };
    static constexpr double kBuzzWireT = 0.5, kBuzzLevel = 0.5, kBuzzSeat = 0.004, kBuzzFull = 0.25;
    // The wires choking the head (the copper, Kris 2026-12-23; tools/fit/new_drums/copper_v3.py): after each head or rim
    // hit the tones below cut x the main note fall depthDb (linear in dB, an extra damping) from tLand over ramp s, as the
    // wires land back; looser (setWireContact's L) they land at tLand / (1 - 0.5 L) and choke depthDb (1 - L); null: none
    struct WireChoke { double tLand = 0.045, ramp = 0.030, depthDb = 19.0, cut = 1.24; };
    void setWireChoke(const WireChoke* c) { ch_ = c; }
    // A stereo drum's R channel noise partly L's (the Snare, Kris 2026-12-22): per band R's white noise is sqrt(rho) L's +
    // sqrt(1 - rho) its own, rho from rho0 at a hit to rho1 (time constant tau s); the stick's burst noise rhoB of L's
    void setNoiseShare(double rho0, double rho1, double tau, double rhoB);
    static constexpr double kRangeBodyTight = 1.12, kRangeKept = 0.075, kRangeTightDb = 2.0, kRangeLooseDb = 14.0;
    static constexpr double kRangeTightK[3] = { 0.8, 0.5, 0.35 };
    // The monotone cubic through (0, v0), (0.5, v1), (1, v2) at s, as scipy's PchipInterpolator
    static double pchip3(double v0, double v1, double v2, double s);
    // A ring cap: from the next strike of articulation art, the partials from lo to hi Hz ring for at
    // most t60 seconds (their decay rate raised to 6.91 / t60 where it is lower). The plugin caps
    // the long, stray rings of the piccolo and the Popcorn Snare (Kris, 2026-11-30). None by default.
    void addRingCap(Art art, double lo, double hi, double t60) { ringCaps_.push_back({ art, lo, hi, 6.907755 / t60 }); if (r_) r_->addRingCap(art, lo, hi, t60); }
    void clearRingCaps() { ringCaps_.clear(); if (r_) r_->clearRingCaps(); }
    // The fundamental's cluster evened (as tools/snares_off.py does for the piccolo's wires-off
    // model): from the next strike, no mode from 0.82 to hi (1.05 by default) x f_main rings longer than the
    // cluster's strongest, at any Wire Tension (Kris, 2026-11-30: loose wires let the piccolo's
    // lower modes outlast it, its pitch sliding down). Off by default.
    void setEvenFundamental(bool on, double hi = 1.05) { evenFund_ = on; evenHi_ = hi; if (r_) r_->setEvenFundamental(on, hi); }
    // A layer's band gain: articulation art's velocity layer `layer` (0 the hardest) with its partials
    // from lo to hi Hz db louder, before the layers are blended. The plugin evens out a recorded hit
    // whose balance stands apart from its neighbours' (Kris, 2026-11-30: the piccolo's second rim
    // shot layer, an octave's tilt up). None by default.
    void addLayerGain(Art art, int layer, double lo, double hi, double db) { layerGains_.push_back({ art, layer, lo, hi, std::pow(10.0, db / 20.0) }); if (r_) r_->addLayerGain(art, layer, lo, hi, db); }
    static double wireDampingKept(double t);

    double tuneRatio() const { return tune_; }
    double decayMul(double f) const;            // multiplies decay rates (decay parameter)
    const DrumData& data() const { return *d_; }
    bool silent() const { return ((! bankActive_ && ! twinActive_) || noBank_) && nTr_ == 0 && nPulse_ == 0 && nBurst_ == 0 && ! noiseActive_ && (! r_ || r_->silent()); }
    // The modal slots ringing: the kit's cost estimate for rendering this drum (heaviest first).
    int ringingSlots() const { return nAct_; }
    double bandNorm(int j) const { return bnorm_[(size_t) j]; }

    // Test hook: replace all noise by silence (deterministic output for the reference test).
    void setNoiseless(bool b) { noiseless_ = b; if (r_) r_->setNoiseless(b); }

private:
    using C = std::complex<double>;
    struct Ramp { int start, len; int pos; };        // re-strike damping ramp on a transient
    struct Transient
    {
        int nm = 0, pos = 0, nRamps = 0;
        double tuneUsed = 0;
        // per mode: f, d, state, step
        double f[64], d[64];
        C c[64], p[64];
        Ramp ramps[4];
        double fac[4][64];
    };
    struct Pulse { double tc, fp, a; int pos; };
    struct Burst { double pk[32], tp[32], dd[32], e[32]; bool decaying[32]; int pos; };

    void useArt(Art a);
    void contactDamp(double vel, Art art, std::vector<double>& fac, double& tc);
    void strikeGain(double r, Art art, std::vector<double>& g) const;
    void gridRow(const std::vector<std::vector<double>>& grid, double r, std::vector<double>& out) const;
    void updateDecayCache();
    void designBands();
    Transient& newTransient();
    Pulse& newPulse();
    Burst& newBurst();
    void computePoles(bool all, double gam);
    void renderBank(double* out, int n);
    void renderNoise(double* out, int n);
    void renderNoiseRun(double* out, int n, const double* fade, bool first);   // fade: the felt's, or nullptr
    void renderTransients(double* out, int n);
    void renderPulses(double* out, int n);
    void renderBursts(double* out, int n);
    void renderBurstsPart(double* out, int n);

    const DrumData* d_ = nullptr;
    const KitData* kit_ = nullptr;
    double sr_ = 44100;
    bool restrike_ = true, variation_ = true, noiseless_ = false, layerBlend_ = false, wood_ = false;
    double rimRing_ = 1.0;   // setRimRing
    double rimTau0_ = 0.0, rimCrack_ = 1.0, rimCrackHz_ = 2000.0;   // setRimContact
    const WoodTone* wt_ = &kWoodTone;
    const HoopMaterial* hoopMat_ = nullptr;   // setHoopMaterial
    std::vector<char> hoopKind_;              // the rim shot's parts: 1 the hoop's own modes, 2 the shell through it (makeWoodKinds)
    bool tomRim_ = false;                     // setTomRim
    std::vector<Layer> tomRimL_;
    // the head type and the felt beater (setCalf, setFeltBeater), from the next hit
    bool calf_ = false, felt_ = false;
    bool calfSplit_ = false;
    double calfLocal_ = 0.5;
    std::vector<double> calfE0_, calfE1_, calfFq_;   // per slot at the strike: head partial energy before / after CALFTONE, frequency
    HeadTone calfT_ = kCalfHead;
    // the softer contact's force at the last hit (unit impulse, per sample), and what the driven
    // modes play before the striker leaves (the one-shot ring, read by render)
    std::vector<double> contactF_, oneShot_;
    std::vector<std::complex<double>> contactB_;
    int oneShotPos_ = 0, oneShotLeft_ = 0;   // read position; samples ahead still to play
    int contactPulse(double m, double v0, double K, double p, double lam, double Kf, double pf, double lamf);
    void renderOneShot(double* out, int n);
    std::vector<signed char> woodKind_;   // per slot: 1 the hoop's rim-only partials, 2 rim-only body, 0 else (Drum::init)
    void makeWoodKinds();
    double woodRimTrimDb() const;
    bool isKick_ = false, isOctoban_ = false;
    int K_ = 0;
    Art art_ = Art::Head;
    const std::vector<Layer>* L_ = nullptr;

    // parameters
    double lugU_ = 0, lugBoost_ = 1, lugGlide_ = 1, lugWander_ = 0.15; // Lug Detune's character
    double hitVar_ = 0.25, lastPos_ = 0.35, lastAngle_ = 0;            // Hit Variation, the last hit
    uint32_t drawRng_ = 0x2545F491u;                                    // the drawn angle when it is not heard
    std::vector<double> lugShift_;                                      // per slot: the fundamental group's shift at u = 1
    double decayN_ = 1, tuneDecay_ = 1;   // Tune's loss law (init) and its factor on the decay rates (setTune)
    bool tunePhysics_ = false;            // setTunePhysics
    double tune_ = 1, lug_ = 0, decay_ = 1, glideAmt_ = 1, clickMix_ = 1, noiseMix_ = 1, velRange_ = 30;
    double tuneSemi_ = 0, baseTune_ = 0;   // setTune, setBaseTune
    void applyTune();
    std::vector<double> hnGain_, hnLen_;   // setHeadNoiseShape
    const StrikeShape* strikeShape_ = nullptr;   // setStrikeShape
    // this hit's strike shape (strike): each band's dB and ln ring factor, w and the velocity applied
    struct ShapeNow { bool on = false; double db[StrikeShape::kBands] {}, ring[StrikeShape::kBands] {}; };
    ShapeNow shapeAt(double vel) const;
    static double shapeBand(const double* v, double f);   // log-frequency interpolation, flat past the ends
    double hitGain_ = 1;   // setHitGain
    bool stay_ = false; double headGain_ = 1, wiresGain_ = 1;   // setWiresStay
    std::array<double, kNumArts> artTrim_ { 1.0, 1.0, 1.0 };
    double airPitch_ = 1;
    double strikePos_ = 0.35, sf_ = 1, sizeIn_ = 14, tubeLen_ = 1, depthQ_ = 1, recDepthIn_ = 10;
    double depthPitch(double f) const;
    double depthDecay(double f) const;
    std::vector<double> tubefac_;
    std::vector<double> wireShare_, wireFac_; // wire tension: per slot, the share; the decay-rate factor (1: as recorded)
    double wireT_ = 0, wireSus_ = 1, looseDb_ = kWireLooseDb;
    double rangeLooseDb_ = kRangeLooseDb, rangeKept_ = kRangeKept;
    const DrumData* rangeOff_ = nullptr;               // setWireRange: the wires-off model (null: off)
    std::vector<double> rangeT_, rangeS_;              // its t -> s table
    double rangeS() const { return rangeS(wireT_); }   // s at the Wire Tension set
    double rangeS(double t) const;                     // s at Wire Tension t
    struct RingCap { Art art; double lo, hi, dmin; };
    std::vector<RingCap> ringCaps_;
    bool evenFund_ = false;
    double evenHi_ = 1.05;
    struct LayerGain { Art art; int layer; double lo, hi, g; };
    std::vector<LayerGain> layerGains_;
    void updateWireFac();

    // bank state
    std::vector<C> z_, zrm_;
    std::vector<double> F_, D_, gw_, dmul_;
    bool hasGw_ = false, bankActive_ = false, zrmValid_ = false;
    int rmLeft_ = 0, rmTot_ = 1;
    double gam_ = 0, gam2_ = 0, tau_ = 0.05, tau2_ = 1.0;
    // lug twins: the old Lug Detune's (DrumData::lug) or the lug tones' extra tones (setLugTones), twN_ of them, each
    // on its slot twSlot_; capacity for lugs::kMaxExtraTones made at init
    std::vector<C> zt_, zrmt_;
    bool twinActive_ = false, zrmtValid_ = false;
    std::vector<int> twSlot_;
    int twN_ = 0;
    // the lug tones (setLugTones): applied at the next hit
    const lugs::Tones* lugT_ = nullptr;
    const lugs::Tones* lugPending_ = nullptr;
    bool lugHasPending_ = false;
    struct AppliedPtr   // the tones applied, read off the audio thread (an atomic the drums' vector can still move)
    {
        std::atomic<const lugs::Tones*> p { nullptr };
        AppliedPtr() = default;
        AppliedPtr(AppliedPtr&& o) noexcept : p(o.p.load()) {}
        AppliedPtr& operator=(AppliedPtr&& o) noexcept { p.store(o.p.load()); return *this; }
    } lugApplied_;
    std::vector<double> lugFac_, twFac_, magX_;   // per slot: the hit's main-tone factor; per twin: its; per slot: the decay exponent
    void applyLugTones();
    // scratch
    std::vector<C> pblk_, ptw_;
    std::vector<double> wblk_, mag_, gr_, gi_, hr_, hi_;
    std::vector<int> act_;
    int nAct_ = 0;
    // a stereo drum's one bank (DrumData::bankOutL / R): each slot's state as its louder channel hears it, read
    // as it is into that channel (domL_: L) and through the cross weight (cXr_, cXi_) into the other; the lug
    // twins by their slot's; actX_ the ringing slots louder in R (act_ those louder in L)
    bool shared_ = false;            // this drum rings a stereo bank
    bool noBank_ = false;            // this drum is a stereo drum's R channel: no bank of its own
    std::vector<char> domL_, twDomL_;
    std::vector<double> cXr_, cXi_, cLabs_, twXr_, twXi_, wr_, wi_;
    std::vector<C> cL_;
    std::vector<int> actX_, twL_, twR_;
    void renderBank2(double* outL, double* outR, int n);
    bool polesDirty_ = true, magDirty_ = true;
    std::vector<double> scratchA_, scratchB_, scratchC_, scratchPh_;
    CrossStickHead xs_;                  // setCrossStickHead
    std::vector<double> xsG_, xsS0_, xsW_;   // a cross stick's head tones: their gains where the stick lies, the shapes at r0, the head's share of each slot

    // noise bands
    std::vector<BandPass> bp_;
    NoiseBank noise_;
    std::vector<double> bnorm_, env_, nd_, bandfc_, bmul_, effEnv_, effR_;
    // The felt beater's noise fade (2026-12-24): at a felt hit on noise already running, each band's new level
    // (nAdd_) comes in along the contact force's running sum (nFade_, 0 to 1 over the contact) and the restrike's
    // drop of the old noise (nEm_) along the same curve, instead of in one sample; env_ holds the whole level
    std::vector<double> nAdd_, nAddEff_, nFade_, nOldW_;
    int nFadeLeft_ = 0, nFadePos_ = 0;
    double nEm_ = 1.0;
    bool noiseActive_ = false;
    Noise vrng_ { 1 };

    // modelled contact transient
    std::vector<Transient> tr_;
    int nTr_ = 0;
    std::vector<Pulse> pulses_;
    int nPulse_ = 0;
    std::vector<Burst> bursts_;
    int nBurst_ = 0;
    std::vector<BandPass> bbp_;
    NoiseBank burstNoise_;
    std::vector<double> bbnorm_;
    std::vector<double> benv_;            // scratch: summed burst envelopes [sample][band]
    int maxBlock_ = 1024;
    // the loose wires (setWireContact)
    const WireContact* wc_ = nullptr;
    double wcL_ = 0, wcW_ = 0, wcK_ = 1, wcPre_ = 0, wcFw_ = 0;
    double wcTrim_ = 1;                                // V3: this hit's level gain (the contact reads the head's motion before it)
    bool split_ = false;                               // V3: the wires' noise split this hit (WireContact::split, loose)
    std::vector<double> spGa_, spGb_, spFa_, spFb_;     // per band: its wires x (G spGa + spGb), the target's x (F spFa + spFb)
    double wireLevel(Art art, double vel) const { return wireLevel(art, vel, wireT_); }   // V3's level table at the knob
    double wireLevel(Art art, double vel, double t) const;
    const WireChoke* ch_ = nullptr;                    // the wires' choke (setWireChoke)
    double chAge_ = 0, chT0_ = 0, chT1_ = 0, chRate_ = 0, chNow_ = 0;   // samples since the hit, the window, nepers per sample
    std::vector<char> chMask_;                         // the choked tones
    void chokeStep(int b);
    struct WireSim
    {
        double y[kWires] {}, v[kWires] {};
        double hp1 = 0, hp2 = 0, e = 0;             // the buzz's high pass, its rms over kWireEnvT
    };
    WireSim wSim_, wFit_;
    // throwWires: on or off, samples since and left; per band its peak, rate and the click's peak; the head's tones (their
    // state and step per sample); the rows; its own noise
    bool thOn_ = false;
    int64_t thT_ = 0, thLeft_ = 0;
    double thHead_ = 0, thTail_ = 0;
    std::vector<double> thP_, thR_, thC_, thRow_;
    std::vector<std::complex<double>> thZ_, thStep_;
    NoiseBank thNoise_;
    // buzzWires: the head motion's envelope; the bands' levels, rates, envelopes, rows; the seated share; their noise
    double bzPrev_ = 0;
    std::vector<double> bzPeak_, bzRate_, bzEnv_, bzRow_, bzEb_;
    NoiseBank bzNoise_;
    void buzzNoise(const double* g, int n, double* out);        // the bands toward a full hit's x kBuzzLevel x g, ringing down
    void wireImage(double vel, double t, double* peak, double* rate) const;   // strike()'s noise layer, head, at t
    double hPrev_ = 0, eS_ = 0, gS_ = 0;                // the head's last motion; the fill's 3 ms smoothing; the gain's
    double hpB0_ = 0, hpB1_ = 0, hpB2_ = 0, hpA1_ = 0, hpA2_ = 0, s3b_ = 0, s3a_ = 0, sEb_ = 0, sEa_ = 0, sGb_ = 0, sGa_ = 0;
    std::vector<int> lowIdx_;                           // the slots below 3.6 x the main note
    std::vector<double> hBuf_, gBuf_, fBuf_;            // per render: the head's motion, the wires' gain, the fill's
    double* hOut_ = nullptr;                            // renderBank2 adds the head's motion here when set
    const double* extG_ = nullptr; const double* extF_ = nullptr;   // a stereo drum's R channel: L's gains
    std::vector<double> env2_, nd2_, eff2_, effR2_;     // the target's noise (the fill)
    double wireLoose() const { return wireLoose(wireT_); }
    double wireLoose(double t) const;
    double contactK(Art art, double vel, double L) const;
    void contactGains(int n);
    double wireStep(WireSim& w, double h, double hv, double pre, double fw);
    // the noise share (setNoiseShare; R channel)
    bool share_ = false;
    double shRho0_ = 0, shRho1_ = 0, shTau_ = 0.01, shRhoB_ = 0;
    long shT_ = 0;
    uint32_t noiseSeed_ = 0, burstSeed_ = 0;
    std::vector<double> mixA_, mixB_, bmixA_, bmixB_;
    std::unique_ptr<Drum> r_;   // a stereo drum's R channel (stereo())
};

class Kit
{
public:
    static constexpr int kChunk = 1024;   // default internal render chunk (a multiple of the 32-sample bank block)

    // chunk: the longest piece rendered in one go (a multiple of 32). The prototype renders each
    // stretch between hits in one call; modalis_render --one-call does the same with a long chunk.
    void init(const KitData* data, bool restrikeDamp = true, bool variation = true, int chunk = kChunk);
    // The kit builder (plugin only): the kit's drums as a list of instances of the baked models, in
    // any order, a model any number of times (each instance its own drum: its own ring, settings and,
    // with a salt, its own random streams). Drum i below is instance i. The list 0 .. N-1, salts 0, is
    // init (data) exactly.
    struct Instance
    {
        int model = 0;          // index into data->drums
        uint32_t salt = 0;      // Drum::init's
    };
    void init(const KitData* data, const std::vector<Instance>& instances, bool restrikeDamp = true, bool variation = true,
              int chunk = kChunk);
    int modelOf(int drum) const { return model_[(size_t) drum]; }
    void prepare(double sampleRate);
    void reset();

    int numDrums() const { return (int) drums_.size(); }
    Drum& drum(int i) { return drums_[(size_t) i]; }
    void strike(int drum, double vel, Art art) { drums_[(size_t) drum].strike(vel, art); }
    // 0 .. 2: the prototype's range is 0 .. 1; the plugin maps its Snare Buzz 0 .. 1 to 0 .. 2
    void setSnareBuzz(double x) { buzz_ = x < 0 ? 0 : x > 2 ? 2 : x; }
    // The wires' tone (Kris, 2026-11-28, render 99 E; plugin only, off by default: the prototype's
    // buzz, so modalis_render and the port check are untouched). On:
    //  - the drum that rattles them colours them: its frequency (the zero crossings of the snare
    //    head's sympathetic motion, smoothed over 12 ms) tilts the wire bands above 2 kHz, darker
    //    for a lower driver (kWireTiltDb per octave below the snare's own f_main, at most 4 dB per
    //    octave either way), and the bands at that frequency and its 2nd and 3rd harmonics come up
    //    (kWireBumpDb, 1/3 octave wide, the harmonics at 1/2 and 1/3);
    //  - the drums below the head's modes (kicks, floor toms, gong drum) still move it with the
    //    air: the kit low-passed (four one-poles at kWireAirHz) x kWireAirGain x the buzz joins the
    //    motion that seats the wires (the wires only: the head's ring is as before);
    //  - the wires kWireLevelDb up (the tone's level match).
    // setWireAir: a drum's share in that air (1 by default); the plugin gives the bass drums
    // kWireAirKick (Kris, 2026-11-28: they rattled the wires far too much, halved; 2026-11-29,
    // render 102 D: 0.2, "over emphasized on Kicks"), the floor toms and the gong drum kWireAirLow
    // (2026-11-29: "10-15% less"; their wire band 1.2-1.3 dB down).
    static constexpr double kWireTiltDb = 3.0, kWireBumpDb = 3.0, kWireAirGain = 0.15, kWireAirHz = 150.0,
                            kWireLevelDb = 1.0, kWireAirKick = 0.2, kWireAirLow = 0.9;
    void setWireTone(bool on) { wireTone_ = on; }
    // Each snare's buzz from its own wires (Kris, 2026-12-27; plugin only, off by default: the prototype's buzz, so
    // modalis_render and the port check are untouched). On: each snare's head rings along with the kit as before; for a
    // snare with wires (Drum::hasWires) that motion (with the bass drums' air, setWireTone) plays its own wires
    // (Drum::buzzWires): its own noise bands at its Wire Tension's levels and decays, seated by its wires' preload, in its
    // own stereo image (each channel its own noise; then its Width and Pan), not the baked buzz bands or setWireTone's
    // colouring. A model without wires (a wires-off model) still rings and buzzes as before (its baked bands). Snare Buzz
    // still sets how strongly the kit drives the head.
    void setBuzzFromWires(bool on) { buzzWires_ = on; }
    // A snare's own wires' buzz (setBuzzFromWires) x g, and whether its head's ring is heard or only moves its wires (1, true
    // by default)
    void setSymWires(int drum, double g, bool headOut);
    // A snare's wires thrown on or off (Drum::throwWires; the plugin, when its Snares switch moves): its own sound, into its
    // own channels before its level, Width and Pan, and the mix (it does not drive the buzz)
    void throwWires(int drum, bool on) { drums_[(size_t) drum].throwWires(on); }
    void setWireAir(int drum, double share);
    // A snare's sympathetic drive x g (1 by default): its head's ring along with the kit, and so its
    // wires' buzz. The plugin sets kWiresOffSym on a snare's models while its Snares switch is off
    // (Kris, 2026-11-29: "switching the main snare wires off should bring the overall buzz down
    // automatically to something very low"). What rings dies away as it would.
    void setSymDrive(int drum, double g);
    // A snare's whole ringing along with the kit x g (1 by default): its head's ring and its wires'
    // buzz both g times as loud, the wires seated as before (the head's motion that seats them is
    // measured against its href x g). The plugin brings the piccolo's down to the Standard's level
    // (Kris, 2026-11-29).
    void setSymRing(int drum, double g);
    static constexpr double kPiccoloSymRing = 1.84;   // +5.3 dB (0.65 until 2026-12-27, then 0.55; see docs/ENGINE.md)
    static constexpr double kWiresOffSym = 0.1;   // the ring -20 dB, the wires far below
    // a snare's Snares switch off (setBuzzFromWires; Kris, 2026-12-27, "commit the changes with -6 for snares off"): its
    // snares-off drum rings along at kWiresOffSym, without buzz; its snares-on drum's wires buzz this much (-6 dB), its head unheard
    static constexpr double kWiresOffBuzz = 0.5011872336272722;   // -6 dB
    // A snare's sympathetic head ring and wire buzz on or off (on by default, as in the prototype,
    // where every snare rings along). The plugin turns off the models of the Snare size not chosen
    // (Kris, 2026-11-28: STANDARD or PICCOLO), so only one main snare rings along. Off, nothing
    // drives it from the next chunk on and what rings dies away as it would (no click). No effect
    // on a drum with no sympathetic bank.
    void setSymActive(int drum, bool on);
    // The other engine drums of the same drum (the Snare's wires-off model and its piccolo's pair;
    // none by default, as in the prototype, where each snare is a drum of its own): their sound does
    // not drive this one's ring and buzz. A snare's own hit already has its wires in it (Kris,
    // 2026-11-30: the Snare struck alone was ringing along with itself through its twin, about
    // -16 dB under the hit).
    void setSymTwins(int drum, const std::vector<int>& twins);
    void setNoiseless(bool b);

    // The pool the drums render through (borrowed: the caller owns it, prepares it off the audio
    // path and may share it, as the merged kit will with the cymbals). nullptr (the default): every
    // drum on the calling thread, as before. The output is bit-identical either way, at any
    // number of threads (docs/ENGINE.md, "Kit").
    void setPool(dhpool::JobPool* pool) { pool_ = pool; }

    // Writes n samples (mono kit mix, every drum at unity) to out.
    void render(double* out, int n);

    // Per-drum output gains for renderStereo (level, pan and any master gain folded in). Changes
    // ramp linearly over the next render call. The drums' acoustic coupling (snare buzz) uses
    // the unfaded sound; a snare's sympathetic head and wire buzz follow that snare's gains.
    void setDrumGains(int drum, double left, double right);
    // The plugin's stereo image (Kris, 2026-11-27, render 59 A): a drum at gain g and pan p (-1..1)
    // reaches both channels however far it is panned, as a player's two ears hear it. The far
    // channel is kBleedDb down at hard pan (|p| times that in dB between; the power kept, so a
    // centred drum is at 0 dB in each, as before), kBleedItdMs later (|p| times that) and high-cut
    // from 20 kHz down to kBleedShadowHz at hard pan (log in |p|; faded in over the first 0.1 of pan).
    // Under 0.005 (the PAN knob's C) is the centre exactly. Pan changes ramp the delay over a
    // render call. Not in the prototype (modalis_render never calls it); a centred drum is
    // bit-identical to setDrumGains (g, g).
    static constexpr double kBleedDb = 4.0, kBleedItdMs = 0.4, kBleedShadowHz = 6000.0;
    void setDrumImage(int drum, double gain, double pan);
    // A stereo drum's width (Kris, 2026-12-27, mockup WIDTH_in_PAN E): its own image narrowed or widened before Pan places
    // it, every part of it (tones, noise, rim, wires) alike: its side (L - R) / 2 times w, its middle (L + R) / 2 as it is.
    // 0 mono, 1 as recorded (the default: bit-identical, nothing done), 2 twice the side. Changes ramp over a render call.
    // Not in the prototype (modalis_render never calls it). A mono drum: nothing.
    void setDrumWidth(int drum, double w);
    void snapGains() { gainL_ = targetL_; gainR_ = targetR_; panNow_ = panTarget_; widthNow_ = widthTarget_; for (auto& s : shell_) s.amt = s.target; }

    // Shell resonance (Kris, 2026-11-28; Shell.h): the drum's maple shell ringing in its own
    // bending modes, driven by the drum's sound and added to it, before the mix (so the snare
    // buzz hears it too). setting 0 .. 1: 0 off, 0.5 the shell 9 dB under a tom's or snare's
    // full-velocity hit, 1 twice that bank (about 3 dB under). Changes ramp over a render call.
    // depthIn: the shell's depth (Size), inches; 0 as drawn. A drum without a Shell.h entry has
    // no shell. Not in the prototype: 0 (the default, modalis_render's too) is bit-identical to
    // no shell at all.
    void setShellResonance(int drum, double setting);
    void setShellDepth(int drum, double depthIn);
    // the shell's diameter and lugs for its own modes (0: as drawn; the 18" bass drum, plugin only: 18", 8)
    void setShellSize(int drum, double diamIn, int lugs);
    // Writes n samples of the stereo mix to L and R.
    void renderStereo(double* L, double* R, int n);

private:
    using C = std::complex<double>;
    struct Sym
    {
        int drum = 0;
        std::vector<double> F, D, c, w;
        std::vector<C> y, p;
        std::vector<double> yr, yi, pr, pi;
        double href = 1, env = 0;
        bool active = true;
        // the wires' tone (setWireTone): the air's low-pass, the driver's zero crossings, the bands' gains
        double air[4] {}, zc = 0, lastH = 0;
        double drive = 1;   // setSymDrive
        double ring = 1;    // setSymRing
        double wiresG = 1;  // setSymWires: its own wires' buzz x this
        bool headOut = true; // setSymWires: its head's ring heard (false: it only moves its wires)
        std::vector<int> twins;   // setSymTwins
        std::vector<double> bandMul, bandCen;
        NoiseBank wires;                      // gain per band: band norm x wire-noise peak
    };
    void renderChunk(double* out, double* L, double* R, int n);
    static void renderDrumJob(void* kit, int drum); // one drum into its own buffer (a pool job)

    const KitData* data_ = nullptr;
    std::vector<Drum> drums_;
    std::vector<int> model_;   // each drum's model (index into data_->drums)
    const DrumData& dataOf(int drum) const { return data_->drums[(size_t) model_[(size_t) drum]]; }
    std::vector<Sym> sym_;
    double sr_ = 44100, buzz_ = 0.5;
    int chunk_ = kChunk;
    bool noiseless_ = false;
    std::vector<std::vector<double>> outs_;
    std::vector<std::vector<double>> outsR_;   // a stereo drum's R channel (empty for a mono drum); outs_ holds its L
    std::vector<double> mix_, head_, drive_, wire_, bandEnv_;
    bool wireTone_ = false;
    bool buzzWires_ = false;
    std::vector<double> wireR_;   // setBuzzFromWires: a stereo snare's R wires
    std::vector<std::pair<int, double>> airLess_;   // drums with less than a full share in the air: (drum, 1 - share)
    std::vector<double> gainL_, gainR_, targetL_, targetR_;
    // the stereo image's far channel, per drum: the pan, its delay line, the high cut's state
    std::vector<double> panNow_, panTarget_, farLp_, far_;
    std::vector<double> widthNow_, widthTarget_, wideL_, wideR_;   // setDrumWidth: per drum, and the scratch for one drum
    std::vector<std::array<double, 512>> farLine_;
    std::vector<int> farPos_;
    // the shell resonance, per drum: its modes' band-passes b = [b0, 0, -b0], a = [1, a1, a2] with
    // their gains and transposed direct form II states (by mode, for SIMD across modes), the
    // setting's bank gain now and set, the depth they were designed for
    struct Shell
    {
        std::vector<double> b0, a1, a2, g, s1, s2;
        std::vector<double> s1r, s2r;     // a stereo drum's R channel: the same shell, its own states
        double amt = 0, target = 0, depthIn = 0, diamIn = 0;
        int lugs = 0;
        bool live = false;                // the bank may still be ringing
    };
    std::vector<Shell> shell_;
    void designShell(int drum);
    void runShell(int drum, double* o, double* oR, int n, bool drumSilent);   // oR: a stereo drum's R channel, else null
    dhpool::JobPool* pool_ = nullptr;
    std::vector<int> runOrder_, quiet_;   // per chunk: the drums to share, heaviest first; the silent ones
    int jobN_ = 0;                        // the chunk's length, for the jobs
};

} // namespace tympanis
