#include "StratPerformer.h"
#include "DspCompatibility.h"
#include "ProtocodusDSP/Control/Smoother.h"
#include "ProtocodusDSP/Math/Builtins.h"
#include "ProtocodusDSP/Math/FastMath.h"
#include "ProtocodusDSP/Math/RandomBits.h"

namespace electry
{
namespace
{
namespace control = protocodus::dsp::control;
namespace math = protocodus::dsp::math;
constexpr double pi = math::kPi;
constexpr int openNote[StratEngine::stringCount] = {40, 45, 50, 55, 59, 64};

bool stringTakes(int s, int note) noexcept
{
    return note >= openNote[s] && note - openNote[s] <= StratPerformer::frets;
}
constexpr double scale = StratString::scaleMetres;

// The hand's force on the pick, from the lightest stroke that still slips off
// the pick at 1/20 of full. The ordinary stroke, velocity 77, is measured by
// its pitch glide: a string
// swinging harder is stretched further and starts sharper, by what its
// steel, length and tension say (StratString::setTuning), so a recording's
// glide gives its stroke's force. A Strat recorded direct (IDMT-SMT-Guitar
// dataset 1, neck pickup, 74 of its 78 notes) starts 2.1 cents sharp over
// 15 to 60 ms against 0.4 to 0.8 s (median), and this model's ordinary
// stroke of 1.88 N starts 2.1; at least absolute error the recording glides
// 0.95 of the model's (0.65 to 1.05 over 90 % of resamples), a stroke of
// 1.83 N (1.5 to 1.9). It is harder than the 1.4 N a push from nothing
// gave: the share the pick holds at rest (below) leaves the string less to
// swing with. The same Strat's dataset 2, 118 notes of fret runs recorded
// apart, gives a stroke 0.86 times as hard, and the glide grows along the
// neck there as it does here (the G and B 1 to 2 cents low on the neck, 5
// to 9 at frets 15 to 20). The fit took the plate floating; held by the
// stabilizer (StratBridge) the same stroke glides 1.26 times as far (median
// over the 78 notes, the fundamental's peak over 15 to 60 ms against 0.4 to
// 0.8 s: 1.95 cents against 1.55), the hand being the same and the guitar
// stiffer.
//
// Above the lightest share, force grows as (velocity / 127) to the power
// velocityExponent, read on the same glide, which grows with the square of
// the force (within 0.2 cents on this model) and survives a sample library's
// level normalisation. Over the owner's Clean El Guitar library (pianobook,
// four velocity layers, each placed at its zone's middle; 21 notes, MIDI 45
// to 79, glide over 15 to 60 ms against 0.4 to 0.8 s, fitted note by note),
// the downstrokes give 1.89 (1.48 to 2.44 over 90 % of resamples by
// note), the upstrokes 1.01 (0.69 to 1.35), both together 1.57 (1.28 to
// 1.91); the same fit on this model's own renders gives back 0.97. The '62
// Reissue's layers, heard through an amp that hides their glide, span 6.5
// and 9.4 dB, as a linear law at their zones' middles does (7.0 and 9.7),
// which an amp's compression makes a lower bound. Between the linear law
// and the pooled fit the owner chose by ear the curve halfway, 1.275
// (Docs/decisions.md, 2026-11-09), inside the upstrokes' interval and at the
// pooled one's lower edge. The ordinary stroke keeps its measured force, so
// full force is 3.40 N, against 3.0 for the linear law.
constexpr double lightestShare = 0.05;
constexpr double velocityExponent = 1.275;
constexpr double ordinaryForce = 1.878;
constexpr int ordinaryVelocity = 77;

// The string leaves the pick in two stages: it slides across the tip's grip
// depth d at its kink velocity F / Z, taking Z d / F, and the tip then springs
// clear in a quarter of its own period, (pi/2) sqrt(m / k); StratString lets
// the force go as the spring's does. The tip is a 0.73 mm celluloid medium
// of about 6 kN/m moving 20 mg, 90 us (the estimate, refitted below). The grip is fitted with the stroke
// below to a Strat recorded direct (IDMT-SMT-Guitar dataset 1, neck pickup,
// 78 picked notes): over each note's first 260 ms, in third octaves 100 Hz
// to 10 kHz level-matched below 1.2 kHz, d = 0.6 mm leaves the model 2.7 dB
// off the recording (median over notes and bands), 0.45 and 0.8 mm 2.9 and
// 3.2, and the 0.084 mm a push from nothing wanted 3.9. Against that push
// and grip every string's 1 to 10 kHz comes nearer (2.2 to 4.1 dB off by
// string, mean over bands, from 3.3 to 6.2); the exception is the wound
// strings' 2.5 to 5 kHz in their first 25 ms, now up to 8 dB short where
// they stood within 5 either way. A tip's stiffness grows with the cube of
// its thickness and its mass in proportion, so a thicker pick springs clear
// sooner.
//
// That fit held the tip at its estimated 20 mg and left the attack itself
// too bright on the plain strings: over each note's first 50 ms, the same
// third octaves above 1.2 kHz stood 4.7, 5.4 and 10.0 dB over the
// recording on the G, B and high E (mean over bands; the whole 260 ms 1.4,
// 0.9 and 3.3), because the grip's slide, Z d / F, is shortest on the
// lightest strings and the tip's spring is too quick to even them. Fitting
// the tip's moving mass with the grip, by the same measure over both
// windows (this protocol reads the old fit 3.46 and 3.69 dB), the minimum
// is flat over 80 to 120 mg and 0.2 to 0.3 mm: 80 mg (181 us) and 0.3 mm,
// its middle, read 3.48 and 3.37 dB, and the plain strings' first 50 ms 1.9,
// 2.7 and 6.5 dB over, every string's whole 260 ms within -2.1 to 2.8.
// 3.12.0 lightens the tip to 40 mg (128 us), outside that fit's flat 80 to
// 120 mg, chosen by ear for a crisper slip against DI captures
// (Docs/decisions.md, 2026-12-14, Set 5 C). The finger keeps the fitted
// tip (fingerTipKilograms).
constexpr double gripDepth = 0.0003;
constexpr double mediumStiffness = 6000.0;
constexpr double mediumTipKilograms = 40e-6;
constexpr double mediumThickness = 0.73e-3;
constexpr double thinThickness = 0.46e-3;
constexpr double heavyThickness = 1.0e-3;

// Before it slips, the pick drives the string at the hand's speed through
// the grip (StratString::contactStiffness), from a share of the slip force
// it already holds with the string at rest under it: the stroke takes the
// string up slowly at first, more slowly than a wave crosses it, and only
// its last part is fast. Two Strats recorded direct show it at the neck
// pickup (IDMT-SMT-Guitar dataset 1, 78 notes, and EGFxSet's clean American
// Stratocaster, CC BY 4.0, 78 notes at frets 0 to 12): the first swing after
// the release is 0.86 and 0.90 of the largest in the 27 ms that follow, the
// push before it 0.58 and 0.44 (medians), and the settled swing's peaks
// either side of rest differ by +1.1 and -0.5 dB. A push from nothing gave
// 0.53, 0.54 and +3.5 dB: its own wave stays in every period and sets it
// lopsided. Holding half, at twice each string's release speed F / 2Z,
// gives 0.71, 0.47 and +1.2 dB, and on EGFxSet's bridge pickup 0.89, 0.46
// and +0.6 against 0.84, 0.30 and +0.6. Holding 0.4 and 0.6 gives +1.5 and
// +0.9 dB with pushes of 0.54 and 0.38; 1.5 and 2.5 times the speed give
// first swings of 0.63 and 0.75, and the attack's third octaves (above)
// 0.2 to 0.3 dB further off. 3.12.0 held 0.72 and pushed at 1.35 times;
// a muted run's strokes then stopped carrying anything of the one before,
// and 3.12.1 returns to these by ear (Docs/decisions.md, 2026-12-16).
constexpr double heldShare = 0.50;
constexpr double pushRatio = 1.75;

// No two strokes are alike: the hand lands a little nearer the bridge or
// further from it, and pushes a little harder or softer. On the Strat
// recorded direct (IDMT-SMT-Guitar dataset 1, neck pickup, 78 notes), the
// pick position each note's partials give (their ratio to this model's over
// 20 to 120 ms, against the comb sin(n pi p / L) and a smooth tilt; frets 0
// to 8, where it is unambiguous) spreads 5.9 mm about each string's median
// (robust SD pooled over the strings, 1.5 to 8.9 mm by string), and each
// note's level below 1.2 kHz over 10 to 260 ms, against this model's at one
// stroke from that place, 0.86 dB about a line over the frets (0.5 to 1.4 dB
// by string): a force 10 % either way. Both include whatever else differs
// from note to note, so they bound the hand's own scatter from above; they
// are taken whole. The player picked the low E and A at medians of 91 and 93
// mm from the bridge and the others at 116 to 122.
constexpr double pickScatterMetres = 0.006;

// The picking hand crosses the strings on a slant, the forearm reaching over
// the body from its upper bout: on the same recording the pick struck the
// low E and A 25 mm nearer the bridge than the plain strings. Each string's
// place, fitted by rendering every note at picks 80 to 135 mm from the
// bridge and keeping the one whose first 12 partials over 5 to 105 ms come
// nearest the recording's: 89, 93, 112, 116, 121 and 121 mm, about their
// mean of 109 mm (StratControls::pickMetres). At one place for every
// string, 130 mm, the partials stood 6.6 dB from the recording's (mean
// absolute, all 78 notes); at these, 4.5. 3.12.0 moved them to a mean of
// 130 mm; a released low E note then stopped too slowly, and 3.12.1 returns
// to the fit by ear (Docs/decisions.md, 2026-12-16).
constexpr double pickLine[6] = {-0.020, -0.016, 0.003, 0.007, 0.012, 0.012};
constexpr double forceScatter = 0.10;

// The palm, fitted to the palm mutes of IDMT-SMT-Guitar's Stratocaster
// (dataset 2: five increasingly heavy mutes at fret 5 on every string, each
// against the same string's unmuted fret-5 note, per-partial decay). A point
// dashpot 20 mm in front of the saddle, working in parallel with the short
// stretch behind it, fits all thirty mutes within 1.8 dB per partial (15 to
// 25 mm within 0.05 dB of that): light, it damps partials as n^2; pressed
// harder than that stretch is stiff, every partial loses the same share each
// period. The lightest rest adds the same decay on every string, R = 12.7/s
// times the string's mass per metre (all six within 30%); the heaviest press
// is the same flesh on every string, 1.7 to 2.2 kg/s on the four whose
// partials last long enough to measure. Pressure blends the two
// geometrically; the player's three middle mutes sat between 0.1 and 0.9 of
// the way, and the blend at 0, 0.15, 0.45, 0.75 and 1 reproduces the thirty
// in this waveguide within 1.6 dB median per partial.
//
// That fit reads the first partials only. A point leaves every partial with
// a node under it free - at 20 mm on a fret-5 string partials 24 and 48, 2.6
// to 7 kHz - and those rang on under the mute: 30 to 130 ms after the
// attack the rendered mutes held their energy above 2 kHz 37 dB under their
// 100 Hz to 1 kHz band, the recording 53 dB under it (median of the thirty,
// and the recording's figure is its noise floor there, so the truth is lower
// still). The heel lies along the string, not at a point: spread over 15 mm
// it leaves nothing above 2 kHz ringing (77 dB under), and moves partials 1
// to 4 by under 2 dB, their fit to the recording no worse (mean error 1.7 dB
// against 2.1 at a point). 6 to 15 mm all silence the band; 15 is a heel.
constexpr double palmMetres = 0.020;
constexpr double palmWidth = 0.015;
constexpr double palmRestPerSecond = 12.7;
constexpr double palmPressedResistance = 2.0;

// Nor does the palm press alike from stroke to stroke. Over the same
// session's 177 muted lick notes, each against its own note picked open
// (dataset 2, middle coil), what the mute takes from the 250 Hz, 500 Hz and
// 1 kHz octaves by 120 to 200 ms spreads 8.1, 13.5 and 13.6 dB from note to
// note (robust SD), the model's at one pressure 4.1, 5.4 and 6.6 dB from the
// pick's own scatter; rendering the licks at pressures 0.5 and 0.75 moves
// those octaves 42, 78 and 85 dB per unit pressure, so the spread left over
// is 0.17, 0.16 and 0.14 of the pressure. Each stroke under Palm mute takes
// the middle of them about the Palm control. It includes whatever else
// differs between muted notes, so it bounds the palm's own scatter from
// above.
constexpr double palmScatter = 0.15;

// Bend messages this close together on channel 1 are one arm movement
// (playPitchBend).
constexpr double armStreamSeconds = 0.1;

// A finger lying on the string without pressing it, fitted to the 72 dead
// notes of the same Stratocaster (frets 3, 8 and 14 on every string; decay of
// each octave band 250 Hz to 4 kHz over the first 80 ms). A point cannot
// stop the string fast enough: at its best resistance the 2 and 4 kHz bands
// still ring 4 to 6 times too long (median of the 18 cases), an error of
// 5.9 dB in decay rate (mean of each case's RMS over the bands). Spread along
// 25 mm of string, 2 kg/s in all, it fits within 2.0 dB and the early tilt of
// the spectra within a few dB, with the same 2 kg/s on every string; 20 to
// 40 mm and 1.5 to 3 kg/s score within 0.4 dB of that. It is the palm's
// heaviest press: flesh pressed on a string.
constexpr double fingerResistance = 2.0;
constexpr double fingerWidth = 0.025;
// Funk chucks and dead-note rakes lay broad flesh across the fretboard to kill
// open-string pitch bleed while keeping high-band decay inside the measured window.
constexpr double deadFingerResistance = 2.65;
constexpr double deadFingerWidth = 0.036;

// The finger that lets a fretted note go lets the string up off the fret
// before it leaves the string: for a moment the flesh, not the fret, ends
// it, and takes what arrives there, which no finger lying beside a fret can
// (a touch on a point the waves pass leaves at least half of them each
// time). On IDMT-SMT-Guitar's Stratocaster fret runs (dataset 2, 114
// fretted releases over the six strings) a released note's 0.1 to 1 kHz
// band falls 26 to 30 dB in its steepest 20 ms (medians by string). The
// finger beside the fret alone left it falling 16 to 19, 8.4 dB short at
// the median release, and least at the frets over the open string's nodes
// (the 7th, 12th and 19th, 9 to 14 dB). Ending the string with the
// finger's own flesh for 15 ms first, the releases fall 21 to 26 dB, 4.2 dB
// from the recording's at the median (mean 9.7 dB to 5.8); 10 to 30 ms fit
// within 0.7 dB of that and 1 to 4 kg/s within 0.4. A wider finger instead,
// 50 to 160 mm of it, fits no better than 5.7 dB and stops the treble
// strings far faster than the bass. The click at the release (the loudest
// 4 ms of 1 to 8 kHz around it, over the note before) moves from 11.7, 9.2,
// 1.2, -9.2, -0.9 and -1.6 dB to 6.4, 5.6, 0.8, 0.4, -0.1 and -0.2, the
// recording's 18.5, 9.2, 0.1, -4.3, -2.2 and -0.5.
constexpr double liftSeconds = 0.015;
// No two releases are alike: each takes its lift and its flesh at random,
// evenly in log, across the ranges that fit the recording's releases within
// 0.7 and 0.4 dB of the best fit above. How a player's releases spread is
// not measured; drawing within the fit is voiced.
constexpr double shortestLiftSeconds = 0.010, longestLiftSeconds = 0.030;
constexpr double softestLift = 1.0, firmestLift = 4.0;
// As a finger releases a note it unsticks and brushes off the string over the
// lift (scaled by StratControls::releaseNoise, 0 silent to 1 full).
constexpr double releaseBrushMetres = 0.0040;
constexpr double releaseBrushNewtons = 0.55;

// StratString::rub ramps to a speed over the next control period. Aim
// at its end, including the first ramp when key-up falls between ticks.
// Asking for the current speed left the winding motion a tick behind,
// cutting it off while it was still moving. Both normal lifts and
// pull-offs follow the same 4 mm smoothstep, at their own durations.
double brushSpeed(double rate, std::int64_t length, std::int64_t elapsed = 0) noexcept
{
    const double u = math::Min(1.0, static_cast<double>(elapsed + StratEngine::controlPeriod) / length);
    return releaseBrushMetres * rate / length * 6.0 * u * (1.0 - u);
}

// A harmonic touch has to absorb, not reflect: a rigid point at the node
// splits the string into two halves whose motion turns back into the
// fundamental when the finger lifts (20 dB of it left, measured). The finger
// rests on the node lightly and stays: on IDMT-SMT-Guitar's Stratocaster
// (dataset 2, its natural harmonics at frets 4, 5, 7, 9 and 12 on every
// string, 30 notes, read through the middle coil, whose comb its open notes
// match best), the open fundamental over the sounding partial (50 ms windows
// from the pick to 0.4 s, both floored at -55 dB) sits within a few dB of
// it at first and falls to -45 to -55 dB over 60 to 100 ms, 200 ms at fret
// 4. A dashpot of a quarter of the string's impedance held for 0.2 s follows
// that within 7.0 dB (median over notes and windows), 0.2 to 0.35 of it for
// 0.15 to 0.25 s within 7.5; one matched to the impedance and lifted after
// 40 ms, which leaves the fourth and fifth partials' harmonics a fundamental
// as loud as they are, within 12.3.
constexpr double harmonicTouchShare = 0.25;
constexpr double harmonicTouchSeconds = 0.2;
// The pinch's thumb catches the string with the matched touch, lifted after
// this, 30 to 40 dB clear of the modes without a node under it.
constexpr double touchSeconds = 0.040;

// A pinch harmonic: the thumb beside the pick catches the string as the pick
// leaves it and takes the waves passing it for a brief window, leaving
// partials with a node under it. The hand settles on a bright musical partial
// (preferring 3..7 with strong coupling into the active pickup so a node
// cannot fall into a pickup null) and the pick strikes cleanly at that
// partial's antinode beside the thumb.
constexpr double pinchReachMetres = 0.025;
constexpr double thumbOffsetMetres = 0.010;
constexpr int pinchHighestPartial = 10;

// Plucking with the fingers. IDMT-SMT-Guitar's Stratocaster plays its licks
// three ways (dataset 2), and 173 notes of 15 licks match note for note
// between the picked and the finger-plucked takes. Against the same note
// picked, read through the middle coil in octave bands over 0-20, 20-60 and
// 60-200 ms, each against its own 125-500 Hz, a plucked note stands 2 dB
// richer at 125 Hz and 3 dB poorer at 1 to 4 kHz (medians), from the first
// 20 ms on. A finger leaving the string as the pick does, at the pick's
// place, leaves those cells 2.0 dB from the recording's (mean absolute);
// leaving it 40 mm further from the bridge, and 1.5 times as slowly as the
// medium pick does at the same force, 0.8 (the neighbours tried, 20 to 60
// mm and 1.25 to 2 times, within 1.6; at the pick's place no release tried
// fits under 1.8). By ear the 1.5 times slower release sounded detuned, as a
// chorus, on the ringing arpeggios of the Alabama demo, and the finger now
// leaves the string as fast as the pick, 20 mm further from the bridge than
// it, the near edge of the places that fit (Docs/decisions.md).
constexpr double fingerOffsetMetres = 0.020;
constexpr double fingerReleaseShare = 1.0;
// The pick the finger was set against had the fitted 80 mg tip. 3.12.0's
// lighter tip was chosen by ear on picked phrases only; the finger following
// it left a finger-plucked chord's 2-6 kHz attack 0.5 dB under the picked
// one's, where the plucked notes above stand 3 dB poorer at 1 to 4 kHz.
constexpr double fingerTipKilograms = 80e-6;

// A hammer-on or pull-off: the finger strikes or flicks the string inside
// the active speaking length with a pitch-scaled release so chained legatos and
// half-step pull-offs on high frets retain singing fundamental energy instead
// of cancelling at the rigid fret boundary.
constexpr double legatoHammerShare = 0.72;
constexpr double legatoPullOffShare = 0.82;

// The fretting finger's own sounds. Between the notes of IDMT-SMT-Guitar's
// Stratocaster fret runs (dataset 2, every string from fret 0 to 20, picked
// one fret apart, 114 gaps), every gap but one holds one sharp tick before
// the next note, where the finger reaches its fret: 64, 135 and 265 ms
// before the pick (10th, 50th and 90th percentiles). Its loudest sample
// above 1 kHz stands 35, 38, 42, 48, 46 and 52 dB under the next note's
// attack from the low E up (medians), its swing below 2 kHz 42, 42, 46,
// 53, 46 and 50 dB under the note's peak.
//
// The finger takes the string down from its height over the fret
// (StratEngine::actionMetres) onto the fret; under it the string's end there
// moves with it and stops on the fret, which is the tick.
constexpr double pressSeconds = 0.035;
// Nor are two landings alike. The ticks before the recorded notes spread by
// 6.2 dB from note to note (the loudest sample above 1 kHz in each gap of
// 30 ms or more against the next note's attack, robust SD about each
// string's median, 120 gaps), and a tick's level goes as the speed it lands
// at, so each finger lands at the fitted speed times exp(0.71 z). The spread
// includes everything else that differs between the gaps, so it bounds the
// hand's from above; it is taken whole.
constexpr double landingScatter = 0.71;
// A finger gliding along a string it rests on to the next fret, with the
// flesh of a light touch; and one pressing a slide, lighter than a fretted
// note's press as a player eases off to move.
constexpr double shiftNewtons = 0.12;
constexpr double slideNewtons = 0.20;
// Each glide or slide presses with gentler scatter than discrete fret landings.
constexpr double rubScatter = 0.28;
// The hand reaches the fret this long before the pick at the latest: the
// recordings' 10th percentile is 64 ms, but the lookahead leaves 50.
constexpr double pickGapSeconds = 0.010;

// A slide's travel time. On IDMT-SMT-Guitar's Stratocaster (dataset 2, 19
// picked slides up 2 to 7 frets: its slide take, up the G from the 5th fret
// by 2 to 7, and the slides of its licks; pYIN, 1.5 ms hops) the pitch
// crosses from 10 to 90 % of the way in 61, 96, 118, 152, 160 and 196 ms
// over 2 to 7 frets on the G, 49 to 80 ms over 2 in the licks and 26 to 49
// over 1; the line through them (Theil-Sen), over the 0.61 of the travel
// this smooth step takes from 10 to 90 %, is 8 ms and 43 ms a fret.
// Rendered up the G from the 5th fret and read the same way, the slides take
// 55, 81, 107, 139, 164 and 195 ms over 2 to 7 frets and 28 over 1; the 20
// and 30 ms voiced before took 47 to 143, 1.3 to 1.8 times too fast.
constexpr double slideBaseSeconds = 0.008;
constexpr double slideSecondsPerFret = 0.043;
// How soon a stroke must follow the last one to go the other way: Alternate
// alternates through any strumming tempo (a quarter-note strum at 40 bpm is
// 1.5 s), and a hand that has rested longer starts again on a downstroke.
// It was 0.35 s, which made a slow strum's Alternate all downstrokes (owner,
// 2026-11-23). Voiced.
constexpr double alternateWithinSeconds = 2.0;
// A strumming player holds the chord's shape between strokes, so its strings
// ring into the next strum. A sequence lets the keys go a little before it:
// Electry's Slow Strum demo 37 ms (a 0.95-beat note at 80 bpm), a keyboard
// player's chords often more. Longer, and a chord let go on purpose would
// hang on audibly first.
// 120 ms covers the 100 ms gap the owner asked for (2026-11-23) with a
// humanised timing's margin.
constexpr double strumGraceSeconds = 0.120;
// A sixteenth at 120 BPM leaves its rests clear. Lengthen the grace
// continuously with the gate until an eighth gets the full connection.
constexpr double chopSeconds = 0.125;
// Notes struck this close together are one chord's, even when a player or a
// humanise function spreads them (typically 10 to 20 ms).
constexpr double chordWithinSeconds = 0.030;

// Fretting-hand vibrato: a bend rocking up from the note and back, up to a
// quarter tone above it at full channel pressure. On IDMT-SMT-Guitar's Stratocaster
// (dataset 2, the 18 vibrato notes of 0.8 s or more at their own rate over
// 3.5 Hz, from its licks and its vibrato takes on every string; pYIN at 1
// cent, 2.7 ms hops) the hand rocks at 5.5 Hz (median), its swing up from
// the note and back down even (each rise 0.50 of its cycle), 26 cents deep
// (median), its troughs on the note; it starts from the note, its first peak
// 36 ms later than half a cycle after the pick (median of 16 notes over
// 3.5 Hz, timed from each note's own attack, the first 1 ms at 12 dB under
// its loudest; the annotated onsets run 32 ms early at the median, and the
// 68 ms read from them before was late by that); and no two cycles
// are alike: each lasts 9.5 % longer or shorter than the last (cycle to
// cycle, drift removed) and swings 42 % deeper or shallower (median of each
// note's spread). Those spreads include the tracker's own, so they bound
// the hand's from above; they are taken whole.
constexpr double vibratoHz = 5.5;
constexpr double vibratoSemitones = 0.5;
constexpr double vibratoDelaySeconds = 0.036;
constexpr double vibratoPeriodScatter = 0.095;
constexpr double vibratoDepthScatter = 0.40; // log SD of a 42 % spread

// Bend: the finger pushes the string a whole tone up (Half bend: a
// semitone; the licks below bend 0.78 to 1.2 semitones five times and 1.5 to
// 2.0 six, one 2.9), bendDelaySeconds after the pick, along a minimum-jerk path (reach) over
// bendRiseSeconds. On IDMT-SMT-Guitar's Stratocaster (dataset 2, the 12
// bends of its licks 3 to 6 that rise over half a semitone, every take; pYIN
// at 0.01 semitone, 1.5 ms hops, semitones over the struck note, from each
// note's own attack: the first 1 ms at 12 dB under its loudest within 150 ms
// of the annotation, which runs up to 50 ms early) the pitch is 10 % of the
// way up 138 ms after the pick (median; 28 to 93 ms for quick bends, 184 to
// 232 for notes held first), 10 to 90 % in 89 ms (48 to 120, one 287), and
// half way at 0.48 of that (median), as even as minimum jerk's 0.5. Minimum
// jerk crosses 10 to 90 % in 0.506 of its length and 10 % at 0.247 of it:
// 0.175 s, starting 95 ms after the pick. The isolated bends of its bending
// take, 0.3 to 0.6 s, are slower than any played in a lick and are left out.
// Slide in: the finger starts three frets below and glides at the measured
// slide's pace (slideSecondsPerFret) from the pick.
constexpr int bendFrets = 2;
constexpr int slideInFrets = 3;
constexpr double bendDelaySeconds = 0.095;
constexpr double bendRiseSeconds = 0.175;
// The Vibrato key rocks a fretted note as deep as the recorded hand's median,
// unless channel pressure asks for more. Read alike on the 16 vibrato notes
// over 3.5 Hz above and on 15 notes rendered with the key, A3 to C6 (pYIN at
// 0.01 semitone, 2.7 ms hops, smoothed over 13.6 ms; median of each note's
// peaks less its troughs of 6 cents' prominence), the recording swings 30
// cents and 0.26 semitones swung 23, so 0.34.
constexpr double latchedVibratoSemitones = 0.34;

// MPE's default member-channel bend range; a finger bends a string up only,
// and four semitones is as far as a string goes under a finger.
constexpr double memberBendSemitones = 48.0;
constexpr double maximumFingerBend = 4.0;

// The host reads 10 V at the jack as full scale. The portfolio's look-ahead
// peak limiter (OutputStage.h) holds the output at or under outputCeiling
// there, with no distortion: the owner asked for headroom without clipping
// (2026-11-23). It replaced a tanh knee from -3.1 dBFS, which distorted the
// hardest strums it bent.
constexpr double jackToHost = 0.1;
// The shared limiter's default ceiling is -1.5 dBFS. A direct guitar's pick
// attacks stand 9 to 11 dB over its meter reading, and the owner asked for
// ordinary playing at -11 VU with the limiter left out of it (2026-11-25),
// which needs the ceiling at -0.5 dBFS. Configuring LimiterSettings::ceiling
// directly in volts avoids pre/post rescaling and any 1-ULP post-division
// overshoot.

// The string's wave impedance at standard tension, kg/s.
double impedance(int s) noexcept
{
    const auto& spec = StratString::construction(s);
    return spec.kilogramsPerMetre * 2.0 * scale * spec.openHz;
}

// Where each finger lands behind its fret (fingerMetres): a third of the way
// to the next fret at the median, as players are taught to press close
// behind it, the share scattered by a factor of exp(0.25 z) and kept within
// 0.15 to 0.6, short of the next fret's buzz. Voiced at the owner's request
// (Docs/decisions.md, 2026-11-07). It moves where the flesh touches the
// string and where it rubs, not the pitch: a player in tune presses each
// note down onto its fret alike (StratEngine::fretPressMetres).
constexpr double placeShare = 1.0 / 3.0;
constexpr double placeScatter = 0.25;
constexpr double nearestPlace = 0.15, farthestPlace = 0.6;

// A sliding fingertip moves continuously. Its string is stopped at the first
// fret toward the bridge from where the finger actually presses.
double stoppedFret(double fret, double place) noexcept
{
    return math::Ceil(fret - place);
}

// A fingertip presses just behind its fret, `place` of the way to the next
// one toward the nut; an open string is stopped by the hand near fret 3.
// Metres from string s's saddle, as the intonation has set it.
double fingerMetres(const StratEngine& guitar, int s, double fret, double place = placeShare) noexcept
{
    const double f = fret < 1.0 ? 3.0 : math::Floor(fret + 0.5);
    const double at = guitar.fretMetres(s, f);
    return at + (guitar.fretMetres(s, f - 1.0) - at) * place;
}

// Distances from the nut in equal temperament. The assignment search
// visits the same frets many times per chord, including during lookahead.
constexpr auto fretDistances = [] {
    std::array<double, StratPerformer::frets + 1> metres {};
    double remaining = scale;
    for (int i = 1; i <= StratPerformer::frets; ++i)
    {
        remaining *= 0.9438743126816935; // 2^(-1/12)
        metres[static_cast<size_t>(i)] = scale - remaining;
    }
    return metres;
}();

double fretPosMetres(int fret) noexcept
{
    return fretDistances[static_cast<size_t>(math::Clamp(fret, 0, StratPerformer::frets))];
}

double clamp(double value, double low, double high) noexcept
{
    return sanitizeClamped(value, low, high, low);
}

// A uniform draw in (0, 1) from xorshift32 `state` (used by non-Gaussian
// playerHand stream).
double uniformDraw(std::uint32_t& state) noexcept
{
    state = protocodus::dsp::math::XorShift32(state);
    return (static_cast<double>(state) + 0.5) / 4294967296.0;
}

// A uniform draw in (0, 1) from SplitMix64 `rng`.
double uniformDraw(protocodus::dsp::math::Random& rng) noexcept
{
    return rng.Uniform();
}

// A standard normal draw from SplitMix64 + ziggurat `rng`, within 2.5 deviations.
double normalDraw(protocodus::dsp::math::Random& rng) noexcept
{
    return rng.BoundedGaussian(2.5);
}

// From `low` to `high` evenly in log, at u in [0, 1].
double logBetween(double low, double high, double u) noexcept
{
    return low * math::Pow(high / low, u);
}

// Minimum jerk: where a hand moving from 0 to 1 over u in [0, 1] is, and its
// speed over the mean.
double reach(double u) noexcept { return protocodus::dsp::control::QuinticStep(u); }
double reachSpeed(double u) noexcept { return protocodus::dsp::control::QuinticDerivative(u); }

// Where the thumb lands for a pinch harmonic on `length` of string picked near
// `pick`, selecting a partial (3..pinchHighestPartial) whose harmonic wave
// couples strongly into `coilMetres` and places an antinode near the pick.
struct PinchPlacement
{
    double node = 0.0;
    double antinodeOffset = thumbOffsetMetres;
    int partial = 5;
};

PinchPlacement pinchPlacement(double length, double pick, double coilMetres) noexcept
{
    PinchPlacement best;
    best.node = 0.25 * length;
    double bestScore = -1e9;
    const double clampedPick = clamp(pick, 0.012, math::Max(0.012, 0.85 * length));
    for (int k = 3; k <= pinchHighestPartial; ++k)
    {
        // Pickup spatial sensitivity |sin(k * pi * coil / length)| avoids dead pickup nulls!
        const double coupling = math::Abs(math::Sin(k * pi * clamp(coilMetres / length, 0.01, 0.99)));
        // Sweet spot for pinch scream partials is k = 3..6
        const double sweet = (k >= 3 && k <= 6) ? 1.35 : (k == 7 ? 1.0 : 0.72);
        const double halfWave = 0.5 * length / k;
        for (int j = 1; j < k; ++j)
        {
            const double x = j * length / k;
            const double dist = math::Abs(x - clampedPick);
            if (dist > 0.14)
                continue;
            const double reachBonus = dist <= pinchReachMetres ? 0.5 : 0.0;
            const double score = sweet * coupling - 12.0 * dist + reachBonus;
            if (score > bestScore)
            {
                bestScore = score;
                best.node = x;
                best.partial = k;
                best.antinodeOffset = clamp(halfWave, 0.008, 0.032);
            }
        }
    }
    return best;
}

double activePickupMetres(const StratCircuit::Controls& c, int stringIndex) noexcept
{
    const auto cm = [&](int coil) {
        return StratEngine::coilMetres(c.guitar, coil, stringIndex);
    };
    if (c.guitar == StratCircuit::Guitar::tele)
    {
        if (c.position == StratCircuit::Position::bridge)
            return cm(2);
        if (c.position == StratCircuit::Position::neck)
            return cm(0);
        return 0.5 * (cm(0) + cm(2));
    }
    switch (c.position)
    {
    case StratCircuit::Position::bridge: return cm(2);
    case StratCircuit::Position::bridgeMiddle: return 0.5 * (cm(1) + cm(2));
    case StratCircuit::Position::middle: return cm(1);
    case StratCircuit::Position::middleNeck: return 0.5 * (cm(0) + cm(1));
    case StratCircuit::Position::neck: return cm(0);
    case StratCircuit::Position::bridgeNeck: return cm(1);
    }
    return cm(0);
}

double harmonicPickAntinode(double length, int partial, double preferredPick) noexcept
{
    if (partial < 2)
        return preferredPick;
    double best = preferredPick;
    double bestDist = 1e9;
    for (int m = 0; m < partial; ++m)
    {
        const double antinode = (m + 0.5) * length / partial;
        if (antinode < 0.025 || antinode > 0.245 || antinode > 0.85 * length)
            continue;
        const double d = math::Abs(antinode - preferredPick);
        if (d < bestDist)
        {
            bestDist = d;
            best = antinode;
        }
    }
    // Aim for the antinode, but let Position colour the attack even
    // when there is only one reachable peak. Staying within a tenth
    // of a node spacing retains at least 95% of the target mode.
    const double limit = 0.10 * length / partial;
    const double offset = 0.15 * (preferredPick - best);
    best += offset * limit / (limit + math::Abs(offset));
    return clamp(best, 0.025, math::Min(0.245, math::Max(0.025, 0.85 * length)));
}

// Full palm attack offsets relative to the settled pitch in twentieths
// of a cent. Rows run from the low string to the high string. Columns
// start at the nut. Measured from 8 ms after onset over at least 80 ms.
StrokeTuning strokeTuning(int s, double fret, int partial, double pressure,
                          StratCircuit::Position pickup, double force) noexcept
{
    static constexpr short palm[][22] = {
        {  15,   18,   14,    4,   12,   14,    2,    2,    3,    2,    3,   -3,   -2,   -4,   -5,  -11,  -12,  -16,  -20,  -25,  -29,  -27},
        {  13,   13,   11,    4,    3,   12,   31,   13,   43,   54,    3,   -4,   -8,   -9,  -14,  -15,  -19,  -21,  -23,  -24,  -19,  -12},
        {   6,   55,   15,   70,  113,   23,   -4,    5,  -20,    0,    8,   -9,  -10,  -14,  -19,  -20,  -20,  -20,  -14,   -9,   -4,   -2},
        {  15,    3,   13,    5,    3,   14,   -2,   -5,  -11,   -8,   -9,  -16,  -21,  -10,  -45,  -19,  -11,   -7,   -4,   -3,   -7,  -15},
        {   9,   11,    7,    5,   -1,    2,    5,    3,    0,   11,  -14,   -9,   -7,  -12,  -13,  -15,  -13,  -12,  -11,   -5,   -3,   -2},
        {   9,    6,    5,    4,    0,   -5,   -4,    1,   -6,   -1,   -5,   -2,   -4,  -10,   -5,   -6,   -7,   -9,   -8,   -7,   -6,   -4}
    };
    // Change in twentieths of a cent from a full to a resting
    // palm. Above fret 14 the heel already rolls back far enough.
    static constexpr signed char lighter[][15] = {
        { 23,  14,  19,  18,  22,  17,  14,   8,   8,   8,   6,   4,   2,   2,   1},
        { 16,  18,  15,  13,  15,  16,  26,  15,  25,  37,  -5,  -4,   0,   0,  -1},
        { 17,  30,  22,  32,  74, -18,  -8,   5,  -9,   3,  11,   0,   2,   1,  -1},
        { 10,   9,   8,  14,  -1,   9,   1,   1,  -3,   1,   4,  -2,  -5,   8, -22},
        {  6,   8,   6,   4,   1,   4,   7,   3,   2,   6, -12,  -2,  -1,  -2,  -2},
        {  7,   5,   5,   4,  -1,  -6,  -4,   1,  -7,   0,  -5,   1,  -2,  -7,  -1}
    };
    if (partial == 0 && pressure <= 0.0)
        return {};
    const int position = math::Clamp(static_cast<int>(math::Lround(fret)), 0, 21);
    if (partial >= 2)
    {
        // The low E's octave passes through the 190 Hz neck mode.
        // The coupled string still pulls slightly about that resonance.
        constexpr double nearNeck[] = {0.0, -0.75, -2.1, 1.55, 0.85};
        const double pull = s == 0 && partial == 2 && position < 5 ? nearNeck[position] : 0.0;
        return {1.0, pull, partial};
    }
    double cents = 0.05 * palm[s][position];
    const double square = pressure * pressure;
    const double light = 1.0 - square * square * pressure;
    if (position < 15)
        cents -= 0.05 * light * lighter[s][position];
    if (s < 3)
        cents += clamp((force - ordinaryForce) * 0.25, -0.35, 0.60)
            * clamp((10.0 - fret) / 6.0, 0.0, 1.0) * (1.0 - light);
    // Near the 432 Hz neck mode the muted B string's A4 reads
    // flatter at the bridge than at the neck. Use the same pressure
    // curve as the other palm offsets. These are cents at full contact.
    if (s >= 3 && openNote[s] + position == 69)
    {
        double pull = s == 3 ? 1.0 : 0.55;
        if (s == 4)
        {
            using Position = StratCircuit::Position;
            switch (pickup)
            {
            case Position::bridge: pull = 1.8; break;
            case Position::bridgeMiddle: pull = 1.3; break;
            case Position::middle: pull = 1.1; break;
            case Position::middleNeck: pull = 0.55; break;
            case Position::neck: pull = 0.0; break;
            case Position::bridgeNeck: pull = 0.7; break;
            }
        }
        cents += pull * (1.0 - light);
    }
    // The hand is in contact at wheel 0.1. From there the wheel
    // controls resistance, without restoring the free attack stretch.
    return {math::Min(10.0 * pressure, 1.0), cents};
}

} // namespace

StratPerformer::StratPerformer(bool doublePartnerMode)
    : isDoublePartner(doublePartnerMode),
      guitar(std::make_unique<StratEngine>()),
      amp(!doublePartnerMode)
{
}

void StratPerformer::prepare(double rate, StratEngine::TeleBridge bridgeType)
{
    rate = sanitizeSampleRate(rate);
    sampleRate = rate;
    // A fingertip takes time to load and unload the string. Two cascaded
    // stages give a continuous S-shaped response to a coarse wheel message.
    wheelAlpha = 1.0 - math::Pow(0.65, 48000.0 / sampleRate);
    const double controlSeconds = static_cast<double>(StratEngine::controlPeriod) / sampleRate;
    pullRise = -math::Expm1(-controlSeconds / 0.014);
    pullRelease = -math::Expm1(-controlSeconds / 0.010);
    outputGainAlpha = -math::Expm1(-1.0 / (0.005 * sampleRate));
    micStep = 1.0 / (0.010 * sampleRate);
    for (int s = 0; s < StratEngine::stringCount; ++s)
    {
        const double rest = palmRestPerSecond * StratString::construction(s).kilogramsPerMetre;
        palmRestCache[static_cast<size_t>(s)] = rest;
        palmPlainLogRatio[static_cast<size_t>(s)] = math::Log(palmPressedResistance / rest);
    }
    guitar->prepare(rate, bridgeType);
    if (isDoublePartner)
    {
        // A second setup, with slightly more spread on the wound pairs.
        // Leave the primary guitar and the player's tuning reference alone.
        guitar->setStringDetuneCents({{-3.8, 3.2, -2.7, 2.3, -1.8, 1.5}});
    }
    else
    {
        amp.prepare(rate);
        micRoom.Prepare(sampleRate);
        protocodus::LimiterSettings limiterSettings = protocodus::kTruePeakLimiter;
        limiterSettings.ceiling = static_cast<float>(StratPerformer::outputCeiling / jackToHost);
        limiter.Prepare(rate, {}, limiterSettings);
        if (!doublePartner)
            doublePartner = std::make_unique<StratPerformer>(true);
        doublePartner->prepare(rate, bridgeType);
        doublePartner->setMasterTune(masterTuneCents);
    }
    rigHissRateScale = clamp(math::Sqrt(sampleRate / 48000.0), 0.5, 2.5);
    rigPinkPole = static_cast<float>(1.0 - math::Exp(-2.0 * pi * 1000.0 / sampleRate));
    rigHumStep = 60.0 / sampleRate;
    math::SinCosTurns(rigHumStep, rigHumStepSin, rigHumStepCos);
    rigAttackAlpha = static_cast<float>(1.0 - math::Exp(-1.0 / (0.015 * sampleRate)));
    rigReleaseStep = static_cast<float>(1.0 / (0.65 * sampleRate));
    rigHoldTarget = static_cast<int>(math::Lround(0.85 * sampleRate));
    cachedOutputDecibels = -9999.0;
    reset();
    setControls(current);
    outputGainCurrent = outputGain;
}

void StratPerformer::reset() noexcept
{
    guitar->setArm(0.0);
    for (int s = 0; s < StratEngine::stringCount; ++s)
    {
        guitar->setBend(s, 1.0);
        guitar->setFret(s, 0.0);
        strings[static_cast<size_t>(s)] = StringState {};
    }
    guitar->reset();
    for (int s = 0; s < StratEngine::stringCount; ++s)
    {
        guitar->setDamper(s, 0, 0.0, 0.0);
        setTouchDamper(s, 0.0, 0.0);
    }
    if (!isDoublePartner)
    {
        amp.reset();
        limiter.Reset();
        for (auto& side : takeSwitch)
            side.Reset();
        switchFadeSamples = 0;
    }
    armFrom = armTo = armNow = 0.0;
    armStart = armLength = 0;
    lastArmMessage = -1;
    channelBend.fill(0.0);
    lastPickedString = -1;
    mainWheelPosition = 0.0;
    wheel = wheelTarget = palmOffset = 0.0;
    vibratoDepth = vibratoTarget = vibratoPhase = 0.0;
    vibratoCycleHz = vibratoRateHz();
    vibratoCycleDepth = 1.0;
    vibratoHold = 0;
    const std::uint32_t seedXor = isDoublePartner ? 0x5A3C96F1u : 0u;
    wobble = protocodus::dsp::math::Random(wobbleSeed ^ seedXor);
    pedal = false;
    damping = false;
    solo = 0;
    hand = 2.0;
    lastHandMoveAt = -1000000;
    lastWasOpen = false;
    lastStrokeString = -1;
    lastStrokeCount = 0;
    nextStrokeUp = isDoublePartner;
    tilt = tiltSeed ^ seedXor;
    strokeTexture = strokeTextureSeed ^ seedXor;
    scatter = protocodus::dsp::math::Random(scatterSeed ^ seedXor);
    press = protocodus::dsp::math::Random(pressSeed ^ seedXor);
    fretHand = protocodus::dsp::math::Random(fretHandSeed ^ seedXor);
    playerHand = 0xA511E9B3u ^ seedXor;
    lateHand = 0x6C8E9CF5u;
    lateMoment = -1;
    lateSamples = 0;
    noteLate.fill(0);
    rigNoiseState = 0x5A17C3E1u ^ seedXor;
    rigHumPhase = 0.0;
    rigHumSin = 0.0;
    rigHumCos = 1.0;
    rigFloorEnv = 0.0f;
    rigHoldSamples = 0;
    rigPinkState = 0.0f;
    heel = roll = 0.0;
    mutedTightness = 0.0;
    mutedStreak = 0;
    palmPositionOffset = 0.0;
    palmResOffset = 0.0;
    mutePressureOffset = 0.0;
    muteShiftOffset = 0.0;
    lastMutedPick = false;
    strokePick = 0.0;
    steadyStroke = true;
    lastStroke = -1000000;
    chordStart = -1000000;
    chordStrings = 0;
    orderCounter = 0;
    pendingCount = eventCount = 0;
    delayedHead = delayedCount = 0;
    now = 0;
    outputGainCurrent = outputGain;
    micBuf.fill(0.0f);
    partnerBuf.fill(0.0f);
    partnerMicBuf.fill(0.0f);
    micL = {};
    micR = {};
    micLevelNow = current.micLevel;
    micAmpNow = current.micAmp;
    micCabNow = current.micCab;
    micRoomNow = current.micRoom;
    micRoom.Reset();
    micSignNow = current.micInvert ? -1.0 : 1.0;
    micDelay.Reset();
    micTap = 0;
    micNextTap = 0;
    micTapMix = 0.0;
    micRan = false;
    palmDamperActive = true;
    cachedPalmEngage = -1.0;
    cachedPalmShift = 0.0;
    cachedPalmResScale = 1.0;
    updateTimingScale();
    applyPalm();
    if (!isDoublePartner && doublePartner)
        doublePartner->reset();
}

void StratPerformer::syncDoublePartnerState() noexcept
{
    if (!doublePartner)
        return;
    doublePartner->reset();
    doublePartner->setMasterTune(masterTuneCents);
    doublePartner->setTempoBpm(tempoBpm);
    doublePartner->now = now;
    doublePartner->latched = latched;
    doublePartner->strokes = strokes;
    doublePartner->fingers = fingers;
    doublePartner->damping = damping;
    doublePartner->solo = solo;
    doublePartner->pedal = pedal;
    doublePartner->wheel = wheel;
    doublePartner->wheelTarget = wheelTarget;
    doublePartner->vibratoDepth = vibratoDepth;
    doublePartner->vibratoTarget = vibratoTarget;
    doublePartner->channelBend = channelBend;
    doublePartner->mainWheelPosition = mainWheelPosition;
    doublePartner->armNow = armNow;
    doublePartner->armFrom = armFrom;
    doublePartner->armTo = armTo;
    doublePartner->armStart = armStart;
    doublePartner->armLength = armLength;
    doublePartner->lastArmMessage = lastArmMessage;
    doublePartner->guitar->setArm(armNow);
    doublePartner->updateTimingScale();
    doublePartner->applyPalm();

    // The new take starts with the next note. Keep the controls and
    // keyswitches still in flight: missing a queued pedal-up, for example,
    // would leave every subsequent note held on the right. reset() emptied
    // the partner's queue, which has the same capacity as this one.
    for (int i = 0; i < delayedCount; ++i)
    {
        const auto& m = delayed[static_cast<size_t>((delayedHead + i) % maxMidi)];
        if ((m.kind == MidiKind::noteOn || m.kind == MidiKind::noteOff) && m.note >= lowestNote)
            continue;
        doublePartner->delayed[static_cast<size_t>(doublePartner->delayedCount++)] = m;
    }
}

void StratPerformer::setControls(const StratControls& controls) noexcept
{
    // Turning the lookahead off plays what it held back; a Double late note
    // waiting without it keeps its time. Drain timestamp-by-timestamp so
    // queued note-on / note-off pairs across distinct samples do not cancel
    // or collapse into a single chord.
    if (!controls.lookahead && latency > 0 && delayedCount > 0)
    {
        std::int64_t batchTime = delayed[static_cast<size_t>(delayedHead)].time;
        while (delayedCount > 0)
        {
            const Midi m = delayed[static_cast<size_t>(delayedHead)];
            if (m.time != batchTime && pendingCount > 0)
                startStroke();
            batchTime = m.time;
            delayedHead = (delayedHead + 1) % maxMidi;
            --delayedCount;
            dispatch(m);
        }
        if (pendingCount > 0)
            startStroke();
    }
    if (!controls.lookahead && latency > 0)
    {
        for (StringState& st : strings)
            if (st.prepared >= 0 && st.note < 0)
                st.preparedDue = now;
        unprepare();
    }
    latency = controls.lookahead ? static_cast<int>(math::Lround(lookaheadSeconds * sampleRate)) : 0;
    const bool prevDouble = current.doubleMode;
    const bool wasFingerWheel = fingerWheel();
    current = controls;
    const bool changedBendMode = fingerWheel() != wasFingerWheel;
    if (changedBendMode)
    {
        // A patch or automation may swap the routing while the wheel is held.
        lastArmMessage = now - static_cast<std::int64_t>(0.018 * sampleRate);
        playPitchBend(0, mainWheelPosition);
    }
    current.pickMetres = sanitizeClamped(controls.pickMetres, 0.025, 0.250, 0.080);
    current.pick = sanitizeClamped(controls.pick, 0.0, 1.0, 0.5);
    current.strumSeconds = sanitizeClamped(controls.strumSeconds, 0.0, 0.040, 0.0);
    current.releaseNoise = sanitizeClamped(controls.releaseNoise, 0.0, 1.0, 0.5);
    current.playerNoise = sanitizeClamped(controls.playerNoise, 0.0, 1.0, 0.5);
    current.outputDecibels = sanitizeClamped(controls.outputDecibels, -24.0, 12.0, 0.0);
    current.articulationTiming = sanitizeClamped(controls.articulationTiming, 0.0, 1.0, 0.5);
    current.micLevel = sanitizeClamped(controls.micLevel, 0.0, 1.0, 0.0);
    current.micAmp = sanitizeClamped(controls.micAmp, 0.0, 1.0, 0.0);
    current.micCab = sanitizeClamped(controls.micCab, 0.0, 1.0, 0.0);
    current.micRoom = sanitizeClamped(controls.micRoom, 0.0, 1.0, 0.0);
    current.oversampling = controls.oversampling >= 4 ? 4 : (controls.oversampling == 2 ? 2 : 1);
    bool nextDouble = prevDouble;
    if (!isDoublePartner)
    {
        if (!controls.doubleMode && !controls.amp.doubleMode)
            nextDouble = false;
        else if (controls.doubleMode != reqDoubleMode)
            nextDouble = controls.doubleMode;
        else if (controls.amp.doubleMode != reqAmpDoubleMode)
            nextDouble = controls.amp.doubleMode;
        reqDoubleMode = controls.doubleMode;
        reqAmpDoubleMode = controls.amp.doubleMode;
    }
    current.doubleMode = nextDouble;
    current.amp.oversampling = current.oversampling;
    current.amp.doubleMode = current.doubleMode;
    const int prevEngineOs = guitar->oversamplingFactor();
    guitar->setOversampling(current.oversampling);
    if (guitar->oversamplingFactor() != prevEngineOs)
    {
        guitar->setArm(armNow);
        for (int s = 0; s < StratEngine::stringCount; ++s)
        {
            const StringState& st = strings[static_cast<size_t>(s)];
            guitar->setFret(s, st.fretted ? stoppedFret(st.fret, st.place) : 0.0);
            guitar->setBend(s, st.bend);
            const TouchDamper& td = touchDamper[static_cast<size_t>(s)];
            if (td.resistance > 0.0)
                guitar->setDamper(s, 1, td.metres, td.resistance, td.width, 0.0);
        }
        palmDamperActive = true;
        cachedPalmEngage = -1.0;
    }
    guitar->setControls(current.circuit);
    if (!isDoublePartner)
    {
        amp.setSettings(current.amp);
        current.amp = amp.settings();
        current.doubleMode = current.amp.doubleMode;
        if (prevDouble != current.doubleMode)
        {
            switchFadeSamples = static_cast<int>(sampleRate * 0.004);
            for (auto& side : takeSwitch)
                side.Start(switchFadeSamples);
        }
    }
    if (current.outputDecibels != cachedOutputDecibels)
    {
        cachedOutputDecibels = current.outputDecibels;
        outputGain = math::Pow(10.0, cachedOutputDecibels / 20.0);
    }
    {
        const auto pos = current.circuit.position;
        const bool humCanceled = (current.circuit.guitar == StratCircuit::Guitar::strat
            && (pos == StratCircuit::Position::bridgeMiddle || pos == StratCircuit::Position::middleNeck))
            || (current.circuit.guitar == StratCircuit::Guitar::tele
                && (pos == StratCircuit::Position::middle || pos == StratCircuit::Position::bridgeNeck));
        const double circuitVol = sanitizeClamped(current.circuit.volume, 0.0, 1.0, 1.0);
        const double f = current.playerNoise;
        const double fCurve = 0.4 * f + 0.6 * f * f;
        // The floor plays only with the amp on, so its hum and hiss are set in
        // the volts the amp hears: what 3df6205's Feel recalibration gave them
        // at an input of 0.248 V/V. Re-pinning that input to the jack's level
        // (StratAmp::kAmpVoltsPerJackVolt) then leaves the floor where it was.
        constexpr double humAmpVolts = 5.5e-4 * 0.248;
        constexpr double hissAmpVolts = 2.2e-4 * 0.248;
        const double toJack = 1.0 / StratAmp::kAmpVoltsPerJackVolt;
        rigHumScale = static_cast<float>(humAmpVolts * toJack * fCurve * circuitVol * (humCanceled ? 0.08 : 1.0));
        rigHissScale = static_cast<float>(hissAmpVolts * toJack * fCurve * rigHissRateScale);
        rigEmitFloor = f > 0.0;
    }
    updateTimingScale();
    applyPalm();
    if (!isDoublePartner && doublePartner)
    {
        if (current.doubleMode)
        {
            StratControls partner = current;
            partner.pickMetres = (current.pickMetres <= 0.239) ? current.pickMetres + 0.011 : current.pickMetres - 0.011;
            partner.circuit.toneNeck *= 0.96;
            partner.circuit.toneMiddle *= 0.96;
            partner.strumSeconds = clamp(current.strumSeconds * 1.15, 0.0, 0.040);
            partner.amp.on = false;
            partner.amp.cabinetOn = false;
            partner.amp.doubleMode = false;
            partner.doubleMode = false;
            doublePartner->setControls(partner);
            if (!prevDouble)
                syncDoublePartnerState();
        }
        else if (prevDouble)
        {
            doublePartner->reset();
        }
    }
}

void StratPerformer::setTempoBpm(double bpm) noexcept
{
    tempoBpm = sanitizeClamped(bpm, 40.0, 240.0, 120.0);
    updateTimingScale();
    if (!isDoublePartner && doublePartner)
        doublePartner->setTempoBpm(bpm);
}

void StratPerformer::updateTimingScale() noexcept
{
    if (!current.timingSync)
    {
        cachedTimingScale = math::Pow(2.0, 2.0 * current.articulationTiming - 1.0);
        return;
    }
    static constexpr double beats[5] = {0.125, 0.25, 1.0 / 3.0, 0.5, 1.0};
    const int idx = clamp(math::FloorToInt(current.articulationTiming * 4.0 + 0.5), 0, 4);
    // 1/8 note at 120 BPM = 0.25 s = 1.0x nominal duration scale.
    cachedTimingScale = (240.0 * beats[idx]) / tempoBpm;
}

double StratPerformer::timingDurationScale() const noexcept
{
    return cachedTimingScale;
}

double StratPerformer::slideTimingScale() const noexcept
{
    return clamp(timingDurationScale(), 0.35, 2.2);
}

double StratPerformer::bendTimingScale() const noexcept
{
    constexpr double nominalTotal = bendDelaySeconds + bendRiseSeconds;
    const double clampedTotal = clamp(nominalTotal * timingDurationScale(), 0.04, 0.60);
    return clampedTotal / nominalTotal;
}

double StratPerformer::vibratoRateHz() const noexcept
{
    const double scale = timingDurationScale();
    return clamp(scale > 1e-6 ? vibratoHz / scale : vibratoHz, 3.5, 8.5);
}

double StratPerformer::vibratoDelayScaledSeconds() const noexcept
{
    return vibratoDelaySeconds * clamp(timingDurationScale(), 0.4, 2.0);
}

double StratPerformer::effectiveStrumSeconds(double baseSeconds, double velocity) const noexcept
{
    const double scaled = strumTravelSeconds(baseSeconds, velocity) * clamp(timingDurationScale(), 0.40, 2.0);
    return scaled > 0.120 ? 0.120 : scaled;
}

void StratPerformer::setMasterTune(double cents) noexcept
{
    cents = sanitizeClamped(cents, -100.0, 100.0, 0.0);
    masterTuneCents = cents;
    guitar->setMasterTune(math::Pow(2.0, cents / 1200.0));
    if (!isDoublePartner && doublePartner)
        doublePartner->setMasterTune(cents);
}

bool StratPerformer::hasActiveNotes() const noexcept
{
    const auto active = [](const StratPerformer& p) noexcept {
        if (p.pendingCount != 0 || p.eventCount != 0)
            return true;
        for (int s = 0; s < StratEngine::stringCount; ++s)
            if (p.stringNote(s) >= 0 || (p.guitar && p.guitar->isSounding(s)))
                return true;
        // A short note may be entirely inside lookahead. Ignore controller
        // traffic so a moving wheel alone cannot keep the guitar busy.
        for (int i = 0; i < p.delayedCount; ++i)
        {
            const auto& m = p.delayed[static_cast<size_t>((p.delayedHead + i) % maxMidi)];
            // The keyswitch enabling a high harmonic may itself be queued.
            if (m.kind == MidiKind::noteOn && m.note >= lowestNote && m.note <= highestHarmonic)
                return true;
        }
        return false;
    };
    return active(*this) || (current.doubleMode && doublePartner && active(*doublePartner));
}

int StratPerformer::stringNote(int s) const noexcept
{
    return s >= 0 && s < StratEngine::stringCount ? strings[static_cast<size_t>(s)].note : -1;
}

int StratPerformer::stringFret(int s) const noexcept
{
    if (s < 0 || s >= StratEngine::stringCount)
        return 0;
    const StringState& st = strings[static_cast<size_t>(s)];
    return static_cast<int>(stoppedFret(st.fret, st.place));
}

double StratPerformer::velocityForce(int velocity) const noexcept
{
    const auto share = [](int vel) {
        const double v = clamp(vel / 127.0, 0.0, 1.0);
        return lightestShare + (1.0 - lightestShare) * math::Pow(v, velocityExponent);
    };
    return ordinaryForce * share(velocity) / share(ordinaryVelocity);
}

double StratPerformer::releaseSeconds(int s, double force, bool fingerStroke) const noexcept
{
    if (fingerStroke)
    {
        const double tip = 0.5 * pi * math::Sqrt(fingerTipKilograms / mediumStiffness);
        return fingerReleaseShare * (impedance(s) * gripDepth / force + tip);
    }
    const double thickness = thinThickness + (heavyThickness - thinThickness) * current.pick;
    const double ratio = thickness / mediumThickness;
    const double stiffness = mediumStiffness * ratio * ratio * ratio;
    const double tip = 0.5 * pi * math::Sqrt(mediumTipKilograms * ratio / stiffness);
    // A thinner, more flexible pick yields deeper along the string before
    // slipping off; at the medium reference gauge (pick = 0.5, ratio = 1)
    // this equals the calibrated gripDepth.
    return impedance(s) * (gripDepth / ratio) / force + tip;
}

// The mod wheel lowers the palm onto the strings across all play modes: off at
// 0, touching with the measured lightest palm rest at 0.1, and pressing harder
// up to the heaviest measured palm mute at 1.0.
void StratPerformer::setTouchDamper(int s, double metres, double resistance,
                                    double width, double rampSeconds) noexcept
{
    touchDamper[static_cast<size_t>(s)] = {metres, resistance, width};
    guitar->setDamper(s, 1, metres, resistance, width, rampSeconds);
}

void StratPerformer::applyPalm() noexcept
{
    if (wheel <= 0.0)
    {
        if (!palmDamperActive)
            return;
        for (int s = 0; s < StratEngine::stringCount; ++s)
            guitar->setDamper(s, 0, palmMetres, 0.0, palmWidth);
        palmDamperActive = false;
        cachedPalmEngage = -1.0;
        cachedPalmShift = 0.0;
        cachedPalmResScale = 1.0;
        return;
    }
    const double engage = math::Min(wheel / 0.1, 1.0);
    // The heel seats into the windings under firm pressure. Increase
    // the load on the existing contact without moving the rail taps.
    // The hand has less freedom to lift at the top of the wheel.
    const double u = clamp((wheel - 0.70) / 0.30, 0.0, 1.0);
    const double firm = u * u * (3.0 - 2.0 * u);
    const double pressure = clamp((wheel - 0.1) / 0.9 + palmOffset * (1.0 - 0.6 * firm), 0.0, 1.0);
    const double palmShift = palmPositionOffset;
    const double palmResScale = math::Exp(palmResOffset * firm);
    if (palmDamperActive && engage == cachedPalmEngage && firm == cachedPalmFirm
        && pressure == cachedPalmPressure && palmShift == cachedPalmShift
        && palmResScale == cachedPalmResScale)
        return;
    cachedPalmEngage = engage;
    cachedPalmFirm = firm;
    cachedPalmPressure = pressure;
    cachedPalmShift = palmShift;
    cachedPalmResScale = palmResScale;
    palmDamperActive = true;
    // Under firm pressure, the palm heel flattens and spreads slightly forward
    // along the wound strings (20 -> 25.0 mm, width 15 -> 23.0 mm; front edge
    // 36.5 mm stays within WaveguideDamper::PhaseDelay's 0.4*pi bound through
    // fret 21) while staying closer to the string's wave impedance (~1.85 kg/s),
    // absorbing upper-mid and high partials cleanly instead of forming an
    // over-stiff reflective wall that rings in the 1-2 kHz band. Plain strings
    // keep their measured contact geometry and resistance.
    const double woundMetres = clamp(palmMetres + 0.0050 * firm + palmShift, 0.0170, 0.0266);
    const double woundWidth = clamp(palmWidth + 0.0080 * firm + 0.50 * palmShift, 0.0150, 0.0238);
    const double plainMetres = clamp(palmMetres + 0.60 * palmShift, 0.0175, 0.0225);
    const double woundPressed = 1.85;
    for (int s = 0; s < StratEngine::stringCount; ++s)
    {
        const double rest = palmRestCache[static_cast<size_t>(s)];
        if (!(rest > 0.0))
            continue;
        const bool wound = StratString::construction(s).wound;
        double resistance = rest;
        if (pressure > 0.0)
        {
            if (wound && firm > 0.0)
            {
                const double target = (palmPressedResistance + (woundPressed - palmPressedResistance) * firm)
                    * palmResScale;
                resistance = rest * math::Pow(target / rest, pressure);
            }
            else
                resistance = rest * math::Exp(pressure * palmPlainLogRatio[static_cast<size_t>(s)]);
        }
        const double at = wound ? woundMetres : plainMetres;
        const double width = wound ? woundWidth : palmWidth;
        guitar->setDamper(s, 0, at, engage * resistance, width);
    }
}

bool StratPerformer::queue(const Midi& event) noexcept
{
    // With nothing held back and no lookahead an event plays now; once a
    // late note waits (Double's late guitar), what follows waits behind it,
    // so the order MIDI gave is kept.
    if (latency == 0 && delayedCount == 0 && event.time <= now)
        return false;
    Midi m = event;
    if (delayedCount > 0)
    {
        const std::int64_t last = delayed[static_cast<size_t>((delayedHead + delayedCount - 1) % maxMidi)].time;
        m.time = m.time > last ? m.time : last;
    }
    if (delayedCount == maxMidi)
    {
        // Full: the oldest plays now rather than be lost.
        const Midi oldest = delayed[static_cast<size_t>(delayedHead)];
        delayedHead = (delayedHead + 1) % maxMidi;
        --delayedCount;
        dispatch(oldest);
    }
    delayed[static_cast<size_t>((delayedHead + delayedCount) % maxMidi)] = m;
    ++delayedCount;
    return true;
}

void StratPerformer::dispatch(const Midi& m) noexcept
{
    switch (m.kind)
    {
    case MidiKind::noteOn: playNoteOn(m.channel, m.note, m.velocity, m.string); break;
    case MidiKind::noteOff: playNoteOff(m.channel, m.note); break;
    case MidiKind::bend: playPitchBend(m.channel, m.value); break;
    case MidiKind::wheel:
        wheelTarget = m.value;
        wheel = now == 0 ? m.value : wheel + wheelAlpha * (wheelTarget - wheel);
        applyPalm();
        break;
    case MidiKind::pressure:
        vibratoTarget = m.value;
        vibratoDepth = now == 0 ? m.value : vibratoDepth + wheelAlpha * (vibratoTarget - vibratoDepth);
        break;
    case MidiKind::pedal: playSustain(m.value > 0.5); break;
    }
}

void StratPerformer::noteOn(int channel, int note, int velocity, int stringIndex) noexcept
{
    if (velocity <= 0)
    {
        noteOff(channel, note);
        return;
    }
    // Double: two takes never land together. At each moment a note starts,
    // one of the two guitars, drawn at random, plays its notes a little
    // later, and each note's release keeps its lag so it lasts as long.
    int late = lateSamples;
    if (!isDoublePartner && doublePartner && current.doubleMode)
    {
        // Keyswitches are directions for both players. Only a sounding
        // note draws a new timing offset. Include queued high harmonics.
        const bool attack = note >= lowestNote && note <= highestHarmonic;
        if (attack && now != lateMoment)
        {
            lateMoment = now;
            lateIsPartner = uniformDraw(lateHand) < 0.5;
            lateDraw = static_cast<int>(math::Lround(
                (minLateSeconds + (maxLateSeconds - minLateSeconds) * uniformDraw(lateHand)) * sampleRate));
        }
        doublePartner->lateSamples = attack && lateIsPartner ? lateDraw : 0;
        doublePartner->noteOn(channel, note, velocity, stringIndex);
        doublePartner->lateSamples = 0;
        late = attack && !lateIsPartner ? lateDraw : 0;
    }
    noteLate[static_cast<size_t>(note & 127)] = late;
    Midi m;
    m.time = now + latency + late;
    m.kind = MidiKind::noteOn;
    m.channel = channel & 15;
    m.note = note;
    m.velocity = velocity;
    m.string = stringIndex;
    if (!queue(m))
    {
        playNoteOn(channel, note, velocity, stringIndex);
        return;
    }
    if (note >= lowestNote && note <= highestNote)
    {
        bool alreadyPrepared = false;
        for (int i = 0; i < eventCount; ++i)
        {
            const Event& existing = events[static_cast<size_t>(i)];
            if (existing.time == now && existing.kind == EventKind::prepare && existing.due == m.time)
            {
                alreadyPrepared = true;
                break;
            }
        }
        if (!alreadyPrepared)
        {
            // The hand reads ahead: it goes to the notes as soon as it can.
            Event e;
            e.time = now;
            e.kind = EventKind::prepare;
            e.due = m.time;
            schedule(e);
        }
    }
}

void StratPerformer::playNoteOn(int channel, int note, int velocity, int stringIndex) noexcept
{
    if (note >= firstArticulationKey && note < firstArticulationKey + articulationCount)
    {
        latched = static_cast<Articulation>(note - firstArticulationKey);
        applyPalm();
        return;
    }
    if (note >= firstStrokeKey && note < firstStrokeKey + strokeCount)
    {
        strokes = static_cast<Stroke>(note - firstStrokeKey);
        fingers = false;
        return;
    }
    if (note == fingerKey)
    {
        fingers = true;
        return;
    }
    if (note >= firstGestureKey && note < firstGestureKey + gestureCount)
    {
        latched = static_cast<Articulation>(articulationCount + note - firstGestureKey);
        applyPalm();
        return;
    }
    if (note == dampKey)
    {
        dampStrings(true);
        return;
    }
    if (note >= firstSoloKey && note < soloKeyEnd)
    {
        solo |= static_cast<std::uint8_t>(1u << (note - firstSoloKey));
        return;
    }
    if (!plays(note) || pendingCount >= maxPending)
        return;
    pending[static_cast<size_t>(pendingCount++)] = {note, channel & 15, velocity, stringIndex};
}

bool StratPerformer::plays(int note) const noexcept
{
    const int top = latched == Articulation::harmonic ? highestHarmonic
        : latched == Articulation::bend              ? highestNote + bendFrets
        : latched == Articulation::halfBend          ? highestNote + 1
                                                     : highestNote;
    return note >= lowestNote && note <= top;
}

void StratPerformer::noteOff(int channel, int note) noexcept
{
    // A latched selection has no release. Enqueuing a redundant event
    // can push a following attack back in the ordered lookahead queue.
    if ((note < lowestNote || note > highestHarmonic) && note != dampKey
        && !(note >= firstSoloKey && note < soloKeyEnd))
        return;
    if (!isDoublePartner && doublePartner && current.doubleMode)
        doublePartner->noteOff(channel, note);
    Midi m;
    m.time = now + latency + noteLate[static_cast<size_t>(note & 127)];
    m.kind = MidiKind::noteOff;
    m.channel = channel & 15;
    m.note = note;
    if (!queue(m))
        playNoteOff(channel, note);
}

void StratPerformer::playNoteOff(int channel, int note) noexcept
{
    if (note == dampKey)
    {
        dampStrings(false);
        return;
    }
    // A solo lasts while its key is held.
    if (note >= firstSoloKey && note < soloKeyEnd)
    {
        solo &= static_cast<std::uint8_t>(~(1u << (note - firstSoloKey)));
        return;
    }
    channel &= 15;
    for (int i = 0; i < pendingCount; ++i)
        if (pending[static_cast<size_t>(i)].note == note
            && pending[static_cast<size_t>(i)].channel == channel)
        {
            for (int j = i + 1; j < pendingCount; ++j)
                pending[static_cast<size_t>(j - 1)] = pending[static_cast<size_t>(j)];
            --pendingCount;
            return;
        }
    int oldestString = -1;
    std::uint64_t oldestOrder = ~std::uint64_t(0);
    for (int s = 0; s < StratEngine::stringCount; ++s)
    {
        const StringState& st = strings[static_cast<size_t>(s)];
        if (st.note == note && st.channel == channel && st.keyDown && st.order <= oldestOrder)
        {
            oldestOrder = st.order;
            oldestString = s;
        }
    }
    if (oldestString < 0)
        return;
    StringState& st = strings[static_cast<size_t>(oldestString)];
    st.keyDown = false;
    if (pedal)
        st.sustained = true;
    else if (st.chord)
    {
        // Time from the key, not the staggered pick. A short chop
        // releases the whole shape together, including queued strings.
        const double held = static_cast<double>(now - st.keyDownAt) / sampleRate;
        const double grace = clamp(held - chopSeconds, 0.0, strumGraceSeconds);
        st.strumHeld = true;
        Event letGo;
        letGo.time = now + static_cast<std::int64_t>(grace * sampleRate);
        letGo.kind = EventKind::letGo;
        letGo.string = oldestString;
        schedule(letGo);
    }
    else if (!strikeQueued(oldestString))
        release(oldestString);
}

void StratPerformer::stopRub(int s) noexcept
{
    StringState& st = strings[static_cast<size_t>(s)];
    if (st.releasing || st.shifting || st.slide)
    {
        const double at = st.releasing ? st.releaseAt
            : (st.shifting ? st.shiftTo : fingerMetres(*guitar, s, st.fret, st.place));
        guitar->rub(s, at, 0.0, 0.0);
        st.releasing = false;
        st.shifting = false;
        st.slide = false;
    }
}

void StratPerformer::release(int s) noexcept
{
    StringState& st = strings[static_cast<size_t>(s)];
    // A soft, synced strum can take 5 x 120 ms to reach the last
    // string. If the hand has already let the shape go, the pick must
    // not start a new note there with no owner to release it.
    cancelEvents(s, EventKind::strike);
    cancelEvents(s, EventKind::liftTouch);
    cancelEvents(s, EventKind::leaveString);
    // Fretted releases drop the fingertip beside the fret; open-string releases
    // damp cleanly with the picking-hand side so the fretting hand stays put.
    const double rest = st.fret, place = st.place;
    const double contact = stoppedFret(rest, place);
    const double at = contact > 0.0
        ? fingerMetres(*guitar, s, contact, place)
        : clamp(current.pickMetres + pickLine[s], 0.055, 0.160);
    stopRub(s);
    setTouchDamper(s, at, fingerResistance, fingerWidth, 0.0025);
    const double lift = steadyStroke
        ? liftSeconds
        : logBetween(shortestLiftSeconds, longestLiftSeconds, uniformDraw(fretHand));
    if (contact > 0.0)
    {
        // The reference stroke has no random draw. With the new neck loss,
        // try the measured 1, 1.5 and 2 kg/s at frets 1-19, velocity 90.
        // On each wound string 1 kg/s brings the steepest 20 ms fall
        // (100 Hz to 1 kHz) closest on average to the recorded 26-30 dB
        // interval. On the plain strings keep 2. Later lifts still vary.
        const double flesh = steadyStroke
            ? (StratString::construction(s).wound ? softestLift : fingerResistance)
            : logBetween(softestLift, firmestLift, uniformDraw(fretHand));
        guitar->liftFromFret(s, flesh);
        Event leave;
        leave.time = now + static_cast<std::int64_t>(lift * sampleRate);
        leave.kind = EventKind::leaveString;
        leave.string = s;
        schedule(leave);
    }
    // Draw the same hand pressure even at zero. Skipping rubForce there
    // also changed the placement and force of later fret landings.
    const double noise = !damping
        ? rubForce(s, releaseBrushNewtons * (2.0 * current.releaseNoise))
        : 0.0;
    const auto brushLength = static_cast<std::int64_t>(lift * sampleRate);
    if (noise > 0.0 && brushLength > 0)
        guitar->rub(s, at, brushSpeed(sampleRate, brushLength), noise);
    // The finger lets the string go still bent, as a player mutes a bend or
    // a vibrato where it is: dropping it here retuned the ringing string by
    // up to a whole tone in one step, a click and a downward swoop at every
    // release of a bent note. The next note on the string sets its own bend.
    const double bent = st.bend;
    const std::uint64_t order = st.order;
    const int prepared = st.prepared;
    const std::int64_t preparedDue = st.preparedDue;
    st = StringState {};
    st.bend = bent;
    st.order = order;
    st.released = true;
    st.restFret = rest;
    // By the end of the lift the finger has taken the note down 26 to 30 dB
    // (liftSeconds): too little is left for a slide to carry.
    st.stoppedAt = now + static_cast<std::int64_t>(lift * sampleRate);
    st.place = place;
    st.prepared = prepared;
    st.preparedDue = preparedDue;
    if (noise > 0.0 && brushLength > 0)
    {
        st.releasing = true;
        st.releaseAt = at;
        st.releaseStart = now;
        st.releaseLength = brushLength;
        st.rubNewtons = noise;
    }
    // The hand that lets a note go lies across the free strings with it
    // until it next picks. On IDMT-SMT-Guitar's Stratocaster fret runs
    // (dataset 2: frets 0 to 20 on every string, 126 releases with the other
    // five strings free), the other strings' own lines, 291 that stood 10 dB
    // over the noise before a release, fall a median 17 dB at it, into the
    // noise (32 stay 6 dB over it), and the open strings a note drives in
    // tune (unisons, octaves, fifths) are left 56 to 69 dB under its
    // strongest line (medians by string). Free, they were left here 29 to 41
    // dB under it, still ringing; under the hand, 58 dB and more, below the
    // recording's noise 77 to 85 dB down. The flesh is the finger's, where
    // the finger lies. The strings ring free from the next stroke, as the
    // recording's own lines do in each note.
    const double restHand = contact > 0.0 ? contact : hand;
    for (int t = 0; t < StratEngine::stringCount; ++t)
    {
        StringState& free = strings[static_cast<size_t>(t)];
        if (free.note >= 0 || free.released || free.handResting)
            continue;
        setTouchDamper(t, fingerMetres(*guitar, t, restHand, place), fingerResistance, fingerWidth, 0.0025);
        free.handResting = true;
    }
}

void StratPerformer::liftRestingHand() noexcept
{
    for (int t = 0; t < StratEngine::stringCount; ++t)
    {
        StringState& st = strings[static_cast<size_t>(t)];
        if (!st.handResting || st.stoppedByDamp)
            continue;
        setTouchDamper(t, 0.0, 0.0);
        st.handResting = false;
    }
}

// The fretting hand laid flat across the strings where it is: the flesh of a
// released note's finger (release, above) on every string, which lets go of
// its fret. It stays while the key is held, so strokes under it are muted.
void StratPerformer::dampStrings(bool down) noexcept
{
    damping = down;
    // Key-up admits new strokes. The notes we stopped have no pending
    // release left, so keep each contact until its own string is played.
    if (!down)
        return;
    chordStart = -1000000;
    chordStrings = 0;
    for (int s = 0; s < StratEngine::stringCount; ++s)
    {
        StringState& st = strings[static_cast<size_t>(s)];
        // A sweep already in flight ends at the damping hand. New
        // strokes played under the hand will still be muted normally.
        cancelEvents(s, EventKind::strike);
        cancelEvents(s, EventKind::letGo);
        cancelEvents(s, EventKind::liftTouch);
        cancelEvents(s, EventKind::leaveString);
        cancelEvents(s, EventKind::shift);
        cancelEvents(s, EventKind::press);
        stopRub(s);
        setTouchDamper(s, fingerMetres(*guitar, s, hand), fingerResistance, fingerWidth);
        if (st.fret != 0.0)
            guitar->setFret(s, 0.0);
        // Bent strings stay bent under the hand (release).
        const double bent = st.bend;
        const std::uint64_t order = st.order;
        st = StringState {};
        st.bend = bent;
        st.order = order;
        st.handResting = true;
        st.stoppedByDamp = true;
        st.stoppedAt = now;
    }
}

// A pick leaves the string at a tilt that changes from stroke to stroke, so
// the string's swing along the top sets off with its swing toward the poles
// or against it, and its partials' beats start at their sum or at their
// difference. On the Strat recorded direct (IDMT-SMT-Guitar, neck pickup, 78
// notes, one stroke each), the two decaying components fitted to each of the
// first six partials' envelopes over 2 s (295 fits where a pair beats one
// decay by 0.3 dB), taken back to the onset, start at their sum (cos of
// their phase over 0.5) in 30 % and at their difference (under -0.5) in
// 38 %, every string both ways. The same fit puts 73 % and 12 % on renders
// whose strokes all set the planes off together and 9 % and 72 % on renders
// whose strokes all set them apart. With every stroke alike every note beat
// alike: the 450 to 1400 Hz partials of the plain strings dipped together a
// second in and then held, where the recorded ones decline steadily. Half
// the 78 notes each way brings their early balance at 1.3 to 3.2 kHz to 2.8
// to 4.0 dB from the recording's, from 4.1 to 5.9.
bool StratPerformer::nextTiltOpposed() noexcept
{
    // xorshift32; its top bit is even enough from stroke to stroke, and from
    // this seed the first stroke after a reset sets the planes off together.
    tilt = protocodus::dsp::math::XorShift32(tilt);
    return (tilt >> 31) != 0;
}

// A standard normal draw for the hand's scatter, within 2.5 deviations; the
// first stroke after a reset lands exactly where the controls put the hand, so
// a single note measures the controls.
double StratPerformer::nextScatter() noexcept
{
    return steadyStroke ? 0.0 : normalDraw(scatter);
}

double StratPerformer::strokeForce(int velocity) noexcept
{
    double f = velocityForce(velocity) * math::Exp(forceScatter * nextScatter());
    if (isDoublePartner)
        f *= 0.94 + 0.12 * uniformDraw(playerHand);
    return f;
}

void StratPerformer::pitchBend(int channel, double position) noexcept
{
    position = sanitizeClamped(position, -1.0, 1.0, 0.0);
    if (!isDoublePartner && doublePartner && current.doubleMode)
        doublePartner->pitchBend(channel, position);
    Midi m;
    m.time = now + latency;
    m.kind = MidiKind::bend;
    m.channel = channel & 15;
    m.value = position;
    if (!queue(m))
        playPitchBend(channel, position);
}

double StratPerformer::armPosition() const noexcept
{
    const auto elapsed = now - armStart;
    if (elapsed >= armLength)
        return armTo;
    const double u = static_cast<double>(elapsed) / static_cast<double>(armLength);
    return armFrom + (armTo - armFrom) * u;
}

void StratPerformer::playPitchBend(int channel, double position) noexcept
{
    channel &= 15;
    position = sanitizeClamped(position, -1.0, 1.0, 0.0);
    if (channel == 0)
    {
        // A hand moves the arm continuously; MIDI sends where it is every
        // few milliseconds, and taken as it came each message was a step: a
        // dip sent every 31 ms became a staircase of pitch, 70% of its
        // movement (cents per second, RMS) in the steps. Inside a stream the
        // arm goes from where it is to each new place over the time since
        // the last message, so it arrives as the next one comes. A message
        // after a pause is a jump, as before. The pause is a reading of the
        // MIDI stream (controllers send at 10 Hz and more while moving), not
        // a measurement of the hand.
        mainWheelPosition = position;
        if (fingerWheel())
            position = math::Min(0.0, position);
        const std::int64_t interval = now - lastArmMessage;
        const bool streaming = lastArmMessage >= 0 && interval > 0
            && interval <= static_cast<std::int64_t>(armStreamSeconds * sampleRate);
        lastArmMessage = now;
        // Sample the previous glide at the message itself. armNow is
        // only updated every 32 samples: a message before every update
        // could otherwise restart the glide from the same point forever.
        armFrom = armPosition();
        armTo = position;
        armStart = now;
        armLength = streaming ? interval : 0;
        if (armLength == 0)
        {
            armNow = position;
            guitar->setArm(position);
        }
    }
    else
        channelBend[static_cast<size_t>(channel)]
            = clamp(position * memberBendSemitones, 0.0, maximumFingerBend);
}

void StratPerformer::modWheel(double position) noexcept
{
    if (!isDoublePartner && doublePartner && current.doubleMode)
        doublePartner->modWheel(position);
    Midi m;
    m.time = now + latency;
    m.kind = MidiKind::wheel;
    m.value = sanitizeClamped(position, 0.0, 1.0, 0.0);
    if (!queue(m))
        dispatch(m);
}

void StratPerformer::channelPressure(double position) noexcept
{
    if (!isDoublePartner && doublePartner && current.doubleMode)
        doublePartner->channelPressure(position);
    Midi m;
    m.time = now + latency;
    m.kind = MidiKind::pressure;
    m.value = sanitizeClamped(position, 0.0, 1.0, 0.0) * vibratoSemitones;
    if (!queue(m))
        dispatch(m);
}

void StratPerformer::sustain(bool down) noexcept
{
    if (!isDoublePartner && doublePartner && current.doubleMode)
        doublePartner->sustain(down);
    Midi m;
    m.time = now + latency;
    m.kind = MidiKind::pedal;
    m.value = down ? 1.0 : 0.0;
    if (!queue(m))
        playSustain(down);
}

void StratPerformer::playSustain(bool down) noexcept
{
    pedal = down;
    if (down)
        return;
    for (int s = 0; s < StratEngine::stringCount; ++s)
        if (strings[static_cast<size_t>(s)].sustained)
            release(s);
}

void StratPerformer::allNotesOff() noexcept
{
    if (!isDoublePartner && doublePartner)
        doublePartner->allNotesOff();
    pendingCount = 0;
    eventCount = 0;
    delayedHead = delayedCount = 0;
    noteLate.fill(0);
    // Let the tails die naturally, but start a new phrase. Neither a
    // ringing line nor a resting finger can lead into the next note.
    chordStart = -1000000;
    chordStrings = 0;
    orderCounter = 0;
    pedal = false;
    damping = false;
    solo = 0;
    for (int s = 0; s < StratEngine::stringCount; ++s)
    {
        StringState& st = strings[static_cast<size_t>(s)];
        st.prepared = -1;
        st.order = 0;
        // The lookahead hand may already have pressed a string that
        // the pick has not reached. Lift that finger as in unprepare().
        if (st.note >= 0 || st.fretted)
            release(s);
        else
        {
            stopRub(s);
            if (st.bend != 1.0 || st.wheelPull != 0.0 || st.wheelMotion != 0.0)
            {
                st.bend = 1.0;
                st.wheelPull = st.wheelMotion = 0.0;
                guitar->setBend(s, 1.0);
            }
            guitar->setFret(s, 0.0); // a lift under way, its end dropped above
        }
    }
}

void StratPerformer::schedule(const Event& e) noexcept
{
    if (eventCount >= maxEvents)
        return;
    int i = eventCount++;
    while (i > 0 && events[static_cast<size_t>(i - 1)].time > e.time)
    {
        events[static_cast<size_t>(i)] = events[static_cast<size_t>(i - 1)];
        --i;
    }
    events[static_cast<size_t>(i)] = e;
}

void StratPerformer::cancelEvents(int stringIndex, EventKind kind) noexcept
{
    int keep = 0;
    for (int i = 0; i < eventCount; ++i)
        if (events[static_cast<size_t>(i)].string != stringIndex
            || events[static_cast<size_t>(i)].kind != kind)
            events[static_cast<size_t>(keep++)] = events[static_cast<size_t>(i)];
    eventCount = keep;
}

bool StratPerformer::strikeQueued(int stringIndex) const noexcept
{
    for (int i = 0; i < eventCount; ++i)
        if (events[static_cast<size_t>(i)].string == stringIndex
            && events[static_cast<size_t>(i)].kind == EventKind::strike)
            return true;
    return false;
}

int StratPerformer::lineFor(const Pending& p, bool ringing, double& fret) const noexcept
{
    const bool requestedString = p.string >= 0 && p.string < StratEngine::stringCount
        && p.note >= openNote[p.string] && p.note - openNote[p.string] <= frets;
    // The latest line among `mask`'s strings, -1 none.
    const auto latestLine = [&](unsigned mask) {
        int line = -1;
        std::uint64_t latest = 0;
        for (int k = 0; k < StratEngine::stringCount; ++k)
        {
            // A tab's explicit playable string is the same constraint as in
            // assign(). An older line on another string cannot steal that note.
            if ((requestedString && k != p.string) || ((mask >> k) & 1u) == 0)
                continue;
            const StringState& st = strings[static_cast<size_t>(k)];
            // Sympathetic motion can make a string sound before a queued strum
            // has struck its owned note. That note cannot yet start a legato
            // line: fall back to picking the new note instead.
            const double at = st.note < 0 && st.released ? st.restFret : st.fret;
            const bool stopped = st.stoppedAt >= 0 && now >= st.stoppedAt;
            if (st.order > latest && at >= 0.0 && at <= frets && !strikeQueued(k)
                && (!ringing || (!stopped && guitar->isSounding(k))))
            {
                latest = st.order;
                line = k;
            }
        }
        return line;
    };
    const auto reaches = [&](int k) {
        return k >= 0 && p.note >= openNote[k] && p.note - openNote[k] <= frets;
    };
    // A soloed string's line takes the note first, if it reaches it.
    int s = solo != 0 ? latestLine(solo) : -1;
    if (!reaches(s))
        s = latestLine(0x3Fu);
    if (!reaches(s))
        return -1;
    // A key let go before this note, even in the same frame as a sequencer's
    // back-to-back notes, has already run release(): the finger came up off
    // its fret and st.fret reads 0. It still rests where it was (restFret),
    // and that is where the hammer, pull-off or slide starts. Reading 0 here
    // slid every such note up from the nut and took every pull-off for a
    // hammer-on from the open string.
    const StringState& st = strings[static_cast<size_t>(s)];
    fret = st.note < 0 && st.released ? st.restFret : st.fret;
    return s;
}

bool StratPerformer::playOnSoundingString(const Pending& p) noexcept
{
    // The line continues on the string it is ringing on. Under the Damp
    // hand nothing rings: the note is a muted stroke like any other. A
    // chord is struck, as two of its notes could take one line. A slide
    // needs the string still ringing; a hammer-on sounds on a stopped string
    // by its own impact (the hammer-on from nowhere).
    if (damping || pendingCount > 1)
        return false;
    double from = 0.0;
    const int s = lineFor(p, latched == Articulation::slide, from);
    if (s < 0)
        return false;
    const int fret = p.note - openNote[s];
    // No finger moves to the fret it is on: a repeated note is picked.
    if (static_cast<double>(fret) == from)
        return false;

    StringState& st = strings[static_cast<size_t>(s)];
    const bool lifted = st.note < 0 && st.released;
    cancelEvents(s, EventKind::letGo);
    cancelEvents(s, EventKind::liftTouch);
    cancelEvents(s, EventKind::leaveString);
    cancelEvents(s, EventKind::shift);
    cancelEvents(s, EventKind::press);
    stopRub(s);
    if (!damping)
        liftRestingHand();
    st.chord = false; // this single line releases at key-up, even after a chord
    st.strumHeld = false;
    st.released = false;
    st.handResting = false;
    st.stoppedByDamp = false;
    st.stoppedAt = -1;
    setTouchDamper(s, 0.0, 0.0);
    if (st.bend != 1.0 || st.wheelPull != 0.0 || st.wheelMotion != 0.0)
    {
        st.bend = 1.0;
        st.wheelPull = st.wheelMotion = 0.0;
        guitar->setBend(s, 1.0);
    }
    st.bendSemitones = 0.0; // the finger lets the bend down as it moves on
    if (latched == Articulation::legato)
    {
        if (fret > from)
            guitar->press(s, fret, StratEngine::actionMetres(fret), 0.5 * pressSeconds,
                          handScale(landingScatter));
        else
            guitar->setFret(s, fret);
        if (fret > 0)
            startVibrato();
        // Distribute the hammer-on impact / pull-off lateral flick into the
        // speaking length (rather than right beside the rigid fret node) and
        // scale finger release inversely with pitch so chained legatos and
        // half-step pull-offs on high frets keep clear fundamental sustain.
        const double place = nextPlace();
        const bool pullOff = fret < from;
        const double speaking = guitar->fretMetres(s, fret);
        double at = 0.0;
        if (!pullOff)
        {
            at = clamp(speaking * (1.0 - 0.16 * (0.85 + 0.30 * place)),
                       0.015, math::Max(0.015, speaking - 0.012));
        }
        else
        {
            const double oldAt = guitar->fretMetres(s, math::Max(from, 1.0));
            at = clamp(math::Min(oldAt, speaking * 0.84),
                       0.015, math::Max(0.015, speaking - 0.012));
            const double noise = !damping
                ? rubForce(s, 0.65 * releaseBrushNewtons * (2.0 * current.releaseNoise))
                : 0.0;
            const auto brushLength = static_cast<std::int64_t>(0.008 * sampleRate);
            if (noise > 0.0 && brushLength > 0)
            {
                guitar->rub(s, oldAt, brushSpeed(sampleRate, brushLength), noise);
                st.releasing = true;
                st.releaseAt = oldAt;
                st.releaseStart = now;
                st.releaseLength = brushLength;
                st.rubNewtons = noise;
            }
        }
        const double f0 = math::Max(guitar->fundamentalHz(s), 60.0);
        const double rel = clamp((pullOff ? 0.24 : 0.20) / f0,
                                 pullOff ? 0.00040 : 0.00032,
                                 pullOff ? 0.0015 : 0.0012);
        const double force = (pullOff ? legatoPullOffShare : legatoHammerShare)
            * velocityForce(p.velocity);
        guitar->pluck(s, force, at, rel, 0.0, pullOff);
        st.place = place;
        st.slide = false;
    }
    else
    {
        // After a release mid-slide, resume the finger's travel from its
        // fractional position, but restore contact at the actual fret. The
        // new slide may end there without crossing another fret.
        if (lifted)
            guitar->setFret(s, stoppedFret(from, st.place));
        st.slide = true;
        const double velNorm = clamp(static_cast<double>(p.velocity) / 127.0, 0.0, 1.0);
        st.rubNewtons = rubForce(s, slideNewtons * (0.55 + 0.55 * velNorm));
        st.slideFrom = from;
        st.slideTo = fret;
        st.slideStart = now;
        st.slideLength = static_cast<std::int64_t>(
            (slideBaseSeconds + slideSecondsPerFret * math::Abs(fret - from))
            * slideTimingScale() * sampleRate);
    }
    cancelEvents(s, EventKind::strike);
    st.note = p.note;
    st.channel = p.channel;
    st.keyDown = true;
    st.sustained = false;
    if (p.channel == 0)
        lastPickedString = fret > 0 ? s : -1;
    const double endFret = latched == Articulation::legato ? fret : from;
    st.fret = endFret;
    st.fretted = stoppedFret(endFret, st.place) > 0.0;
    st.struckAt = now;
    st.extraPressMetres = 0.0;
    guitar->setExtraFretPress(s, 0.0);
    if (fret > 0 && current.playerNoise > 0.0 && latched == Articulation::legato)
        pressForAttack(s, velocityForce(p.velocity));
    st.order = ++orderCounter;
    if (fret > 0)
        hand = fret;
    return true;
}

bool StratPerformer::prepareHarmonic(const Pending& p, double force, Event& e) noexcept
{
    // A natural harmonic, the lowest partial that gives the note, else the
    // octave harmonic over a fretted note, touched at half its length.
    // The lowest partial of string s that gives the note, 0 none.
    const auto partialOn = [&](int s) {
        // Nearest MIDI offsets of partials 2..6, rounded from
        // 12 log2(k). All are within the former 0.3 semitone tolerance.
        // This lookup selects a string only. The actual node sets pitch.
        constexpr int interval[] = {12, 19, 24, 28, 31};
        if (!strings[static_cast<size_t>(s)].keyDown)
            for (int k = 2; k <= 6; ++k)
                if (openNote[s] + interval[k - 2] == p.note)
                    return k;
        return 0;
    };
    int string = -1, partial = 0;
    double fret = 0.0;
    // A string asked for, as a tab names it, plays it if it can.
    if (p.string >= 0 && p.string < StratEngine::stringCount
        && !strings[static_cast<size_t>(p.string)].keyDown)
    {
        partial = partialOn(p.string);
        const int stopped = p.note - 12 - openNote[p.string];
        if (partial > 0)
            string = p.string;
        else if (stopped >= 1 && stopped <= frets)
        {
            string = p.string;
            partial = 2;
            fret = stopped;
        }
    }
    // The soloed strings first, then all of them. Untabbed playing prefers
    // 12-TET-compatible natural harmonics (2, 3, 4, 6) and artificial octave
    // harmonics over the 5th partial (-13.7 cents flat of equal temperament).
    for (const unsigned mask : {static_cast<unsigned>(solo), 0x3Fu})
    {
        for (const int k : {2, 3, 4, 6})
            for (int s = 0; s < StratEngine::stringCount && string < 0; ++s)
                if (((mask >> s) & 1u) != 0 && partialOn(s) == k)
                {
                    string = s;
                    partial = k;
                }
        if (string < 0)
            for (int s = StratEngine::stringCount - 1; s >= 0 && string < 0; --s)
            {
                const int f = p.note - 12 - openNote[s];
                if (((mask >> s) & 1u) != 0 && f >= 1 && f <= frets
                    && !strings[static_cast<size_t>(s)].keyDown)
                {
                    string = s;
                    partial = 2;
                    fret = f;
                }
            }
        if (string < 0)
            for (int s = 0; s < StratEngine::stringCount && string < 0; ++s)
                if (((mask >> s) & 1u) != 0 && partialOn(s) == 5)
                {
                    string = s;
                    partial = 5;
                }
    }
    if (string < 0)
        return false;

    cancelEvents(string, EventKind::strike);
    cancelEvents(string, EventKind::letGo);
    cancelEvents(string, EventKind::liftTouch);
    cancelEvents(string, EventKind::leaveString);
    cancelEvents(string, EventKind::shift);
    cancelEvents(string, EventKind::press);
    e.kind = EventKind::strike;
    e.string = string;
    e.fret = fret;
    e.force = force;
    e.harmonicPartial = partial;
    e.fingerStroke = fingers;
    // The node nearest the nut, where a player touches.
    e.touchMetres = guitar->fretMetres(string, fret) * (partial - 1) / partial;
    // The neck pickup sits close to a node of the fourth partial.
    // Use a firmer contact to keep the residual fundamental below it.
    e.touchResistance = (partial == 4 ? 0.375 : harmonicTouchShare) * impedance(string);
    e.pickOffset = strokePick;

    stopRub(string);
    StringState& st = strings[static_cast<size_t>(string)];
    st = StringState {};
    st.note = p.note;
    st.channel = p.channel;
    st.keyDown = true;
    st.keyDownAt = now;
    st.fret = fret;
    st.fretted = fret > 0.0;
    st.order = ++orderCounter;
    return true;
}

// A short descending pull-off or slide cannot start on an open string.
// At strike time the existing lookahead queue can reveal that continuation.
// Read only the next gesture, never consume it or add delay. Bound the work
// to 32 messages even under dense controller automation.
bool StratPerformer::descendingOrnament(const Pending& lead, Articulation initial, int start) const noexcept
{
    if (!current.lookahead || lead.string >= 0)
        return false;
    bool connected = initial == Articulation::legato || initial == Articulation::slide;
    if (!connected && initial != Articulation::sustain)
        return false;
    bool openCandidate = false;
    for (int pitch : openNote)
        openCandidate = openCandidate || lead.note == pitch;
    if (!openCandidate)
        return false;
    std::int64_t next = -1, lift = -1;
    int target = -1;
    for (int i = start; i < delayedCount; ++i)
    {
        const auto& m = delayed[static_cast<size_t>((delayedHead + i) % maxMidi)];
        if (next >= 0 && m.time > next)
            break;
        if (i - start >= 32)
            return false;
        if (m.kind == MidiKind::noteOff && m.note == lead.note && m.channel == lead.channel)
            lift = m.time;
        if (m.kind == MidiKind::noteOff && target >= 0 && m.note == target && m.channel == lead.channel)
            return false;
        if (m.kind != MidiKind::noteOn)
            continue;
        if (m.note == dampKey || (m.note >= firstSoloKey && m.note < soloKeyEnd)
            || (m.note >= firstGestureKey && m.note < firstGestureKey + gestureCount))
            return false;
        if (m.note >= firstArticulationKey && m.note < firstArticulationKey + articulationCount)
        {
            const auto style = static_cast<Articulation>(m.note - firstArticulationKey);
            connected = style == Articulation::legato || style == Articulation::slide;
        }
        else if (m.note >= lowestNote)
        {
            if (next >= 0 || m.channel != lead.channel || m.string >= 0 || m.note == lead.note)
                return false; // another line, a chord or explicit tablature
            next = m.time;
            target = m.note;
        }
    }
    // Only anticipate a move within one low-position hand span.
    return connected && (lift < 0 || lift >= next) && target >= lowestNote && target < lead.note && lead.note - target <= 3;
}

void StratPerformer::assign(const Pending* notes, int count, const std::array<bool, 6>& held,
                            std::uint8_t soloMask, Articulation style,
                            std::array<int, 6>& stringFor, std::uint8_t reserved, int afterLead) const noexcept
{
    // A solo outweighs every preference of the hand's below (their sum over
    // six notes stays under 350), so a note leaves the soloed strings only
    // when none of them can take it: out of their range, or each taken by
    // another note of the same chord. A soloed string an earlier key holds
    // is re-fretted, as a player moves a line along its string, though a
    // free soloed string comes first. Leaving a note out must still cost
    // more than leaving the solo.
    const double offSolo = soloMask != 0 ? 400.0 : 0.0;
    const double leftOut = 100.0 + offSolo;
    constexpr double preparedBonus = 10.0;
    // A note the hand has gone ahead for: any other place, left out
    // included, costs preparedBonus more.
    const auto preparedSomewhere = [this](int note) {
        for (const StringState& st : strings)
            if (st.prepared == note)
                return true;
        return false;
    };
    const auto preparedElsewhere = [&](int s, int note) {
        return strings[static_cast<size_t>(s)].prepared != note && preparedSomewhere(note);
    };
    // Every way of putting the notes on distinct strings, lowest note first,
    // scored as a hand would find it: frets inside a four-fret span around
    // the hand, open strings in the low positions, no held string taken, low
    // notes on low strings.
    std::array<int, 6> trial {};
    // At most one note per string.
    const int placed = count < StratEngine::stringCount ? count : StratEngine::stringCount;
    double best = 1e300;
    bool used[StratEngine::stringCount] {};
    for (int s = 0; s < StratEngine::stringCount; ++s)
        used[s] = ((reserved >> s) & 1u) != 0;
    const double handPosMetres = fretPosMetres(static_cast<int>(math::Lround(hand)));
    const double shiftDt = lastHandMoveAt > -900000
        ? clamp(static_cast<double>(now - lastHandMoveAt) / math::Max(sampleRate, 1.0), 0.025, 0.40)
        : 0.40;
    const double shiftSpeedScale = 0.40 / math::Max(shiftDt, 0.08);
    const bool stopOpen = placed == 1 && soloMask == 0 && !damping
        && descendingOrnament(notes[0], style, afterLead);
    const auto noteCost = [&](int s, int fret, const Pending& p) {
        const int note = p.note;
        double c = held[static_cast<size_t>(s)] ? 20.0 : 0.0;
        if (((soloMask >> s) & 1u) == 0)
            c += offSolo;
        // A string asked for, if it can play the note, outweighs every
        // preference of the hand's.
        if (p.string >= 0 && p.string < StratEngine::stringCount && p.string != s
            && note >= openNote[p.string] && note - openNote[p.string] <= frets)
            c += 1000.0;
        // Where the hand has already gone for this note: every other place
        // costs more. A charge, not a credit at the prepared string: the
        // search prunes on partial cost, which is a bound only while no
        // later note can lower it (a credit let it drop the prepared shape
        // for one a stretch away, C3 at the low E's 8th fret).
        if (preparedElsewhere(s, note))
            c += preparedBonus;
        // A fretted unison within reach beats the open string for a
        // descending ornament. Keep it cheaper to leave a held string alone.
        if (stopOpen && fret == 0)
            c += 9.0;
        // Vibrato needs a finger on the string: a single note goes to a
        // fret wherever one reaches it, as bends and slides do (startStroke).
        // A chord keeps its open strings.
        if (fret == 0 && style == Articulation::vibrato && placed == 1)
            c += 50.0;
        if (fret == 0)
            return c + (hand <= 4.5 ? 0.0 : (hand >= 5.0 && !lastWasOpen ? 4.0 : 3.0));
        const double low = hand - 1.0, high = hand + 3.0;
        const double outOfBox = (fret < low ? low - fret : 0.0) + (fret > high ? fret - high : 0.0);
        c += outOfBox;
        if (outOfBox > 0.0)
            c += 8.0 * shiftSpeedScale * math::Abs(fretPosMetres(fret) - handPosMetres);
        if (placed == 1 && lastPickedString >= 0)
            c += 0.04 * static_cast<double>(s > lastPickedString ? s - lastPickedString : lastPickedString - s);
        return c + 0.05 * fret;
    };
    const auto search = [&](const auto& self, int i, double cost) -> void {
        if (cost >= best)
            return;
        // The constant bound is what lets GCC see trial is never overrun
        // through the inlined recursion (-Warray-bounds).
        if (i >= placed || i >= StratEngine::stringCount)
        {
            std::array<int, 6> shapeFret {};
            shapeFret.fill(-1);
            for (int s = 0; s < StratEngine::stringCount; ++s)
                if (held[static_cast<size_t>(s)] && strings[static_cast<size_t>(s)].note >= 0)
                    shapeFret[static_cast<size_t>(s)] = strings[static_cast<size_t>(s)].fretted
                        ? static_cast<int>(math::Lround(strings[static_cast<size_t>(s)].fret))
                        : 0;
            int lowest = frets + 1, highest = 0;
            double extra = 0.0;
            for (int a = 0; a < placed; ++a)
            {
                const int sa = trial[static_cast<size_t>(a)];
                if (sa < 0)
                    continue;
                const int f = notes[a].note - openNote[sa];
                shapeFret[static_cast<size_t>(sa)] = f;
                for (int b = a + 1; b < placed; ++b)
                    if (trial[static_cast<size_t>(b)] >= 0
                        && trial[static_cast<size_t>(b)] < sa)
                        extra += 2.0;
            }
            int frettedCount = 0;
            for (int s = 0; s < StratEngine::stringCount; ++s)
            {
                const int f = shapeFret[static_cast<size_t>(s)];
                if (f > 0 && f <= frets)
                {
                    lowest = f < lowest ? f : lowest;
                    highest = f > highest ? f : highest;
                    ++frettedCount;
                }
            }
            if (lowest <= highest)
            {
                const double spanMetres = fretPosMetres(highest) - fretPosMetres(lowest);
                const int maxComfortFrets = lowest >= 10 ? 5 : 4;
                if (highest - lowest > maxComfortFrets)
                    extra += 2.5 * (highest - lowest - maxComfortFrets);
                if (spanMetres > 0.105)
                    extra += 160.0 * (spanMetres - 0.105);
            }
            // Count separate finger contacts, including short barres
            // above the index. A higher fret can sound over a barre,
            // but an open string or lower stop must break it.
            if (frettedCount > 4)
            {
                int contacts = 0;
                for (int s = 0; s < StratEngine::stringCount; ++s)
                {
                    const int f = shapeFret[static_cast<size_t>(s)];
                    if (f <= 0)
                        continue;
                    ++contacts;
                    for (int k = s - 1; k >= 0; --k)
                    {
                        const int other = shapeFret[static_cast<size_t>(k)];
                        if (other < 0 || other > f)
                            continue;
                        if (other == f)
                            --contacts;
                        break;
                    }
                }
                if (contacts > 4)
                    extra += 40.0 * (contacts - 4);
            }
            // A pick needs to mute each missed course inside a chord.
            // A small tie-breaker, never a reason to drop a pitch.
            if (placed >= 3 && !fingers)
            {
                int prior = -1;
                for (int s = 0; s < StratEngine::stringCount; ++s)
                    if (shapeFret[static_cast<size_t>(s)] >= 0)
                    {
                        if (prior >= 0)
                            extra += 0.65 * (s - prior - 1);
                        prior = s;
                    }
            }
            if (cost + extra < best)
            {
                best = cost + extra;
                stringFor = trial;
            }
            return;
        }
        // Left out, if no string can take it.
        trial[static_cast<size_t>(i)] = -1;
        self(self, i + 1, cost + leftOut + (preparedSomewhere(notes[i].note) ? preparedBonus : 0.0));
        for (int s = 0; s < StratEngine::stringCount; ++s)
        {
            const int fret = notes[i].note - openNote[s];
            if (used[s] || !stringTakes(s, notes[i].note))
                continue;
            used[s] = true;
            trial[static_cast<size_t>(i)] = s;
            self(self, i + 1, cost + noteCost(s, fret, notes[i]));
            used[s] = false;
        }
    };
    stringFor.fill(-1);
    search(search, 0, 0.0);
}

// A harder stroke is a faster hand, and the pick crosses the strings sooner:
// travel goes as one over the velocity, the Strum setting being the travel
// at the ordinary stroke (velocity 77). Asked for by the owner (2026-11-23);
// the law is ours. Below half the ordinary velocity the hand slows no
// further, so a soft strum is at most twice the setting.
double StratPerformer::strumTravelSeconds(double strumSeconds, double velocity) noexcept
{
    return strumSeconds * ordinaryVelocity / math::Max(velocity, 0.5 * ordinaryVelocity);
}

double StratPerformer::pickLineMetres(int stringIndex) noexcept
{
    return pickLine[stringIndex < 0 ? 0 : stringIndex % StratEngine::stringCount];
}

// During a run the heel rocks on the bridge over several notes. The pick
// rotates in the grip a little faster. Reuse the two independent draws for
// position and pressure, retaining a short, time-based memory of each.
// These time constants and depths are voicing estimates. No tempo grid,
// extra strikes or shifts to the player's note and release times.
double StratPerformer::mutedStroke(double position, double pressure, double amount) noexcept
{
    const double gap = static_cast<double>(now - lastStroke) / sampleRate;
    const bool connected = amount > 0.0 && lastMutedPick && gap < 0.5;
    lastMutedPick = amount > 0.0;
    if (!connected)
    {
        heel = roll = 0.0;
        mutedTightness = 0.0;
        mutedStreak = 0;
        if (!steadyStroke && amount > 0.0)
        {
            const double boundedPressure = clamp(pressure, -2.0, 2.0);
            const double boundedPos = clamp(position, -2.0, 2.0);
            palmPositionOffset = 0.0014 * boundedPressure * amount;
            palmResOffset = 0.14 * boundedPressure * amount;
            mutePressureOffset = 0.18 * boundedPressure;
            muteShiftOffset = 0.0045 * boundedPos;
        }
        else
        {
            palmPositionOffset = 0.0;
            palmResOffset = 0.0;
            mutePressureOffset = 0.0;
            muteShiftOffset = 0.0;
        }
        return 0.0;
    }

    // Ease back into separate strokes after a rest. Keep the variance
    // of the hand motion similar at eighth- and sixteenth-note speeds,
    // and reflect close follow-up chugs/mutes with tighter wrist seat & rebound.
    const double link = clamp((0.5 - gap) / 0.25, 0.0, 1.0);
    const double uClose = clamp((0.24 - gap) / 0.18, 0.0, 1.0);
    const double closeness = uClose * uClose * (3.0 - 2.0 * uClose);
    mutedTightness = amount * closeness;
    mutedStreak = math::Min(mutedStreak + 1, 16);
    const auto follow = [gap, link](double prior, double draw, double seconds) {
        const double a = link * math::Exp(-gap / seconds);
        return clamp(a * prior + math::Sqrt(1.0 - a * a) * draw, -2.0, 2.0);
    };
    heel = follow(heel, pressure, 0.58);
    roll = follow(roll, position, 0.36);
    const double blend = link * amount;
    const double rebound = ((mutedStreak & 1) ? 1.0 : -0.75) * mutedTightness;
    // The wrist anchors the pick. Deeper contact brings it slightly
    // forward while close follow-ups modulate pick clearance and wrist rebound
    // without shifting the mean palm impedance into reflectivity.
    strokePick += blend * pickScatterMetres * (0.72 * roll + 0.34 * heel - 0.45 * position)
        + 0.0022 * rebound;
    palmOffset += blend * palmScatter * (0.72 * heel - 0.55 * pressure) + 0.02 * rebound;
    palmPositionOffset = clamp(
        (0.0012 * heel + 0.0007 * mutedTightness + 0.0006 * rebound) * amount, -0.0016, 0.0018);
    palmResOffset = clamp(
        (0.14 * heel - 0.06 * mutedTightness + 0.06 * rebound) * amount, -0.18, 0.18);
    mutePressureOffset = clamp(0.22 * heel - 0.10 * mutedTightness + 0.12 * rebound, -0.28, 0.38);
    muteShiftOffset = clamp(0.008 * heel + 0.006 * roll + 0.006 * rebound, -0.015, 0.015);
    return clamp(blend * (0.55 * roll - 0.20 * heel) + 0.10 * mutedTightness * (0.50 + 0.50 * rebound),
                 -1.0, 1.0);
}

void StratPerformer::startStroke() noexcept
{
    // Sort what arrived together, lowest first.
    for (int i = 1; i < pendingCount; ++i)
        for (int j = i; j > 0 && pending[static_cast<size_t>(j - 1)].note
                                     > pending[static_cast<size_t>(j)].note;
             --j)
        {
            const Pending t = pending[static_cast<size_t>(j)];
            pending[static_cast<size_t>(j)] = pending[static_cast<size_t>(j - 1)];
            pending[static_cast<size_t>(j - 1)] = t;
        }

    const bool alternate = now - lastStroke
        < static_cast<std::int64_t>(alternateWithinSeconds * sampleRate);
    steadyStroke = lastStroke < 0;
    const double feel = current.playerNoise;
    const double feel2 = feel * feel;
    const double position = nextScatter();
    // Use the existing hand draw for the whole sweep. Bound wrist
    // rotation to a 2.5 mm tip drift either side of centre and let a
    // deeper catch load the pick slightly. Estimates at full Player Noise.
    const double roll = !steadyStroke && !fingers && !damping && latched != Articulation::deadNote
        ? feel * clamp(position * 0.5, -1.0, 1.0) : 0.0;
    strokePick = pickScatterMetres * position;
    if (!fingers && feel > 0.0)
    {
        strokePick *= 1.0 + 1.15 * feel;
        if (!steadyStroke)
            strokePick += 0.014 * (0.45 * feel + 0.55 * feel2) * (2.0 * uniformDraw(playerHand) - 1.0);
    }
    const bool palmDown = math::Max(wheel, wheelTarget) > 0.0;
    const bool stopped = damping || latched == Articulation::deadNote;
    const double pressure = (palmDown || stopped) && !steadyStroke ? normalDraw(press) : 0.0;
    palmOffset = palmScatter * pressure;
    const double amount = stopped ? 1.0 : latched == Articulation::sustain ? wheel : 0.0;
    const double edge = mutedStroke(position, pressure, fingers ? 0.0 : amount);
    if (palmDown)
        applyPalm();
    else
    {
        palmOffset = 0.0;
        palmPositionOffset = 0.0;
        palmResOffset = 0.0;
    }
    const double strokeNoiseSeed = (!steadyStroke && !fingers && (palmDown || stopped))
        ? (1.0 + uniformDraw(strokeTexture) * 1.0e6)
        : 0.0;
    // The stroke keys are the pick's: the fingers pluck a chord from its
    // lowest string up whatever stroke was latched before them (owner,
    // 2026-11-25).
    const bool priorNextStrokeUp = nextStrokeUp;
    bool strokeUp = !fingers
        && (strokes == Stroke::up || (strokes == Stroke::alternate && alternate && nextStrokeUp));
    double sign = strokeUp ? -1.0 : 1.0;

    // A bend or a slide in is struck below the note, where the hand starts;
    // it goes up to the note after the pick.
    const int below = latched == Articulation::bend ? bendFrets
        : latched == Articulation::halfBend            ? 1
        : latched == Articulation::slideIn             ? slideInFrets
                                                       : 0;
    Pending notes[6];
    int wanted[6] {};
    // How far each note comes up (down, below 0) to its fret after the pick.
    int shift[6] {};
    // A slide whose string no longer rings is picked where the finger rests
    // and slides from there (the shift slide): the finger's release took the
    // last note down 26 to 30 dB, and a slide carries only what rings.
    bool picked[6] {};
    // Reserve the touched strings first, then time the whole stroke
    // together, including ordinary notes below the harmonic range.
    Event harmonics[StratEngine::stringCount];
    int harmonicCount = 0;
    double velocity = 0.0;
    int count = 0;
    for (int i = 0; i < pendingCount; ++i)
    {
        const Pending& p = pending[static_cast<size_t>(i)];
        if ((latched == Articulation::legato || latched == Articulation::slide)
            && playOnSoundingString(p))
            continue;
        if (latched == Articulation::harmonic && harmonicCount < StratEngine::stringCount
            && prepareHarmonic(p, sign * strokeForce(p.velocity), harmonics[harmonicCount]))
        {
            velocity += p.velocity;
            ++harmonicCount;
            continue;
        }
        if (count < 6)
        {
            wanted[count] = p.note;
            notes[count] = p;
            // A bend reaches past the board, the 21st fret pushed up; a
            // slide in stops at it.
            const int reach = latched == Articulation::slideIn ? 0 : below;
            if (p.note - below >= lowestNote && p.note <= highestNote + reach)
                shift[count] = below;
            double from = 0.0;
            const int line = latched == Articulation::slide && pendingCount == 1 && !damping
                ? lineFor(p, false, from)
                : -1;
            if (line >= 0)
                from = stoppedFret(from, strings[static_cast<size_t>(line)].place);
            if (line >= 0 && from >= 1.0 && from != p.note - openNote[line])
            {
                notes[count].note = openNote[line] + static_cast<int>(from);
                notes[count].string = line;
                shift[count] = p.note - notes[count].note;
                picked[count] = true;
            }
            ++count;
        }
    }
    pendingCount = 0;
    if (count == 0 && harmonicCount == 0)
    {
        nextStrokeUp = !strokeUp;
        lastStroke = now;
        lastStrokeString = -1;
        lastStrokeCount = 0;
        return;
    }
    // A single note is placed where the hand starts, below it, so that the
    // hand finds a fret to push or slide from. A chord keeps the shape of
    // its notes, and each fretted string comes up to its note: placed by
    // where they start, two notes could need one string and one was lost.
    // Notes above the 21st fret (86..87 in Half bend / Bend) must still
    // start below 86 so assign() can place them on a string.
    for (int i = 0; i < count; ++i)
        if (!picked[i] && (count == 1 || notes[i].note > highestNote))
            notes[i].note -= shift[i];
    for (int i = 0; i < count; ++i)
        velocity += notes[i].velocity;
    // A freer stroke crosses the remaining strings faster. Keep the lead
    // on its MIDI frame and leave a zero strum exactly simultaneous.
    const double nominalTravel = effectiveStrumSeconds(current.strumSeconds, velocity / (count + harmonicCount));
    // A palm braced on the bridge shortens the pick's arc. Tighten
    // the sweep slightly so the wound strings of a muted chord overlap
    // on both strokes. Keep the leading note and a zero strum in place.
    const double brace = count > 1 && !fingers && !damping && latched == Articulation::sustain
        ? wheelTarget : 0.0;
    const double travel = (nominalTravel - edge * math::Min(0.32 * nominalTravel, 0.00065))
        * (1.0 - 0.025 * brace);

    std::array<int, 6> stringFor {};
    std::array<bool, 6> held {};
    for (int s = 0; s < StratEngine::stringCount; ++s)
        held[static_cast<size_t>(s)] = strings[static_cast<size_t>(s)].keyDown;
    // A natural harmonic already owns its touched string. A lower
    // ordinary note in the same stroke must not cancel that touch.
    std::uint8_t reserved = 0;
    for (int i = 0; i < harmonicCount; ++i)
        reserved |= static_cast<std::uint8_t>(1u << harmonics[i].string);
    if (count > 0)
        assign(notes, count, held, solo, latched, stringFor, reserved);
    // Single-note alternate picking with biomechanical economy sweep across
    // adjacent crossings: moving up one string after a downstroke
    // stays on a downstroke, continuing toward a lower string after an upstroke
    // stays on an upstroke, while skips, repeats and opposite crossings strictly
    // alternate. Multi-string chords always strictly alternate.
    // A continuous sweep is plausible within about an eighth note at
    // 120 BPM plus 50 ms margin. A slower change gets a new stroke.
    const bool sweepWindow = now - lastStroke < static_cast<std::int64_t>(0.30 * sampleRate);
    bool economySweep = false;
    if (harmonicCount == 0 && count == 1 && !fingers && strokes == Stroke::alternate && alternate
        && sweepWindow && lastStrokeCount == 1 && lastStrokeString >= 0 && stringFor[0] >= 0)
    {
        const int nextString = stringFor[0];
        if (priorNextStrokeUp && nextString == lastStrokeString + 1)
        {
            strokeUp = false;
            economySweep = true;
        }
        else if (!priorNextStrokeUp && nextString == lastStrokeString - 1)
        {
            strokeUp = true;
            economySweep = true;
        }
    }
    nextStrokeUp = !strokeUp;
    lastStroke = now;
    lastStrokeString = (harmonicCount == 0 && count == 1 && stringFor[0] >= 0) ? stringFor[0] : -1;
    lastStrokeCount = count + harmonicCount;
    sign = strokeUp ? -1.0 : 1.0;
    int first = StratEngine::stringCount, last = -1;
    for (int i = 0; i < count; ++i)
        if (stringFor[static_cast<size_t>(i)] >= 0)
        {
            first = stringFor[static_cast<size_t>(i)] < first ? stringFor[static_cast<size_t>(i)] : first;
            last = stringFor[static_cast<size_t>(i)] > last ? stringFor[static_cast<size_t>(i)] : last;
        }

    for (int i = 0; i < harmonicCount; ++i)
    {
        first = math::Min(first, harmonics[i].string);
        last = math::Max(last, harmonics[i].string);
    }
    for (int i = 0; i < harmonicCount; ++i)
    {
        Event& e = harmonics[i];
        const int crossed = strokeUp ? last - e.string : e.string - first;
        e.time = now + math::Lround(crossed * travel * sampleRate);
        schedule(e);
        // The finger lifts relative to the actual strike, even on a
        // wide voicing where the pick takes longer than the touch.
        Event lift;
        lift.time = e.time + static_cast<std::int64_t>(harmonicTouchSeconds * sampleRate);
        lift.kind = EventKind::liftTouch;
        lift.string = e.string;
        schedule(lift);
    }

    double lowestFret = frets + 1.0, highestFret = 0.0;
    bool anyOpen = false;
    for (int i = 0; i < count; ++i)
    {
        const int s = stringFor[static_cast<size_t>(i)];
        if (s < 0)
            continue;
        // From a fret, never the open string: a bend needs a finger on the
        // string and a slide one to glide. So a note the shift put on an
        // open string comes up from its first fret instead.
        const int target = wanted[i] - openNote[s];
        // A shift slide goes on the string it was picked for, or not at all.
        const bool shiftSlide = picked[i] && s == notes[i].string;
        const int rise = shiftSlide ? shift[i]
            : picked[i]             ? 0
                                    : math::Min(shift[i], math::Max(target - 1, 0));
        const int fret = target - rise;
        if (fret > frets)
            continue;
        const bool dead = latched == Articulation::deadNote;
        StringState& st = strings[static_cast<size_t>(s)];
        // A finger the hand sent ahead is on its fret already.
        const bool pressed = st.prepared == notes[i].note && st.fretted && st.fret == fret;
        const double place = pressed ? st.place : nextPlace();
        // The pick crosses every string between, muted ones included; across a
        // multi-string chord strum the wrist imparts slightly more momentum to
        // the leading strings of the stroke than the trailing ones.
        const int crossed = strokeUp ? last - s : s - first;
        const int span = math::Max(last - first, 1);
        const double strumArc = !steadyStroke && count >= 3
            ? 1.0 + (strokeUp ? 0.035 : 0.050) * (1.0 - 2.0 * static_cast<double>(crossed) / static_cast<double>(span))
            : 1.0;
        double singleContour = 1.0;
        if (count == 1 && !steadyStroke)
        {
            if (!fingers)
                singleContour = (strokeUp ? 0.975 : 1.020) * (economySweep ? 0.985 : 1.0);
            if (feel > 0.0)
                singleContour *= 1.0 + (0.14 * feel + 0.08 * feel2) * (2.0 * uniformDraw(playerHand) - 1.0);
            singleContour *= 1.0 + 0.030 * roll; // at most 3% more or less load
        }
        // Share part of the existing 14% chord variation across the
        // wrist instead of drawing each string's accent independently.
        const double sweep = 2.0 * static_cast<double>(crossed) / span - 1.0;
        const double wrist = count >= 2 && !fingers && !dead && !damping ? roll : 0.0;
        const double chordDynamic = (count >= 2 && !steadyStroke && feel > 0.0)
            ? 1.0 + (fingers || dead || damping ? 0.14 : 0.09) * feel * (2.0 * uniformDraw(playerHand) - 1.0)
                + wrist * (0.035 - 0.015 * sweep)
            : 1.0;
        Event e;
        // All strings in this strike share the same wrist motion.
        e.time = now + math::Lround(crossed * travel * sampleRate);
        e.kind = EventKind::strike;
        e.string = s;
        e.fret = dead ? 0.0 : fret;
        e.edge = edge;
        // A little more exposed tip loads the whole stroke, with a
        // smaller change on the trailing strings of a chord.
        const double leverage = 1.0 - 0.35 * static_cast<double>(crossed) / span;
        const double closeDynamic = 1.0 - 0.03 * (((mutedStreak & 1) ? 1.0 : -0.75) * mutedTightness);
        e.force = sign * strumArc * singleContour * chordDynamic * closeDynamic * strokeForce(notes[i].velocity)
            * (1.0 + 0.070 * edge * leverage);
        e.touchMetres = dead
            ? clamp(fingerMetres(*guitar, s, fret, place) + (!steadyStroke ? muteShiftOffset : 0.0),
                    0.10, guitar->fretMetres(s, 0.0) - 0.05)
            : 0.0;
        e.touchResistance = dead
            ? deadFingerResistance * (!steadyStroke ? clamp(math::Exp(mutePressureOffset), 0.78, 1.45) : 1.0)
            : 0.0;
        e.touchWidth = dead
            ? deadFingerWidth * (!steadyStroke ? clamp(1.0 + 0.45 * mutePressureOffset, 0.85, 1.25) : 1.0)
            : 0.0;
        e.mutedTightness = mutedTightness;
        e.strokeNoiseSeed = strokeNoiseSeed;
        e.mutePressure = !steadyStroke ? mutePressureOffset : 0.0;
        e.muteShift = !steadyStroke ? muteShiftOffset : 0.0;
        e.pinch = latched == Articulation::pinch;
        e.pickOffset = strokePick + 0.0025 * wrist * sweep;
        e.fingerStroke = fingers;
        e.slideFrets = latched == Articulation::slideIn || shiftSlide ? rise : 0.0;
        e.bendSemitones
            = latched == Articulation::bend || latched == Articulation::halfBend ? rise : 0.0;
        // A later note can take a string before a slow strum reaches it.
        // The old strike must not retune or excite the new note's string.
        cancelEvents(s, EventKind::strike);
        schedule(e);

        stopRub(s);
        cancelEvents(s, EventKind::letGo);
        cancelEvents(s, EventKind::leaveString);
        st = StringState {};
        st.place = place;
        if (dead || damping)
            st.stoppedAt = now;
        st.note = wanted[i];
        st.keyDownAt = now;
        st.channel = notes[i].channel;
        st.keyDown = true;
        st.fret = e.fret;
        st.fretted = !dead && fret > 0;
        st.order = ++orderCounter;
        if (fret == 0)
            anyOpen = true;
        if (fret > 0)
        {
            lowestFret = fret < lowestFret ? fret : lowestFret;
            highestFret = fret > highestFret ? fret : highestFret;
        }
    }
    // Which strings this stroke's chord has struck so far.
    if (now - chordStart > static_cast<std::int64_t>(chordWithinSeconds * sampleRate))
    {
        chordStart = now;
        chordStrings = 0;
    }
    for (int i = 0; i < count; ++i)
        if (stringFor[static_cast<size_t>(i)] >= 0)
            chordStrings |= static_cast<std::uint8_t>(1u << stringFor[static_cast<size_t>(i)]);
    for (int i = 0; i < harmonicCount; ++i)
        chordStrings |= static_cast<std::uint8_t>(1u << harmonics[i].string);
    const bool chord = (chordStrings & (chordStrings - 1)) != 0; // two strings or more
    for (int s = 0; s < StratEngine::stringCount; ++s)
        if ((chordStrings >> s) & 1u)
            strings[static_cast<size_t>(s)].chord = chord;
    // The next shape takes the hand from the strings it held for the strum,
    // once the rest of its chord has had the time to arrive and take theirs.
    for (int s = 0; s < StratEngine::stringCount; ++s)
        if (strings[static_cast<size_t>(s)].strumHeld)
        {
            cancelEvents(s, EventKind::letGo);
            Event letGo;
            letGo.time = now + static_cast<std::int64_t>(chordWithinSeconds * sampleRate);
            letGo.kind = EventKind::letGo;
            letGo.string = s;
            schedule(letGo);
        }
    // Track the left-hand anchor smoothly across the shape's fretted span.
    if (lowestFret <= frets)
    {
        if (lowestFret < hand - 1.0 || lowestFret > hand + 3.0)
        {
            hand = lowestFret;
            lastHandMoveAt = now;
        }
        else if (highestFret > hand + 3.0)
        {
            hand = math::Max(1.0, highestFret - 3.0);
            lastHandMoveAt = now;
        }
    }
    lastWasOpen = lowestFret > frets && anyOpen;
    unprepare();
}

// A finger the hand sent ahead to a note that went to another string lets
// that string go as a played note's finger does.
void StratPerformer::unprepare() noexcept
{
    for (int s = 0; s < StratEngine::stringCount; ++s)
    {
        StringState& st = strings[static_cast<size_t>(s)];
        if (st.prepared < 0 || st.note >= 0 || st.preparedDue > now)
            continue;
        st.prepared = -1;
        cancelEvents(s, EventKind::shift);
        cancelEvents(s, EventKind::press);
        if (st.shifting)
            guitar->rub(s, st.shiftTo, 0.0, 0.0);
        st.shifting = false;
        if (st.fretted)
            release(s);
    }
}

// The fretting hand reads the notes due at `due` and goes to them: on each
// string a note will take, a finger glides along it from where it rests,
// if it rests there, and presses the string to its fret, as early as the
// lookahead lets it and after the key holding the string lets go, and a
// little before the pick (the timings above).
void StratPerformer::prepareNotes(std::int64_t due) noexcept
{
    // The articulation, pedal and damping hand as they will stand then.
    Articulation style = latched;
    bool damped = damping;
    bool sust = pedal;
    std::uint8_t soloMask = solo;
    Pending notes[6];
    int count = 0;
    std::array<bool, 6> held {};
    std::array<std::int64_t, 6> freeAt {};
    freeAt.fill(-1);
    for (int s = 0; s < StratEngine::stringCount; ++s)
        held[static_cast<size_t>(s)] = strings[static_cast<size_t>(s)].keyDown;
    int afterLead = 0;
    for (; afterLead < delayedCount; ++afterLead)
    {
        Midi& m = delayed[static_cast<size_t>((delayedHead + afterLead) % maxMidi)];
        if (m.time > due)
            break;
        if (m.kind == MidiKind::noteOn)
        {
            if (m.note >= firstArticulationKey && m.note < firstArticulationKey + articulationCount)
                style = static_cast<Articulation>(m.note - firstArticulationKey);
            else if (m.note >= firstGestureKey && m.note < firstGestureKey + gestureCount)
                style = static_cast<Articulation>(articulationCount + m.note - firstGestureKey);
            else if (m.note == dampKey)
                damped = true;
            else if (m.note >= firstSoloKey && m.note < soloKeyEnd)
                soloMask |= static_cast<std::uint8_t>(1u << (m.note - firstSoloKey));
            else if (m.time == due && !m.prepared && m.note >= lowestNote && m.note <= highestNote
                     && count < 6)
            {
                m.prepared = true;
                notes[count++] = {m.note, m.channel, m.velocity, m.string};
            }
        }
        else if (m.kind == MidiKind::pedal)
        {
            sust = m.value > 0.5;
        }
        else if (m.kind == MidiKind::noteOff)
        {
            if (m.note == dampKey)
                damped = false;
            else if (m.note >= firstSoloKey && m.note < soloKeyEnd)
                soloMask &= static_cast<std::uint8_t>(~(1u << (m.note - firstSoloKey)));
            bool cancelledDue = false;
            if (m.time == due)
            {
                for (int j = 0; j < count; ++j)
                    if (notes[j].note == m.note && notes[j].channel == m.channel)
                    {
                        for (int k = j + 1; k < count; ++k)
                            notes[k - 1] = notes[k];
                        --count;
                        cancelledDue = true;
                        break;
                    }
            }
            if (!cancelledDue)
            {
                for (int s = 0; s < StratEngine::stringCount; ++s)
                {
                    const StringState& st = strings[static_cast<size_t>(s)];
                    if (st.keyDown && st.note == m.note && st.channel == m.channel && !sust)
                    {
                        held[static_cast<size_t>(s)] = false;
                        freeAt[static_cast<size_t>(s)] = m.time;
                    }
                }
            }
        }
    }
    const bool fretting = style == Articulation::sustain
        || style == Articulation::pinch || style == Articulation::vibrato;
    if (count == 0 || !fretting || damped)
        return;

    // Sort what arrived together, lowest first, matching startStroke().
    for (int i = 1; i < count; ++i)
        for (int j = i; j > 0 && notes[j - 1].note > notes[j].note; --j)
        {
            const Pending t = notes[j];
            notes[j] = notes[j - 1];
            notes[j - 1] = t;
        }

    std::array<int, 6> stringFor {};
    assign(notes, count, held, soloMask, style, stringFor, 0, afterLead);
    const auto fullPress = static_cast<std::int64_t>(pressSeconds * sampleRate);
    const auto minPress = static_cast<std::int64_t>(0.015 * sampleRate);
    const auto minShift = static_cast<std::int64_t>(0.008 * sampleRate);
    const std::int64_t latest = due - static_cast<std::int64_t>(pickGapSeconds * sampleRate);
    const bool prepSteady = steadyStroke && lastStroke < 0;
    for (int i = 0; i < count; ++i)
    {
        const int s = stringFor[static_cast<size_t>(i)];
        if (s < 0)
            continue;
        StringState& st = strings[static_cast<size_t>(s)];
        const int fret = notes[i].note - openNote[s];
        if (fret <= 0 || held[static_cast<size_t>(s)] || st.prepared >= 0)
            continue;
        const std::int64_t start = freeAt[static_cast<size_t>(s)] > now ? freeAt[static_cast<size_t>(s)] : now;
        const std::int64_t muteDone = freeAt[static_cast<size_t>(s)] >= 0
            ? freeAt[static_cast<size_t>(s)] + static_cast<std::int64_t>(0.022 * sampleRate)
            : (st.released && st.stoppedAt > now ? st.stoppedAt : now);
        const std::int64_t earliestPress = start > muteDone ? start : muteDone;
        if (latest - earliestPress < minPress)
            continue;
        st.prepared = notes[i].note;
        st.preparedDue = due;
        const double place = prepSteady
            ? placeShare
            : clamp(placeShare * math::Exp(placeScatter * normalDraw(fretHand)),
                    nearestPlace, farthestPlace);
        std::int64_t shiftLen = 0;
        // A finger already on the string, or about to be, at another fret.
        const bool resting = st.released || st.keyDown;
        const double from = st.keyDown ? st.fret : st.restFret;
        if (resting && from > 0.0 && from != fret)
        {
            const double frets = math::Abs(fret - from);
            const auto glide = static_cast<std::int64_t>(
                (slideBaseSeconds + slideSecondsPerFret * frets) * slideTimingScale() * sampleRate);
            const std::int64_t maxShift = latest - minPress - start;
            const std::int64_t desiredShift = glide < maxShift ? glide : maxShift;
            if (desiredShift >= minShift)
            {
                shiftLen = desiredShift;
                Event e;
                e.time = start;
                e.kind = EventKind::shift;
                e.string = s;
                e.from = fingerMetres(*guitar, s, from, st.place) - 0.5 * fingerWidth;
                e.to = fingerMetres(*guitar, s, fret, place) - 0.5 * fingerWidth;
                e.length = shiftLen;
                schedule(e);
            }
        }
        const std::int64_t pressStart = math::Max(start + shiftLen, muteDone);
        const std::int64_t remPress = latest - pressStart;
        const std::int64_t pressLen = remPress < fullPress ? remPress : fullPress;
        Event p;
        p.time = pressStart;
        p.kind = EventKind::press;
        p.string = s;
        p.fret = fret;
        p.place = place;
        p.length = pressLen;
        schedule(p);
    }
}

void StratPerformer::runEvent(const Event& e) noexcept
{
    const int s = e.string;
    StringState& st = strings[static_cast<size_t>(s)];
    if (e.kind == EventKind::letGo)
    {
        if (!st.strumHeld)
            return;
        st.strumHeld = false;
        if (pedal)
            st.sustained = true;
        else
            release(s);
        return;
    }
    if (e.kind == EventKind::leaveString)
    {
        // Unless the hand has fretted or struck it since.
        if (!st.fretted && st.struckAt < 0)
        {
            if (st.bend != 1.0 || st.wheelPull != 0.0 || st.wheelMotion != 0.0)
            {
                st.bend = 1.0;
                st.wheelPull = st.wheelMotion = 0.0;
                guitar->setBend(s, 1.0);
            }
            guitar->setFret(s, 0.0);
        }
        return;
    }
    if (e.kind == EventKind::liftTouch)
    {
        if (!st.handResting)
            setTouchDamper(s, 0.0, 0.0);
        return;
    }
    if (e.kind == EventKind::prepare)
    {
        prepareNotes(e.due);
        return;
    }
    if (e.kind == EventKind::shift || e.kind == EventKind::press)
    {
        // Unless the note went elsewhere, or a key took the string first.
        if (st.prepared < 0 || st.keyDown)
            return;
        if (e.kind == EventKind::shift)
        {
            stopRub(s);
            st.shifting = true;
            st.rubNewtons = rubForce(s, shiftNewtons);
            st.shiftFrom = e.from;
            st.shiftTo = e.to;
            st.shiftStart = now;
            st.shiftLength = e.length;
        }
        else
        {
            if (st.released && st.stoppedAt > now)
                return;
            cancelEvents(s, EventKind::leaveString);
            cancelEvents(s, EventKind::liftTouch);
            stopRub(s);
            // The fingertip leaves the speaking length for the fret.
            setTouchDamper(s, 0.0, 0.0);
            const double dur = e.length > 0 ? static_cast<double>(e.length) / sampleRate : pressSeconds;
            const double feel = current.playerNoise;
            const bool pressSteady = steadyStroke && lastStroke < 0;
            const double landingScale = (dur / pressSeconds)
                * (pressSteady ? 1.0 : math::Exp(landingScatter * normalDraw(fretHand)))
                * (1.0 + 1.2 * feel + 0.8 * feel * feel);
            guitar->press(s, e.fret, StratEngine::actionMetres(e.fret), dur, landingScale);
            st.fret = e.fret;
            st.place = e.place;
            st.fretted = true;
            st.released = false;
        }
        return;
    }
    cancelEvents(s, EventKind::leaveString);
    cancelEvents(s, EventKind::shift);
    cancelEvents(s, EventKind::press);
    stopRub(s);
    if (damping || e.pinch || e.touchWidth > 0.0 || e.touchResistance == 0.0)
        cancelEvents(s, EventKind::liftTouch);
    const double speaking = guitar->fretMetres(s, e.fret);
    const double palmEngage = !e.fingerStroke && wheel > 0.0 ? math::Min(wheel / 0.25, 1.0) : 0.0;
    const double lineOffset = (pickLine[s] < 0.0 && palmEngage > 0.0)
        ? pickLine[s] * (1.0 - 0.65 * palmEngage)
        : pickLine[s];
    double pickAt = current.pickMetres + lineOffset + e.pickOffset;
    const bool pinched = !damping && e.pinch;
    const bool naturalHarmonic = !damping && !pinched && e.harmonicPartial >= 2;
    const bool deadOrDamp = damping || e.touchWidth > 0.0;
    int partial = naturalHarmonic ? e.harmonicPartial : 0;
    double pinchAntinodeOffset = thumbOffsetMetres;
    if (damping)
    {
        // A stroke under the damping hand, which stays.
        const double dampAt = clamp(fingerMetres(*guitar, s, e.fret, st.place) + e.muteShift,
                                    0.10, guitar->fretMetres(s, 0.0) - 0.05);
        const double dampRes = fingerResistance * clamp(math::Exp(e.mutePressure), 0.80, 1.45);
        const double dampWidth = fingerWidth * clamp(1.0 + 0.45 * e.mutePressure, 0.85, 1.25);
        setTouchDamper(s, dampAt, dampRes, dampWidth);
        guitar->setFret(s, 0.0);
        st.fretted = false;
        st.handResting = true;
        st.stoppedByDamp = true;
    }
    else
    {
        liftRestingHand();
        // An idle open string ringing in unison can pull the measured
        // fundamental several cents either way. Rest a fingertip lightly
        // on it when one of its first six partials matches this note.
        // Leave held, releasing and already prepared chord members alone.
        if (!pinched && !deadOrDamp)
        {
            for (int t = 0; t < StratEngine::stringCount; ++t)
            {
                auto& free = strings[static_cast<size_t>(t)];
                if (t == s || free.note >= 0 || free.released || free.prepared >= 0 || free.stoppedByDamp)
                    continue;
                const int interval = st.note - openNote[t];
                if (interval == 0 || interval == 12 || interval == 19
                    || interval == 24 || interval == 28 || interval == 31)
                {
                    setTouchDamper(t, 0.085, 0.25 * fingerResistance, fingerWidth, 0.0025);
                    free.handResting = true;
                }
            }
        }
        guitar->setFret(s, e.fret);
        if (e.fret > 0.0)
            startVibrato();
        if (pinched)
        {
            const double pinchRef = e.fret > frets
                ? clamp(pickAt, 0.012, math::Max(0.012, 0.45 * speaking))
                : clamp(pickAt, 0.025, math::Min(0.250, 0.85 * speaking));
            const double coil = activePickupMetres(current.circuit, s);
            const PinchPlacement pp = pinchPlacement(speaking, pinchRef, coil);
            partial = pp.partial;
            pinchAntinodeOffset = pp.antinodeOffset;
            pickAt = (pp.node - pinchAntinodeOffset >= 0.012)
                ? (pp.node - pinchAntinodeOffset)
                : (pp.node + pinchAntinodeOffset);
            setTouchDamper(s, pp.node, impedance(s));
            Event lift;
            // Let the thumb stay for at least four fundamental cycles on
            // the lowest strings so the new partial clears the base note.
            const double hold = math::Max(touchSeconds, 4.0 / guitar->fundamentalHz(s));
            lift.time = now + static_cast<std::int64_t>(hold * sampleRate);
            lift.kind = EventKind::liftTouch;
            lift.string = s;
            schedule(lift);
        }
        else
            setTouchDamper(s, e.touchMetres, e.touchResistance, e.touchWidth);
    }
    st.struckAt = now;
    if (st.channel == 0)
        lastPickedString = st.fretted ? s : -1;
    guitar->setBend(s, st.bend);
    double effectiveForce = e.force;
    if (pinched)
        effectiveForce *= 1.85;
    else if (naturalHarmonic)
        effectiveForce *= (e.harmonicPartial <= 2 ? 1.40 : 1.55);
    else if (deadOrDamp && !e.fingerStroke)
        effectiveForce *= 1.45;
    const double brace = wheel * wheel;
    const bool woundString = StratString::construction(s).wound;
    const double seated = !e.fingerStroke && woundString
        && !naturalHarmonic && !deadOrDamp && !pinched ? brace : 0.0;
    const double chugDrive = clamp((math::Abs(effectiveForce) / ordinaryForce - 0.70) / 0.75, 0.0, 1.0);
    const double uFirm = clamp((wheel - 0.70) / 0.30, 0.0, 1.0);
    const double firmChug = uFirm * uFirm * (3.0 - 2.0 * uFirm);
    const double heavyDrive = clamp((math::Abs(effectiveForce) / ordinaryForce - 1.05) / 0.70, 0.0, 1.0);
    // Braced downward wrist weight transfers extra pick force into firm
    // wound-string chugs above an ordinary stroke while leaving soft/medium
    // notes unboosted.
    if (seated > 0.0 && firmChug > 0.0 && heavyDrive > 0.0)
        effectiveForce *= 1.0 + 0.30 * firmChug * heavyDrive;
    const double force = math::Abs(effectiveForce);
    // An upstroke catches the string from the treble side at a slightly steeper
    // wrist angle, striking 2.5 mm nearer the bridge with a slightly crisper
    // release than a downstroke.
    // The event owns its stroke direction, including the first stroke and
    // a string reached after another stroke has already been scheduled.
    const bool upstroke = effectiveForce < 0.0;
    if (pinched)
        pickAt = clamp(pickAt, 0.010, math::Max(0.010, speaking - 0.010));
    else if (naturalHarmonic)
    {
        const double pref = e.fingerStroke ? pickAt + fingerOffsetMetres : pickAt;
        pickAt = harmonicPickAntinode(speaking, e.harmonicPartial, pref);
    }
    else
    {
        if (e.fingerStroke)
            pickAt += fingerOffsetMetres;
        else if (upstroke)
            pickAt -= 0.0025;
        // On high frets keep the strike safely inside the speaking length.
        // With the palm heel resting over the saddle, smoothly map near-bridge
        // pick positions ahead of the heel edge while staying strictly monotonic.
        const double maxPick = math::Min(0.250, 0.85 * speaking);
        pickAt = clamp(pickAt, 0.025, maxPick);
        if (palmEngage > 0.0 && maxPick > 0.060)
        {
            const double clearFloor = 0.025 + 0.032 * palmEngage;
            pickAt = clearFloor + (pickAt - 0.025) * ((maxPick - clearFloor) / (maxPick - 0.025));
        }
    }
    // Near the bridge saddle the string's transverse boundary stiffness is
    // higher so the pick slips off more crisply; over the neck it yields longer.
    const double refPick = 0.109 + pickLine[s];
    const double boundaryYield = pinched
        ? math::Pow(clamp(current.pickMetres / 0.109, 0.35, 2.2), 0.22)
        : math::Pow(clamp(pickAt / refPick, 0.35, 2.2), 0.22);
    double relSeconds
        = boundaryYield * (upstroke && !e.fingerStroke ? 0.92 : 1.0) * releaseSeconds(s, force, e.fingerStroke);
    if (pinched)
        relSeconds *= 0.50;
    else if (naturalHarmonic)
        relSeconds *= 0.72;
    else if (deadOrDamp && e.mutePressure != 0.0)
        relSeconds *= clamp(1.0 - 0.16 * e.mutePressure, 0.80, 1.24);
    if (current.playerNoise > 0.0)
    {
        if (!e.fingerStroke)
        {
            // The edge can catch or slip sooner as the pick rotates in the grip.
            // This varies the existing physical contact, including on an open string.
            relSeconds *= 1.0 + 0.42 * current.playerNoise * (2.0 * uniformDraw(playerHand) - 1.0);
        }
        if (st.fretted && e.touchResistance == 0.0 && !damping && !pinched)
            pressForAttack(s, force);
    }
    // Braced picking under palm mute: keep firm wound-string chugs stiff and
    // focused without turning the release into a detached click spike, while
    // lighter strokes and plain strings keep a gentle release cushion. The
    // wider impedance-matched palm damper absorbs upper partials cleanly after
    // the initial attack.
    if (!e.fingerStroke && wheel > 0.0)
    {
        if (woundString)
        {
            const double flex = (1.0 - 0.80 * current.pick) * (1.0 - 0.30 * chugDrive);
            relSeconds += (0.028 + 0.20 * flex) * brace / guitar->fundamentalHz(s);
        }
        else
        {
            relSeconds += (0.28 - 0.12 * chugDrive) * brace / guitar->fundamentalHz(s);
        }
    }
    // A pick rolled onto its edge slips sooner, excites a sharper attack
    // and catches the winding more strongly. Apply the same angle to each
    // string, even if the strum spans several render blocks.
    relSeconds *= 1.0 - 0.32 * e.edge;
    const double contactStiffness = e.fingerStroke
        ? 500.0
        : StratString::contactStiffness * (0.65 + 0.70 * current.pick)
            * (1.0 + 0.10 * seated * chugDrive - 0.18 * seated * (1.0 - chugDrive))
            * (1.0 + 0.32 * e.edge);
    double wrapScrapeScale = e.fingerStroke
        ? 0.0
        : (0.25 + 1.45 * current.pick)
            * (woundString
                ? (1.0 - 0.14 * seated * (1.0 - 0.40 * chugDrive))
                : (1.0 - 0.50 * brace * (1.0 - 0.5 * chugDrive)))
            * (1.0 + (0.36 + 0.20 * brace) * e.edge);
    double pickTransient = 0.0;
    double strokeSeed = 0.0;
    double pickJitter = 0.0;
    if (!e.fingerStroke && !naturalHarmonic)
    {
        const double gaugeShare = clamp(impedance(s) / 0.30, 0.35, 1.0);
        const double closeBite = 1.0 + 0.12 * e.mutedTightness;
        wrapScrapeScale *= closeBite;
        pickTransient = gaugeShare * (0.25 + 1.05 * current.pick) * clamp(force / ordinaryForce, 0.45, 1.35)
            * (1.0 - 0.25 * (brace - seated))
            * (1.0 + 0.35 * brace * e.edge)
            * closeBite;
        if (deadOrDamp)
        {
            wrapScrapeScale *= 1.45;
            pickTransient *= 1.45;
        }
        const double baseMutedJitter = e.strokeNoiseSeed > 0.0
            ? (0.28 + 0.34 * e.mutedTightness) * (deadOrDamp ? 1.0 : math::Min(wheel / 0.35, 1.0))
            : 0.0;
        if (baseMutedJitter > 0.0)
        {
            strokeSeed = e.strokeNoiseSeed;
            pickJitter = baseMutedJitter;
        }
        if (current.playerNoise > 0.0)
        {
            const double f = current.playerNoise;
            const double f2 = f * f;
            strokeSeed = 1.0 + uniformDraw(playerHand) * 1e6;
            pickJitter = baseMutedJitter + (1.0 - baseMutedJitter) * f;
            pickTransient *= 1.0 + 0.40 * f + 0.35 * f2;
            wrapScrapeScale *= (1.0 + 0.85 * f + 0.65 * f2) * (1.0 + 0.40 * f * (2.0 * uniformDraw(playerHand) - 1.0));
        }
    }
    const double stickSpeed = clamp(pushRatio * force / (2.0 * impedance(s)), -50.0, 50.0);
    guitar->pluck(s, force, pickAt, relSeconds,
                  stickSpeed, nextTiltOpposed(), heldShare,
                  contactStiffness, wrapScrapeScale, strokeSeed, pickTransient, pickJitter, e.edge,
                  strokeTuning(s, e.fret, partial, deadOrDamp ? 0.0 : wheelTarget,
                               current.circuit.position, force));
    if (e.slideFrets != 0.0 && !damping)
    {
        st.slide = true;
        const double velNorm = clamp(force / (1.8 * ordinaryForce), 0.0, 1.0);
        st.rubNewtons = rubForce(s, slideNewtons * (0.55 + 0.55 * velNorm));
        st.slideFrom = e.fret;
        st.slideTo = e.fret + e.slideFrets;
        st.slideStart = now;
        st.slideLength = static_cast<std::int64_t>(
            (slideBaseSeconds + slideSecondsPerFret * math::Abs(e.slideFrets))
            * slideTimingScale() * sampleRate);
    }
    if (e.bendSemitones > 0.0 && !damping)
    {
        const double bendScale = bendTimingScale();
        st.bendSemitones = e.bendSemitones;
        st.bendStart = now + static_cast<std::int64_t>(bendDelaySeconds * bendScale * sampleRate);
        st.bendLength = static_cast<std::int64_t>(bendRiseSeconds * bendScale * sampleRate);
    }
    if (!st.keyDown && !st.sustained && !st.strumHeld && st.note >= 0)
        release(s);
}

void StratPerformer::pressForAttack(int s, double force) noexcept
{
    // A more emphatic landing pulls extra length down behind the fret.
    // Its axial stiffness sets the pitch rise separately on each string.
    auto& st = strings[static_cast<size_t>(s)];
    const double f = current.playerNoise;
    const double grip = 0.6 + 0.4 * uniformDraw(playerHand);
    st.extraPressMetres = math::Max(0.0, 1.0 - 10.0 * wheelTarget)
        * (16e-6 * f + 14e-6 * f * f) * grip * clamp(force / ordinaryForce, 0.0, 1.4);
    guitar->setExtraFretPress(s, st.extraPressMetres);
}

double StratPerformer::rubForce(int s, double newtons) noexcept
{
    const double baseline = newtons * handScale(rubScatter);
    if (current.playerNoise == 0.0)
        return baseline;
    // Wraps catch the moving fingertip more strongly than the bare treble strings.
    const double friction = StratString::construction(s).wound ? 2.4 : 1.1;
    return baseline * (1.0 + friction * current.playerNoise);
}

double StratPerformer::nextPlace() noexcept
{
    return steadyStroke ? placeShare
                        : clamp(placeShare * math::Exp(placeScatter * normalDraw(fretHand)),
                                nearestPlace, farthestPlace);
}

double StratPerformer::handScale(double logSpread) noexcept
{
    return steadyStroke ? 1.0 : math::Exp(logSpread * normalDraw(fretHand));
}

// A newly fretted note: the hand rocks from it afresh, after the pick. Any
// fretted string already mid-rock eases back to its fret over pressSeconds
// rather than snapping down in a single control step.
void StratPerformer::startVibrato() noexcept
{
    const double currentRock = vibratoCycleDepth * (0.5 - 0.5 * math::Cos(vibratoPhase));
    if (currentRock > 0.0)
        for (StringState& st : strings)
            if (st.fretted && st.struckAt >= 0)
            {
                st.vibratoFrom = currentRock;
                st.vibratoSettleStart = now;
            }
    vibratoPhase = 0.0;
    vibratoHold = static_cast<std::int64_t>(vibratoDelayScaledSeconds() * sampleRate);
    vibratoCycleHz = vibratoRateHz() * math::Exp(-vibratoPeriodScatter * normalDraw(wobble));
    vibratoCycleDepth = math::Exp(vibratoDepthScatter * normalDraw(wobble));
}

bool StratPerformer::controlUpdateIdle() const noexcept
{
    if (wheel != wheelTarget || vibratoDepth != vibratoTarget || armLength > 0 || vibratoHold > 0)
        return false;
    const double vib = latched == Articulation::vibrato && vibratoDepth < latchedVibratoSemitones
        ? latchedVibratoSemitones
        : vibratoDepth;
    if (vib > 0.0)
        return false;
    for (int s = 0; s < StratEngine::stringCount; ++s)
    {
        const StringState& st = strings[static_cast<size_t>(s)];
        if (st.slide || st.extraPressMetres > 0.0 || st.shifting || st.releasing
            || (st.note >= 0 && st.fretted))
            return false;
    }
    return true;
}

void StratPerformer::controlUpdate() noexcept
{
    if (wheel != wheelTarget)
    {
        wheel = protocodus::dsp::control::SettlingGlide(wheel, wheelTarget, wheelAlpha, 1e-4);
        applyPalm();
    }
    if (vibratoDepth != vibratoTarget)
        vibratoDepth = protocodus::dsp::control::SettlingGlide(vibratoDepth, vibratoTarget, wheelAlpha, 1e-4);
    if (armLength > 0)
    {
        armNow = armPosition();
        if (now - armStart >= armLength)
            armLength = 0;
        guitar->setArm(armNow);
    }
    // Each cycle starts on the note, so a new cycle's rate and depth join
    // the last without a step.
    if (vibratoHold > 0)
        vibratoHold -= StratEngine::controlPeriod;
    else
    {
        vibratoPhase += 2.0 * pi * vibratoCycleHz * StratEngine::controlPeriod / sampleRate;
        if (vibratoPhase > 2.0 * pi)
        {
            vibratoPhase -= 2.0 * pi;
            vibratoCycleHz = vibratoRateHz() * math::Exp(-vibratoPeriodScatter * normalDraw(wobble));
            vibratoCycleDepth = math::Exp(vibratoDepthScatter * normalDraw(wobble));
        }
    }
    double rock = 0.0;
    bool haveRock = false;
    const auto settleLength = static_cast<std::int64_t>(pressSeconds * sampleRate);
    for (int s = 0; s < StratEngine::stringCount; ++s)
    {
        StringState& st = strings[static_cast<size_t>(s)];
        if (st.slide)
        {
            // The finger glides; the frets under it stop the string, each in
            // turn as the fingertip, its place behind the one it stops
            // (fingerMetres), crosses the one before. So a slide steps
            // through every fret between, as a fretted glissando does.
            const double before = stoppedFret(st.fret, st.place);
            const double u = st.slideLength > 0
                ? static_cast<double>(now - st.slideStart) / static_cast<double>(st.slideLength)
                : 1.0;
            if (u >= 1.0)
            {
                st.fret = st.slideTo;
                st.slide = false;
            }
            else
                st.fret = st.slideFrom + (st.slideTo - st.slideFrom) * u * u * (3.0 - 2.0 * u);
            const double nextFret = stoppedFret(st.fret, st.place);
            if (nextFret != before)
            {
                if (nextFret > 0.0)
                {
                    st.fretted = true;
                    guitar->press(s, nextFret, 0.045 * StratEngine::actionMetres(nextFret),
                                  0.25 * pressSeconds, 0.25);
                }
                else
                {
                    // The string sounds open as soon as the finger clears
                    // the first fret, before the slide finishes. It cannot
                    // carry the finger's bend or vibrato past that point.
                    st.fretted = false;
                    if (st.bend != 1.0 || st.wheelPull != 0.0 || st.wheelMotion != 0.0)
                    {
                        st.bend = 1.0;
                        st.wheelPull = st.wheelMotion = 0.0;
                        guitar->setBend(s, 1.0);
                    }
                    guitar->setFret(s, nextFret);
                }
            }
            // The pressing finger rubs along the string as it goes.
            const double travel
                = math::Abs(guitar->fretMetres(s, st.slideTo) - guitar->fretMetres(s, st.slideFrom));
            const double speed = st.slide && st.slideLength > 0
                ? travel * sampleRate / st.slideLength * 6.0 * u * (1.0 - u)
                : 0.0;
            guitar->rub(s, guitar->fretMetres(s, st.fret), speed, st.rubNewtons);
        }
        if (st.extraPressMetres > 0.0)
        {
            // Let the initial squeeze settle within 90 ms of the pick. The
            // underlying fretted tuning already includes the normal static force.
            const double u = clamp(static_cast<double>(now - st.struckAt) / (0.090 * sampleRate), 0.0, 1.0);
            guitar->setExtraFretPress(s, st.extraPressMetres * (1.0 - reach(u)));
            if (u >= 1.0)
                st.extraPressMetres = 0.0;
        }
        if (st.shifting)
        {
            const double u = st.shiftLength > 0
                ? static_cast<double>(now - st.shiftStart) / static_cast<double>(st.shiftLength)
                : 1.0;
            if (u >= 1.0)
            {
                guitar->rub(s, st.shiftTo, 0.0, 0.0);
                st.shifting = false;
            }
            else
            {
                const double travel = st.shiftTo - st.shiftFrom;
                const double shiftSpeed = math::Min(math::Abs(travel) * sampleRate / st.shiftLength * reachSpeed(u), 1.8);
                guitar->rub(s, st.shiftFrom + travel * reach(u),
                            shiftSpeed,
                            st.rubNewtons);
            }
        }
        if (st.releasing)
        {
            const auto elapsed = now - st.releaseStart;
            if (elapsed >= st.releaseLength)
            {
                guitar->rub(s, st.releaseAt, 0.0, 0.0);
                st.releasing = false;
            }
            else
                guitar->rub(s, st.releaseAt, brushSpeed(sampleRate, st.releaseLength, elapsed), st.rubNewtons);
        }
        if (st.note < 0 || !st.fretted)
            continue;
        double pushed = 0.0;
        if (st.bendSemitones > 0.0)
            pushed = st.bendSemitones
                * (st.bendLength > 0
                       ? reach(clamp(static_cast<double>(now - st.bendStart)
                                         / static_cast<double>(st.bendLength), 0.0, 1.0))
                       : 1.0);
        const double depth = latched == Articulation::vibrato && vibratoDepth < latchedVibratoSemitones
            ? latchedVibratoSemitones
            : vibratoDepth;
        double stringRock = 0.0;
        if (st.vibratoFrom > 0.0)
        {
            if (settleLength > 0 && now - st.vibratoSettleStart < settleLength)
                stringRock = st.vibratoFrom
                    * (1.0 - reach(static_cast<double>(now - st.vibratoSettleStart)
                                   / static_cast<double>(settleLength)));
            else
                st.vibratoFrom = 0.0;
        }
        if (depth != 0.0 && st.vibratoFrom == 0.0)
        {
            if (!haveRock)
            {
                rock = vibratoPhase != 0.0
                    ? vibratoCycleDepth * (0.5 - 0.5 * math::Cos(vibratoPhase))
                    : 0.0;
                haveRock = true;
            }
            stringRock = rock;
        }
        double playerPull = st.channel != 0 ? channelBend[static_cast<size_t>(st.channel)] : 0.0;
        if (st.channel == 0 && (fingerWheel() || st.wheelPull > 0.0 || st.wheelMotion > 0.0))
        {
            if (fingerWheel() && lastPickedString == s)
                playerPull = 2.0 * math::Max(mainWheelPosition, 0.0);
            const double rate = playerPull > st.wheelMotion ? pullRise : pullRelease;
            st.wheelMotion += rate * (playerPull - st.wheelMotion);
            st.wheelPull += rate * (st.wheelMotion - st.wheelPull);
            if (math::Abs(st.wheelPull - playerPull) < 1.0e-5
                && math::Abs(st.wheelMotion - playerPull) < 1.0e-5)
                st.wheelPull = st.wheelMotion = playerPull;
            playerPull = st.wheelPull;
        }
        const double semitones = playerPull + pushed + depth * stringRock;
        const double ratio = semitones == 0.0 ? 1.0 : math::Pow(2.0, semitones / 12.0);
        if (ratio != st.bend)
        {
            guitar->setBend(s, ratio);
            st.bend = ratio;
        }
    }
}

void StratPerformer::renderRawJack(float* jackOut, int samples, bool includeRigFloor, float* micOut,
                                    StratEngine::CoilBuffers coils) noexcept
{
    if (pendingCount > 0)
        startStroke();
    int done = 0;
    while (done < samples)
    {
        if (now % StratEngine::controlPeriod == 0)
            controlUpdate();
        if (delayedCount > 0 && delayed[static_cast<size_t>(delayedHead)].time <= now)
        {
            while (delayedCount > 0 && delayed[static_cast<size_t>(delayedHead)].time <= now)
            {
                const Midi m = delayed[static_cast<size_t>(delayedHead)];
                delayedHead = (delayedHead + 1) % maxMidi;
                --delayedCount;
                dispatch(m);
            }
            if (pendingCount > 0)
                startStroke();
        }
        while (eventCount > 0 && events[0].time <= now)
        {
            const Event e = events[0];
            for (int i = 1; i < eventCount; ++i)
                events[static_cast<size_t>(i - 1)] = events[static_cast<size_t>(i)];
            --eventCount;
            runEvent(e);
        }
        std::int64_t chunk = samples - done;
        if (eventCount > 0 || delayedCount > 0 || !controlUpdateIdle())
        {
            const std::int64_t toControl = StratEngine::controlPeriod - now % StratEngine::controlPeriod;
            chunk = chunk < toControl ? chunk : toControl;
            if (eventCount > 0 && events[0].time - now < chunk)
                chunk = events[0].time - now;
            if (delayedCount > 0 && delayed[static_cast<size_t>(delayedHead)].time - now < chunk)
                chunk = delayed[static_cast<size_t>(delayedHead)].time - now;
        }
        guitar->process(jackOut + done, micOut ? micOut + done : nullptr, static_cast<int>(chunk), coils);
        for (auto& buffer : coils)
            if (buffer) buffer += chunk;
        done += static_cast<int>(chunk);
        now += chunk;
    }
    if (includeRigFloor)
    {
        const float humScale = rigHumScale;
        const float hissScale = rigHissScale;
        const float pinkPole = rigPinkPole;
        const double stepSin = rigHumStepSin;
        const double stepCos = rigHumStepCos;
        const float attackAlpha = rigAttackAlpha;
        const float releaseStep = rigReleaseStep;
        const int holdTarget = rigHoldTarget;
        const bool emitFloor = rigEmitFloor;
        double hSin = rigHumSin;
        double hCos = rigHumCos;
        for (int i = 0; i < samples; ++i)
        {
            const bool signalPresent = protocodus::dsp::math::Abs(jackOut[i]) > 2.0e-4f;
            if (signalPresent)
            {
                rigHoldSamples = holdTarget;
                rigFloorEnv += attackAlpha * (1.0f - rigFloorEnv);
            }
            else if (rigHoldSamples > 0)
            {
                --rigHoldSamples;
            }
            else if (rigFloorEnv > 0.0f)
            {
                rigFloorEnv = rigFloorEnv > releaseStep ? rigFloorEnv - releaseStep : 0.0f;
                if (rigFloorEnv < 1e-5f)
                    rigFloorEnv = 0.0f;
            }
            if (emitFloor && rigFloorEnv > 0.0f)
            {
                const double s = hSin * stepCos + hCos * stepSin;
                const double c = hCos * stepCos - hSin * stepSin;
                hSin = s;
                hCos = c;
                const double s2 = 2.0 * s * c;
                const double s3 = s * (3.0 - 4.0 * s * s);
                const float hum = humScale * static_cast<float>(0.55 * s + 0.30 * s2 + 0.15 * s3);
                const float white = math::SignedXorShift32(rigNoiseState);
                rigPinkState += pinkPole * (white - rigPinkState);
                if (protocodus::dsp::math::Abs(rigPinkState) < 1e-12f)
                    rigPinkState = 0.0f;
                const float hiss = hissScale * (0.45f * white + 0.55f * rigPinkState);
                jackOut[i] += rigFloorEnv * (hum + hiss);
            }
        }
        if (emitFloor)
        {
            const double norm2 = hSin * hSin + hCos * hCos;
            if (norm2 > 0.0)
            {
                const double inv = 0.5 * (3.0 - norm2);
                hSin *= inv;
                hCos *= inv;
            }
            rigHumSin = hSin;
            rigHumCos = hCos;
        }
    }
    else
    {
        rigFloorEnv = 0.0f;
        rigHoldSamples = 0;
        rigPinkState = 0.0f;
    }
}

// A second take starts on the next note. Bridge the routing change
// before the limiter so a held note cannot step to silence or back.
void StratPerformer::finishFrame(std::array<float, 2>& frame) noexcept
{
    for (size_t side = 0; side < frame.size(); ++side)
        frame[side] = static_cast<float>(takeSwitch[side].Process(frame[side]));
    limiter.Process(frame);
}

void StratPerformer::render(float* left, float* right, int samples, Taps taps) noexcept
{
    if (!left || !right || samples <= 0)
        return;
    const double targetGain = outputGain;
    const double gainAlpha = outputGainAlpha;
    const bool gainSettled = (outputGainCurrent == targetGain);
    auto nextGain = [&]() noexcept {
        outputGainCurrent = control::SettlingGlide(outputGainCurrent, targetGain, gainAlpha, 1.0e-6);
        return outputGainCurrent;
    };
    // The microphone runs while it is heard or fading out; when it starts
    // again it starts clean.
    const bool micOn = current.micLevel > 0.0 || micLevelNow > 0.0
        || current.micAmp > 0.0 || micAmpNow > 0.0 || current.micCab > 0.0 || micCabNow > 0.0
        || current.micRoom > 0.0 || micRoomNow > 0.0 || micRoom.Active();
    if (micOn && !micRan)
    {
        micTap = math::Clamp(amp.delaySamples(), 0, micDelaySize - 1);
        micNextTap = micTap;
        micTapMix = 0.0;
        micSignNow = current.micInvert ? -1.0 : 1.0;
        micDelay.Reset();
        micRoom.Reset();
        micL = {};
        micR = {};
    }
    micRan = micOn;
    // Recording the dry mic does not enable its sends or touch the main mix.
    const bool captureMic = micOn || taps.stringMic;
    const auto copyMic = [](protocodus::dsp::rigs::StereoTap tap, const float* l, const float* r, int n) {
        if (tap)
            for (int i = 0; i < n; ++i)
                tap.Write(i, micVoltsPerPascal * l[i], micVoltsPerPascal * r[i]);
    };
    const auto limitBlock = [&](float* l, float* r, int n) noexcept {
        if (gainSettled)
        {
            const bool unitGain = (targetGain == 1.0);
            for (int i = 0; i < n; ++i)
            {
                std::array<float, 2> frame {unitGain ? l[i] : static_cast<float>(l[i] * targetGain),
                                            unitGain ? r[i] : static_cast<float>(r[i] * targetGain)};
                finishFrame(frame);
                l[i] = frame[0];
                r[i] = frame[1];
            }
            return;
        }
        for (int i = 0; i < n; ++i)
        {
            const double g = nextGain();
            std::array<float, 2> frame {static_cast<float>(l[i] * g), static_cast<float>(r[i] * g)};
            finishFrame(frame);
            l[i] = frame[0];
            r[i] = frame[1];
        }
    };
    if (current.doubleMode && doublePartner)
    {
        int offset = 0;
        while (offset < samples)
        {
            const int n = samples - offset < static_cast<int>(partnerBuf.size())
                              ? samples - offset
                              : static_cast<int>(partnerBuf.size());
            float* lPtr = left + offset;
            float* rPtr = right + offset;
            const auto part = taps.Offset(offset);
            renderRawJack(lPtr, n, current.amp.on, captureMic ? micBuf.data() : nullptr, part.Coils<3>(false, false));
            doublePartner->renderRawJack(partnerBuf.data(), n, current.amp.on,
                                         captureMic ? partnerMicBuf.data() : nullptr, part.Coils<3>(true, false));
            copyMic(part.stringMic, micBuf.data(), partnerMicBuf.data(), n);
            // Bypassed, the stage passes both guitars through and keeps the
            // dry signal's history for its mix to line up with when it wakes.
            if (micOn)
            {
                routeMic(micBuf.data(), partnerMicBuf.data(), n);
                amp.processDual(lPtr, partnerBuf.data(), lPtr, rPtr, n, micL.sends(), micR.sends(), part.rig);
                addMic(lPtr, rPtr, n);
            }
            else
                amp.processDual(lPtr, partnerBuf.data(), lPtr, rPtr, n, {}, {}, part.rig);
            limitBlock(lPtr, rPtr, n);
            offset += n;
        }
        return;
    }
    if (!captureMic)
    {
        renderRawJack(left, samples, current.amp.on, nullptr, taps.Coils<3>(false, true));
        taps.MirrorCoils(samples);
        amp.process(left, left, right, samples, {}, taps.rig);
        limitBlock(left, right, samples);
        return;
    }
    for (int offset = 0; offset < samples;)
    {
        const int n = samples - offset < static_cast<int>(micBuf.size()) ? samples - offset
                                                                          : static_cast<int>(micBuf.size());
        float* l = left + offset;
        float* r = right + offset;
        const auto part = taps.Offset(offset);
        renderRawJack(l, n, current.amp.on, micBuf.data(), part.Coils<3>(false, true));
        part.MirrorCoils(n);
        copyMic(part.stringMic, micBuf.data(), micBuf.data(), n);
        if (micOn)
            routeMic(micBuf.data(), micBuf.data(), n);
        amp.process(l, l, r, n, micOn ? micL.sends() : StratAmp::Sends {}, part.rig);
        if (micOn)
            addMic(l, r, n);
        limitBlock(l, r, n);
        offset += n;
    }
}

void StratPerformer::routeMic(const float* micLeft, const float* micRight, int samples) noexcept
{
    const double sign = current.micInvert ? -1.0 : 1.0;
    const int delay = math::Clamp(amp.delaySamples(), 0, micDelaySize - 1);
    const bool singleSource = (micLeft == micRight);
    const bool settled = micLevelNow == current.micLevel && micAmpNow == current.micAmp
        && micCabNow == current.micCab && micRoomNow == current.micRoom
        && micSignNow == sign && micTap == delay && micTapMix == 0.0;
    if (settled)
    {
        const double volts = micVoltsPerPascal * micSignNow;
        const double ampVolts = volts * micAmpNow;
        const double cabVolts = volts * micCabNow;
        const double levelVolts = volts * micLevelNow;
        const double roomVolts = volts * micRoomNow;
        const bool roomOn = micRoomNow > 0.0 || micRoom.Active();
        for (int i = 0; i < samples; ++i)
        {
            const float inL = micLeft[i];
            const float inR = micRight[i];
            micDelay.Write(math::Float2::Of(inL, inR));
            const math::Float2 heard = micDelay.Tap(micTap);
            const double l = heard[0], r = heard[1];
            micL.amp[i] = static_cast<float>(ampVolts * inL);
            micL.cab[i] = static_cast<float>(cabVolts * l);
            if (!singleSource)
            {
                micR.amp[i] = static_cast<float>(ampVolts * inR);
                micR.cab[i] = static_cast<float>(cabVolts * r);
            }
            micL.direct[i] = levelVolts * l;
            micR.direct[i] = levelVolts * r;
            if (roomOn)
                micRoom.Process(roomVolts * l, roomVolts * r, micL.direct[i], micR.direct[i]);
        }
        return;
    }
    for (int i = 0; i < samples; ++i)
    {
        micLevelNow = control::Slew(micLevelNow, current.micLevel, micStep);
        micAmpNow = control::Slew(micAmpNow, current.micAmp, micStep);
        micCabNow = control::Slew(micCabNow, current.micCab, micStep);
        micRoomNow = control::Slew(micRoomNow, current.micRoom, micStep);
        micSignNow = control::Slew(micSignNow, sign, 2.0 * micStep);
        micDelay.Write(math::Float2::Of(micLeft[i], micRight[i]));
        const math::Float2 heard = micDelay.Tap(micTap);
        double l = heard[0], r = heard[1];
        if (micTap != delay || micTapMix > 0.0)
        {
            // Bypassing the amp or changing model can move its output by
            // 11 or 15 samples depending on quality. Reverse in place if
            // automation returns to the original delay during the fade.
            if (micTapMix == 0.0)
                micNextTap = delay;
            micTapMix = micTap == delay ? math::Max(0.0, micTapMix - micStep)
                                        : math::Min(1.0, micTapMix + micStep);
            const math::Float2 next = micDelay.Tap(micNextTap);
            l += micTapMix * (next[0] - l);
            r += micTapMix * (next[1] - r);
            if (micTapMix == 1.0)
            {
                micTap = micNextTap;
                micTapMix = 0.0;
            }
        }
        // Amp input precedes oversampling. All other destinations follow
        // the amp's group delay, including the independent studio return.
        const double volts = micVoltsPerPascal * micSignNow;
        micL.amp[i] = static_cast<float>(volts * micAmpNow * micLeft[i]);
        micL.cab[i] = static_cast<float>(volts * micCabNow * l);
        if (!singleSource)
        {
            micR.amp[i] = static_cast<float>(volts * micAmpNow * micRight[i]);
            micR.cab[i] = static_cast<float>(volts * micCabNow * r);
        }
        micL.direct[i] = volts * micLevelNow * l;
        micR.direct[i] = volts * micLevelNow * r;
        micRoom.Process(volts * micRoomNow * l, volts * micRoomNow * r, micL.direct[i], micR.direct[i]);
    }
}

void StratPerformer::addMic(float* left, float* right, int samples) noexcept
{
    for (int i = 0; i < samples; ++i)
    {
        left[i] = static_cast<float>(left[i] + micL.direct[i]);
        right[i] = static_cast<float>(right[i] + micR.direct[i]);
    }
}

void StratPerformer::render(float* out, int samples) noexcept
{
    if (!out || samples <= 0)
        return;
    // Both sides' mean, a piece at a time: with the amp off they are the
    // jack's, the same to the bit.
    std::array<float, 64> right {};
    for (int done = 0; done < samples; done += static_cast<int>(right.size()))
    {
        const int n = samples - done < static_cast<int>(right.size()) ? samples - done : static_cast<int>(right.size());
        render(out + done, right.data(), n);
        for (int i = 0; i < n; ++i)
            out[done + i] = 0.5f * (out[done + i] + right[static_cast<std::size_t>(i)]);
    }
}

} // namespace electry
