# Electry 3.7.2 tuning and sustain

The guitar supplies both the direct jack and the amp. These checks use the
same DSP files as the Reason device. No recordings are distributed.

## Low strings

Three measured neck modes now contribute 1.08 dB/s of mean extra loss
relative to the old 423 Hz mode over 21 playable fundamentals below 160 Hz.
The original broad mode contributes another 4.22 dB/s. The earlier fit
considered sympathetic lines as well as decay. Its combined loss differs
from the 2.8 dB/s mean residual it was intended to help close.

I tested two ways to account for the added modes while preserving their
individual measured shapes, conductances and widths. Keeping the original
total bearing loss gives 2.74e-3 s/kg for the broad mode. Matching the
earlier residual in the first-order bearing model gives 1.50e-3 s/kg.
The table reports mean absolute error in fundamental decay in dB/s.
The analytical test checks the bearing model. These separate measurements
decided which value to use.

| Recorded notes | Original 3.68e-3 | 2.74e-3 | 1.50e-3 |
| --- | ---: | ---: | ---: |
| Clean El. Guitar, 96 downstrokes | 3.58 | 2.86 | **2.43** |
| Clean El. Guitar, 96 upstrokes | 5.80 | 5.05 | **3.96** |
| '62 Reissue Stratocaster, soft | 10.14 | 9.44 | **8.46** |
| '62 Reissue Stratocaster, medium | 5.16 | 4.30 | **3.30** |
| '62 Reissue Stratocaster, loud | 8.95 | 8.10 | **6.94** |

For this comparison only the broad mode changed. Render every string at
frets 0–12 at 48 kHz, neck pickup, force 1 N, 130 mm from the saddle,
100 µs release. Use MIDI 40–51, the 21 string and fret combinations
below 160 Hz. Read the recorded notes at their native rate, aligned to
the first sample over 8% of the peak. Measure fundamental amplitude with
a 100 ms Hann window at nominal pitch every 25 ms from 150 to 1600 ms.
Fit a line in dB. Take medians per MIDI pitch across the available
fingerings and takes, then average the absolute differences over matching
pitches. The clean set has eight pitches and the '62 has four per layer.

These libraries include notes that swell, and the playing hand, strings,
pickup and processing differ. The numbers compare the candidates on the
same excerpts. They do not establish an exact match to a specific instrument.
Removing the broad mode entirely improved some decay errors further,
but discarded the measured low-frequency coupling and missed the bearing
loss target. Its strength on individual sympathetic lines remains unverified.

## Pitch, releases and switches

A D4–G4–E4 slide, with the turn after 80 ms, could leave the speaking
length between frets. The performer now keeps the continuous finger travel
separate from the physical stopping fret. The regression estimates the
frequency from the audio with lookahead both enabled and disabled.

At velocity 77, the open-string tuning check reads the fundamental from
400 to 800 ms. Each open string was tuned again after the neck change.
At velocity 90, testing frets 1–19 on all strings showed that the softer
end of the measured contact range best matched the wound strings on the
first, repeatable release. Later strokes still draw from the original range.
An immediate return to the open string after lifting was rejected. It cut
the median release by about 50 dB in 20 ms, against the historical direct
recording's 26–30 dB.

The string microphone now changes its compensation delay over 10 ms and
can reverse that change. The shared amp keeps its dry branch active through
cabinet bypass. Tests cover mono and Double and include far microphones.

## Results in the Reason adapter test host

The 14 slide takes included three host rates (44.1, 48 and 96 kHz),
1×, 2× and 4× configurations, isolated strings and automatic fingering.
The pitch of the held E, measured 100–550 ms after its target onset,
ranged from −62.8 to +32.0 cents before the fix and −0.1 to +0.5 after it.

Across MIDI 40–85 at 48 kHz, 1× and velocity 77, the 350–800 ms pitch
error was 0.45 cents RMS on the S-style guitar and 0.48 on the T-style.
The largest errors were 2.17 and 2.28 cents at MIDI 54. At velocity 127
the hardest attacks in a 12-note sample started up to 10.22 cents sharp
and settled within 4.20 cents. The strings still sharpen under a hard
stroke. The test host runs the adapter and DSP, without Reason's mixer.
