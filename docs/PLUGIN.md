# Plugin

macOS VST3 + AU instrument (JUCE 7.0.12), universal arm64 + x86_64, macOS 11+. Identity: company DHammers, manufacturer code `Dham`, plugin code `Tymp`, bundle ID `com.dhammers.tympanis` (code and name are working choices).

## The drums (Kris, 2026-11-26)

Fifteen drums: Kick 1 and 2, the **Snare**, the **Popcorn Snare**, Toms 1-6, the Gong Drum and Octobans 1-4.

- **The Snare** has two models behind its **Snares On/Off** switch: wires on is Snare 1's model, wires off Snare 2's, each exactly as before (the same bits; `docs/ENGINE.md`, "Snares on and off"). Its parameter IDs are Snare 1's (`snare1_*`), so a saved session keeps its settings; Snare 2's parameters and rows are gone and its settings are not carried over.
- **The Popcorn Snare** (10", formerly Snare 4; IDs `snare4_*`) has the same switch: wires on is Snare 4's model, wires off a model derived from the Snare's on/off pair (`tools/snares_off.py`; Kris approved its sound, render 46b). Its partials near 1046 Hz ring at most 0.35 s (Kris, 2026-11-30, render 99 B: a clear high note once the wires backed off; `docs/ENGINE.md`, "Stray rings").
- The switch picks the model a new hit plays; a hit that is ringing keeps ringing as it is. Every other setting (tune, lug detune, decay, strike position, size, level, pan, velocity sensitivity) is shared by the two models.
- **The Snare's Size** is its size (Kris, 2026-11-28, mockup 91): **STANDARD**, 14 x 6.5" (the models above; the default) or **PICCOLO**, 14 x 3": Snare 3's model (wires on) and a wires-off model derived from it (`tools/snares_off.py`, with no glide and its fundamental's cluster evened; Kris approved its sound, render 89 C). The plugin plays the wires-on model the same way, and with its stray long rings shortened so every hit rings out on one note (Kris, 2026-11-30, renders 100-102: `docs/ENGINE.md`, "Stray rings"). One main snare or the other, never both: the switch picks the pair a new hit plays, a ringing hit rings on, and only the chosen size rings along with the kit (snare buzz). The Snares switch, Wire Tension and every other setting are shared by the two sizes; Wood Hoops is the Standard's only (the piccolo has die-cast hoops: greyed out at PICCOLO, and it changes nothing there). The Popcorn Snare plays whichever size is chosen (`docs/ENGINE.md`, "Snares on and off").

## Host parameters (163)

Per drum (`<drum>` = `kick1 kick2 snare1 snare4 tom1..tom6 gong octo1..octo4`; `snare1` is the Snare, `snare4` the Popcorn Snare):

| ID | Name | Range | Default |
|---|---|---|---|
| `<drum>_tune` | `<Drum> Tune` | -2 .. +2 semitones | 0 |
| `<drum>_lug_detune` | `<Drum> Lug Detune` | 0 .. 1: an unevenly tuned head (Kris, 2026-11-27; `docs/ENGINE.md`, "Lug Detune's character"). On the toms and snares 1 = 40 % RMS tension error between lugs with the full character; the octobans and the gong drum get half; the bass drums none (greyed out) | 0 |
| `<drum>_decay` | `<Drum> Decay` | 0.25 .. 4 x ring time (highs change less) | 1 |
| `<drum>_strike_pos` | `<Drum> Strike Position` | 0 (centre) .. 0.95 (near the rim); not on the bass drums | 0.35 |
| `<drum>_hit_variation` | `<Drum> Hit Variation` | 0 .. 1, shown 0% .. 100%: where each hit lands, nothing else (Kris, 2026-11-29; the velocity and brightness variation stay as they are). Toward the centre or rim round Strike Position: 0 every hit on it, 25 % N(0, 0.015) of the radius (the hardwired spread it replaces), 100 % about ±0.3" on the 13" (N(0, 0.3" / the head's radius), so the same in inches on every size). Round the head from the lugs: 0 always at the same angle, 25 % as Lug Detune sets it (0.15 rad, up to 0.6 at full Lug Detune), 100 % 0.6 rad; heard only with Lug Detune above 0. The snares and toms, not the bass drums (13). At 25 % the plugin plays bit for bit as before. The editor lights the head where each hit landed | 0.25 (25%) |
| `<kick>_beater_height` | `<Kick> Beater Height` | -2 .. 0 inches, ¼" steps; the bass drums only (Kris, 2026-11-29, render 105): the pedal's beater lowered from where it is (0, the default, exactly as before). It lands straight above the head's centre, 4.6" up at 0, 2.6" at -2: the engine's strike radius follows (`kickStrikeScale`, `Drum::setKickStrike`), a subtle change (Kick 1's 80-200 Hz about 2.5 dB down at -2", Kick 2's under 1 dB); the hit-to-hit brightness variation stays | 0 |
| `<drum>_size` | `<Drum> Size` | the shell's depth, inches: -4 .. +2 in 1" steps (the floor toms -6 .. 0); plays on Toms 1-4 and the floor toms (greyed out on the others). Not the Snare's (below) | the depth as drawn |
| `snare1_size` | `Snare Size` | Standard (14 x 6.5") / Piccolo (14 x 3"): the Snare's size (Kris, 2026-11-28; above). The same ID as the inches it replaced, so the count stays 140; a session saved with inches (6.5 .. 8.5) opens at Standard, as it sounded | Standard |
| `<drum>_shell` | `<Drum> Shell Resonance` | 0 (off) .. 1 (full): the maple shell ringing in its own bending modes, driven by the drum (Kris, 2026-11-28, render 68, mockup 69; `docs/ENGINE.md`, "Shell resonance"). At 0.5 the shell is about 9 dB under a tom's or snare's own hit, far less on the octobans (-16), the bass drums (-23) and the gong drum (-24); 1 is 6 dB more. It adds level (Kris: let it get louder): at 0.5 the toms and snares are 1-3 dB louder, peaks up to +3.5 dB; eight hot tom rows come down with it (below). Follows Size on the drums where Size plays. Off by default: exactly as before (Kris, 2026-11-28) | 0 (off) |
| `<drum>_level` | `<Drum> Level` | -inf (bottom, -60) .. +6 dB | 0 dB |
| `<drum>_pan` | `<Drum> Pan` | -1 (left) .. +1 (right), as the player hears it: both channels at any pan, the far one 4 dB down at hard pan, 0.4 ms later, high-cut to 6 kHz (power kept, 0 dB each in the centre) | the drum's place in the kit (below) |
| `<drum>_snares` | `<Drum> Snares` | On / Off: which model a new hit plays, wires on or off; the Snare and the Popcorn Snare only | On |
| `<drum>_wire_tension` | `<Drum> Snare Wire Tension` | 0 (tight) .. 1 (loose): the strainer backed off, the drum rings longer and the wires back off the head, the drum moving toward its wires-off sound (Kris, 2026-11-30, render 93 b); the wires-on model only (`docs/ENGINE.md`, "Snare wire tension"); the Snare and the Popcorn Snare only (Kris, 2026-11-26) | 0 (tight: as recorded) |
| `snare1_hoops` | `Snare Wood Hoops` | Die-cast (default) / Wood: the Snare's hoops (Kris, 2026-11-28, render 79 D). Wood: its cross stick strikes maple (`docs/ENGINE.md`, "The Snare's wood hoops"), at about its die-cast loudness; head and rim shot as before; the drawings follow it (`docs/UI.md`). The Snare only | Die-cast |
| `<drum>_rim_by_vel` | `<Drum> Rim Shots by Velocity` | Off / On (Kris, 2026-11-29): for a single-zone pad, a head note at velocity 120 .. 127 plays the drum's rim shot instead, at the same velocity; below 120 the head as played. The cut-off reads the note's velocity; Velocity Sensitivity then shapes the hit as any other. The drums with a rim shot only (8: the Snare, the Popcorn Snare, Toms 1-4, the floor toms) | Off |
| `<drum>_vel_sens` | `<Drum> Velocity Sensitivity` | 0 .. 1, shown 0% .. 100%. The velocity the drum plays is vf + s (v - vf), v the note's velocity / 127, vf = 100/127 (as Cymbalis). 100%: the model's full velocity response; lower narrows the dynamics toward velocity 100; 0%: every hit plays as velocity 100 | 1 (100%) |

Kit: `snare_buzz` Snare Buzz 0 .. 1 (0.5): drives the engine's buzz 0 .. 1.1 (`kBuzzScale`), so the default is the engine's 0.55 (Kris, 2026-11-29, render 102 D: "too much at default, and over emphasized on Kicks"; 0 .. 2 from 2026-11-28, render 99 E, and 0 .. 1 before that), with the wires' tone on; a snare whose Snares switch is off rings along very low (2026-11-29, render 103) (`docs/ENGINE.md`, "The wires' tone"); `main_volume` Main Volume -inf .. +6 dB (0 dB), on the summed stereo output.

Decisions (Kris, 2026-11-24): decay, strike position, size, tune and lug detune exposed per drum; independent level and pan per drum; main volume on the 2-channel sum; individual outputs later. Velocity Sensitivity per drum (Kris, 2026-11-24), as Cymbalis's. The kicks have no strike position: their beater position is fixed (as sampled) and the engine ignores it. Re-strike damping, hit-to-hit variation and the blend between velocity layers (`docs/ENGINE.md`, "Blending between velocity layers"; Kris, 2026-11-27) are hardwired; glide amount, click and noise mix, velocity range (24 dB) and tube length are not exposed.

Strike position applies to head hits and rim shots (the stick's head contact), not side sticks. Tune, decay and size (depth) act live on ringing drums; strike position from the next hit. Level and pan ramp over each rendered piece (no zipper noise). A snare's sympathetic head ring and wire buzz follow that snare's level and pan; the coupling itself uses the unfaded kit, as in a room.

Catalog sizes: kicks 22", the Snare 14", the Popcorn Snare 10" (Kris, 2026-11-24), toms 10/12/13/14", floor toms 16 x 16" and 18 x 16", gong drum 22", octobans 6". Every head plays at its catalog size: Size no longer scales the head (Kris, 2026-11-25).

The floor toms are named Floor Tom 1 (16") and Floor Tom 2 (18") (Kris, 2026-11-27; were Tom 5 and Tom 6). Their IDs stay `tom5` and `tom6` (parameters `tom5_*`, `tom6_*`, rows `tom5`, `tom5_rim`, ...), so sessions, automation and MIDI maps saved before keep working; hosts show the new names.

Size is the shell's depth (Kris, 2026-11-25), on Toms 1-4: 10, 9, 10 and 11" by default (as drawn; Tom 1 is 10" x 10", Kris, 2026-11-25), 4" shallower to 2" deeper in 1" steps (`kDepthDownIn`, `kDepthUpIn` in `KitMap.h`). The floor toms too (Kris, 2026-11-28), shallower only: 16" down to 10" (`depthDownIn`, `depthUpIn`), the same depth ratio as a rack tom at its shallowest (down to 12" they barely changed: the model goes by the ratio). At 10" Floor Tom 1's fundamental rises 95.3 -> 97.9 Hz (+0.47 st) and Floor Tom 2's 81.1 -> 83.7 Hz (+0.55 st), and their ring 1-2 s after a hard hit is 5-7 dB down (Tom 3 at 6": +0.63 st, -7.7 dB). At the default depth the toms sound as modelled. The other drums keep their Size parameter (their drawn depth, same range), greyed out in the editor; it changes nothing. The Snare's Size is its STANDARD / PICCOLO switch instead (Kris, 2026-11-28). The sound of depth is in `docs/ENGINE.md`; the drawings follow it (`docs/UI.md`).

## MIDI map (session state, not parameters)

A MIDI channel per drum (default 10 for every drum) and one note per row, saved with the session (Kris, 2026-11-26). Every articulation is its own row; rows of one drum play its one shared bank. Note-offs are ignored (drums ring on).

- **Channels**: the MIDI CHANNEL box on SETTINGS sets every drum's channel at once (it overrides their own); on the DRUM page it sets the drum shown, only (outlined in bronze when that differs from the channel set for all). The other pages have no channel box. A session from before the drums' own channels puts every drum on its saved channel.
- **Notes**: a note on a channel belongs to at most one row, so two drums on different channels may share a note. Giving a row a note, or moving a drum onto a channel, sets any other row with that note on that channel to none (the drum moved keeps its notes); when the channel is set for every drum at once, or a saved state or map file has rows sharing a note on a channel, the first row in row order keeps it.
- **MIDI learn** takes the next note-on on the learning drum's channel.

### MIDI maps

The SETTINGS page's MIDI MAP (mockups approved 2026-11-26) shows every row's note in a grid (drums down, HEAD / RIM SHOT / SIDE STICK across; each note box opens the same menu as the DRUM page's), the map's name in the PRESET box ("General MIDI", or a file's name; " *" once it differs from what was loaded or saved) and SAVE AS... A map is a JSON text file holding the notes, the channel set for all and each drum's channel:

```
{ "format": "Tympanis MIDI map", "version": 1, "channel": 10,
  "drum_channels": { "kick1": 10, "snare1": 2, ... },
  "notes": { "kick1": 36, "snare1": 38, "snare1_rim": 40, "snare1_side": 37, ..., "tom1_rim": null } }
```

Maps are saved and loaded wherever Kris chooses, with the Mac's own save and open dialogs (no fixed folder, as Cymbalis's tuning files); the dialogs start in the folder last used (Documents the first time). The PRESET list: GENERAL MIDI (every note to its default, every drum on channel 10), the recent maps (up to 8, newest first; a moved or deleted file drops off) and LOAD... The recent maps and the last folder are kept in Tympanis's settings file (`~/Library/Application Support/DHammers/Tympanis/Tympanis.settings` on a Mac). A file that is not a Tympanis map is refused and changes nothing. The session saves the map's name, its file and the map as loaded or saved (for the " *").

| Row | Default note | Row | Default note |
|---|---|---|---|
| Kick 1 | 36 | Tom 1 / rim shot | 50 / 72 |
| Kick 2 | 35 | Tom 2 / rim shot | 48 / 73 |
| Snare / rim shot / side stick | 38 / 40 / 37 | Tom 3 / rim shot | 47 / 74 |
| Popcorn Snare / rim shot / side stick | 30 / 31 / 32 | Tom 4 / rim shot | 45 / 75 |
| Gong Drum | 64 | Floor Tom 1 / rim shot | 43 / 76 |
| Octoban 1..4 | 60..63 | Floor Tom 2 / rim shot | 41 / 77 |

The Snare's and the Popcorn Snare's rows play whichever model their Snares switch picks. Notes 24..29 (Snare 2's and Snare 3's rows) play nothing now; a saved session's notes for those rows are ignored.

The default notes follow **General MIDI** (Kris, 2026-11-24, for now): GM's notes where GM has the sound (kicks 36/35, snare 38, side stick 37, toms 50/48/47/45/43/41; the Snare's rim shot on GM's electric snare, 40, as most GM-compatible drum maps). The rows GM has no sound for sit below GM's range (24..32) and on GM's bongo/conga notes (60..64: gong drum, octobans) and whistle/guiro/claves/wood-block notes (72..77: tom rim shots), away from its cymbals; a GM drum part that uses those percussion notes plays these drums. The editor sets the channels (MIDI CHANNEL box: SETTINGS for every drum, DRUM page for one) and each row's note (the DRUM page's MIDI NOTE boxes and the SETTINGS grid: drag, pick from the list, NONE, RESET DEFAULT or MIDI LEARN: the next note-on on the drum's channel goes to the row and plays it).

## Editor

Four pages in Cymbalis's look (docs/UI.md): DRUM, KIT, TUNING and SETTINGS. The page, the selected drum, the shells' finish (British Racing Green, Antique Maple, Brown Fade or Violet Shade, chosen on SETTINGS: a look, not a sound) and the editor's size are saved with the session (not parameters).

## Output

**Stereo image** (Kris, 2026-11-27, renders 55-59). Each drum's default Pan is where it sits from the player's seat at the Snare: measured on the KIT page's layout (the sideways share of each drum's direction), then set by ear (`kDefaultPans` in `KitMap.h`):

| Drum | Pan | Drum | Pan |
|---|---|---|---|
| Octobans 1-4 | L 74, L 70, L 66, L 62 | Snare | C |
| Popcorn Snare | L 68 | Tom 3 / Tom 4 | R 10 / R 39 |
| Tom 1 / Tom 2 | L 44 / L 19 | Floor Tom 1 / 2 | R 58 / R 64 |
| Kick 1 / Kick 2 | L 15 / R 15 | Gong Drum | R 67 |

Panned drums reach both channels, as a player's two ears hear them, never one channel alone (`Kit::setDrumImage`, `docs/ENGINE.md`): the far channel is 4 dB down at hard pan, 0.4 ms later and high-cut to 6 kHz, each in proportion to the pan; a centred drum is as before. No parameter (Kris). Sessions saved before keep their pans (saved as set); a new instance or RESET ALL uses these (Level, Pan and Strike Position are not on the TUNING page since 2026-11-28, so RESET DRUM leaves them). Not in the plugin for now (on the to-do): a room's early reflections, reflections off the other drums, the toms ringing in sympathy.

Stereo out (mono out: (L + R) / 2). Under Main Volume a fixed gain of 0.4 (Kris, 2026-11-24: about Cymbalis's loudness; it was 0.2). At 0 dB level, centre pan, full-velocity head hits peak around -8 dBFS and measure -20 to -30 LUFS momentary (Cymbalis's Nova Ride, a full bow hit: -25); a kick and snare groove at velocity 100 measures -26.5 LUFS integrated (Cymbalis's ride pattern at velocity 100: -28.5).

Four tom rim shots peaked far above everything else (Tom 3's at -1.4 dBFS before the raise), so they have fixed level trims (`kRowTrims` in `KitMap.h`, applied in the engine to everything those strikes make): Tom 2 rim -5.5 dB, Tom 3 rim -8.0, Floor Tom 1 rim -3.5 (-2.5 until its pan moved to R 58, 2026-11-27), Floor Tom 2 rim -4.0 (-3.5 until the louder snare buzz, 2026-11-28: it reached -3.01 dBFS). Shell Resonance makes the toms louder (Kris, 2026-11-28: let it get louder, the hot rows come down), so eight rows have extra trims that follow it (`kShellTrims`, `rowTrimDb()` in `KitMap.h`): nothing with the shell off (exactly as before), at 0.5 each row's worst of 32 velocity-127 hits at or under -3 dBFS (rounded down to 0.5 dB), in proportion between and twice at 1: Tom 1 rim -3.0, Tom 2 -1.5, Tom 2 rim -2.5, Tom 3 rim -3.0, Tom 4 rim -1.0, Floor Tom 1 rim -3.0, Floor Tom 2 -2.0, Floor Tom 2 rim -4.0 (at 0.5). A trim applies from the next strike. At 1 some heads peak higher (Tom 1's -1.4 dBFS), as with Level up. Worst of 32 (the host check takes 4), several rims had crept over -3 dBFS since the pans and the layer blend (Tom 1-3 and the floor toms' rims at -1.6 to -2.4): not changed here. The four octobans are trimmed 4 dB the same way (Kris, 2026-11-27), so their Level at 0 dB, the default, is 4 dB under their level before and has room to come up (+4 dB plays them as before). With them no velocity-127 hit peaks above -3 dBFS (host check); a rim-shot roll on those toms and a busy groove with rim shots peak at -3.1 dBFS. Individual outputs come later.

## Open decisions (Kris)

- Individual outputs (later)
- Plugin code and final name

## Checks (`tympanis_hosttest checks`, run in CI)

The baked kit loads; 163 parameters, none for the kicks' strike position; Beater Height on the bass drums only (-2 .. 0", default 0), at 0 the kick plays as before and 2" lower it changes subtly; the Snares switch on the Snare and the Popcorn Snare only (default on), no Snare 2 or 3 parameters, Snares Off plays the wires-off model, and flipping the switch leaves a ringing hit ringing (within 1 dB: only the snares' ring along with it drops); Snare Wire Tension on the same two drums only (default tight, 0), loose rings longer with the snares on (the tail 0.2 .. 1 s up more than 3 dB) and leaves the snares-off model as it is; every row plays on its default note; another channel plays nothing; host block sizes 1..4096 give the same level in every 100 ms window; saved state restores parameters, channel and notes (including a row set to none); a note moved to another row, and a saved state with a shared note; level (-inf silences the drum), pan (hard left: right silent, +3 dB left), main volume; Size is the shell's depth (Tom 3: 10", 6 .. 12" in 1" steps; Tom 1: 10"; Octoban 4: 23.5"; the Popcorn Snare: 5"), a shallower Tom 3 rings higher and a deeper lower; the Snare's Size (a switch, Standard by default, "Standard" / "Piccolo"): every Snare row at Piccolo plays the piccolo, with the snares off its wires-off model, Wood Hoops changes nothing there, its Wire Tension loose rings longer, switching sizes leaves a ringing hit ringing (within 0.5 dB), the snare buzz follows the chosen size, and a session saved with the Snare's depth in inches opens at Standard; decay lengthens the ring, strike near the rim is brighter; the tail falls silent (below -94 dBFS after 29 s; after 39 s with Shell Resonance at 0.5: Floor Tom 2 rings longer); Shell Resonance on all 15 drums (0 .. 1, off by default), every row's trim as before when off, changing every kind of drum, 0 bit for bit as without it (engine), 0.5 puts Tom 3's shell about 9 dB under the drum and Kick 1's far lower, its ring ends (exact zeros once the drum has); headroom (every row's velocity-127 hit peaks below -3 dBFS, the Snare's at Piccolo too, and with every Shell Resonance at 0.5); velocity sensitivity (default 100%; at 0% velocities 1 and 127 play the same, as velocity 100; 50% narrows 127 vs 40; per drum; the editor sees the velocity played); the editor's hits (one event per strike, row and velocity; a full FIFO drops, never blocks); MIDI learn (the next note on the channel, other channels ignored); the MIDI map: every drum on 10 as General MIDI, a drum on its own channel plays there only, two drums on different channels share a note, moving a drum onto a channel its notes win, setting the channel for all overrides every drum's (the first row keeps a shared note), MIDI learn on the drum's channel, each drum's channel and the map's name restored, an older session puts every drum on its saved channel, a map file saved and loaded back the same, a file that is not a map refused; the editor's page, drum and size restored; the SETTINGS page and the finish restored, a session with no finish saved opens green, page and finish clamped, the editor opens with the saved finish on every page and choosing one sets it; on the KIT page playing a drum selects it, on the DRUM page it does not; Snare Wood Hoops on the Snare only (die-cast by default), changing its cross stick at its die-cast loudness and nothing else; the editor opens at the saved size and adds no parameters (163); Rim Shots by Velocity on the 8 drums with a rim shot (off by default): on, the Snare's head note at 120 and 127 plays exactly its rim shot at that velocity (the RIM SHOT row's hit event), 119 the head, the cut-off before Velocity Sensitivity, off as before; Hit Variation on the 13 snares and toms (default 25%): at 0 every Tom 3 hit lands on its Strike Position at one angle, at 25 % the spread as before, at 100 % the radius's spread 3.08 x 25 %'s (0.3" on the 13") and the angle's 0.6 rad, the level unchanged.
