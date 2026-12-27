# Mac builds

`.github/workflows/build-macos.yml` builds Modalis on GitHub's macOS runners (macOS 15, Xcode 16.4, Apple M1): a universal (arm64 + x86_64) VST3 and AU for macOS 11 and later.

## When it runs

| Event | Result |
|---|---|
| A pull request (any branch) | Build, checks, zips as the run's artifact |
| A push to `main` | The same, for `main` |
| Run workflow (Actions tab, any branch) | The same, by hand; tick "full tests" for the on-request steps too |

Changes to `docs/` or Markdown files alone do not start a build.

Each run: configures and builds (Ninja, ccache, JUCE cached), runs the processor checks (`modalis_hosttest checks`), the cymbals' identity check (below) and the CPU benchmark, checks both architectures, macOS 11.0 minimum and no AVX in the x86_64 slice, signs ad hoc, validates the VST3 with pluginval and the AU with auval (native and under Rosetta), and uploads `Modalis-VST3-macOS-<commit>.zip` and `Modalis-AU-macOS-<commit>.zip` as the artifact `Modalis-macOS-<commit>` (kept 30 days). A Linux job checks the locked files (`docs/locked.md5`), that the committed bake matches `tools/bake_kit.py`, that the C++ engine matches the Python prototype (`tools/ref_check.py`) and the contact bursts (the burst check).

## What runs: every time, and on request

While the kit is being developed (Kris, 2026-11-26), CI is lean: the multi-core tests and the editor's drawing times run only when asked for.

| Job | Every push to `main` and every pull request | Only with "full tests" |
|---|---|---|
| macOS | build; processor checks; the cymbals' identity check (arm64, and x86_64 under Rosetta); CPU benchmark, one thread (`bench --one-thread`: the real-time figure, CLAUDE.md's 3x rule, gated on the drums-only table and each cymbal alone); architectures, macOS 11.0, no AVX; ad-hoc sign; pluginval; auval (native and Rosetta); package and upload | job pool self-test; the CPU benchmark's paced cases at 1-3 threads (the full `bench`); ThreadSanitizer on the kit cymbals' checks (the loader thread against the audio thread); editor drawing times |
| Linux | locked files; bake is current; the derived snares-off model is current; no header picked up from the other tree by name; build the engine; port check against `prototype/engine.py`; burst check | job pool self-test; threads give the same bits; ThreadSanitizer |
| Cymbalis's UI checks (macOS, a job of its own) | (none) | Cymbalis's own checks of the cymbal page the CYMBAL tab hosts, at the pin (its `docs/CYMBAL_PAGE.md`, "Checks"), built from the submodule's own tree as Cymbalis builds them, nothing of Modalis's in it, arm64: `CymbalPageTest` (the groups with a fake owner), the mouse test through Cymbalis's VST3 and AU (`CymbalisUiTest` with the step list the pinned Cymbalis's workflow gives it, read from that file, never copied) and the hit display timing. Nothing is uploaded |

The test tools (`dhpool_selftest`, the host test, the snapshot tool, the cymbals' identity driver) are still built every time, so a broken one shows up as a build error; only the ThreadSanitizer build and Cymbalis's UI checks wait for full tests.

**A build only (Kris, 2026-12-24, when GitHub's Mac runners are slow):** Actions → "Build macOS (VST3 + AU)" → Run workflow → pick the branch → tick "build only": the plugins built, signed, packaged and uploaded, with no checks (no processor checks, cymbals' identity check, benchmark, pluginval, auval, and no Linux job). For a quick build to test by ear; a pull request's own run still checks everything. The same manual run can pick the Mac runner: "macos-15-intel" builds the same universal plugins on GitHub's Intel Macs, another pool, for when the Apple silicon Macs are short ("not acquired by Runner", 2026-12-24).

**Running the full tests:** Actions → "Build macOS (VST3 + AU)" → Run workflow → pick the branch → tick "full tests" → Run workflow. Run them when a change touches threads, the pool or the processor's threading.

**Before threads go on in the plugin** (step 3 of the kit plan with Cymbalis), the full tests must run, and pass, on every pull request again: the job pool self-test, the paced bench, the same bits at 1-3 threads and ThreadSanitizer are the multi-core checks the merged kit relies on. They are on request for now, not removed.

Typical times (2026-11-26): before this change both jobs took about 7.5-8 minutes. Now, on a push or pull request, the macOS job takes about 4.5 minutes and the Linux job about 5.5; with full tests, about 6 and 8.

## Getting a build

GitHub → Modalis → Actions → Build macOS (VST3 + AU) → the run for the branch or pull request → Artifacts at the bottom of the run's page. Signed in to GitHub, the artifact downloads as a zip holding the two zips.

No releases: Modalis is copyrighted (Kris, 2026-11-24). The workflow publishes nothing; builds exist only as run artifacts, for 30 days.

## Installing a CI build

1. Unzip.
2. Move `Modalis.vst3` to `~/Library/Audio/Plug-Ins/VST3/` and `Modalis.component` to `~/Library/Audio/Plug-Ins/Components/`.
3. Clear the download quarantine flag once per build, because the builds are not notarized yet:

   ```
   xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/Modalis.vst3
   xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/Components/Modalis.component
   ```

4. Rescan plugins in your DAW. For Logic, you may need to run `killall -9 AudioComponentRegistrar` first.

## Local build (Mac)

```
export MACOSX_DEPLOYMENT_TARGET=11.0
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
cmake --build build --target Modalis_VST3 Modalis_AU
```

## The packed kit

The JSON bakes in `resources/bake/` are the source (`tools/bake_kit.py` writes them). The plugin reads each one in a packed form instead, a file in its bundle (below, "Packs in the bundle"; compiled into its binary through BinaryData until 2026-12-26): at build time `tools/pack_bake` packs every bake into `<build>/bake/<key>.bake.pack`. A packed bake (`plugin/PackedBake.h`) is Cymbalis's packed bake, format 1, with its own magic (`TYMPPACK`, kept from the Tympanis name): the bake's JSON tree in binary, compressed with zlib, every number as its exact double (or int32 where it is exactly one). It carries a format version and an FNV-1a checksum; a packed bake that does not match them fails to load with a message. The tool checks each packed bake before writing it: it must unpack to the same JSON, bit for bit, and load (the kit header, or a drum), or the build stops.

Same sound: renders through the processor give the same samples, bit for bit, as with the gzipped JSON (2026-11-25: md5s of the raw floats of the busy stereo sequence at 64 and 256-sample blocks).

| Kit (17 engine drums and the header; 2026-11-25, before Snare 3 left and the Popcorn wires-off model came) | Bytes |
|---|---|
| JSON | 14.0 MB |
| gzipped JSON (before) | 4.55 MB |
| packed | 3.80 MB |

Every copy of the plugin's code carries the kit once: the universal VST3 and AU have two each (arm64 and x86_64), so packing saves about 3 MB over the two. Loading the kit when the plugin opens went from about 200 ms to about 65 ms (Linux build, `modalis_hosttest`). Most of the rest is the baked strike-position and mode-shape grids (about 3.0 of the 3.8 MB), which could be computed when the plugin loads instead.

## The cymbals in the build

The kit cymbals (docs/PLUGIN.md, "The kit cymbals") come from the submodule: the root `CMakeLists.txt` adds Cymbalis's engine (`third_party/cymbalis/plugin/dsp`: `cymbalis_engine`, `cymbalis_fast`) and then its instrument layer (`shared/cymbal`: `cymbalis_instrument`), after dhpool and before JUCE, with `CYMBALIS_WITH_TUNING` ON as Cymbalis's plugin builds it (the bakes' tuning used as it is) and the layer's own unit test off. They are added `EXCLUDE_FROM_ALL`, so only what links them is built, and with Cymbalis's own CMake files and compiler options, never overridden here; Cymbalis's root `CMakeLists.txt` and its tools are not added (except for the identity check's reference build, below). `cymbalis_instrument` is linked into the plugin, the host test and the snapshot tool. The instrument layer unpacks presets with the system zlib (`ZLIB::ZLIB`; on the Mac the SDK's, universal).

The cymbal page (Cymbalis's `docs/CYMBAL_PAGE.md`, since the pin of 2026-12-09): `shared/cymbal_ui` (`cymbalis_cymbal_ui`), added after JUCE, since it needs JUCE's targets, and after `shared/cymbal`, whose instrument layer it needs. It is an `INTERFACE` library: its sources (the cymbal area and its hit display, the hi-hat's pedal, the rows column, the knob row, their widgets and look) compile inside the target that links it, with that target's JUCE modules and flags, as Cymbalis's own editor targets build them. It brings `juce_opengl` with it (the cymbal area draws with OpenGL). Only the plugin links it; the host test and the snapshot tool get it through the plugin. Nothing in Modalis uses it until the CYMBAL tab.

Header names: Modalis's sources include the Cymbalis headers they use by name (`CymbalInstrument.h`, `PresetLibrary.h`, `SlotTable.h`, `SessionState.h`: names Modalis has no header of). Where both trees have a header of the same name (`Engine.h` and `Json.h` today), include order must never decide which one a file gets: CI's Linux job runs `tools/check_header_names.py`, which finds every header name both trees' include folders have, and fails if a Modalis source includes one by its bare name from a folder without Modalis's copy, or if a Cymbalis header that Modalis's sources reach, or a cymbal page source compiled in the plugin's target (with Modalis's include folders), does so from a folder without Cymbalis's (besides the older check on `Engine.h` and `Json.h`, below).

### The cymbals' presets

Cymbalis's nine JSON bakes (`third_party/cymbalis/resources/presets/<id>.bake.json`, its `kPresets`) are packed at build time, by Cymbalis's own packer: `CymbalisPackBake`, its `tools/pack_bake/main.cpp` and `plugin/PackedBake.cpp` built from the submodule exactly as Cymbalis's `CMakeLists.txt` builds it (a JUCE console app), into `<build>/presets/<id>.bake.pack`, the form Cymbalis embeds and its instrument layer unpacks. The packer checks every packed preset unpacks to its JSON, bit for bit, or the build stops. The packs are files in each bundle's `Contents/Resources/presets` (below, "Packs in the bundle"), a folder apart from the drums' kit; CMake still stops if a preset has a drum's name. `ModalisPackBake` stays the drums' packer, unchanged. The preset list is in the root `CMakeLists.txt` (`MODALIS_CYMBAL_PRESETS`); the host test checks every preset of Cymbalis's `kPresets` loads, so a preset added in Cymbalis and not here fails the checks.

| | Bytes |
|---|---|
| The nine packed presets | 6.22 MB (nova_ride 1.96 MB, swish 1.06, hihat 0.91, hammered_thin_ride 0.55, stine_flat_ride 0.55, raven 0.40, paperthin 0.30, crash18 0.26, azcrash 0.23) |
| Plugin binary, Linux VST3, before (main, `d229ce3`) | 10,517,984 |
| Plugin binary, Linux VST3, with the cymbals | 17,653,472 (+7.1 MB: the presets and Cymbalis's engine and layer) |

The universal Mac binaries carry their code twice (arm64 and x86_64); CI's "Check both architectures" step prints their sizes.

### Packs in the bundle

Since 2026-12-26 (Kris; Cymbalis #141's way, the merge plan's item 4h step 2) the packed kit and presets are files in each plugin bundle, not compiled into its code. Compiled-in data (BinaryData) is part of the binary, and a universal Mac binary has one slice per architecture, so the packs were carried twice in each bundle; as files in the bundle's resources folder they are carried once, shared by both slices.

- **Where:** `<bundle>/Contents/Resources/kit/<key>.bake.pack` (the drums' kit, `tools/pack_bake`) and `<bundle>/Contents/Resources/presets/<preset>.bake.pack` (the kit cymbals' presets, Cymbalis's packer), in the VST3's bundle and the AU's each (either may be installed without the other). The plugin is still one `.vst3` and one `.component`, installed as before; the code signature covers the resources folder.
- **Build (`CMakeLists.txt`):** the packs are made as before (`ModalisPacks`); for each format a copy step empties both folders and copies every pack in, whenever a pack changes, before the format's plugin target links, so its ad-hoc signature (JUCE's, and CI's `codesign --force --deep`) covers them. Only the editor's artwork and fonts are still compiled in.
- **Plugin (`plugin/PluginProcessor.cpp`):** when an instance is made, a `dhbundle::FileFolder` (Cymbalis's `shared/dhbundle`) on the folder `dhbundle::resourcesFolderOf` gives for the plugin's own code reads the kit, and another the presets, each dropped once they are parsed. A missing kit pack leaves the kit unloaded (its error names the pack); a missing preset pack leaves its preset silent with its error, as a damaged one does.
- **Tools** that link the processor (the host test, the snapshot tool, the UI timing tool) are not in a bundle: they read `<build>/bake` and `<build>/presets` (`TympanisProcessor::setPackFoldersForTools`, from `MODALIS_TOOL_KIT_DIR` and `MODALIS_TOOL_PRESETS_DIR`, set by CMake for those tools only, never for the plugin). The cymbals' identity driver reads `<build>/presets` as before.
- **Checks:** `modalis_bundlecheck` (`tools/modalis_bundlecheck`; CI on every build, after signing): each bundle's two folders hold exactly the build's packs, byte for byte; the plugin, hosted with JUCE's plugin hosting as a DAW hosts it, plays the Snare (from the kit's packs) and the ride (from the presets'); the VST3 and AU, and the VST3's x86_64 slice under Rosetta. The host test checks a processor that finds no packs loads without its kit and with every preset's error, silent, without failing.
- **The tuning folder** (Cymbalis #142, 2026-12-26): the same copy step makes each bundle's empty `Contents/Resources/tuning`, never emptied, where a tuning file saved in Cymbalis overrides that preset's bake in the kit cymbals (docs/PLUGIN.md, "Presets"). The processor reads it from its own bundle when an instance is made (`cymbalis::bundle_tuning::read`, then `applyTo` each kit cymbal's instrument; Cymbalis's `shared/cymbal_tuning`, `cymbalis_tuning_files`, linked into the plugin); tools read none unless they give one (`setPackFoldersForTools`). The bundle check sees the folder in each bundle, and with `--tuning-test` (CI, the VST3) a copy of the bundle with `nova_ride.tuning.json` (OUTPUT GAIN -40 dB) in it plays the ride at least 20 dB quieter, in a process of its own, re-signed if it would not load as it is, and with a refused file as built; the host test makes the same check through the processor.
- **Size:** the packed kit is 7.7 MB and the packed presets 9.3 MB (2026-12-26): about 17 MB less code in each universal bundle (both slices carried them), about 34 MB across the VST3 and AU; CI's job summary prints each bundle's code and packs. Loading the presets when the plugin opens takes about 170 ms (Linux, the identity driver), on the thread that makes the processor; each kit cymbal's cymbal then builds in 0.5-3 ms on the loader thread.

### The cymbals' identity check

The cymbals must play bit for bit as Cymbalis plays them. `tools/cymbal_identity` (`modalis_cymbal_identity PRESETS_DIR [--full]`, Modalis's own source, no JUCE) plays a fixed script on every preset through `cymbalis::CymbalInstrument`: every row the preset plays with each stick it offers there, velocities 1-127, Velocity Sensitivity at 100, 50 and 0 %, the blend knobs moving, the pedal moving (the hats play it), the sizzle chain on and off, and a switch to the next preset while it rings; at 44.1 kHz in blocks of 37 and 4096 and at 96 kHz in blocks of 128 (`--full`: 1, 37, 64, 128 and 4096 at both rates). It prints a 64-bit FNV-1a hash of every output sample's bits per case, and one over them all. CI builds it twice in the macOS job: in Modalis's tree, and on its own against Cymbalis's root `CMakeLists.txt` without its plugin (`cmake -S tools/cymbal_identity -B build-cymref -DCYMBALIS_BUILD_PLUGIN=OFF`, the same architectures), both reading the presets Modalis packed; the two must print the same, natively (arm64) and under Rosetta (x86_64). Linux (2026-12-09): the same 27 hashes from both builds (`391332fffae79506` over all), and the same again from Cymbalis's build with `CYMBALIS_WITH_TUNING` off and in a Debug build. At `1fbf620` (2026-12-13, ten presets): the same 30 hashes from both builds (`e17a42b1b06aa5ee` over all). At `703c7a5` (2026-12-14, twelve presets): 36 hashes, `ed2d9502c80ccaba` over all (Linux, Modalis's tree). At `4011875` (2026-12-16, sixteen presets): 48 hashes, `ebfbe99c88232bd3` over all (Linux, Modalis's tree). At `3c934e1` (2026-12-17, seventeen presets): 51 hashes, `a723652b65cd4808` over all (Linux, Modalis's tree). At `6dcfde7` (2026-12-19, seventeen presets): 51 hashes, `485ee5892f7ea96d` over all, the same from both builds (Linux). At `438003d` (2026-12-26, twenty presets): 60 hashes, `73f7802253205690` over all, the same from both builds (Linux).

## Plugin identity

| Field | Value |
|---|---|
| Company | DHammers |
| Product name | Modalis (Tympanis until 2026-12-08) |
| Manufacturer code | `Dham` |
| Plugin code | `Mdls` (`Tymp` until 2026-12-08) |
| Bundle ID | `com.dhammers.modalis` (`com.dhammers.tympanis` until 2026-12-08) |
| AU type | `aumu` (instrument) |

Not notarized: builds are for Kris's own machines (the quarantine step above).

## JUCE splash screen

The plugin is built with `JUCE_DISPLAY_SPLASH_SCREEN=0` (Kris, 2026-11-25, as Cymbalis): no "Made with JUCE" logo when the editor opens. Whether the JUCE licence in use allows that is Kris's to settle.

## The Cymbalis submodule and dhpool (the shared job pool)

`third_party/cymbalis/` is Cymbalis (github.com/DustyHammers/Cymbalis) as a git submodule, pinned to one Cymbalis `main` commit: `438003d` (2026-12-26, Cymbalis #132 to #142: three new presets, the CHOKE, the jingle rings, the remote hi-hat pedal on the cymbal page; below, "The pins so far"). Cymbalis is the cymbal engine's home (the Modalis merge plan): its engine, presets, instrument layer, cymbal page and the job pool are changed there only, and reach Modalis through this pin.

- **Getting it:** `git clone --recurse-submodules`, or after a plain clone `git submodule update --init` (shallow is enough: `.gitmodules` sets `shallow = true`). CI checks it out with `submodules: true`. The repo is public; if it ever goes private, CI and the Claude Code session need a deploy key or token to read it.
- **What the build takes from it:** the job pool, `shared/dhpool` (target `dhpool`, linked by the engine, with its self-test `dhpool_selftest`), version 2, and the cymbals: Cymbalis's engine, its instrument layer and its presets, packed with its packer (above, "The cymbals in the build"). Until 2026-12-08 Modalis had its own copy of version 1 in `third_party/dhpool/` (Cymbalis `cf9aad1`); version 2 changed only the self-test (Cymbalis #78: the thread-count check waits for the count to settle) and the version number, and the drums play the same bits through it at 1-4 threads.
- **The pins so far:**
  - `76705a3` (2026-12-08, Cymbalis #112, step 1: the cymbal instrument layer, `shared/cymbal`): the kit cymbals.
  - `3df2616` (2026-12-08, Cymbalis #113, step 1b): the cymbal page moved out of Cymbalis's editor into `shared/cymbal_ui` behind the `CymbalPageModel` interface, unchanged on screen (its `docs/CYMBAL_PAGE.md`). Its five commits: the folder and the interface; the cymbal area moved and rebound; the widgets, look and fonts shared, the rows column and knob row as groups; Cymbalis's editor hosting the groups at their old places; an independence check, a test with a fake owner (`CymbalPageTest`) and docs. For Modalis: the build lines above; `SlotTable.h` now includes its shapes from `shared/cymbal_ui/` (a path, no content change). No change to the engine, the instrument layer's code, the presets, the packer or dhpool, so no sound change: the cymbals' identity hash is `391332fffae79506` at both pins, and the drums play the same bits (both busy sequences, at 1-4 threads).
  - `2857609` (2026-12-10, Cymbalis #114): the shared cymbal page builds no cymbal while it is hidden (a preset changed meanwhile is shown, and its cymbal built, when it shows again) and builds each preset's cymbal once per page, keeping it (up to 29.3 MB per page with all nine; its `docs/CYMBAL_PAGE.md`). UI only: no change to the engine, the instrument layer, the presets, the packer or dhpool, so no sound change. For Modalis: the CYMBAL tab, hidden while the editor shows another page, builds nothing when kit cymbals played on the KIT page change the selection (the editor applies the saved page before its first refresh, as the page asks); a host check counts the builds (`CymbalView::presetsBuilt`). `CymbalTab::refresh`'s own skip while hidden is kept (now redundant, harmless).
  - `1fbf620` (2026-12-12, Cymbalis #115): the tenth preset, 20" 13" 9" PRIMAL STACK, a china, hats and a 9" bell on one stand: a preset made of parts (five bakes, `primal_stack_*`, one engine each in one `Cymbal`), six rows, a tuning per part in the session, its own noise (`StackNoise`), its pieces drawn stacked on the cymbal page (`CymbalShape::lower`, now a list of up to three pieces). For Modalis (one PR, Kris 2026-12-13): the five part bakes packed with the others; the type MULTI for it in `KitCymbals.h` (the kit builder's MULTI: a ride's or a crash's place, never the hats'), not in the default kit; the KIT page draws the stack's four pieces (docs/UI.md), the hats' lower cymbal now `lower[0]`. No change to the nine presets' sound: their identity hashes are the same at both pins (the hi-hat's script switches to the next preset while it rings, now PRIMAL STACK: with the switch to NOVA RIDE as before, its hashes are the old ones); the drums play the same bits at 1-3 threads. PRIMAL STACK alone runs about 3.5x real time at 44.1 kHz and 3.1-3.5x at 48 kHz on the Linux box (`bench --one-thread`; the other presets 7-34x), near the 3x rule.
  - `703c7a5` (2026-12-14, Cymbalis #116, #117): the eleventh and twelfth presets, 9" 6" CHIME STACK and 10" 7" CHIME STACK (two chimes each, bell to bell; four rows on the cymbals' shared notes; each chime a part, its bake a part delta of PRIMAL STACK's chime, `plugin/dsp/PartDelta.h`, packed as it is and resolved against `primal_stack_chime.bake.pack` at load), and PRIMAL STACK one part per piece (three bakes, `primal_stack_china`, `_hats`, `_chime`, in place of five; sessions naming the old parts load into the new). For Modalis (Kris, 2026-12-14): the new bakes packed as Cymbalis packs them (a part delta packed again when its base changes); both stacks of the type MULTI in `KitCymbals.h`, not in the default kit. The other eight presets play the same bits (their identity hashes the same at both pins); the hi-hat's script switches to the next preset while it rings, PRIMAL STACK, so its hashes change with it. All cases at `703c7a5`: `ed2d9502c80ccaba` (Linux).
  - `4011875` (2026-12-16, Cymbalis #118, #119): the thirteenth to the sixteenth presets, 10" SPLASH, 8" SPLASH and 6" SPLASH (each a part delta of 16" THIN CRASH's bake by the splash rule; two rows, BOW and EDGE) and 18" CHINA LOW (a part delta of 22" SWISH's by the china rule; SWISH's five rows); the part-delta format version 2 and a base lock (a delta refuses a base that changed); VELOCITY RANGE, a per-articulation tuning value (0 dB by default; 18" CHINA LOW's EDGE +9 dB). For Modalis (Kris, 2026-12-16): the four packed as Cymbalis packs them (a delta resolves against its base's pack, so 22" SWISH's and 16" THIN CRASH's stay in the plugin whatever the kit); two new cymbal types, SPLASH and CHINA, 22" SWISH moved to CHINA from the rides; every list header in the singular; the drum and cymbal lists one column, scrolling past y 960, and the DRUM list's RACK TOM and FLOOR TOM apart (docs/UI.md). The first twelve presets play the same bits (their identity hashes the same at both pins) but for 10" 7" CHIME STACK, whose script switches to the next preset while it rings, now 10" SPLASH (it was 20" MEDIUM NOVA RIDE). All cases at `4011875`: `ebfbe99c88232bd3` (Linux, 48 hashes).
  - `3c934e1` (2026-12-17, Cymbalis #120 to #123): the seventeenth preset, 18" THIN DARK CRASH (one full bake, a crash, not in the default kit); EDGE SWELL (#121: BLEND POSITION 2, which Modalis already hands the layer each block, now swells a bow hit into the edge instead of moving the bow rows' position; loudness tables in every bake); the shared cymbal page's knobs moved (#122: the Blend Positions in the knob row, LEVEL and PAN in the rows column); the cymbal categories in Cymbalis's preset table (#122, the same six as Modalis's types, checked by a host check) and its spec line; `shared/velmap` (#122, the drums' map maths, not used here yet) and the cymbal velocity map in the layer and page (#123; Modalis keeps every kit cymbal on the standard maps until its CYMBAL tab hosts the map window). For Modalis: the preset count 17, the new preset's type line and pack.
  - `6dcfde7` (2026-12-19, Cymbalis #124 to #126, #129, #131): 20" THIN FLAT RIDE refitted (FIT2: the bow bank fitted to a recording, its late tail 15 % shorter, refit data version 10; a new bake, `stine_flat_ride` packed with 34 bow rows) and played on five rows (no CENTER2: its BELL2 note plays nothing on it, `rowPlays`); the sizzle chain finer and higher (#126); the shared cymbal page's Blend Position knobs as one cross-section of the cymbal, VELOCITY SENSITIVITY as a slider in the VELOCITY MAP window (centred plots, a small RESET), LEVEL and PAN in knob A, the rows column headed ARTICULATION, no dividers (#129; Modalis's CYMBAL tab dropped its own two with it); 14" HI HATS playing both Blend Positions (#131: a session with non-zero blend values on a hats kit cymbal now plays them). Not taken: Cymbalis's open or closed-unmerged PRs (#127 and #128 went in with #129; #130, the hats' rattle, and #132, 15" RAVEN HIHATS, are not on `main`).
  - `438003d` (2026-12-26, Cymbalis #132, #134 to #136, #138 to #142; one PR, Kris 2026-12-26): the eighteenth to the twentieth presets, 15" RAVEN HIHATS (#132) and 14" THIN DARK HI HATS (#139), hi-hats with note sets of their own (`kNumNoteSets` 4), and 20" HEAVY EARTH RIDE (#136), a ride; the jingle rings (#134: PRIMAL STACK's china and hats, a switch each, the JINGLES panel); the CHOKE (#135: a CC per kit cymbal, CC 1 by default, on every preset but the hi-hats and PRIMAL STACK; the pedal's default CC 4); NOVA's wireframe bands (#138); the remote hi-hat pedal on the cymbal page (#140, Modalis's KIT page model, 324 x 125); the packs in the bundle (#141) and the bundle's tuning folder (#142), Cymbalis's own (`shared/dhbundle`, `shared/cymbal_tuning`; Modalis still packs into its binary data, and takes them up in PRs of their own after this pin, Kris 2026-12-26). For Modalis: the preset count 20, the three type lines and packs (none in the default kit: Kris); the CHOKE in the processor (the session's `chokeCc`, the maps' `choke_cc`, written when not 1), the CYMBAL tab and SETTINGS' MIDI MAP (a CHOKE column); the pedal on CC 4, a stored CC 1 moved to 4 (docs/PLUGIN.md); the jingle switches in the session and on the KIT page (docs/UI.md); the CYMBAL tab's pedal, JINGLES and SIZZLE panels placed in its left column. The seventeen presets before give the same hashes at both pins but two whose script switches to the next preset while it rings, now a new one: 20" PAPER-THIN RIDE (`hammered_thin_ride`, now to 20" HEAVY EARTH RIDE) and 14" HI HATS (now to 15" RAVEN HIHATS). All cases at `438003d`: `73f7802253205690` (Linux, 60 hashes, both builds).
- **Never edited here.** Anything wrong under `third_party/cymbalis/` goes back to Cymbalis as a report or a PR there.
- **Moving the pin:** only to a Cymbalis `main` commit Kris has heard, in a small Modalis PR of its own (`git -C third_party/cymbalis fetch --depth 1 origin <commit> && git -C third_party/cymbalis checkout <commit>`, then commit the new pointer), with every check run again, the full tests included (`full_tests`: the pool's self-test, the same bits at 1-3 threads, ThreadSanitizer).
- **Same file names in both engines:** Cymbalis's `plugin/dsp` and Modalis's both have `Engine.h`, `Engine.cpp`, `Json.h` and `Json.cpp` (namespaces `cymbalis` and `tympanis`, so no symbol clash). Outside its own folder, Modalis includes its engine as `dsp/Engine.h` and `dsp/Json.h`, never by bare name; CI's engine job checks that ("No engine header included by bare name"), and generally for any name both trees share ("No header picked up from the other tree by name", above).
