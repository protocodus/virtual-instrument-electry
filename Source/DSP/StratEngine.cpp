#include "StratEngine.h"

#include "DspCompatibility.h"
#include "ProtocodusDSP/Filters/StringIntonation.h"
#include "ProtocodusDSP/Math/Builtins.h"
#include "ProtocodusDSP/Math/FastMath.h"

#include <limits>

namespace electry
{
namespace
{
namespace math = protocodus::dsp::math;
constexpr double pi = math::kPi;

// Coil centres from the saddles: neck 162 mm and middle 98 mm, square to the
// strings; the bridge coil slants from 46 mm under the low E to 36 mm under
// the high E, each string's own saddle where the intonation (prepare) has
// set it back.
constexpr double neckMetres = 0.162;
constexpr double middleMetres = 0.098;
constexpr double bridgeBassMetres = 0.046;
constexpr double bridgeTrebleMetres = 0.036;

// The Telecaster's coils. The neck coil's rout is centred 0.803 in behind the
// end of the neck pocket (Terry Downs, "The Telecaster Body", drawing rev. D),
// and a 25.5 in neck's heel ends 7.115 in short of the scale line (Ed
// Hawley's full-size Telecaster neck drawing, 18.385 in from the nut): 6.31 in,
// 160 mm. The bridge coil's centre sits 0.214 in (5.4 mm) further from the
// saddles than the Strat's (reported, comparing the two guitars' routing
// templates), and it slants 15 degrees where the Strat's slants 10 (Seymour
// Duncan's figures for the two; Downs's rout reads 14.1): 14.1 mm across the
// 53 mm between the E strings there.
constexpr double teleNeckMetres = 0.160;
constexpr double teleBridgeBassMetres = 0.0535;
constexpr double teleBridgeTrebleMetres = 0.0393;

// Pole-to-string gap, Fender's vintage-style setting: 8/64 in on the bass
// side and 6/64 in on the treble side, set with the string held at the last
// fret, and taken as one gap per string between them; the vintage pole
// stagger follows the 7.25 in fingerboard radius, so it keeps the middle
// strings at about the same gap. Held at any lower fret, or open, the string
// runs higher over every coil (StratEngine::updateCoilGeometry).
constexpr double gapSetFret = 21.0;
constexpr double gapBassMetres = 8.0 / 64.0 * 0.0254;
constexpr double gapTrebleMetres = 6.0 / 64.0 * 0.0254;

// MagneticPickup uses the measured SSL-5 flux law. The placement,
// strength and tilt of the poles are specific to this instrument.

// The string's induced magnetic moment, and so the flux it carries through
// the coil as it moves, grows with the steel in its cross-section; that is
// its mass per length for these all-steel strings, counting the nickel-
// plated steel wrap of the wound strings as solid (open until phase 2 fits
// it). For the same pick force the low E then gives about 10 dB more than
// the high E, which the gap tilt above reduces by 2.5 dB and the poles'
// balance below by 6.
//
// The absolute coupling depends on the magnet and the turns, which nothing
// here measures, and only the level at the jack depends on it: 1 V per m/s
// under the low E is a level convention, not a pickup specification.
constexpr double lowEVoltsPerMetrePerSecond = 1.0;

// How well each pole reads its string, over what the gap and the steel
// give: a Strat's poles are staggered, and their pull differs from string
// to string. At one stroke on every string the rules above put the plain
// strings 6 to 10 dB under the low E; a Strat recorded direct reads them
// nearer even. Its notes' level below 1.2 kHz over their first 250 ms,
// against this model's at one force, first stood over the low E's by 0 and
// 1.6 dB on the A, 1.8 and 1.7 on the D, 5.5 and 7.2 on the G, 4.4 and 6.9
// on the B and 6.8 and 5.9 on the high E (IDMT-SMT-Guitar: dataset 1, 78
// notes at frets 0-12 on the neck pickup; dataset 2, 126 at frets 0-20,
// recorded apart, then also read through the neck). Dataset 2's open notes
// match the middle coil's comb best (partials 1 to 14, frets 0 to 7), not
// the neck's; read through it, against the engine as it now stands, the
// balance below is the two sessions' mean, each session's string medians
// within 2.2 dB of it. The '62 reference, another guitar, puts its open D,
// G and high E 1.3, 6.2 and 8.8 dB over on the first reckoning. Nothing
// here says which part of the pickup or the stroke makes the difference, so
// it stands with the poles, as one per string. The string's rest height
// following its fret (StratEngine::updateCoilGeometry) reads the treble
// strings up to 0.25 dB further under the low E over those sessions' frets
// and coils (neck 0-12, middle 0-20), which these restore.
constexpr double poleBalanceDb[StratString::stringCount] = {0.0, 1.5, 2.0, 5.2, 4.7, 4.9};

double poleBalance(int stringIndex) noexcept
{
    return math::Pow(10.0, poleBalanceDb[stringIndex] / 20.0);
}

double gapMetres(int stringIndex) noexcept
{
    const double across = stringIndex / static_cast<double>(StratString::stringCount - 1);
    return gapBassMetres + (gapTrebleMetres - gapBassMetres) * across;
}

double steelCoupling(int stringIndex) noexcept
{
    return lowEVoltsPerMetrePerSecond
        * StratString::construction(stringIndex).kilogramsPerMetre
        / StratString::construction(0).kilogramsPerMetre;
}

// How much of the string's swing crosses the coil. A pick moves the string
// mostly along the body, which a pole under it hardly reads, so this share
// of it moves toward the poles. It is fitted to the flux law's own mark on
// a Strat recorded direct (IDMT-SMT-Guitar dataset 1, neck pickup, at the
// 1.88 N its pitch glide gives the ordinary stroke: StratPerformer).
// The neck coil sits a quarter of the way along an open string and halfway
// along one stopped at the 12th fret, so a linear coil leaves out the open
// strings' 4th partial and the 12th-fret notes' 2nd; the recording has them
// 21 dB under the 2nd partial and 17 dB under the fundamental and the 3rd,
// on all six strings, where a linear coil leaves 42 and 30. 0.5 brings each
// within 1.1 dB on average over its six notes, in the first 40 ms and at
// 200 ms, and +0.1 dB over all four; 0.4 leaves them 1.9 dB short. It was
// 0.268 while the stroke pushed the string from nothing: with the share the
// pick now holds at rest (StratPerformer) that leaves them 5.4 dB short.
// The string rests above the set gap below the last fret (1.8 mm over the
// neck coil open, 1.0 at the 12th: StratEngine::updateCoilGeometry), where
// the flux law bends less; 0.58 reads the four marks as 0.5 did with every
// string at the set gap, each within 0.4 dB and their mean within 0.05 (one
// partial picker, Hann windows at 0 and 180 ms, read on model and
// recording alike). A string swinging along the body over a round pole
// also gives second-order flux; the share stands for that too. Which way a
// stroke leans is not measured: a downstroke (positive force) leans toward
// the poles here.
constexpr double acrossShare = 0.55;

// What the coil hears of the string's swing along the top, against its swing
// toward the poles, the stroke driving both as hard (StratString): the pole
// hears the string's drift sideways much less than its swing toward it (Pate
// et al., JASA 135(5), 2014, on a P-90), and the stroke drives that drift
// more. Fitted to the same Strat recorded direct (IDMT-SMT-Guitar, neck
// pickup, all 78 notes rendered at one stroke, which the beating does not
// depend on) on every partial to 6.5 kHz, read two ways. Over each note's
// first 2 s a partial's level strays from a straight decay 0.88 dB on the
// fundamentals, 0.85 on the 2nd partials and 1.39 on the 3rd to 6th, and
// 1.07, 1.43 and 1.20 dB under 1 kHz, at 1-2 and at 2-4 kHz (medians). From
// 0.15 to 1.6 s after the onset (until it falls within 8 dB of the
// recording's noise, the model read over the same span), its envelope,
// detrended as a quadratic and band-passed to 0.7-15 Hz, beats 0.85 dB at
// 0.5-1 kHz, 1.01 at 1-2, 0.84 at 2-4 and 0.84 at 4-6.5 (RMS, medians), at no
// common rate. 0.15 strays 0.77, 0.91, 1.13, 0.98, 1.29 and 1.50 dB and beats
// 0.82, 1.18, 1.32 and 1.14 dB, a mean |ln| error of 0.18 over the ten; 0.13
// and 0.17 score 0.20 and 0.19. 0.2, fitted to the fundamentals alone, scores
// 0.29: its upper partials beat 1.48 to 1.61 dB at 1.3e-3 of their frequency,
// 4 to 6 Hz high up, a shimmer the recording does not have. No one share
// follows both readings, and above 2 kHz the model still beats more than the
// recording. A share falling as one pole above 1 kHz fits closer (0.16) but
// uncovers the poles plane's top octave, which the top plane's otherwise
// masks: it then decays 1.5 dB apart at 44.1 and 192 kHz (Electry.StratEngine).
// Whether a pair starts at its sum or its difference is the stroke's tilt
// (StratPerformer).
constexpr float inPlaneHeard = 0.13f;

// The flux law is tabulated over the string's distance from the poles,
// 0 to 12.8 mm, finely enough that interpolating it errs by under 1e-4.
constexpr double fluxStepMetres = 0.00005;

// The displacement under each coil is the integral of the string's velocity
// there, forgetting its drift at 5 Hz, far below the slackest string's
// fundamental (41 Hz, a full dive): 0.7% and 7 degrees off there.
constexpr double swingLeakHz = 5.0;

// A string's loop reads its fret end between samples, and that read loses
// the top octave on every round trip: at 44.1 kHz the seventh-order Lagrange
// costs the high E 27, 94, 253 and 568 dB/s at 10, 12, 14 and 16 kHz, over
// its own 28 to 30, and less or more from note to note as the read point
// falls. At 88.2 kHz it costs under 7. On a Strat recorded direct
// (IDMT-SMT-Guitar dataset 1, neck pickup, the 39 notes on the plain
// strings) 12 to 16 kHz over 80 to 250 ms stands 68 dB under the notes'
// 150 to 1200 Hz in their first 10 ms; the strings at 44.1 kHz left it 98
// under, at 88.2 kHz 66. The circuit, fed the coils' EMF as straight lines
// between samples (StratCircuit), loses 1.5 to 3.9 dB at 10 to 16 kHz to
// those lines at 44.1 kHz and under 1 at 88.2. So under this rate the
// strings and the circuit run at twice the host's.
// Default rate selection is 1x for lower CPU load; callers can select 1x, 2x,
// or 4x via setOversampling() (clamped internally so stringRate <= 384 kHz).

// The halfband lowpass back to the host's rate: a Kaiser-windowed sinc,
// flat within 0.003 dB to 19 kHz at a 44.1 kHz host (0.3 dB at 20 kHz) and
// 68 dB down from 25.1 kHz, where anything it lets through folds back above
// 19 kHz. It delays the jack by 15.5 of the host's samples, 0.35 ms there.
constexpr double halfbandBeta = 6.76;

// Precomputed exact action geometry constants (matching math::Pow / math::Hypot
// in actionMetres and actionStretchMetres to 0 ULP, with zero static-init guards).
constexpr double actionFromNut1 = 0x1.29ccf1a2fa135p-5;
constexpr double actionFromNut17 = 0x1.9ecf0754c6bc3p-2;
constexpr double actionNutMetres = 0x1.72d69dfd5b5c3p-12;
constexpr double actionSaddleMetres = 0x1.841bfaf833b36p-9;
constexpr double actionBaseHypotMetres = 0x1.4ba005b42a9a8p-1;
constexpr double actionAtFirst = 0.0005;
constexpr double actionAtSeventeenth = 5.0 / 64.0 * 0.0254;
constexpr protocodus::dsp::filters::PreparedActionGeometry stratActionGeometry {
    StratString::scaleMetres,
    actionAtFirst,
    actionAtSeventeenth,
    actionFromNut1,
    actionFromNut17,
    actionNutMetres,
    actionSaddleMetres,
    actionBaseHypotMetres,
    (actionAtSeventeenth - actionAtFirst) / (actionFromNut17 - actionFromNut1)
};

} // namespace

double StratEngine::coilMetres(StratCircuit::Guitar guitar, int coil, int stringIndex) noexcept
{
    const bool tele = guitar == StratCircuit::Guitar::tele;
    if (coil == 0)
        return tele ? teleNeckMetres : neckMetres;
    // The Tele's middle slot has no coil wired; its tap stays at the Strat's.
    if (coil == 1)
        return middleMetres;
    const double across = stringIndex / static_cast<double>(stringCount - 1);
    const double bass = tele ? teleBridgeBassMetres : bridgeBassMetres;
    const double treble = tele ? teleBridgeTrebleMetres : bridgeTrebleMetres;
    return bass + (treble - bass) * across;
}

// The guitar is set up so its fretted notes play in tune with its open
// strings. The fretting finger sharpens every fretted note by its stretch
// (fretPressMetres, the action's stretch on top): the low E 15 to 21 cents,
// the G 12 to 17, the A 8 to 11, the B 7 to 10, the D and high E 4 to 6 over
// frets 1 to 19, with the open strings within a cent of their pitch. Setting
// the saddle back lengthens every fretted string by the same distance,
// flattening the high frets most; moving the nut toward the bridge (a
// compensated nut) shortens only the open string, which is then tuned back up
// to pitch. The two together put frets 1 to 21 in tune where the saddle
// alone, set at the 12th fret as Fender's setup does it, leaves the low frets
// as sharp as before (Varieschi and Gower, "Intonation and compensation of
// fretted string instruments", Am. J. Phys. 78(1), 2010). Both are fitted
// here to this finger's stretch, least squares over the 21 frets: a fretted
// note's pitch over the open string's is openMetres / (L 2^(-n/12) + setback)
// times the root of its tension ratio, which is linear in openMetres and
// setback once the tempered ratio is asked of it. The saddles go back 0.3 to
// 1.3 mm and the nut comes forward 1.4 to 5.4 mm, the low E's most, more than
// a shop's compensated nut because this finger presses harder than a light
// player's; every fret then plays within 0.56 cents of its pitch, and so does
// every note of a chord, as the stabilizer keeps one finger's pull off the
// other strings (StratBridge; StratEngineTests' testIntonation). The strings
// take the setup's lengths: the coils, the pick and the fingers are placed
// from each string's own saddle (StratString::fretMetres). The owner asked
// for the guitar in tune (Docs/decisions.md); the recorded Strat the stretch
// comes from was not set up this way.
std::pair<double, double> StratEngine::intonation(int stringIndex) noexcept
{
    constexpr int frets = 21;
    const auto solution = protocodus::dsp::filters::SolveCompensatedIntonation(
        StratString::scaleMetres, frets, [stringIndex](int fret) noexcept {
            StratBridge alone;
            alone.setPress(stringIndex, fretPressMetres + actionStretchMetres(fret));
            return alone.tensionRatio(stringIndex);
        });
    return {solution.openMetres, solution.setbackMetres};
}

// The player tunes each open string with a tuner at an ordinary stroke and
// reads it once the attack has passed. A string swinging that hard is
// stretched and reads sharp of its pitch at rest (StratString::setTuning),
// and the bridge and the neck it couples to pull its loop a little further,
// so each string sits that much flat at rest: every open string at the
// ordinary stroke reads within 0.3 cents of its pitch over 0.4 to 0.8 s
// (StratPerformerTests' testTunedAtTheOrdinaryStroke, which measured these).
double StratEngine::restPitch(int stringIndex) noexcept
{
    constexpr double flatCents[stringCount] = {1.73, 1.00, 1.17, 2.22, 1.57, 0.72};
    return math::Pow(2.0, -flatCents[stringIndex < 0 ? 0 : stringIndex % stringCount] / 1200.0);
}

void TeleCoils::prepare(double sampleRate) noexcept
{
    neckGain = math::Pow(10.0, neckDb / 20.0);
    bridgeGain = math::Pow(10.0, bridgeDb / 20.0);
    coverFilter.Prepare(sampleRate, coverHz);
    reset();
}

void TeleCoils::reset() noexcept
{
    coverFilter.Reset();
}

void TeleCoils::process(double& neck, double& bridge) noexcept
{
    const double input = neckGain * neck;
    // As the circuit flushes its states: a rung-down coil reaches exactly
    // zero, so the circuit after it can rest.
    neck = coverFilter.Process(input);
    const double b = bridge * bridgeGain;
    bridge = math::IsFinite(b) ? b : 0.0;
}

template <int Pairs, typename Decimator>
void designKaiserDecimator(Decimator& dec, double beta) noexcept
{
    const double centre = 2.0 * Pairs - 1.0;
    const double i0Beta = protocodus::dsp::math::BesselI0(beta);
    std::array<double, Pairs> innerToOuter {};
    double sum = 0.0;
    for (int j = 0; j < Pairs; ++j)
    {
        const double n = 2.0 * j + 1.0;
        const double r = n / centre;
        const double tap = ((j & 1) != 0 ? -1.0 : 1.0) / (pi * n)
            * protocodus::dsp::math::BesselI0(beta * protocodus::dsp::math::Sqrt(1.0 - r * r))
            / i0Beta;
        // Match the pre-normalization float rounding before 0.25 / sum scaling.
        innerToOuter[static_cast<size_t>(j)] = static_cast<double>(static_cast<float>(tap));
        sum += tap;
    }
    std::array<double, Pairs> outerToInner {};
    for (int j = 0; j < Pairs; ++j)
        outerToInner[static_cast<size_t>(Pairs - 1 - j)]
            = static_cast<double>(static_cast<float>(innerToOuter[static_cast<size_t>(j)] * 0.25 / sum));
    dec.LoadOuterToInnerTaps(outerToInner, 0.5);
    dec.SetQuietBypass(true, 0.0);
}

int StratEngine::resolveOversampling(int requested, double hostRate) noexcept
{
    if (requested <= 1)
        return 1;
    if (requested == 2)
        return (hostRate * 2.0 <= 384000.0) ? 2 : 1;
    if (hostRate * 4.0 <= 384000.0)
        return 4;
    if (hostRate * 2.0 <= 384000.0)
        return 2;
    return 1;
}

void StratEngine::setOversampling(int factor) noexcept
{
    const int clean = factor >= 4 ? 4 : (factor == 2 ? 2 : 1);
    requestedOversampling = clean;
    if (!prepared)
        return;
    if (resolveOversampling(clean, hostSampleRate) == oversampling)
        return;
    prepare(hostSampleRate, teleBridge);
}

void StratEngine::placePickups(Coils& coils) noexcept
{
    const auto mount = [&](int coil, int s) {
        return StratBody::pickupPort(coilMetres(coils.guitar(), coil, s) / StratString::scaleMetres);
    };
    coils.neckMount = mount(0, 0);
    coils.middleMount = mount(1, 0);
    for (int s = 0; s < stringCount; ++s)
        coils.bridgeMounts[static_cast<size_t>(s)] = mount(2, s);
}

void StratEngine::placeTaps() noexcept
{
    const auto places = [](const Coils& coils, int s) {
        const StratCircuit::Guitar g = coils.guitar();
        return std::array<double, coilCount> {coilMetres(g, 0, s), coilMetres(g, 1, s), coilMetres(g, 2, s)};
    };
    for (int s = 0; s < stringCount; ++s)
    {
        StratString& string = strings[static_cast<size_t>(s)];
        string.setTaps(places(live(), s));
        if (guitarFading())
            string.setFormerTaps(places(former(), s));
        else
            string.endFormerTaps();
    }
}

void StratEngine::prepare(double sampleRate, TeleBridge bridgeType) noexcept
{
    teleBridge = bridgeType;
    hostSampleRate = sanitizeSampleRate(sampleRate);
    oversampling = resolveOversampling(requestedOversampling, hostSampleRate);
    // The strings, the coils over them and the circuit run at this rate.
    stringRate = hostSampleRate * oversampling;
    const StratCircuit::Guitar guitar = live().guitar();
    for (int s = 0; s < stringCount; ++s)
    {
        StratString& string = strings[static_cast<size_t>(s)];
        const auto [openMetres, setback] = intonation(s);
        string.setIntonation(openMetres, setback);
        string.setRestPitch(restPitch(s) * masterTune * stringDetuneRatio[static_cast<size_t>(s)]);
        string.prepare(stringRate, s, controlPeriod * oversampling);
        string.setTaps({coilMetres(guitar, 0, s), coilMetres(guitar, 1, s), coilMetres(guitar, 2, s)});
        gapSetSpeaking[static_cast<size_t>(s)] = string.fretMetres(gapSetFret);
        steel[static_cast<size_t>(s)] = static_cast<float>(steelCoupling(s) * poleBalance(s));
        // Two loops of the open string slackened to a quarter of its
        // tension, the longest the string can be.
        quietLimit[static_cast<size_t>(s)] = static_cast<int>(
            4.0 * stringRate / StratString::construction(s).openHz);
        pending[static_cast<size_t>(s)] = Pending {};
        geometryDirty[static_cast<size_t>(s)] = false;
    }
    pickupField.Prepare(stringRate, gapBassMetres, fluxStepMetres, swingLeakHz,
                        acrossShare, inPlaneHeard);
    tremolo = StratBridge {};
    anyPending = false;
    bridgeMoved = false;
    for (Coils& bank : coilBank)
    {
        bank.teleCoils.prepare(stringRate);
        bank.circuit.prepare(stringRate);
        bank.pickupFade.Prepare(stringRate, 0.004);
    }
    body.prepare(stringRate);
    placePickups(live());
    designKaiserDecimator<16>(decimator, halfbandBeta);
    designKaiserDecimator<8>(decimator2, halfbandBeta);
    recorder.Prepare(decimator, decimator2);
    micDecimator = decimator;
    micDecimator2 = decimator2;
    mic.prepare(stringRate);
    prepared = true;
    reset();
}

void StratEngine::reset() noexcept
{
    // A guitar change in progress ends on the new guitar (the strings'
    // reset stops their former taps).
    guitarFade.Snap(1.0);
    Coils& active = live();
    Coils& inactive = former();
    for (int s = 0; s < stringCount; ++s)
    {
        strings[static_cast<size_t>(s)].reset();
        quietSamples[static_cast<size_t>(s)] = quietLimit[static_cast<size_t>(s)];
        resting[static_cast<size_t>(s)] = true;
        active.swing[static_cast<size_t>(s)] = {};
        active.swingTop[static_cast<size_t>(s)] = {};
        inactive.swing[static_cast<size_t>(s)] = {};
        inactive.swingTop[static_cast<size_t>(s)] = {};
        pending[static_cast<size_t>(s)].changed = false;
        pending[static_cast<size_t>(s)].glide = false;
        geometryDirty[static_cast<size_t>(s)] = false;
        if (pending[static_cast<size_t>(s)].fret <= 0.0)
            tremolo.setPress(s, 0.0);
        // reset clears motion, not the held fret and bend. Keep tuning and
        // pickup geometry consistent with the bridge's retained tension.
        strings[static_cast<size_t>(s)].setTuning(
            pending[static_cast<size_t>(s)].fret, tremolo.tensionRatio(s), false);
        updateCoilGeometry(s);
    }
    anyPending = false;
    bridgeMoved = false;
    bodyAtRest = true;
    body.reset();
    active.teleCoils.reset();
    active.circuit.reset();
    active.pickupFade.Reset();
    inactive.teleCoils.reset();
    inactive.circuit.reset();
    inactive.pickupFade.Reset();
    jackSounded = false;
    decimator.Reset();
    decimator2.Reset();
    recorder.Reset();
    micRunning = false;
    phase = 0;
}

void StratEngine::startMic() noexcept
{
    mic.reset();
    micDecimator.Reset();
    micDecimator2.Reset();
    micRunning = true;
}

float StratEngine::micSample() noexcept
{
    const float p = static_cast<float>(mic.next());
    return math::IsFinite(p) ? p : 0.0f;
}

void StratEngine::setControls(const StratCircuit::Controls& controls) noexcept
{
    StratCircuit::Controls sanitized = controls;
    sanitized.volume = sanitizeClamped(controls.volume, 0.0, 1.0, 1.0);
    sanitized.toneNeck = sanitizeClamped(controls.toneNeck, 0.0, 1.0, 1.0);
    sanitized.toneMiddle = sanitizeClamped(controls.toneMiddle, 0.0, 1.0, 1.0);
    if (sanitized == live().circuit.controls())
        return;
    if (sanitized.guitar == live().guitar())
    {
        if (prepared && !StratCircuit::sameEffectiveControls(sanitized, live().circuit.controls()))
            live().pickupFade.BeforeChange(live().circuit);
        live().circuit.setControls(sanitized);
        return;
    }
    const int fadeSamples = static_cast<int>(guitarFadeSeconds * stringRate);
    if (guitarFading())
    {
        // There are two guitars, so a change while the jack fades goes back
        // to the former one, which is still playing: the jack turns back
        // from where it stands, and its knobs fade as on one guitar.
        liveSlot ^= 1;
        if (guitarFade.value == 0.0)
            guitarFade.Snap(1.0);
        else
        {
            guitarFade.Snap(1.0 - guitarFade.value);
            guitarFade.Retarget(1.0, fadeSamples);
        }
        if (prepared && !StratCircuit::sameEffectiveControls(sanitized, live().circuit.controls()))
            live().pickupFade.BeforeChange(live().circuit);
    }
    else
    {
        // The other guitar's coils read the same strings from their own
        // places, so no state of the former coils' network maps onto them.
        // Once the jack has sounded, both guitars play while it fades from
        // one to the other: the new coils start from the strings' present
        // displacement under each new coil, at no weight.
        if (jackSounded)
        {
            liveSlot ^= 1;
            guitarFade.Snap(0.0);
            guitarFade.Retarget(1.0, fadeSamples);
            // Carry the former circuit and active coil swings into the new
            // guitar so the RLC network does not step from zero on impact, and
            // seed the newly exposed middle coil from the string waveform.
            live().circuit = former().circuit;
            live().swing = former().swing;
            live().swingTop = former().swingTop;
        }
        else
        {
            live().circuit.reset();
        }
        live().pickupFade.Reset();
        live().teleCoils.reset();
    }
    live().circuit.setControls(sanitized);
    placePickups(live());
    for (int s = 0; s < stringCount; ++s)
    {
        const auto k = static_cast<size_t>(s);
        if (!live().hasMiddle())
        {
            live().swing[k][1] = 0.0f;
            live().swingTop[k][1] = 0.0f;
        }
        else if (!guitarFading() || !jackSounded || !isSounding(s))
        {
            if (!jackSounded || !isSounding(s))
            {
                live().swing[k] = {};
                live().swingTop[k] = {};
            }
        }
        else if (!former().hasMiddle())
        {
            double polesY = 0.0, topY = 0.0;
            strings[k].displacementAt(coilMetres(live().guitar(), 1, s), polesY, topY);
            live().swing[k][1] = static_cast<float>(polesY * stringRate);
            live().swingTop[k][1] = static_cast<float>(topY * stringRate);
        }
        updateCoilGeometry(s);
    }
    placeTaps();
    if (!allowsPullUp(live().guitar()) && tremolo.angle() < 0.0)
        setArm(0.0);
}

// Fretting stretches the string: the finger pushes it past the fret's crown
// toward the board, and its tension rises by its axial stiffness times the
// stretch (StratBridge). One stretch for every string and fret fits the
// intonation of both IDMT-SMT-Guitar Strat sessions (dataset 1, frets 1-12;
// dataset 2's fret runs, frets 1-20; each fretted note's late pitch against
// its own open string's, 192 notes): 30.5 um over frets 1-12 takes the median
// error from 6.4 to 2.8 cents, and the strings' own stiffness over tension
// gives the pattern: the low E 13 cents sharp, the G 11, the A 8, the B 7,
// the D and high E 4, against medians of 16, 10, 6, 3, 6 and 1. The sessions
// alone fit 21 and 32 um. It is the finger about 0.8 mm past the crown 10 mm
// behind the fret. The fit took the plate floating, giving back some of each
// stretch; held by the stabilizer, the same finger sharpens its string 5 %
// (the high E) to 22 % (the low E) more, which the intonation takes up.
//
// On top of it the string comes down from its straight line onto the crown
// (actionStretchMetres): 3.6 um at the 1st fret, 8.5 at the 12th, 16.4 at
// the 20th under Fender's vintage action. Its mean over frets 1-12, 5.2 um,
// comes off the finger's share, so the fit above holds there. Above the
// 12th fret dataset 2's fret runs read 4.8 cents sharper than the finger's
// share alone gave (median against each string's open note, frets 13-20).
const double StratEngine::fretPressMetres = 25.3e-6;

// Fender's vintage setup leaves the strings 0.5 mm over the first fret and
// 5/64 in over the 17th; between them, and on to the nut and the saddle,
// the height grows along the string.
double StratEngine::actionMetres(double fret) noexcept
{
    return protocodus::dsp::filters::ActionMetres(stratActionGeometry, fret);
}

double StratEngine::actionStretchMetres(double fret) noexcept
{
    return protocodus::dsp::filters::ActionStretchMetres(stratActionGeometry, fret);
}

void StratEngine::setFret(int stringIndex, double fret, bool glide) noexcept
{
    if (stringIndex < 0 || stringIndex >= stringCount)
        return;
    Pending& p = pending[static_cast<size_t>(stringIndex)];
    StratString& string = strings[static_cast<size_t>(stringIndex)];
    fret = sanitizeClamped(fret, -12.0, 36.0, 0.0);
    if (fret == 0.0 && !glide && (string.isLifted() || string.isJoiningOpen()))
    {
        p.fret = 0.0;
        p.changed = false;
        p.glide = false;
        geometryDirty[static_cast<size_t>(stringIndex)] = false;
        if (isSounding(stringIndex))
        {
            string.setTuning(0.0, tremolo.tensionRatio(stringIndex), false);
            return;
        }
        string.setFingerEnd(0.0);
        tremolo.setPress(stringIndex, 0.0);
        string.setTuning(0.0, tremolo.tensionRatio(stringIndex), false);
        updateCoilGeometry(stringIndex);
        return;
    }
    string.setFingerEnd(0.0);
    p.fret = fret;
    const double press = fret > 0.0 ? fretPressMetres + actionStretchMetres(fret) : 0.0;
    if (press != tremolo.pressMetres(stringIndex))
        tremolo.setPress(stringIndex, press);
    if (glide)
    {
        p.glide = true;
        p.changed = true;
        geometryDirty[static_cast<size_t>(stringIndex)] = true;
        anyPending = true;
        return;
    }
    p.changed = false;
    p.glide = false;
    geometryDirty[static_cast<size_t>(stringIndex)] = false;
    string.setTuning(fret, tremolo.tensionRatio(stringIndex));
    updateCoilGeometry(stringIndex);
}

void StratEngine::setExtraFretPress(int stringIndex, double metres) noexcept
{
    if (stringIndex < 0 || stringIndex >= stringCount || !math::IsFinite(metres))
        return;
    Pending& p = pending[static_cast<size_t>(stringIndex)];
    if (p.fret <= 0.0)
        return;
    const double extra = metres > 0.0 ? metres : 0.0;
    const double stretch = fretPressMetres + actionStretchMetres(p.fret) + extra;
    if (stretch != tremolo.pressMetres(stringIndex))
    {
        tremolo.setPress(stringIndex, stretch);
        p.changed = true; // the stabilized bridge leaves the other five strings in tune
        anyPending = true;
    }
}

void StratEngine::rub(int stringIndex, double metresFromBridge, double speed,
                      double newtons) noexcept
{
    if (stringIndex < 0 || stringIndex >= stringCount)
        return;
    StratString& string = strings[static_cast<size_t>(stringIndex)];
    if (!math::IsFinite(metresFromBridge) || !math::IsFinite(speed) || !math::IsFinite(newtons))
        return;
    if (speed == 0.0 && !string.isRubbing())
        return;
    string.rub(metresFromBridge, speed, newtons);
    quietSamples[static_cast<size_t>(stringIndex)] = 0;
}

void StratEngine::press(int stringIndex, double fret, double depthMetres, double seconds,
                        double landingScale) noexcept
{
    if (stringIndex < 0 || stringIndex >= stringCount)
        return;
    if (!math::IsFinite(fret) || !math::IsFinite(depthMetres) || !math::IsFinite(seconds)
        || !math::IsFinite(landingScale) || seconds * stringRate > std::numeric_limits<int>::max())
        return;
    setFret(stringIndex, fret);
    strings[static_cast<size_t>(stringIndex)].press(depthMetres, seconds, landingScale);
    quietSamples[static_cast<size_t>(stringIndex)] = 0;
}

void StratEngine::liftFromFret(int stringIndex, double kilogramsPerSecond) noexcept
{
    if (stringIndex >= 0 && stringIndex < stringCount)
        strings[static_cast<size_t>(stringIndex)].setFingerEnd(kilogramsPerSecond);
}

void StratEngine::setMasterTune(double pitchRatio) noexcept
{
    pitchRatio = sanitizeClamped(pitchRatio, 0.25, 4.0, 1.0);
    if (pitchRatio == masterTune)
        return;
    masterTune = pitchRatio;
    for (int s = 0; s < stringCount; ++s)
        strings[static_cast<size_t>(s)].setRestPitch(
            restPitch(s) * masterTune * stringDetuneRatio[static_cast<size_t>(s)]);
    bridgeMoved = true; // restates every string's tuning
    anyPending = true;
}

void StratEngine::setStringDetuneCents(const std::array<double, stringCount>& cents) noexcept
{
    bool changed = false;
    for (int s = 0; s < stringCount; ++s)
    {
        const double c = sanitizeClamped(cents[static_cast<size_t>(s)], -50.0, 50.0, 0.0);
        const double r = (c == 0.0) ? 1.0 : math::Pow(2.0, c / 1200.0);
        if (r != stringDetuneRatio[static_cast<size_t>(s)])
        {
            stringDetuneRatio[static_cast<size_t>(s)] = r;
            strings[static_cast<size_t>(s)].setRestPitch(restPitch(s) * masterTune * r);
            changed = true;
        }
    }
    if (changed)
    {
        bridgeMoved = true;
        anyPending = true;
    }
}

void StratEngine::setArm(double position) noexcept
{
    position = sanitizeClamped(position, -1.0, 1.0, 0.0);
    if (!allowsPullUp(live().guitar()) && position > 0.0)
        position = 0.0;
    tremolo.setArm(position);
    bridgeMoved = true;
    anyPending = true;
}

void StratEngine::setBend(int stringIndex, double pitchRatio) noexcept
{
    if (stringIndex < 0 || stringIndex >= stringCount)
        return;
    pitchRatio = sanitizeClamped(pitchRatio, 1.0, 4.0, 1.0);
    tremolo.setBend(stringIndex, pitchRatio);
    pending[static_cast<size_t>(stringIndex)].changed = true;
    anyPending = true;
    updateCoilGeometry(stringIndex);
}

void StratEngine::updateCoilGeometry(int stringIndex) noexcept
{
    // A finger bend pulls the string sideways across the fretboard and over
    // the cylindrical pole pieces: a whole-tone bend (pitchRatio ~ 1.122)
    // displaces the string laterally by ~1-1.5 mm over the coils.
    const double r = tremolo.bendRatio(stringIndex);
    const double lateralMetres = 0.0022 * math::Sqrt(math::Min(r * r - 1.0, 1.0));
    const double fret = pending[static_cast<size_t>(stringIndex)].fret;
    const double speaking = fretMetres(stringIndex, fret);
    // The string runs straight from the saddle to the crown of the fret that
    // stops it, or to the nut, at the action's heights (actionMetres); the
    // gap is set with it held at the last fret, where it passes lowest over
    // the coils. Open, it stands 1.8, 1.1 and 0.5 mm higher over the neck,
    // middle and bridge coils (the low E), which the flux law reads 5.1, 3.2
    // and 1.6 dB quieter; at the 12th fret 2.9, 1.8 and 0.9 dB. The Strat
    // recorded direct climbs the neck so: each note's level below 1.2 kHz
    // over 10 to 260 ms, against this model's at one stroke, rose 2.6 dB over
    // frets 0-12 with every string at the set gap (IDMT-SMT-Guitar dataset 1,
    // neck pickup, 78 notes; 1.8 to 3.5 over 90 % of resamples) and 0.6 with
    // it here (-0.3 to 1.4); dataset 2's fret runs, recorded apart and read
    // through the middle coil (126 notes, frets 0-20), rose 4.3 and 1.6 dB.
    // EGFxSet's clean American Stratocaster, recorded through each pickup
    // (CC BY 4.0, frets 0-21), gives the coils' difference whatever its
    // player's hand did up the neck: its neck coil against its bridge coil
    // rose 3.2 dB more over frets 0-21 than the set gap gave, and -0.6 dB
    // here; middle against bridge 2.1 and 0.3, neck against middle 1.1 and
    // -0.8.
    const double saddle = actionSaddleMetres;
    const double end = fret > 0.0 ? 0.0 : actionNutMetres;
    const double setSpeaking = gapSetSpeaking[static_cast<size_t>(stringIndex)];
    // The last fret stands under this very same line. When the player
    // stops the string there (or higher) there is no further crown.
    const double clearance = speaking > setSpeaking
        ? saddle + (end - saddle) * (setSpeaking / speaking) : 0.0;
    strings[static_cast<size_t>(stringIndex)].setFretObstacle(setSpeaking, clearance);
    const auto place = [&](Coils& coils) {
        const auto k = static_cast<size_t>(stringIndex);
        for (int c = 0; c < coilCount; ++c)
        {
            if (!coils.hasMiddle() && c == 1)
                continue;
            const double x = coilMetres(coils.guitar(), c, stringIndex);
            const double share = speaking > 0.0 ? math::Min(x / speaking, 1.0) : 0.0;
            constexpr float invPoleSteps = 1.0f / 80.0f;
            const float bend = static_cast<float>(lateralMetres * share / fluxStepMetres);
            coils.bendOffset[k][static_cast<size_t>(c)] = 0.5f * bend * bend * invPoleSteps;
            const double setShare = setSpeaking > 0.0 ? math::Min(x / setSpeaking, 1.0) : 0.0;
            const double raised = fret >= gapSetFret ? 0.0
                : (end - saddle) * share + saddle * setShare;
            coils.gapSteps[k][static_cast<size_t>(c)]
                = static_cast<float>((gapMetres(stringIndex) + raised) / fluxStepMetres);
        }
    };
    place(live());
    if (guitarFading())
        place(former());
}

void StratEngine::setDamper(int stringIndex, int damper, double metresFromBridge,
                            double kilogramsPerSecond, double widthMetres,
                            double rampSeconds) noexcept
{
    if (stringIndex < 0 || stringIndex >= stringCount)
        return;
    strings[static_cast<size_t>(stringIndex)].setDamper(damper, metresFromBridge,
                                                        kilogramsPerSecond, widthMetres,
                                                        rampSeconds);
}

void StratEngine::pluck(int stringIndex, double forceNewtons, double metresFromBridge,
                        double releaseSeconds, double strokeMetresPerSecond,
                        bool opposedPlanes, double heldShare,
                        double contactStiffnessNewtonsPerMetre,
                        double wrapScrapeScale, double strokeSeed,
                        double pickTransient, double pickJitter, double pickRoll,
                        StrokeTuning tuning) noexcept
{
    if (stringIndex < 0 || stringIndex >= stringCount)
        return;
    StratString& string = strings[static_cast<size_t>(stringIndex)];
    if (!string.validStroke(forceNewtons, metresFromBridge, releaseSeconds, strokeMetresPerSecond,
                            heldShare, contactStiffnessNewtonsPerMetre, wrapScrapeScale))
        return;
    if (string.isJoiningOpen())
    {
        string.setFingerEnd(0.0);
        tremolo.setPress(stringIndex, 0.0);
        string.setTuning(pending[static_cast<size_t>(stringIndex)].fret,
                         tremolo.tensionRatio(stringIndex), false);
        updateCoilGeometry(stringIndex);
    }
    tuning.reference = masterTune * stringDetuneRatio[static_cast<size_t>(stringIndex)];
    string.pluck(forceNewtons, metresFromBridge, releaseSeconds, strokeMetresPerSecond,
                 opposedPlanes, heldShare, contactStiffnessNewtonsPerMetre, wrapScrapeScale,
                 strokeSeed, pickTransient, pickJitter, pickRoll, tuning);
    // The rails leave out the deflected rest the pluck starts from, so the
    // coils, which read the string's distance from their poles, take it
    // here: the string under them already stands that far aside.
    const double held = strokeMetresPerSecond > 0.0 ? heldShare * forceNewtons : forceNewtons;
    const double topSign = opposedPlanes ? -1.0 : 1.0;
    const auto deflect = [&](Coils& coils) {
        const auto k = static_cast<size_t>(stringIndex);
        for (int c = 0; c < coilCount; ++c)
        {
            if (!coils.hasMiddle() && c == 1)
                continue;
            const double rest
                = string.restingDeflection(held, coilMetres(coils.guitar(), c, stringIndex)) * stringRate;
            coils.swing[k][static_cast<size_t>(c)] += static_cast<float>(rest);
            coils.swingTop[k][static_cast<size_t>(c)] += static_cast<float>(topSign * rest);
        }
    };
    deflect(live());
    if (guitarFading())
        deflect(former());
    quietSamples[static_cast<size_t>(stringIndex)] = 0;
}

double StratEngine::fretMetres(int stringIndex, double fret) const noexcept
{
    return strings[static_cast<size_t>(stringIndex < 0 ? 0 : stringIndex % stringCount)]
        .fretMetres(fret);
}

double StratEngine::fundamentalHz(int stringIndex) const noexcept
{
    return strings[static_cast<size_t>(stringIndex < 0 ? 0 : stringIndex % stringCount)]
        .fundamentalHz();
}

bool StratEngine::isSounding(int stringIndex) const noexcept
{
    return stringIndex >= 0 && stringIndex < stringCount
        && quietSamples[static_cast<size_t>(stringIndex)]
            < quietLimit[static_cast<size_t>(stringIndex)];
}

bool StratEngine::isDriven(int stringIndex) const noexcept
{
    return stringIndex >= 0 && stringIndex < stringCount
        && strings[static_cast<size_t>(stringIndex)].isDriven();
}

bool StratEngine::isRubbing(int stringIndex) const noexcept
{
    return stringIndex >= 0 && stringIndex < stringCount
        && strings[static_cast<size_t>(stringIndex)].isRubbing();
}

bool StratEngine::planesOpposed(int stringIndex) const noexcept
{
    return stringIndex >= 0 && stringIndex < stringCount
        && strings[static_cast<size_t>(stringIndex)].planesOpposed();
}

void StratEngine::applyPending() noexcept
{
    if (!anyPending)
        return;
    for (int s = 0; s < stringCount; ++s)
    {
        Pending& p = pending[static_cast<size_t>(s)];
        const size_t k = static_cast<size_t>(s);
        if (!p.changed && !bridgeMoved)
            continue;
        strings[k].setTuning(p.fret, tremolo.tensionRatio(s), p.glide);
        if (geometryDirty[k])
        {
            updateCoilGeometry(s);
            geometryDirty[k] = false;
        }
        p.changed = false;
        p.glide = false;
    }
    bridgeMoved = false;
    anyPending = false;
}

void StratEngine::stepStrings(float (&emf)[coilCount], float (&formerEmf)[coilCount]) noexcept
{
    if (bodyAtRest)
    {
        bool allQuiet = true;
        for (int s = 0; s < stringCount; ++s)
        {
            const size_t k = static_cast<size_t>(s);
            if (quietSamples[k] < quietLimit[k])
            {
                allQuiet = false;
                break;
            }
        }
        if (allQuiet)
            return;
    }

    // Below this on every tap for two loops a string is skipped until it is
    // played again or the neck moves it: 200 dB under a pluck, far above the
    // float subnormals its decay would otherwise reach.
    constexpr float quietVelocity = 1e-10f;
    // While the neck moves every string runs, as each hears it at its fret.
    const bool neckMoving = body.speed() >= quietVelocity;
    std::array<bool, stringCount> running {};
    body.begin();
    bool any = false;
    for (int s = 0; s < stringCount; ++s)
    {
        const size_t k = static_cast<size_t>(s);
        running[k] = neckMoving || quietSamples[k] < quietLimit[k];
        if (!running[k])
        {
            if (!resting[k])
            {
                // No physical motion remains. Do not freeze the leaky
                // displacement observer's tiny integration residual while
                // skipping a string: otherwise the next stroke starts at a
                // different pickup gap. The string's own residue goes too
                // (StratString::settle), once per rest. A string that fell
                // quiet while the neck moved ran on with it until now.
                for (Coils& coils : coilBank)
                {
                    coils.swing[k] = {};
                    coils.swingTop[k] = {};
                }
                strings[k].settle();
                resting[k] = true;
            }
            continue;
        }
        resting[k] = false;
        any = true;
        const float z = static_cast<float>(strings[k].impedance());
        const float arriving = strings[k].arrive();
        const float coupling = strings[k].fretCoupling();
        if (coupling > 0.0f)
            body.arrive(strings[k].fretPort(), coupling * z, arriving);
    }
    if (!any)
    {
        // Every string is at rest and the neck has fallen under the line;
        // let it rest too rather than ring down into subnormals.
        body.reset();
        bodyAtRest = true;
        return;
    }
    bodyAtRest = false;
    body.move();
    if (micRunning)
    {
        std::array<float, StratBody::shapedCount> wood {};
        for (int m = 0; m < StratBody::shapedCount; ++m)
            wood[static_cast<size_t>(m)] = body.modeVelocity(m);
        mic.addWood(wood.data());
    }

    Coils& active = live();
    Coils& inactive = former();
    const bool includeMiddle = active.hasMiddle();
    const bool fading = guitarFading();
    // One string's velocity under one guitar's coils, added to their EMF.
    // The field responds to the string relative to the pole. Only the normal
    // plane moves with these bending modes. Keep the string microphone and
    // the rest detector in the rail frame.
    const auto sense = [&](Coils& coils, size_t k, float neckMotion, float middleMotion,
                           const std::array<float, StratString::tapCount>& towardPoles,
                           const std::array<float, StratString::tapCount>& alongTop,
                           float (&out)[coilCount]) {
        const float mount[coilCount] = {neckMotion, middleMotion, body.velocityAt(coils.bridgeMounts[k])};
        for (int c = 0; c < coilCount; ++c)
        {
            if (!coils.hasMiddle() && c == 1)
                continue;
            const auto coil = static_cast<size_t>(c);
            const float vel = towardPoles[coil] - mount[c];
            const float topVel = alongTop[coil];
            if (math::IsFinite(vel) && math::IsFinite(topVel))
            {
                out[c] = pickupField.ProcessTrusted(vel, topVel, coils.gapSteps[k][coil],
                                                    coils.bendOffset[k][coil], steel[k],
                                                    coils.swing[k][coil], coils.swingTop[k][coil], out[c]);
            }
            if (!math::IsFinite(out[c]))
            {
                out[c] = 0.0f;
                coils.swing[k][coil] = 0.0f;
                coils.swingTop[k][coil] = 0.0f;
            }
        }
    };
    const float neckMotion = body.velocityAt(active.neckMount);
    const float middleMotion = includeMiddle ? body.velocityAt(active.middleMount) : 0.0f;
    float formerNeckMotion = 0.0f, formerMiddleMotion = 0.0f;
    if (fading)
    {
        formerNeckMotion = body.velocityAt(inactive.neckMount);
        formerMiddleMotion = inactive.hasMiddle() ? body.velocityAt(inactive.middleMount) : 0.0f;
    }
    std::array<float, StratString::tapCount> taps {};
    std::array<float, StratString::tapCount> alongTop {};
    for (int s = 0; s < stringCount; ++s)
    {
        const size_t k = static_cast<size_t>(s);
        if (!running[k])
            continue;
        const bool wasJoiningOpen = strings[k].isJoiningOpen();
        strings[k].leave(body.velocityAt(strings[k].fretPort()), taps, alongTop, includeMiddle);
        if (micRunning)
        {
            const int points = strings[k].velocities(mic.towardPolesSlot(s), mic.alongTopSlot(s),
                                                     mic.pointStride(s), StringMic::maxPoints);
            mic.add(s, points, strings[k].metresPerSample());
        }
        if (wasJoiningOpen && !strings[k].isJoiningOpen())
        {
            tremolo.setPress(s, 0.0);
            strings[k].setTuning(0.0, tremolo.tensionRatio(s), false);
            updateCoilGeometry(s);
        }
        sense(active, k, neckMotion, middleMotion, taps, alongTop, emf);
        if (fading)
            sense(inactive, k, formerNeckMotion, formerMiddleMotion, strings[k].formerTowardPoles(),
                  strings[k].formerAlongTop(), formerEmf);
        bool quiet = true;
        for (int c = 0; c < coilCount; ++c)
        {
            if (!includeMiddle && c == 1)
                continue;
            const float v = taps[static_cast<size_t>(c)];
            const float u = alongTop[static_cast<size_t>(c)];
            quiet = quiet && math::IsFinite(v) && math::IsFinite(u)
                && scalarAbs(v) < quietVelocity && scalarAbs(u) < quietVelocity;
        }
        // Asked last: a sounding string is rarely quiet at every coil, and
        // isDriven reads several of the string's fields.
        quiet = quiet && !strings[k].isDriven();
        quietSamples[k] = quiet ? math::Min(quietSamples[k] + 1, quietLimit[k]) : 0;
    }
}

double StratEngine::Coils::jack(const float (&emf)[coilCount], float* recordedEmf) noexcept
{
    double neckVolts = emf[0], bridgeVolts = emf[2];
    if (guitar() == StratCircuit::Guitar::tele)
        teleCoils.process(neckVolts, bridgeVolts);
    if (recordedEmf != nullptr)
    {
        recordedEmf[0] = static_cast<float>(neckVolts);
        recordedEmf[1] = emf[1];
        recordedEmf[2] = static_cast<float>(bridgeVolts);
    }
    return pickupFade.Process(circuit, [&](StratCircuit& path) noexcept {
        return path.process(neckVolts, emf[1], bridgeVolts);
    });
}

double StratEngine::stepCircuit(const float (&emf)[coilCount], const float (&formerEmf)[coilCount],
                                float* recordedEmf) noexcept
{
    double sample = live().jack(emf, recordedEmf);
    jackSounded = jackSounded || sample != 0.0;
    if (guitarFading())
    {
        const double w = guitarFade.Next();
        float formerRecorded[coilCount] {};
        const double before = former().jack(formerEmf, recordedEmf != nullptr ? formerRecorded : nullptr);
        sample = before + (sample - before) * w;
        if (recordedEmf != nullptr)
        {
            const float fw = static_cast<float>(w);
            for (int c = 0; c < coilCount; ++c)
                recordedEmf[c] = formerRecorded[c] + (recordedEmf[c] - formerRecorded[c]) * fw;
        }
        if (!guitarFading())
            for (StratString& string : strings)
                string.endFormerTaps();
    }
    return sample;
}

void StratEngine::process(float* jackVolts, float* micPascals, int samples, CoilBuffers coils) noexcept
{
    if (!jackVolts || samples <= 0)
        return;
    static_assert((controlPeriod & (controlPeriod - 1)) == 0, "controlPeriod must be power of 2");
    if (!micPascals)
        micRunning = false;
    else if (!micRunning)
        startMic();
    const bool record = recorder.Begin(coils);
    const auto runSubstep = [&](int i, int k, int factor) noexcept {
        float emf[coilCount] {0.0f, 0.0f, 0.0f};
        float formerEmf[coilCount];
        if (guitarFading())
            formerEmf[0] = formerEmf[1] = formerEmf[2] = 0.0f;
        stepStrings(emf, formerEmf);
        float recordedEmf[coilCount] {};
        const float out = static_cast<float>(
            stepCircuit(emf, formerEmf, record ? recordedEmf : nullptr));
        if (record)
            recorder.Push(coils, i, k, factor, recordedEmf);
        return out;
    };
    if (oversampling == 1)
    {
        for (int i = 0; i < samples; ++i)
        {
            if (phase == 0)
                applyPending();
            phase = (phase + 1) & (controlPeriod - 1);
            const float out = runSubstep(i, 0, 1);
            jackVolts[i] = math::IsFinite(out) ? out : 0.0f;
            if (micRunning)
                micPascals[i] = micSample();
        }
        return;
    }
    if (oversampling == 4)
    {
        for (int i = 0; i < samples; ++i)
        {
            if (phase == 0)
                applyPending();
            phase = (phase + 1) & (controlPeriod - 1);
            float sub[4] {};
            float air[4] {};
            for (int k = 0; k < 4; ++k)
            {
                sub[k] = runSubstep(i, k, 4);
                if (micRunning)
                    air[k] = micSample();
            }
            if (micRunning)
            {
                const float a0 = micDecimator2.Decimate(air[0], air[1]);
                const float a1 = micDecimator2.Decimate(air[2], air[3]);
                const float m = micDecimator.Decimate(a0, a1);
                if (math::IsFinite(m))
                    micPascals[i] = m;
                else
                {
                    micDecimator2.Reset();
                    micDecimator.Reset();
                    micPascals[i] = 0.0f;
                }
            }
            if (!math::IsFinite(sub[0]) || !math::IsFinite(sub[1])
                || !math::IsFinite(sub[2]) || !math::IsFinite(sub[3]))
            {
                decimator2.Reset();
                decimator.Reset();
                jackVolts[i] = 0.0f;
                continue;
            }
            const float m0 = decimator2.Decimate(sub[0], sub[1]);
            const float m1 = decimator2.Decimate(sub[2], sub[3]);
            const float dec = decimator.Decimate(m0, m1);
            if (math::IsFinite(dec))
                jackVolts[i] = dec;
            else
            {
                decimator2.Reset();
                decimator.Reset();
                jackVolts[i] = 0.0f;
            }
        }
        return;
    }
    for (int i = 0; i < samples; ++i)
    {
        if (phase == 0)
            applyPending();
        phase = (phase + 1) & (controlPeriod - 1);
        float sub[2] {};
        float air[2] {};
        for (int k = 0; k < 2; ++k)
        {
            sub[k] = runSubstep(i, k, 2);
            if (micRunning)
                air[k] = micSample();
        }
        if (micRunning)
        {
            const float m = micDecimator.Decimate(air[0], air[1]);
            if (math::IsFinite(m))
                micPascals[i] = m;
            else
            {
                micDecimator.Reset();
                micPascals[i] = 0.0f;
            }
        }
        if (!math::IsFinite(sub[0]) || !math::IsFinite(sub[1]))
        {
            decimator.Reset();
            jackVolts[i] = 0.0f;
            continue;
        }
        const float dec = decimator.Decimate(sub[0], sub[1]);
        if (math::IsFinite(dec))
            jackVolts[i] = dec;
        else
        {
            decimator.Reset();
            jackVolts[i] = 0.0f;
        }
    }
}

} // namespace electry
