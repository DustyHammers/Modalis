# Per-lug tuning (in progress)

Each lug of a tom turned on its own, in whole turns, on the top and bottom heads, with the LUG DETUNE slider turning them all by a random pattern. The work is on `claude/lug-detune`, one pull request: first the head grid (`docs/UI.md`, "The head grid": every drum head drawn as the LUGS page's, and the head straight on with the drum's own hoop), then the prototype, then the C++ port and the LUGS page. In the plugin since 2026-12-25 ("In the plugin", below): a test version, the full checks still to run.

## Why

The slider (`Drum::setLugDetune`, `Drum::setLugCharacter`; docs/ENGINE.md) gives each head one random tension pattern from the model's file name and splits the m > 0 modes by it. On the redone stereo toms that barely moved the sound, and it was not the effect wanted: overtones pushed off their ratios, some ringing more and some less, modes beating. One slider can't stand for 6-8 lugs a head, and the recordings are already detuned (each redone tom's fundamental is a cluster of 2-6 tones within 20 dB, spread 83-98 cents, beating at 3-6 Hz on the 10" and 12").

Option 1 (each redone tom taking the old tom's tension pattern, `LUG_PATTERN_FROM` in `tools/bake_kit.py`) was tried and set aside; it is kept on the branch `scratch/lug-option1`.

## What was chosen (2026-12-23)

- **Per lug.** Every lug of both heads has its own setting, in **whole turns** (no one turns a lug an eighth of a turn). 0 everywhere is the drum as recorded.
- **Option 1 for the pitch: lugs move the pitch both ways.** TUNE stays as it is (+-4 semitones) and sets the even tension of every lug at once (top and bottom together, keeping the recorded interval between the heads). Each lug's turns add on top of that, up or down, and the pitch follows: tightening raises the fundamental, loosening lowers it, and an uneven head splits and mixes its modes.
- **Top and bottom heads**, the bottom head modelled as the fundamental's coupled partner (below).
- The settings are saved with the session and the kit file, not as host parameters (no parameters added or removed).

## The prototype (`tools/fit/lugs/`)

Python, on the locked models' data, rendered through `prototype/engine.py` (renders go outside the repo).

- `perlug.py`, `build(model, turns, strike_angle, strike_r, ...)`: the model with the batter's lugs turned.
  - **The head's stress.** Each lug's tension change, smoothed around the rim, sets up a stress field inside the head, as in a disc (Airy, for each angular harmonic q >= 2: radial r^(q-2) and r^q terms, hoop and shear parts). The mean is an even tension change; a one-sided pull (q = 1) is taken by the hoop.
  - **Calibration.** `QT` = 0.206 tension change per calibration quarter turn: one lug on a 10-lug head then opens the (1,1) pair by 2 % (the measurement the slider was tuned from). `TURN_Q` = 0.5: one whole turn here is an eighth of that calibration's turn, about 10 % of that lug's tension.
  - **Slots to tones.** Each slot of the model is labelled with an ideal membrane mode by its ratio to the fundamental (under 1.4x it goes with the fundamental). The stress couples those modes (Rayleigh-Ritz on the ideal mode shapes); each slot becomes the new modes it projects onto (up to 4), shared as the stick at its angle drives and hears each, with the slot's energy kept. Modes at one frequency are one tone. At most 64 tones more than the model (the 13": 191 -> 255), the weakest folded back.
  - **The bottom head.** Every redone tom has a second fundamental group about 1.03-1.06x above the first (+50-95 cents, 6-19 dB down, ringing as long), taken as the heads' coupled pair. The batter's even change moves its own pitch; the pair's pitches, the hit's share between them and their rings follow (two coupled modes).
  - **Decays.** Each new tone rings with the decay of what it is made of.
  - **Slack.** Every mode's decay rate rises with its exposure to the head's unevenness, 1 - exp(-x / x0) up to +100 %, x0 set so the fundamental's rate rises 15 % with one lug two turns off (set by ear). Since 2026-12-25 (Kris: tightening should let the tom ring a little more) only lugs looser than as recorded count: the head sits loose on the bearing edge there; a lug turned up no longer damps it, nor does the ripple between lugs all turned up together (every lug +2 turns had cut the 13"'s ring by 25 %).
  - **Tight** (2026-12-25). A lug turned up presses the head onto the bearing edge: every tone's decay rate falls by 0.11 (1 - exp(-T / 1.76)), T the head's lugs' mean turns tighter (looser lugs 0); the bottom head's on the fundamental's pair by its share. 5 % more ring with every lug up a turn, 8 % at 2, 11 % at 4, a little more than a real head (as Kris asked). On the 16" floor tom every top lug up still shortens the fundamental's ring a little: the top head moves away from the bottom head and the pair takes more of its faster decay. Renders `LugRing_13in`, `_16in` (NOW / NEW); the ring of the strongest tone against as recorded, NOW -> NEW: 13" every lug +2 -25 % -> +8 %, one lug +2 -13 % -> +2 %, LUG DETUNE 50 % -25 % -> -10 %, 100 % -50 % -> -30 %; 16" -39 % -> -11 %, -11 % -> +4 %, -31 % -> -10 %, -51 % -> -28 %. In the plugin only (`plugin/dsp/Lugs.cpp`); the prototype (`perlug.py`) keeps the earlier slack.
  - **A tension floor.** A lug eases off toward 30 % of its tension (0.7 tanh(t / 0.7) loosening, tanh(t) tightening), so the linear stress model isn't taken past where it holds.
  - Zero turns gives the model back to rounding (frequencies within 3e-14 Hz).
- `intune.py`, `even(model, a, bottom)`: the other direction. Tones within 3 % of a neighbour form groups (split at their gaps until each spans at most 60 cents, 200 above 1.4x the fundamental); each tone is pulled toward its group's centre by a (1: one frequency, no beating), or pushed apart for a < 0 (-1: twice the spread). Levels, phases, decays and images are kept. `bottom=True` pulls the second fundamental group (the bottom head) onto the fundamental too. a = 0 gives the model back exactly.
  - Finding: most of the fundamental's beating is between the two heads; matching them lowered the 13"'s envelope wobble from 3.1 to 1.1 dB.
- `render_perlug.py MODEL OUT.wav SETTINGS.json` and `render_intune.py MODEL OUT.wav`. Settings: `wset10/12/13/16.json` in whole turns (the current unit), `set*.json` in the earlier quarter turns.
- Pitch per turn on the 13" (with the bottom head): 2 turns down -20 cents, 2 up +14, 4 down -41, 8 down -70; the 16" 2 down -21.

## CPU

At the default (every lug at 0) the drum plays the model as it is: no change. Turned lugs add tones, at most 64 a drum (the cap), each an oscillator in the drum's bank; the bench has to stay at least 3x faster than real time with the worst case.

## Chosen on 2026-12-25

- **LUG DETUNE as random lug turns** (the slider kept, a new job): every lug of both heads turned by a fixed random pattern per drum and head (zero mean in turns, so the fundamental stays within about a cent), its largest lug 4 turns off at 100 % for now (`perlug.random_turns`); its turns add to the ones set on the LUGS page. No parameter added or removed. Drums without the per-lug model (so far all but the toms and, since the same day, the snares) keep the slider's old behaviour until the rest of the drums are done.
- **The bottom head's own lugs** in the prototype (`build(..., bottom_turns=)`), the top head's model left as it was. The bottom head is in the models only as the fundamental's coupled partner, so its lugs act there: their mean tension moves its pitch and so the pair, their unevenness damps the pair's modes by their bottom head share. On the 13", one bottom lug 2 / 4 / 8 turns down: the bottom head -29 / -55 / -88 cents, the fundamental -15 / -33 / -60. Renders `LugDetune_random_13in`, `_16in` (`dset13.json`, `dset16.json`).
- **The LUGS page:** turns as numbers on the drawing, arrows on the one selected (A); a lug turns at most 8 turns either way by hand; the page fills the whole area the TUNING page takes, in its place while it is open (`docs/ui/lugs_page_mockup.py`), the drum straight on as the plugin draws it (`FaceOn.*`, its own die-cast hoop); opened by LUGS  > at the end of the LUG DETUNE row, the X in the page's bar back to the TUNING rows (assumed; not yet confirmed).

## The UI (mockups)

`docs/ui/lugs_page_mockup.py` (the page filling the TUNING area) and `docs/ui/lugs_mockup.py` (the earlier window) draw them over the snapshot tool's TUNING page (inputs in the scripts).

- A **LUGS  >** button at the end of the TUNING page's LUG DETUNE row, right of its reset arrow; it reads **LUGS  <** and is lit while the window is open.
- The window opens below the TUNE and LUG DETUNE rows (both stay in view), over the rows below, which are dimmed; its X closes it.
- In it: the head from above with its lugs where they are on the drum (6 on the 13" at 1, 3, 5, 7, 9 and 11 o'clock seen from the throne), the stick's place toward 6 o'clock; each lug's turns (drag up or down, or the arrows on the one selected: one turn a step); the head shaded tighter (bronze) or slacker (slate); TOP HEAD / BOTTOM HEAD tabs; EVEN (the shown head back to even); PITCH FROM LUGS, the fundamental's change from the lugs.
- An earlier version opened it from a LUGS button in the left column, in the drum's place on the DRUM page; replaced by the Tuning window's button the same day.

Still to decide: how far the slider turns the lugs at 100 % (4 turns in the renders); the page's opening (assumed above).

## In the plugin (2026-12-25)

- **The model in C++** (`plugin/dsp/Lugs.*`, constants from the prototype in `plugin/dsp/LugTables.h`, written by `tools/fit/lugs/make_tables.py`): the same labels, families, stress field, mode solve, pair, decays and slack. Every grid sum is split into a radial and an angular sum (the angular one vanishes unless q = |m_i - m_j| or m_i + m_j), on the prototype's own grid, so the numbers are the prototype's to rounding: checked on Tom 2, 3, 4, 15", 16" and 18" with top, bottom and LUG DETUNE settings, the same frequencies and decays, the energy at each frequency the same (within 0.03 dB) at the stick's mean angle. A solve takes about 13 ms, a model 7 ms (2-core Linux).
- **Port differences:** the tones are chosen once per setting by their largest share where the stick lands (its angle give or take two of its wanders; the prototype chose them at each hit's angle), and each hit shares a slot between them at its angle (at 0.14 rad off the mean the energy at a frequency differs by up to a few dB on the floor tom at full LUG DETUNE); a tone's decay factor comes from the middle head layer (the prototype: each layer).
- **The engine** (`Drum::setLugTones`): each slot's main tone at its pitch, decay and level factors, its extra tones (at most 64) in the old Lug Detune twins' place; the hit shared at its stick angle (Hit Variation's wander, 0.15 rad at 25 %); applied at the next hit. Null (every turn 0): as recorded, bit for bit (41 saved cases, the felt and added drums included).
- **The processor:** the toms' and the snares' lug models made with the kit; a solver thread (every 40 ms) solves a drum when its turns or LUG DETUNE change and posts the tones; the audio thread hands them to the drum. The turns are drum settings `<key>_lug_top_N`, `_lug_bottom_N` (-8 .. 8, whole turns; not host parameters), saved with the session and the kit file. LUG DETUNE on a tom or a snare: its lugs turned by its random pattern times 4 turns at 1 (the old splits and character off there; the other drums keep them).
- **The snares** (Kris, 2026-12-25): the Snare, the Popcorn Snare and the piccolo with 8 lugs a head, the copper snare 10, each on its wires-on model's slots (the main Snare on its shared bank, `docs/FITTING.md` step 8). A snare's wires-off model shares those slots, so both play the same tones (kept while either drum rings); the extra tones are ranked by each slot's larger energy of the two models, so a tone the wires-off model sounds more splits too. The bottom head is the snare-side head.
- **The reso** (Kris, 2026-12-25: tuning a snare's top lugs evenly should raise its pitch and let it ring longer): the model took the fundamental's tones at about 1.05 x for the bottom head's coupled partner (the pair) on every drum, but on most of them that group is a weak overtone, not the reso: its share of the two groups' energy is 0.39 on Tom 1 and 0.45 on Tom 3, 0.02-0.11 on the other toms and 0.01-0.06 on the snares (a snare's reso sits a third to a fifth above its batter). Treating it as the pair moved the louder tone too little and shortened the ring. Now the pair is taken only where that group holds at least 25 % (`kPairShare`): Tom 1 and Tom 3, unchanged. Elsewhere the bottom head's lugs move the fundamental's tones by a fifth (`kResoShare`) of their own (0, 1) move in cents, and their slack and tight terms reach those tones by the same share. Every top lug 2 turns up: +160 cents and the ring 8 % longer (before: +40-73 cents and 16-46 % shorter on the snares; on Tom 4 the ring had fallen to 3.6 s from 4.5, now 4.5). Every bottom lug 2 up: +32 cents, 2 down: -39 cents and about 6 % shorter. Renders `ResoFix_Snare_14in`, `ResoFix_Tom_14in` (not yet heard).
- **A snare's wires and its snare-side head** (the same day): the snare-side lugs set how the wires respond, as Wire Tension does: the wires feel the knob less 0.03 a turn of those lugs' mean (`kResoWire`, `TympanisProcessor::wireNow`; tighter, crisper and shorter; looser, longer), within 0 .. 1, for the Wire Tension of the wires-on model and the main Snare's crossfade. With those lugs at 0 it is the knob alone. Every snare-side lug 2 up: the wires 20 dB down after 148 ms (163 ms as recorded); 2 down: 169 ms.
- **The LUGS page** (`LugsPage`, `docs/UI.md`): as mockup A, in the TUNING rows' place; LUGS  > on the LUG DETUNE row (the toms and the snares).
- **CPU:** the busy kit render with every tom at LUG DETUNE 1 as fast as at 0 (within this box's noise).

## Left to do

1. Kris to try the test version.
2. The C++ port (done 2026-12-25, above): the stress field and mode solve per drum when a lug changes (off the audio thread), the expanded tones into the drum's bank, the state in the session and kit file, the window.
3. Checks: zero turns plays the same bits as now; the CPU bench with every tom at the cap. While the work goes on only build-only Mac builds (test versions); the full checks before the merge.
4. The rest of the drums (the snares done the same day), not the roto-toms.
