# Mac builds

`.github/workflows/build-macos.yml` builds Modalis on GitHub's macOS runners (macOS 15, Xcode 16.4, Apple M1): a universal (arm64 + x86_64) VST3 and AU for macOS 11 and later.

## When it runs

| Event | Result |
|---|---|
| A pull request (any branch) | Build, checks, zips as the run's artifact |
| A push to `main` | The same, for `main` |
| Run workflow (Actions tab, any branch) | The same, by hand; tick "full tests" for the on-request steps too |

Changes to `docs/` or Markdown files alone do not start a build.

Each run: configures and builds (Ninja, ccache, JUCE cached), runs the processor checks (`modalis_hosttest checks`) and the CPU benchmark, checks both architectures, macOS 11.0 minimum and no AVX in the x86_64 slice, signs ad hoc, validates the VST3 with pluginval and the AU with auval (native and under Rosetta), and uploads `Modalis-VST3-macOS-<commit>.zip` and `Modalis-AU-macOS-<commit>.zip` as the artifact `Modalis-macOS-<commit>` (kept 30 days). A Linux job checks the locked files (`docs/locked.md5`), that the committed bake matches `tools/bake_kit.py`, that the C++ engine matches the Python prototype (`tools/ref_check.py`) and the contact bursts (the burst check).

## What runs: every time, and on request

While the kit is being developed (Kris, 2026-11-26), CI is lean: the multi-core tests and the editor's drawing times run only when asked for.

| Job | Every push to `main` and every pull request | Only with "full tests" |
|---|---|---|
| macOS | build; processor checks; CPU benchmark, one thread (`bench --one-thread`: the real-time figure, CLAUDE.md's 3x rule); architectures, macOS 11.0, no AVX; ad-hoc sign; pluginval; auval (native and Rosetta); package and upload | job pool self-test; the CPU benchmark's paced cases at 1-3 threads (the full `bench`); editor drawing times |
| Linux | locked files; bake is current; the derived snares-off model is current; build the engine; port check against `prototype/engine.py`; burst check | job pool self-test; threads give the same bits; ThreadSanitizer |

The test tools (`dhpool_selftest`, the host test, the snapshot tool) are still built every time, so a broken one shows up as a build error; only the ThreadSanitizer build waits for full tests.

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

The JSON bakes in `resources/bake/` are the source (`tools/bake_kit.py` writes them). The plugin embeds each one in a packed form instead (in its binary, through BinaryData): when CMake builds the plugin's binary data, `tools/pack_bake` packs every bake into `<build>/bake/<key>.bake.pack`. A packed bake (`plugin/PackedBake.h`) is Cymbalis's packed bake, format 1, with its own magic (`TYMPPACK`, kept from the Tympanis name): the bake's JSON tree in binary, compressed with zlib, every number as its exact double (or int32 where it is exactly one). It carries a format version and an FNV-1a checksum; a packed bake that does not match them fails to load with a message. The tool checks each packed bake before writing it: it must unpack to the same JSON, bit for bit, and load (the kit header, or a drum), or the build stops.

Same sound: renders through the processor give the same samples, bit for bit, as with the gzipped JSON (2026-11-25: md5s of the raw floats of the busy stereo sequence at 64 and 256-sample blocks).

| Kit (17 engine drums and the header; 2026-11-25, before Snare 3 left and the Popcorn wires-off model came) | Bytes |
|---|---|
| JSON | 14.0 MB |
| gzipped JSON (before) | 4.55 MB |
| packed | 3.80 MB |

Every copy of the plugin's code carries the kit once: the universal VST3 and AU have two each (arm64 and x86_64), so packing saves about 3 MB over the two. Loading the kit when the plugin opens went from about 200 ms to about 65 ms (Linux build, `modalis_hosttest`). Most of the rest is the baked strike-position and mode-shape grids (about 3.0 of the 3.8 MB), which could be computed when the plugin loads instead.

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

`third_party/cymbalis/` is Cymbalis (github.com/DustyHammers/Cymbalis) as a git submodule, pinned to one Cymbalis `main` commit: `76705a3` (2026-12-08, Cymbalis #112, the cymbal instrument layer). Cymbalis is the cymbal engine's home (the Modalis merge plan): its engine, presets, instrument layer, cymbal page and the job pool are changed there only, and reach Modalis through this pin.

- **Getting it:** `git clone --recurse-submodules`, or after a plain clone `git submodule update --init` (shallow is enough: `.gitmodules` sets `shallow = true`). CI checks it out with `submodules: true`. The repo is public; if it ever goes private, CI and the Claude Code session need a deploy key or token to read it.
- **What the build takes from it:** the job pool, `shared/dhpool` (target `dhpool`, linked by the engine, with its self-test `dhpool_selftest`), version 2. Until 2026-12-08 Modalis had its own copy of version 1 in `third_party/dhpool/` (Cymbalis `cf9aad1`); version 2 changed only the self-test (Cymbalis #78: the thread-count check waits for the count to settle) and the version number, and the drums play the same bits through it at 1-4 threads. The cymbals (Cymbalis's engine, its instrument layer and its presets, packed with its packer) come in the next change.
- **Never edited here.** Anything wrong under `third_party/cymbalis/` goes back to Cymbalis as a report or a PR there.
- **Moving the pin:** only to a Cymbalis `main` commit Kris has heard, in a small Modalis PR of its own (`git -C third_party/cymbalis fetch --depth 1 origin <commit> && git -C third_party/cymbalis checkout <commit>`, then commit the new pointer), with every check run again, the full tests included (`full_tests`: the pool's self-test, the same bits at 1-3 threads, ThreadSanitizer).
- **Same file names in both engines:** Cymbalis's `plugin/dsp` and Modalis's both have `Engine.h`, `Engine.cpp`, `Json.h` and `Json.cpp` (namespaces `cymbalis` and `tympanis`, so no symbol clash). Outside its own folder, Modalis includes its engine as `dsp/Engine.h` and `dsp/Json.h`, never by bare name; CI's engine job checks that ("No engine header included by bare name").
