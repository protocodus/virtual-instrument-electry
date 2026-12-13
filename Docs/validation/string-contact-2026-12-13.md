# Pick release, fret contact and pickup motion

Electry 3.8.0 compared with 3.7.5 at `7b81d1c`. Both versions use
ProtocodusDSP 0.35.2. These are engineering checks. A listening choice
is still open.

## What changes in a stroke

The grip follows the same spring until the tip slips. Inverting the
spring trajectory locates the slip inside the sample. The edge and
winding tones taper as their instantaneous frequency approaches the
Nyquist limit. A seeded pick texture now runs at 48 kHz and uses cubic
interpolation at the string clock. A pole still spans 2.2 mm on either
side of its centre even when a flank lies more than two rail samples
away. The finger stroke has no plectrum texture.

`testFractionalSlip` checks both directions against the analytic
solution, including a release that finishes within the slip sample.
`testPickClock` subtracts a dry stroke from one with texture. With
the spatial taps on grid points, the 2× and 4× textures have 0.9997
and 0.9995 times the 1× energy. In 3.7.5 those clocks drew different
noise sequences. `testPhysicalPickupWidth` checks both planes.

## A string over the frets

The line from the saddle to the nut or stopped fret sets the available
clearance at fret 21. A single contact stands for the remaining row.
It acts only towards the board. The quadratic spring uses the bass
model's estimated relaxation time of 3 ms at 1 mm on an open string.
Its stiffness falls in proportion to the remaining length over frets.
The rail samples used to read velocity also receive the reaction in
the same proportions. The implicit step prevents a fixed crown from
supplying energy. A lifted finger and the final fret disable contact.

At frets close to the stop, the end filters take up some of the physical
string length. Interpolating to the stopped end avoids switching off
early. The model approximates a smooth board. A guitar with a high fret
or a different setup can buzz on other notes.

The three measured body modes move the pickups relative to the saddle.
The fitted bearing loss has no shape and cannot move a pickup. The
string microphone still reads the rails. The small body solve reuses
its factors while the exact load is unchanged. Before adding the other
contact changes, enabling that reuse alone produced identical floats
on 64 strokes at each of 44.1, 48, 96 and 192 kHz. `testPickupMounts`
checks chord changes, rate changes and the physical mode projections.

## Rate comparison

Play the six open strings through the bridge pickup at velocities 70,
102 and 127 and pick settings 0, 0.5 and 1. Use 1×, downstrokes and
a 109 mm hand position. Resample to 48 kHz, align at 8% of peak and
sum the power of 25 ms Hann spectra over the first 80 ms. The table
compares 48 kHz with the same 54 strokes at 192 kHz in dB.

| Band | Median absolute difference, before → after | Largest difference, before → after |
| --- | ---: | ---: |
| 50–800 Hz | 0.10 → 0.02 | 0.35 → 0.17 |
| 0.8–2.5 kHz | 0.08 → 0.04 | 0.42 → 0.22 |
| 2.5–6 kHz | 0.54 → 0.13 | 2.94 → 0.46 |
| 6–12 kHz | 1.92 → 0.70 | 13.51 → 1.72 |
| 12–18 kHz | 6.88 → 4.52 | 17.61 → 11.27 |

In a second sweep of 15 open and fretted positions, nine velocities
from 63 to 127 and the four rates above, the largest change across
eight velocity steps in 1.2–2.5 kHz was 2.56 dB. A trial with the
whole row's stiffness at every fret jumped by 7.6 dB on the high E.
The largest 2.5–6 kHz difference against 192 kHz was 0.60 dB after
scaling the row. The comparison covers the first 150 ms.

## Recorded guitars

The [EGFxSet clean Strat recordings](https://zenodo.org/records/7044411)
([project](https://egfxset.github.io/), CC BY 4.0) supply all five
switch settings, six strings and frets 0–21. Of 660 takes, the neck
pickup's `6-9.wav` reads about 109 cents above its label over 45–345 ms.
The aggregate excludes that take. The [45 Player Telecaster neck
notes](https://www.reddit.com/r/trapproduction/comments/nyg00e/free_guitar_one_shots_fender_telecaster/)
by Frequent_Blueberry_9 cover E2–C6. Each fundamental is within 26
cents of the label. Electry chooses the string on the Tele takes since
the recordings do not identify it. No audio from either set is shipped.

Use the dry performer at 48 kHz, the matching pickup, a downstroke
and the middle pick setting. Compare harmonics 1–8 in a Hann window
20–180 ms from onset, in dB relative to 50–1200 Hz in the same window.
Sum power within 2.7% of each nominal harmonic, with a minimum radius
of 19 Hz and a cap of 42% of the fundamental. The table reports median
absolute error across the note and harmonic pairs.

| Recording | Assumed velocity | 3.7.5 | 3.8.0 |
| --- | ---: | ---: | ---: |
| Strat, 659 takes | 77 | 3.69 dB | 3.69 dB |
| Tele, 45 takes | 50 | 3.47 dB | 3.40 dB |
| Tele, 45 takes | 77 | 3.18 dB | 3.12 dB |
| Tele, 45 takes | 105 | 3.14 dB | 3.20 dB |

The strongest result is consistency across render rates. The recordings
show small, mixed changes in spectral balance. On the Strat, harmonics
above −32 dB relative to the reference band move from 3.07 to 3.04 dB
median error. In the first 75 ms the 8–12 kHz band moves from 8.38 to
8.59 dB median error. The recordings do not identify the player's force,
plectrum or exact picking position. No global gain or tone adjustment
was fitted to these differences.
