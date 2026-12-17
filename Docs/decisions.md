# Electry — decision log

Directions chosen by ear, recorded per the A–Z listening-test convention in
the repository's `CLAUDE.md`. A choice made by ear is recorded as made by ear,
never written up as though a measurement had settled it.

## 2026-12-16 — 3.11.0's pick place, held share and push come back (D)

Decided by ear. 3.12.0's stroke (2026-12-14, Set 5 `D`, kept in `E`) failed
two of `Electry.StratPerformer`'s checks: a released low E note at the 3rd
fret fell 12.0 dB in its first 20 ms (at least 13; 3.11.0 read 14.3), and a
run of dead strokes no longer carried anything of one stroke into the next
(adjacent correlation -0.06 against 0.10 to 0.95; 3.11.0 read 0.25).
Bisecting 3.12.0 put the first on the pick place and the second on the held
share and push.

Two clips, non-blind, 48 kHz 24-bit mono, through `StratPerformer` with
default controls (amp off): ten low E notes at frets 3 to 8, each held 0.4 s
and let go for 0.2 s, neck pickup, whole-file RMS matched to `-20 dBFS`
(trims `A -10.54`, `B -9.09`, `C -8.62`, `D -7.62 dB`); and 32 dead
downstrokes on an E5 shape at 100 BPM, bridge pickup, matched to `-25 dBFS`
(`A -14.59`, `B -14.23`, `C -14.40`, `D -14.32 dB`).

- `A`: 3.12.0's stroke (mean `130 mm`, `118` to `137 mm` across the strings,
  `heldShare = 0.72`, `pushRatio = 1.35`).
- `B`: `A` with 3.11.0's place (mean `109 mm`, `89` to `121 mm`, the fit).
- `C`: `A` with 3.11.0's `heldShare = 0.50` and `pushRatio = 1.75`.
- `D`: `B` and `C`.
- **The owner chose `D`.** The two checks read 14.5 dB and 0.26 with it and
  pass at their original limits, which the follow-up to 3.12.0 had moved to
  11.5 dB and to palm-muted runs only; both are back. `D` keeps 3.12.0's
  `40 mg` tip, `fleshBlend` and pick shaping (Set 5 `C`). It moved the open
  strings' tuning and the jack's level, so `restPitch` and the amp's input
  were measured again: those are measurements, not part of the choice.

## 2026-12-14 — Telecaster '64 bridge spec, wound-string wrap loss, crisp pick & 470 pF cable (1: C, 2: B, 3: B, 5: E, 6: A)

Decided: calibrating Electry's T-style and S-style DI models against the owner's
licensed Kontakt DI captures (*Session Guitarist – Electric Vintage* '58
Telecaster, *Session Guitarist – Electric Mint* '60 Stratocaster, and *Shreddage
3.5 Stratus FREE* Stratocaster, rendered dry at 48 kHz; no commercial sample
data or library state is committed).

**Pass 1 (Sets 1–4, 48 kHz 24-bit mono PCM WAVs, non-blind):**

- **Set 1 — Telecaster bridge pickup & tone circuit** (`phrase-tele`, bridge,
  whole-file RMS matched to `-20.00 dBFS`, both Tone 100% and Tone 50%):
  - `A`: shipping 3.11.0 (`'52` 3.80 H, 120 pF, `0.05 µF` tone cap, `bridgeDb = +2.2 dB`).
  - `B`: Pure Vintage `'58` spec (`6.72 kΩ, 3.17 H, 124 pF, 0.022 µF`, `bridgeDb = +1.4 dB`).
  - `C`: Pure Vintage `'64` spec (`6.60 kΩ, 2.68 H, 120 pF, 0.022 µF`, `bridgeDb = +0.7 dB`).
  - **The owner chose `C`** (`Bridge − Neck` 4–7 kHz error moved from `-6.86` to
    `-0.82 dB` combined with Set 2/3, and Tone 50% RMSE vs Electric Vintage
    improved from `1.56` to `0.96 dB`).
- **Set 2 — Wound-string high-frequency `wrapLoss`** (`phrase-wound`, whole-file
  RMS matched to `-23.01 dBFS` Strat / `-22.28 dBFS` Tele):
  - `A`: shipping `wrapLoss = {71.0, 88.0, 50.0}` dB/s at 2.8 kHz.
  - `B`: `{45.0, 58.0, 30.0}` dB/s at 2.8 kHz, re-pinned to the three DI guitars'
    `2.8–4.2 kHz` decay rates (`4.2 kHz` E2/A2/D3 median moved from `162.1` to
    `115.2 dB/s`; Strat Bridge 4–7 kHz gap vs Mint moved from `-6.53` to `-0.26 dB`).
  - **The owner chose `B`.**
- **Set 3 — Low-register `130 Hz` provisional broad mode** (`phrase-low-sustain`,
  G2/A2/C3/D3/F3 held 2.1 s, neck pickup, matched on first 250 ms post-onset to
  `-18.00 dBFS` so sustain differences remain audible):
  - `A`: shipping `broadRoot = 0.0387298` (`1.50e-3 s/kg`) beside Fleischer's
    three measured modes.
  - `B`: Fleischer's three measured modes only (`broadRoot = 0.0`), restoring
    natural G2/A2/C3/D3 fundamental decay (`4.1/5.0/7.8/4.7` → `3.0/3.7/5.8/3.3 dB/s`
    vs EV `2.9/3.3/4.3/2.9` and Mint `2.9/4.0/4.4/3.2 dB/s`).
  - **The owner chose `B`.**

**Pass 2 (Sets 5–6, `phrase-tele`, 48 kHz 24-bit mono PCM WAVs, whole-file RMS matched to `-20.00 dBFS` Tele / `-20.32..-20.38 dBFS` Strat, non-blind):**

- **Set 5 — Fundamental tone, cable/EQ & pick physics:**
  - `A`: shipping 3.11.0; `B`: Pass 1 winners (`1:C, 2:B, 3:B`).
  - `C`: `B` with `300 pF` studio cable, post-circuit `bodyWarmth`/`topSmooth`
    removed, crisp pick slip (`fleshBlend = 0.16`, `40 mg` tip, `5 kHz` HP,
    `12.5 kHz` cap, `0.22/0.15/0.20` scrape/click).
  - `D`: `C` + `pickMetres = 130 mm`, `pickLine = {-12,-9,2,5,7,7} mm`,
    `heldShare = 0.72`, `pushRatio = 1.35` (strengthens `<250 Hz` fundamental
    body without boosting `0.5–2 kHz`).
  - `E`: `D` with standard `470 pF` cable, `9.5 kHz` pick cap, and `0.19/0.13/0.17`
    scrape/click depths.
  - **The owner chose `E`** (every band from 60 Hz to 10 kHz within `-2.00` to
    `+2.92 dB` of Electric Vintage).
- **Set 6 — Natural imperfections, fret landings & finger noise:**
  - `A`: Set 5 `E` (`playerNoise = 0`, `lookahead = off`, shipping lift/crown settings).
  - `B`: `A` + zero-hum `playerNoise = 0.45`, `lookahead = on`, gentler releases.
  - `C`: `B` + boosted `shiftNewtons`/`slideNewtons`/`releaseBrushNewtons`/`landingShare`
    and `0.85x` fret-crown clearance.
  - **The owner chose `A`** ("set 6 - B and C sound like wah wah, i do not like
    them, stay with A"), rejecting Set 6 B and C and leaving `playerNoise`,
    `lookahead`, release damping, and fret-crown clearance untouched.

## 2026-12-10 — the strings feel the whole measured neck and body (B)

Decided: how much of the guitar's wood the strings should feel at the frets,
after the owner asked for the wooden body and neck to be modelled so that
they improve the whole sound and not only a microphone's ("make sure that
the model we do will only positively impact the overall sounds").

- A: the shipping 3.3.0 engine (`089deef`). The neck yields in one resonance
  at 423 Hz and one broad one at 130 Hz, alike under every fret and string.
- B: the three modes Fleischer measured on a Stratocaster (190, 235 and
  432 Hz), each with its shape along the frets and its twist across the
  strings, beside the broad 130 Hz mode (`StratBody`).
- C: only the 432 Hz mode with its measured shape in place of A's 423 Hz,
  without the 190 and 235 Hz modes: A's amount of neck loss, moved onto the
  frets where the measured guitar has it.

Material: four phrases, each letter the same MIDI at 48 kHz through
`StratPerformer`: the D string's frets 2 to 7 left to ring, open G, C and D
chords held 4 s (default amp and cabinet), one A4 on a dead and on a live
fret with a short phrase, and the README's first demo phrase (default amp
and cabinet). No trim between letters: the strokes are identical and how
long notes ring is what was judged; one gain per phrase for its three
letters. Whole-file RMS of B against A: -1.0, -1.1, +0.3 and -0.7 dB. Not
blind. B and C were heard before each open string's rest pitch and the
amp's input level were set again for them (B read up to 0.6 cents flat and
reached the amp 0.6 dB lower).

**The owner chose B** on the decision card. The modes, their shapes and
their strengths are the published measurement's, not the ear's; the choice
licenses shipping one measured guitar's dead and live frets over the earlier
neck that was fitted to recorded notes, with the broad mode and the strings'
losses not fitted again beside them (README, Known gaps). It does not
license moving a mode, a shape or a strength by ear.

## 2026-12-10 — the string mic stands over the middle pickup (C)

Decided: where the microphone over the strings stands, which the owner asked
for ("a signal of the strings as sensed or recorded by a mic acoustically, not
from the coils"). The physics fixes how a string radiates, not where a
recording engineer puts the microphone.

- A: the shipping 3.3.0 engine, pickups through the amp and cabinet, no
  string mic.
- B: A with the string mic 8 cm above the strings over the 20th fret, where
  the neck meets the body, centred across them.
- C: A with it 8 cm above the strings over the middle pickup, centred across
  them. B and C also came as the microphone alone.

Material: `Docs/audio/midi/more/01-full-range.mid` (each open string, a run up
the high E, vibrato, a full E chord), default Strat with the amp and cabinet on
at their defaults, 48 kHz, 256-sample blocks, through `StratPerformer` and its
limiter; the microphone 6 dB under A's RMS. Every file trimmed to A's whole-file
RMS (A −5.1, B −5.3, C −5.7, B alone −3.6, C alone −4.7 dB, a common −5.1 dB
of it keeping the loudest peak under 0 dBFS).

**The owner chose C** ("C is closest, but i think we should first model the
wood body and neck"). The choice places the microphone; the radiation is the
model's. The body and the neck do not radiate into it yet (README, Known
gaps), and the owner asked for them to be modelled in their own work, for the
whole guitar's sound and not for the microphone alone. The letters were heard
on 3.3.0, before the neck and body (3.4.0, above); the microphone ships over
them in 3.5.0.

## 2026-11-24 — the Strat's coils lose 1.0 MΩ, and the Telecaster's pickups are its own (B)

Decided: whether each Strat coil's loss is re-pinned from 220 kΩ to the
1.0 MΩ of Zollner's measured Strat-72, which brightens every position by 2
to 3 dB from 4 to 7 kHz against the state the Strat's other parts were
fitted in, and whether 2.11.0's Telecaster pickups ship with it
([research](research/strat-and-tele-differences-2026-11-24.md)).

- A: the shipping 2.10.0 engine (`0c6be66`).
- B: 2.11.0 (`d2a55fa`). On the Strat only the coils' loss differs. On the
  Telecaster the coils' losses, the neck coil's capacitance, cover and
  place, both sensitivities and the bridge coil's slant differ at once: a
  preview of measured changes, not a choice between candidates.

Material: one phrase written for it (two strummed open chords, a lick on
the plain strings, a riff on the wound ones), 10.6 s, every knob at 10,
48 kHz, block 256, through `StratPerformer`; Strat bridge, bridge and middle
and neck, Telecaster bridge, both and neck. Each B trimmed to its A's
whole-file RMS (Strat −0.29, −0.20 and −0.21 dB; Tele −2.36, −0.45 and
+1.62 dB), and 2.11.0's two guitars again untrimmed, side by side.

**The owner chose B** ("go with candidate, push to main") once the set was
delivered. The loss itself is the bench measurement's, not the ear's; the
choice licenses shipping it over the earlier fits to recorded Strats, which
have not been run again. It does not license moving any pickup value by ear.

## 2026-11-23 — Artifacts: a nut ring, a loose part, and no two events alike (B, by the standing rule)

Decided: whether the Artifacts knob gains more kinds of hardware noise and
draws each event's character afresh, as the owner asked ("increase number of
artifact types and ensure two (even of the same type) do not sound the
same").

- A: the shipping 2.7.0 path: bridge-hardware ring, fret contact and saddle
  rattle, each identical from one identical stroke to the next.
- B: A plus the string behind the nut ringing at its own length, a loose body
  part chattering once the body's motion exceeds its play, and a per-event
  draw of each part's window, clearance, pitch, damping, level and noise
  colour from the seeded stream.

Material: the same hard E3 four times, two hard open-E strums and one soft
E4, through the engine
alone, 48 kHz, block 256, Artifacts at 60%, whole-file RMS matched to
−26 dBFS (A +11.23 dB, B +11.28 dB). Across the four identical strokes the
artifact component's spectral centroid spread from 2127 to 2698 Hz in A and
from 1543 to 3266 Hz in B.

**B ships by the owner's standing rule that the candidate wins unless the
owner says otherwise; the owner has not yet listened.** The nut lengths, the
loose part's play, pitch and damping and every spread are conventions and
estimates, and the new parts' levels (about 30 to 34 dB under the signal at
60%) were set by ear. Nothing here was measured on a guitar.

## 2026-11-09 — the Strat's force grows with velocity to the power 1.275 (between A and B)

Decided: how the Strat's picking force grows with MIDI velocity. The attack's
pitch glide, which grows with the square of the force and survives a sample
library's level normalisation, was read on the owner's libraries (details in
the [validation](validation/strat-velocity-and-bleed-2026-11-09.md)). Over
F ∝ 0.05 + 0.95 (v/127)^p, Clean El Guitar's downstrokes fit p = 1.89 (1.48
to 2.44), its upstrokes 1.01 (0.69 to 1.35), both together 1.57 (1.28 to
1.91); the '62 Reissue's levels, through its amp, span what p = 1 gives, a
lower bound. Which a player's velocity follows, nothing measured says.

- A: the shipping linear law, p = 1, 3.0 N at velocity 127.
- B: p = 1.55, the pooled fit.
- C: p = 1.9, the downstrokes alone.

Every letter kept the ordinary stroke (velocity 77) at its measured 1.88 N.
Material: single notes at velocity 20, 45, 77, 105 and 127 on the open low E,
A3 on the G string and A4 on the high E, an accented riff on the A string and
an E major strum at 35 and 120, neck pickup, 48 kHz, whole-file RMS matched
(B −1.46 dB, C −2.53 dB). The key was kept apart until the choice.

**The owner chose halfway between A and B by ear** ("between A/B (half)"):
p = 1.275, so 3.40 N at velocity 127, velocity 20 2.0 dB softer and 127
1.1 dB louder than A. The exponent is halfway between two measured
candidates and lies inside the upstrokes' interval and at the pooled fit's
lower edge; it was chosen by ear, not fitted. A velocity-layered recording of
a Strat played direct would replace it.

The same set showed a 2.5 to 8 Hz swell on every note, which the owner
heard as tremolo. That was a bug (the 0 Hz bleed of 2.4.1 ringing), measured
and fixed, not part of this choice.

## 2026-11-07 — in tune together, and a fretting hand that never repeats (owner)

The owner's decisions, not listening tests: "we need perfect tuning, i can
still hear mistuning in the demos"; "subtle, realistic artifacts (each must
be generated/synthesized and they need to have almost infinite variety)";
"finger noises, fret noises, finger moving noise, subtle variation in string
ring"; "small variation how far from a fret player presses it".

Measured in 2.0.2, single notes played in tune, but a chord did not: its
fretting fingers' stretch tilted the floating plate forward and sagged every
string 1 to 6.5 cents flat, the low E most (an F barre), and a bend sagged
the others further. On its own each open string also read sharp at an
ordinary stroke (velocity 77, the fundamental over 0.4 to 0.8 s): the low E
+1.9 cents, the A +1.1, the D +1.1, the G +2.3, the B +1.4 and the high E
+0.6, from the stroke's stretch and the bridge's and neck's pull on the loop.

2.1.0 sets the guitar up as a player who wants it in tune would:

- A stabilizer holds the plate at rest against the strings
  (`StratBridge`); the arm still moves it both ways, and a press or a bend
  retunes only its own string. The same fretting stretch now sharpens its
  string 5 % (high E) to 22 % (low E) more, which the intonation fit takes
  up: saddles back 0.3 to 1.3 mm, nut forward 1.4 to 5.4 mm, every fret and
  every note of an F barre within 0.56 cents (`testIntonation`).
- Each string sits flat at rest by what it read at the ordinary stroke
  (`StratEngine::restPitch`), as a tuner leaves it, so every open string at
  velocity 77 reads within 0.05 cents over 0.4 to 0.8 s (the test holds it
  to 0.3). Fretted notes at that stroke read within 0.35 cents of their
  pitch at frets 5 and 12, but for the G at the 12th (-1.5) and the high E
  at the 5th (-1.8) in that window, where their neighbouring windows read
  +1.4 and +0.4: the loop's couplings, not the setup, which one peg per
  string cannot take out.

And the fretting hand varies from note to note, from a seeded generator, so
a render repeats exactly and no two of its notes are alike; the first stroke
after a reset is as the controls put it:

- where each finger lands behind its fret: a third of the way to the next
  fret at the median, by a factor of exp(0.25 z), within 0.15 to 0.6.
  Voiced, at the owner's request. It moves where the flesh touches and rubs
  the string, not the pitch;
- how fast it lands, so how loud its tick is: the fitted speed times
  exp(0.71 z), from the 6.2 dB spread of the recorded ticks
  (IDMT-SMT-Guitar dataset 2's fret runs, 120 gaps), a bound from above
  taken whole;
- how it lifts at a release: its time and its flesh evenly in log across
  10 to 30 ms and 1 to 4 kg/s, the ranges that fit the recorded releases
  within 0.7 and 0.4 dB of the best. Drawing inside the fit is voiced;
- how hard it presses as it glides along a string or slides: at the
  landings' spread. Voiced: no recording isolates a rub's level.

Not done: fret buzz is not modelled. The ticks and glides exist only with
Fretting Lookahead on, as the hand needs to reach a note before its pick;
the factory rigs ship with it off, and the owner was asked whether to turn
it on.

A preview, not a choice: A is 2.0.2 (f6da382), B the tuning alone, C the
tuning and the hand, on F-Bb-C-F barre chords left to ring, a single-note
line with the lookahead on and the Alabama-style riff with it on, whole-file
RMS matched to -20 dBFS (chords -15.2, -15.4 and -15.4 dB; line -12.7 dB
each; riff -14.8, -15.0 and -15.0 dB). On the chords' F barre A's notes
settle 3 to 5 cents flat, B's and C's within a cent; on the line the ticks
spread 3.1 dB in A and B and 7.2 dB in C. By the owner's standing rule C
ships unless the owner objects.

## 2026-11-07 — the guitar is set up in tune (owner)

The owner's decision, not a listening test: "double check and fix tuning".
Measured on single notes (cents of the settled fundamental, 0.6–1.6 s, against
equal temperament), 2.0.1 played its open strings within about a cent and its
fretted notes sharp by the fretting finger's stretch: the low E 13–18 cents,
the G 11–15, the A 8, the B 7–8, the D and high E 4–6. 2.0.2 sets each
saddle back (0.3–1.0 mm) and compensates the nut (1.4–4.4 mm), fitted to that
stretch over frets 1–21 (`StratEngine::intonation`), and its fretted notes
settle within −0.8 to +2.4 cents of the tempered pitch at velocities 40, 90
and 127, the open strings at +0.3 to +1.5. The recorded Strat the stretch was
fitted to played its fretted notes sharp the same way; the owner chose a
guitar in tune over that recording's setup.

A preview, not a choice between candidates: A is 2.0.1, B is 2.0.2, on the
same Alabama-style riff and ringing chords as the twin set below, whole-file
RMS matched to −20 dBFS (riff −15.1 and −15.0 dB, ring −11.6 and −11.7 dB).
By the owner's standing rule B ships unless the owner objects.

## 2026-11-07 — the pickup hears less of the swing along the top (B, pending)

Decided: whether the Strat's coils hear 0.15 of each string's swing along the
top, fitted to the recorded Strat over every partial to 6.5 kHz, instead of
the 0.2 fitted to its fundamentals alone. The owner heard a chorus-like
waver from the second plane on; against the 78 recorded notes the model's
upper partials beat about twice as deep as the recording's, and fast (1.3e-3
of the partial's frequency, 4–6 Hz high up), where the recording's beat at no
common rate. The fit and its numbers sit beside the code in
`Source/DSP/StratEngine.cpp`.

- A: 2.0.0 (5f62f22).
- B: 2.0.1, the share at 0.15.

Material: the owner's Alabama-style riff (vibrato on channel pressure, kept
out of the repository), middle + neck pickups, and an open G strummed and
left to ring followed by a D picked with the fingers; 48 kHz, whole-file RMS
matched to −20 dBFS (riff −15.1 dB each, ring −11.6 dB each), with the riff
also through the clean amp. On the ringing chord the 1.5–10 Hz waver at
2.5–6 kHz is 1.78 dB in A and 1.53 dB in B; below 1 kHz they are the same.

The share was settled by measurement; the set is a preview of it, and by the
owner's standing rule the candidate ships unless the owner objects. A share
falling as one pole above 1 kHz fitted the recording slightly closer but was
not shipped: it uncovers the poles plane's top octave, which then decays
1.5 dB apart at 44.1 and 192 kHz, and the engine's rate check rejects that.
It also takes the top plane's 10–16 kHz away, which carries most of the high
E's top octave at 0.3 s (17 dB of it in the check's light, fast pluck).

## 2026-11-07 — the mod wheel lays the palm on the strings (owner)

The owner's decision, not a listening test: the mod wheel is the picking
hand's palm, from off at the bottom to Palm mute's own press at the top
(its resistance grows as the wheel's square, a playing law, not a
measurement), so a riff can open and close the mute as it goes. The
fretting hand's vibrato, the wheel's job before, moves to channel pressure.
The Palm mute keyswitch is unchanged and still mutes on its own.

## 2026-11-06 — the finger lets go as fast as the pick (F2)

Decided by ear: the finger-plucked intro of the Alabama demo sounded
chorus-like to the owner from the finger round on (bisected by ear: the
engine after the slides round was clean, after the finger round not; the
amplifier's delay and room, the string's two swing lengths and the fretted
notes' sharpness each switched off changed nothing). Of the finger round's
two changes, the owner heard F2, the finger leaving the string as fast as
the medium pick, as better than F0 (shipping, 1.5 times as slowly) and F1
(at the pick's place). The measured fit preferred 1.5 (0.8 dB against
1.25 to 2 within 1.6 dB of the recording's octave cells); this is the
owner's choice by ear, not a measurement. The owner then heard the finger
tone as too much body and too soft an attack; B of a second pair, the finger
20 mm further from the bridge than the pick instead of 40 (the near edge of
the places within 1.6 dB of the recording's cells), is kept under the
owner's standing rule that a candidate wins unless the owner says otherwise.

## 2026-11-06 — the palm presses unevenly (B)

Decided: whether each stroke under Palm mute presses the palm a little
harder or lighter around the Palm control, a standard deviation of 0.15 of
the pressure, as the spread of 177 muted lick notes of IDMT-SMT-Guitar's
Stratocaster gives (the reading sits beside the code in
`Source/DSP/StratPerformer.cpp`). Its draws come from their own sequence.

- A: the branch before the change (44d0103), one pressure for every stroke.
- B: the branch with it.

Material: the original Alabama-style riff, its verse palm-muted, middle and
neck pickups, 48 kHz, whole-file RMS matched to −20 dBFS (A −15.7 dB,
B −15.7 dB).

**B is kept under the owner's standing rule that a candidate wins unless the
owner says otherwise**; no one has listened yet. The spread includes
whatever else differs between muted notes, so it bounds the palm's own
scatter from above; it licenses nothing about where the palm lies.

## 2026-11-06 — the strumming hand's uneven pace (B)

Decided: whether a Strat strum after the first from rest crosses its strings
at an uneven pace, each gap off the pace control with a log standard
deviation of 0.29, as IDMT-SMT-Guitar's annotated chord strums give (the
reading sits beside the code in `Source/DSP/StratPerformer.cpp`). The pace
draws come from their own sequence, so the strokes' force and place are
those of A.

- A: the branch before the change (9820fcc), at an even pace.
- B: the branch with it.

Material: the original Alabama-style riff, middle and neck pickups, 48 kHz,
whole-file RMS matched to −20 dBFS (A −15.7 dB, B −15.7 dB).

**B is kept under the owner's standing rule that a candidate wins unless the
owner says otherwise**; no one has listened yet. It licenses only the
measured spread. Both guitars' strokes also end faster than they start (the
last third's gaps 0.82 and 0.88 of the stroke's mean, the first third's
1.07 and 1.05), too near the spread's own error to be modelled.

## 2026-11-06 — the finger behind the fret (B)

Decided: whether a fretted Strat string loses 1.17 times its string loss
from the first fret on, the fretting finger taking what crosses the fret,
while the open strings keep theirs. The factor is the median of what the
78 notes of IDMT-SMT-Guitar's Stratocaster, recorded direct, give against
the model rendered note for note (the reading sits beside the code in
`Source/DSP/StratString.cpp`); the open strings already matched.

- A: the branch before the change (675086e).
- B: the branch with it.

Material: the original Alabama-style riff, middle and neck pickups, 48 kHz,
whole-file RMS matched to −20 dBFS (A −15.9 dB, B −15.7 dB).

**B is kept under the owner's standing rule that a candidate wins unless the
owner says otherwise**; no one has listened yet. It licenses only the
measured factor; above 2 kHz B now decays slightly faster than the
recording, which a fit by band would have to answer, not this factor.

## 2026-11-06 — the Strat plucked with the fingers (B)

Decided: whether the Strat performer gains a latched finger-plucking key
(B1), whose stroke lands 40 mm further from the bridge than the pick's and
leaves the string 1.5 times as slowly as the medium pick at the same force,
as 173 notes of IDMT-SMT-Guitar's Stratocaster's licks played both ways
give (the reading sits beside the code in `Source/DSP/StratPerformer.cpp`).
G1 to A1 take the pick back. Nothing changes for a player who never presses
B1.

While looking for it, three other readings were made and changed nothing:
the same session's muted licks put the palm nearer 30 mm from the saddle
than the 20 mm its muted takes fit (the two disagree, so the fit stays);
the chord strums' annotated string-to-string times were too coarse to set a
strum pace; and the residue after a release sits within a few dB of the
recording's noise.

- A: the branch before the change (d825841), which ignores B1.
- B: the branch with it.

Material: the original Alabama-style riff, its intro arpeggios now under B1
(plucked by the pick in A), the verse and lick with the pick, middle and neck
pickups, 48 kHz, whole-file RMS matched to −20 dBFS (A −15.1 dB, B −15.9 dB).

**B is kept under the owner's standing rule that a candidate wins unless the
owner says otherwise**; no one has listened yet. It licenses nothing beyond
the measured place and release.

## 2026-11-06 — the Strat's slides take as long as a hand's (B)

Decided: whether the Strat performer's slide, voiced at 20 ms plus 30 ms a
fret, should take 8 ms plus 43 ms a fret, the line through
IDMT-SMT-Guitar's Stratocaster's 19 picked slides of 1 to 7 frets (read
and rendered the same way; beside the code in
`Source/DSP/StratPerformer.cpp`).

- A: the branch before the change (36172ad).
- B: the branch with it.

Material: the original Alabama-style riff of the vibrato entry, its lick now
with a two-fret and a five-fret slide, middle and neck pickups, 48 kHz,
whole-file RMS matched to −20 dBFS (both −15.1 dB).

**B is kept under the owner's standing rule that a candidate wins unless the
owner says otherwise**; no one has listened yet. It licenses nothing beyond
the measured line.

## 2026-11-06 — the fretting hand's vibrato starts from the note, and wavers (B)

Decided: whether the Strat performer's mod-wheel vibrato, which rocked every
string up from its note at a fixed 5.5 Hz on one running phase, should start
each fretted note from the note 68 ms after the pick and draw each cycle's
length and depth afresh, as IDMT-SMT-Guitar's Stratocaster's 18 long
vibrato notes do (their spreads, measured with pYIN, sit beside the code in
`Source/DSP/StratPerformer.cpp`). Rate, depth range and the up-from-the-note
shape stay as they were: the recording confirms them.

- A: the branch before the change (6652b6d).
- B: the branch with it.

Material: an original country-rock riff in the Sweet Home Alabama manner
(D, C and G arpeggios, palm-muted verse, a lick with a held bend and vibrato,
a ringing D with vibrato), middle and neck pickups, 48 kHz, whole-file RMS
matched to −20 dBFS (both −15.3 dB); amped copies through Electry's clean
amp beside them.

**B is kept under the owner's standing rule that a candidate wins unless the
owner says otherwise**; no one has listened yet. It licenses nothing beyond
the measured spreads.

## 2026-11-06 — the finger's ticks and rubs with the lookahead (B)

Decided: whether the Strat performer's optional 50 ms lookahead, which lets
the fretting finger glide to and press each fret before the pick, should
sound as rendered. Its levels were fitted to IDMT-SMT-Guitar's Strat fret
runs and sit beside the code in `Source/DSP/StratPerformer.cpp` and
`Source/DSP/StratString.cpp`; the lookahead stays off by default.

- A: the performer without the lookahead.
- B: the same with it on.

Material: a 20-note line over the three wound strings, neck pickup, 48 kHz,
whole-file RMS matched to −20 dBFS (both trimmed −10.5 dB).

**B is kept under the owner's standing rule that a candidate wins unless the
owner says otherwise**; no one has listened yet. It licenses nothing beyond
the measured levels.

## 2026-11-05 — keep the strings' second plane of swing (B)

Decided: whether each Strat string swings along the top as well as toward
the poles, the in-plane swing reflecting as a string 0.66 mm shorter and
heard by the pickup at 0.2 of the other, so every partial beats as a pair
a fraction of a hertz apart. Both numbers, fitted to the recorded Strat's
partial envelopes, sit beside the code in `Source/DSP/StratString.cpp` and
`Source/DSP/StratEngine.cpp`.

- A: the branch before the change (03185be).
- B: the branch with it (11175ce).

Material: the owner's tab benchmark (Sweet Home Alabama intro, verse and
chorus with its mutes, kept out of the repository), neck pickup, 48 kHz,
whole-file RMS matched to −20 dBFS (A −22.6 dB, B −23.7 dB). The difference
between them is 17.4 dB under the signal, mostly in ringing notes and
chords. The two numbers were settled by measurement; the pair was a preview
of them.

**The owner chose B by ear**, and asked for the model to keep being compared
to the recordings. It confirms keeping the second plane as measured. It does
not license moving the shortening or the heard share by ear.

## 2026-11-05 — keep the single coil's flux law (B)

Decided: whether the Strat engine's coils read the string through the flux
law of a measured SSL-5 single coil at the string's distance from the poles
at each instant, instead of at its resting gap, with 0.15 of the swing
crossing the coil. The law and the share, fitted to the recorded Strat's
partials where a linear neck coil is deaf, sit beside the code in
`Source/DSP/StratEngine.cpp`.

- A: the branch before the change (c91e14e).
- B: the branch with it (c410d65).

Material: new hard picking for the purpose (open low E, A and D rung out, a
single-note riff, open-E strums down and up, four notes at the 12th fret),
neck pickup, 48 kHz, whole-file RMS matched to −20 dBFS (both −21.3 dB). The
difference between them is 21.6 dB under the signal, mostly in the attacks.
The share was settled by measurement; the pair was a preview of it.

**The owner chose B by ear.** It confirms keeping the flux law as measured.
It does not license moving the share by ear: a different share needs a
better measurement of how much of a stroke crosses the coil.

## 2026-11-05 — keep the Strat rebuild's measured attack and top (B)

Decided: whether the 2.0 Stratocaster engine keeps one pass of attack and
tonal-balance changes, each fitted to recorded Strat DI (IDMT-SMT-Guitar
dataset 1, neck pickup) and the owner's '62 Reissue library: plain strings'
pole-zero loss, the seventh-order fret-end read, A and D stiffness, the
two-stage pick release and the pick's compliant push before it slips. The
numbers behind each sit beside the code in `Source/DSP/StratString.*` and
`Source/DSP/StratPerformer.cpp`.

- A: the branch before the pass (4828fa6).
- B: the branch after it (094a05c).

Material: the owner's Sweet Home Alabama-style intro, verse and chorus
benchmark (kept out of the repository), middle and neck pickups, 48 kHz,
whole-file RMS matched to −20 dBFS (A −20.5 dB, B −21.0 dB). B against A:
2–4 dB less under 160 Hz, about 2 dB more at 250–800 Hz, 3–5 dB less above
5 kHz. This was a labelled before/after, not a blind test.

**The owner chose B by ear.** It confirms keeping the pass as measured. It
does not license moving any of its constants by ear, and it leaves open the
measured 6–8 kHz gap (the reference 11–15 dB brighter early, possibly pick
noise) and the pick speed the push needs on the light strings.

## 2026-10-20 — key-up tails no longer reserve their strings (B)

Decided: whether a single note may re-fret a string whose previous note has
only a key-up release tail. The owner reported open strings sounding like a
different, hollow instrument from fretted notes. Isolated open notes measured
smooth against their fret-1 neighbours (within about 1 dB and 3% centroid,
compared with IDMT-SMT-Guitar dataset 1 recordings); the contrast came from
string choice. A chromatic E2–E3 run put G#2 on E1 fret 16 and C#3 on B1
fret 14 beside open A and D, notes about 7 dB hotter with half the centroid.

- A: shipping 1.2.7, where a key-up tail reserved its string until retirement.
- B: a plain key-up legacy tail is free; unused-first, then lowest fret, now
  keeps a line at frets 0–4. Held keys, sustain-pedal notes, pending repicks,
  MPE bindings and Hammer/Slide continuation keep their priority.

Material: chromatic E2–E3–E2 eighths at 120 bpm, then an E-minor pentatonic
line, default controls, FX off, whole-file RMS matched (A +21.2 dB, B +23.4 dB).
Median note-to-note centroid jump over the run: A 507 cents, B 52 cents.

**The owner chose B by ear.** It licenses the 1.2.8 allocation change and the
updated allocation tests. It amends the 2026-10-16 unused-strings rule only for
key-up tails. It does not settle the separate measured gap that real open
strings keep their upper partials about 6 dB/s longer than fret 1, which
Electry does not model.

## 2026-10-19 — known-Neck body gap and differential cooling

Continue under the standing autonomous instruction without inventing a listener
vote. A new source-only mask and actual released-engine comparison cover all
46 original E/A chromatic notes from the documented Neck-pickup Guitar-TECHS
P2 recording. Primary H2/H1 and H3/H1 paired errors are +12.786/+19.607dB;
matched H1 is −3.045dB. All four existing-control contexts, all qualified
denominators and every unqualified row remain in the
[comparison](research/p2-known-neck-body-2026-10-19.md). Mid-pick contexts
help some notes but do not identify a reference hand position or justify a
new default. The local room is http://127.0.0.1:8741/room/.

A separately frozen post-hoc derivation shows faster relative H2/H3 cooling
in the recorded finite intervals. Retain the strong envelope curvature and
unknown acoustic-age offset: these are not intrinsic modal T60 measurements.
Independent source, model, PCM, arithmetic and room checks pass. Correct the
dataset attribution to its five listed creators and actual record DOI while
preserving prior frozen records.

The [material-loss study](research/wound-loss-hypothesis-2026-10-19.md)
finds a positive fixed-open effective model, with all 115 H1–H3 predictions
dissipative. Nineteen negative per-cell diagnostic decompositions do not
invalidate that model; they show it cannot exactly represent every legacy
voiced target with two positive loss coordinates. Material identification
and a causal production implementation remain unqualified. No source gain,
EQ, per-fret material fit, default, threshold or authenticity claim follows.
Published 1.2.6 and the established note-change/repick implementation remain
unchanged.

## 2026-10-18 — correct documented pickup settings before a new source law

Continue autonomous evaluation with all candidates retained and no invented
listener vote. The primary Guitar-TECHS paper specifies P3 Both/max controls;
supersede earlier selector-unknown caveats without rewriting frozen audio or
numeric evidence. Testing those documented controls across all four original
phrases reduces H1-share error .611749 → .420666, with further separately
declared stock-hardware contexts. Substantial body error remains, F5 overshoots,
and both admitted upper-band slopes worsen in every changed context. Keep
the corrected context as evidence, not a global default or DSP improvement.
The [full comparison](research/p3-documented-settings-2026-10-18.md) and
[four-phrase room](http://127.0.0.1:8729/) retain every setting and regression.

A separate [physical-field study](research/static-field-early-body-2026-10-18.md)
tests complete stiff static equilibrium with instantaneous and finite force
unloading through production magnetics/electronics. All original/hook controls
reproduce exactly, and independent force/work/measurement checks pass. The
early-body result is mixed: some HB ratios improve, SC near-bridge ratios
worsen, and matched fundamental/body power generally falls. Neither lossless
field qualifies a new source, attack, repick, fret change or upper sustain.
Preserve the C1 pulse terminology correction and both frozen protocols.

Published1.2.6, Source, defaults, source pins and test thresholds stay unchanged.
No source gain, control-position fit, EQ or authenticity percentage is licensed.

## 2026-10-18 — upper-loss ablation improves tails but worsens upper level

Under the standing autonomous-evaluation instruction, retain `95e5c1b` as
research only. A separate diagnostic classifies its exact ultrasonic-floor
maximum as surviving pre-decimator baseband signal, strongly dependent on
the contact-noise path. Output-decimator folding, FIR arithmetic and estimated
low-partial window leakage do not explain that maximum. The failed source cap is
still recorded; this does not prove physical correctness or all-engine alias
freedom, and no fixture or threshold is changed.

After that diagnosis, the prospectively frozen comparison uses all sixty
dry plucks at each of two fixed public pick settings. Every new shipping A
raw file and recomputed baseline observation reproduces its prior freeze
exactly. All 130 prequalified upper prefixes remain admitted and pass the
unchanged observability checks. Most 1.5–4 kHz slopes improve and all sixteen
paired Strat 4–8 kHz slopes improve, but the Les Paul 1.5–4 kHz level becomes
too strong in 215 of 216 windows at each pick setting. Lower body and
H1/H2/H3 barely change. Do not promote slower decay as a universal tone fix
or fit an intermediate damping factor to conceal this tradeoff.

The [whole-score report](research/upper-loss-ablation-2026-10-18.md) retains
every regression and the control/hardware uncertainty. The local room is
`http://127.0.0.1:8728/`, with a separate key; no user vote is claimed.
Published `6c83ff4` remains unchanged. All 25 original Engine failures remain;
the prospective performance plan is preserved without rendering after the
tone rejection. Source/readout weighting and loss need separate physical
qualification. The [modal decay audit](research/upper-modal-decay-2026-10-18.md)
and [force/contact work balance](research/force-contact-work-balance-2026-10-18.md)
provide bounded diagnostics, not a new playable source or authenticity claim.

## 2026-10-18 — separate lower body, control setup and failed source hypotheses

Continue under the user's autonomous-evaluation instruction without claiming
a new listener vote. Keep published `6c83ff4` unchanged at this checkpoint.
In the new two-player, thirty-pluck-per-player dry comparison, Bridge H1/H2
are deficient at Pick Position .18 while absolute H3 is much closer. Changing
only the existing control to fixed .5 reduces H1 error from about −8 dB to
−1.4/−1.2 dB. This is a control-identifiability result, not an inferred hand
position or a promoted global default. Every selector hypothesis remains
disclosed, including Both/Neck H3 regressions. A/B copies are in the local
room `http://127.0.0.1:8727/`, with a separate mechanism key.

Reject standalone common-time pickup `875f58b`: correct steady observation
does not qualify its forced-startup boost. Actual seam-history followup
`2f34c9c` removes that boost and restores behavior rails, but worsens SG Both
body and upper sustain and retains one evaluation pin. Reject upper-loss
prototype `95e5c1b`: C++17/Fx/Refret pass, but one unchanged ultrasonic-floor
guard fails in addition to source pins. No gain, threshold or fixture repair,
default change, or full-corpus promotion is licensed by these results.

Keep original source masks and numeric slopes frozen. A separate stricter
observability audit admits thirty/twenty-seven complete Bridge prefixes at
1.5–4 kHz and eight Strat prefixes at 4–8 kHz for future candidates; no prefix
is shortened to pass. Real narrowband trough/recovery is confirmed, but
conditional multi-component fits identify neither a physical polarization
split nor a new detune/sign. Ringing repicks remain part of the evidence.

See [dry-tone measurements](research/dry-guitar-tone-baseline-2026-10-18.md),
[state/source qualification](research/string-field-initialization-2026-10-18.md),
[control audit](research/tone-identifiability-2026-10-18.md) and
[reference provenance](research/premium-reference-coverage-2026-10-18.md).

## 2026-10-18 — low-partial body and upper-band sustain

Under the user's continued autonomous-selection instruction, select source
`46f4a49127c53e148ef83f88000e1495f8e2a068` against shipping `3df6a10` for 1.2.6.
This is an engineering selection, not a new listener vote. A standard Bessel
release matches the old source's unit area and mean latency; a bounded
fresh-string loss correction changes upper curvature between the existing
anchors while preserving age and hand increments. Complete outgoing filter
banks and owned physical coordinates protect small picked fret transitions,
queued changes and interrupted slides/hammers. Ordinary stopped repicks use
the existing Contact clock for finite stop opening.

Keep Palm's established opening at actual arrival with its qualified Bessel
tone. Finite Palm opening removed an old returning unmute packet, but failed
the unchanged processed-body rail. Reject geometry and source-order attempts
that fail other checks, and the legacy projection rollback that breaks fresh
Palm contrast. Retain the existing large-jump choke; adding its full-bank fade
did not consistently improve the two worst witnesses. These residual packets
are documented limitations, not newly validated guitar body.

Across all 24 frozen dry-reference body windows, H1-share error improves in
23 and H2/H1 and H3/H1 errors each improve in 22. Five of six admitted upper
band slopes move closer. The late Palm window, ordinary F2 upper slope,
remaining Sire body gap and every rapid-play increase remain visible. No
recording-derived EQ, output makeup, new fitted transition time or relaxed
behavioral threshold is used. Complete-source tone centers are independently
refreshed with their old margins and a separate old peak ceiling.

See the [research](research/tone-body-2026-10-18.md),
[validation](validation/tone-body-2026-10-18.md) and frozen room
`http://127.0.0.1:8726/`. Earlier rooms remain intact. Merge is authorized only
after all required CI and review feedback are green.

## 2026-10-18 — reduce fixed-tap handoff coloration

Under the user's continued autonomous-selection instruction, select the C2
two-tap candidate B `7d29d0e7be7f2e2afb7f5b8b4bb35285671fe8bd` against current
shipping A `d5fc768412b0d6441f34a70c4e98658e0d1bf5b4`. This is an engineering
selection, not a new listener vote. Minimum-degree C1 velocity shoulders join
the old cubic's maximum speed to rest, producing C2 endpoints and joins. Unit
total weight derives a shoulder width of one third of Contact, without a new
fitted timing constant. The duration and both fixed read positions remain.

The ideal frozen-response cancellation deficit integrates 7.6% lower, while
the midpoint notch remains. The tested quintic `c6dae72` achieves 15.8% but
raises peak fade speed 25% and changes upper-spectrum energy more in rapid
playing. Select the more conservative curve under the user's attack-quality
priority; real-DI attacks, descending phrases, rapid controls and existing
state tests remain separate evidence. Neither curve is a global transient
improvement or switched-network passivity proof. Reject the three-tap
Bernstein alternative analytically: relieving the first notch creates deeper
holes at other partials and increases average broadband loss. Do not boost
feedback gain to normalize a cancellation zero.

Fresh-note and same-pitch controls show persistent color differences outside
the handoff. Pickup and string construction materially change the comparison:
the SG bridge control is close where the Sire phrase pairing is not. This
does not license a global fundamental boost, source-specific EQ, or changed
default pickup/build. See the [research](research/refret-coloration-2026-10-18.md),
[dry color analysis](research/dry-guitar-color-2026-10-18.md) and
[validation](validation/refret-coloration-2026-10-18.md). The new room is
`http://127.0.0.1:8725/`; the quintic room at 8724 and all earlier rooms remain frozen.

## 2026-10-18 — select fixed-tap picked fret handoffs

The user explicitly requested an autonomous fix for the ordinary picked
fret-change glide, real dry guitar comparisons and a main merge after green
checks. Select candidate B `634fd33` against unchanged A `49f42e3`: stationary
old/new feedback reads replace the moving read head on the small changes that
previously used the bend follower. Reuse the existing Contact duration, retain
the ringing/filter/pickup state and finish an interrupted mixture before
moving to the latest destination. This is an engineering selection under the
user's autonomy instruction, not a new listener vote or fitted fret-contact
constant.

Both endpoints follow continuous wheel/MPE/vibrato through the existing
smoother, with unclamped coordinates for correct returns from pitch limits.
Classify same-clock replacements from the original sounding source. A queued
pick keeps its entire future wrist in a descriptor until physical contact,
including same-pitch MPE owner changes. These corrections supersede the first
`60f7bec` candidate; its room and evidence remain frozen separately.

Keep the original large-jump choke and instantaneous retuning. Removing that
choke increased a level-matched large-hop step by about 5.7 dB; it is not part
of the selected correction. Four performance controls, including the octave
changes and rapid same-note repicks, remain byte-identical. The real-DI room
adds two genuine monophonic descents to the two frozen ascending excerpts;
source selection preceded candidate audio. All fourteen attacks retain their
registered timing, shared A/B crop and whole-file gain protocol. Hardware,
force and remaining comb-coloration limits stay explicit.

The final room is `http://127.0.0.1:8723/`; the earlier candidate remains at
`http://127.0.0.1:8722/`. The mechanism keys are separate. See
the [validation and limits](validation/refret-handoff-2026-10-18.md) and
[portable source receipt](research/refret-reference-selection-2026-10-18.json).

## 2026-10-18 — select the note-lifetime correction; retain real DI references

The user asked to prioritize changing notes, repeated notes and the same
physical string, under the standing instruction to choose candidates
autonomously. Select the corrected note-lifetime candidate: an older end in
A → B → A must not stop the returning A. Explicitly masked duplicate MIDI
identities retain their established broadcast-end behavior. This is a
reproduced correctness correction, not a claimed listener vote or fitted
realism coefficient.

The working room at `http://127.0.0.1:8721/` contains six matched performance
probes, two actual dry Guitar-TECHS same-string phrases and seven real
ordinary/Palm note excerpts. Reference is recorded guitar; A is unchanged
main `aab8bca`; B is the identified corrected engine. Original phrase timing,
a single development-derived latency offset, fixed A/B crops and one
whole-file RMS gain per take remain explicit. Hardware and player force are
not matched. Source and final build hashes are in the manifests; the
[source-selection receipt](research/performance-reference-selection-2026-10-18.json)
is committed without reference audio.

Most controls are intentionally unchanged: at the ownership checkpoint,
five performance probes and all real-reference A/B model renders are exactly
identical; the stale-end probe differs. Do not call these controls new acoustic
realism gains. The real phrases instead expose an unresolved generic pitch
follower on ordinary picked fret changes. An abrupt read jump and a temporary
Contact-duration ramp correct its pitch lag but introduce a large
phase-dependent transient in the repeat. Withhold those incomplete state
handoffs; the user's candidate preference does not waive engineering concerns.
The earlier decay-mapping trial also remains unselected after its unchanged
Palm rail failure.

The stricter lifetime check revealed six unbalanced demo scores. End every
logical owner and independently validate the score, including stolen strings
and appended takes. One blues lead previously leaked a held E4 for about
0.78 seconds past its intended release. Correct that score's lifetime rather
than preserving its erroneous tail. Details, evidence and limits are in the
[performance validation](validation/performance-realism-2026-10-18.md).

## 2026-10-17 — candidate direction for the realism investigation

The four original comparisons used A = unchanged `45e9a81` and B = isolated
research source `2ef0e1b`: published XL wound-string mass, dry and through the
Modern amp, followed by the stretched-modal fitter, dry and amplified. The
mass audition used the named light reference, not a measured heavy set.
Identical performance, seed, rate and buffer size were matched by one
whole-file RMS gain per take; exact trims and source hashes remain in
`build-realism-review/listen/`. The key was separate from the listening page.

The user answered “B”, then instructed: “continue on your own, without my
interference, always take candidate.” Record B as the selected direction for
both original mechanisms, without inventing a per-pair description. For this
Electry investigation, subsequent candidate choices may proceed autonomously;
another subjective confirmation is not required. Numerical tuning, stability,
continuity and runtime failures still require diagnosis and correction. This
does not authorize a merge, release or publication.

Published reference mass is promoted to the development default. Only the
three whole-source spectral snapshot centers made stale by that change are
refreshed; their tolerances and separate physical/pickup rails remain intact.
The heavier mass morph retains the existing geometric-similarity assumption,
now anchored to the named light construction. The selected modal fitter is
also the development default after test diagnosis and exact cache optimization;
its worst-mode improvement, median/CPU tradeoffs and remaining topology limits
are explicit. Engineering validation and the objective legato/idle-refit
corrections are recorded in the
[follow-up validation](validation/realism-followup-2026-10-17.md).

## 2026-10-16 — promote the combined realism candidate B

The comparison used A = unchanged upstream `18e0d467` and B = the combined
eight-correction DSP at `90501de` (final source, tests and audition tools at
`3fd0100`). Pairs 01–08 isolated each correction; 09 and 09-amp combined them
in dry and amplified performances. Every pair used identical events, controls,
sample rate, block size and random seed, with whole-file RMS matching and a
shared peak-headroom reduction where needed. The WAVs and separate key remain
working listening artefacts rather than new repository audio assets.

After receiving the comparisons, the user chose: “take candidate B and push to
main”. Decision: promote all eight corrections together: live-palm pick attacks,
live-palm finger stops, open-string repick continuity, sympathetic bass material
loss, shared played-open and idle sustain targets, common-time unequal-coil
pickup geometry, consistent idle neck-pickup sensitivity, and fundamental
sustain preservation when old-string loss targets are infeasible.

This records the user's selection without inventing a comparative listening
description or treating preference as a physical measurement. It licenses the
tested combined candidate on `main`, with its existing constants; it does not
license further tuning or the deferred dispersion, pickup-circuit, reciprocal
idle-coupling or magnetic back-action proposals.

## 2026-08-29 — measure ringing repicks before adding another mechanism

The new plectrum-contact search converged on the same passive reciprocal
two-port already pinned by the engine tests. The source audit also found that
the existing evaluation had already tried that topology against public rapid
repetitions: it is structurally sound, but public six-string performances do
not identify contact depth, duration, force or pre-contact phase. Repeating the
same proxy with another conventional-guitar corpus would add player, pickup and
stroke confounds rather than an eight-string coefficient.

Decision: make phase-conditioned same-string repicking the first measurement
target, but make no sound-changing commit from the public data. The minimum
falsification session uses one fixed exact-eight rig, open E1/E2, one hard force
and 64 independent stroke pairs per string. Four cue-phase groups each balance
eight Down and eight Up second strokes before measured-phase rebinning; exactly
three TRAIN and two untouched HOLDOUT performance clusters stay on the same
rig. A fixed felt fixture damps the seven non-target strings. Synchronized,
latency-calibrated sensors rather than the DI attack own contact time and phase,
and all phase/onset/SNR rules are frozen before decode.

If the real phase-conditioned response first clears within-cell repeatability
on both strings and directions in every TRAIN cluster, derive only one
default-off normalized adjoint gather/scatter contact on TRAIN. Freeze that
candidate before decoding either HOLDOUT exactly once for real-effect
replication and promotion. Its delay-line Euclidean norm cannot grow, but that
does not prove whole-engine passivity; its dimensionless amount must have
explicit sample-rate-independent total or rate semantics. Do not reuse the
current whole-loop retention as a local coefficient. Additional forces,
strings and rigs follow only after this smallest gate is informative.

Keep pickup-magnet back-action second. Its minimum experiment is a static
two-axis first-mode stiffness correction with zero per-sample cost, but every
nonzero stiffness must come from the target pickup/string geometry; published
specimen values are arithmetic fixtures only. Keep full energy-stable FDTD as
an offline oracle rather than replacing the current low-CPU runtime. This is a
research-priority decision, not a listening verdict or a claim of captured-rig
parity.

## 2026-08-28 — promote force-decoupled exact pick release

In the sealed, whole-file-RMS-matched comparison the hidden mapping was A =
the former shipping force-coupled approximate release makeup and B = the
force-decoupled exact-digital-pole path. The user reported: “B is better.” This
is listening feedback, not a physical measurement.

Decision: promote B as the shipping default. MIDI velocity remains the player
force axis; Pick Hardness changes plectrum contact and release spectrum without
also multiplying displacement, and the implemented one-pole is normalised by
its exact digital magnitude at the live picked fundamental. Keep
`ELECTRY_DECOUPLED_PICK_RELEASE=OFF` only as the explicit legacy comparator.
The preference selects this correction but does not establish that every
reported metal/rock articulation or muddiness defect is solved.

## 2026-08-28 — promote the measured body path

In the sealed, whole-file-RMS-matched follow-up the hidden mapping was A = the
legacy shipping four-mode construction path and B = the three-mode measured
candidate. The user reported: “build: B is a bit cleaner”; “metal: B but close
to tie”; “rock: close to tie”; “blues B”; and “overall: close to tie but B
slightly better with less body.” This is listening feedback, not a material
measurement.

Decision: promote B as the shipping baseline. Keep the unsupported Size, Shape
and Construction axes neutral and retain A only as an explicit legacy
comparator. A post-verdict level-matched audit found no broad low-mid deficit:
the genre renders were effectively flat by broad band, while Build 0.8 was
about 0.5 dB lower below 160 Hz and the changed Build anchors shed 2-3 dB of
2-5 kHz coloration. Treat “less body” as a description of the preferred sound,
not a request to restore it. Leave the direct-body gain unchanged; revisit it
only if listening identifies too little body as a defect.

## 2026-08-28 — retain the body-candidate direction, but widen its range

In the body/build listening pass the user found little meaningful difference
on Blues or the Guitar Build comparison, preferred B slightly on Metal and
Rock, and then preferred the openly labelled candidate folder overall. Both
versions were still described as muddy and insufficiently concrete,
pronounced and well articulated; the Guitar Build range was explicitly too
narrow. This is listening feedback, not a material measurement.

Decision: retain the candidate's preferred sonic direction, but do not promote
the superseded candidate formulation. Its transfer of three Ray mode ratios to
unrelated Paté poles and its inferred termination loss fail the physical-evidence
gate. Rebuild the experiment from Ray's three paired pickup-observed modes,
keep unsupported Shape/Construction/Size laws inactive, and return a new
level-matched comparison whose Build span and metal/rock articulation answer
the reported weaknesses.

## 2026-08-27 — prefer the analytic release direction, after bass correction

In the sealed analytic-release comparison the user reported: “A has more bass
but apart from that B sounds a bit better.” The hidden mapping was A = the
shipping release initial condition and B = the analytic release candidate.
Decision: keep B as the preferred direction, but do not enable that candidate
as-is. First restore the missing low-frequency weight and re-run the objective
stability, tuning and level rails; any remaining audible calibration must be
returned as a new level-matched blind comparison. This is a by-ear selection,
not a measurement-derived claim.

## 2026-08-27 — retain the shipping parametric cabinet

In the sealed measured-cabinet comparison the user reported: “prefer A.” The
hidden mapping was A = the shipping six-biquad cabinet and B = the measured-IR
candidate. Decision: retain the shipping cabinet and leave the measured-IR
candidate disabled. Do not spend the next sound-design pass recalibrating or
promoting the rejected candidate. This is a by-ear selection. The candidate,
its option and its vendored IR prefix were removed on 2026-10-31, at the
owner's request that the repository hold no recordings.

One informal by-ear observation is now recorded: the user described the
finite-contact Palm renders as “squishy” and short of body. It is product
feedback, not a blinded A–Z result. The correction below was selected with
same-build waveform, spectrum, envelope and regression comparisons rather than
recasting that observation as a measurement. Where a constant is voiced rather
than literature-derived it is labelled as voicing in the
[claim boundaries](../README.md#references-and-claim-boundaries).

## 2026-08-27 — solve measured output-tube families, not opposed preamp curves

*Historical boundary note: the ideal phase splitter recorded at this
checkpoint has since been replaced by the measured ECC81/ECC83 loaded-LTP
checkpoint in the README; the output-tube decision below remains in force.*

The first American/British checkpoint openly used opposed evaluations of the
measured 12AX7 preamp transfer to approximate a balanced output pair. That
closed the three-path product surface but left the output stage's actual tube
family, class-AB overlap, knee, load line and supply current absent. Decision:
replace only those two approximations with the measured-curve-fitted uTracer
[TubeLib](https://www.dos4ever.com/uTracer3/TubeLib.inc) BTetrodeDE 6L6GC and
BTetrodeD EL34 formulae. Use the source-documented 450 V plate / 400 V screen /
−37 V / 5.6 kOhm 6L6GC AB1 pair and Mullard 400 V / −36 V / 3.5 kOhm EL34
fixed-bias pair. An ideal balanced phase splitter and Raa/4 centre-tapped load
are explicit remaining approximations.

Generate a bounded 4,097-drive × 17-rail table for each family during
preparation, normalise only their shared small-signal slope, and interpolate
output plus incremental plate-and-screen demand in the oversampled path. Drive
stops at the zero-grid AB1 boundary (normalised ±1), so neither control grid
becomes positive without a model of its driver and coupling capacitor. The
supply follower now changes plate and screen rails inside the load-line solve
and follows current demand rather than rectified audio. Preserve the existing
negative-feedback loop, sag time constants, transformer, cabinet, selector and
level trims; preserve the complete Modern branch operation-for-operation.
TubeLib's fitted SPICE macro subtracts its secondary-emission term from plate
current without adding it to screen current, unlike the companion derivation;
reproduce the fitted macro exactly and regression-pin that choice rather than
silently making an unfitted charge-conserving variant.

The off-grid table sweep stays within 0.000086 normalized output and 0.000093
demand error. Equal-slope half drive produces 0.48185 for 6L6GC and 0.643711
for EL34. Full-path alias floors are −62.17/−68.17/−61.28 dB,
loud-versus-quiet compression is −13.87/−15.43/−18.33 dB and the 90% Drop-E
fixture is +2.88/+6.57/+5.87 dB across American/British/Modern. Demos 01–22
remain sample-identical through the untouched Modern path; demo 23 is
regenerated with the new A/B stages and the same single global normalisation.
No A–Z choice was needed: measured model identity and published load-line
operating points settle this topology correction. Future grid-current/coupling
cap memory, nonlinear phase splitting, the Mullard screen resistor and a
speaker-reflected reactive load remain circuit questions, not constants this
decision invents.

## 2026-08-27 — select complete amplifier families, not post-EQ presets

*Historical checkpoint: its opposed-12AX7 American/British output approximation
is superseded by the measured 6L6GC/EL34 decision above; its selector, tone
stacks, feedback, transformer, cabinet and Modern-path decisions remain.*

One high-gain path could not provide a convincing clean American response, a
British crunch transition and Electry's established tight metal voice by
changing one drive law or placing EQ after a shared clipper. Decision: append
one `ampModel` choice and give each selection independent recursive preamp,
output, sag, transformer and six-section speaker/cabinet state. Crossfade the
complete paths with a 15 ms exponential smoothing time constant during a
change, then clear the faded circuit after its weight settles and run only the
selected one. Keep the default Modern and explicitly migrate a
development state that lacks the new field to Modern; the first 27 host indices
do not move.

American and British use the exact third-order Yeh/Smith unloaded passive tone
stack for documented component families. All voices reuse the existing dense
measured-12AX7 load-line table. The two new output sections evaluate that same
triode curve on opposed drives, with a deliberately small British imbalance,
causal output-derived negative feedback, independent supply followers and
transformer-flux states. Their output pair is an approximation: it is not a
phase-splitter, 6L6, EL34 or pentode solve. The six-section speaker/cabinet
responses are parametric voices, not loudspeaker mechanics, impulse responses,
microphones or rooms. These boundaries stay visible rather than borrowing the
identity of a cited Fender-, Marshall- or 6505-family product.

The existing Modern arithmetic remains a dedicated branch so its output and
demos 01–22 stay byte-identical. At 90% Amp, the same Drop-E fixture measures
+2.98/+4.81/+5.87 dB gain across American/British/Modern, while the loud-versus-
quiet compression ordering is −5.59/−10.80/−18.33 dB. All three stay below
−61 dB on the alias probe and within 0.05 dB from 48 to 384 kHz on the pinned
2.8 kHz/1 kHz response. Demo 23 uses a fresh instance for each model and one
global normalisation so the comparison does not hide their nonlinear level
behaviour.

## 2026-08-27 — keep enabled gain circuits in series

Distortion and Amp are labelled as drive/amount controls, but each smoothed
value was also the dry/wet coefficient around its complete module. The 22%
"clean amp" in demo 20 therefore sent 78% uncabbed DI around the loudspeaker;
even the 95% metal amp leaked 5%. A 5% Amp setting retained only 5% of the
52 Hz input network, tube stages, transformer and cabinet, and a 5% Distortion
setting retained only 5% of its coupling, voice and diode circuit. That is a
parallel studio blend, not the signal path of an enabled pedal or amplifier.

Decision: keep zero as the exact, cost-free bypass, but separate each gain
control's smoothed drive from a binary module-engagement target. The existing
15 ms exponential smoother now moves a relay-like wet coefficient only when the control
crosses zero; at every nonzero steady setting the signal passes through the
whole enabled circuit. The overall 12 ms oversampling engagement ramp, private
state resets and level-compensated drive laws remain unchanged. No parameter,
state migration or extra signal path was added.

The regression measures small-signal response at the UI's minimum 0.1% drive.
Relative to 1 kHz, the then-sole Amp path—now Modern High-Gain—still removes
22.003 dB at 8 kHz through its cabinet; the pedal
still removes 18.182 dB at 40 Hz and 20.961 dB at 12 kHz. Each is within 0.5 dB
of the same circuit at full drive, which a dry leak cannot satisfy. The full
aliasing, level, transition, exact-bypass, inactive-state and eight-rate rails
remain in force. The affected canonical demos are regenerated because this is
an actual topology correction, not a metadata change.

## 2026-08-27 — keep dedicated repicks in the picking hand

E6..B6 and B0 are explicit picking-hand commands, but a latched Hammer was
passed through as their attack style and turned every requested repick into a
finger tap. The manual trigger and B0 both advanced note order while two
successive Alternate contacts nevertheless stayed Down; neither produced
plectrum contact or contact loss, and Pick Noise at 0 and 1 rendered
byte-identically. On a two-string shape with 3 ms Strum Spread, B0 scheduled
both strings with zero delay instead of one travelling pick. The same path also
excluded pick noise and every other ordinary picked-contact detail.

Decision: only when a dedicated E6..B6 or B0 repick enters the attack path,
interpret Hammer as the neutral Sustain pick contact. Leave the global Hammer
latch unchanged, so a later playable Note On still performs a genuine hammer or
pull-off. Slide and every already picked style keep their existing semantics.
The correction reuses the attack path's local style and adds no state, control
or new articulation.

The regression holds one stopped note under Alternate and a Hammer latch, then
requires successive manual repicks to make Up/Down Sustain contacts, advance
note order, preserve the fretting finger and leave Hammer latched. Separate
rails require Pick Noise to affect the audio, B0 to make the same contact on its
next sample, and a two-string B0 stroke to retain one shared direction,
variation state and distinct nonzero 3 ms travel delays. Demo 22 now picks MIDI
74, genuinely hammers to 76, leaves Hammer latched while B0 continues with
picked Sustain contacts, then restores Sustain; its duration is unchanged.
This is a hand-ownership invariant rather than a voicing choice, so no A–Z
preference test was used.

## 2026-08-27 — let vibrato begin and end with a fretting finger

A#0 owned one shared target and onset envelope even when no stopped key owned a
fretting finger. After 500 ms of pre-hold, the first stopped note began about
10.04 cents high and reached 38.04 cents at 60 ms; starting A#0 with that note
began at 0 and reached only 4.75 cents at 60 ms. Open strings aged the same
hidden envelope. At the other boundary, an ordinary released note reached
38.60 cents within 60 ms, a sustain-held tail reached 50.97 cents within 500 ms
and still held 35.24 cents, and releasing A#0 with the fretting key in the same
event still produced 37.19 cents within 60 ms. A final Note Off between control
ticks could retain its old pitch offset for up to seven host frames at 48 kHz.

Decision: A#0 remains shared performance intent, but its onset advances only
while an active, key-down, stopped voice supplies a physical finger. A released
or sustain-held tail and an open string carry no vibrato offset. Releasing one
stopped key clears that voice while a still-held stopped sibling keeps the
shared onset; releasing the final one immediately zeros the onset and every
voice offset without clearing A#0's target or balanced ownership. A fresh or
off-grid same-boundary refret and stopped-to-open-to-stopped legato therefore
start from rest. A repick or overlapping owner of the same held or delayed note
keeps the onset already under way. This uses the existing active/key/fret
lifecycle and changes no rate, width, phase draw or persistent state.

The regression holds A#0 through silence and an open string, then compares its
first stopped-finger control tick with a coincident note/gesture at 44.1, 48,
96, 192 and 384 kHz. At 48 kHz it separately pins a sustain-held released tail,
a still-held sibling, final-key release with the A#0 target intact, an immediate
off-grid refret, stopped-open-stopped Hammer/pull legato and overlapping
ownership of a delayed same-note refret. Demo 22 now pre-holds A#0 through a
240 ms rest before the next stopped note demonstrates the fresh bloom. This is
a physical ownership invariant rather than a voicing choice, so no A–Z
preference test was used.

## 2026-08-27 — keep ringing pitch continuous through damping refits

The bridge-hand controls changed the one-pole and hand-loss filters of an
already-ringing loop, then recomputed its compensated delay target. They did
not move the loop's current raw-delay coordinate by the corresponding filter-
phase difference. The delay smoother, intended to be six milliseconds but at
that checkpoint miscomputed as 0.375 ms, therefore treated a damping change as
a short pitch gesture. A shared E1 Sustain-to-Palm contact moved the vertical
and horizontal effective periods by about -22.2 and -11.9 cents; lifting that
contact moved them by about +21.7 and +11.6 cents.
Direct hard CC2 state probes could exceed a semitone. The magnitude varied with
the note and damping state, but the defect existed at every tested host rate
from 44.1 through 384 kHz.

Decision: cache the nominal period represented by the last analytic phase
compensation. On a live damping-only refit, recover the previous damping phase
from that period and the old compensated/dispersion terms, evaluate the new
damping topology at the same frequency, and translate each polarisation's
current raw delay by the old-minus-new difference. Dispersion-grid translation
remains a separate additive term. A simultaneous bend, vibrato tick or refret
changes only the new target, so genuine performed pitch motion retains its
existing smoother instead of being snapped into the continuity correction.
Fresh voices and forced delay jumps keep their existing initialization path.

The regression establishes a ringing voice, then checks both effective loop
periods immediately after shared Palm/Open contacts; hard CC2 0-to-127 jumps on
E1 and B2; every boundary of an adjacent 0-to-127-to-0 CC2 sweep; and full CC2
motion during the minimum supported 40 ms pitch-bend glide. The contact and
individual sweep-step rails are below 0.25 cent, the cumulative/reference and
combined-bend rails are below 0.5 cent. Contact, hard-jump and sweep coverage
runs at 44.1, 48, 96, 192 and 384 kHz; the minimum-time combined glide runs at
44.1 kHz.

Canonical same-renderer comparison changed demos 02–05, 08–20 and 22; demos
01, 06, 07 and 21 stayed byte-identical. Demo 04's dry Palm lift/replant and
demo 15 expose the correction directly, while demos 18 and 20 exercise it in
high-gain arrangements. This was a numerical complete-loop pitch invariant,
not a defensible choice between voicings, so no A–Z preference test was used.

## 2026-08-27 — keep amplifier-feedback delay independent of DAW blocks

The acoustic return used the previous host block as its air path. That made a
transport detail part of the physical resonator: on one macOS build, otherwise
identical 64, 256 and 1024-sample renders selected 2.667, 5.465 and 2.217 kHz
modes in demo 06, with raw peaks of -7.7, -9.2 and -7.0 dBFS. Demo 14's tail
selected 0.989, 2.717 and 2.744 kHz, with raw peaks of -12.5, -13.6 and
-14.2 dBFS. Every non-feedback demo remained byte-identical across the same
three partitions. A guitarist changing the DAW safety buffer had therefore
changed the simulated instrument and amplifier geometry.

Decision: retain the voiced 256-sample path at 44.1 kHz as a
sample-rate-derived 256/44100-second FIFO. Its 5.805 ms duration corresponds to
roughly two metres of free-air travel, but it is explicitly a voiced nominal
distance, not a measured player/room position. The plug-in processes the
engine, effects and acoustic return in causal chunks no longer than that delay;
short MIDI-event segments append to rather than discard the unread FIFO. Large
host callbacks are subdivided, so the nominal delay remains fixed without a
new control, room model or signal path.

An 8,192-sample stereo plug-in regression places CC1 and Note On at absolute
sample 137 and Note Off at sample 4099. Its output is bit-identical with 64,
256 and 1024-sample host callbacks, including the non-aligned event splits.
Forcing each callback back through one unsplit chunk fails that exact rail.
One-sample process/return probes keep the FIFO exactly full and return an
impulse at the derived delay on 44.1, 48, 96 and 384 kHz hosts. The corrected
demo renderer is byte-identical across the three audited partitions; only
demos 06 and 14 change against the same-platform previous build. This does not
claim measured room acoustics, speaker directivity or standing-wave behavior.

## 2026-08-27 — keep amplifier feedback on the performed pitch class

The acoustic return drove every idle sympathetic string as hard as the string
the player had actually sounded. Those eight parallel resonators did not model
normal high-gain playing technique, where spare fingers and the picking hand
control unused strings. In demos 06 and 14, the seventh mode of the untouched
open high E near 2.31 kHz consequently displaced the performed note's howl. In
demo 14, the B2-derived mode near 2.72 kHz led as feedback opened, then the
unrelated high-E mode took over for the rest of the audible sustain.

Decision: played or releasing voices retain the full bounded loudspeaker
return. An idle sympathetic loop receives one quarter of that direct return,
a voiced partial-isolation assumption for controlled metal technique. Its
ordinary bridge-bus drive is unchanged, so idle strings still answer the
instrument and the CC1 coupling lift still reaches its original endpoint. No
state, control, filter or extra signal path was added. This is not a measured
finger-by-finger mute model, speaker-directivity model, or guarantee that a
particular physical voice owns the tail after Note Off. It reduces unrelated
open-string takeover; the regression pins the held A4 case and the two affected
demos pin their audible pitch families rather than claiming a universal
all-note, all-rig guarantee.

During coefficient selection under the then-current block scheduler, the
44.1 kHz closed engine/amplifier fixture left A4 held on the G string after
releasing the upper notes of a three-note shape. At one-half idle drive, the
open high E still won 0.452 to 0.115 in loop amplitude; at one quarter, A4 won
0.553 to 0.060 and cleared a two-to-one ownership rail. Equal direct drive lost
0.764 to 0.117. Zero direct drive was rejected because an open string can
plausibly answer the loudspeaker. Same-build demo comparisons at that decision
kept demo 14 on its B-derived 2.72 kHz family and demo 06 on the fretted A4
harmonic family until the wheel closed; their scores and durations were
unchanged. The fixed-delay scheduler above retains the two-to-one rail; its
current quarter-share margin is 19.1 dB.

## 2026-08-27 — continue chained legato from the live fret and loop period

`legatoRetarget()` began every new Slide or Hammer at the preceding gesture's
destination, even when the finger was still travelling toward it. At 48 kHz,
an A2-to-A3 Slide retargeted after 100 ms had reached programmed MIDI 48.7467,
but a second gesture first jumped to the abandoned MIDI 57 target: an
825.33-cent teleport. A reachable Hammer to MIDI 52 was consequently
misclassified as a pull-off, and a second Slide timed and voiced its scrape over
five stale frets instead of the 3.253 frets actually left under the hand.

The logical correction exposed a second discontinuity in the physical loop.
Changing fret/style re-solves damping and dispersion, whose phase is part of
the sounding period; keeping the raw delay-line coordinate fixed therefore
moved a settled slide onset by -48.93 cents and a chained retarget by +45.55
cents. A later dispersion-grid refit in demo 17 also stepped 5.890 cents against
the direction of travel even though its programmed smoothstep was monotone.
The same mechanism was not legato-specific: at a 44.1 kHz host, a rising
two-semitone wheel glide stepped backward by as much as 4.62 cents and drew down
11.92 cents cumulatively as it crossed quantised dispersion fits.

Decision: before replacing a legato target, evaluate the existing smoothstep at
its live log-frequency position. That frequency and corresponding fractional
fret become the new source; distance, physical travel, friction speed and
Hammer/pull direction all use it. Preserve the raw delay's residual from its
phase-compensated target across the event, and translate the raw coordinate by
the opposite phase change whenever a non-forced dispersion refit occurs. Thus
total delay plus filter phase remains continuous through legato and wheel
motion. A settled gesture retains the old integer/base path exactly; pitch bend
and vibrato remain separate control offsets. No voice state was added. This
guarantees continuous finger position and effective pitch, not a speculative
velocity-matched spline or an unchanged raw read coordinate.

The regression covers settled-to-Slide, Slide-to-Slide, Slide-to-Hammer and
Palm-held Hammer/pull/Slide handoffs after their retained damping is restored.
Both polarisations keep event pitch within a 2-cent effective-period guard
(programmed pitch within 0.1 cent); the ascending Hammer keeps its impact
orientation; the second Slide uses the live 3.253-fret remainder and both
gestures arrive at MIDI 52. The exact demo-17 setup redirects its final descent
after 51 ms, at live MIDI 72.0264. The old score-matched engine first programmed
the abandoned MIDI 68 target (-402.64 cents); the corrected event is 0.000 cents
and reaches MIDI 69 in 38.7 ms. All 214 control ticks descend, including the
former bad refit, which is now -1.522 rather than +5.890 cents. The wheel
regression likewise requires a rising effective frequency with less than 0.05
cent cumulative drawdown. All seventeen demos whose reused strings or
continuous pitch motion cross a dispersion refit were regenerated: 02-06, 09,
11-15 and 17-22; only demo 17's score changed.

## 2026-08-27 — keep the bridge hand planted through legato

`startExcitation()` treated every Hammer, pull-off and legato Slide as a new
shared-hand contact even though the same function correctly classified those
gestures as having no plectrum. After a palm-muted chord, one moving fretting
finger therefore lifted the picking hand from the bridge, reopened its own
string and rewrote every untouched sibling's damping.

Decision: a non-plectrum fretting gesture retains an existing Palm hand. The
target keeps Hammer or Slide as its attack descriptor, but its loop is re-solved
at the new fret with Palm damping. It does not advance shared-hand contact
ownership, touch sibling loops or clear their point contacts. A real later
Sustain, Mute or Dead pick still moves the shared hand normally. Sustain-to-
legato remains open, and a stopped finger still replaces the fretting-hand Dead
choke as before; continuous Palm Pressure remains an independent contact.

The 48 kHz regression holds Palm E1/E2, then covers an ascending hammer-on, a
pull-off to open E1 and a legato Slide. Before the correction, the target's live
hand-loss depth fell from 0.144489 to zero and the untouched sibling's from
0.074465 to zero. Each case now preserves the sibling's loop gain, damping
coefficient and both hand-depth states exactly, while a subsequent real Sustain
pick reopens both strings. Demo 03 now explicitly picks each Hammer example's
base note instead of inheriting the preceding catalogue style. Demo 15 adds a
Palm-held octave hammer/pull; a score-matched render is identical through the
finger contact at 3.11034 s, then retains 12.3 dB more high-band attenuation in
the hammer window and 15.8 dB more in the pull-off window.

## 2026-08-27 — let a travelling pick reach the moving fret

`legatoRetarget()` treated every Hammer or Slide as authority to erase the
voice's delayed attack state. If a repeated chord had already reserved a
same-string plectrum contact, moving that fret before contact cleared the
pending stroke, its remaining Strum travel and its chord identity. The finger
therefore made a physically committed pick disappear.

Decision: a pending repick remains owned by its original wrist stroke. If a
fully damped held voice has only a fresh delayed contact, promote its cached
wrist state to the same reservation before the finger changes it. The legato
gesture immediately changes the speaking length and contributes its ordinary
finger impact or slide friction; the plectrum retains its captured style,
direction, player variation, remaining delay and chord identity, then strikes
the voice's latest moving pitch without finishing the glide early. A legato
move with no pending plectrum keeps the previous behavior and creates no pick
of its own.

The regression reserves a two-string, 40 ms Strum repick, moves the second
string from B1 to C#2 with both Hammer and Slide 5 ms before contact, and
requires the captured Sustain plectrum to arrive on the exact internal-sample
boundary while the glide remains unfinished. A second case revives a retired
held Dead B1 and slides it to B2 before its fresh delayed pick, pinning the same
payload and ownership path. A released/refretted note that moves before contact
draws its new finger at the legato event and retains it through the pick rather
than reviving the released finger. Demo 22 moves its closing low-string slide
5 ms beyond the B0 grid point so the collision is audible while the repeat is
still travelling.

## 2026-08-27 — keep the live fretting finger through a repick

Every same-string plectrum contact re-entered `startVoice()` and seeded a new
vibrato finger from the pick's note order. B0 therefore replaced phase, rate
and excursion on every repeat even though the fretting key never moved. In
demo 22's 12-strokes/s lead, the reset arrived every 83.3 ms while one nominal
full-pressure finger cycle takes about 156 ms; the finger could not complete a
single natural rock before the next pick assigned another one.

Decision: read the physical voice's live key ownership before restarting its
string excitation. A same-note contact on that live, held string advances every
plectrum and string state while retaining the finger's seed, phase, cycle,
rate, depth and current excursion. This covers immediate and delayed E6..B6
contacts, B0 and overlapping same-note owners through their shared repick path
while the voice is still ringing. A Note Off followed by a reattack, a new fret,
a different physical string or a repick after the damped voice has retired
assigns a new finger.

This changes no vibrato rate, depth, scatter or onset coefficient. The
regression requires all six finger-state coordinates to survive a new audible
pick order and separately requires a released/refretted note to reseed. Across
demo 22's 18 post-vibrato contacts, the old reset implied 3.682 cents median,
8.867 cents RMS and 18.919 cents maximum discontinuity; the retained state
makes that reset component exactly zero while the finger completes eight
natural cycle wraps. The repicked lead is the direct audible proof.

## 2026-08-27 — keep one picking hand across a chord

Stroke variation described one player's pick position, force, angle and contact
width, but the engine drew all four independently for every string voice. On a
default-seed, equal-velocity open-string fixture `{28, 35, 40, 45}`, one wrist
therefore spanned 6.790 mm of pick position, 0.723 dB of force, 9.859 degrees of
angle and 13.262 percentage points of contact width inside a single chord. The
downstream strings were physically different, but the player driving them had
also become four unrelated hands.

Decision: draw those four latent player coordinates once from the first
accepted plectrum event and share them across every string the wrist crosses.
Keep each string's gauge-, pitch-, velocity- and style-dependent excitation
mapping independent. Preserve the former hash and draw order for the first
member, every solo note and both deterministic player seeds; keep every
per-string `startOrder` increment as before. A delayed same-note repick carries
its originating stroke state until contact, so a newer chord cannot overwrite
the hand already travelling toward it. Hammer-ons and legato slides neither
consume nor apply the plectrum state.

This is an ownership/topology correction, not a voiced coefficient choice: the
4 mm, 0.6 dB, 6 degree and 8% distributions are unchanged. The regression
covers complete and scalar chords, repeat variation, a newer-stroke/pending-
contact overlap, legacy solo draws and the separately seeded Double player.
A same-platform before/after render changed exactly the twelve scores containing
multi-note contacts—demos 01, 07-09, 11-14, 18-20 and 22. The other ten demos
and all ten raw E1/E2 evaluator probes remained byte-identical.

## 2026-08-27 — keep the fretting hand out of B0's wrist clock

The same-boundary duplicate guard treated every playable Note On as a pick.
With two strings held at 12 strokes/s, a legato Slide on the low string at the
4,000-host-sample boundary therefore consumed the Down contact due on the
unchanged high string. That string stayed Up until the following grid point: a
166.7 ms gap in an 83.3 ms picking cadence.

Decision: remember the latest physical plectrum contact separately from the
latest playable Note On. Update that clock in `startExcitation`, where delayed
Strum travel reaches the string and the existing contact predicate has already
distinguished the two hands. A played pick on B0's boundary still consumes the
automatic contact; a hammer or legato slide does not. The regression slides one
member of a held two-string shape on the exact boundary and requires the other
member's Alternate stroke immediately. Demo 22 exposes the same case in its
closing Drop-E chord.

## 2026-08-27 — make a played note the tremolo wrist's first contact

B0's fractional wrist clock kept running even when no string was physically
held. If the fretting hand entered near the end of that empty cycle, the normal
played attack could be followed by an automatic repick only a few samples
later. At 48 kHz and the default 12 strokes/s, holding an empty wrist for 3,950
of the 4,000 host-sample interval reproduced a second contact about 50 samples
after the note: a phase-dependent flam rather than one picking cadence.

Decision: the leading physical plectrum contact of a new playable stroke
re-anchors the active B0 phase. Use the scheduler's existing first-contact flag,
so a delayed strum resets at contact rather than MIDI reservation and later
strings in the same traversal do not restart the clock. B0-generated strokes
retain their fractional phase through delayed Strum contact, so the fix cannot
slow its own cadence. Hammer-ons and legato slides remain fretting-hand gestures
and do not move it. A regression holds B0 in silence until just before its
boundary, then requires one full interval from the played Down contact to the
next Up contact. Demo 22 now enters its moving 16-stroke/s line with the wrist
already held just short of one interval.

## 2026-08-26 — retire the finite Palm heel and restore low body

The provisional 4 mm Palm heel had been added on top of an existing bridge-hand
model that already supplied selective steady loss. The user then reported that
the rendered chugs felt squishy and lacked body. A controlled source-history
A/B confirmed the mechanism: the finite-contact commit moved demo 04's
30-80/0-30 ms body from -5.36 to -6.77 dB, reduced its 80-500 Hz share from
54.68% to 39.51%, and raised crest from 13.74 to 14.66 dB. It improved one
two-player F2 selective-loss proxy, but stacked a 100 ms transient loss on the
steady hand and contradicted the broader low-body result.

Decision: remove the Palm-only finite-contact path, its width state and six
extra cubic reads. Retain the existing additive hand-loss law, velocity latch,
Mute Tightness, Mute Pressure and short pick-impact path. Raise only Palm's
existing modal-excitation factor from 0.74 to 0.85; do not add output gain,
another resonator, a control or a dependency.

At the shipping default, the raw evaluator's E1/E2 30-80 ms body moves from
-5.4608/-4.8192 to -4.1939/-3.2506 dB and peak rises 2.23/2.44 dB. Open and
Dead evaluator WAVs are byte-identical. The noise-free guard still measures
9.397/14.770 dB more high- than low-band Palm loss over 150-500 ms, keeps the
early attack darker than Open, and preserves strict Light -> Medium -> Hard
ordering. The high-gain rapid-Mute body remains above its 6% upper-share floor.

The cost is explicit: the controlled F2 paired contraction retreats from
-4.009 dB to -0.681 dB at 44.1 kHz, versus two public cells at -6.099 and
-15.290 dB. Two conventional-guitar player cells are useful direction evidence,
not a defensible coefficient; optimizing that sparse proxy while the rendered
instrument lost low body was the wrong trade. The test now guards negative
selective direction and 44.1-192 kHz invariance, plus independent long-band and
E1/E2 body floors. Commissioned exact-eight TRAIN/HOLDOUT captures remain the
only gate allowed to fit a stronger time-varying contact.

## 2026-08-26 — start a complete strum at its known edge

The processor already collects all ordinary positive Note Ons at an exact MIDI
timestamp and passes them through the engine's bounded whole-chord allocation
solve. That solve knows every assigned physical string before any voice starts,
but the strum scheduler still treated the group like an incomplete scalar
stream: any nonzero Strum Spread charged its fixed 20 ms re-anchor pre-roll to
the leading string. A single-note prog-metal line therefore felt 20 ms late even
though there was no second string to wait for.

Decision: an exact-sample `noteOnChord` group is one complete performed stroke.
Pre-anchor its picked edge from the solved string assignment, start that edge at
the MIDI timestamp and retain the existing accelerating travel for every later
string. A one-note group has no crossing and is a sample-exact spread no-op. A
group at a later timestamp is a new stroke even inside the scalar chord window,
so Alternate advances and deliberate sequencer timing remains timing. Keep the
20 ms pre-roll only on the public scalar note path, where a later call can still
causally reveal an earlier edge; do not add plug-in latency or a new control.

The regression pins down/up edge order, unchanged seven-crossing duration,
one-note identity, hostile render-block partitioning, later-timestamp Alternate
advance and early release of an un-crossed string. The demo renderer now sends
its explicitly written chords and individual note boundaries through the same
complete-batch path as the plug-in. This is a scheduling/playability correction,
not a by-ear voicing decision.

## 2026-08-26 — add one visible tremolo wrist; preserve one-shot repicks

The official workflow audit found three commercial answers to fast repetition.
Shreddage Hydra and Electric Storm Deluxe expose looping recorded tremolo;
Dracus, Hellrazer and Heavier7 expose manual repeat gestures and/or pattern
lanes; RealEight is the only audited product with a clearly documented
automatic host-synchronised subdivision generator. The strongest direct-rate
study found is Armondes' 2026 UFMG experiment: twenty direct-at-maximum takes
from five conventional-guitar players place the plotted median IOIs roughly at
70–90 ms, or about 11–14 attacks/s. That is useful scale evidence, not an
electric eight-string fit. No commercially reusable exact-eight tremolo corpus
was found; EG-IPT supplies CC-BY electric-guitar tremolo only on its published
six-string set.

Decision: expose B0/MIDI 23 as a visible momentary **TRM** gesture. Note On
velocity remains pick force; balanced Note Off stops future contacts and lets
the string ring. One shared fractional wrist phase repicks every physically
held string through the existing E6..B6 contact path, so Alternate, Play Style,
Strum, variation, fretting ownership and Double keep one implementation. A
same-boundary playable Note On is already the first contact. A due tick is
skipped while a prior Strum traversal is still travelling, preventing a newer
repeat from replacing a contact that has not reached its string.

The new `tremoloRate` parameter is deliberately free-running 4–20 strokes/s,
defaults to 12, and is appended after the existing automation list so all old
host indices remain stable. The exact-eight commissioning protocol's 8/12/16
anchors correspond to sixteenths at 120/180/240 BPM. Keep E6..B6 one-shot and
their Note Off inert: changing their established long-gate semantics would be
a needless compatibility break. Defer host-transport divisions, a pattern
editor, random timing, missed strokes and direction-level bias until licensed
captures establish what should vary. B0 and CC120/121 preserve a physically
held wrist; CC123, Panic, prepare and release clear it. The gesture is not saved.

## 2026-08-26 — diagnose the low-string returned crest; retain its path timing

The GPL-3.0 8ridgelite E1/E2 sustains put their global 2 ms RMS peaks about
1.3-2.4 ms after audio onset, while Electry's occur 25.8 and 12.8 ms after
onset. The model is not silent until then: its first-lobe crests arrive at 1.43
and 1.68 ms, but a returned crest wins by 1.20 and 2.77 dB. A code trace explains
the octave-scaled delay. A pluck at `pL` from the bridge produces one wave that
travels directly bridgeward and a second that returns from the nut; at a pickup
between bridge and pluck, their arrival separation is `(1-p)T`. The folded loop
realizes that path with its image and one loop-filter pass. The predicted
25.2/12.6 ms return matches the measured crests closely; pick-contact duration
and pickup travel do not explain them.

Decision: retain the shipping excitation and its path timing. The geometry is
physically plausible; the unvalidated part is the returned path winning over
the first by 1.20/2.77 dB. Published bidirectional waveguides split an ideal
pluck into both travelling waves, while single-delay reductions may express
the position effect as a pre-loop comb; their ideal-harmonic magnitude
equivalence does not identify the better transient phase at Electry's filtered,
inharmonic pickup output. Complementing the history offset is at most a
non-shipping diagnostic, not a presumed fix. One undocumented sampled stroke
per pitch cannot determine path balance, termination loss or excitation phase.
First commission multi-player TRAIN/HOLDOUT captures and compare first-crest
timing plus returned/first ratio before changing the core transient.

## 2026-08-26 — expose the existing picking hand on the live fretboard

The current official-product audit found that leading metal guitar libraries
make direct string strikes and repetition controls discoverable. Electry
already had a tested, velocity-sensitive E6..B6 lane that repicks a physically
held string without changing its fretting owner, but the on-screen piano ends
at the highest real pitch so that lane existed only in documentation and
external MIDI.

Decision: let a click on any live-fretboard row send one hard attack through
the processor's existing bounded UI queue and repick path. The section title,
accessible title and tooltip explain the gesture; an unheld row remains silent.
External MIDI retains velocity and exact sequencer timing. Do not add another
engine path, articulation, host parameter or pattern workstation for this
surface. Host-tempo synchronisation and a pattern lane remain separate workflow
candidates, not claims made by a mouse click or the later free-rate B0 wrist.

## 2026-08-26 — keep fretting-hand gestures out of the plectrum path

The engine already had one predicate saying whether a plectrum physically
contacts a string, but the note scheduler and parts of the excitation did not
consistently use it. With Strum Spread enabled, a fresh Hammer/tap waited for
the wrist's pre-roll and Double-player offset, entered the pick-contact loss
phase, and still changed with Pick Hardness. A legato Slide could re-anchor a
real picked chord that was already in flight and added a small destination
pluck despite its continuous-string design.

Decision: use the existing contact predicate as the boundary for wrist timing,
chord anchoring, Alternate-stroke consumption, contact loss and plectrum-only
controls. A Hammer or pull-off retains its established default finger-impact
voicing, but Pick Position, Pick Hardness, Pick Noise, Strum Spread and Double's
player pocket cannot change when that contact occurs. A Slide that begins a
phrase is still picked; a Slide on a ringing string preserves the loop and adds
only its speed-dependent finger friction. No parameter, articulation or hidden
controller was added.

The Guitar-TECHS vibrato audit in the evaluation found one usable conventional
six-string player cluster and one too shallow/incoherent for a stable fit. A
second published UFMG study contributes four performances each from eight
guitarists on one DI-captured `.010`-strung Stratocaster: its long-note means
span roughly 4-8 Hz and distinctly narrow-to-wide hands. Together they place
the existing 5.6 Hz / 20-cent mid-velocity gesture and 6.4 Hz / 40-cent full
gesture inside a real six-string range, but still do not justify coefficient
retuning or an exact eight-string claim.

The extended solo and blues-lead demos made the remaining product problem
concrete: an audible technique shown by the instrument was not playable from
the instrument. Decision: preserve the DSP coefficients and expose A#0/MIDI 22
as a visible momentary **VIB** key, with Note On velocity controlling amount
and balanced Note Off ownership. It conditions a whole simultaneous chord,
always mirrors both Double engines, preserves a physically held key through
CC120/CC121 and clears on CC123, Panic, prepare and release. Channel and
polyphonic pressure stay unassigned, and no host parameter or new panel control
is added. Exact eight-string lead captures remain the calibration gate, not the
gate for making the existing gesture understandable and playable.

## 2026-08-26 — give Double a player's clock; defer a new repick contact

Four CC-BY [HiMMP “In Solitude” rhythm DIs](https://himmp.net/faq.html)
provided 1,844 four-way matched energy-rise onsets under the frozen exploratory
detector recorded in the evaluation. The six pairwise absolute-timing medians
span 5.99-7.98 ms and their 90th percentiles span 11.97-17.96 ms.
They are conventional six-string Drop-C takes, not a licensed eight-string
calibration set, so they establish nonzero human-take timing without setting a
full-width target for Electry. The closest exact-performance lead,
[Ueberschall Metal Riffs](https://www.ueberschall.com/en/product/283/Metal-RiffsDOWNLOAD),
mixes 7/8-string sources and three DI performances without mapping
the eight-string groups or licensing simulator calibration; it remains a
written-permission target, not fitting data.

Decision: retain the established seed-zero player sample exactly, while the
fixed-seed second engine in Double draws one causal 0-6 ms picked-stroke offset
(3 ms mean, 1 ms standard deviation). One wrist stroke gives a whole chord one
offset and then composes with its existing string-crossing travel. Hammer
contacts are not delayed. Put this inside the physical contact scheduler, where
early releases, sustain, delayed repicks, panic and host-block crossings already
have one owner. Reject a processor MIDI queue and a static channel delay: the
former duplicates lifecycle state and the latter is a Haas copy, not another
performance. The user surface remains the single Mono/Stereo/Double choice.

The repick audit found the current event/state path correct but its legacy
whole-loop contact loss nearly inert on E1/E2. A loss-only unilateral contact
at the pick position has a pointwise passive prototype, but the available real
repetitions establish only topology, not its boundary, depth or duration.
Decision: do not ship or tune that mechanism before the commissioned dry
eight-string TRAIN/HOLDOUT captures. Preserve the existing rapid-repick rails
and the exact pre-contact state in the meantime.

## 2026-08-26 — keep displayed notes and MIDI bends in tune

A user tuning report reproduced a presentation error, not a base-frequency
failure. The saved 44.1 kHz standalone state measured 0..+4.5 cents over every
isolated MIDI note from E1 through D6 and -0.5..+6.5 cents when the same range
was played sequentially. The next eight visible piano keys, however, were the
MIDI-only E6..B6 held-string repick triggers: clicking one replayed an existing
low pitch or stayed silent while still looking like a high note. Decision: end
the on-screen piano at the highest pitched note, D6. Keep E6..B6 available to a
host or external controller as performance triggers, but do not draw them as
piano pitches.

Two hidden controller paths could independently create a real tuning failure.
The channel-wide MIDI pitch wheel had been interpreted as a physical bar, so a
full bend moved the eight strings by roughly 107..200 cents and pulled a chord
apart by as much as 93 cents. Channel pressure and even unrelated polyphonic
aftertouch globally enabled an upward-only fretting vibrato, affecting stopped
notes but not open strings. Decision: make MIDI pitch bend one uniform +/-2
semitone interval for every played and sympathetic string, and leave pressure
messages unassigned. A physical bar or pressure gesture needs a separate,
visible control rather than surprising standard MIDI input.

The saved high-gain Mute path also produced a +11.5-cent result in the broad
five-partial short-window estimator. Its dry E1 fundamental measured exactly
0.0 cents; partial-implied offsets rose from 0.0 at P1 to +16.5 cents at P5,
and later windows pulled the series estimate back toward +5 cents. Decision:
do not detune the Mute DSP to compensate for an estimator following its
deliberately reshaped, inharmonic upper partials. Mute tuning remains guarded
on the dry fundamental.

## 2026-08-26 — deepen and lengthen the fixed Palm contact (superseded)

The CC0 [`50hz-guitar`](https://freesound.org/people/inspektral/packs/42559/)
matrix adds two matched muted/sustained takes at nominal 50, 75 and 100 Hz from
a tagged seven-string baritone. Its mute hand and signal chain are unknown, so
it can establish only an extended-range spectral direction. HiMMP's CC-BY
[“In Solitude” rhythm DIs and score](https://himmp.net/faq.html) add 16 unique
low-C2 Palm strikes on the exact four-quarter-note schedule, but use a
conventional six-string Drop-C guitar. Neither source replaces the commissioned
E1/E2 TRAIN/HOLDOUT gate.

Both comparisons show the retained contact losing upper-band share too slowly.
Decision: increase the Palm contact mapping from 1.10 to 1.25 times the solved
bridge-hand depth and extend the fixed hold from 70 to 100 ms; retain the 4 mm
footprint and 10 ms release. At 44.1 kHz the controlled F2 paired contraction
moves from -3.59762 to -4.00942 dB. Across the three extended-range model notes,
the 0-60-to-60-160 ms paired contractions move from -8.31/-5.85/-7.08 to
-14.71/-9.26/-10.62 dB. The score-matched proxy's median body, tail and
selective contraction all move toward its real phrase. The rapid-repick
aggregate remains 2.240 dB median absolute mean and 3.428 dB median worst-cell
error, and the E2 soft-to-hard tail spread remains just above its 2.8 dB rail.

The bounded alternatives were:

| candidate | result | decision |
| --- | --- | --- |
| Add per-hit heel-centre jitter from stroke variation | F2 contraction weakened from -3.60 to -2.69 dB and the score correlation barely moved from 0.9969 to 0.9975; all four F2 rate rails failed | Rejected: the public audio does not identify random heel motion |
| Widen the provisional footprint from 4 to 6 mm | No material low-string improvement | Rejected: do not invent contact geometry |
| Raise depth from 1.25 to 1.40 at the 70 ms hold | F2 changed only from -4.010 to -4.021 dB and the extended matrix moved by at most 0.03 dB | Rejected: default contact was already saturated |
| Extend the hold to 120 or 140 ms | Extended-range contraction improved further, but E2 soft-to-hard tail spread fell to 2.776 or 2.754 dB against the retained 2.8 dB minimum | Rejected: spectral fit cannot erase a playable velocity range |

The complete 100 ms hold plus 10 ms release now forms the Palm CPU hot-window.
Eight active strings render it at 0.205x realtime at 96 kHz on the checkpoint
machine. The isolated all-string tuning spread remains 0..2.5 cents and the
simultaneous low chord remains -4.25..+0.75 cents.

The later Palm-body decision above removes this contact. These figures remain
only as the recorded result of the rejected development checkpoint.

## 2026-08-26 — keep the fixed Palm contact; reject an attack/recovery ramp (superseded)

At that superseded checkpoint, the finite-width contact produced monotonically increasing
Palm-versus-Open upper-band loss across sliding 30 ms F2 windows. That is the
expected accumulated action of a fixed loss inside the feedback loop; the
exact P1, P2 and Electry trajectories are recorded in
[the evaluation](research/evaluation.md#retired-finite-width-palm-experiment-and-current-body-checkpoint).

[Biral, d'Alessandro and Freed](https://www.icmc14-smc14.net/images/proceedings/PS4-B10-TowardsaDynamicModel.pdf)
measured pressure dips around picks, not the simultaneous acoustic loss or a
loss-recovery time constant.
[Reboursière et al.](https://www.nime.org/proceedings/2012/nime2012_213.pdf)
measured a faster post-attack high-frequency envelope, but that acoustic result
cannot distinguish changing pressure from repeated traversal of a fixed
contact. [Pluta, Tokarczyk and Wiciak](https://www.mdpi.com/2076-3417/12/3/1659)
also found that re-excited string state at 12 and 70 ms did not reduce to a
fresh isolated pluck.

Decision at that checkpoint: do not add a per-attack pressure/recovery ramp.
Its shape and timing
would be unidentifiable from the available audio, and resetting it on every
repick would be the wrong state model for rapid chugs. The then-current 70 ms
hold remained explicitly provisional and the 10 ms release was labelled as
generic smoothing, not measured Palm biomechanics. No DSP constant changed at
that checkpoint; the later evidence-backed duration decision is recorded
above.
