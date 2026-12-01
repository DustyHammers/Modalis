# Engine

The C++ engine (`plugin/dsp/`, no JUCE) is a port of `prototype/engine.py` (md5 `735fd0ea`), the Python engine every approved render came from.

## Per drum

One complex resonator bank per drum (`Drum`). Re-strikes add into the ringing mode states, so each drum is polyphonic for free. All articulations of a drum (head, rim shot, side stick) play the same bank: the models share their slots.

On each hit (`Drum::strike`):

- **Re-strike damping** (hardwired): the stick or beater loads what is already ringing, per mode by its shape at the contact point and its period against the contact time; the loaded part is removed over the contact time. The previous hits' contact modes and the wire noise are damped too.
- **Hit-to-hit variation** (hardwired): velocity N(0, 0.02), spectral tilt N(0, 0.4) dB/oct above 2x the main mode, strike position N(0, 0.015) on heads (never kicks), lug strike angle N(0, 0.15). The plugin's Hit Variation (Kris, 2026-11-29; `Drum::setHitVariation`, 0 .. 1, default 0.25, exactly these) scales the last two only: from 0 (none) to these at 0.25, then on to N(0, 0.3" / the head's radius) and N(0, 0.6) at 1. The angle Lug Detune's character sets (0.15 + 0.45 u) is the one at 0.25. `lastStrikePos()` and `lastStrikeAngle()` give where the last hit landed, for the editor; with Lug Detune off (the angle not heard) the angle comes from a generator of its own, so the sound's draws are as before.
- **The bass drums' strike** (plugin only; Kris, 2026-11-29): the prototype keeps a kick's beater where it was sampled (strike gain 1). The bake now gives the kicks a strike gain grid too (`tools/bake_kit.py`: `_strike_gain` with the kick flag lifted while the grid is made; 1 at r0), and `Drum::setKickStrike` moves the strike radius: the plugin's Beater Height (`docs/PLUGIN.md`), r0 x `kickStrikeScale` (`plugin/KitMap.h`: the beater 4.6" above a 22" head's centre at 0, lowered by its drop). At the default the kick plays as before: `tympanis_render`, the port check (-127.2 dB) and `kit_busy_stereo.json` (`2b9a8c1c...`) and `kit_busy_mono.json` (`106ddd37...`) unchanged.
- **Contact noise burst (fixed 2026-11-24)**: `NoiseBank::processEnv` reads its levels sample-major, `env[i * stride + j]`, as `renderBurstsPart` writes them (`[sample][band]`). Until then it read `env[j * stride + i]`: each band's envelope came from the wrong sample and band, switching it on and off sample by sample, and the bursts crackled (heard on Octoban 2 and the gong drum at medium to high velocities; every drum had it). The whole-render noise check averages this away; `tools/ref_check.py --burst` compares the noise alone (with noise minus without) in 2-40 ms windows after single hits on every drum, and its kurtosis, with the prototype (CI runs it).
- **Level trims**: `Drum::setArtTrim` scales everything one articulation's strikes make (modes, noise, contact transient); the plugin uses it for four hot tom rim shots (`docs/PLUGIN.md`, Output). Default 1: the port checks are unaffected.
- **Velocity layers**: log-amplitude / linear frequency and decay interpolation between the two nearest layers; phase from the nearer layer. Level span 24 dB (the setting of every approved render).
- **Shell depth** (`Drum::setDepth`, plugin only, not in the prototype; Kris, 2026-11-25): the models hold the recorded depth only, so a deeper or shallower shell comes from the air it encloses, q = recorded depth / depth. The modes below 1.3 x the main mode (the fundamental's group, which moves the air between the heads) get f' = f sqrt((1 + 0.12 q) / 1.12) (the air takes 12 % of their stiffness, the air spring going as 1 / depth) and decay rates x sqrt(q) (shallower: shorter); the slots within 3 % of the recorded shell's first axial air mode (c / 2 x depth) move as 1 / depth. At the recorded depth the output is bit-identical. Toms 1-4 at 4" shallower: their fundamental about 0.5 to 0.7 semitone up.
- **Strike position** gain per slot (heads; not kicks or side sticks), energy kept constant.
- **Uneven lug tension** (`lug_detune`, 0 .. 8): split slots get a twin oscillator a little below; the strike angle shares the hit between the pair. 0 = evenly tuned; 1 = the prototype's 1 (5 % RMS tension error); the plugin's Lug Detune reaches 8 (40 %) with its character (below), past the prototype's range, so the port check covers 0 .. 1.
- **Tension-modulation glide**, two stages, accumulating in rolls (capped).
- **Noise layer**: 19 third-octave bands with exponential decay.
- **Modelled contact transient**: damped modes, Ricker pulses, a noise burst in 21 third-octave bands from 900 Hz up.

## Kit

`Kit` renders the 19 engine drums (`resources/bake/kit.bake.json`; `plugin/KitMap.h` `kEngineDrums`): the plugin's 15 drums, with the Snare and the Popcorn Snare as two models each, wires on and wires off ("Snares on and off" below), and the Snare's PICCOLO size as two more (Snare 3 and its wires-off model, last: "The piccolo" below). It renders them (mono at unity, or stereo with per-drum gains for the plugin's level and pan) and the **snare buzz** (kit parameter, 0..1): the rest of the kit drives each snare's head modes below 1.5 kHz; when the head motion passes the wires' seating level, the snare's own wire noise rattles.

**Parallel drums, serial kit** (Kris, 2026-11-25; a step of "Cymbalis + Tympanis: one physically modelled kit"). `Kit::renderChunk` works in four stages:

1. **Every drum into its own buffer.** With a pool (`Kit::setPool`, borrowed: the caller owns and prepares it, off the audio path), the drums that are sounding go through `dhpool::JobPool::run` (`third_party/dhpool`, a copy of Cymbalis's `shared/dhpool`), heaviest first. The cost is `Drum::ringingSlots()`, its active modal slots; ties keep drum order. The silent drums (`Drum::silent()`) are rendered on the calling thread after the run: they cost little, and so every drum's state moves exactly as before. With fewer than two drums sounding, or no pool, everything is on the calling thread, as it was.
2. **The mix**, summed in drum order on the calling thread.
3. **The snare buzz**, snares in order: each snare is driven by the mix with the earlier snares' sympathetic ring and wires already in it.
4. **The per-drum gain ramps** into L and R, in drum order, after the snare pass has added into the snares' own buffers.

Why 2-4 stay serial: float addition is not associative, so the sum has to be in a fixed order to give the same bits at any thread count; the snare pass is serial by nature (each snare hears the earlier snares' buzz); the gain stage needs the snares' buffers after that pass. They are cheap next to stage 1.

**The same bits at any thread count** (2026-11-25), and as before that change: `tympanis_hosttest checks` compares 2 and 3 threads with 1 over a busy sequence (buzz up, uneven lug tension, levels and pans moving); CI renders `tools/seq/kit_busy_mono.json` at 1, 2 and 3 threads and requires one md5. On 2026-11-25 (Linux, GCC 13.3, Release) `tools/seq/kit_busy_mono.json` gave md5 `b5dcf03d5c187d6c4f682501665c6be0` (`tympanis_render --raw`) and `tools/seq/kit_busy_stereo.json` `0f4cc91ba982eac9a6a6c9bc044933b9` (`tympanis_hosttest render --raw`) on `main` before the change and at 1, 2, 3 (and 4) threads after it. ThreadSanitizer (GCC 13, Linux) on the busy render at 2, 3 and 4 threads and on the pool's self-test: no data race (CI runs it at 4, with full tests). The busy sequences were remade on 2026-11-26 for the Snare and Popcorn Snare switches (the mono one strikes all 17 engine drums; the stereo one flips both switches): `kit_busy_mono.json` md5 `276a98639bb4291dea3e2cac2ae61da7`, `kit_busy_stereo.json` `3d7b644e87b648d5750a2f9348ad4438`, the same at 1, 2 and 3 threads.

**Shared state.** Nothing is shared between drums while they render: no static or global state in the engine (`ringBlock` is a pure function); each drum has its own variation generator (seeded from its model's name), noise banks, transient, pulse and burst pools and glide state; the baked kit data is read-only; each snare's wire noise belongs to the serial snare pass. The pool hands each job the caller's floating-point control (flush to zero). The analysis is in Cymbalis's `docs/PORT_MAP.md`, "Multi-cymbal rendering (step 2)", "Driving Tympanis's `Kit` with dhpool"; this change follows it.

**Runs.** The processor renders each stretch between note-ons separately (and `renderStereo` splits a stretch into pieces of at most 1024 samples): each piece with two or more drums sounding is one pool run, so a block with hits inside it costs more than one. The bench reports runs per block. A size below which the caller renders alone is a later step.

**The plugin renders on one thread.** `TympanisProcessor` owns a pool but uses it only when `setRenderThreadsForTesting` (`tympanis_hosttest` only; not a parameter, not saved, not in the editor) asks for more than one thread. Turning threads on is a later step, with Cymbalis's, after tests in hosts: the pool's wake-up made 2 threads slower than 1 at 96 kHz / 64 samples in Cymbalis's measurements.

## Bake

`tools/bake_kit.py` turns the locked models into `resources/bake/*.bake.json`. It copies the model data and adds what the C++ engine cannot compute itself (no Bessel functions, no numpy random generator):

- strike-position gain per slot on a radius grid (0 .. 0.95, step 0.01), per articulation (head and rim; each uses its own amplitudes, as the prototype)
- squared mode shape per slot on the same grid (re-strike damping)
- the lug tables (twin slots, split size, eigen-angles, strike angle)
- per-band level corrections: the prototype measures each band filter's noise gain on a fixed random sequence; the ratio to the exact gain is kept so the levels match at any sample rate
- the snare-head bank for the snare buzz

The JSON bake stays the source. The plugin embeds it packed (docs/BUILDS.md, "The packed kit"): every number keeps its exact bits, so the plugin loads the same values as the JSON gives and sounds the same. `python3 tools/bake_kit.py --check` fails if the committed bake differs from what the tool makes. Its `KIT` list is the engine's drum order (and the snare-buzz order); `RESERVED` drums are baked and checked but not in the kit or the plugin (Snare 3, since 2026-11-26); `NO_SYM` snares get no sympathetic bank (the Popcorn Snare's wires-off model). `python3 tools/snares_off.py --check` fails if the derived wires-off model differs from what that tool makes.

## Port notes (deliberate differences from the prototype)

- Noise uses different random sequences (same spectra and levels).
- Hit-to-hit variation uses its own generator, seeded per drum.
- Strike-position gain and mode shapes come from the baked grids, interpolated between grid points (exact at them; the native radius 0.35 and the contact radii are grid points).
- Snare 4's (the Popcorn Snare's, and its wires-off model's) reference size is 10" (the bake's `native_in`, `CATALOG_IN` in `tools/bake_kit.py`; Kris, 2026-11-24), where the prototype's NATIVE_IN has 14" for every snare. The model is unchanged: at its catalog size it sounds as before; a Size of S" in the plugin is the prototype's size_in = 1.4 x S.
- A size change keeps the noise bands' baked level corrections (the prototype re-measures the moved bands on its random sequence). The band filters are re-designed live, with the exact noise gain from the filters' state-space Gramian (cheap, allocation-free).
- A slot that has decayed 140 dB below a full hit is cleared and skipped; glide below 1e-12 counts as ended and the poles stop being recomputed (CPU).
- With `lug_detune` turned to 0 while twins still ring, the twins ring on at even tension (the prototype froze them and resumed them later).
- Transients, pulses and bursts live in fixed pools (24 / 256 / 8 per drum); when full, the oldest is replaced.
- Real time: the plugin renders in pieces of at most 1024 samples, so a transient ends 0.25 s after its hit (the prototype ended it at the first event after 0.25 s).

## Checks

- `python3 tools/ref_check.py --render build/tools/tympanis_render/tympanis_render`: 264 hits over every drum and articulation, rolls, an overlapping groove; lug detune, tune, decay, strike position (head and rim) and size set on several drums; snare buzz on; variation off and noise silenced on both sides. Max |C++ - Python| = 4e-7 of the peak (-128 dB; the silence gate above; -203 dB without it).
- `--noise`: noise on, third-octave band energies over the whole sequence: within 0.4 dB.
- `tympanis_hosttest checks`: the processor (see `docs/PLUGIN.md`), and the drums through a pool bit-identical to one thread ("Kit").
- `python3 tools/shell_coupling.py --check`: the toms' and snares' shell couplings within 1 dB of their rule ("Shell resonance").
- `dhpool_selftest`: the pool's own self-test (Mac and Linux CI).

## Snares on and off

(Kris, 2026-11-26.) The Snare and the Popcorn Snare each have two models, wires on and wires off, behind their Snares On/Off switch (`docs/PLUGIN.md`). The switch picks the engine drum a new hit goes to; the ringing one rings on. The processor sends every other setting to both models, at the same moment, except Snare Wire Tension (below), which only the wires-on model has.

**The Snare** is Snare 1's model (wires on) and Snare 2's (wires off), unchanged. The two are the same body: the same mode clusters (about 200-225 Hz and near 505 Hz), the wires-off modes ringing 3-8x longer, the 2-16 kHz wire noise 10-30 dB lower and short; Snare 2 sits about 2/3 semitone lower (two tunings, kept: Kris wants Snare 2 exactly as it was).

**Snare 2 plays the same bits as before** (proved 2026-11-26, raw floats through `processBlock`, `main` a8a8496 against this change, at 64- and 256-sample blocks, all eight equal): Snare 2 alone with the buzz off; alone with the buzz on (Snare 1 rings along); a busy kit sequence with its hits and the buzz on; the same with Snare 1's hits. On `main` Snare 3 and Snare 4 were muted in the buzz cases (Snare 3 is gone, and the Popcorn Snare's ring along changed: below). The Popcorn Snare's wires-on model alone also plays Snare 4's bits. It holds because Snare 1 and 2 keep their engine places (2 and 3) and every setting reaches them as before.

**The Popcorn Snare's wires-off model** is derived (`tools/snares_off.py`, written to `resources/models/SNRE_725_SPsnare4_off_derived.json`, `--check` in a pull request that changes it): the Snare's on/off change, measured per articulation and velocity layer (the ratio of the energy-weighted mean decay rate in bins of f / f_main; the noise bands' level and decay ratios, below 1 kHz at the same place relative to the main mode, above by absolute band), applied to Snare 4's model; amplitudes, phases, glide and transients unchanged. As a check, the same transform takes Snare 1 to within about 5 dB of the real Snare 2 (rms over octave bands and time windows; 23 dB before), the wire bands within 2-3 dB; what is left is the two takes' tuning and low-end balance. Kris approved the Popcorn's sound by ear (render 46b) and locked the model (2026-11-26, `docs/locked.md5`; its `locked` field says so).

**The piccolo** (Kris, 2026-11-28): the Snare's PICCOLO size (`docs/PLUGIN.md`), 14 x 3", is Snare 3's model (wires on, `SNRE_724`, f_main 246 Hz, back from `RESERVED`) and a wires-off model derived from it by `tools/snares_off.py` (`resources/models/SNRE_724_SPsnare3_off_derived.json`, locked: `docs/locked.md5`), the same transform as the Popcorn's plus two changes Kris chose by ear (render 89, version C), because with the wires off its loudest hit bent in pitch (246 -> 225 Hz): no glide (`glide_g` 0 in every layer; its 11 % tension glide was hidden under the wires), and the fundamental's cluster (0.82 .. 1.05 x f_main, 202 .. 258 Hz) evened: each of its modes decays at least as fast as the cluster's strongest one, so the lower modes no longer outlast it. Its pitch stays at about 245 Hz; the ring to -40 dB is 0.45 s. The Popcorn's model is unchanged (`--check`). The two come last in the bake (engine drums 17 and 18), so every other drum keeps its place and its bits. Both have sympathetic banks, like Snare 1 and 2. Shell resonance: a 14 x 3" shell with 8 lugs, couplings by the rule (`plugin/dsp/Shell.h`).

The Size switch picks the pair a new hit plays (`plugin/PluginProcessor.cpp`); what rings keeps ringing. Every setting reaches all four models (Wire Tension both wires-on models; Wood Hoops only the Standard's: the piccolo has die-cast hoops). **One main snare rings along at a time**: `Kit::setSymActive` (plugin only; on by default, so `tympanis_render`, the prototype and the port check have every snare's bank ringing) turns the other size's two banks off. Off, a bank is no longer driven and what rings dies away (no click); a bank that is silent costs nothing. At STANDARD (the default) the plugin plays the same bits as before: `tools/seq/kit_busy_stereo.json` through `processBlock` gives md5 `f81f1863c478418f1ea94cb327a64849` on `main` b8877c9 and with this change (Linux, GCC, Release). `tympanis_render` rings every snare along, so `kit_busy_mono.json` changes (the piccolo's banks ring with the kit): `106ddd37d1adedc8ad037e43c5db691c` (was `276a98639bb4291dea3e2cac2ae61da7`), the same at 1, 2 and 3 threads. Port check with the piccolo's two models in the kit: -127.2 dB.

**The buzz.** Snare Buzz works as before. Both Snare models ring along when other drums play (as Snare 1 and 2 did). The Popcorn Snare's wires-off model has no sympathetic bank (`tools/bake_kit.py` NO_SYM): it plays only when hit, so nothing new joins the kit's ring along. What changed: Snare 3's ring along is gone (Kris, 2026-11-26), and the Popcorn Snare's sympathetic wire noise draws a different random sequence (it is seeded by the engine drum's place, which moved from 5 to 4; the same sound, another draw).

## The wires' tone (plugin)

(Kris, 2026-11-28, renders 93-99; he chose E, render 99.) In the prototype the snare buzz is band-limited noise gated by a smooth envelope of the snare head's sympathetic motion: the same hiss whatever drives it, and the drums below the head's lowest mode (about 160 Hz: the kicks, Tom 4, the floor toms, the gong drum) barely moved the head, so they hardly rattled the wires (their wire band 9-16 dB under Tom 1's). `Kit::setWireTone(true)` (the plugin; off by default, so `tympanis_render`, the port check and `kit_busy_mono.json` are untouched) keeps that envelope and adds:

- **The driver's colour.** The head's frequency (zero crossings, 12 ms) against the snare's f_main tilts the wire bands above 2 kHz, 3 dB per octave of the ratio (at most 4 either way): darker for a low drum, brighter for a high one; the bands below 2 kHz stay. The bands at the driver's frequency and its 2nd and 3rd harmonics come up to 3 dB (1/3 octave wide; the harmonics at 1/2 and 1/3). Gains update every 32 samples.
- **The air below the head's modes.** Below its modes the head still moves with the pressure (stiffness-controlled), as a kick rattles a real snare: the kit low-passed (four one-poles at 150 Hz) x 0.15 x the buzz joins the motion that seats the wires (the wires only; the head's ring is as before). The bass drums have a fifth of a share in it (`Kit::setWireAir`, `kWireAirKick`; Kris, 2026-11-28: they rattled the wires far too much, halved; 2026-11-29, render 102 D: still over-emphasized, 0.2). The floor toms and the gong drum have 0.9 (`kWireAirLow`; Kris, 2026-11-29: "10-15% less": their wire band 1.2-1.3 dB down). The wire band per hit at the plugin's default (render 103), against Tom 1's: kicks -15 to -20 dB, Floor Tom 1 -9, Floor Tom 2 -5, Tom 4 -15, gong drum -4 (render 99 E, twice the buzz and the kicks at a full share: kicks 0 to -2, Floor Tom 2 -3).
- The wires 1 dB up (the level match of the tone).

Tried and not taken: the strands slapping once per cycle of the head, with random seating and gains (B, C, D, render 93-94: "more like a digital noise than snare rattle"); per-buzz random tilt, level and release with a random flutter (F, renders 95-99). With the tone on, Snare Buzz drives the engine at 1.1 x the knob (`kBuzzScale`, `docs/PLUGIN.md`; Kris, 2026-11-29, render 102 D: "too much at default", from 2 x, render 99 E), so the default rings the snares' heads 0.8 dB more than before the tone. **The piccolo's level** (Kris, 2026-11-29): its sympathetic banks rang along about 4 dB louder than the Standard's (its head higher, about 350 Hz, its wires darker), so the plugin plays them at `kPiccoloSymRing` = 0.65 (`Kit::setSymRing`: the head's ring and the wires' buzz both, the wires seated as before). Over a hit of every drum but the octobans, the Snare alone at the default buzz: the piccolo 0.8 dB from the Standard (render 108). The Standard is unchanged.

**The Snares switch off** (Kris, 2026-11-29: "switching the main snare wires off should bring the overall buzz down automatically to something very low"): the plugin drives that snare's sympathetic banks (both sizes' models) at `kWiresOffSym` = 0.1 (`Kit::setSymDrive`): its head's ring along with the kit 20 dB down and its wires far below (the Snare alone, driven by the kit: 24-28 dB down), what rings dying away as it would. With the Snare's wires off the kit's whole buzz is 12 dB lower (what is left: the Popcorn Snare's, its own switch on). `kit_busy_stereo.json` (through `processBlock`) now gives md5 `2b9a8c1cd0dc665fb58ff11342cadebe` at 1, 2 and 3 threads (Linux, GCC, Release); `kit_busy_mono.json` is unchanged (`106ddd37d1adedc8ad037e43c5db691c`). CPU: the one-thread bench about 5x real time at 44.1/48 kHz (5.3-6 before).

**A snare does not ring along with itself** (Kris, 2026-11-30, render 88): each engine drum's sympathetic bank was driven by the kit less its own sound only, so a snare's other models (wires on / off, Standard / Piccolo) took its hit as "the rest of the kit": the Snare struck alone rang and buzzed along with itself through its wires-off model, about 16 dB under the hit, as much as a Tom 1 hit sets off. `Kit::setSymTwins(drum, others)` (the plugin gives each drum's models the others; none in the prototype, where every snare is a drum of its own) leaves them out of what drives it: the Snare struck alone now gets nothing from Snare Buzz (under -49 dB) but the Popcorn Snare's wires answering it, as on a real kit (and the Snare answers the Popcorn Snare the same way). Every other drum drives the snares as before.

**The wires ring a little longer** (render 89 A): the buzz the self-ringing added had lengthened each snare's own wire tail (150-500 ms about 1.5 dB, later up to 9 dB). `Drum::setWireSustain(kWireSustain)`, 1.15, on the wires-on models of the Snare (both sizes) and the Popcorn Snare divides their wire noise bands' decay rates by it: about the tail they had, now from their own wires.

## Lug Detune's character

(Kris, 2026-11-27, by ear, after research: quantum.pauken.org "Listening between the lugs"; a Univ. Barcelona thesis measuring a 14" snare's (1,1) split 2 % tuned, 4 % at a quarter turn, 6 % at quarter turns each way.) The models carry almost no energy in the modes uneven tension splits (Tom 3 3 %, Floor Tom 1 3 %, the snares-off Snare 5 %; the fundamental's group the rest), so splits alone are inaudible on the toms and snares. Lug Detune (u = the knob x the drum's share: toms and snares 1, octobans and gong drum 0.5, bass drums 0) sets `setLugDetune(8 u)` (the splits, to 40 % RMS: Tom 3's strongest pair about 90 cents apart at full) and `Drum::setLugCharacter(u)` (plugin only, not in the prototype):

- **Louder split overtones**: the lug twins' slots x 10^(6u/20) at each strike (an uneven head is no longer symmetric; a hit puts more into those modes): Tom 3's overtones near 250 Hz from 22 to 17 dB under the fundamental.
- **The fundamental off its overtones**: the fundamental's group (slots within 6 % of the main frequency) x (1 + 1.5 % x u x the drum's own sign and size, 0.5 .. 1, from its key): Tom 3 143.2 -> 141.5 Hz at full, the toms' shifts -45 .. +49 cents.
- **Less glide**: the tension glide x (1 - 0.85 (1 - (1 - u)^2.37)): Tom 3's full-velocity glide 2.0 semitones at 0, 1.2 at 25 %, 0.7 at 50 %, 0.4 from 75 %.
- **More hit-to-hit wander** of the strike angle against the lugs: 0.15 + 0.45 u rad (so both halves of a pair sound, differently each hit). Its own knob (HIT VARIATION) is on the to-do.

At 0 every factor is exactly 1: bit-identical. The busy stereo render (`kit_busy_stereo.json`, Lug Detune on Tom 3 at 0.6 and the Snare at 0.4) is now `14d0f93f4be4f9d5ed7be7604b95d97b`; the mono one (engine, no character) is unchanged.

## Blending between velocity layers

(Kris, 2026-11-27: "sharp clicking noise on octobans ... doesn't seem to have to do with velocity and it doesn't always happen".) A hit between two velocity layers took, as the prototype does, each mode's amplitude blended in log between the layers (with a 1e-9 floor) and its phase from the nearer layer, while the modelled contact transient is the straight blend of the two layers' transients. Each layer's transient was fitted against that layer's own modes, partly cancelling their onset, so between layers the two no longer matched: the attack's high end (6 kHz up, first 10 ms) jumped by up to 15 dB within one MIDI velocity step at the layers' midpoints (phases switching) and just past their edges (a slot on in one layer and off in the next is halved 3 % past it by the log blend), and the level by up to 7 dB (velocity sweeps in 0.005 steps, variation off: Octoban 4 15 dB, Octobans 1-3 9-12, Tom 3 and Snare 1 11, Kick 1 10). Hit-to-hit variation moves each hit's velocity by about +-0.02, so a note near one of those points clicked at random.

With `Drum::setLayerBlend(true)` (plugin only; the plugin sets it on every drum, `tympanis_render` with `"layer_blend": true`) each mode's start state is the straight blend of the two layers' (amplitude and phase together, as the transient), so every layer's modes and transient stay matched at any velocity. The worst step of the attack's high end is then 0.4-2 dB on every drum (the gong drum keeps a gentle 5 dB step of its own, the same either way), and level and ring follow velocity without bumps (Octoban 2's ring 0.1-0.4 s: steps of up to 6.5 dB, now 0.3). On a layer it is exactly that layer; between layers some hits come out a few dB quieter than before, where the old way had its bumps. Off, the default, is bit-identical to before (the port check runs that way). `tympanis_hosttest checks` sweeps every drum's head (variation off, noise silenced) and requires each step under 3 dB. The busy stereo render is now `827551661ae64fcaaed680be17816b79`; the mono one (engine, blend off) is unchanged.

## The stereo image (plugin)

(Kris, 2026-11-27: "a player would never hear 1 drum panned hard right or left only in that channel".) `Kit::setDrumImage(drum, gain, pan)` replaces the -3 dB compensated constant-power pan in the plugin: with r = 10^(-4 |pan| / 20), the near channel gets gain * sqrt(2 / (1 + r^2)) and the far one r times that (power kept: 0 dB each in the centre, +1.6 / -2.4 dB at hard pan). The far channel is then delayed by 0.4 ms * |pan| (linear interpolation; ramped over a render call when the pan moves) and high-cut by a one-pole at 20 kHz * (6 kHz / 20 kHz)^|pan|, its pole faded in over the first 0.1 of pan (`kBleedDb`, `kBleedItdMs`, `kBleedShadowHz`). A centred drum takes the plain path, bit-identical to before; |pan| under 0.005 (the knob's C) counts as centred (the Mac build's centred pan arrived as about 1e-7, which took the far path and dulled the far side by a 20 kHz pole: L and R 36 dB apart at worst). The mono render, the prototype and the port check are untouched. Prototyped on `scratch/stereo-bleed` (renders 55-61, with a generic room and reflections off the other drums that are not built); the build renders 59 A bit for bit. The busy stereo render is now `fb43d465a940dc1f7d2085c8e0dcfda7` (the default pans and the image); the mono one is unchanged. CPU: no measurable change.

## Shell resonance (plugin)

(Kris, 2026-11-28: "per drum resonance ... a tuning param, distinct from lug detune"; renders 67-68, mockup 69.) Each drum's maple shell rings in its own bending modes, driven by the drum's sound (`plugin/dsp/Shell.h`, `Kit::setShellResonance`, `Kit::setShellDepth`). The shell is a bank of unit-gain band-passes, b = [(1 - r^2)/2, 0, -(1 - r^2)/2], a = [1, -2 r cos w, r^2], fed by the drum's own output (after the drum, in its own pool job, before the mix: the snare buzz hears it) and added back to it:

- **Modes** (a thin ring's, Soedel): f_n = c_b h / (2 pi R^2) n (n^2 - 1) / sqrt(n^2 + 1) / sqrt(1 + 0.012 lugs) for n = 2 .. 10, each with its axial variant x sqrt(1 + 24 (1 - nu) R^2 / (n^2 L^2)) at half the gain; c_b = sqrt(E / (12 rho (1 - nu^2))), cross-laminated maple E 6.5 GPa, rho 650 kg/m^3, nu 0.3; R the shell's radius, L its depth (Size, on the drums where it plays), h its wall (5 mm; the bass drums 7). The lugs and hardware load the shell (6-10 % lower). Modes 120 Hz .. 6 kHz, Q = 1 / (0.018 + 4e-6 f), gain 1 / sqrt(n - 1). Tom 3's start at 121, 205, 274, 393 Hz; the octobans' at 344 Hz.
- **Coupling** per engine drum (`Shell.h`): the toms and snares (each snare's wires-off model its own) so that 0.5 puts the shell 9 dB under the drum's full-velocity hit (`tools/shell_coupling.py --check`: the values heard in render 68, within 1 dB of that rule); the bass drums 3.0 and the single-headed gong drum and octobans 2.4 by ear (half and four tenths of a typical tom's 6). The bank's gain is 2 x setting x coupling, ramped over a render call.
- **Level**: the shell adds level (Kris: let it get louder). At 0.5, rms over a full-velocity hit: the toms and snares +0.6 to +1.6 dB on the head (+1.2 to +2.9 on the rims), peaks up to +3.5 dB; the octobans +0.2, the bass drums and the gong drum +0.1. At 1 about twice that in dB. Eight hot tom rows' trims follow the setting (`kShellTrims`, `docs/PLUGIN.md`).
- **Floor Tom 2's tail** rings longer: one of its long head modes sits on a shell mode, which keeps it going (+8 dB from about 10 s at 0.5). A real shell would take that energy from the head rather than add it; the bank has no back-reaction. Kept as heard (Kris, 2026-11-28).
- **0 is bit-identical** to no shell (nothing is touched), and the default in the plugin (Kris, 2026-11-28: off means exactly as before), the engine and `tympanis_render` (its sequences' `"shell"` per drum sets it): the prototype, the port check and both busy renders are untouched (the stereo one through the plugin `f81f1863c478418f1ea94cb327a64849`, as on `main` at cae6cde, at 1, 2 and 3 threads). A silent drum's shell runs until its states fall under 1e-10 (-200 dB), then stops.
- Prototyped on `scratch/shell-resonance` (with an environment variable); the build renders render 68's settings within -70 dB. CPU: off costs nothing. On, 10-18 band-passes per drum (SIMD across modes) while the drum or its shell sounds: the busy mono kit with all 17 engine drums' shells on (best of 9, Linux) takes 7 % longer at 44.1 kHz and 9 % at 48 kHz (15.6x -> 14.6x, 12.0x -> 11.0x real time); the Mac bench with every shell at 0.5 6.0-7.0x real time at 44.1/48 kHz, against 6.8-7.2x off (`tympanis_hosttest bench --shell X`).

## The Snare's wood hoops (plugin)

(Kris, 2026-11-28: "the cross stick articulation will need a more woody low tone attack, maybe a bit longer in the click"; renders 77 and 79, D chosen.) `Drum::setWoodHoops(true)` (the plugin's Snare Wood Hoops, both Snare models; `tympanis_render`: `"wood_hoops": 1`) changes the cross stick (Art::Side) only, from the next hit:

- **The click**: its contact modes 0.6x the frequency and dying 0.5x as fast (`kWoodClickF`, `kWoodClickDecay`), those over 2.5 kHz x 0.6 (`kWoodBright`: the metal's ring off), the contact pulses 1.8x later and longer (`kWoodContact`), the noise burst's decay x 0.5.
- **The knock**: the hoop's own modes, 240, 395, 610, 880 and 1270 Hz dying in about 40-110 ms (`kWoodKnockF`, `kWoodKnockD`, gains 0.30 .. 0.10), at 3x (`kWoodKnock`) the full-velocity click's mode amplitudes times the hit's gain, so it follows velocity as the head does.
- **Level**: Kris chose D loudness-matched, so the whole wood cross stick is `woodHoopsTrimDb()` down: the wires-on model -3.0 dB, the wires-off -3.4. Over velocities 0.3 .. 1 it is then within 0.4 dB (rms) of the die-cast one.
- Head and rim strikes are untouched; off is bit-identical to before. The build renders render 79 D (with the trim) within 5e-7.

## Stray rings (plugin)

(Kris, 2026-11-30.) A few long rings recorded in the models came forward once looser wires let the drums ring, so the plugin shortens or evens them in the engine; the locked models are as recorded, and `tympanis_render` and the port check are untouched (none of it is set there).

- **`Drum::addRingCap(art, lo, hi, t60)`**: from the next strike of that articulation, its partials from lo to hi Hz ring for at most t60 s. The cap holds at any Wire Tension: it is applied to the decay rate as rung, the wires' factor included.
- **`Drum::setEvenFundamental(on, hi)`**: as `tools/snares_off.py` evens the piccolo's wires-off model, no partial from 0.82 to hi x f_main rings longer than the cluster's strongest (each struck articulation, at any Wire Tension).
- **`Drum::addLayerGain(art, layer, lo, hi, db)`**: one recorded velocity layer's partials in a band db louder before the layers are blended.

Set by the plugin (`PluginProcessor.cpp`):

- **The Popcorn Snare** keeps its partials near 1046 Hz (990-1100 Hz) as recorded, ringing 1-2.3 s. A cap at 0.35 s (render 99 B) took something Kris missed in the plugin, so it is back to no cap (Kris, 2026-11-30).
- **The piccolo** (wires on; renders 100 A, 101 A1, 102):
  - no tension glide (11 %, 0.21 s on the hardest head layer) and its fundamental's cluster evened to 1.10 x f_main: with loose wires the hardest hit bent down, then the modes just above the cluster rose it 1.7 semitones; now it holds within about 0.2 semitone;
  - every hit rings out on its 706-725 Hz mode: the hard head layers' 874 and 955 Hz and the rim shot's 900-1200 Hz at most 0.35 s (head and rim 840-1000 Hz, rim 900-1200 Hz), the rim shot's fundamental (200-290 Hz, which the wires damp on a head hit, but rang 2-5 s on the rim shot) at most 0.4 s;
  - its second rim shot layer, recorded an octave's tilt brighter than the others (400-800 Hz -11 dB, 800-1300 Hz -3 dB of its total, against about -3.7 and -8.2 for its neighbours), evened: 400-800 Hz +7.5 dB, 800-1300 Hz -5 dB, the same level (the attack's centroid over velocities 60 .. 127 now within about 70 Hz, was about 120).
- The wires-off models (the piccolo's derived one is already evened) and every other drum are as before.

## Snare wire tension

(Kris, 2026-11-26, by ear over five rounds.) Each snare's wires-on model was fitted at one strainer setting, and the wires damp its modes, most of all the low ones where the bottom head moves most: with the snares on the Snare's low head modes die about three times faster (median T60 near 214 Hz 0.30 s, against 0.87 s with them off). **Snare Wire Tension** (`Drum::setWireTension`, 0 tight .. 1 loose, plugin only) backs the strainer off from that setting, which is its tightest point:

- **The wires' share of each mode's damping** (`wireShares()` in `KitData`, worked out when the plugin loads, from the drum's wires-on and wires-off models): for each slot under 1.5 kHz in the wires-on model's last head layer, share = clamp(1 - median decay rate of the wires-off model's head slots within a sixth of an octave / its decay rate, 0, 0.85). On the Snare the median share is about 0.74 under 180 Hz, 0.59 at 180-260 Hz, 0.41 at 260-450, 0.37 at 450-800 and 0.18 at 800-1500 Hz.
- **Damping kept**: each slot's decay rate is x (1 - share x (1 - kept(t))), kept = 1, 0.605, 0.366, 0.196, 0.075 at t = 0, 0.25, 0.5, 0.75, 1 (linear between): the Snare 1.0, 2.1, 3.2 and 4.2 dB louder than tight at those points through the plugin (Kris asked for +1, +2, +3, +4), its fundamental's ring from 0.30 s to about 0.86 s; the Popcorn Snare 0.9 to 3.5 dB. Live, as the decay is.
- **Wire noise** (Kris, 2026-11-30, render 93 b): loosening backs the wires off the head, so the drum moves toward its wires-off sound as it opens up: the noise `kWireLooseDb` x t^1.5 dB down and its decay rates x (1 - 0.4 t), from the next hit. `kWireLooseDb` is 5.5 on the Snare, 16.5 on the piccolo and 18 on the Popcorn Snare (`setWireLooseDb`): each goes the same share of the way toward its own wires-off sound (fully loose, wire noise against tone at 3-12 / 150-500 Hz: the Snare -5 dB tight to -21, wires off -31; the piccolo -3 to -26, off -39; the Popcorn Snare -15 to -31, off -41, from render 93 b's sequence). Before: x (1 - 0.25 t) and x (1 - 0.6 t), the wires barely softer and 2.5 times as long when loose, a steady sizzle where Kris expected the drum to approach its snares-off sound (and the Popcorn Snare's wires got no softer at all).
- **At 0 (the default) the output is bit-identical**: every factor is exactly 1.

## CPU

`tympanis_hosttest bench [--seconds S] [--one-thread] [--shell X]` (`--shell`: every drum's Shell Resonance at X; off by default). The hits: every 250 ms, alternate halves of the 25 rows are struck (row r when r + k is even, k the step; velocities 64-127), so all 15 drums keep ringing (the snares' wires-on models: the switches at their default; a snare switched while it rings has both models sounding for a while, one drum more); snare buzz on. Two tables (`--one-thread`: the first only, as CI runs it unless full tests are asked for):

1. **One thread, back to back** (unchanged, the plugin's real-time figure): 20 s at 44.1, 48 and 96 kHz, 64- and 256-sample blocks. On a 2.1 GHz Xeon (Linux, one core): about 6x real time at 44.1 kHz, 5.5x at 48 kHz and 2.7x at 96 kHz (2026-11-26, 15 drums; about 4.7x, 4.2x and 2.2x with the 17 before).
2. **Per block, paced** (2026-11-25): after a 1 s lead, each block starts at its deadline on a real-time thread, as in a host, and is timed (S s per case, 4 in CI), at 1, 2 and 3 threads (the drums through the pool). Per case: the block time as a % of the block (mean, p99, worst, blocks over 100 %); pool runs per block; the caller's wait in shared runs (median / p99 / max); the workers' wake-up delay (median / p99, the share that found them asleep); the workers' CPU (% of one core, spinning included). Then the bench's own time.

The CI job prints both for the macOS runner (Apple M1, virtual) in its summary. First CI figures (run 45681418531, 2026-11-25, 4 s per paced case; the bench step took 115 s, the pool's self-test 15 s):

- One thread, back to back: 5.4-5.5x real time at 44.1 kHz, 4.0-4.1x at 48 kHz, 2.1-2.7x at 96 kHz.
- Paced, block time as % of the block, mean / worst / blocks over 100 %:

| Rate / block | 1 thread | 2 threads | 3 threads |
|---|---|---|---|
| 44.1 kHz / 64 | 24 / 236 / 20 | 14 / 126 / 2 | 11 / 190 / 4 |
| 44.1 kHz / 256 | 20 / 126 / 1 | 10 / 45 / 0 | 7.0 / 54 / 0 |
| 48 kHz / 64 | 28 / 334 / 20 | 23 / 1307 / 60 | 16 / 433 / 30 |
| 48 kHz / 256 | 26 / 97 / 0 | 15 / 104 / 1 | 11 / 138 / 1 |
| 96 kHz / 64 | 55 / 521 / 853 | 28 / 619 / 46 | 23 / 559 / 20 |
| 96 kHz / 256 | 48 / 229 / 184 | 26 / 357 / 10 | 20 / 169 / 3 |

- Runs per block 1.00-1.02. Wake-up median 13-24 us (p99 47-645 us), nearly always from sleep. Caller wait median 0.1-8 us, p99 24-561 us, max 0.8-3.9 ms (a worker stopped mid-job on this virtual machine, as in Cymbalis's runs). Workers 8.5-41 % of a core.
- Reading it as Cymbalis's runs are read: one 4 s run per case on a virtual machine, so differences under about 1.5x are noise (48 kHz / 64 at 2 threads, worse than 1, is such a run). The large ones hold: the mean block time halves at 2-3 threads, and at 96 kHz the blocks over the deadline go from hundreds to tens or a few.

Locally (Linux VM, 2.1 GHz Xeon, 4 cores, 2 s per case), 3 threads against 1: mean block time 26 -> 21 % at 44.1 kHz / 64, 28 -> 14 % at 44.1 kHz / 256, 56 -> 37 % at 96 kHz / 64 (blocks over 100 %: 46 -> 16); runs per block 1.00-1.02; wake-ups 37-90 us median at 2 threads (150-300 us at 3, this VM); the workers 10-37 % of a core. A wake-up is a large part of a 64-sample block, which is why turning threads on waits for tests in hosts.

The bank, noise bands, bursts and transients run SIMD across modes/bands (`#pragma omp simd`, SSE4.1 on x86_64).

## Model note

Floor Tom 2 has one slot at 134.8 Hz with almost no decay (0.028 /s, T60 about 4 minutes) at a low level: the drum is still at -79 dB of its peak 29 s after a hit. Inaudible, but it keeps that slot running; the model is locked, so it is left as is.
