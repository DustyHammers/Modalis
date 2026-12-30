# How the models were fitted

The scripts that made every model in `resources/models/` are in `tools/fit/`. They are kept as they were run, and none was changed for the repo. They are a record and a starting point for refits, not a build step: CI runs none of them.

No audio is in the repo.
- The ddrum source files decode again with `tools/fit/sp/cdd4.py`.
- Kris's own recordings (the copper snare, the shelved Main Snare refit) are kept outside the repo.

The method for each drum, its rounds and Kris's choices are in the project docs:
- `ddrum4-SP-modal-drums-findings.md`
- `ddrum4-SP-no-recorded-audio.md`
- `tympanis-side-sticks-and-tom-rim-shots.md`
- `modalis-roto-toms-prototype.md`
- `modalis-copper-snare.md`
- `modalis-main-snare-refit.md`
- `modalis-tom-redo.md`

This file maps each locked model to the commands that made it.

## Layout

| Folder | What |
|---|---|
| `tools/fit/sp/` | The SP kit (kicks, toms, gong drum, octobans, Snares 1-4), November 2026. Also: the decoder (`cdd4.py`, `extract.py`); the analysis library (`modal.py`, md5 a998932f); the prototype engine as it was at each step (`engine_v*.py`, md5 in the name); evaluation and render scripts. `ddscan/` lists the soundbank's files and layers. `bank.cpp` is the first C++ resonator-bank benchmark. |
| `tools/fit/roto/` | The roto-toms (2026-12-11): their decoder (`cdd4.py`, with the layer-table fix; `cdd4_before_layerfix.py` the one before), fit, build, band refine, renders. |
| `tools/fit/copper/` | The copper snare (2026-12-11 .. 13), one folder per round (below). |
| `tools/fit/toms_stereo/` | The redone toms (2026-12-20): Kris's stereo ladder recordings of the 10", 12", 13", 14", 15", 16" and 18" toms. `fit/` the SP chain as used (`engine_735fd0ea.py` is `prototype/engine.py` as it was; import it as `engine`), `tools/` every round's scripts (below). |
| `tools/fit/main_snare_refit/` | The Main Snare refit from Kris's recordings (2026-12-13), **shelved** (Kris: cancelled for now). Nothing of it is in the plugin. |

**Running them.** They were run from a working folder with three subfolders:
- `wav/`: one file per velocity layer, `<NAME>_v<n>.wav`, 44.1 kHz, v1 the hardest;
- `ana/`: per-layer analyses;
- `models/`: model JSON.

Most scripts add `/home/claude/work` (the folder that held `tools/fit/sp/` and `engine.py`) or `/home/claude/work/kit79/prototype` to `sys.path`. To run them again, put `tools/fit/sp/` and a copy of `prototype/engine.py` at such a place, or change that line. Python 3 with numpy, scipy and soundfile.

**Velocity layers.** In the ddrum files, v1 is the hardest layer. Every layer is peak-normalised as stored, so the plugin's Velocity Range sets the levels.

`band_refit.py` is the 2026-11-24 version. It differs from the 2026-11-23 one only in giving the rim shot and side stick models (`RIM*`) the snares' 1 s noise cap, so the snare heads come out the same either way.

## The SP kit (ddrum4 soundbank, DRY files)

**Every drum, first:**
1. `cdd4.py` / `extract.py`: decode each CDD4 file to its velocity layers (`wav/`).
2. `pipeline.py wav/<NAME>_v*.wav`: analyse each layer into `ana/`. The analysis uses subband ESPRIT on the time-warped (glide-removed) signal, 16 to 128 modes, the noise bands and the 20 ms click.
3. `build_models.py <NAME>`: build `models/<NAME>.json`. Mode slots are shared across the layers (96), with each layer's own f/d/A/phase per slot, the glide and the noise bands.

**Every drum, last:** `transient_fit.py models/<NAME>.json`. This replaces each layer's recorded 20 ms click with a modelled contact transient (pulses, short modes, a noise burst), so no recorded audio is left in any model. It was the last step on all of them, before the side sticks were merged and the tom rim shots built. Backups were in `models_preclick_removal_backup/`.

| Model | After the first build |
|---|---|
| `KICK_705_SPkick2_DRY7S`, `KICK_707_SPkick2_DRY7S` | v2 `fix_models2.py`, `fix_collinear.py` (glide refit, fundamental cluster decay matched). v3 `rebuild_glidew.py <NAME> <f_inf>` (glide on the fundamental only), then `hf_band_match.py <NAME>`. v4 `kick_refit_t0.py <NAME>` (amplitudes from the first sample, the first 10 ms ×12). Then `transient_fit.py`. v5 faux stereo (Kris, 2026-12-24; Kick 1 and Kick 2 again): `tools/fit/kicks/faux_kicks.py 38.58 7 <KICK_705>` and `faux_kicks.py 40.57 7 <KICK_707>`, in place: each slot one fixed image drawn from the refit kicks' spread, long rings centred, the R noise and attack copies of L's. |
| `TOM_729`..`TOM_734` (Toms 1-4, Floor Toms 1-2) | v2 `fix_models2.py`, `fix_collinear.py`. Then `transient_fit.py`. Then `build_tom_rim.py <NAME>` for the rim shot, which has no source: the head at r 0.9, plus Snare 2's rim-only slots and hoop crack scaled to the tom's diameter. |
| `TOM_735_SPgongtom1_DRY7S` (Gong Drum) | `rebuild_gong2.py` (two-stage glide), then `rebuild_gong4.py` (glide on the fundamental and the 88 Hz partial only). Then `transient_fit.py`. |
| `TOM_736`, `738`, `739` (Octobans 1, 3, 4) | v2 `fix_models2.py`, `fix_collinear.py`. Then `transient_fit.py`. |
| `TOM_737` (Octoban 2) | v2, then `RST=0 W0=1 oct_refit3.py <NAME>` (`oct_refit_lib.py`): strong partials re-fitted per band, the order consistent across layers. Then `transient_fit.py`. |
| `SNRE_722_SPsnare2_shared` (the Snare, wires off) | **Head:** the first build as is (v1, approved). **Rim shot:** `build_rim.py` (RIM_723, 4 layers). Then `build_shared_snare2.py` puts head and rim shot on one bank, `rim_click.py` adds the hoop modes (click gain 0), then `transient_fit.py`. **Side stick:** no recording. It was derived from Snare 1's (modes under 1.5 kHz ×0.963, the head-pitch ratio; the hoop and stick above unchanged), then merged with `merge_art.py`. **The derivation itself was done inline; no script was kept.** |
| `SNRE_720_SPsnare1_shared` (the Snare, wires on), `SNRE_724_SPsnare3_shared`, `SNRE_725_SPsnare4_shared` | **Head:** `RST=0 W0=1 RCAP=1 RCAPW=0.2 band_refit.py <NAME>`, then `noise_match.py <NAME>`. **Rim shot:** `build_rim_gen.py <RIM> <layers> <f_main>`, then `build_shared_gen.py <HEAD> <RIM> <OUT>`, then `rim_click_gen.py <RIM> <OUT>`, then `transient_fit.py`. **Side stick, Snares 1 and 3** (RIM_719, RIM_725): `build_rim_gen.py`, then `band_refit.py` (RCAP=1 RCAPW=0.2), then `noise_match_v9.py`, then `transient_fit.py`, then `merge_art.py <SHARED> <SIDE> side`. **Side stick, Snare 4:** derived from Snare 3's (×1.080 under 1.5 kHz, inline, no script), then `merge_art.py`. |
| `SNRE_724_SPsnare3_off_derived`, `SNRE_725_SPsnare4_off_derived` | `tools/snares_off.py` (in the repo; CI checks it): the wires-off model from the wires-on one, by Snare 1 / Snare 2's on/off change. |
| `SNRE_724_SPsnare3_shared`, `SNRE_725_SPsnare4_shared` and their wires-off models: faux stereo (Kris, 2026-12-23) | `tools/fit/copper/faux_stereo.py 246.1 7 <724 on> <out> <724 off> <out>` and `... 265.7 7 <725 on> ...` (the main notes, seed 7), as the copper's (`## The copper snare`, step 7), on each wires-on model and its wires-off model together (the long rings centred by the longer ring of the two); then `tools/snares_off.py` derives the wires-off models again from the faux-stereo wires-on ones (it keeps their images and makes the R noise a copy of L's): the same numbers as the faux-stereo pair, so `--check` holds. |
| `TOM_736` .. `TOM_739` (Octobans 1-4): faux stereo (Kris, 2026-12-23) | `tools/fit/copper/faux_stereo.py 150.21 7 <736> <out>`, `... 145.14 8 <737> ...`, `... 132.06 9 <738> ...`, `... 111.12 10 <739> ...` (each octoban's main note from its bake; a seed each, as the four have the same 96 slots), as the copper's (`## The copper snare`, step 7); the script reads their one-articulation layout (top-level `layers`) as the head. |

The plugin plays some models differently from the files: the piccolo's glide off and ring caps, the copper's Wire Tension range, ring caps and Calftone split. Those settings are in `plugin/PluginProcessor.cpp` (`configureKit`) and `docs/ENGINE.md`.

## The roto-toms (`TOM_950`, `951`, `952`)

1. `roto/cdd4.py`: decode. Each file is one hit at one velocity.
2. `roto/fit.py`: the head (glide removed, ESPRIT, ridge least squares, 96 modes; residual as noise bands and contact burst).
3. `roto/build.py`: the softer layers derived from the hit (glide ∝ v², −3 dB/octave above 2 f_main × (1 − v), a softer contact), and the rim shot synthesized (the head at r 0.9, plus Tom 1's hoop ring and crack scaled to the size, no shell).
4. `roto/refine.py`: per-1/3-octave band match through the engine over 0–600 ms.
5. **Ring C** (Kris): the head slots' decay rates ÷1.6, every layer, head and rim. This was applied inline, with no script kept. The fitted versions before it were kept as `*_ringA.json`.
6. **Version D** (Kris, 2026-12-19: "a little more glide and a more pure pitch"; renders `RotoTom_*in_A-current_B-glide2x_C-onepitch_D-overtones-6dB`, D chosen): `roto_one_pitch.py`, run once on the three models (every layer, head and rim): the glide x2; the modes within +-6 % of the main note (+-14 % on the 12") at the strongest one's frequency and phase, their levels scaled to keep the cluster's energy (it beat, and the 12"'s tail slid to a lower mode); every mode above 1.3 x the main note -6 dB. The bakes then remade with `tools/bake_kit.py`; through the plugin within -48 to -60 dB of the renders heard.
7. **Faux stereo** (Kris, 2026-12-26), as the octobans': `tools/fit/copper/faux_stereo.py 343.33 11 <950> <out>`, `... 244.25 12 <951> ...`, `... 187.30 13 <952> ...` (each drum's main note from its bake, a seed each).
8. **The rim shots' metal crack** (Kris, 2026-12-26, version G; renders `RotoToms_RimShots_ABC`, `_DEF`, `_FG`): `tools/fit/roto_rim.py resources/models <out>`, run once on the faux stereo models, then the three copied back: the crack and hoop ring from `SNRE_960_Copper14x7_off`'s rim shot, the hoop thinner and softer (s 1.2), -6 dB, the softer layers by the Hertz contact, then the 8"'s crack +5.0 dB and the 10"'s +6.2 (version I, `CRACK_DB`; `docs/ENGINE.md`, "The roto-toms").

## The copper snare (`SNRE_960_Copper14x7`, `_off`), round 7e (v3e)

The folders follow the rounds:
- `first/`: the first prep and measurements, two mics;
- `pipe/`: LOW/HIGH tunings, morph, derived articulations, tighten; PR #89, closed;
- `fix2/`: W2–W4, even pitch;
- `med/`: the medium tuning, **the models in the repo**;
- `wires/`: the wire studies, and the Wire Tension range reference `tension3.py` / `tension3_build.py`;
- `rim/`: the rim shot ring caps;
- `shell/`: the Shell Resonance check.

The models in the repo, in order:
1. `med/prep_med.py SRC wav`: left mic only; 70 Hz high-pass and 100/150 Hz notches; 44.1 kHz; each take starts 0.5 ms before 10 % of its peak; each normalised.
2. `sp/pipeline.py wav/*.wav`, then `med/build_models_n.py <ON> <OFF>`, then `RST=0 W0=1 sp/band_refit.py <ON> <OFF>` (no RCAP). The wires-off glide set to 0.
3. `med/run_rest.sh`: `noise_match_v9.py`, `build_rim_gen.py <RIM> 1 211.0`, `build_shared_gen.py`, `rim_click_gen.py`, `transient_fit.py`, and `med/derive_arts2.py` (rim shot velocities and cross stick from Snare 1's data).
4. `med/side_level.py`: the cross stick 1.2 dB under the head.
5. **Wires off:** `med/hf_cap.py wav/<OFF>_v1.wav <OFF_shared>.json --noise`.
6. **Wires on:** `med/add_wires.py <OFF_capped> <ON_fit> <OUT>`: the wires-off drum plus the wires-on fit's noise bands, with the head damped by the wires.
7. **Faux stereo** (Kris, 2026-12-23): `faux_stereo.py 211 7 <ON> <ON_out> <OFF> <OFF_out>` (in `tools/fit/copper/`), on both models at once.
   - Each slot gets one fixed left/right image (the same for both models, every articulation and layer), drawn once (seed 7) from the spread the stereo drums' modes have (the Snare and the redone toms, by the slot's frequency over the 211 Hz main note).
   - Held within +-6 dB and +-45 degrees; the long rings centred (full spread at T60 1 s and shorter, none at 2 s and longer, the slot's longest ring in either model: Kris heard the 865 / 994 Hz rim rings, with a phase between the ears, stand out once the rest had died).
   - Each slot's amplitude and decay kept, so each ear hears the mono model's balance (within 0.35 dB per octave). The R channel's noise and attack copies of L's.
   - Tried and not kept: a stereo refit from the two mics (the new drums' chain; it sounded thinner: partials near opposite phase in the spaced pair cancelled in the sum and were never found, and the noise took their energy).

## The Main Snare refit (shelved)

`main_snare_refit/run_fit.sh <workspace>` runs the copper's chain on Kris's six recordings: head, rim shot and cross stick, wires on and off, five velocities each. The cross stick is fitted from its recording, and the three articulations share one bank (`build_shared3.py`). `ladders.py` renders the refit against the current Snare.

## Not kept

- The intermediate files: decoded layers, `ana/` analyses, the stand-alone head, rim and side models, and the backups named in the project docs. They exist only in the working folder they were made in.
- The inline steps marked above: Snare 2's and Snare 4's derived side sticks, and the roto-toms' ring C. Each is a one-line scale, described above and in the project docs.

## The redone toms (stereo, 2026-12-20)

`TOM_970_Tom10in` .. `TOM_976_Floor18in` and their `*_monotuned` versions, from `tools/fit/toms_stereo/`. Run from a working folder with `wav/` (the L + R sum per layer), `wavL/`, `wavR/`, `ana/` and the `models*/` folders; `layers_info.json` holds each take's cut and level. Every round and Kris's choices: `claude/modalis-tom-redo.md`.

1. `fit/pipeline.py`, `fit/build_models.py` on the sum, then `fit/fix_models2.py`, `fit/fix_collinear.py` (as the SP toms).
2. `tools/glide2.py`: the glide, robust (a 2-pole cluster for the main pair, a decay sanity check, amplitudes by a ridge solve, 1e-3). `tools/glidew.py`: each slot's glide weight (capped at 1).
3. `tools/refine.py` (band matching, the main cluster and the swept slots left out), `tools/peakdecay.py` (each partial's peak and decay, to 2.8 s), `tools/floorfix.py`.
4. `tools/levels.py`: the layers at the recorded levels (0, -3.7, -6.7, -11, -13.5, -19.5, -22.8 dB). This is `models_pretr`.
5. `tools/mono_tune.py` (the mono-tuned set); `tools/stereo_fit.py` and `tools/stereo_align.py` (L and R, one image per mode); `tools/reclick.py`; `fit/transient_fit.py` per layer (`--norefit` for L and R). This is round 5 (`models_r5`, `models_M_r5`, `models_L2_r5`, `models_R2_r5`).
6. `tools/make_stereo.py`: L and R merged into one stereo model (the shared amplitude s and the weights uL, uR per mode: the rank-1 split of each mode's L and R amplitudes over the layers), the files in `resources/models/`.
7. `tools/build_rim_stereo.py` (2026-12-20): the rim shot articulation, on the stereo and the mono-tuned models alike, from Snare 2 (`SNRE_722_SPsnare2_shared`): `python3 -I tools/build_rim_stereo.py prototype SNRE_722_SPsnare2_shared.json IN.json OUT.json`, IN being the model as step 6 left it (the size from its name, `NATIVE_IN`). No glide above 1 kHz in the rim shot (Kris's choice B).

`stereo_align.py` takes a conjugate the wrong way round: its result is one image per mode, as wanted, but not the closest such fit. Kept as Kris approved it; a corrected one can be compared by ear.

### The refit (2026-12-21)

Kris heard out-of-tune high modes ringing too long ("boing") at high velocity on every new tom, and a cracky attack (worst on the 10"). Measured against the recordings layer by layer: round 5 fitted every partial on the recording de-warped by the main note's glide, but the partials above 1 kHz don't glide, so they came out as clusters of fixed tones; on the 10", 12" and 13" each layer's glide fit was off too, so their tones below 1 kHz didn't match (the 10"'s layers 4 and 5: the main pair 8-11 dB low, tones at 90-124 Hz the recording hasn't got); the stick attack was louder than recorded. All seven were refitted and approved by Kris by ear from exact-layer renders (the 16" first, then all). Scripts in `tools/fit/toms_stereo/tools/`; the method, the checks and the commands in `claude/modalis-tom-redo.md` and the zip sent to Kris (`tom_refit_2026-12-21.zip`).

1. Tones: `full_refit.py` (10", 12", 13", 14": every head tone per layer; each layer's glide fitted around its measured settled pitch, capped at 1.3x the hardest layer's as the engine plays it; below 1 kHz on the de-warped recording, glide weight 1; above as `hf_refit.py`) or `hf_refit.py` (15", 16", 18": only the slots above 1 kHz, from the raw recording, no glide). Poles by ESPRIT, matched across layers into the head slots, amplitudes per channel by least squares, one image per slot, the recorded levels.
2. Every tone checked against the recording, from 40 Hz: `hf_prune2.py` (the 16": `hf_prune.py`): a tone ringing louder or longer than the recording at its pitch is cut and shortened; low tones may ring up to twice as long where the recording does.
3. `attack_match.py`: each layer's stick attack (L and R) turned down to the recording's onset energy above 1 kHz (the 16": the same levels set by hand before step 2).
4. `noise_refit.py`: the noise layer (L and R) refitted to the residual of the tones and attack, no ring cap.
5. `finish_models.py` (head-only stereo, and the mono-tuned model: the stereo model summed, the main pair's beating set as `mono_tune.py`), then `build_rim_stereo.py` on all fourteen, as before.
6. In the repo: every slot's ring at most 13.8 s (decay rate at least 0.5/s, as the earlier fits; a few tones had fitted to 20-150 s, so the drum never went silent), and the 14"'s layer 6 attack +6 dB so the attack moves smoothly with velocity (Kris: A).
7. Strike position (Kris, 2026-12-21, by ear on exact-position ladders: "S 3.5", the 10" stronger, the low modes 50 % longer than the first try): `strike_edge.py` (`build`: the edge tones and their calibrated levels per tom; `EvenEdgeShortDrum` the prototype heard) and `strike_edge_models.py` (into the models: S 3.5, the 10" 5.0, alpha 0.2). The data files are in the zip sent to Kris (`strike_position_2026-12-21`).

Tried and not taken (scripts kept): `shortfix.py`, `shortalign.py`, `transient_joint.py` (round 6's attacks: Kris kept round 5), `stereo_short.py`, the glide scans (`glidecmp.py`, `glidescan.py`, `hfglide.py`, `upglide.py`, `wscan.py`).

## The new kicks, gong drum and Snare (stereo, 2026-12-22)

`KICK_980_Kick1`, `KICK_981_Kick2`, `TOM_735_Gong22_stereo` (the gong drum; the `TOM_735` key gives its size and lugs), `SNRE_990_Main_on` and `SNRE_991_Main_off` (the Snare, wires on and off), from `tools/fit/new_drums/`. Each is fitted from scratch to Kris's stereo ladder recording of the drum (48 kHz, 7 hits softest first, about 3 s apart; the Snare: head, rim shot and cross stick, wires on and off), the way the toms were refitted. Every round and Kris's choices: `claude/modalis-new-drums-refit.md` in the project. Run from a working folder with `wav/`, `wavL/`, `wavR/`, `ana/`, `models/` and `layers_info.json` (in the folder: each layer's cut and recorded peak). Kris approved the kicks and the gong drum as first fitted, and the Snare's head and rim shot after steps 3 and 4; the cross sticks are as first fitted.

1. `prep.py`: each file cut into its layers, 2 ms before each onset to the next, resampled to 44.1 kHz (L and R one gain, the louder channel's peak at 0 dBFS).
2. `run_new.sh DRUM F0 NLO FC FP` runs:
   1. `skeleton.py`: an empty stereo model with the 16" floor tom's layout (128 head slots, the noise bands, the levels kept).
   2. `full_refit.py` (as the toms'), searching down to 0.75 x the main note (the kicks' are 36.3 and 32.6 Hz) and the settled pitch within +-6 %; `NOGLIDE=1` for the Snare (it doesn't bend).
   3. `hf_prune2.py`, against the recording at its absolute level; below FP Hz tones only shortened, never turned down (Kick 1 `PMODE=main` FP 60: only the main note kept from cuts; Kick 2 FP 60; the gong drum FP 70).
   4. `attack_fit.py`: the stick or beater attack, L and R, fitted from the click (the recording minus the tones over 20 ms, faded over 15-20 ms) as contact pulses, short modes and a noise burst (`fit/transient_fit.py`), weighted by the click's own spectrum (`WHITE=40`, so a dark click gets a dark attack), each burst band no louder than the click.
   5. `noise_refit.py` (from NLO Hz: 80 for the kicks and the gong drum, 180 for the Snare; the Snare's wires on with `NWEIGHT=amp0`, the decay fitted from the hit weighted by level, so the wires keep their sustain).
3. The Snare's head and rim shot (Kris, 2026-12-22: a high mode lingered in the tail at high velocity, "shortened, not removed"): `decay_match.py`. Every tone from 700 Hz to 4 kHz that decays more slowly than the recording at its pitch (narrowband, its first 30 dB of ring) gets the recording's rate, and so does every noise band from 400 Hz that decays more slowly than the recording's noise in that band (the median over its bins; wires on over the whole tail, wires off, `NOISE30=1`, the first 30 dB). The main one was near 1069 Hz, 10-25 dB over the recording at 1 s.
4. The wires-off rim shot's layer 4 (Kris: its own overtones; "adjust to its neighbors for smooth transition"): `blend_layer.py`, its tones and noise as the engine's blend of layers 3 and 5 at the middle; its attack kept. In Kris's file the wires-off rim shot's last hit is its 5th hit 6 dB louder, so layers 1 and 3 are the same.
5. `make_models.py`: the repo models. The Snare's head, rim shot and cross stick, fitted separately, sit in their own blocks of 128 slots (0-127, 128-255, 256-383), each with its own stereo images; an articulation's table gives the other blocks the other articulation's tones at zero level, so a hit never retunes another's ringing tones. Each articulation plays as its own fit did (-134 dB).

6. Strike position (Kris, 2026-12-22, by ear from position ladders; the toms as the guide): `snare_edge.py IN OUT S [REF]`, the toms' edge tones (`toms_stereo/tools/strike_edge.py`) on the Snare. The head's 57 tones above 1 kHz get a copy each in new slots (384 -> 441; the Snare's slots were all in use), with their own stereo image, so the image stays the head's; each rings as the recording at its pitch (the head's noise band decay there), calibrated per 1/6 octave, times S and the edge contact's spectrum; alpha 0.2. Wires off: S 3.5, calibrated against itself, as the toms. Wires on: calibrated against the wires-off model (REF): calibrated against itself, the edge tones took the wires' buzz level (the head's tones are 29 dB under the buzz above 3 kHz), "shrill, grating"; against the wires-off head at S 3.5 they barely changed it; S 7 (version C) gives the toms' change at the rim (1-3 kHz +8.6 dB, 3-10 kHz +3.6 dB at 0.95, velocity 0.8; the 12" tom +8.0 / +4.3). `edge_measure.py` measures it. Still to do (Kris): the rim a little quieter overall and ringing a little longer, not shorter as on the toms.

6b. Strike position on the gong drum (Kris, 2026-12-22, version D from position ladders; the 18" floor tom as the reference): `snare_edge.py TOM_735_Gong22_stereo.json A.json 3.5`, then `gong_edge.py A.json TOM_735_Gong22_stereo.json`. Below 3 kHz the edge tones go up 2.1 dB and above it down 3 dB, so the change toward the rim matches the 18" tom's; then they are halved and given a 5 dB lower hit at the rim (`edge['rim_db']`).
6c. The mode images held within the redone toms' range (Kris, 2026-12-22, after testing in the plugin on headphones: modes jumping hard left and right): `image_clamp.py` on `KICK_980_Kick1`, `KICK_981_Kick2`, `SNRE_990_Main_on` (with `SNRE_992_Main_wire_target`, which shares its images), `SNRE_991_Main_off` and `TOM_735_Gong22_stereo`.
   - Each mode's L/R level difference is held within +-6 dB of the drum's own balance, and the phase between the sides within +-45 degrees, energy and mono phase kept.
   - The fits had put some modes 14-22 dB to one side, with phase differences up to 168 degrees (on Kick 1 a time difference up to 3.7 ms); the toms' strong modes stay within about +-7 dB and 45 degrees.
   - Strong modes moved: Kick 1 23 of 75, Kick 2 7 of 57, the Snare 54 of 191 wires on and 44 of 187 off, the gong drum 14 of 74.
   - The tones' level and band balances change by at most about 1.5 dB.

6d. The Snare's hard rim shots (Kris, 2026-12-22, after testing in the plugin: "a very distinct high pitch tone at very high velocities", "most noticeable in rimshot"; version highvel A): the rim shot's tones at 1063-1073 Hz (slots 199, 200, 203-205) removed in every layer, in `SNRE_990_Main_on` and its Wire Tension target. Rim layer 2 held them strong (amplitudes 0.13-0.28) and ringing (7.9-10 /s), so between layers 1 and 2 (velocity about 110-124, the plugin blending the layers) they stood 20-40 dB over their neighbours in the tail; the recording's tone there sits 8-16 dB over them. Through the plugin the tone is now 27-37 dB lower. The wires-off model's rim shot keeps its weaker tones there.

6e. The noise layer held to one image (Kris, 2026-12-22, on headphones: on the Snare "a particular tone or tones far left at some middle/middle high velocity ... almost like reverb quality"; renders `Snare_*_midvel_now` / `_noisefix`, approved): `noise_image.py` (LMAX 0) on `KICK_980_Kick1`, `KICK_981_Kick2`, `SNRE_990_Main_on`, `SNRE_991_Main_off`, `TOM_735_Gong22_stereo` and the Wire Tension target.
   - Each layer's noise band: L and R one decay rate (their geometric mean), and the L/R level difference the drum's balance, the band's power kept.
   - Each channel's noise had been fitted on its own: decay rates up to 3x apart on the Snare (41x on the gong drum, 26x on Kick 2) and levels up to 18 dB off the balance. The Snare head's 160-250 Hz bands rang 2-3x longer in L, so its tail there sat 14-16 dB left at velocity 90-110, over the tones in those bands.
   - Now every band's tail (0.15-1 s) stays within about +-4 dB at every velocity (the gong drum's 250 Hz up to -6).

7. The Snare's Wire Tension target (Kris, 2026-12-22): `onto_on.py SNRE_990_Main_on SNRE_991_Main_off SNRE_992_Main_wire_target`. The wires-off recordings are fitted onto the wires-on model's slots, per articulation block and layer. Since V3 (Kris, 2026-12-23) its long rings are capped at the wires-off drum's when it is baked (`target_cap.py`); the model file is unchanged.
   - Decays: from the wires-off model's tone within 1.5 %, clipped to a third of the wires-on decay up to the wires-on decay; an unmatched slot takes the matched neighbours' median ratio, at most 1.
   - Starts: by least squares on the wires-off recording's L and R through the wires-on images, 3 ms to 0.8 s.
   - Noise: the wires-off model's.
   - The cross stick's fit ran away (late tails +20-35 dB), so its tones stay the wires-on model's and only its noise moves.
8. The Snare on one bank of tones (Kris, 2026-12-25: the main Snare's wires-on and wires-off models on shared tones, as the copper's, the piccolo's and the Popcorn Snare's, keeping both default sounds, head and rim shot, and Wire Tension as they are; `SNRE_992`'s wires-off sound was not kept: "991 is the better sound"): `python3 -I tools/fit/main_snare_shared/share_bank.py resources/models OUT` writes `SNRE_993_Main_on_shared`, `SNRE_994_Main_off_shared` and `SNRE_995_Main_wire_target_shared`. Nothing refitted: `SNRE_990` and `SNRE_991` on one list of 532 slots, each model its own values for its own slots (frequency, decay, level, phase, glide weight, stereo image and edge tone per articulation and layer). 350 modes matched within 50 cents (each slot's frequency its median where it sounds; the wires-on model's slots, loudest first, take the nearest free wires-off slot), 91 slots the wires-on model's only, 91 the wires-off model's only, silent in the other model. The wires-on model's slots keep their order (0-440), the wires-off model's own after. The target `SNRE_992` by the wires-on model's map. Each names its source as `seed_model` (`docs/ENGINE.md`, "Snares on and off"). Prototype engine: each within -139 dB of its source on every articulation and layer.
   - The wires-off rim shot's layer 1 is its layer 3, and layer 4 the blend of 3 and 5.
   - Head and rim shot came out within about 3 dB of the wires-off model below 4 kHz.
   - Its k table and head normalisation: `snare_wires.py table` (`docs/ENGINE.md`).

`compare.py` (one-third-octave levels in four windows and the main note's pitch track, each exact layer against its recording), `track.py`, `tail_tones.py` and `late_peaks.py` measure; `ladder.py` renders the exact-layer ladders Kris judged.

## Strike position by frequency: the snares (2026-12-29)

Not a model change: tables for the engine's strike position (`plugin/dsp/StrikeShapes.h`, `docs/ENGINE.md`), one per snare model, wires on and off: the Snare (`snare1`, `snare2`), the Popcorn Snare (`snare4`, `snare4_off`), the piccolo (`snare3`, `snare3_off`), the copper (`snarecu`, `snarecu_off`). From Kris's recording of another snare (not modelled): 6 centre and 6 edge hits, softest first, wires on and off (six files: the head and the edge hits, wires on and off, and the rim shots; 48 kHz 24-bit stereo; not in the repo, its measure is `tools/fit/strike/rec.json`). `tools/fit/strike/edge_cal.py` (its docstring has the rules and Kris's words):

1. `edge_cal.py rec DIR rec.json`: the recording, per octave band (125 Hz - 16 kHz) at the centre and the edge: the body (20-200 ms), the tail (0.2-0.6 s), the late ring, the width, the level, each file's floor.
2. `edge_cal.py ours HOSTTEST base.json`: the models without tables (`strikeShapeOf` returning nullptr), single-drum renders at Strike Position 0, 0.35 and 0.95, velocity 1, 20, 40, 64, 90, 127, Hit Variation 0, Snare Buzz 0.
3. The second tables (Kris heard them, 2026-12-29 13:00): `edge_cal.py tables rec.json base.json it1`, then each round: build with `it<n>/StrikeShapes.h`, `ours` -> `ach<n>.json`, `tables rec.json base.json it<n+1> ach<n>.json it<n>/tables.json` (six rounds). The recording's change by band (each recorded hit placed at the velocity where the model's centre hit sits as far under its hardest; per band a line in velocity, held past the hits the model can play), the edge within 2 dB of the centre, the ring from 500 Hz up as the recording's edge. Their measure: `tools/fit/strike/heard.json`.
4. The tables in the plugin: the same rounds with `EDGE_CAL_HEARD=tools/fit/strike/heard.json`: heard.json's change up to velocity 50 as it is, above it the change at 50 brought down to -2.5 / -3.6 / -5 dB at 64 / 90 / 127 (six rounds, started from the second tables' soft rows). Through the plugin: the soft hits within 0.2 dB of heard.json, the character at 127 within 0.4-1.0 dB of 40's, the levels on target within 0.3 dB.

The first tables (2026-12-29, not kept: Kris, "Now and new sound horrible on all of them honestly"): the body's level by band alone, the edge kept 2 dB down by lifting every band about 4 dB over the recording's change, 250 Hz ringing up to 1.8 x longer: boxy, harsh, wide. And their renders put six snares in one kit, the sixth's note on the Nova ride's EDGE, so the wires-off edge hits struck the ride: renders are now one hit per render. `claude/modalis-strike-position-refine.md` in the project has every step.

## Strike position by frequency: the toms, the octobans and the roto-toms (2026-12-29)

Kris: "We need to look at adding toms and other drums". Tables the same way for the toms (`tom1`-`tom6`, `tom15`), the octobans (`octo1`-`octo4`) and the roto-toms (`roto8`, `roto10`, `roto12`); their derived sizes (the 8" and 12"-14" floor toms, the 6", 14" and 16" roto-toms) play these models and their tables (a tone's place in the table is its model frequency, so a derived size's change follows its own pitch). Not the gong drum (its edge as approved, version D, 2026-12-22). `EDGE_CAL_SET=others` (the snares' tables carried over as they are), five rounds from the models without tables, the snares' tables as PREV:

- The target: the recording's wires-off change at velocity 50, at every velocity, read relative to the fundamental: the band at f takes the recording's change at f x 204 Hz / the model's f_main (204 Hz: the recording's fundamental, its centre hits' strongest peak); the 125 Hz band takes the fundamental's change when the drum's fundamental is under 125 Hz.
- The level as the snares': the drops eased (never into a rise) or the whole change brought down, to 2 dB under the centre up to velocity 50, then 2.5 / 3.6 / 5 dB at 64 / 90 / 127.
- All of it on the edge side: the centre tables are 0, so from r0 to the centre every hit is the model's own, bit for bit.
- The edge table within -12 .. +9 dB, smoothed over three bands, 8 and 16 kHz as 4 kHz; the ring the models' own.

Through the plugin: the levels within 0.5 dB of the target (the first octoban's soft hits about 1 dB under it, its drops fully eased); the edge's attack no higher over the centre's than the models' own edge already was (the floor toms' now under it). The edge's ring is wider than the centre's (the overtones the edge brings up are the models' wider ones; the recording's edge ring is as wide as its centre's).

Not kept (2026-12-29): a flat level step on the edge side (the mids up to 12 dB over the centre, the ring wide) and, before it, the snares' rule unchanged (boosts to 18 dB, the gong drum's edge over full scale, the attack spiked).
