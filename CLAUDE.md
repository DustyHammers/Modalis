# Modalis — rules for Claude Code

Modalis (named Tympanis until 2026-12-08; the repo was renamed with it) is a physically modelled drum instrument (macOS VST3 + AU, JUCE 7.0.12): the TAMA Maple Simon Phillips kit as modal resonator models derived from the Clavia ddrum4 SP sounds. It is built like Cymbalis (github.com/DustyHammers/Cymbalis), whose cymbals it plays (Kris, 2026-12-07; the kit cymbals, `docs/PLUGIN.md`): the drum engine and drum UI are changed here only; cymbal changes are made in Cymbalis, never here. **No samples: no recorded audio anywhere in the engine or the models.** Kris judges the sound by ear.

## Standing rules

- No recorded audio in the engine, the models or the plugin. Every transient and noise is modelled.
- Never add or remove plugin parameters without explicit instruction from Kris.
- Never modify `prototype/engine.py` or `resources/models/*.json`. They are locked (`docs/locked.md5`). Re-bake with `tools/bake_kit.py` only when the bake tool itself changes.
- Always confirm the baseline file (md5) before editing an engine or model file.
- Always show Kris a mockup before building any custom UI. The editor follows the approved mockups (`docs/UI.md`).
- One change per task. Work on a branch and open a pull request; do not push to `main` directly.
- Renders for Kris are engine/plugin output only; never play him the original ddrum4 recordings unless he asks. Audio files under 20 MB (MP3 320k + 16-bit WAV). No audio in the repo, CI or pull requests.
- Real-time requirement: the plugin stays at least 3x faster than real time at 44.1/48 kHz in `modalis_hosttest bench`: the drums-only bench and each cymbal alone, until threads are on (the busy kit with cymbals and the worst case are reported, not gated).
- Report anything in the engine or models that looks wrong; don't change sound behaviour unless the task asks for it.
- Sound changes are modelled physically in the engine, not as effects: no filters of any kind without Kris's approval first (Kris, 2026-12-05). Approved: a panned drum's far channel (its high cut) and the snare wires' band noise.
- There is no `README.md` for now. Put documentation in `docs/`.
- The multi-core tests (dhpool self-test, the paced bench at 1–3 threads, threads give the same bits, ThreadSanitizer) and the editor drawing times run only on request (`full_tests`). Run them when a change touches threads, the pool or the processor's threading.

## Repo map

| Path | Contents |
|---|---|
| `prototype/engine.py` | Python engine (md5 5a49eb22; 87c9624a before the gong drum's rim level drop, 2026-12-22; 7019defa before strike position's edge tones, 2026-12-21; 735fd0ea before the stereo drums, 2026-12-20), the reference the C++ engine was ported from |
| `resources/models/` | The 19 locked kit models (modal data per articulation and velocity layer): the 17 fitted ones and the Popcorn Snare's and the piccolo's (Snare 3) wires-off models derived from them (`tools/snares_off.py`) |
| `resources/bake/` | Baked kit for the C++ engine (`tools/bake_kit.py`), packed into the plugin's bundle (`tools/pack_bake`; `Contents/Resources/kit`) |
| `plugin/dsp/` | C++ engine, no JUCE (`Engine.h`, `KitData.h`, `Filters.h`, `Json.h`, `Shell.h`; the snares' strike position tables `StrikeShapes.h`, from `tools/fit/strike/edge_cal.py`) |
| `plugin/` | JUCE processor (`PluginProcessor.*`), editor (`PluginEditor.*`), drums and note rows (`KitMap.h`), the drums' velocity maps (`VelocityMap.h`), the kit cymbals (`KitCymbals.h`) and their Volume and Pan (`CymbalOutput.h`, Cymbalis's output stage transcribed), packed bake format (`PackedBake.*`, from Cymbalis's format 1; format 2 with the kit's shapes) |
| `plugin/ui/` | Editor assets loader, wireframe drums (`DrumModel`), their rasteriser (`WireRaster`) and view (`WireView`), the KIT page's cymbals (`CymbalWire`: their positions, Cymbalis's wireframe cymbal in the kit's world, its level of detail, the hi-hat pedal, the clearance check), the CYMBAL tab's side of Cymbalis's cymbal page (`CymbalTab`) |
| `resources/ui/` | Editor background, knob filmstrip, fonts (OFL) |
| `third_party/cymbalis/` | Cymbalis as a git submodule, pinned to a Cymbalis `main` commit Kris has heard (`docs/BUILDS.md`). The build uses its job pool (`shared/dhpool`), its engine (`plugin/dsp`) and instrument layer (`shared/cymbal`) for the kit cymbals, its cymbal page (`shared/cymbal_ui`), and its presets, packed by its packer (`tools/pack_bake`). **Nothing under it is ever edited here:** cymbal and pool changes are made in Cymbalis, and the pin moves in a small PR of its own |
| `tools/pack_bake/` | Packs the whole kit into the plugin's compact form at build time (format 2: each drum's pack and `shapes.pack`, the kit's grid columns stored once); checks every pack unpacks bit for bit |
| `tools/cymbal_identity/` | The cymbals' identity check: a fixed script on every preset, hashed; built in Modalis's tree and against Cymbalis's own, both must print the same (`docs/BUILDS.md`) |
| `tools/check_header_names.py` | No header name Modalis and Cymbalis share is ever resolved by include order (CI) |
| `tools/modalis_render/` | Console renderer for the engine (port check, CPU; `--threads N`) |
| `tools/seq/` | Busy kit sequences for the same-bits checks at any thread count |
| `tools/modalis_hosttest/` | Drives the processor like a host: checks, CPU bench, renders through processBlock |
| `tools/modalis_snapshot/` | Renders the editor's pages to PNG, prints the wireframe drawing times |
| `tools/modalis_bundlecheck/` | A built bundle's packed kit and presets (`Contents/Resources/kit`, `/presets`) against the build's, and the plugin hosted, playing from them (CI; `docs/BUILDS.md`, "Packs in the bundle") |
| `tools/modalis_uitiming/` | The editor in a real window with the kit playing: the KIT page's CPU, paints, frames and message waits idle and busy, a drag resize, OpenGL |
| `tools/shell_coupling.py` | Checks the toms' and snares' Shell Resonance couplings (`plugin/dsp/Shell.h`) against their calibration rule (`--check`) |
| `tools/snares_off.py` | Derives the Popcorn Snare's and the piccolo's wires-off models from the Snare's wires-on / wires-off pair (`--check`) |
| `tools/ui/make_background.py` | Makes `resources/ui/MODALIS_Background.png` |
| `tools/ref_check.py` | C++ vs Python port check (numbers only) |
| `tools/fit/` | The fitting scripts every model was made with, as run (a record, not a build step; `docs/FITTING.md`) |
| `docs/ENGINE.md` | Engine, bake, port notes, checks |
| `docs/PLUGIN.md` | Parameters, MIDI map, output, open decisions |
| `docs/UI.md` | Editor: pages, assets, wireframes, hits |
| `docs/FITTING.md` | Which commands made each locked model, from the ddrum files and Kris's recordings |
| `docs/BUILDS.md` | Mac builds in CI: triggers, artifacts, installing (no releases: private) |
