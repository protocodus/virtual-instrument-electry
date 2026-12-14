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
| 50–800 Hz | 0.10 → 0.01 | 0.35 → 0.14 |
| 0.8–2.5 kHz | 0.08 → 0.03 | 0.42 → 0.22 |
| 2.5–6 kHz | 0.54 → 0.11 | 2.94 → 0.44 |
| 6–12 kHz | 1.92 → 0.69 | 13.51 → 1.66 |
| 12–18 kHz | 6.88 → 4.39 | 17.61 → 10.83 |

In a second sweep of 15 open and fretted positions, nine velocities
from 63 to 127 and the four rates above, the largest change across
eight velocity steps in 1.2–2.5 kHz was 2.38 dB. A trial with the
whole row's stiffness at every fret jumped by 7.6 dB on the high E.
The largest 2.5–6 kHz difference against 192 kHz was 0.57 dB after
scaling the row. The comparison covers the first 150 ms.

### Repeatable pick audio check

`ctest --test-dir build-dsp -R Electry.PickAudio -V` plays those same
54 downstrokes through each guitar at 48 kHz, first at 1× then at 4×.
This includes the actual decimator and needs no external recording.
Start at the first sample above 8% of the peak. Sum the first 80 ms
of power in 25 ms periodic Hann windows, 320 samples apart, with
2,048-point transforms. Compare each stroke to its own 1× render.

| Band | Maximum change on S, 3.7.5 → 3.8.0 | Maximum change on T, 3.7.5 → 3.8.0 |
| --- | ---: | ---: |
| 50–800 Hz | 0.35 → 0.14 dB | 0.35 → 0.14 dB |
| 0.8–2.5 kHz | 0.43 → 0.21 dB | 0.44 → 0.20 dB |
| 2.5–6 kHz | 2.93 → 0.43 dB | 3.75 → 0.43 dB |
| 6–12 kHz | 13.51 → 1.65 dB | 12.98 → 1.75 dB |

In 3.7.5 both guitars changed most with the heavy pick, on A at
velocity 102 for 2.5–6 kHz and D at 127 for 6–12 kHz. In 3.8.0 the
largest differences in those bands occur with the thin pick at 127
on the high E and B respectively. The test allows 0.25, 0.35, 0.75
and 2.5 dB in ascending order. These are regression limits for this
model. They say nothing about how listeners rank the two versions.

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
| Tele, 45 takes | 50 | 3.47 dB | 3.02 dB |
| Tele, 45 takes | 77 | 3.18 dB | 3.01 dB |
| Tele, 45 takes | 105 | 3.14 dB | 2.85 dB |

On the Strat, harmonics above −32 dB relative to the reference band
move from 3.07 to 3.01 dB median error. In the first 75 ms the
8–12 kHz band moves from 8.38 to 8.56 dB median error. The recordings
do not identify the player's force, plectrum or exact picking position.
No global gain or tone adjustment was fitted to these differences.

## Beating on a held note

The [earlier measurements](../plans/twin-split-2026-11-07.md)
found faster beating in the upper harmonics than in a recorded Strat.
Grouping the EGFxSet takes by string shows why a single high-frequency
correction could miss. On the neck pickup the G beats at about 4.5 Hz
in 2–4 kHz, the B at 2.1 Hz and high E at 1.3 Hz. The number of
sustained partials in this band is small, especially on the G.

A plain wire bends into a support over a length of order
`sqrt(EI/T) = L sqrt(B)/π`, where E is Young's modulus, I the second
moment of area, T tension, L the open length and B the inharmonicity
constant. [Fletcher's stiff-string analysis](https://howtotunepianos.com/wp-content/uploads/2019/07/Harvey_Fletcher_Inharmonicity_JASA_V36_N1_Jan_1964.pdf)
compares ideal pinned and clamped ends. Our estimate assumes the two
directions of motion differ by the same fraction of that length for
each plain gauge at nominal tension. The reference shortening of
0.66 mm on G gives 0.40 mm on B and 0.23 mm on high E. Leave the
wound strings at 0.66 mm. The winding contacts the support through
its wrap. These are effective lengths, not measured saddle dimensions.

To check the rate, use the same 659 recorded notes and downstrokes as
above. Locate each partial in a 100 ms Hann transform every 10 ms,
within 0.38 fundamentals of the stiff-string frequency. Track its
strongest average bin from 0.15 to 1.55 s after onset. Require a level
above −66 dB early, above −79 dB late and at least 13 dB above the
bins 30 Hz either side late, in all three renders. Levels refer to
each note's peak with the window normalised to unit sum. Remove a
quadratic trend in dB. Take the largest line from 0.6 to 12 Hz in
the windowed envelope and the RMS modulation in the same band.
Zero-padding places the frequency samples 0.05 Hz apart. The
1.4 s window has much coarser resolving power.

| Partial band | Common partials | Median absolute beat-rate error, before → after | Median absolute depth error, before → after |
| --- | ---: | ---: | ---: |
| 80–500 Hz | 970 | 0.15 → 0.15 Hz | 0.27 → 0.25 dB |
| 0.5–1 kHz | 1,029 | 0.35 → 0.30 Hz | 0.71 → 0.71 dB |
| 1–2 kHz | 796 | 0.90 → 0.45 Hz | 0.62 → 0.60 dB |
| 2–4 kHz | 311 | 2.30 → 0.65 Hz | 0.53 → 0.63 dB |

All five pickup settings improve on upper beat rate. The four settings
other than the neck account for 248 of the 311 upper partials. There
the error drops from 2.40 to 0.65 Hz, while the error in depth grows
from 0.45 to 0.59 dB. Upper partials that fade quickly are missing
from this comparison. The model still predicts a linear split within
each string. Pickup sensitivity and the individual losses of the
planes remain uncertain. `testSecondPlane` checks the physical split
and decay on four strings, including the B, at the same tolerances.

## Oversampling and tuning

With four first-order allpasses per string, a coefficient of −0.95
limits each section to 39 samples of delay at DC. The open low E
needs about 90 samples at a 384 kHz string clock. Extending the fit
to −0.995 restores the same model at 4× on a 96 kHz host. The open
low E's 14th partial moves from 21.3 to 0.1 cents flat at that rate.

`testOversampledWoundPartials` first searches between neighbouring
harmonics. A ±3 Hz search around the ideal pitch can miss a detuned
partial entirely. The open E's 14th, the E's ninth at fret 12 and
the A's 13th at fret 12 differed by up to 41.255 cents from 48 kHz at
192 and 384 kHz. The new maximum is 0.004 cents. This measures rate
consistency. The four sections still approximate the ideal stiff string.

With the new tuning and contact unchanged, reading the two planes of
each wide pickup tap together matched the scalar read sample for
sample on 240 renders. These cover six strings, frets 0, 5, 12 and
19, velocities 80 and 120, and 44.1, 48, 96, 192 and 384 kHz in
an arm64 Release build.

## String microphone CPU

The strings feed the microphone in groups of four adjacent points
or four points two rail cells apart. At either ring wrap, a short
tail uses the original scalar calculation. The grid, gains, acoustic
delays and sample clock are unchanged. `checkRailReads` compares
the results through wraps and a retrigger at 192 kHz.

Compared with the scalar reads in `73e4840`, 126 stereo renders were
byte-identical. At 48 kHz, all 19 Rack patches ran at 1×, 2× and 4×
with mic level zero and again with pitch bends, mic level changes and
a polarity change. Init also ran at 44.1, 88.2, 96 and 192 kHz with
the mic on, requesting each factor. The string clock caps at 384 kHz.

Time the entire Init patch with the mic at 100%, a three-note chord,
five single notes and a mod-wheel change. The Rack test host used
64-frame buffers and 1.24 seconds of music, built for arm64 with
Clang `-O2 -ffp-contract=off` on an M1 Max. Each row gives the median
of five runs at 48 kHz or three at 96 kHz in alternating order after
a warm-up. CPU is render-thread time as a percentage of one core.

| Host and factor | Mean, scalar → grouped | 99th percentile, scalar → grouped |
| --- | ---: | ---: |
| 48 kHz, 1× | 9.88% → 9.70% | 11.02% → 10.79% |
| 48 kHz, 2× | 26.55% → 24.32% | 29.31% → 26.66% |
| 48 kHz, 4× | 67.80% → 61.52% | 75.11% → 68.24% |
| 96 kHz, 4× | 183.89% → 176.33% | 206.26% → 198.76% |

4× at 96 kHz with this microphone exceeds one core. Even 4× at 48 kHz
can miss deadlines under competing load. In a separate run during a
multithreaded test, the median block took 70% of a core before and
63% after, yet both runs had blocks over 100%. For live use, start
with the mic off or at 1× and measure the actual song.
