# Per-lug tuning (planned, not built)

Each lug of a tom turned on its own, in whole turns, on the top and bottom heads, in place of (or beside) the single LUG DETUNE slider. This branch (`claude/per-lug-tuning`) holds the prototype, the UI mockups' script and this plan. Nothing in the plugin changes yet: the C++ port waits for the mockups' approval, and the work goes in its own pull request after the refit work (#116) is merged.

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
  - **Slack.** Every mode's decay rate rises with its exposure to the head's unevenness, 1 - exp(-x / x0) up to +100 %, x0 set so the fundamental's rate rises 15 % with one lug two turns off (set by ear).
  - **A tension floor.** A lug eases off toward 30 % of its tension (0.7 tanh(t / 0.7) loosening, tanh(t) tightening), so the linear stress model isn't taken past where it holds.
  - Zero turns gives the model back to rounding (frequencies within 3e-14 Hz).
- `intune.py`, `even(model, a, bottom)`: the other direction. Tones within 3 % of a neighbour form groups (split at their gaps until each spans at most 60 cents, 200 above 1.4x the fundamental); each tone is pulled toward its group's centre by a (1: one frequency, no beating), or pushed apart for a < 0 (-1: twice the spread). Levels, phases, decays and images are kept. `bottom=True` pulls the second fundamental group (the bottom head) onto the fundamental too. a = 0 gives the model back exactly.
  - Finding: most of the fundamental's beating is between the two heads; matching them lowered the 13"'s envelope wobble from 3.1 to 1.1 dB.
- `render_perlug.py MODEL OUT.wav SETTINGS.json` and `render_intune.py MODEL OUT.wav`. Settings: `wset10/12/13/16.json` in whole turns (the current unit), `set*.json` in the earlier quarter turns.
- Pitch per turn on the 13" (with the bottom head): 2 turns down -20 cents, 2 up +14, 4 down -41, 8 down -70; the 16" 2 down -21.

## CPU

At the default (every lug at 0) the drum plays the model as it is: no change. Turned lugs add tones, at most 64 a drum (the cap), each an oscillator in the drum's bank; the bench has to stay at least 3x faster than real time with the worst case.

## The UI (mockups, not approved)

`docs/ui/lugs_mockup.py` draws them over the snapshot tool's TUNING page (inputs in the script).

- A **LUGS  >** button at the end of the TUNING page's LUG DETUNE row, right of its reset arrow; it reads **LUGS  <** and is lit while the window is open.
- The window opens below the TUNE and LUG DETUNE rows (both stay in view), over the rows below, which are dimmed; its X closes it.
- In it: the head from above with its lugs where they are on the drum (6 on the 13" at 1, 3, 5, 7, 9 and 11 o'clock seen from the throne), the stick's place toward 6 o'clock; each lug's turns (drag up or down, or the arrows on the one selected: one turn a step); the head shaded tighter (bronze) or slacker (slate); TOP HEAD / BOTTOM HEAD tabs; EVEN (the shown head back to even); PITCH FROM LUGS, the fundamental's change from the lugs.
- An earlier version opened it from a LUGS button in the left column, in the drum's place on the DRUM page; replaced by the Tuning window's button the same day.

Still to decide:
- the turns as numbers on the drawing (A) or in boxes (B);
- how far a lug turns (the prototype went to 8 turns down);
- whether the window replaces the LUG DETUNE slider or sits beside it (for example the slider as an amount of random lug turns).

## Left to do

1. Approval of the mockups and the decisions above.
2. The bottom head's own lugs in the prototype (its turns move the pair from the other side).
3. The C++ port: the stress field and mode solve per drum when a lug changes (off the audio thread), the expanded tones into the drum's bank, the state in the session and kit file, the window.
4. Checks: zero turns plays the same bits as now; the CPU bench with every tom at the cap.
5. Its own pull request, after #116 is merged.
