# Electry

An original, physically modeled **Stratocaster and Telecaster electric
guitar** with a tube-amp, cabinet, dual-mic and room rig: VST3, Audio Unit,
CLAP and standalone for macOS, Windows and Linux. Play a direct pickup jack or
switch on the tube amplifier chain, with palm muting, legato, slides, bends,
harmonics, finger vibrato and picking-hand control.

**[Download the latest build](#downloads)** · [Audio demos](#audio-demos) · [Version history](#version-history) · [How it works](#how-it-works)

![Electry](Docs/screenshots/electry.png)

## Audio demos

Eight curated phrases from [`Docs/audio/midi/`](Docs/audio/midi), each rendered
through the plug-in processor with the named preset loaded. Preset 1 plays a
direct guitar jack (`Amp` off); the remaining amplified presets engage the amplifier, cabinet,
microphones and room.

<!-- audio-demos-begin -->

| # | Preset | Demo | Length | Peak |
| --- | --- | --- | --- | --- |
| 1 | Init (S-Style Neck) | [01-init-s-style-neck.wav](Docs/audio/01-init-s-style-neck.wav) | 11.3 s | -10.3 dBFS |
| 2 | S Clean Studio | [02-s-clean-studio.wav](Docs/audio/02-s-clean-studio.wav) | 10.3 s | -6.9 dBFS |
| 4 | S Glassy Chime | [04-s-glassy-chime.wav](Docs/audio/04-s-glassy-chime.wav) | 11.2 s | -7.6 dBFS |
| 6 | S Funk Quack | [06-s-funk-quack.wav](Docs/audio/06-s-funk-quack.wav) | 10.4 s | -7.5 dBFS |
| 8 | S Warm Blues | [08-s-warm-blues.wav](Docs/audio/08-s-warm-blues.wav) | 10.7 s | -15.7 dBFS |
| 11 | T British Crunch | [11-t-british-crunch.wav](Docs/audio/11-t-british-crunch.wav) | 10.9 s | -13.6 dBFS |
| 14 | S Hot Rod Lead | [14-s-hot-rod-lead.wav](Docs/audio/14-s-hot-rod-lead.wav) | 9.7 s | -16.2 dBFS |
| 18 | S Modern Metal | [18-s-modern-metal.wav](Docs/audio/18-s-modern-metal.wav) | 10.5 s | -13.3 dBFS |

<!-- audio-demos-end -->

### More demos

These four examples use the [showcase MIDI](Docs/audio/midi/more)
and the factory presets listed below.

- [Full range](Docs/audio/more/01-full-range.wav) uses **Init (S-Style Neck)**.
  Hear all six open strings, a climb to fret 21 on the high E and a
  sustained C♯6 with vibrato.
- [S-Style pickups](Docs/audio/more/02-s-style-pickups.wav) uses **S Glassy Chime**.
  Listen to the middle and neck pickups together as the player alternates
  strokes on individual strings between two chords.
- [T-Style twang](Docs/audio/more/03-t-style-twang.wav) uses **T British Crunch**.
  A rising riff leads into repeated notes with increasing palm pressure,
  a bend and an open chord.
- [Lead stack](Docs/audio/more/04-lead-stack.wav) uses **S Modern Metal**.
  A low chord dips in pitch and returns. A held high E follows with
  finger vibrato and a bend.

Start with **Init (S-Style Neck)** for the direct guitar sound. Try
**S Clean Studio** or **T Clean Studio** to hear each guitar through a clean amp.
See [factory presets and quick start](#factory-presets-and-quick-start) for
playing instructions.


## Version history

No tagged release has been published yet: every build so far is a development
build from `main`. Per-change notes are in the
[development checkpoints](Docs/research/development-checkpoints.md).

### 3.12.12 — 2026-12-19 — Preamp effects loop

- The shared amp stage accepts a pedal return from the first sample.
  The return also feeds the temporary bypass while the amp warms up.
  DI and the send keep the original instrument signal.

### 3.12.11 — 2026-12-19 — Harmonics and palm mutes

- Natural harmonics and pinches now tune the sounding partial to its
  nearest equal-tempered note. The calculation includes the neck and
  string dispersion and stays in effect after the finger lifts.
- Palm mutes compensate for the pressure and force of the stroke. The
  pitch test covers all six strings from the nut through fret 21.

### 3.12.10 — 2026-12-19 — Fretting and picking

- Quick descending pull-offs and slides can start on a fretted unison
  so both notes stay on one string. Explicit string choices take priority.
- Chords can use a partial barre above the index finger. Picked chords
  favour contiguous strings, and economy strokes follow adjacent strings.
- Player Noise links the pick angle and accent across a strum. The new
  variation disappears at zero and leaves the Strum timing unchanged.
- The fingering search looks up fret distances and natural harmonic intervals.


### 3.12.9 — 2026-12-19 — Intonation across the fretboard

The pick still raises pitch on the attack. As the note settles, each
string compensates for its own stretch and the response of the neck.
The hand lightly damps unused strings that would otherwise ring at the
same pitch. The tuning test now measures all 132 open and fretted
positions against equal temperament, with a one-cent limit.

### 3.12.8 — 2026-12-18 — Natural variety and interaction for consecutive chugs and mutes

- **`StratString` (vibrating-string pick arrest & catch texture):**
  - Replaced the abrupt amplitude threshold in `StratString::pluck()` with a smooth progressive arrest ramp (`priorRatio` `0.025..0.090`) coupled to a short, phase- and velocity-dependent pick-catch micro-transient across the contact arrest window plus subtle prior-motion wrap-scrape variation when striking an already moving palm-muted or ringing string.
- **`StratPerformer` (close-proximity chug & dead/damp mute continuity):**
  - Extended `mutedStroke()` across palm-muted chugs, `Dead`, and `Damp` articulations with a continuous gap-driven closeness envelope, wrist-rebound micro-dynamics, bridge-side pick clearance tightening, slight palm-heel shift and impedance modulation at firm pressure, and an independent per-stroke texture seed for palm, `Dead`, and `Damp` runs even when `Player Feel` is at zero.

### 3.12.7 — 2026-12-18 — Balanced palm-mute body, cohesive attack, and 88 Hz chug thump

- **`StratPerformer` (palm-mute body retention & attack cohesion):**
  - Preserved the tuning-safe firm wound-string palm heel (`25.0 mm`, width `23.0 mm`, `1.85 kg/s`) and `48 ms` early slip friction window while adding braced-wrist downward pick force transfer above ordinary velocity on firm wound chugs (`+30%` on `firm * heavyDrive`) and calming `3.12.6`'s excessive click/scrape boosts with symmetric `heldShare`. This eliminates the detached `+23 dB` pick-click spike and choked dry body while driving high-gain preamps cleanly without dropping out of saturation.
- **`ProtocodusDSP` (`AmpRig` transient-immune `RecoverDrive` & `Modern412` 88 Hz thump):**
  - Slowed `RecoverDrive` peak-detector attack (`0.4 → 4.0 ms`) so short `1–2 ms` pick spikes do not falsely latch tail recovery during the `25–80 ms` chug body, lowered `CaliforniaLead` ch-2 tight high-pass corner (`95 → 78 Hz`), and voiced `Modern412` `boxBody` to `88 Hz` (`Q = 0.88`, `+5.4 dB`) for tight sub-100 Hz chug chest punch.

### 3.12.6 — 2026-12-18 — Sharper, heavier, more organic palm-muted chugs

- **`StratPerformer` & `StratString` (palm-mute contact & attack physics):**
  - Widened firm wound-string palm-heel contact (`20 → 25 mm`, width `15 → 23 mm`) toward string impedance (`~1.85 kg/s`) so upper-mid comb harmonics are absorbed cleanly instead of reflecting `1–2 kHz` fizz while preserving `82 Hz` fundamental weight and fret-21 tuning accuracy.
  - Added smooth monotonic pick-to-palm clearance on bridge-near picks and kept firm wound-string chug strokes crisp in grip stiffness, wrap-ridge edge bite, and release speed; tightened attack-coupled palm friction (`48 ms`, `1350 Hz`) to eliminate sustained mid-band ring-modulation buzz.
- **`ProtocodusDSP` (`AmpRig` high-gain chug & oversized 4×12 voicing):**
  - Lowered pre-amp tight high-pass corners on `CaliforniaLead` ch 2 (`160 → 95 Hz`) and `BritishCrunch` ch 2 (`180 → 130 Hz`), deepened channel-2 tail recovery (`19 → 23 dB` max depth), and gave `Modern412` oversized `0.048 m³` closed-box compliance with `115 Hz` low-end enclosure resonance.

### 3.12.5 — 2026-12-18 — Lower CPU, MPE/state/UI polish, and DSP hardening

- **CPU and hot-path optimizations:**
  - `StringMic` batches up to 8 samples (`activeBlock` scaled by rate) with shared staging scratch cleared across the full designed span, single-entry delay scatter with carry, batched wood scatter, non-wrapping tail-fold skip, and SIMD `Float4` velocity strides (`stride == 4` and `8`), cutting Init + String Mic core load on this benchmark machine from `11.24% / 25.12% / 59.70%` (`48 kHz` `1x/2x/4x`) and `166.98%` (`96 kHz` `4x`) down to `8.36% / 18.55% / 43.69%` and `119.76%` (`-25.6%` to `-28.3%`).
  - `StratPerformer` coalesces idle `controlPeriod` splits when modulation/glides/bends are settled, skips idle `Player Feel` noise generation (preserving live automation response) via coupled 60 Hz hum oscillators, skips populating unused right-channel amp/cabinet send buffers in mono mode, and caches palm damping and output dB tables.
  - Upstream `ProtocodusDSP` caches continuous LU factorizations in `FretboardAdmittance`, hoists reciprocal waveguide length, takes non-wrapping fast paths in `DelayLine`, guards `MagneticPickup::ProcessTrusted`, and skips inactive idle nonlinear state-space branches via `SetIdleIgnored`.
- **DSP correctness & guitar-switching continuity:**
  - `StratEngine` seeds the Stratocaster middle coil from the string's live displacement when switching from Telecaster during a ringing note, swaps double-buffered coil banks cleanly without copying `74 KB` structs, skips rest body excitation and settled coil-geometry work, and guards post-decimation outputs.
  - `StratPerformer` retires duplicate same-pitch notes oldest-first, isolates MPE member pitch bends from `fingerBend` wheel smoothing while updating non-32-sample block boundaries cleanly, handles `86..87` double-stop bends/half-bends, drains lookahead queues timestamp-by-timestamp cleanly when disabled, keeps `micRoom` active when `micInvert` is engaged, and makes palm wheel glide time sample-rate-independent.
- **Plug-in host & UI improvements:**
  - `ElectryAudioProcessor` preserves the global `Oversampling` setting across factory program loads, implements `processBlockBypassed`, orders `CC 120`/`CC 123` resets before co-located sample-0 conditioning/notes, honours RPN 0 master pitch bend range and per-channel MPE pressure release, normalizes fractional `AudioParameterChoice` state restores, and caches mic volume dB-to-linear gains.
  - `ElectryAudioProcessorEditor` adds ~266 ms auto-release on fretboard open-string triggers, keyboard selection highlight on the fretboard, dynamic `"Tone"` tooltip on T-Style, live DAW MIDI note highlighting on the keyboard, cleaner Double-mode mic distance grid lines, and cached parameter pointers in the 30 Hz UI timer.

### 3.12.4 — 2026-12-16 — No thump when changing guitar under a bright note

- Changing guitar while a note sounds now fades between the two guitars
  themselves: for the 4 ms of the change both guitars' coils and circuits
  read the same strings, and the jack fades from one to the other. Since
  3.12.0 the change held the old guitar's last slope through the fade
  instead, and on a bright note that thumped: the high E through the bridge
  coil reached up to 3.7 times its own peak, at every oversampling. The jack
  now stays within about 2 % of the louder guitar playing the note alone.
- Changing back within those 4 ms returns to the former guitar, which is
  still playing.

### 3.12.3 — 2026-12-16 — A smooth guitar change at every oversampling

- Changing guitar during a note now bridges the jack as smoothly at 2x and 4x
  oversampling as at 1x. The old guitar's slope, held into the 4 ms fade,
  stops in 0.25 ms at every rate; 3.12.0 braked it per sample, so 2x and 4x
  stopped it two and four times as fast, with two and four times the
  curvature at the change. 1x bridges as before.

### 3.12.2 — 2026-12-16 — The amp's levels measured again

- With the amp on, typical playing at the defaults reads −11.5 VU on
  Reason's meter. 3.12.1's new amp input had raised it to −9.9 VU and put
  the loudest chords in the red (−0.4 VU); they now read −1.1 VU. At 3.5.0's
  −11.0 VU they would read −0.8 VU, so the cabinet sits half a decibel lower.
- The amp's direct out reads as the cabinet does again, over the three amps'
  three channels, and the cabinet alone reads as the jack alone (−15.8 VU).

### 3.12.1 — 2026-12-16 — 3.11.0's pick stroke, finger attack and Player Feel's floor

- The pick strikes where it did in 3.11.0, a mean of 109 mm from the bridge
  (89 to 121 mm across the strings), and holds and pushes the string as it
  did: chosen by ear over 3.12.0's stroke, under which a released low E note
  stopped too slowly and muted strokes no longer carried anything from one to
  the next ([decisions](Docs/decisions.md)). 3.12.0's lighter tip stays, and
  Pick Position's default is 109 mm again.
- The open strings are tuned again for that stroke (within 0.12 cents at the
  ordinary stroke), and the amp's input is measured again (0.266 V/V): an
  open E chord reaches the amp at 74 mV, as a Strat's does.
- Plucking with the fingers keeps the release it had before 3.12.0: the
  pick's lighter tip no longer shortens it.
- Player Feel's hum and hiss keep the level they had at the amp before
  3.12.0 re-measured the amp's input: they had fallen 1.3 dB with it.

### 3.12.0 — 2026-12-14 — Telecaster '64 bridge, wound-string HF & fundamental voicing

Calibrated against licensed dry DI captures (*Session Guitarist – Electric Vintage* '58 Telecaster, *Electric Mint* '60 Stratocaster, and *Shreddage 3.5 Stratus FREE*) and chosen via A–Z listening tests (`Docs/decisions.md`):

- Telecaster bridge coil updated to Pure Vintage `'64` inductance (`2.68 H`), `+0.7 dB` sensitivity, and `0.022 µF` master tone capacitor (`StratCircuit.h`, `StratEngine.h`).
- Removed the post-circuit `bodyWarmth`/`topSmooth` EQ shelves, returned `cableFarads` to `470 pF`, and calibrated crisp celluloid pick slip (`40 mg` tip, `fleshBlend = 0.16`, `5 kHz` / `9.5 kHz` shaping) with `130 mm` default pick position (`heldShare = 0.72`, `pushRatio = 1.35`) for fuller `<250 Hz` fundamental weight and clear `3.5–10 kHz` attack.
- Re-pinned wound-string `wrapLoss` (`45 / 58 / 30 dB/s` at `2.8 kHz`), retired the provisional `130 Hz` broad body mode (`StratBody::broadRoot = 0.0`), and re-pinned `restPitch` open-string tuning.
- Switched `StratString::meetCrown` to an energy-conserving discrete-gradient contact law, `StratEngine` guitar switching to tangent-continued `QuinticGlide`, `StratAmp` gain calibration to `74 mV` at the amp input (`-10.9 VU` amp+cab, `-11.2 VU` direct, `-13.7 VU` cab-only), and `StratPerformer` release/reset to clear open-string bend on lift/panic, honour `doubleMode`/`amp.doubleMode` toggles, and match a fresh instance on single `reset()`.
- Updated the plug-in editor fretboard note names to middle C = C4, fixed `T-STYLE` `"TONE"` knob label/accessibility and double-mode mic distance labels, and bumped `ProtocodusDSP` to `v0.99.2`.

### 3.11.0 — 2026-12-13 — Recording outputs

Optional pre-fader DI, amp and stereo cabinet feeds, individual open-circuit
pickup voltages and the dry string microphone. Disconnected pickups skip
the extra decimation. Uses ProtocodusDSP 0.95.0.

### 3.10.5 — 2026-12-13 — Lower CPU use

- Pick and damper contacts process four adjacent string samples together.
  Both planes keep the same pickup aperture and damping response.
- ProtocodusDSP 0.94.1 reduces work in the tube solver while keeping the
  same circuit, iteration limits and convergence thresholds.

### 3.10.4 — 2026-12-13 — Palm pressure at high gain

- The upper 30% of the wheel seats the palm more firmly on the wound strings. The winding slips less against the heel while the pick keeps its edge.
- On Distortion, a falling signal progressively backs off the drive into the tube stages. Each guitar in Double follows its own input. The output and room decay continuously.
- Tests cover low E decay, repeated distorted E5 chords at three pressures and the speaker response of all three guitar heads at high and maximum gain.

### 3.10.3 — 2026-12-13 — Repeated muted strokes

- On connected palm mutes and dead strokes, the picking wrist carries pressure and pick angle across nearby strokes. Pick position, stiffness, slip time and force move together. Each guitar in Double has its own hand.
- Each chord shares one gesture. The lead string stays on time and a zero strum stays simultaneous. A half-second break ends the gesture.
- On wound strings the angle also changes how quickly the string slides under the heel. Player Noise still adds extra variation. The physical movement remains at zero Player Noise.

### 3.10.2 — 2026-12-13 — Muted pick contact

- A braced pick yields against wound strings. Force, speed, pick hardness and heel pressure shape a brief variation in damping as the winding slips under the palm. The moving string supplies the energy. Lifting the palm ends the contact.
- Double gives the second guitar slightly more tuning spread on the three low strings. Both closed 4×12 models shape the low mids and upper mids ahead of the microphones and room.
- Regression tests cover touch, palm pressure, release, block size and oversampling.

### 3.10.1 — 2026-12-13 — Damping and drive

Damp lifts for the next stroke without releasing old string motion.
Chords of 125 ms or less stop at key-up. Longer gates add grace gradually
up to 120 ms for a connected strum. The sustain pedal still holds notes.
ProtocodusDSP 0.92.0 spreads Overdrive and Distortion across the Gain
control and smooths both ends of speaker fades.
Picked, fretted G, B and high E strings lose a little more energy in
their first 600 ms. Their later decay and open strings are unchanged.

### 3.9.0 — 2026-12-13 — Parallel outputs

Expose ProtocodusDSP 0.90.0's optional DI, amp and cabinet output levels to the Reason wrapper. Existing clients keep the serial signal path by default.

### 3.8.1 — 2026-12-13 — Oversampling after release

A pending quality change could stall playback when the last note faded, even
with the amp and cabinet off. The amp now prepares each supported rate when
the instrument loads. Switching rates clears the old signal and selects
a prepared circuit. This trades extra memory for shorter audio callbacks.

### 3.8.0 — 2026-12-13 — Pick release, fret contact and pickup motion

A hard stroke can now brush the frets on either guitar. A lighter
stroke clears them. The pickup follows the body beneath it, and the
pick releases at the same point in its stroke across sample rates.
The B and high E shimmer more slowly as they sustain. Oversampling
keeps the stretch of the low E and A strings' upper partials.

Changing from pick to fingers during a strum leaves the remaining notes
with the hand that started it. A harmonic follows a playable string
specified in the tab. Palm mutes reach their intended tuning and clear
on reset. The optional string microphone reads four points at a time
where possible, reducing CPU use with the same output.

[Measurements and limitations](Docs/validation/string-contact-2026-12-13.md)

### 3.7.5 — 2026-12-12 — Upper frets keep more of their overtones

On both guitars the plain strings keep more of their upper harmonics
above the twelfth fret. High bends and sustained notes lose less of
their bite as they ring. The wound strings use the same damping as before.

[Measurements and limitations](Docs/validation/fender-2026-12-12.md)

### 3.7.4 — 2026-12-12 — Bends, doubled parts and open strings

Fast pitch automation now moves the tremolo arm even between control
updates. Turning on Double during a bend keeps the two guitars together
and carries over queued pedal and damping changes. Slides onto an open
string release the bend at the nut. A single note after a chord releases
when the player lifts the finger.

Stopping a phrase clears any prepared fret and the preceding chord.
Moving a cabinet microphone or changing capsules during a note now
crossfades the sound. Reversing an amp switch mid-fade is smoother.

### 3.7.3 — 2026-12-12 — Short chords at slow strum speeds

Letting a chord go now cancels the strokes that have yet to reach a
string. A slow sweep could play a high string after the hand had already
lifted and leave it ringing. The sustain pedal still holds the shape.

### 3.7.2 — 2026-12-12 — Low strings, slides and cabinet switching

- Low notes ring longer. Open strings have been tuned again at a normal pick stroke. Reversing a slide before it finishes now lands on the correct fret.
- A release follows the same hand motion between control updates. Muting its sound leaves the next fingering unchanged. Reset restores the open strings after a bend or lift.
- The string mic follows changes in amp delay smoothly and skips empty sections of the string. The cabinet keeps the dry guitar through bypass and starts smoothly at distant mic positions.
- See the [tuning and sustain measurements](Docs/validation/rack-tuning-and-sustain-2026-12-12.md).

### 3.7.1 — 2026-12-12 — Restore switches after automation

- Loading a session now restores each switch to exactly Off or On. Previously,
  a host that wrote 0.25 to an Off switch could read back 0.25 after restoring
  a session with that switch Off.

### 3.7.0 — 2026-12-12 — Bends, string radiation and cabinet microphones

- **String motion.** Large jumps immediately relocate the waveguide split when
  the new delay would run out of history. A reversing bend retargets a split
  still in motion. Dispersion changes can no longer dump a large stored state
  into the string. Invalid strokes leave the sounding note alone.
- **String Mic.** Moving points stay on the physical string through a bend.
  A newly opened fret cannot reuse old acceleration.
- **ProtocodusDSP 0.34.0.** Mic gain, polarity and pan apply once to the room return. This takes
  2.17 dB of extra room send out of a unity pair panned 55% each way. Room
  and spring timing hold through 384 kHz. Changing amp oversampling clears
  the previous cabinet's filter histories.

### 3.6.1 — 2026-12-11 — The String Mic for less CPU

- **String Mic** costs about 40% less at 1x, 30% less at 2x and 25% less at
  4x (the whole engine, mic on, development machine): its sources are made
  and sent to the air four samples at a time. The sound is unchanged, sample
  for sample.

### 3.6.0 — 2026-12-11 — The String Mic hears the wood, and adds on top

- **String Mic** now also hears the neck and the body: their three measured
  modes radiate into it along their length, as the strings do, so it sounds
  of the wood (150 Hz to 1.2 kHz) rather than of the strings' top end alone.
  The wood is 29 dB louder than the strings there; the microphone's output is
  re-pinned so the mic alone still reads −15.5 VU at Level 1, now at 2x and
  4x too (it read 8 and 11 dB louder there before). High up the neck, where
  the measured modes have their nodes, it is much quieter (Known gaps).
- Its **Mix** is now **Level** (0–100%, default 0%): the dry microphone is
  added on top of the rig after the cabinet instead of crossfading it. In
  Double each guitar's microphone sounds on its own side.
- **Double**: on each strike one of the two guitars, chosen at random, plays
  1 to 5 ms late. Before, the second guitar was always the late one, by 4 to
  11 ms.
- Sessions and presets load unchanged (the parameter keeps its id); a session
  that had String Mic above 0% now hears the full rig plus the microphone.

### 3.5.0 — 2026-12-10 — A microphone over the strings, and the cabinet's level

- **String Mic** mixes in a microphone 8 cm above the strings over the middle
  pickup, hearing the air the strings themselves push rather than the coils
  (`Source/DSP/StringMic.h`). Its **Mix** (0–100%, default 0%) crossfades the
  rig with it at the output; **Ø** inverts it. At 100% it plays typical
  phrases at the level the jack alone does, and it is delayed to line up with
  an oversampled amp. Its place was chosen by ear from three (`Docs/decisions.md`).
- **Switching the cabinet on no longer drops the level.** The amp's direct out
  is 2.7 dB quieter and the cabinet 1.3 dB louder: at the defaults typical
  playing reads −11.0 VU with the cabinet and −9.8 VU without (−12.3 and −7.1
  before), and the loudest chords stay out of the red. Over the three amps'
  three channels the cabinet reads −1.2 to +0.6 dB from the direct out, and
  every cabinet as the open 1x12 does (`ProtocodusDSP` 0.28.1). Presets with an
  amp are re-levelled to the new output.
- A clean channel's Master at 0 now silences the amp at any Amp Mix: under
  100% it broke the output before, and raising Master from there burst.
- Old sessions and presets load with the string mic off. With the amp off they
  render as before.

### 3.4.0 — 2026-12-10 — The neck and body as measured, with dead and live frets

- The strings now feel the guitar's wood where a Stratocaster's was measured:
  three modes of neck and body (190, 235 and 432 Hz) with their shapes along
  the frets and their twist across the strings, beside the broad mode at
  130 Hz. Before, the neck gave alike under every fret, in one resonance at
  423 Hz.
- Notes on a dead fret lose their fundamental fast and keep their upper
  partials: on the D string at frets 3 to 5 it is 10 to 14 dB lower after half
  a second. Whole-note sustain on the A to B strings now runs from 1.9 to
  7.5 s over frets 0 to 12 (2.6 to 7.0 s before). Open chords are 4 to 7 dB
  leaner at 160 to 280 Hz once they ring, and an open string rings along
  under a fretted note about 11 dB more.
- Each open string's rest pitch and the amp's input level are set again for
  it (`0.248 V/V`): tuning and the amp's drive are as before.
- Sessions load unchanged. Every note sounds a little different in its decay.

### 3.3.0 — 2026-12-10 — Amp and cabinet Mix, each with a dry phase switch

- **Amp Mix** blends the dry guitar past the amp, into the cabinet (or out, with
  the cabinet off); **Cab Mix** blends what feeds the cabinet past it, straight
  out. At 100% (the default) each section sounds as before; at 0% it is bypassed
  while staying on. The dry guitar is delayed to line up with an oversampled amp,
  so a blend does not comb.
- **Ø** beside `AMP ON` and `CAB ON` inverts that section's dry signal, for
  blends whose parts cancel. It acts below 100% Mix, flipping through silence.
- Adopts `ProtocodusDSP` 0.28.0. Old sessions and presets load at 100% Mix and
  render the same bytes. At 2x oversampling the reported latency is one sample
  less (the engine's decimator reports 15 host samples; a strum measures 15.35).

### 3.0.1 — 2026-12-08 — NaN-safe flux lookup, exact exponential stick-slip & rate-invariant rub roughness

- **NaN & render-buffer safety**: guarded `StratEngine::stepStrings` against `NaN`
  flux-table indices (`!(d >= 0.0f)`), `TeleCoils` bridge gain against `NaN`/`Inf`,
  non-oversampled `StratEngine::process` against non-finite outputs, and
  `StratEngine::process` / `StratPerformer::render` against null or non-positive
  buffer lengths.
- **High-rate & transient waveguide accuracy**: upgraded `StratString` pick-contact
  stick-slip ODE integration to exact `Exp(-g/twoZ)`, moved `rubRough` skin-roughness
  noise onto a fixed 96 kHz clock (`roughClockRate`), and hardened `designLoss` wrap
  roots plus monotonic `>= 0.9999` passive pole-zero fallback (`pole ≈ ±0.9859`).
- **Shared DSP primitives**: adopted `ProtocodusDSP` v0.26.0 (`OnePoleFoh` in
  `TeleCoils`, `QuinticStep`/`QuinticDerivative`, `SettlingGlide`, `Random`,
  `PolyBlep`, and `DesignResonator`).

### 3.0.0 — 2026-12-06 — Pick transient realism, damped chucks, activity-gated rig floor & 14 stereo presets

- **Pick attack & clean releases**: added broadband 7 kHz HPF plectrum contact
  transient, continuous `Player feel` micro-jitter, and clean `[0, 1.08]` release-endpoint
  clamping in `StratString` / `StratPerformer`.
- **Damped chucks**: added broad multi-finger dead-note / funk-chuck damping
  (`deadFingerWidth = 36 mm`, `1.45x` muted pick snap).
- **Activity-gated rig floor**: added jack-level amp and single-coil hum/hiss
  noise floor (`0.85 s` hold, `0.65 s` fade, hum-cancelling Strat pos 2/4 & Tele pos 2,
  live `Player noise` scaling).
- **Factory preset bank**: expanded to 14 balanced wide-stereo presets (adding
  **Slow Strum**, **Gentle Overdrive**, and **Metal Stack**, calibrated around `-12.0 VU`).

### 3.1.1 — 2026-12-02 — Balanced down/upstroke pole orientation, lookahead mute preservation & rapid re-pluck arrest

- **Down/upstroke & legato vertical pole balance**: `StratPerformer::runEvent` and
  `playOnSoundingString` keep alternating/upstroke pick-point and release-time kinematics
  while driving `StratString` with consistent vertical pole magnitude instead of inverting the
  pole-coupled axis on upstrokes, eliminating the 3–6.8 dB upstroke/palm-mute dropout across
  the pickup flux nonlinearity (`02-bridge-twang` and `09-quack-rhythm`).
- **Lookahead mute preservation**: `StratPerformer::prepareNotes` and `EventKind::press` wait
  for an active fretted-note release damper (`~22 ms`) before lifting `damper[1]` to fret the
  next note, eliminating premature hammer-on bleed in tight transitions.
- **Smooth re-pluck arrest & clean release slope**: `StratString` applies an `O(1)`, 1.5 ms
  raised-cosine `arrestGain` (`-12 dB`) and single-pass `bakePickArrest()` when a pick stroke
  meets an already-vibrating string, fixes the `stick` contact lower clamp at `-stickBase`,
  and clamps the release shape to `[0, 1.08]` to eliminate backward kicks on plain strings.
- **Verification**: added regression checks (`testPickContactArrestAndMonotonicStick`,
  `testDownUpStrokeBalance`, `testLookaheadPreservesReleaseMute`, `testRapidRepluckStaysControlled`),
  refreshed preset demos, and re-verified Release, ASan+UBSan, and plug-in format suites.

### 3.1.0 — 2026-12-02 — Per-mic volume, constant-power pan, and phase invert

- **Per-mic mixer controls**: added `Mic L/R Volume` (`-24..+6 dB`), continuous constant-power
  `Mic L/R Pan` (`L100..C..R100`, `-3 dB` center law), and `Mic L/R Phase` (`Ø`) via
  `ProtocodusDSP 0.8.0` (`40` APVTS parameters) and updated the Mic L / Mic R cards in the
  plug-in editor.

### 3.0.1 — 2026-12-02 — Pickup-over-coil attack stability and open-join pluck pitch fix

- **Pick-to-coil self-injection overlap removal**: in `StratString::updatePickOverlaps`
  and `StratString::leave`, subtracted the instantaneous spatial overlap (`coilPickOverlap`)
  between the pick injection kernel and any overlapping pickup tap on velocity readout.
  Eliminates spurious steady-state DC integration into `StratEngine::swing` when picking
  within a few millimetres of the bridge, middle, or neck coil (`02-bridge-twang` and
  `05-in-between` suppressed attacks followed by 40–200 ms swells).
- **Open-string pluck during `openJoinPending`**: in `StratEngine::pluck`, when a fresh
  pluck interrupts an active fretted-to-open join transition, cleared residual bridge fret
  press tension and refreshed pickup geometry before striking the string so rapid fretted-to-open
  notes start on pitch and at full transient level.
- **Verification**: added regression tests in `StratEngineTests` (`testCoilPickOverlapFreeAttack`,
  `testOpenPluckDuringOpenJoin`) and `StratPerformerTests` (`testRapidFrettedToOpenAndLookaheadChordAttack`),
  regenerated preset audio demos, and re-verified Release, ASan+UBSan, and plug-in format suites.

### 3.0.0 — 2026-12-02 — Stratocaster & Telecaster plug-in and ProtocodusDSP amp stage

- **Six-string flagship plug-in**: replaced the legacy eight-string waveguide
  engine (`ElectryEngine`/`ElectryPerformer`/`ElectryFx`) in the VST3/AU/CLAP/
  Standalone plug-in with the six-string **Stratocaster & Telecaster**
  physical engine (`StratPerformer`, `StratEngine`, `StratString`, `StratBridge`,
  `StratCircuit`), keeping `Source/DSP/` JUCE-free C++17 compatible for the
  embedded Rack target.
- **ProtocodusDSP `AmpStage` integration**: refactored `StratAmp` to wrap
  `protocodus::dsp::rigs::AmpStage` (`ProtocodusDSP 0.7.0`), unifying the 3
  channels (`Clean`, `Overdrive`, `Distortion`), 3 cabinets (`1x12 Open`,
  `4x12 Closed`, `4x12 Modern`), dual moveable microphones (`Mic L` / `Mic R`
  type, position, distance, angle) and stereo room into one shared implementation.
- **Plug-in UI, parameters & factory presets**: updated the APVTS layout to 34
  Strat/Tele + Amp/Cabinet/Mic/Room controls, added 10 V-to-full-scale
  (`0.1x`) DAW output scaling matching the `-0.5 dBFS` output limiter, refreshed
  the 6-string fretboard UI and keyswitch keyboard, added 11 curated factory
  presets, and updated all preset demos, editor screenshot and test suites.
- **Safety hardening**: guarded sample-rate and floating-point control paths
  against `NaN`/`Inf` and extreme rates under ASan+UBSan (`DspFuzzReplay`).

### 2.13.0 — 2026-12-02 — Clean fretted releases, biomechanical hands, and SIMD DSP

Reconciled `origin/main` media commits with `2.12.0` (`amp in a room` and
guitar-playable keys) and pinned `External/ProtocodusDSP` to `0.6.0`
(`031580f`). Eliminated the waveguide fretted-release 2–8 kHz click across
[StratString](Source/DSP/StratString.cpp) and [StratPerformer](Source/DSP/StratPerformer.cpp)
via 2.5 ms `fretContact`/damper ramps on `liftFromFret` and an impedance-matched
open join before snapping back to open string length; added regression checks
in [StratStringTests](Tests/StratStringTests.cpp) and [StratPerformerTests](Tests/StratPerformerTests.cpp).

Added 10 ms continuous knob smoothing in [StratAmp](Source/DSP/StratAmp.cpp) for
zipper-free amp automation, upgraded biomechanical left/right-hand voicing and
picking ergonomics (fret-width-aware stretch cost, 4-finger/barre chord
feasibility, position shift speed penalty, closed-voicing continuity,
picking-hand open-string damping on release, and single-note alternate/economy
picking with stroke contour in `StratPerformer`, plus fret-width-aware
`frettingCost` in [ElectryEngine](Source/DSP/ElectryEngine.cpp)), and sped up
hot DSP loops with `Float2`/`Double2` vectorization, Jacobian prediction, and
`FastMath` in [ElectryFx](Source/DSP/ElectryFx.cpp) (L/R delay/diffuser/comb
network, paired `powerTubePairLookup`, `phaseInverterCoupledStep`, and `Exp`/`Log`
compressor gain), keeping `ElectryDSPCxx17`, all 49 DSP `unit` tests, ASan/UBSan,
and `Electry.CpuBudget` under 10% single-core RT across all four factory demos
(`5.73%` Factory Default, `9.55%` Drop-E Metal, `2.92%` Mute / Dead DI, `9.92%`
Blues Rock Lead on Apple M1 Max) without relaxing any quality setting.

### 2.12.0 — 2026-12-01 — An amp in a room, and only a guitar's keys

On the Strat and the Telecaster (the Rack device), the jack can go into an
amp modelled on a Fender Hot Rod Deluxe: its preamp and power amp solved as
their circuits, with clean, overdrive and distortion channels, Gain, Bass,
Middle, Treble, Presence and Master, into a 1x12 open-back combo or a closed
4x12 of G12T-75s or Vintage 30s on a living room's floor. Two microphones,
one for each side, each choose their type (eight), position, distance and
angle; either can be switched off, and the other then feeds both sides.
Room sets how much of the living room they hear, from none (the cabinet
alone) to all of it. The
amp hears the jack at a real Strat's volts, from a published measurement of
single coils, and at its defaults reads on Reason's meter as the jack alone
does (-15.4 VU). Off, both sides are the jack, as before. The compressor is
gone; the limiter stays. The amp, cabinets, room and microphones are
[ProtocodusDSP](https://github.com/protocodus/dsp-shared-lib)'s, now a
submodule in `External/ProtocodusDSP`.

Only the keys a guitar can play sound (owner, 2026-12-01): E2 to C#6 on the
frets, D6 and D#6 as bends past the 21st fret, and harmonics up to C#7. The
keys below E2 and above the guitar, which 2.6.0 played on stretched outer
strings, are silent.

### 2.11.5 — 2026-12-01 — Articulations that work together

Every articulation was played with every other mode (both guitars, every
stroke and palm, a soloed string, lookahead; 5,760 phrases), and six cases
that dropped or mangled notes now play as a guitarist would:

- **Slide after a rest:** a Slide note that follows a let-go note is picked
  where the finger rests and slides, up or down, to its fret. It used to
  slide the stopped string and come out 27 to 30 dB quiet.
- **Repeated notes** under Legato or Slide are picked again; under Slide
  they were silent.
- **The Damp hand** mutes Legato and Slide notes as it mutes any; they rang
  through it.
- **Chords under Bend, Half bend and Slide in** keep every note and their
  shape (each fretted string comes up to its note); one note was lost.
  A chord under Legato is struck, so a soloed string no longer swallows
  one of its notes.
- **Vibrato** plays an open string's note alone at a fret, where the finger
  can rock it; an open chord keeps its open strings.

### 2.11.4 — 2026-11-27 — Stronger legato sustain, pick bite and harmonic/pinch prominence

- **Legato sustain** (`StratPerformer::playOnSoundingString`): spaced hammer-on and pull-off excitation inside the active speaking length, pitch-scaled finger release (`clamp(0.20..0.24 / f0)`), `legatoHammerShare = 0.72`, and `legatoPullOffShare = 0.82` so chained legatos, half-step pull-offs on high frets, and late hammer-ons stay clearly audible.
- **Pick attack on funk chords, dead notes & palm mutes** (`StratString::leave`, `StratPerformer::runEvent`): added plectrum slip-edge snap (`pickEdgeClickDepth = 0.22`), plain-string bevel scrape (`pickPlainScrapeDepth = 0.20`), and stronger wound-string wrap scrape (`pickWrapDepth = 0.24`) with wound-string `palmStretch` compensation past `0.75 ms` and `std::sqrt(palmStretch)` transient energy normalization, gauge-responsive `(0.25 + 1.45 * pick) * (1 - 0.65 * wheel^2)` scrape scaling, and `1.45x` dead/damp chuck force.
- **Natural & pinch harmonics** (`pinchPlacement()`, `harmonicPickAntinode()`, `StratPerformer::runEvent`): pickup-null-avoiding pinch placement (`partials 3..10`), antinode pick placement for both natural and pinch harmonics, and balanced excitation (`1.85x` pinch, `1.40–1.55x` natural harmonic) with crisp release and `touchSeconds = 0.040`.

### 2.11.3 — 2026-11-27 — In-tune palm mutes, 12-TET harmonics and performer fixes

On the six-string guitar, near-saddle palm muting now compensates the damper's
phase advance at the string's damped pole across all strings, frets and sample
rates instead of pulling heavy palm mutes sharp, while keeping unmuted ordinary
playing bit-identical to 2.11.2; the braced palm-mute release duration factor is
re-calibrated to `0.30` of the period for the corrected pitch alignment.
Untabbed harmonics now prefer equal-temperament-aligned open harmonics
(`2, 3, 4, 6`) and artificial octave harmonics before the just 5th partial
(keeping tabbed 5th harmonics intact). Also fixed `StratString::reset()` ring
cursor reset and `LoopTap` wrap contraction determinism, cleared stale
non-glide pending flags in `StratEngine::setFret`, and resolved
`StratPerformer` state bugs around extended-low-key release/damp reset,
strum-grace legato `letGo` cancellation, and `leaveString`.

### 2.11.2 — 2026-11-25 — the fingers ignore the stroke keys

With Fingers latched on the six-string guitar, a chord is plucked from its
lowest string up whatever stroke was latched before: Up and Alternate no
longer turn a finger-plucked chord round. The stroke keys still take the
pick back.

### 2.11.1 — 2026-11-25 — the six-string guitar's limiter starts at −0.5 dBFS

The Strat and Telecaster's output limiter now leaves every sample up to
−0.5 dBFS untouched, where it began at −1.5 dBFS. A direct guitar's pick
attacks stand 9 to 11 dB over its reading on a VU meter, and with the extra
decibel ordinary playing at −11 VU on Reason's channel meter never reaches
the limiter. Only output that went over −1.5 dBFS changes.

### 2.11.0 — 2026-11-24 — Strat and Telecaster pickups as measured on the bench

The six-string guitar's pickups now take their losses from pickups measured
on the bench (Zollner, *Physics of the Electric Guitar*), so the two guitars
differ where a Strat and a Telecaster do. Each Strat coil's magnet rods now
lose 1.0 MΩ across it where they lost 220 kΩ, which no measurement gave: with
every knob at 10 the bridge pickup's resonance stands 5.7 dB over its level
at 200 Hz, at 4.8 kHz, where it stood 2.7 dB over at 4.3 kHz, the neck's
2.4 dB where it stood 0.7, and every position is 2 to 3 dB brighter from 4
to 7 kHz.

The Telecaster's two pickups are now its own. The neck coil sits under its
nickel-silver cover, which loads the coil (320 kΩ, with 150 pF) and shields
it from the strings' field as a first-order lag at 13 kHz: it is 1.8 dB
quieter than a Strat coil and 1.8 dB darker at 8 kHz than it was. The bridge
coil on its steel base plate (340 kΩ) is 2.2 dB louder than a Strat coil and
reaches 4.9 kHz where it reached 4.5. The neck coil is 160 mm from the saddles, by
the body and neck drawings, and the bridge coil slants 15 degrees where it
slanted the Strat's 10. The body's shape and wood change nothing a
measurement can put a number on at the pickups, so the strings, neck and
playing stay shared
([what differs and what does not](Docs/research/strat-and-tele-differences-2026-11-24.md)).

### 2.10.0 — 2026-11-23 — A harder strum is a faster strum

On the six-string guitar a stroke's velocity now sets how fast the pick
crosses the strings: Strum is the pace at an ordinary stroke (velocity 77),
a velocity-127 strum crosses in 0.61 of that time, and a soft one takes at
most twice as long. Single notes still land on their MIDI frames.

### 2.9.1 — 2026-11-23 — Chord changes on the right strings, and Alternate in slow strums

On the six-string guitar with Fretting Lookahead on, a chord change could
land on impossible strings: Slow Strum's C played C3 at the low E's 8th fret
beside open strings, and its D played D3 at the 10th. Chords now take the
shape the fretting hand went ahead to, the same strings they take with the
lookahead off. Alternate now keeps alternating for strokes up to 2 s apart,
so a slow strum goes down and up; before, any stroke more than 0.35 s after
the last was a downstroke.

### 2.9.0 — 2026-11-23 — Strums ring on, and a limiter instead of a soft clip

On the six-string guitar, a strummed chord now rings until the next strum
takes its strings, even when the keys come up a little early: a chord let go
less than 120 ms before the next one, as a sequenced or humanised part
does, no longer mutes its strings in the gap. Two or more strings struck
within 30 ms count as a strum; a single note and a chord let go with nothing
after still stop as before. The output's soft clip from −3.1 dBFS is gone:
a look-ahead peak limiter holds every sample at or under −1.5 dBFS and
leaves everything below it untouched. It adds 2 ms of latency, which the
device reports.

### 2.8.0 — 2026-11-23 — Two more kinds of Artifacts, and no two alike

The Artifacts knob now adds two more kinds of hardware noise: the short
length of string behind the nut, which rings at its own high pitch when a
string is struck, and a loose part on the body that chatters when a hard
strum shakes the guitar past its play. Every artifact event now draws its
own character: each fret contact its window and clearance, each saddle
rattle and nut ring its pitch, damping and level, each loose-part chatter its
pitch and grain. Two identical strokes no longer give the same noise. At 0%
the path is still exactly bypassed, and identical MIDI still renders
identical audio. The six-string Rack guitar is unchanged.

### 2.7.0 — 2026-11-23 — A Telecaster beside the Strat

The six-string guitar can now be a Telecaster: two single coils on a 3-way
switch (bridge, both in parallel, neck) with one master Volume and one
master Tone, on a fixed bridge. Its coils are Fender's Pure Vintage '52 set
(neck 7.2 kΩ and 2.4 H, bridge 6.6 kΩ and 3.8 H); the bridge coil slants
5.4 mm further from the saddles than the Strat's. With no arm, the pitch
wheel bends the last fretted string up and does nothing below centre. The
strings, neck and playing are the Strat's, and the Strat is bit-identical to
2.6.2. A T-style guitar recorded direct checks its broad shape, not its
values ([comparison](Docs/validation/tele-reference-2026-11-23.md)).

### 2.6.2 — 2026-11-23 — Strat physical-model fixes and bit-exact CPU optimizations

Fixed continuous rub leaks across interrupted releases, slides, harmonics, damp
and all-notes-off (`stopRub`), cleared fretted/bend state on open-string
pull-offs and slides, scaled tightly spaced lookahead finger shifts and presses
without dropping contacts or wrapping noise near Nyquist, separated finger vs
plectrum bevel-scrape and contact stiffness across pick gauges, and clamped high
fret and extended-key strike positions after finger/upstroke offsets.

Applied bit-exact DSP CPU optimizations (`DspCompatibility.h`, hot-first
`StratString` layout, packed `Float2`/`Double2` SIMD, compact `StratCircuit`
active subspace with idle skip, mirrored `StratEngine` halfband buffer, and
single-string `StratBridge::solveString`) verified bit-identical across all 7
factory patches at 44.1–192 kHz, with ~3.4% native/arm64 and ~8.1% x86_64
CPU reductions.

### 2.6.1 — 2026-11-23 — no Clear key for the Strat's solos

F#0 (note 18) no longer clears the string solos. It did so while the solos
latched; since 2.5.1 a solo lasts only while its key is held, so letting the
key go does the same, and a reset lets go of every solo. Note 18 is now an
ordinary silent key below the piano.

### 2.6.0 — 2026-11-22 — Every piano key, master tune and resets on the Strat

The Strat now sounds every key from A0 to C8 that is not a keyswitch at its
own pitch. Notes 21 to 23 and 39 play on the low E with its speaking length
made longer, 86 to 108 on the high E with it made shorter, each at the
string's own tension and outside the hand's chord shapes. No guitar has that
range and none of it is fitted to a recording. Notes 40 to 85 are
bit-identical to 2.5.1. `setMasterTune` retunes every string by a host's
master tune, within a control period for a ringing one.

A reset and all-notes-off now let go of held solo keys. Until now a reset
with one held left that string soloed, because its note-off never came. A
reset also keeps finger plucking, as it already kept the articulation and
the stroke that keyswitches latched.

### 2.5.1 — 2026-11-19 — The Strat's string solo lasts while held

The Strat's string-solo keys C0 to F0 no longer latch: a string stays soloed
only while its key is held, and releasing the key gives the note choice back
to every string. F#0 still clears them all.

### 2.5.0 — 2026-11-18 — Legato from the fret, and string solo on the Strat

On the Strat, a hammer-on, pull-off or slide whose previous note ends where
it starts, as a sequencer's back-to-back notes do, now moves from the fret
that note was on. Until now the finger had already let go, so every slide
ran up from the nut and every pull-off played as a hammer-on from the open
string; only notes that overlapped were legato.

The Strat gains string-solo keyswitches: C0 to F0 (notes 12 to 17) toggle
the low E to the high E string, and F#0 (18) clears them. While a string is
soloed every note goes to a soloed string first, re-fretting it when an
earlier key holds it, and to the others only when no soloed string can reach
it or a chord has more notes than soloed strings. The
plug-in's eight-string solo keys (C1 to G#1) now work the same way: a note
the soloed strings cannot take plays where it would without the solo,
instead of being dropped.

### 2.4.9 — 2026-11-14 — MIDI pick timing

Both players in Double mode strike on the same schedule. On both guitar
models, the Strum control sets the spacing between strings. Set it to zero
to play the timing written in the MIDI. Player Feel still varies the pick
contact, fret noise, and pressure on the string.

### 2.4.8 — 2026-11-14 — player feel and string bends

Player Feel varies pick contact and the pressure of a fresh fretting finger.
The six-string Strat also varies friction on wound-string shifts and releases.
Its optional Finger wheel mode pulls the last fretted string upward by up to
two semitones. Lowering the wheel below center still dips the tremolo arm.

### 2.4.7 — 2026-11-14 — palm-muted pick attack on the six-string Strat

Pressing the palm onto the strings now lengthens the pick’s release. The change
is largest on the low strings and tapers toward higher notes and lighter palm
pressure. Clean El. Guitar recordings supplied the attack reference.
[Palm-mute measurements](Docs/validation/strat-palm-mute-2026-11-14.md)

### 2.4.6 — 2026-11-10 — FX Quality is a setting, not an automation target

The plug-in's **Standard / High Quality** selector can no longer be automated
by a host: it chooses the rate the pedal and amplifier run at, and only
controls that change the sound at once are automatable. The parameter keeps
its ID, position and range, so saved sessions load as before and the selector
in the editor works as it did; it no longer appears among a host's automation
targets. New instances and factory rigs still start at Standard, the lower of
the two.

### 2.4.5 — 2026-11-09 — The same Strat for less CPU

The Strat sounds exactly as in 2.4.4, every sample of the seven Rack patch
demos identical, and its heaviest blocks cost about a tenth less: a chord's
retune fits each string's dispersion with its partials' sines taken once, a
palm or finger damps both planes in one vectorisable pass, and a string asked
again for the tuning it already has skips the work. See the
[measurements](Docs/benchmarks/strat-cpu-2026-11-09.md#evening-follow-up-worst-blocks-245).

### 2.4.4 — 2026-11-09 — No tremolo on the Strat's notes, and a steeper velocity curve

Every Strat note swelled and dipped together at 2.5 to 8 Hz over its first
half second, faster on higher notes and deeper on harder strokes, a tremolo
the recorded Strat does not have: the correction added in 2.4.1 that clears a
string's leftover 0 Hz slope rang, and the pickups read the swing. It is now
damped critically on every note: the notes' envelopes stray 0.06 to 0.18 dB
from a smooth decay where they strayed 0.4 to 1.1 (the recorded Strat 0.04 to
0.12), and muted and released strings still fall silent within 2.5 s. Picking
force now grows with velocity to the power 1.275, which the owner chose by ear
between the linear law and the fit to a velocity-layered sample library's
attack pitch: velocity 77 plays as before, 20 is 2.0 dB softer and 127 1.1 dB
louder. See the
[validation](Docs/validation/strat-velocity-and-bleed-2026-11-09.md).

### 2.4.3 — 2026-11-09 — The Strat's pickups hear the string where it runs

The pickups are set with the string held at the last fret, so below it the
string runs higher over them, most of all over the neck pickup: open, it
reads there 5 dB quieter than at the set gap. Notes now get louder up the
neck as on a Strat recorded direct, which rose 2.6 dB more than the model
over frets 0–12 and 4.3 dB more over 0–20 in two sessions, against 0.6 and
1.6 dB now; a second Strat recorded through each pickup has its neck pickup
gain 3.2 dB on its bridge pickup up the neck that the model lacked, −0.6 dB
now. At the low frets the neck pickup plays about 4 dB quieter, the
middle 2.5 and the bridge 1; the coils' bark and the strings' balance keep
their fitted strength. Strat rendering is about 18 % faster with identical
output. See the [pickup height validation](Docs/validation/strat-pickup-height-2026-11-09.md).

### 2.4.2 — 2026-11-09 — Consistent Strat attacks, contacts and queued notes

Repicks keep the previous stroke's force and pickup field in their original
directions, fractional harmonic touches retain their specified resistance,
and an early harmonic release correctly becomes a finite finger contact.
The first explicit upstroke uses its upstroke geometry, and a newer note
taking a string cancels an obsolete delayed strum. Held bends keep their
pickup geometry across fret changes and resets. The unsupported velocity
clip formerly standing in for a fret collision is removed; actual fret
contact still needs a positioned displacement/clearance model. Pickup reads
share spatial addressing between the two vibration planes without changing
their samples. Dispersion fits reuse their fixed phase terms to reduce dense
chord work; factory-score CPU measurements improve in aggregate. See the
[physical audit and keyboard validation](Docs/validation/strat-model-audit-2026-11-09.md)
and the [CPU measurements and limits](Docs/benchmarks/strat-cpu-2026-11-09.md).

### 2.4.1 — 2026-11-08 — Clean string silence, lookahead chords and vibrato handoffs

Muted and released Stratocaster strings now fall to digital silence within two
seconds instead of leaving a −120 dBFS DC tail for twenty seconds: the bridge
saddle bleeds the waveguide loop's low-passed period mean so the 0 Hz standing
slope that dashpots on `r + l` cannot reach decays with the note, and repeated
strokes re-centre their pick-force reference. With Lookahead on, chords prepare
the same strings whatever order their MIDI notes arrive in, queued Bend,
Slide-in, Half-bend and Vibrato gesture keys are read ahead by the fretting
hand, early harmonic releases and re-triggers cancel stale finger-lift events,
and striking a new fretted string while another is mid-vibrato eases the held
string's pitch back to its fret instead of stepping.

### 2.4.0 — 2026-11-07 — A smooth arm and a softer pick attack

The tremolo arm glides between pitch-bend messages instead of jumping to
each one, so a dip or a shimmer sent as a stream of messages moves as a
hand moves it rather than in steps. A message after a pause of more than
0.1 s still jumps. The pick leaves the string a little more slowly, which
takes the over-bright edge off the plain strings' attack: the G, B and high
E's first 50 ms above 1.2 kHz stood 5 to 10 dB over the recorded Strat and
now stand 2 to 6.5.

### 2.3.2 — 2026-11-07 — Quieter palm mutes and bends

Palm-muted notes no longer leave a thin whistle at 2.5 to 6 kHz ringing
after the pick: the palm now lies along 15 mm of string instead of touching
it at one point, which let the partials with a node under it ring on. Bent
notes are let go where they are bent rather than snapping back in tune
with a click and a swoop at every release.

### 2.3.1 — 2026-11-07 — A deeper Vibrato key

The Vibrato key swings each fretted note 30 cents, peak to trough, as the
recorded Strat's vibrato notes do when both are read the same way; 2.3.0
swung 23. Channel pressure's vibrato is unchanged.

### 2.3.0 — 2026-11-07 — Half-step bends

A fourth bend key, **Half bend** (D#1, note 39), strikes each note a
semitone low and bends it up on the same timing as Bend. The recorded
Strat's licks bend a semitone about as often as a whole tone: five of their
twelve bends rise 0.8 to 1.2 semitones, six 1.5 to 2.

### 2.2.1 — 2026-11-07 — Bends and vibrato timed from the pick

The recorded Strat's annotated onsets run about 30 ms ahead of the pick, so
the timings read from them were late. Timed from each note's own attack, a
bend holds the struck pitch for 95 ms and then rises evenly to the note,
10 to 90 % in 0.09 s, as the recorded licks' bends do; 2.2.0's bend set off
at the pick and took twice as long. Vibrato, from the Vibrato key or channel
pressure, starts rocking 32 ms sooner after the pick.

### 2.2.0 — 2026-11-07 — Bends, slide-ins and vibrato on keys

The Stratocaster gains three articulation keyswitches above B0, latched like
the others: **Bend** (C1, note 36) strikes each note a whole tone low and
pushes it up to pitch, fast at first and slowing onto the note, 10 to 90 %
of the way in 0.18 s as the bends in the recorded Strat's licks rise;
**Slide in** (C#1, 37) starts three frets below and glides up at the
recorded slides' pace; **Vibrato** (D1, 38) rocks every fretted note as the
recorded player's median vibrato does, 26 cents at 5.5 Hz, with channel
pressure still able to ask for more. A note too near the nut for the whole
move comes up from its first fret. Electry's Reason Rack Extension still
plays 2.1.0.

### 2.1.0 — 2026-11-07 — In tune together

Chords now play as in tune as single notes. A stabilizer holds the
Stratocaster's tremolo plate, so a chord's fingers or a bend no longer pull
the other strings 1–6.5 cents flat, and the arm still dives and pulls up.
Each string is tuned the way a player tunes it, with a tuner at an ordinary
stroke, so the open strings read within a tenth of a cent where they read up
to 2.3 cents sharp. The fretting hand never does the same thing twice: each
finger lands at its own distance behind the fret and at its own speed, lifts
at its own pace and glides with its own pressure, so the fret ticks, the
releases and the finger glides (with Fretting Lookahead on) differ from note
to note. Fret buzz is not modelled.

### 2.0.2 — 2026-11-07 — In tune up the neck

The Stratocaster is set up the way a guitar tech sets one up: each saddle
moved back and the nut compensated, so its fretted notes play in tune with
its open strings. In 2.0.1 the fretting finger's stretch left every fretted
note sharp, the low E by 13–18 cents and the G by 11–15; now every fret on
every string lands within half a cent of equal temperament, before the
string's own swing adds the cent or two it adds to the open strings too.
The pickups, the pick, the fingers and the harmonic touches sit where the
new setup puts them.

### 2.0.1 — 2026-11-07 — Steadier upper partials

The Stratocaster's pickups hear less of each string's swing along the top:
0.15 of its swing toward the poles, where 2.0.0 heard 0.2. Fitted to the
recorded Strat over every partial to 6.5 kHz instead of the fundamentals
alone, the upper partials no longer shimmer against their twins at 4–6 Hz,
the chorus-like waver 2.0.0 had; ringing notes and chords beat about as the
recording does below 2 kHz, still a little more above it.

### 2.0.0 — 2026-11-07 — A Stratocaster

`Source/DSP/` gains a second instrument, a 1957-style Stratocaster
(`StratEngine`, played through `StratPerformer`): six strings over a floating
tremolo bridge, three single coils on a five-way switch through the
instrument's own wiring (volume, neck and middle tones, the cable and the
amplifier's input), and the two hands that play it — pick or fingers, palm,
strums, slides, legato, harmonics and the fretting hand's vibrato, chosen by
keyswitches C0–B0. The mod wheel lowers the palm onto the strings, to a full
Palm mute at the top; channel pressure adds vibrato. Electry's Reason Rack
Extension 2.0 plays it; the plug-in still plays the 1.2 eight-string engine.

### 1.2.8 — 2026-10-20 — Lines stay in position

A single note may now take a string whose previous note has only a key-up
release tail, so a played line stays at the low frets instead of jumping to
the 14th–20th fret of a thick wound string while the last string rings out.
Open strings no longer alternate with those dark, louder high-fret notes, which
is what made them sound like a different instrument. Sustain-pedal notes, held
keys, MPE bindings and Hammer/Slide continuation keep their strings.

### 1.2.7 — 2026-10-19 — Shared pitch-bend range

The shared player accepts a 0–24-semitone pitch-bend range for the Rack
adapter's front-panel and automation controls, and applies live range changes
to held bends. The default remains ±2 semitones, with existing engine pitch
limits. The plug-in's existing wheel and MPE ranges are unchanged.

### 1.2.5 — 2026-10-18 — Smoother fret handoffs

Picked fret changes use a smoother two-tap fade to spend less time in the
handoff's cancellation region, keeping the existing Contact duration and
stationary pitch endpoints. Repeated picks retain their existing attack.
The remaining midpoint comb notch and hardware-dependent dry-guitar tone
differences are documented in the
[coloration analysis and comparisons](Docs/validation/refret-coloration-2026-10-18.md).

### 1.2.4 — 2026-10-18 — Picked fret transitions

Small picked changes on a ringing string hand off between stationary old- and
new-fret feedback taps, avoiding the unintended pitch sweep from the bend
follower. The handoff retains string, filter and pickup history, with no output
fade or new timing control. Interrupted changes finish their current handoff
before moving to the latest destination. Large jumps retain their existing
choke, including net jumps across unheard same-clock intermediate frets.
Wheel, MPE and vibrato keep their continuous smoothing at both endpoints.
A queued pick retains the preceding Contact's complete wrist state until
arrival, including when a new MPE member takes the same pitch.
See the [fret-handoff validation](Docs/validation/refret-handoff-2026-10-18.md)
for real DI comparisons and the method's limits.

### 1.2.3 — 2026-10-18 — Same-string note handoffs

An older MIDI Note Off no longer stops a newer note after an A → B → A
passage on the same string. Displaced MIDI owners are retained until their
matching ends arrive, so overlapping riffs and repeated notes keep their
intended sustain. Picking-hand repick keys retain their separate ownership.
See the [real DI comparisons and validation](Docs/validation/performance-realism-2026-10-18.md).

### 1.2.2 — 2026-10-17 — String mass, modal fitting and continuous legato

Hammer-ons and slides retain their continuous stiffness fit when the finger
reaches its destination, avoiding a global coefficient jump on a ringing
string. Wound strings now use published XL reference masses for their light
gauges; the heavier gauge morph remains an explicit geometric-similarity
hypothesis. The selected dispersion fitter scores stretched modes rather than
two harmonic anchors; cached trigonometry bounds its extra setup cost.
Saved patches use canonical parameter values so restoring a factory rig
preserves its serialized state exactly without altering live controls.
No release package has been published for this development work.

### 1.2.1 — 2026-10-17 — Click-free bends and slides

Bends, vibrato and slides on a ringing string no longer squeal: the string's
stiffness fit now moves smoothly with its pitch. The editor's **ABOUT** button
shows the version and build. The vendor is now **Protocodus** with the bundle
and CLAP ID `cz.protocodus.electry`; on macOS reinstall over the old build, and
re-insert Electry in CLAP sessions saved with an earlier build.

### 1.2.0 — 2026-10-16 — String voicing, realism corrections and release hardening

Notes prefer unused strings and the lowest fret; picked attacks, sympathetic
strings and low-note sustain are more realistic; malformed host input is
handled safely. The black-metal interface, FX bypass and automated
distribution builds arrived during 1.2.0 development.
[Release notes](Docs/release/release-notes-1.2.0.md).

## Downloads

<!-- build-download-begin -->
**[Download main build 272](https://github.com/protocodus/virtual-instrument-electry/actions/runs/50494207449/artifacts/17314165094)**, built from [`dcc46bf354a9`](https://github.com/protocodus/virtual-instrument-electry/commit/dcc46bf354a9762638ecc65f72effb4a45d22869). It holds the macOS, Windows and Linux packages, `SHA256SUMS` and `BUILD.txt`.
<!-- build-download-end -->

This link downloads the complete binary package set, including the plug-ins and
standalone applications below. GitHub requires sign-in to download workflow
artifacts. Successful builds refresh this link automatically. You can also find
`electry-main-build-<build number>` in the **Artifacts** section of
**[successful Main builds](https://github.com/protocodus/virtual-instrument-electry/actions/workflows/main-build.yml?query=branch%3Amain+is%3Asuccess)**
(older runs use `electry-main-build`).

| Platform | Formats | Package |
| --- | --- | --- |
| macOS — Apple Silicon + Intel | VST3, Audio Unit, CLAP, standalone | Universal ZIP and PKG installer |
| Windows — x64 | VST3, CLAP, standalone | ZIP |
| Linux — x64 | VST3, CLAP, standalone | tar.gz |

Every merge to `main` rebuilds the distributions, screenshot and the rig and
More demos. Each download includes that complete set, source revision and SHA-256
checksums, and remains available for 30 days. Builds also refresh daily.
Package filenames include the workflow run number, for example
`Electry-1.2.1-build.70-macOS-universal.pkg`; the Windows ZIP, Linux tarball and
macOS ZIP use the same version and build number. `BUILD.txt` records the build
number and source commit inside the combined download.

macOS bundles are ad-hoc signed; the PKG installer is unsigned and the builds
are not notarized. Audio Unit is available only on macOS.

---

## How it works

[Build from source](#build) · [Keyswitches and playing controls](#keyswitches-and-playable-range)
· [Host parameters](#host-parameters) · [Sound architecture](#sound-architecture)
· [References and claim boundaries](#references-and-claim-boundaries) · [Known gaps](#known-gaps)
· [Licensing](#licensing)

### Instrument model

Six string voices tuned in standard concert pitch (E2–A2–D3–G3–B3–E4) run
dual-polarisation single-delay-loop waveguides (`Source/DSP/StratString.*`)
with physically derived stiffness dispersion, decay-targeted loop loss,
the neck and body yielding under each fret in their measured modes
(`StratBody`), and clean open-string drain when a fretted note releases. One floating tremolo bridge (`Source/DSP/StratBridge.*`)
couples all six strings in **Strat** mode, while **Tele** switches to a fixed
bridge.

The wood is three modes of neck and body measured on a Stratocaster (190, 235
and 432 Hz), each with its shape along the frets and its twist across the
strings, and one broad fitted mode at 130 Hz. A fret that a mode moves at the
note's pitch is a dead spot: the note's fundamental fades fast while its upper
partials ring on. A fret near a mode's node is a live one. Strings sharing a
moving fret ring each other through it. Each pickup also moves with its
mount. Its signal depends on the string's motion relative to the pole,
with the saddle as the common reference. The bridge pickup follows the
body at a different point under each string because it sits at an angle.

A fretting-hand and picking-hand biomechanical solver (`Source/DSP/StratPerformer.*`)
assigns notes across the six strings (4-fret stretch span, barre continuity,
down/up/alternate/economy picking, velocity-scaled strum sweep across strings,
and palm-mute bridge positioning). Direct pickup coils — three single coils on
a 5-way switch with neck and middle Tone pots on the Stratocaster, or a
covered neck coil and steel-baseplate bridge coil on a 3-way switch with master
Tone on the Telecaster — drive a continuous matrix-exponential state-space RC
circuit (`Source/DSP/StratCircuit.*`) with pickup aperture, flux nonlinearity,
and passive cable/amp loading.

After the guitar jack, **Amp** toggles the shared `ProtocodusDSP` tube
amplifier stage (`Source/DSP/StratAmp.*` wrapping `protocodus::dsp::rigs::AmpStage`):
American, British and California models with Clean, Overdrive and Distortion
channels. **Cabinet** independently enables the 1x12 Open, 4x12 T or 4x12 V
speaker, two microphones with six choices each, and a stereo room.
For the direct pickup signal, start with both sections off. **Amp Mix** and **Cab Mix** blend each section with its
dry signal (the jack past the amp, the cabinet's feed past the cabinet), each
with a **Ø** switch that inverts that dry signal.

**String Mic** is a microphone 8 cm above the strings over the middle pickup,
hearing the air the strings push (`Source/DSP/StringMic.h`). Each string is a
line of dipoles: every point of its waveguide, in both planes, reaches the
microphone by its own delay with the near field's flow (`v'/R²`) and the far
field's sound (`v''/(cR)`), and the guitar's top 9 mm under the strings
reflects it as an image string. So the strings cancel along their length but
at their ends, as strings do, and the high E, faster than sound, radiates as a
line. The neck and the body radiate into it too: each of their three
measured modes (`StratBody`) is a vibrating beam under the strings, an
elliptic cylinder whose sections reach the microphone the same way, with the
neck's taper from nut to joint and the body's width and depth beyond it. It
runs at the strings' rate and leaves through the same decimators as the jack;
its **Level** adds it on top of the rig after the cabinet, delayed to line up
with the amp (in Double, each guitar's on its own side), and **Ø** inverts it.

### Factory presets and quick start

The 19 presets include a direct neck sound and nine pairs of amplified
sounds. **S** selects the Stratocaster and **T** selects the Telecaster.
Each guitar has Clean Studio, Glassy Chime, Funk Quack, Warm Blues,
British Crunch, Vintage Drive, Hot Rod Lead, British Rock and Modern Metal.

1. Load **Init (S-Style Neck)** for a direct Strat neck tone, **S Funk Quack**
   for a two-pickup rhythm sound, or **T British Crunch** for an amplified Tele.
2. Play **E2–C#6** (MIDI notes 40–85, the 21-fret range shown in white on the
   on-screen keyboard).
3. Use octave **C1–D2** (notes 24–38) to select articulations and pick strokes,
   **C0–F0** (12–17) to solo individual strings while held, or click the string
   rows on the live 6-string fretboard to repick held notes.
4. Use **CC 1 (Mod Wheel)** for continuous bridge-hand palm muting across all
   styles, **Channel Pressure** for fretting-hand finger vibrato, **CC 64** for
   sustain hold, and **Pitch Wheel** (or **Finger Bend** / MPE member channels
   2–16) for tremolo arm dives/pull-ups and string bends.

### Keyswitches and playable range

| MIDI note | Key | Function |
| --- | --- | --- |
| 12–17 | C0–F0 | **Solo String 1–6** while held (E2 low string through E4 high string) |
| 24 | C1 | **Sustain** (default ordinary picked note) |
| 25 | C#1 | **Mute** (dead note, fretting hand damps string without fretting) |
| 26 | D1 | **Hammer-on / Pull-off** (legato continuation or tap, no pick noise) |
| 27 | D#1 | **Slide** (glides along the fretboard from previous sounding fret) |
| 28 | E1 | **Natural Harmonic** (midpoint/node touch excitation) |
| 29 | F1 | **Pinch Harmonic** (picking-hand thumb node at `Pick position`) |
| 30 | F#1 | **Bend** (struck a whole tone low and bent smoothly to pitch) |
| 31–33 | G1–A1 | **Down**, **Up**, **Alternate** picking stroke latches |
| 34 | A#1 | **Damp** while held (lays fretting hand across all six strings) |
| 35 | B1 | **Fingers** latch (plucks chords low-to-high without plectrum) |
| 36 | C2 | **Slide In** (slides up into the note from below) |
| 37 | C#2 | **Vibrato** (fretting-hand rock vibrato) |
| 38 | D2 | **Half Bend** (struck a semitone low and bent up to pitch) |
| 40–85 | E2–C#6 | **Playable 21-fret guitar range** (Bend reaches D6/D#6; Harmonic up to C#7) |

Keys outside the mapped ranges are silent so unplayable registers are never
artificially stretched. Without an active MPE zone, Channel 1 Pitch Wheel acts
on the Strat tremolo arm (or bends the last fretted string upward when
**Finger bend wheel** is enabled or **Tele** is selected); in an active MPE
lower/upper zone, member channels bind individually to performed strings using
the declared RPN 0 bend range.

### Sound architecture

- **Waveguide strings (`StratString`)** use two coupled transverse polarisations
  per string. The engine runs at the host rate by default, with 2× and 4×
  oversampling available. Electry supplies each string’s measured decay times,
  winding loss and stiffness. The shared `Filters/WaveguideDesign.h` fits the
  loop filter and dispersion allpasses at the internal rate. Electry compensates
  their phase delay when tuning each note. Releasing a lifted fretted
  note toward an open string smoothly drains the fretted rail before joining the
  nut length so open-string pull-offs avoid a single-sample step click.
- **Performer hands (`StratPerformer`):** Solves 6-string voicings with fret-width
  stretch cost, barre vs individual finger tracking, string-crossing comfort and
  chord continuity, optional 50 ms **Lookahead** (`Lookahead` parameter,
  reported to the DAW), pick scrape/wrap friction (`Pick`, `Pick position`),
  velocity-responsive chord strumming (`Strum`), fretting release noise
  (`Release noise`), and player feel pitch glide/micro-variation (`Player feel`).
  Output passes through a transparent `-0.5 dBFS` look-ahead peak limiter
  (`ProtocodusDSP/Dynamics/OutputStage.h`) configured directly in volts
  (`LimiterSettings::ceiling` at 10 V nominal full scale, scaled by `0.1x` in
  the JUCE plug-in wrapper to `[-1, +1]` DAW full scale).
- **Magnetic pickups and wiring** use the shared `Pickups/MagneticPickup.h`
  to convert two planes of string motion to coil voltage. Electry sets the
  sensing positions, pole gaps and relative levels for Strat and Tele pickups.
  `StratCircuit` models pickup coil resistance,
  inductance, capacitance, shielding cover/baseplate differences between Strat
  and Tele pickups, passive audio-taper Volume/Tone pots, selector switch wiring,
  and cable/amp load in a matrix-exponential linear-ramp state-space step
  (`ProtocodusDSP::circuits::StateSpaceCircuit<9, 3, 1>`).
- **Amp, cabinet, mics and room** use `protocodus::dsp::rigs::AmpStage`
  from ProtocodusDSP 0.89.1. `StratAmp` selects the rig and oversampling,
  with smooth control changes, a bypass fade, two microphone positions
  and stereo room ambience.

### Host parameters

The plug-in exposes 52 automatable controls. **Oversampling** is a separate
non-automatable setting. The table follows the processor's order and shows
the displayed values before a preset is applied.

| # | ID | Name | Range or choices | Default |
| --- | --- | --- | --- | --- |
| 1 | `guitar` | Guitar | S-Style / T-Style | S-Style |
| 2 | `pickupSelector` | S pickup | Bridge / Bridge + Mid / Middle / Mid + Neck / Neck | Neck |
| 3 | `telePickup` | T pickup | Bridge / Bridge + Neck / Neck | Bridge |
| 4 | `volume` | Volume | 0.0 to 10.0 | 10.0 |
| 5 | `toneNeck` | Tone neck | 0.0 to 10.0 | 10.0 |
| 6 | `toneMiddle` | Tone middle | 0.0 to 10.0 | 10.0 |
| 7 | `pickPosition` | Pick position | 25 mm to 250 mm from bridge | 109 mm |
| 8 | `pick` | Pick | 0% to 100% | 50% |
| 9 | `strum` | Strum | 0 (block chord) to 40.0 ms | 8.0 ms |
| 10 | `releaseNoise` | Release noise | 0% to 100% | 50% |
| 11 | `playerNoise` | Player feel | 0% to 100% | 0% |
| 12 | `timingSync` | Timing sync | Off / On | Off |
| 13 | `articulationTiming` | Articulation timing | 0.50x to 2.00x | 1.00x |
| 14 | `fingerBend` | Finger bend wheel | Off / On | Off |
| 15 | `lookahead` | Lookahead | Off / On (50 ms) | Off |
| 16 | `output` | Output level | -24.0 dB to +12.0 dB | +0.0 dB |
| 17 | `ampEnabled` | Amp enabled | Off / On | Off |
| 18 | `cabinetEnabled` | Cabinet enabled | Off / On | Off |
| 19 | `ampModel` | Amp model | American / British / California | American |
| 20 | `ampChannel` | Amp channel | Clean / Overdrive / Distortion | Clean |
| 21 | `ampGain` | Gain | 0.0 to 10.0 | 5.0 |
| 22 | `ampBass` | Bass | 0.0 to 10.0 | 5.0 |
| 23 | `ampMiddle` | Middle | 0.0 to 10.0 | 5.0 |
| 24 | `ampTreble` | Treble | 0.0 to 10.0 | 5.0 |
| 25 | `ampPresence` | Presence | 0.0 to 10.0 | 5.0 |
| 26 | `ampMaster` | Master | 0.0 to 10.0 | 5.0 |
| 27 | `cabinet` | Cabinet | 1x12 Open / 4x12 T / 4x12 V | 1x12 Open |
| 28 | `micLeftEnabled` | Mic L enabled | Off / On | On |
| 29 | `micLeftType` | Mic L type | Dynamic / Large Dynamic / Ribbon / FET Condenser / Tube Condenser / Omni Condenser | Dynamic |
| 30 | `micLeftPosition` | Mic L position | 0.0 cm to 15.0 cm from cone centre | 0.0 cm |
| 31 | `micLeftDistance` | Mic L distance | 1.0 cm to 100.0 cm | 3.0 cm |
| 32 | `micLeftAngle` | Mic L angle | 0 deg to 90 deg | 0 deg |
| 33 | `micLeftVolume` | Mic L volume | -24.0 dB to +6.0 dB | +0.0 dB |
| 34 | `micLeftPan` | Mic L pan | L 100 to R 100 | L 100 |
| 35 | `micLeftPhase` | Mic L phase | Off / On | Off |
| 36 | `micRightEnabled` | Mic R enabled | Off / On | On |
| 37 | `micRightType` | Mic R type | Dynamic / Large Dynamic / Ribbon / FET Condenser / Tube Condenser / Omni Condenser | Dynamic |
| 38 | `micRightPosition` | Mic R position | 0.0 cm to 15.0 cm from cone centre | 0.0 cm |
| 39 | `micRightDistance` | Mic R distance | 1.0 cm to 100.0 cm | 3.0 cm |
| 40 | `micRightAngle` | Mic R angle | 0 deg to 90 deg | 0 deg |
| 41 | `micRightVolume` | Mic R volume | -24.0 dB to +6.0 dB | +0.0 dB |
| 42 | `micRightPan` | Mic R pan | L 100 to R 100 | R 100 |
| 43 | `micRightPhase` | Mic R phase | Off / On | Off |
| 44 | `room` | Room | 0% to 100% | 100% |
| 45 | `spring` | Spring Reverb | 0% to 100% | 0% |
| 46 | `doubleMode` | Double | Off / On | Off |
| 47 | `oversampling` | Oversampling | 1x / 2x / 4x | 1x |
| 48 | `ampMix` | Amp mix | 0% to 100% | 100% |
| 49 | `ampDryPhase` | Amp dry phase | Off / On | Off |
| 50 | `cabinetMix` | Cabinet mix | 0% to 100% | 100% |
| 51 | `cabinetDryPhase` | Cabinet dry phase | Off / On | Off |
| 52 | `stringMicMix` | String mic level | 0% to 100% | 0% |
| 53 | `stringMicPhase` | String mic phase | Off / On | Off |

### References and claim boundaries

| Block | Reference | What Electry implements | Precise claim |
| --- | --- | --- | --- |
| String core | Karjalainen, Välimäki and Tolonen single-delay-loop waveguides | Six strings (E2–E4), each with two coupled polarisations, third-order Lagrange fractional delays, `B`-derived allpass dispersion and decay-targeted loop loss | Real-time SDL string synthesis calibrated against open and fretted Strat DI measurements; not a finite-element string solver |
| Floating bridge & dead spots | Fender synchronized tremolo mechanics; Fleischer, *Schwingungen elektrischer Gitarren* (2001, mode shapes and nut conductances of a Stratocaster); Fleischer and Zwicker, *Dead Spots* (1996) | Shared string-tension bridge solve (`StratBridge`); three measured modes of neck and body with their shapes under every fret and string, and one broad fitted mode, solved with the strings each sample (`StratBody`) | One measured guitar's three lowest neck modes read from published plots; not a modal survey of the whole instrument, and other guitars' dead spots sit elsewhere |
| Pickups & wiring | Zollner (*Physics of the Electric Guitar*) coil bench measurements; Down's/Hawley's Strat & Tele coil geometry | Strat 5-way and Tele 3-way coil inductance/capacitance/loss with continuous matrix-exponential pot/cable integration (`StratCircuit` / `ProtocodusDSP::circuits::StateSpaceCircuit`) | Bench-informed lumped pickup circuit plus nonlinear string flux; not a 3D magnetic finite-element model |
| Tube amp, cabs, mics & room | `ProtocodusDSP` `rigs::AmpStage` (`External/ProtocodusDSP`, `0.89.1`) | 3-channel tube amplifier with selectable oversampling, 3 speaker cabinets, 8 microphone capsules with off-axis/proximity placement and stereo room FDN | Circuit-informed real-time amp and room simulation; not a component-tolerance capture of a specific hardware unit |
| String mic | A cylinder moving across its axis as a line of dipoles (its potential flow, derived in `StringMic.h`), with the top as a rigid plane | Every waveguide point of both planes, and 81 sections of the neck and body for each measured mode, as a retarded near- and far-field dipole with its image; checked against the exact retarded integral within 0.64 dB up to 5 kHz for the strings and 0.3 dB for the wood (`Electry.StringMic`) | The strings' and the wood's own air, 8 cm over the middle pickup; not a measured guitar's directivity |
| Output stage | `ProtocodusDSP/Dynamics/OutputStage.h` shared look-ahead limiter | 2 ms look-ahead peak ceiling at `-0.5 dBFS` (`LimiterSettings::ceiling` at 10 V nominal full scale; `0.1x` DAW scaling in the JUCE plug-in) | Clean transient peak protection below full scale without soft-clip saturation |

## Known gaps

- **Playing technique.** The 50 ms preview can anticipate a single
  connected descent of up to three frets on the same MIDI channel.
  Barre contacts, skipped-string costs and the 300 ms economy window
  approximate one player's reach. The extra pick travel of up to 2.5 mm
  and single-note load variation of up to 3% are voicing estimates.

- **Telecaster specimen measurements:** The Telecaster shares its string decay
  and neck behavior with the Stratocaster; its bridge inductance (`2.68 H`),
  bridge sensitivity (`+0.7 dB`), and `0.022 µF` tone capacitor were chosen by
  measurement and listening against a '58 Telecaster DI library, while bridge
  winding capacitance and steel bridge-plate eddy losses remain estimates.
- **Changing guitar onto the middle coil.** The Telecaster has no middle
  coil, so on a live switch to Stratocaster the exposed middle coil's
  flux integrator is seeded directly from the current string displacement
  profile (`StratString::displacementAt`) rather than starting from zero;
  prior derivative history before the switch still reflects the instantaneous
  handoff.
- **Two-plane partial beating.** The plain strings now have different
  effective lengths for the two planes based on wire stiffness. The
  fastest beating is closer to the recorded Strat. Its depth and rate
  still vary by note, especially on the G. The model still predicts
  a split proportional to frequency for each individual string.
- **Velocity curve & artifacts:** Pick velocity exponent (`1.275`) is set by ear
  between downstroke and upstroke fitted curves pending multi-layer direct Strat
  captures; behind-nut ring and loose-hardware chatter levels are procedural estimates.
- **Neck and body:** The three measured modes are one Stratocaster's, read
  from Fleischer's published plots; nothing is measured behind the bridge, on
  the headstock or above 500 Hz. The earlier provisional `130 Hz` broad mode
  has been retired after three DI libraries confirmed faster-than-real `C3`/`D3`/`G2`
  decay with it active. Individual sympathetic lines and wire losses
  need a joint fit. The vibrato block's give at the saddles and the neck's
  58 Hz mode are omitted. The pickups follow the three measured shapes.
  Flex in their mounts is unknown.
- **Fret contact.** One compliant contact at the last fret represents
  the row under the speaking string. The gap follows the setup. The
  stiffness estimate comes from the bass model and scales with the
  remaining length of fretboard. Individual uneven frets and neck relief
  are outside this approximation.
- **Amplifier calibration:** `AmpStage` gain staging rests on nominal single-coil
  jack voltages (`0.248 V/V` scaling from jack to amp input) and matched studio
  microphone radiation rather than a side-by-side re-amp capture of a single physical combo.
- **String mic, body and neck:** Only the three measured modes radiate into
  it, as beams that bend without twisting: their twist across the strings,
  the broad 130 Hz mode (it has no measured shape), the body behind the
  saddles and the top's own plate modes are left out. The neck and body are
  elliptic cylinders of typical Stratocaster dimensions, not a measured
  guitar's, and each section radiates as a piece of an infinite one, which
  overstates the ends. Their sound feeds back into the strings only as it did
  before, through the modes at the frets, not through the air.
- **String mic up the neck:** The wood moves only where a note drives its
  modes: the measured 190 and 235 Hz modes have their nodes near frets 15 and
  16, and the three barely move at the saddle (`StratBody`). A chord there
  gives the microphone about 25 dB less than the same chord in open position,
  where it reads as loud as the jack. The broad 130 Hz mode, which would fill
  this in, has no measured shape and does not radiate.
- **String mic CPU** in an earlier 3.6.0 Init measurement on an M1 Max
  averaged 9.7% at 1×, 24.3% at 2×, and 61.5% at 4× (`48 kHz`); after 3.12.5
  vectorization and single-entry scatter optimizations (`8.36%` at `1×`,
  `18.55%` at `2×`, `43.69%` at `4×` at `48 kHz` in our 1.25 s benchmark),
  `96 kHz` at `4×` still exceeds one real-time core (`119.76%`), so Level 0
  skips the string microphone by default.
  See [measurements and limitations](Docs/validation/string-contact-2026-12-13.md#string-microphone-cpu).
- **String mic aliasing and droop:** At 44.1 and 48 kHz every rail sample is a
  point, so the high E's line also carries its 21.4 kHz grating lobe; the
  backward differences and interpolated delays droop 0.64 dB by 5 kHz.

## Build

Clone with `--recursive` (or run `git submodule update --init`) so
`External/ProtocodusDSP` is populated.

JUCE-free C++17 DSP core, unit, pick audio and output level tests, fuzz replay and tools

```bash
cmake -S . -B build-dsp -DCMAKE_BUILD_TYPE=Release \
  -DELECTRY_BUILD_PLUGIN=OFF -DBUILD_TESTING=ON
cmake --build build-dsp --parallel
ctest --test-dir build-dsp --output-on-failure -L unit
ctest --test-dir build-dsp --output-on-failure -L audio
```

Full JUCE plug-in (VST3, Audio Unit on macOS, CLAP, Standalone), processor tests,
preset demo renderer, CPU budget and screenshot checks (JUCE 8.0.14 and
clap-juce-extensions are fetched at pinned commits; pass
`-DELECTRY_JUCE_PATH=/path/to/JUCE` to reuse a local checkout):

```bash
cmake -S . -B build-plugin -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build-plugin --parallel
ctest --test-dir build-plugin --output-on-failure
./build-plugin/RenderElectryPresetDemos --jobs 4 Docs/audio/midi build-plugin/demos
./build-plugin/RenderElectryPresetDemos --more --jobs 4 Docs/audio/midi/more build-plugin/demos/more
```

`Tools/write_preset_midi.py` generates `Docs/audio/midi/`; rerun it only when
intentionally updating demo phrases (`--check` verifies exact sync).

Sanitized DSP & plugin test build (ASan + UBSan):

```bash
cmake -S . -B build-san -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DELECTRY_BUILD_PLUGIN=OFF -DELECTRY_ENABLE_SANITIZERS=ON
cmake --build build-san --parallel
ctest --test-dir build-san --output-on-failure
```

libFuzzer coverage-guided DSP harness (Clang with libFuzzer):

```bash
cmake -S . -B build-fuzz -DCMAKE_CXX_COMPILER=clang++ \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo -DELECTRY_BUILD_PLUGIN=OFF \
  -DELECTRY_BUILD_TOOLS=OFF -DBUILD_TESTING=OFF -DELECTRY_BUILD_FUZZER=ON
cmake --build build-fuzz --target ElectryDspFuzz --parallel
mkdir -p build-fuzz/corpus
./build-fuzz/ElectryDspFuzz build-fuzz/corpus -max_total_time=120 -max_len=4096
```

## Licensing

Electry's source is available under the [PolyForm Noncommercial License
1.0.0](LICENSE): you may read, study, change and share it for any non-commercial
purpose, but not sell it or use it commercially. Official Protocodus builds
carry an additional permission in the same file to use them for any purpose,
including making music commercially. Commits made before this licence change
were published under MIT and remain so. JUCE is used under its own terms (a JUCE
8 Starter licence in official builds) — see `THIRD_PARTY_NOTICES.md`. No guitar
performances, sample libraries, neural-network weights or third-party presets
are included. The sole bundled third-party audio-derived data is the CC0
1,024-sample cabinet-impulse prefix identified in `THIRD_PARTY_NOTICES.md`.
