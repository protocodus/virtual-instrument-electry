#include "StratString.h"
#include "DspCompatibility.h"
#include "ProtocodusDSP/Filters/Biquad.h"
#include "ProtocodusDSP/Filters/DelayLine.h"
#include "ProtocodusDSP/Math/Builtins.h"
#include "ProtocodusDSP/Math/FastMath.h"
#include "ProtocodusDSP/Math/Simd.h"
#include "ProtocodusDSP/Oscillators/Blep.h"

namespace electry
{
namespace
{
namespace math = protocodus::dsp::math;
constexpr double pi = math::kPi;
// Young's modulus of the strings' steel.
constexpr double steelModulus = 207e9;

// Fender's standard 10-46 set (.010 .013 .017 .026w .036w .046w, nickel-
// plated steel, the gauges of D'Addario EXL110). Masses are D'Addario's
// published unit weights (PL010 .00002215, PL013 .00003744, PL017 .00006402,
// NW026 .00012671, NW036 .00023964, NW046 .00038216 lb/in), which give the
// published EXL110 tensions of 17.5, 19.5, 18.4, 16.6, 15.4 and 16.2 lb at
// 25.5 in, and a density of 7807 kg/m^3 for the plain strings.
//
// Stiffness: the plain strings follow B = pi^3 E d^4 / (64 T L^2) with
// E = 207 GPa; the '62 reference measures 1.2e-4 on its open G and 1.6e-5 on
// its open high E against these 1.13e-4 and 1.38e-5. The wound strings bend
// on their cores, measured on the '62's soft and medium layers: the open low
// E 1.5e-4 (a 0.0185 in steel core), the A 7.1e-5 from its D-flat 3 at fret
// 4 (1.12e-4 and 1.14e-4) and the D 6.2e-5 from its E3 at fret 2 (7.7e-5 and
// 8.0e-5); no other string can play those notes with that stiffness. A
// Strat recorded direct (IDMT-SMT-Guitar) gives 9.4e-5 and 5.9e-5 from all
// thirteen frets of its own set.
//
// Decay: the reference's open E2, G3 and E4 (three velocity layers each,
// medians); A, D and B are interpolated between them until phase 2 fits every
// string and fret. The loop filter holds the open string's loss per round
// trip at those two partials and at one high frequency (StratString::
// designLoss), and a fretted note keeps the share of it that goes per round
// trip (woundPerSecondShare).
//
// Wraps: a wound string loses its partials above 1 kHz far faster than its
// core alone would, and faster the higher they are. Read on the open strings
// of three recorded guitars (IDMT-SMT-Guitar's Strat recorded direct, the
// '62 reference and a clean electric library, each partial from 30 ms until
// it nears its noise floor), the low E loses 31, 17 and 30 dB/s at 1 kHz,
// 152, 35 and 78 at 2 kHz and 282, 64 and 85 at 2.8 kHz; the A 18-26, 58-65
// and 95-117; the D 24, 34-91 and 67-74. The plain strings stay at 10 to 20
// up to 2.8 kHz. Our wound strings lost 11 to 24 there. A one-pole lowpass
// on top of the pole-zero, unity at DC, brings each wound string to the
// three guitars' median at 2.8 kHz (wrapLoss is what it adds there, after
// the 14, 17 and 20 dB/s of the pole-zero); below it the lowpass grows as f
// squared, which lands at 18-29, 19-33 and 13-22 dB/s at 1-1.4 kHz, and it
// adds 4, 10 and 9 dB/s at the eighth harmonic, between the '62's and the
// IDMT Strat's. Its share per second is the string's. (A tracker that kept
// only the partials it could follow for 1.5 s had read the wound strings'
// top at 10 to 40 dB/s: the fast ones were gone before it began.)
constexpr StratString::Construction strings[StratString::stringCount] = {
    {82.4068892, 6.82460e-3, 1.50e-4, 25.0, 11.5, 4000.0, 4.0, 71.0, true, 0.35e-3},  // E2 .046w
    {110.000000, 4.27948e-3, 7.1e-5, 24.5, 10.0, 4000.0, 3.0, 88.0, true, 0.23e-3},   // A2 .036w
    {146.832384, 2.26278e-3, 6.2e-5, 24.0, 8.5, 4000.0, 2.14, 50.0, true, 0.15e-3},   // D3 .026w
    {195.997718, 1.14327e-3, 1.128e-4, 23.4, 7.0, 8000.0, 1.00, 0.0, false, 0.0},     // G3 .017
    {246.941651, 6.68602e-4, 4.15e-5, 18.5, 5.5, 8000.0, 1.38, 0.0, false, 0.0},      // B3 .013
    {329.627557, 3.95554e-4, 1.38e-5, 14.2, 4.0, 8000.0, 1.55, 0.0, false, 0.0},      // E4 .010
};
// Wrap wire: a round steel core wound with one round wrap, the gauge being
// the core and two wraps, solved for the published unit weight above: the
// low E's 0.0185 in core (the stiffness above) leaves a 0.35 mm wrap, the A
// 0.23 mm and the D 0.15 mm. A finger sliding at 0.5 m/s rides over them at
// 1.4, 2.2 and 3.3 kHz.

// A finger rubbing along a string (StratString::rub): the share of its
// pressing force that rises and falls over each wrap, reached at speeds well
// over ridgeSpeed, and that of the skin's roughness, low-passed at 2 kHz;
// fitted in StratPerformer.
constexpr double ridgeDepth = 0.014;
constexpr double ridgeSpeed = 0.1;
constexpr float roughness = 0.018f;
constexpr double roughHz = 2000.0;
// Fixed clock for rubRough so skin roughness keeps the same spectrum across
// host sample rates (44.1 / 48 kHz oversampled to 88.2 / 96 kHz, 192 kHz, etc.).
constexpr double roughClockRate = 96000.0;
// A pressing finger meets its fret at this share of the speed a rigid
// quarter-cosine stroke would: fitted in StratPerformer so the ticks sit at
// the recordings' level.
constexpr double landingShare = 0.55;
// When a pick slips off a wound string, its bevelled edge (~0.55 mm) skims
// across two to four wrap ridges (0.15-0.35 mm pitch) during the release,
// adding a zero-mean wrap-ridge ripple to the release slope that restores the
// 2.5 to 5 kHz plectrum edge on wound strings (StratPerformer.cpp). Plain
// strings get a subtle high-frequency plectrum edge snap across the same
// slip window so single-coil strumming, dead notes and palm-muted attacks keep
// crisp celluloid attack bite without altering DC or fundamental energy.
constexpr double pickBevelMetres = 0.00055;
constexpr double pickWrapDepth = 0.16;
constexpr double pickPlainScrapeDepth = 0.11;
constexpr double pickEdgeClickDepth = 0.14;
constexpr double pickScrapeRefSeconds = 0.00075;

double clamp(double value, double low, double high) noexcept
{
    return sanitizeClamped(value, low, high, low);
}

} // namespace

// The pickup hears each partial as a pair beating a fraction of a hertz
// apart, as Pate, Le Carrou and Fabre found on a solid body ("Predicting the
// decay time of solid body electric guitar tones", JASA 135(5), 2014): the
// string's two planes of swing reflect at slightly different frequencies, the
// pickup hears mostly the one toward its poles, and an ordinary stroke drives
// both. On a Strat recorded direct (IDMT-SMT-Guitar, neck pickup, all 78
// notes, every string at frets 0 to 12), two decaying components fitted to
// each of the first six partials' envelopes over 2 s (310 fits where a pair
// beats one decay by 0.3 dB) sit 1e-3 to 1.7e-3 of their frequency apart,
// the split rising with the fret as a shortfall of fixed length does: 0.59,
// 0.62, 0.63, 0.62 and 0.53 mm at frets 0-2, 3-5, 6-8, 9-11 and 12. On
// the first two partials, where the model's own pickup comb and flux law add
// no ripple to blur the fit, 78 fits give 0.66 mm (0.43 to 0.97). The '62's
// long notes put the same partials' pairs 9e-4 of their frequency apart.
// The heard plane is the longer one, the saddle and the fret giving more
// toward the poles than along the top (Smith, "Physical Audio Signal
// Processing", on yielding terminations), and the '62's notes slide sharp
// as the other takes over. Their losses are left alike: on the first two
// partials the fitted pairs' weaker partner decays at 0.6 of the stronger's
// rate on the direct Strat (median) and 1.2 on the '62, which no one ratio
// follows.
const double StratString::inPlaneShortening = 0.00066;

// Not all of a string's loss goes at its ends. A round trip loses the
// terminations' share whatever its length, but the wire's own friction and
// the air's act for as long as the trip takes, which a fret or a bend
// shortens. The Strat recorded direct (IDMT-SMT-Guitar, neck pickup) shows
// both: across frets 0 to 12, each partial's decay grows with the fretted
// pitch r = 2^(fret/12) as d = D (a + (1 - a) r), with D free for each
// string and third-octave band (93 bands, 1529 partials 250 Hz to 9 kHz,
// least absolute log error). The wound strings put a = 0.64 per second
// (0.46 to 0.72, 90 % over bands resampled), their wraps rubbing on the
// core along the whole length; the plain strings 0.36 (0.30 to 0.46). Every
// octave from 250 Hz to 11 kHz alone gives 0.35 to 0.62. The open strings
// keep their table; a fretted note loses that share of each trip in
// proportion to the trip's time.
const double StratString::woundPerSecondShare = 0.64;
const double StratString::plainPerSecondShare = 0.36;

// A fretted string loses more than that law gives, from the first fret on:
// the finger behind the fret takes what crosses it, which the nut's slot,
// with only the free length to the tuner beyond it, gives back. Read on the
// same recording against this model (band decays over 0.1 to 0.8 s of each
// note, 250 Hz to 4 kHz in octaves, the model rendered note for note with
// the same pickup), the open strings decay with the recording's (median
// residual -0.9 to +1.9 dB/s by band) and every fretted group too slowly
// (frets 1-3, 4-6, 7-9, 10-12: -0.7 to -4.1 dB/s); taken against each
// string's own open note, the recording's fretted notes lose 1.11, 1.17,
// 1.17 and 1.30 times what the model's do over 500 Hz to 4 kHz (medians over
// strings and octaves by fret group, string by string 0.85 to 1.7). The
// Strat read through its middle coil (dataset2, the fret runs) agrees in
// direction on four of six strings. Each fretted trip's loss takes the
// median factor; the open strings keep theirs.
const double StratString::fretFingerLoss = 1.17;

// The neck is not rigid under the fret. Fleischer and Zwicker measured a
// Stratocaster's ("Dead Spots", Beitraege zur Vibro- und Psychoakustik 1/96,
// Fig. 44): driven at the fret, square to the fretboard, it yields far more
// than the bridge, and around 450 Hz in a chain of two peaks that leaves the
// B string high up and the high E near fret 5 dead (their Fig. 22: the high
// E at fret 6 and the B at 10, 466 and 440 Hz). The Strat recorded direct
// (IDMT-SMT-Guitar, neck pickup) loses its partials at 400 to 500 Hz faster
// than this string's loss gives, on every string (210 partials of its 78
// notes, the first three of each, decay of the stronger of two fitted
// components): one resonance of the neck at every fret, with a smooth
// correction to each string's loss beside it, fits 423 Hz, Q 9.6 and 5.8e-3
// s/kg at its peak. Fitted without a fifth of the notes, it halves the error
// left on the others' partials at 380 to 520 Hz (mean 4.0 to 2.0 dB/s too
// slow, the correction alone against both; median error 4.0 to 3.6 dB/s).
// The '62 reference agrees where it can be read: the 466 Hz partial of its
// B-flat 3 decays at 10 to 13 dB/s, the 394 Hz of its G 3 at 5.5 to 6.6.
// Resampled by note the frequency holds (406 to 453 Hz) but Q and the peak
// trade against each other (Q 10 to 40, 5.4e-3 to 3.4e-2 s/kg); this is the
// broadest of them. Which frets are deadest differs from guitar to guitar
// and no fit of a shape along the neck predicted the notes left out, so the
// resonance is the same under every fret. Only the swing toward the poles,
// the direction the neck was measured in, sees it.
//
// The strings share it (StratNeck): each pushes on the neck at its own fret,
// or at the nut if open, and what one moves it by reaches the others at
// theirs. On the same recording an open string that neither hand touches
// rings along with the played note: over 0.3 to 1.8 s of the 78 notes, 79
// of the open strings' partials that the note's own and the mains' do not
// cover stand within 62 dB of the note's fundamental (the treble-side
// strings of a fretted note almost never do, a fretting finger lying across
// them). With the resonance above under all six strings and nothing else
// changed, the same partials of the model's free strings come out a median
// 11 dB under the recording's (quartiles 18 and 3 dB under), and the notes'
// own balance moves by no more than 0.3 dB early and 0.6 dB late, and their
// partials' decay by 0.9 dB/s, on any string.
//
// The shortfall is low down. Of the 347 lines of the open strings' first
// four partials that stand 10 dB over the noise around them, those at 60 to
// 130, 130 to 200 and 200 to 280 Hz came out 22, 28 and 12 dB under the
// recording's (band medians), those at 280 to 600 Hz within 3 dB. There,
// under the resonance above, the neck sways in a second, broad mode, where
// Fleischer and Zwicker's dead spots at 123 to 278 Hz lie (their Fig. 22).
// Read on the notes' first six partials (401 decays, against this model with
// a rigid neck), the one resonance leaves those under 160 Hz decaying
// 2.8 dB/s too slowly on average; a second, fitted free beside it, lands at
// 98 to 144 Hz, Q 1.3 to 5.7 and 3.0e-3 to 8.2e-3 s/kg (resampled by note,
// 10 to 90 %). With the resonance above held, the decays fit within 1 % as
// well anywhere from 110 Hz at Q 1.5 to 140 Hz at Q 4, so the sympathetic
// lines, which that fit never saw, choose in that valley: at 130 Hz, Q 1.5
// and 3.68e-3 s/kg the three bands stand +3.6, -13.1 and -1.3 dB from the
// recording's (all 347 lines: median -7.7 to -1.1 dB), and those at 460 to
// 600 Hz rise from +1.5 to +7.0 dB. Fitted without a fifth of the notes, the
// two modes take the error left on the others' partials under 160 Hz from
// 2.8 to 2.0 dB/s (median; on every partial, 3.06 to 2.93).
const std::array<StratString::NeckMode, StratNeck::modeCount> StratString::neckModes {{
    {423.0, 9.6, 5.8e-3},
    {130.0, 1.5, 3.68e-3},
}};

const StratString::Construction& StratString::construction(int stringIndex) noexcept
{
    return strings[stringIndex < 0 ? 0
                                   : (stringIndex >= stringCount ? stringCount - 1
                                                                 : stringIndex)];
}

double StratString::allpassPhaseDelay(double omega, double a) noexcept
{
    double s = 0.0, c = 0.0;
    math::SinCos(omega, s, c);
    return allpassPhaseDelay(omega, s, c, a);
}

double StratString::allpassPhaseDelay(double omega, double s, double c, double a) noexcept
{
    // (a + z^-1) / (1 + a z^-1), s and c the sine and cosine of omega
    const double phase = -math::Atan2(s, a + c) + math::Atan2(a * s, 1.0 + a * c);
    return -phase / omega;
}

double StratString::lossPhaseDelay(double omega, double zero, double pole) noexcept
{
    double s = 0.0, c = 0.0;
    math::SinCos(omega, s, c);
    return lossPhaseDelay(omega, s, c, zero, pole);
}

double StratString::lossPhaseDelay(double omega, double s, double c,
                                   double zero, double pole) noexcept
{
    return (math::Atan2(zero * s, 1.0 + zero * c) - math::Atan2(pole * s, 1.0 + pole * c)) / omega;
}

protocodus::dsp::math::Complex StratString::wrapResponse(double omega) const noexcept
{
    const double p = wrapPole;
    return (1.0 - p) / (1.0 - p * protocodus::dsp::math::Polar(1.0, -omega));
}

StratString::Tap StratString::tapAt(double position) noexcept
{
    // Third-order Lagrange over the four samples at base..base+3, with the
    // read point inside the middle interval.
    const int base0 = protocodus::dsp::math::FloorToInt(position);
    Tap tap;
    tap.base = base0 - 1;
    double w[4] {};
    protocodus::dsp::filters::Lagrange3Weights(position - static_cast<double>(base0), w);
    for (int i = 0; i < 4; ++i)
        tap.weight[i] = static_cast<float>(w[i]);
    return tap;
}

StratString::LoopTap StratString::loopTapAt(double position) noexcept
{
    // Seventh-order Lagrange over base..base+7, the read point inside the
    // middle interval [y3, y4]. Positions are positive, so truncation is floor.
    const int base0 = static_cast<int>(position);
    LoopTap tap;
    tap.base = base0 - 3;
    double w[8] {};
    protocodus::dsp::filters::Lagrange7Weights(position - static_cast<double>(base0), w);
    for (int i = 0; i < 8; ++i)
        tap.weight[i] = static_cast<float>(w[i]);
    return tap;
}

void StratString::loopTapPair(double first, double second, LoopTap& a, LoopTap& b) noexcept
{
    // Seventh-order Lagrange over base..base+7, paired in Double2 so both
    // planes' fret-end weights are computed together with identical IEEE-754 order.
    const int baseA = static_cast<int>(first);
    const int baseB = static_cast<int>(second);
    a.base = baseA - 3;
    b.base = baseB - 3;
    const Double2 t = Double2::Of(first - static_cast<double>(baseA),
                                  second - static_cast<double>(baseB));
    const Double2 u = Double2::Splat(3.0) + t;
    Double2 left[8] {};
    Double2 right[8] {};
    left[0] = Double2::Splat(1.0);
#if defined(__clang__)
#pragma unroll
#endif
    for (int k = 1; k < 8; ++k)
        left[k] = left[k - 1] * (u - Double2::Splat(static_cast<double>(k - 1)));
    right[7] = Double2::Splat(1.0);
#if defined(__clang__)
#pragma unroll
#endif
    for (int k = 6; k >= 0; --k)
        right[k] = right[k + 1] * (u - Double2::Splat(static_cast<double>(k + 1)));
    constexpr double kInvFact[8] {
        -1.0 / 5040.0, 1.0 / 720.0, -1.0 / 240.0, 1.0 / 144.0,
        -1.0 / 144.0,  1.0 / 240.0, -1.0 / 720.0,  1.0 / 5040.0
    };
#if defined(__clang__)
#pragma unroll
#endif
    for (int k = 0; k < 8; ++k)
    {
        const Double2 wk = left[k] * right[k] * Double2::Splat(kInvFact[k]);
        a.weight[k] = static_cast<float>(wk[0]);
        b.weight[k] = static_cast<float>(wk[1]);
    }
}

StratString::LoopTap StratString::pickupTapAt(double position, double halfApertureSamples,
                                              double maxPosition) noexcept
{
    // Symmetric three-point pole-piece aperture over base..base+7. With base = base0 - 3,
    // any delta in [0, 1.99] keeps all three 4-tap Lagrange3 stencils within base..base+7,
    // preserving exact odd-symmetry node cancellation while gently rolling off ultrasonic edge.
    const double pos = clamp(position, 1.0, maxPosition);
    const int base0 = protocodus::dsp::math::FloorToInt(pos);
    LoopTap out;
    out.base = base0 - 3;
    for (int i = 0; i < 8; ++i)
        out.weight[i] = 0.0f;

    const double roomLow = pos - 1.0;
    const double roomHigh = maxPosition - pos;
    const double maxDelta = roomLow < roomHigh ? roomLow : roomHigh;
    double delta = halfApertureSamples < 1.99 ? halfApertureSamples : 1.99;
    if (delta > maxDelta)
        delta = maxDelta;
    if (delta < 0.0)
        delta = 0.0;

    if (delta < 1.0e-6)
    {
        const Tap c = tapAt(pos);
        const int shift = c.base - out.base;
        for (int i = 0; i < 4; ++i)
            out.weight[shift + i] = c.weight[i];
        return out;
    }

    const Tap center = tapAt(pos);
    const Tap minus = tapAt(pos - delta);
    const Tap plus = tapAt(pos + delta);
    double acc[8] {};
    const int cShift = center.base - out.base;
    const int mShift = minus.base - out.base;
    const int pShift = plus.base - out.base;
    for (int i = 0; i < 4; ++i)
    {
        acc[cShift + i] += 0.50 * static_cast<double>(center.weight[i]);
        acc[mShift + i] += 0.25 * static_cast<double>(minus.weight[i]);
        acc[pShift + i] += 0.25 * static_cast<double>(plus.weight[i]);
    }
    for (int i = 0; i < 8; ++i)
        out.weight[i] = static_cast<float>(acc[i]);
    return out;
}

void StratString::prepare(double rate, int stringIndex, int updateSamples) noexcept
{
    sampleRate = sanitizeSampleRate(rate);
    rampSamples = updateSamples < 1 ? 1 : updateSamples;
    stringIdx = stringIndex;
    spec = &construction(stringIndex);
    const double openTension = spec->kilogramsPerMetre * math::Pow(2.0 * scaleMetres * spec->openHz, 2.0);
    stretchStiffness = 2.0 * scaleMetres * math::Sqrt(steelModulus * openTension * spec->stiffness / pi);

    designedLossShare = -1.0;

    ownNeck.prepare(sampleRate);

    // 5 Hz, an octave under the lowest note the tremolo can dive to.
    blockCoefficient = math::Exp(-2.0 * pi * 5.0 / sampleRate);
    // The saddle's 0 Hz bleed (arrive): its low-pass corner, and the bleed per
    // sample of the period that damps the loop critically.
    constexpr double dcHz = 3.5;
    dcPole = static_cast<float>(1.0 - math::Exp(-2.0 * pi * dcHz / sampleRate));
    dcBleed = static_cast<float>(0.25 * 2.0 * pi * dcHz / sampleRate);
    roughPole = static_cast<float>(1.0 - math::Exp(-2.0 * pi * roughHz / roughClockRate));
    roughStep = roughClockRate / sampleRate;
    rubLp1.Set(2000.0, sampleRate);
    rubLp2.Set(2000.0, sampleRate);
    pickHpPole = static_cast<float>(math::Exp(-2.0 * pi * 3800.0 / sampleRate));
    pickTopCap.Set(9000.0, sampleRate);
    pickNoiseGain = static_cast<float>(math::Sqrt(sampleRate / 48000.0));

    tuned = false;
    designedStiffness = -1.0;
    reset();
    setTuning(0.0, 1.0);
}

void StratString::settle() noexcept
{
    stretchCountdown = recountCountdown = historyLength = 0;
    for (Plane* plane : {&poles, &top})
    {
        plane->right.fill(0.0f);
        plane->left.fill(0.0f);
        plane->lossInput = plane->lossState = 0.0f;
        plane->wrapState = 0.0f;
        plane->allpassState.fill(0.0f);
        plane->historySum = 0.0;
        plane->dcMean = 0.0f;
    }
    ownNeck.reset();
    arrivingAtNeck = 0.0f;
    injected.fill(0.0f);
    stretch = stretchStep = 0.0;
    historySquares = 0.0;
    pickHpX1 = 0.0f;
    pickHpY1 = 0.0f;
    pickHpY2 = 0.0f;
    pickTopCap.Reset();
}

void StratString::reset() noexcept
{
    settle();
    for (Plane* plane : {&poles, &top})
        plane->loopTapPosition = -1.0;
    write = 0;
    skipped = -1;
    force = forceStart = forceEnd = 0.0;
    releaseLength = releasePosition = 0;
    pickArrestLength = pickArrestRemaining = 0;
    arrestGain = 1.0f;
    stickRemaining = 0;
    stickRelease = 0.0;
    activeContactStiffness = contactStiffness;
    activeWrapScrape = 1.0;
    pickBaseNoiseState = 0u;
    pickStrokeNoiseState = 0u;
    pickNoiseBlend = 0.0f;
    pickTransientDepth = 0.0;
    pickScrapeJitter = 1.0;
    pickClickJitter = 1.0;
    forceHeld = blockedForce = 0.0;
    topBlockedForce = pendingTopForce = 0.0;
    topDrive = 1.0f;
    coilPickOverlap.fill(0.0f);
    lifted = false;
    fingerEnd = 0.0f;
    fretContact = 1.0f;
    fretContactStep = 0.0f;
    fretContactRamp = 0;
    activeFretReflect = -1.0f;
    activeNeckCoupling = 1.0f;
    openJoinPending = false;
    openJoinWaitRemaining = 0;
    openJoinFadeRemaining = 0;
    openJoinFadeLength = 0;
    openJoinDrainRemaining = 0;
    openJoinTension = 1.0;
    for (Damper& d : dampers)
    {
        d.absorption = d.targetAbsorption = d.absorptionStep = 0.0f;
        d.absorptionRamp = 0;
    }
    fingerActive = false;
    rubSpeed = rubTarget = rubStep = rubNewtons = 0.0f;
    rubRemaining = 0;
    rubPhase = 0.0;
    rubNoise = rubNoiseSeed;
    rubRough = 0.0f;
    rubRoughNext = nextRough(0.0f);
    roughClock = 0.0;
    rubLp1.Reset();
    rubLp2.Reset();
    pressPosition = pressLength = 0;
}

void StratString::setFingerEnd(double kilogramsPerSecond) noexcept
{
    const double z = characteristicImpedance;
    const bool nextLifted = kilogramsPerSecond > 0.0;
    if (nextLifted)
    {
        openJoinPending = false;
        openJoinWaitRemaining = 0;
        openJoinFadeRemaining = 0;
        openJoinDrainRemaining = 0;
        lifted = true;
        fingerEnd = static_cast<float>((kilogramsPerSecond - z) / (kilogramsPerSecond + z));
        // Ramp off the rigid fret/neck termination over ~2.5 ms so releasing a
        // fretted note does not inject a 1-sample reflection step click.
        fretContactRamp = tuned ? math::Max(1, static_cast<int>(0.0025 * sampleRate)) : 0;
        fretContactStep = fretContactRamp > 0 ? -fretContact / static_cast<float>(fretContactRamp) : 0.0f;
        if (fretContactRamp == 0)
            fretContact = 0.0f;
    }
    else
    {
        lifted = false;
        fingerEnd = 0.0f;
        fretContact = 1.0f;
        fretContactStep = 0.0f;
        fretContactRamp = 0;
        openJoinPending = false;
        openJoinWaitRemaining = 0;
        openJoinFadeRemaining = 0;
        openJoinDrainRemaining = 0;
    }
}

void StratString::designLoss(double share) noexcept
{
    designedLossShare = share;
    // The open string's loss per round trip at its fundamental, its eighth
    // harmonic and one high frequency, through a pole-zero filter. A one-pole
    // lowpass through the first two (Valimaki et al., "Physical modeling of
    // plucked string instruments with application to real-time sound
    // synthesis", JAES 44(5), 1996) and a straight line in frequency both
    // keep steepening above them; a real string's top flattens. Read over a
    // note's first 1.8 s on the Strat recorded direct (IDMT-SMT-Guitar, neck
    // pickup, frets 0 to 12, each partial taken back to the open string by
    // its per-second share), the plain strings lose 56, 33 and 27 dB/s at
    // 8 kHz on the G, B and high E (27 to 74 partials each), where the line
    // lost 43, 40 and 42; the '62 reference's open high E 20 to 24. The
    // wound strings' pole-zero is held near flat above the eighth harmonic,
    // at 15, 20 and 28 dB/s at 4 kHz, and their wraps' lowpass gives their
    // top (wrapLoss).
    const double period = 1.0 / spec->openHz;
    {
        // |1 - p e^-jw|^2 / (1 - p)^2 = 1 + 4 p sin^2(w/2) / (1 - p)^2 is the
        // lowpass's loss at w; set to the wraps' share of a trip at wrapHz,
        // it is a quadratic in p with one root inside the circle.
        const double trip = spec->wrapLoss * share * period;
        double p = 0.0;
        if (trip > 0.0)
        {
            const double s = math::Sin(pi * math::Min(wrapHz, 0.45 * sampleRate) / sampleRate);
            const double k = math::Expm1(trip * (math::Log(10.0) / 10.0)) / (4.0 * s * s);
            if (k > 0.0 && math::IsFinite(k))
            {
                // Rationalized root avoids 0/0 near trip -> 0 and clamps tiny
                // underflow/subnormal poles cleanly to 0.
                p = (2.0 * k) / ((2.0 * k + 1.0) + math::Sqrt(4.0 * k + 1.0));
                if (!(p >= 1e-9))
                    p = 0.0;
            }
        }
        wrapPole = static_cast<float>(p);
    }
    const double d1 = -60.0 / spec->t60Fundamental;
    const double d8 = -60.0 / spec->t60EighthHarmonic;
    const double dh = -60.0 / spec->t60High;
    const auto perTrip = [&](double decibelsPerSecond) {
        return math::Pow(10.0, decibelsPerSecond * share * period / 20.0);
    };
    const double w1 = 2.0 * pi * spec->openHz / sampleRate;
    // |H|^2 (1 + a^2 + 2a cos w) = k^2 (1 + b^2) + 2 k^2 b cos w at the
    // three points is linear in P = 1 + a^2, Q = 2a and S = 2 k^2 b once
    // k^2 (1 + b^2) is set to 1; the roots inside the unit circle follow.
    const double w[3] = {w1, 8.0 * w1, 2.0 * pi * math::Min(spec->highHz, 0.45 * sampleRate) / sampleRate};
    const double d[3] = {d1, d8, dh};
    double c[3], g[3];
    for (int i = 0; i < 3; ++i)
    {
        c[i] = math::Cos(w[i]);
        g[i] = perTrip(d[i]) * perTrip(d[i]);
    }
    double m[3][4];
    for (int i = 0; i < 3; ++i)
    {
        m[i][0] = g[i];
        m[i][1] = g[i] * c[i];
        m[i][2] = -c[i];
        m[i][3] = 1.0;
    }
    for (int col = 0; col < 3; ++col)
    {
        int best = col;
        for (int row = col + 1; row < 3; ++row)
            if (math::Abs(m[row][col]) > math::Abs(m[best][col]))
                best = row;
        for (int k = 0; k < 4; ++k)
        {
            const double t = m[col][k];
            m[col][k] = m[best][k];
            m[best][k] = t;
        }
        for (int row = 0; row < 3; ++row)
            if (row != col)
            {
                const double f = m[row][col] / m[col][col];
                for (int k = col; k < 4; ++k)
                    m[row][k] -= f * m[col][k];
            }
    }
    const double p = m[0][3] / m[0][0], q = m[1][3] / m[1][1], s = m[2][3] / m[2][2];
    constexpr double floatEdge = 1.0 - 1.0 / 16777216.0;
    const auto root = [&](double ratio) {
        // x from ratio = 2x / (1 + x^2), |x| < 1. Every string reaches at
        // most 0.9994 over shares 0.2 to 4 (the low E at 192 kHz); ratios at
        // or above 0.9999 clamp monotonically to +-0.9999 so the filter stays
        // passive (pole ~ +-0.9859) without a jump at |ratio| = 1.
        if (!math::IsFinite(ratio) || ratio == 0.0)
            return 0.0;
        if (math::Abs(ratio) >= 0.9999)
            ratio = ratio > 0.0 ? 0.9999 : -0.9999;
        const double x = (1.0 - math::Sqrt(math::Max(0.0, 1.0 - ratio * ratio))) / ratio;
        return clamp(x, -floatEdge, floatEdge);
    };
    const double pole = root(q / p);
    const double scale = (1.0 + pole * pole) / p;
    const double zero = root(s);
    const double gain = math::Sqrt(scale / (1.0 + zero * zero));
    lossGain = static_cast<float>(gain);
    lossZero = static_cast<float>(clamp(zero, -floatEdge, floatEdge));
    lossPole = static_cast<float>(clamp(pole, -floatEdge, floatEdge));
}

void StratString::designDispersion(double stiffnessNow, double f0) noexcept
{
    // Fit identical first-order allpass sections to the stiff string's
    // partials, f_n = n f sqrt(1 + B n^2) normalised to the tuned fundamental,
    // over the first fifteen partials under 4 kHz, where dispersion is heard.
    // The fundamental is tuned exactly by the delay; the coefficient
    // minimises the partials' squared pitch error relative to it.
    designedStiffness = stiffnessNow;
    int upper = static_cast<int>(4000.0 / f0);
    upper = upper > 15 ? 15 : upper;
    if (upper < 2)
    {
        allpassCoefficient = 0.0f;
        return;
    }
    const double ideal = f0 / math::Sqrt(1.0 + stiffnessNow);
    const double w1 = 2.0 * pi * f0 / sampleRate;
    const double zero = lossZero, pole = lossPole;
    double s1 = 0.0, c1 = 0.0;
    math::SinCos(w1, s1, c1);
    // Only the allpass phase changes during the coefficient search. Keep
    // the string/loss phases and target periods once per fit, rather than
    // recomputing them for all 42 trials. Store loss and wrap separately:
    // the original (base + loss) - wrap + dispersion association matters.
    const double fundamentalDelay = sampleRate / f0 - lossPhaseDelay(w1, s1, c1, zero, pole)
        + (wrapPole != 0.0f ? protocodus::dsp::math::Arg(wrapResponse(w1)) / w1 : 0.0);
    // The search varies only the coefficient, so each partial's sine and
    // cosine are taken once too.
    struct Partial
    {
        double omega, sine, cosine, lossDelay, wrapDelay, period;
    };
    std::array<Partial, 14> partials {};
    int partialCount = 0;
    for (int n = 2; n <= upper; ++n)
    {
        const double fn = n * ideal * math::Sqrt(1.0 + stiffnessNow * n * n);
        if (fn > 0.45 * sampleRate)
            break;
        const double wn = 2.0 * pi * fn / sampleRate;
        double sn = 0.0, cn = 0.0;
        math::SinCos(wn, sn, cn);
        partials[static_cast<size_t>(partialCount++)] = {
            wn, sn, cn, lossPhaseDelay(wn, sn, cn, zero, pole),
            wrapPole != 0.0f ? protocodus::dsp::math::Arg(wrapResponse(wn)) / wn : 0.0,
            n * sampleRate / fn};
    }
    const auto error = [&](double a) {
        const double base = fundamentalDelay - dispersionSections * allpassPhaseDelay(w1, s1, c1, a);
        double sum = 0.0;
        for (int k = 0; k < partialCount; ++k)
        {
            const Partial& partial = partials[static_cast<size_t>(k)];
            const double loop = base + partial.lossDelay - partial.wrapDelay
                + dispersionSections * allpassPhaseDelay(partial.omega, partial.sine, partial.cosine, a);
            // A loop delay off by d samples puts partial n off by d/loop of
            // its frequency.
            const double relative = loop / partial.period - 1.0;
            sum += relative * relative;
        }
        return sum;
    };
    double low = -0.95, high = 0.0;
    constexpr double golden = 0.6180339887498949;
    double x1 = high - golden * (high - low), x2 = low + golden * (high - low);
    double e1 = error(x1), e2 = error(x2);
    for (int i = 0; i < 40; ++i)
    {
        if (e1 < e2)
        {
            high = x2; x2 = x1; e2 = e1;
            x1 = high - golden * (high - low); e1 = error(x1);
        }
        else
        {
            low = x1; x1 = x2; e1 = e2;
            x2 = low + golden * (high - low); e2 = error(x2);
        }
    }
    allpassCoefficient = static_cast<float>(0.5 * (low + high));
}

double StratString::positionSamples(double metres) const noexcept
{
    return metres * samplesPerMetre;
}

void StratString::setIntonation(double openMetres, double saddleSetbackMetres) noexcept
{
    intonedOpen = openMetres;
    saddleSetback = saddleSetbackMetres;
    tunedTension = -1.0;
}

double StratString::fretMetres(double fret) const noexcept
{
    if (fret > 0.0)
        return scaleMetres * math::Pow(2.0, -fret / 12.0) + saddleSetback;
    // Below the nut the open string's own length scales with the key, at its
    // own tension: the keys under the low E, which no guitar has.
    return fret < 0.0 ? intonedOpen * math::Pow(2.0, -fret / 12.0) : intonedOpen;
}

void StratString::setTuning(double newFret, double tensionRatio, bool glide) noexcept
{
    if (spec == nullptr)
        return;
    newFret = sanitizeClamped(newFret, -12.0, 36.0, 0.0);
    tensionRatio = sanitizeClamped(tensionRatio, 0.1, 16.0, 1.0);
    // Leaving a lifted fretted note for the open string must drain the fretted
    // loop smoothly through an impedance-matched boundary before joining the
    // open rail, avoiding a 1-sample step click across the rail.
    if (tuned && !glide && lifted && newFret == 0.0 && fret > 0.0)
    {
        openJoinTension = tensionRatio;
        if (!openJoinPending)
        {
            openJoinPending = true;
            fretContactRamp = 0;
            fretContact = 0.0f;
            openJoinWaitRemaining = dampers[1].targetAbsorption > 0.0f
                ? static_cast<int>(0.080 * sampleRate)
                : 0;
            openJoinFadeLength = math::Max(1, static_cast<int>(0.0025 * sampleRate));
            openJoinFadeRemaining = openJoinFadeLength;
            openJoinDrainRemaining = openJoinFadeLength + static_cast<int>(math::Ceil(loopDelay)) + 16;
        }
        return;
    }
    if (openJoinPending)
    {
        openJoinPending = false;
        openJoinWaitRemaining = 0;
        openJoinFadeRemaining = 0;
        openJoinDrainRemaining = 0;
        lifted = false;
        fingerEnd = 0.0f;
        fretContact = 1.0f;
        fretContactStep = 0.0f;
        fretContactRamp = 0;
    }

    // StratEngine restates every string's tuning whenever the bridge moves,
    // which a bend on any one string does each control period. Asked again
    // for what it last set, once its ramp has finished and its rails stand
    // where that call left them, a full pass would only recompute the same
    // values, restart a ramp of zero steps and place the same taps: skip it.
    if (tuned && !glide && newFret == fret && tensionRatio == tunedTension && rampRemaining == 0
        && leftLength == tunedLeftLength && leftTarget == tunedLeftLength)
        return;
    tunedTension = tensionRatio;
    const bool fretMoved = newFret != fret;
    fret = newFret;
    const double speaking = fretMetres(fret);
    const double openNow = spec->openHz * restPitch * math::Sqrt(tensionRatio);
    fundamental = openNow * intonedOpen / speaking;
    const double waveSpeed = 2.0 * intonedOpen * openNow;
    samplesPerMetre = sampleRate / waveSpeed;
    characteristicImpedance = spec->kilogramsPerMetre * waveSpeed;
    topShortfall = 2.0 * inPlaneShortening * samplesPerMetre;

    // A string swinging with energy E is stretched along its speaking length
    // L, on average by E / T of slope squared, so its tension rises by
    // EA E / (2 L T) and its pitch by EA E / (4 L T^2). EA is the steel's
    // that bends it: B = pi^3 E d^4 / (64 T L^2) gives EA = 2 L sqrt(E T B
    // / pi) at the open string's standard tension, 36 kN for the low E's core
    // and 10 kN for the high E. The pitch rises; the loop shortens.
    //
    // The stabilizer holds the plate (StratBridge), so none of the stretch
    // is given back: the tension rises by k = EA / L per metre of it.
    // Friction at the saddle and the nut keeps the stretch on the speaking
    // length, as the time the glide takes is short.
    {
        const double tensionNow = spec->kilogramsPerMetre * waveSpeed * waveSpeed;
        stretchSamplesPerJoule
            = stretchStiffness / speaking / (4.0 * tensionNow * tensionNow) * sampleRate / fundamental;
    }

    // A round trip of a shorter or tighter string takes less time, so it
    // loses less of the share that goes per second (StratString.cpp).
    const double perSecond = spec->wound ? woundPerSecondShare : plainPerSecondShare;
    const double share = (perSecond * spec->openHz / fundamental + 1.0 - perSecond)
        * (fret > 0.0 ? fretFingerLoss : 1.0);
    if (designedLossShare < 0.0 || math::Abs(share - designedLossShare) > 1e-3)
        designLoss(share);

    // B grows as the speaking length squared shrinks and falls with tension.
    const double stiffnessNow = (fret == 0.0 ? spec->stiffness : spec->stiffness * math::Pow(2.0, fret / 6.0))
        / tensionRatio;
    if (designedStiffness < 0.0
        || math::Abs(stiffnessNow / designedStiffness - 1.0) > 0.02)
        designDispersion(stiffnessNow, fundamental);

    const double w0 = 2.0 * pi * fundamental / sampleRate;
    double s0 = 0.0, c0 = 0.0;
    math::SinCos(w0, s0, c0);
    neckDelay = neckPhaseDelay(w0);
    const double filterDelay = lossPhaseDelay(w0, s0, c0, lossZero, lossPole)
        - (wrapPole != 0.0f ? protocodus::dsp::math::Arg(wrapResponse(w0)) / w0 : 0.0)
        + dispersionSections * allpassPhaseDelay(w0, s0, c0, allpassCoefficient) + neckDelay;
    baseLoopDelay = sampleRate / fundamental - filterDelay;
    double total = clamp(baseLoopDelay, 8.0, 2.0 * (railSize - 2 * leftOffset - 8));
    damperDelay = 0.0;
    if (dampers[0].resistance > 0.0)
    {
        const double provisionalUsable = static_cast<double>(static_cast<int>(0.5 * total)) - 3.0;
        placeDampers(provisionalUsable);
        damperDelay = damperPhaseDelay(w0);
        total = clamp(baseLoopDelay - damperDelay, 8.0, 2.0 * (railSize - 2 * leftOffset - 8));
    }
    const double half = 0.5 * total;
    const int halfWhole = static_cast<int>(half);

    if (!tuned || (fretMoved && !glide))
    {
        // Stop the string at the new fret now. Waves beyond a shorter
        // string are trapped behind the finger; a longer string has nothing
        // on its new length yet, and the right-going wave beyond the old fret
        // was already reflected there.
        if (tuned)
        {
            if (arrestGain != 1.0f)
                bakePickArrest();
            if (halfWhole < leftLength)
                clearLeft(halfWhole, leftLength + 3);
            else
                clearLeft(leftLength, halfWhole + 3);
            const double oldRead = loopDelay - leftLength;
            const double newRead = total - halfWhole;
            if (newRead > oldRead)
                clearRight(static_cast<int>(oldRead) + 5,
                           static_cast<int>(newRead) + 5);
        }
        leftLength = leftTarget = halfWhole;
        loopDelay = loopDelayTarget = total;
        loopDelayStep = 0.0;
        rampRemaining = 0;
        tuned = true;
        setTaps(tapMetres);
        placeDampers();
        tunedLeftLength = leftLength;
        return;
    }

    // A bend keeps the left rail and lets the right rail's read absorb the
    // change, until the split drifts from the string's middle; a glide
    // follows the middle. The left rail then moves one sample at a time.
    const double split = total - leftLength;
    if (glide || math::Abs(split - half) > 0.1 * half + 2.0)
        leftTarget = halfWhole;
    loopDelayTarget = total;
    rampRemaining = rampSamples;
    loopDelayStep = (loopDelayTarget - loopDelay) / rampSamples;
    setTaps(tapMetres);
    placeDampers();
    // The skip above needs the rails where this call placed the taps: a
    // left rail still walking to its target has not arrived there yet.
    tunedLeftLength = leftLength == leftTarget ? leftLength : -1;
}

double StratString::lastUsablePosition() const noexcept
{
    // Both rails hold the string up to here; Lagrange reads need three more.
    const int target = leftTarget < leftLength ? leftTarget : leftLength;
    const double read = loopDelayTarget - target;
    return (read < target ? read : target) - 3.0;
}

void StratString::setTaps(const std::array<double, tapCount>& metresFromBridge) noexcept
{
    tapMetres = metresFromBridge;
    // The lumped end filters consume some propagation delay. At the highest
    // frets the neck coil can lie beyond the stored rail even while it is
    // physically before the fret. Keep the read inside the live string;
    // correcting that spatial approximation needs distributed filter phase,
    // not an unchecked read or arbitrary rescaling of every physical port.
    // See Docs/validation/strat-model-audit-2026-11-09.md.
    const double maxPos = lastUsablePosition();
    const double halfApertureSamples = 0.0022 * samplesPerMetre;
    for (int k = 0; k < tapCount; ++k)
        taps[static_cast<size_t>(k)] = pickupTapAt(
            positionSamples(tapMetres[static_cast<size_t>(k)]),
            halfApertureSamples, maxPos);
    pick = tapAt(clamp(positionSamples(pickMetres), 1.0, maxPos));
    fingerTap = tapAt(clamp(positionSamples(fingerMetres), 1.0, maxPos));
    updatePickOverlaps();
}

void StratString::updatePickOverlaps() noexcept
{
    // An injection m samples old sits m samples on along both rails, where the
    // pick's read weighs it by the weights' correlation at lag m.
    for (int m = 1; m <= 3; ++m)
    {
        double sum = 0.0;
        for (int j = m; j < 4; ++j)
            sum += pick.weight[j] * pick.weight[j - m];
        pickOverlap[static_cast<size_t>(m - 1)] = sum;
    }
    // Injecting into both rails at the pick leaves a stationary point-sample
    // overlap between the pick kernel and any overlapping pickup tap whenever
    // a sustained DC force steps the pick; subtract that instantaneous overlap
    // on readout so coil velocity and swing never integrate phantom DC offset.
    for (int k = 0; k < tapCount; ++k)
    {
        const LoopTap& tap = taps[static_cast<size_t>(k)];
        const int offset = tap.base - pick.base;
        double sum = 0.0;
        for (int i = 0; i < 8; ++i)
        {
            const int j = i + offset;
            if (j >= 0 && j < 4)
                sum += static_cast<double>(tap.weight[i]) * pick.weight[j];
        }
        coilPickOverlap[static_cast<size_t>(k)] = static_cast<float>(sum);
    }
}

void StratString::setDamper(int damper, double metresFromBridge, double kilogramsPerSecond,
                            double widthMetres, double rampSeconds) noexcept
{
    if (damper < 0 || damper >= damperCount)
        return;
    Damper& d = dampers[static_cast<size_t>(damper)];
    d.metres = sanitizeClamped(metresFromBridge, 0.0, 2.0, 0.0);
    d.resistance = sanitizeClamped(kilogramsPerSecond, 0.0, 1.0e6, 0.0);
    d.width = sanitizeClamped(widthMetres, 0.0, 1.0, 0.0);
    rampSeconds = sanitizeClamped(rampSeconds, 0.0, 10.0, 0.0);
    if (rampSeconds > 0.0 && tuned)
    {
        const float before = d.absorption;
        placeDampers();
        const int steps = math::Max(1, static_cast<int>(rampSeconds * sampleRate));
        d.absorption = before;
        d.absorptionRamp = steps;
        d.absorptionStep = (d.targetAbsorption - before) / static_cast<float>(steps);
    }
    else
    {
        d.absorptionRamp = 0;
        placeDampers();
        d.absorption = d.targetAbsorption;
    }
    if (damper == 0 && tuned)
        updateDamperTuning();
}

double StratString::damperPhaseDelay(double omega) const noexcept
{
    const Damper& d = dampers[0];
    if (d.absorption <= 0.0f || d.next > 0.0f || omega <= 0.0)
        return 0.0;
    const int last = d.position + d.count - 1;
    // Only compensate near-saddle palm contacts (within the bridge fifth of
    // the speaking length): inside that span the phase advance lies strictly
    // in [0, 0.4 pi) with no wrap, and mid-string full-hand mutes are left
    // alone.
    if (2.0 * omega * last >= 0.4 * pi)
        return 0.0;
    // Solve the waveguide's damped fundamental pole z = exp(-sigma + j omega)
    // where |z^-T * Gamma(z) / Gamma_undamped(z)| = 1, then take the phase
    // advance at that true damped pole rather than on the unit circle.
    const double a = static_cast<double>(d.absorption);
    const double period = 2.0 * pi / omega;
    const double maxSigma = 0.5 * omega;
    double sigma = 0.0;
    double phase = 0.0;
    for (int iter = 0; iter < 8; ++iter)
    {
        using protocodus::dsp::math::Complex;
        const Complex step
            = protocodus::dsp::math::Exp(Complex(2.0 * sigma, -2.0 * omega));
        Complex gamma = -protocodus::dsp::math::Exp(
            Complex(2.0 * sigma * d.position, -2.0 * omega * d.position));
        bool valid = true;
        for (int i = 0; i < d.count; ++i)
        {
            if (i > 0)
                gamma *= step;
            const Complex denom = 1.0 + a * gamma;
            if (protocodus::dsp::math::Norm(denom) <= 1e-18)
            {
                valid = false;
                break;
            }
            gamma = ((1.0 - 2.0 * a) * gamma - a) / denom;
        }
        if (!valid)
            break;
        const Complex undamped
            = -protocodus::dsp::math::Exp(Complex(2.0 * sigma * last, -2.0 * omega * last));
        const Complex ratio = gamma / undamped;
        const double mag = protocodus::dsp::math::Abs(ratio);
        const double nextPhase = protocodus::dsp::math::Arg(ratio);
        if (!(mag > 1e-12) || !protocodus::dsp::math::IsFinite(nextPhase))
            break;
        phase = nextPhase;
        const double loopSamples = period + phase / omega;
        if (!(loopSamples > 0.0))
            break;
        const double nextSigma = clamp(-protocodus::dsp::math::Log(mag) / loopSamples, 0.0, maxSigma);
        if (protocodus::dsp::math::Abs(nextSigma - sigma) < 1e-11)
        {
            sigma = nextSigma;
            break;
        }
        sigma = nextSigma;
    }
    return clamp(-phase / omega, -2.0 * static_cast<double>(last), 0.0);
}

void StratString::updateDamperTuning() noexcept
{
    const double w0 = 2.0 * pi * fundamental / sampleRate;
    const double nextDelay = damperPhaseDelay(w0);
    if (nextDelay == damperDelay)
        return;
    damperDelay = nextDelay;
    const double total = clamp(baseLoopDelay - damperDelay,
                               8.0, 2.0 * (railSize - 2 * leftOffset - 8));
    const double half = 0.5 * total;
    const int halfWhole = static_cast<int>(half);
    if (!isDriven() && historySquares <= 1e-15)
    {
        if (halfWhole < leftLength)
            clearLeft(halfWhole, leftLength + 3);
        else if (halfWhole > leftLength)
            clearLeft(leftLength, halfWhole + 3);
        const double oldRead = loopDelay - leftLength;
        const double newRead = total - halfWhole;
        if (newRead > oldRead)
            clearRight(static_cast<int>(oldRead) + 5,
                       static_cast<int>(newRead) + 5);
        leftLength = leftTarget = halfWhole;
        loopDelay = loopDelayTarget = total;
        loopDelayStep = 0.0;
        rampRemaining = 0;
        setTaps(tapMetres);
        placeDampers();
        tunedLeftLength = leftLength;
        return;
    }
    const double split = total - leftLength;
    if (math::Abs(split - half) > 0.1 * half + 2.0)
        leftTarget = halfWhole;
    loopDelayTarget = total;
    rampRemaining = rampSamples;
    loopDelayStep = (loopDelayTarget - loopDelay) / rampSamples;
    setTaps(tapMetres);
    placeDampers();
    tunedLeftLength = leftLength == leftTarget ? leftLength : -1;
}

void StratString::placeDampers() noexcept
{
    placeDampers(lastUsablePosition());
}

void StratString::placeDampers(double lastUsable) noexcept
{
    if (!tuned || spec == nullptr || characteristicImpedance <= 0.0)
        return;
    const double z = characteristicImpedance;
    const double usable = lastUsable < 1.0 ? 1.0 : lastUsable;
    for (Damper& d : dampers)
    {
        // A finite contact can replace a fractional harmonic touch. Its
        // new width must not inherit the old point's interpolation weight.
        d.next = 0.0f;
        const double at = clamp(positionSamples(d.metres), 1.0, usable);
        const int last = static_cast<int>(usable);
        d.count = math::Clamp(static_cast<int>(math::Lround(positionSamples(d.width))), 1, last);
        if (d.count > 1)
        {
            // A contact: its resistance shared among the points it covers.
            d.position = math::Clamp(static_cast<int>(math::Lround(at - 0.5 * (d.count - 1))), 1,
                                    last - d.count + 1);
            double r = d.resistance / (z * d.count);
            // Near the saddle a light contact takes each mode's energy as
            // sin^2 kx under it, so where its sample points fall matters as
            // it does for a point (below): a 15 mm palm is two samples of a
            // high E at 48 kHz, and rounding the pair placed it 2 mm farther
            // out, damping 18% more than on the other strings. Weighting the
            // points to the span they stand for, at the second partial,
            // takes that out; a firm contact depends little on it.
            const double kd = 2.0 * pi * 2.0 * fundamental / sampleRate;
            const double span = positionSamples(d.width), from = at - 0.5 * span;
            if (kd * math::Max(from + span, static_cast<double>(d.position + d.count - 1))
                < 0.5 * pi)
            {
                const double spread = 0.5 - (math::Sin(2.0 * kd * (from + span))
                                             - math::Sin(2.0 * kd * from)) / (4.0 * kd * span);
                double sampled = 0.0;
                for (int i = 0; i < d.count; ++i)
                {
                    const double v = math::Sin(kd * (d.position + i));
                    sampled += v * v / d.count;
                }
                r *= sampled > 0.0 ? spread / sampled : 1.0;
            }
            d.targetAbsorption = static_cast<float>(r / (2.0 + r));
            if (d.absorptionRamp == 0)
                d.absorption = d.targetAbsorption;
            continue;
        }
        d.position = static_cast<int>(math::Lround(at));
        // On its sample point the dashpot gets the resistance that loses as
        // much each period at the second partial as R would at its true
        // place. A palm 20 mm from the saddle is two samples along a high E at
        // 48 kHz, and rounding alone moves it 2 mm and changes what a light
        // palm damps by a fifth. Near the saddle the dashpot and the short
        // stretch behind it (a spring, Z cot kd) load the string in parallel,
        // and a wave keeps |(Z - ZL) / (Z + ZL)|^2 of its energy. A dashpot
        // lighter than that stretch is stiff loses as R (kd)^2, so the
        // correction holds at every partial; a heavier one depends far less on
        // where it is and is left as it is, on its sample point: shared between
        // two it pulls less the nearer it sits to halfway, and the full palm
        // on the high E at fret 5 took 345 to 539 dB/s off its fundamental at
        // 44.1 to 192 kHz, where on the point it takes 447 to 486 (the
        // recorded heaviest mutes 405 and 490). Beyond a quarter of the
        // string the stretch is no spring, and a sample is a small share of
        // the distance.
        double r = d.resistance / z;
        const double kd = 2.0 * pi * 2.0 * fundamental / sampleRate;
        const double spring = 1.0 / math::Tan(kd * at), rounded = 1.0 / math::Tan(kd * d.position);
        const bool nearSaddle = kd * math::Max(at, static_cast<double>(d.position)) < 0.5 * pi;
        if (r > 0.0 && nearSaddle && r * r < 1.0 + spring * spring)
        {
            // loss r'^2 + (2 loss - 4) r' + loss (1 + rounded^2) = 0, its
            // lighter root; past the most a dashpot there can absorb, that.
            const double loss = 4.0 * r / ((1.0 + r) * (1.0 + r) + spring * spring);
            const double b = 4.0 - 2.0 * loss;
            const double disc = b * b - 4.0 * loss * loss * (1.0 + rounded * rounded);
            r = disc <= 0.0 ? math::Sqrt(1.0 + rounded * rounded)
                            : (b - math::Sqrt(disc)) / (2.0 * loss);
        }
        else if (!nearSaddle)
        {
            // Further along it sits between two samples. A harmonic touch
            // has to: rounded to a sample, the finger misses the node by up to
            // half of one, its two sides turn back into the fundamental when
            // it lifts, and how much (5 dB between neighbours, high E fret 9
            // at 48 kHz) follows that rounding.
            d.position = static_cast<int>(at);
            d.next = static_cast<float>(at - d.position);
        }
        // A collocated fractional contact reads with weights w and applies
        // its force with the same weights. If p = w dot (r + l), injecting
        // -w F/(2Z) changes the contact's midpoint velocity to
        // p - (w dot w) F/(2Z). Solving F = R v gives
        // F/(2Z) = [r / (2 + r (w dot w))] p, r = R/Z. This is passive
        // and reduces to the ordinary point scatter on a sample. Dividing
        // the integer-point absorption by w dot w instead doubles the
        // effective R halfway between samples, so the same finger damps
        // adjacent notes differently merely because the grid moves.
        const double near = 1.0 - static_cast<double>(d.next);
        const double share = near * near + static_cast<double>(d.next) * d.next;
        d.targetAbsorption = r > 0.0 ? static_cast<float>(r / (2.0 + r * share)) : 0.0f;
        if (d.absorptionRamp == 0)
            d.absorption = d.targetAbsorption;
    }
}

void StratString::measureStretch() noexcept
{
    stretchCountdown = controlPeriod - 1;
    // Each sample of each rail holds Z v^2 / rate of the string's energy,
    // and one period of what arrived at the bridge is all of it; the
    // arrivals stay behind the bridge on the left rail, untouched since.
    // (Summing the two rails instead misses what is inside the fret end's
    // filters, dips once a period, and the loop, shortened in step, pumps the
    // string louder.) The rails also hold the deflection the pick's held
    // force sets up, which the force's DC blocker lets go over some 0.1 s:
    // standing still, it arrives as a constant, the history's mean, and is no
    // part of the swing. Counted, it would start a hard pick sharper by half
    // again and more.
    const int period = math::Min(static_cast<int>(math::Lround(sampleRate / fundamental - stretch)),
                                railSize - leftLength - 2 * leftOffset);
    const auto arrival = [this](const Plane& plane, int age) {
        return static_cast<double>(
            plane.left[static_cast<size_t>((write + leftOffset - age) & railMask)]);
    };
    if (recountCountdown-- == 0)
    {
        // Now and then from scratch, so the sums' rounding cannot build up.
        recountCountdown = 63;
        poles.historySum = top.historySum = historySquares = 0.0;
        historyLength = 0;
    }
    for (; historyLength < period; ++historyLength)
    {
        const double v = arrival(poles, historyLength + 1);
        poles.historySum += v;
        top.historySum += arrival(top, historyLength + 1);
        historySquares += v * v;
    }
    for (; historyLength > period; --historyLength)
    {
        const double v = arrival(poles, historyLength);
        poles.historySum -= v;
        top.historySum -= arrival(top, historyLength);
        historySquares -= v * v;
    }
    const double energy = characteristicImpedance / sampleRate
        * math::Max(0.0, historySquares - poles.historySum * poles.historySum / period);
    // A semitone at most, far past any pick: the loop must stay inside its rails.
    const double target = math::Min(stretchSamplesPerJoule * energy, 0.06 * sampleRate / fundamental);
    if (math::Abs(target - stretch) < 1e-12)
    {
        stretch = target;
        stretchStep = 0.0;
    }
    else
    {
        stretchStep = (target - stretch) / controlPeriod;
    }
}

void StratString::clearLeft(int fromPosition, int toPosition) noexcept
{
    for (Plane* plane : {&poles, &top})
        for (int s = fromPosition + 1; s <= toPosition; ++s)
            plane->left[static_cast<size_t>((write + leftOffset + s) & railMask)] = 0.0f;
}

void StratString::clearRight(int fromPosition, int toPosition) noexcept
{
    for (Plane* plane : {&poles, &top})
        for (int s = fromPosition + 1; s <= toPosition; ++s)
            plane->right[static_cast<size_t>((write - s) & railMask)] = 0.0f;
}

void StratString::bakePickArrest() noexcept
{
    if (arrestGain == 1.0f)
    {
        pickArrestLength = pickArrestRemaining = 0;
        return;
    }
    const float g = arrestGain;
    const int minL = -historyLength - 4;
    const int maxL = math::Max(leftLength, leftTarget) + 4;
    const int maxR = static_cast<int>(math::Ceil(math::Max(loopDelay, loopDelayTarget))) + 8;
    for (Plane* plane : {&poles, &top})
    {
        for (int s = minL; s <= maxL; ++s)
            plane->left[static_cast<size_t>((write + leftOffset + s) & railMask)] *= g;
        for (int s = 0; s <= maxR; ++s)
            plane->right[static_cast<size_t>((write - s) & railMask)] *= g;
        plane->lossInput *= g;
        plane->lossState *= g;
        plane->wrapState *= g;
        for (float& st : plane->allpassState)
            st *= g;
        plane->dcMean *= g;
        plane->historySum *= static_cast<double>(g);
    }
    historySquares *= static_cast<double>(g) * g;
    for (float& x : injected)
        x *= g;
    blockedForce *= static_cast<double>(g);
    topBlockedForce *= static_cast<double>(g);
    arrestGain = 1.0f;
    pickArrestLength = pickArrestRemaining = 0;
}

void StratString::pluck(double forceNewtons, double metresFromBridge,
                        double releaseSeconds, double strokeMetresPerSecond,
                        bool opposedPlanes, double heldShare,
                        double contactStiffnessNewtonsPerMetre,
                        double wrapScrapeScale, double strokeSeed,
                        double pickTransient, double pickJitter) noexcept
{
    if (!tuned || spec == nullptr)
        return;
    if (openJoinPending)
        finishOpenJoin();
    if (arrestGain != 1.0f)
        bakePickArrest();
    activeContactStiffness = contactStiffnessNewtonsPerMetre > 0.0
        ? contactStiffnessNewtonsPerMetre
        : contactStiffness;
    activeWrapScrape = wrapScrapeScale > 0.0 ? wrapScrapeScale : 0.0;
    pickTransientDepth = sanitizeClamped(pickTransient, 0.0, 2.5, 0.0);
    const double jitter = sanitizeClamped(pickJitter, 0.0, 1.0, 0.0);
    pickHpX1 = 0.0f;
    pickHpY1 = 0.0f;
    pickHpY2 = 0.0f;
    const auto mixSeed = [](std::uint32_t st) noexcept {
        st ^= st >> 16;
        st *= 0x85EBCA6Bu;
        st ^= st >> 13;
        st *= 0xC2B2AE35u;
        st ^= st >> 16;
        return st != 0u ? st : 0x6D2B79F5u;
    };
    const std::uint32_t stringSalt = static_cast<std::uint32_t>(stringIdx + 1) * 0x9E3779B9u;
    pickBaseNoiseState = mixSeed(stringSalt ^ 0xA511E9B3u);
    if (isFinite(strokeSeed) && strokeSeed != 0.0 && jitter > 0.0)
    {
        const double absSeed = math::Abs(strokeSeed);
        constexpr double modBase = 4294967295.0;
        const double reduced = absSeed < modBase * 4503599627370496.0
            ? math::Clamp(absSeed - math::Floor(absSeed / modBase) * modBase, 0.0, modBase)
            : 0.0;
        const std::uint64_t mixed = static_cast<std::uint64_t>(reduced) * 104729ull;
        std::uint32_t st = mixSeed(static_cast<std::uint32_t>(mixed & 0xFFFFFFFFull) ^ stringSalt);
        auto nextUnit = [&]() {
            st ^= st << 13;
            st ^= st >> 17;
            st ^= st << 5;
            return static_cast<double>(st & 0xFFFFFFu) / 16777216.0;
        };
        pickScrapeJitter = 1.0 + 0.18 * jitter * (2.0 * nextUnit() - 1.0);
        pickClickJitter = 1.0 + 0.20 * jitter * (2.0 * nextUnit() - 1.0);
        pickStrokeNoiseState = st != 0u ? st : 0x6D2B79F5u;
        pickNoiseBlend = static_cast<float>(jitter);
    }
    else
    {
        pickStrokeNoiseState = 0u;
        pickNoiseBlend = 0.0f;
        pickScrapeJitter = 1.0;
        pickClickJitter = 1.0;
    }
    // A release or a contact still running completes first; re-centre the
    // reference on forceEnd so heldShare offsets do not accumulate across
    // strokes while keeping (force - forceHeld) continuous.
    pendingTopForce += topDrive * (forceEnd - force);
    forceHeld -= forceEnd;
    force = forceEnd = 0.0;
    topDrive = opposedPlanes ? -1.0f : 1.0f;
    // The stretch is measured on a grid counted from the latest pluck, so a
    // string played again after silence sounds as a new one does.
    stretchCountdown = recountCountdown = 0;
    pickArrestLength = pickArrestRemaining = 0;
    arrestGain = 1.0f;
    stickRemaining = 0;
    pickMetres = metresFromBridge;
    pick = tapAt(clamp(positionSamples(pickMetres), 1.0, lastUsablePosition()));
    updatePickOverlaps();
    if (strokeMetresPerSecond > 0.0 && forceNewtons != 0.0)
    {
        const double priorRms = historyLength > 0
            ? math::Sqrt(math::Max(0.0, historySquares) / static_cast<double>(historyLength))
            : 0.0;
        const double strokeVel = math::Abs(forceNewtons) / (2.0 * characteristicImpedance);
        if (priorRms > 0.08 * strokeVel)
        {
            pickArrestLength = math::Max(1, static_cast<int>(math::Lround(0.0015 * sampleRate)));
            pickArrestRemaining = pickArrestLength;
        }
        // At most 30 ms, should the string run from the pick.
        stickRemaining = static_cast<int>(0.030 * sampleRate) + 1;
        // The held share is a deflected rest, kept as the stroke without a
        // push keeps its whole force: nothing is sent for it now, and the
        // release lets it go with the rest.
        contact = heldShare * forceNewtons;
        stickSpeed = forceNewtons > 0.0 ? strokeMetresPerSecond : -strokeMetresPerSecond;
        stickLimit = forceNewtons;
        stickBase = force - contact;
        stickRelease = releaseSeconds;
        forceStart = forceEnd = force;
        releasePosition = releaseLength = 0;
        return;
    }
    // Held at the force from the start: relative to that deflected rest the
    // release is a step of -F, which a point on a string meets with
    // impedance 2Z, sending -F / 2Z both ways.
    stickRelease = 0.0;
    startRelease(force, force - forceNewtons, releaseSeconds);
}

double StratString::restingDeflection(double forceNewtons, double atMetres) const noexcept
{
    // A taut string under a point force stands as two straight lines from
    // its ends, y(x) = F x (L - p) / (T L) on the bridge side of the force
    // at p and F p (L - x) / (T L) beyond it.
    const double speaking = fretMetres(fret);
    const double near = math::Min(pickMetres, atMetres);
    const double far = math::Min(math::Max(pickMetres, atMetres), speaking);
    const double tensionNow = characteristicImpedance / samplesPerMetre * sampleRate;
    return forceNewtons * near * (speaking - far) / (tensionNow * speaking);
}

void StratString::startRelease(double from, double to, double seconds) noexcept
{
    forceStart = from;
    forceEnd = to;
    const double samples = seconds * sampleRate;
    releaseLength = samples > 1.0 ? static_cast<int>(math::Ceil(samples)) : 1;
    releaseRate = samples > 1.0 ? 1.0 / samples : 1.0;
    releasePosition = 0;
}

void StratString::rub(double metresFromBridge, double speed, double newtons) noexcept
{
    if (!tuned || spec == nullptr)
        return;
    if (speed == 0.0 && !isRubbing())
        return;
    if (speed != 0.0)
    {
        if (!fingerActive || rubSpeed == 0.0f)
        {
            fingerMetres = metresFromBridge;
            fingerTap = tapAt(clamp(positionSamples(fingerMetres), 1.0, lastUsablePosition()));
        }
        else if (math::Abs(metresFromBridge - fingerMetres) * samplesPerMetre >= 0.5)
        {
            fingerMetres = metresFromBridge;
            fingerTap = tapAt(clamp(positionSamples(fingerMetres), 1.0, lastUsablePosition()));
        }
    }
    rubTarget = static_cast<float>(math::Abs(speed));
    rubNewtons = static_cast<float>(newtons);
    rubRemaining = rampSamples;
    rubStep = (rubTarget - rubSpeed) / static_cast<float>(rampSamples);
    fingerActive = true;
}

void StratString::press(double depthMetres, double seconds, double landingScale) noexcept
{
    pressDepth = depthMetres;
    // Up to twice the rigid stroke's speed the path still runs one way,
    // starting slower and landing faster: a finger driven into the fret.
    pressLanding = math::Min(landingShare * landingScale, 2.0);
    pressPosition = 0;
    pressLength = math::Max(1, static_cast<int>(math::Ceil(seconds * sampleRate)));
}

float StratString::fingerForce() noexcept
{
    float f = 0.0f;
    if (rubRemaining > 0)
    {
        rubSpeed += rubStep;
        if (--rubRemaining == 0)
            rubSpeed = rubTarget;
    }
    if (rubSpeed > 0.0f)
        f += rubbing();
    else
    {
        rubSpeed = rubTarget = 0.0f;
        rubLp1.Reset();
        rubLp2.Reset();
    }
    fingerActive = rubSpeed > 0.0f;
    return f;
}

float StratString::rubbing() noexcept
{
    // The flesh rides over each wrap in turn: the force toward the poles
    // dips into the groove and rises on the next wrap, a ramp per wrap that
    // ends at each crest (band-limited, so its top does not fold back), and
    // grows with speed as the flesh has less time to settle into the
    // grooves. Every string, plain or wound, adds the skin's own roughness,
    // shaped by a two-stage skin-contact low-pass so slides sound warm and tactile.
    const float speed = rubSpeed;
    float f = 0.0f;
    if (spec->wrapMetres > 0.0)
    {
        const double increment = speed / (spec->wrapMetres * sampleRate);
        rubPhase += increment;
        if (rubPhase >= 1.0)
            rubPhase -= scalarFloor(rubPhase);
        double saw = 2.0 * rubPhase - 1.0;
        // polyBLEP at the crest.
        const double dt = increment < 0.5 ? increment : 0.5;
        if (dt > 0.0)
            saw -= protocodus::dsp::oscillators::PolyBlep<double>(rubPhase, dt);
        const double sawTerm = ridgeDepth * speed / (speed + ridgeSpeed) * saw;
        if (increment > 0.35)
        {
            const double nyquistFade = increment >= 0.49 ? 0.0 : (0.49 - increment) / 0.14;
            f += static_cast<float>(nyquistFade * sawTerm);
        }
        else
            f += static_cast<float>(sawTerm);
    }
    // The roughness on its own clock (roughClockRate): rubRough is its draw
    // at or before now, rubRoughNext the one after.
    roughClock += roughStep;
    while (roughClock >= 1.0)
    {
        roughClock -= 1.0;
        rubRough = rubRoughNext;
        rubRoughNext = nextRough(rubRoughNext);
    }
    const float rough = rubRough + static_cast<float>(roughClock) * (rubRoughNext - rubRough);
    f += roughness * speed / (speed + ridgeSpeed) * rough;
    const double shaped = rubLp2.Low(rubLp1.Low(static_cast<double>(f)));
    return rubNewtons * static_cast<float>(shaped);
}

float StratString::nextRough(float last) noexcept
{
    rubNoise ^= rubNoise << 13;
    rubNoise ^= rubNoise >> 17;
    rubNoise ^= rubNoise << 5;
    const float white = static_cast<float>(static_cast<std::int32_t>(rubNoise)) * (1.0f / 2147483648.0f);
    return last + roughPole * (white - last);
}

float StratString::readRight(const Plane& plane, const Tap& tap) const noexcept
{
    const int index = (write - tap.base) & railMask;
    if (index >= 3)
    {
        const float* r = plane.right.data() + index;
        return tap.weight[0] * r[0] + tap.weight[1] * r[-1]
             + tap.weight[2] * r[-2] + tap.weight[3] * r[-3];
    }
    return tap.weight[0] * plane.right[static_cast<size_t>(index)]
         + tap.weight[1] * plane.right[static_cast<size_t>((index - 1) & railMask)]
         + tap.weight[2] * plane.right[static_cast<size_t>((index - 2) & railMask)]
         + tap.weight[3] * plane.right[static_cast<size_t>((index - 3) & railMask)];
}

float StratString::readRight(const Plane& plane, const LoopTap& tap) const noexcept
{
    const int index = (write - tap.base) & railMask;
    if (index >= 7)
    {
        const float* r = plane.right.data() + index;
        const float* w = tap.weight;
        return ((((((w[0] * r[0] + w[1] * r[-1]) + w[2] * r[-2]) + w[3] * r[-3])
                  + w[4] * r[-4]) + w[5] * r[-5]) + w[6] * r[-6]) + w[7] * r[-7];
    }
    const float* w = tap.weight;
    const float* r = plane.right.data();
    return ((((((w[0] * r[static_cast<size_t>(index)]
               + w[1] * r[static_cast<size_t>((index - 1) & railMask)])
              + w[2] * r[static_cast<size_t>((index - 2) & railMask)])
             + w[3] * r[static_cast<size_t>((index - 3) & railMask)])
            + w[4] * r[static_cast<size_t>((index - 4) & railMask)])
           + w[5] * r[static_cast<size_t>((index - 5) & railMask)])
          + w[6] * r[static_cast<size_t>((index - 6) & railMask)])
         + w[7] * r[static_cast<size_t>((index - 7) & railMask)];
}

ELECTRY_FORCE_INLINE void StratString::readRightPair(const LoopTap& polesTap, const LoopTap& topTap,
                                                       float& polesOut, float& topOut) const noexcept
{
    const int ip = (write - polesTap.base) & railMask;
    const int it = (write - topTap.base) & railMask;
    const float* pw = polesTap.weight;
    const float* tw = topTap.weight;
    if (ip >= 7 && it >= 7)
    {
        const float* pr = poles.right.data() + ip;
        const float* tr = top.right.data() + it;
        Float2 acc = Float2::Of(pw[1], tw[1]) * Float2::Of(pr[-1], tr[-1]);
        acc = math::MulAdd(acc, Float2::Of(pw[0], tw[0]), Float2::Of(pr[0], tr[0]));
#if defined(__clang__)
#pragma unroll
#endif
        for (int k = 2; k < 8; ++k)
            acc = math::MulAdd(acc, Float2::Of(pw[k], tw[k]), Float2::Of(pr[-k], tr[-k]));
        polesOut = acc[0];
        topOut = acc[1];
        return;
    }
    const float* pr = poles.right.data();
    const float* tr = top.right.data();
    Float2 acc = Float2::Of(pw[1], tw[1]) * Float2::Of(pr[static_cast<size_t>((ip - 1) & railMask)],
                                                      tr[static_cast<size_t>((it - 1) & railMask)]);
    acc = math::MulAdd(acc, Float2::Of(pw[0], tw[0]),
                       Float2::Of(pr[static_cast<size_t>(ip)], tr[static_cast<size_t>(it)]));
#if defined(__clang__)
#pragma unroll
#endif
    for (int k = 2; k < 8; ++k)
    {
        acc = math::MulAdd(
            acc,
            Float2::Of(pw[k], tw[k]),
            Float2::Of(pr[static_cast<size_t>((ip - k) & railMask)],
                       tr[static_cast<size_t>((it - k) & railMask)]));
    }
    polesOut = acc[0];
    topOut = acc[1];
}

float StratString::readLeft(const Plane& plane, const Tap& tap) const noexcept
{
    const int index = (write + leftOffset + tap.base) & railMask;
    if (index <= railMask - 3)
    {
        const float* l = plane.left.data() + index;
        return tap.weight[0] * l[0] + tap.weight[1] * l[1]
             + tap.weight[2] * l[2] + tap.weight[3] * l[3];
    }
    return tap.weight[0] * plane.left[static_cast<size_t>(index)]
         + tap.weight[1] * plane.left[static_cast<size_t>((index + 1) & railMask)]
         + tap.weight[2] * plane.left[static_cast<size_t>((index + 2) & railMask)]
         + tap.weight[3] * plane.left[static_cast<size_t>((index + 3) & railMask)];
}

double StratString::neckPhaseDelay(double omega) const noexcept
{
    // The fret's reflection (1 - ZY) / (1 + ZY), inverted, with Y each mode's
    // analog admittance at the frequency its bilinear transform maps omega to.
    double zyRe = 0.0, zyIm = 0.0;
    for (const NeckMode& mode : neckModes)
    {
        const double w = 2.0 * pi * mode.hz;
        const double c = w / math::Tan(w / (2.0 * sampleRate));
        const double bandwidth = w / mode.q;
        const double at = c * math::Tan(0.5 * omega);
        // Y = G b j at / (w^2 - at^2 + j b at)
        const double re = w * w - at * at, im = bandwidth * at;
        const double scale = characteristicImpedance * mode.conductance * bandwidth * at / (re * re + im * im);
        zyRe += scale * im;
        zyIm += scale * re;
    }
    const double phase = math::Atan2(-zyIm, 1.0 - zyRe) - math::Atan2(zyIm, 1.0 + zyRe);
    return -phase / omega;
}

ELECTRY_FORCE_INLINE void StratString::readPickupPair(const LoopTap& tap, float& towardPoles,
                                                        float& alongTop) const noexcept
{
    // Both polarizations use the same spatial tap and rail cursor. Process both
    // planes in Float2 so each lane keeps the exact scalar operation order.
    const int r = (write - tap.base) & railMask;
    const int l = (write + leftOffset + tap.base) & railMask;
    const float* const w = tap.weight;
    const Float2 w0 = Float2::Splat(w[0]);
    const Float2 w1 = Float2::Splat(w[1]);
    const Float2 w2 = Float2::Splat(w[2]);
    const Float2 w3 = Float2::Splat(w[3]);
    const Float2 w4 = Float2::Splat(w[4]);
    const Float2 w5 = Float2::Splat(w[5]);
    const Float2 w6 = Float2::Splat(w[6]);
    const Float2 w7 = Float2::Splat(w[7]);
    if (r >= 7 && l <= railMask - 7)
    {
        const float* const pr = poles.right.data() + r;
        const float* const pl = poles.left.data() + l;
        const float* const tr = top.right.data() + r;
        const float* const tl = top.left.data() + l;
        const Float2 rightSum
            = w0 * Float2::Of(pr[0], tr[0]) + w1 * Float2::Of(pr[-1], tr[-1])
            + w2 * Float2::Of(pr[-2], tr[-2]) + w3 * Float2::Of(pr[-3], tr[-3])
            + w4 * Float2::Of(pr[-4], tr[-4]) + w5 * Float2::Of(pr[-5], tr[-5])
            + w6 * Float2::Of(pr[-6], tr[-6]) + w7 * Float2::Of(pr[-7], tr[-7]);
        const Float2 leftSum
            = w0 * Float2::Of(pl[0], tl[0]) + w1 * Float2::Of(pl[1], tl[1])
            + w2 * Float2::Of(pl[2], tl[2]) + w3 * Float2::Of(pl[3], tl[3])
            + w4 * Float2::Of(pl[4], tl[4]) + w5 * Float2::Of(pl[5], tl[5])
            + w6 * Float2::Of(pl[6], tl[6]) + w7 * Float2::Of(pl[7], tl[7]);
        const Float2 total = rightSum + leftSum;
        towardPoles = total[0];
        alongTop = total[1];
        return;
    }
    const size_t r0 = static_cast<size_t>(r), r1 = static_cast<size_t>((r - 1) & railMask),
                 r2 = static_cast<size_t>((r - 2) & railMask), r3 = static_cast<size_t>((r - 3) & railMask),
                 r4 = static_cast<size_t>((r - 4) & railMask), r5 = static_cast<size_t>((r - 5) & railMask),
                 r6 = static_cast<size_t>((r - 6) & railMask), r7 = static_cast<size_t>((r - 7) & railMask);
    const size_t l0 = static_cast<size_t>(l), l1 = static_cast<size_t>((l + 1) & railMask),
                 l2 = static_cast<size_t>((l + 2) & railMask), l3 = static_cast<size_t>((l + 3) & railMask),
                 l4 = static_cast<size_t>((l + 4) & railMask), l5 = static_cast<size_t>((l + 5) & railMask),
                 l6 = static_cast<size_t>((l + 6) & railMask), l7 = static_cast<size_t>((l + 7) & railMask);
    const Float2 rightSum
        = w0 * Float2::Of(poles.right[r0], top.right[r0])
        + w1 * Float2::Of(poles.right[r1], top.right[r1])
        + w2 * Float2::Of(poles.right[r2], top.right[r2])
        + w3 * Float2::Of(poles.right[r3], top.right[r3])
        + w4 * Float2::Of(poles.right[r4], top.right[r4])
        + w5 * Float2::Of(poles.right[r5], top.right[r5])
        + w6 * Float2::Of(poles.right[r6], top.right[r6])
        + w7 * Float2::Of(poles.right[r7], top.right[r7]);
    const Float2 leftSum
        = w0 * Float2::Of(poles.left[l0], top.left[l0])
        + w1 * Float2::Of(poles.left[l1], top.left[l1])
        + w2 * Float2::Of(poles.left[l2], top.left[l2])
        + w3 * Float2::Of(poles.left[l3], top.left[l3])
        + w4 * Float2::Of(poles.left[l4], top.left[l4])
        + w5 * Float2::Of(poles.left[l5], top.left[l5])
        + w6 * Float2::Of(poles.left[l6], top.left[l6])
        + w7 * Float2::Of(poles.left[l7], top.left[l7]);
    const Float2 total = rightSum + leftSum;
    towardPoles = total[0];
    alongTop = total[1];
}

void StratString::leaveFret(Plane& plane, float reflected) noexcept
{
    plane.left[static_cast<size_t>((write + leftOffset + leftLength) & railMask)] = reflected;
    if (skipped >= 0)
        plane.left[static_cast<size_t>((write + leftOffset + skipped) & railMask)] = reflected;
}

#if defined(__GNUC__) || defined(__clang__)
__attribute__((always_inline))
#endif
inline void StratString::inject(Plane& plane, const Tap& at, float v) noexcept
{
    const int r = (write - at.base) & railMask;
    const int l = (write + leftOffset + at.base) & railMask;
    if (r >= 3 && l <= railMask - 3)
    {
        // The usual case: both spans lie inside their rails, so the masked
        // indices below are the same four contiguous slots.
        float* const pr = plane.right.data() + r;
        float* const pl = plane.left.data() + l;
        for (int j = 0; j < 4; ++j)
        {
            pr[-j] += at.weight[j] * v;
            pl[j] += at.weight[j] * v;
        }
        return;
    }
    for (int j = 0; j < 4; ++j)
    {
        plane.right[static_cast<size_t>((r - j) & railMask)] += at.weight[j] * v;
        plane.left[static_cast<size_t>((l + j) & railMask)] += at.weight[j] * v;
    }
}

namespace
{
// A contact's span on one plane, the right rail read backwards from its last
// slot against the left read forwards. Each point stands alone, with no
// reduction, so the compiler may run them in vector lanes and every float
// stays bit-identical; the rails are separate arrays, which the restrict
// parameters tell it.
void dampSpanPair(float* __restrict polesRight, float* __restrict polesLeft,
                  float* __restrict topRight, float* __restrict topLeft,
                  int count, float absorption) noexcept
{
    const int last = count - 1;
    const Float2 absV = Float2::Splat(absorption);
    for (int i = 0; i < count; ++i)
    {
        const int rIdx = last - i;
        const Float2 r = Float2::Of(polesRight[rIdx], topRight[rIdx]);
        const Float2 l = Float2::Of(polesLeft[i], topLeft[i]);
        const Float2 v = absV * (r + l);
        polesRight[rIdx] -= v[0];
        topRight[rIdx] -= v[1];
        polesLeft[i] -= v[0];
        topLeft[i] -= v[1];
    }
}
} // namespace

void StratString::damp() noexcept
{
    // Both planes at once: they share every index, and their four rails are
    // separate arrays, so each plane's arithmetic is exactly what it would be
    // alone, in the same order, damper after damper.
    for (const Damper& d : dampers)
    {
        if (d.absorption == 0.0f)
            continue;
        if (d.next > 0.0f)
        {
            // What the dashpot reads and what it takes, shared alike, so a
            // mode with its node at the point loses nothing.
            const size_t r0 = static_cast<size_t>((write - d.position) & railMask);
            const size_t l0 = static_cast<size_t>((write + leftOffset + d.position) & railMask);
            const size_t r1 = static_cast<size_t>((write - d.position - 1) & railMask);
            const size_t l1 = static_cast<size_t>((write + leftOffset + d.position + 1) & railMask);
            const Float2 nearV = Float2::Splat(1.0f - d.next);
            const Float2 nextV = Float2::Splat(d.next);
            const Float2 absV = Float2::Splat(d.absorption);
            const Float2 r0v = Float2::Of(poles.right[r0], top.right[r0]);
            const Float2 l0v = Float2::Of(poles.left[l0], top.left[l0]);
            const Float2 r1v = Float2::Of(poles.right[r1], top.right[r1]);
            const Float2 l1v = Float2::Of(poles.left[l1], top.left[l1]);
            const Float2 v = absV * (nearV * (r0v + l0v) + nextV * (r1v + l1v));
            const Float2 dv0 = nearV * v;
            const Float2 dv1 = nextV * v;
            poles.right[r0] -= dv0[0];
            top.right[r0] -= dv0[1];
            poles.left[l0] -= dv0[0];
            top.left[l0] -= dv0[1];
            poles.right[r1] -= dv1[0];
            top.right[r1] -= dv1[1];
            poles.left[l1] -= dv1[0];
            top.left[l1] -= dv1[1];
            continue;
        }
        const int rStart = (write - d.position) & railMask;
        const int lStart = (write + leftOffset + d.position) & railMask;
        if (rStart >= d.count - 1 && lStart + d.count <= railSize)
        {
            const int low = rStart - (d.count - 1);
            dampSpanPair(poles.right.data() + low, poles.left.data() + lStart,
                         top.right.data() + low, top.left.data() + lStart,
                         d.count, d.absorption);
            continue;
        }
        for (Plane* plane : {&poles, &top})
            for (int k = d.position; k < d.position + d.count; ++k)
            {
                float& r = plane->right[static_cast<size_t>((write - k) & railMask)];
                float& l = plane->left[static_cast<size_t>((write + leftOffset + k) & railMask)];
                const float v = d.absorption * (r + l);
                r -= v;
                l -= v;
            }
    }
}

void StratNeck::prepare(double sampleRate) noexcept
{
    numeratorSum = 0.0f;
    for (size_t k = 0; k < modes.size(); ++k)
    {
        const StratString::NeckMode& mode = StratString::neckModes[k];
        const protocodus::dsp::filters::Biquad res = protocodus::dsp::filters::DesignResonator(
            mode.hz, mode.q, mode.conductance, sampleRate);
        modes[k].numerator = static_cast<float>(res.b0);
        modes[k].a1 = static_cast<float>(res.a1);
        modes[k].a2 = static_cast<float>(res.a2);
        numeratorSum += modes[k].numerator;
    }
    reset();
}

void StratNeck::reset() noexcept
{
    for (Mode& mode : modes)
        mode.velocity1 = mode.velocity2 = 0.0f;
    force1 = force2 = velocity1 = 0.0f;
}

float StratNeck::move(float push, float load) noexcept
{
    // The strings push on it with push - load v while it moves at v, the sum
    // of its modes'; each mode's direct term makes v answer the push it is
    // part of, so v is solved for here.
    float rest = 0.0f;
    for (const Mode& mode : modes)
        rest -= mode.numerator * force2 + mode.a1 * mode.velocity1 + mode.a2 * mode.velocity2;
    const float v = (numeratorSum * push + rest) / (1.0f + numeratorSum * load);
    const float force = push - load * v;
    for (Mode& mode : modes)
    {
        const float vk = mode.numerator * (force - force2) - mode.a1 * mode.velocity1 - mode.a2 * mode.velocity2;
        mode.velocity2 = mode.velocity1;
        mode.velocity1 = vk;
    }
    force2 = force1;
    force1 = force;
    velocity1 = v;
    return v;
}

void StratString::finishOpenJoin() noexcept
{
    openJoinPending = false;
    openJoinWaitRemaining = 0;
    openJoinFadeRemaining = 0;
    openJoinDrainRemaining = 0;
    lifted = false;
    fingerEnd = 0.0f;
    fretContact = 1.0f;
    fretContactStep = 0.0f;
    fretContactRamp = 0;
    for (Plane* plane : {&poles, &top})
    {
        plane->lossInput = plane->lossState = plane->wrapState = 0.0f;
        plane->allpassState.fill(0.0f);
        plane->historySum = 0.0;
        plane->dcMean = 0.0f;
    }
    historySquares = 0.0;
    historyLength = 0;
    stretch = stretchStep = 0.0;
    pickArrestLength = pickArrestRemaining = 0;
    arrestGain = 1.0f;
    setTuning(0.0, openJoinTension, false);
    clearLeft(0, leftLength + 3);
    clearRight(0, static_cast<int>(loopDelay - leftLength) + 5);
}

void StratString::process(std::array<float, tapCount>& towardPoles,
                          std::array<float, tapCount>& alongTop) noexcept
{
    const float z = static_cast<float>(characteristicImpedance);
    const float y = arrive();
    const float coupling = fretCoupling();
    leave(coupling > 0.0f ? ownNeck.move(2.0f * coupling * z * y, coupling * z) : 0.0f,
          towardPoles, alongTop);
}

float StratString::arrive() noexcept
{
    if (fretContactRamp > 0)
    {
        fretContact += fretContactStep;
        if (--fretContactRamp == 0)
            fretContact = lifted ? 0.0f : 1.0f;
    }
    float openJoinFade = 1.0f;
    if (openJoinPending)
    {
        if (openJoinWaitRemaining > 0)
        {
            if (dampers[1].targetAbsorption == 0.0f
                || (historyLength > 0 && historySquares <= 1e-10 * static_cast<double>(historyLength)))
                openJoinWaitRemaining = 0;
            else
                --openJoinWaitRemaining;
        }
        if (openJoinWaitRemaining == 0)
        {
            if (openJoinFadeRemaining > 0)
            {
                openJoinFade = static_cast<float>(openJoinFadeRemaining)
                             / static_cast<float>(openJoinFadeLength);
                --openJoinFadeRemaining;
            }
            else
                openJoinFade = 0.0f;
        }
    }
    activeNeckCoupling = openJoinPending ? 0.0f : fretContact;
    activeFretReflect = openJoinPending
        ? -openJoinFade * fingerEnd
        : -(fretContact + (1.0f - fretContact) * fingerEnd);

    // The window of arrivals at the bridge moves on a sample: one a sample
    // old is final, as nothing behind the bridge is written.
    const size_t newest = static_cast<size_t>((write + leftOffset - 1) & railMask);
    const size_t oldest = static_cast<size_t>((write + leftOffset - 1 - historyLength) & railMask);
    {
        const float in = poles.left[newest];
        const float out = poles.left[oldest];
        poles.historySum += static_cast<double>(in) - out;
        historySquares += static_cast<double>(in) * in - static_cast<double>(out) * out;
        top.historySum += static_cast<double>(top.left[newest]) - top.left[oldest];
    }

    // Bridge: a rigid saddle reflects the arriving wave inverted. Two
    // inversions around the loop leave a 0 Hz mode (+c on right, -c on left,
    // a static slope between fixed ends) untouched by a damper on r + l and
    // decaying only at the open fundamental's T60; low-passing the period mean
    // at 3.5 Hz and bleeding it at the saddle takes out that standing constant
    // without touching the partials.
    //
    // The loop meets the bleed once a period and sums it, so the slope falls
    // at the bleed times f0 a second against the low-pass's lagging mean: a
    // second-order loop. A fixed 0.25 a period rang at 2.7 Hz on the open
    // low E to 7.6 Hz at A4 (damping 0.5 to 0.2), and the coils,
    // reading the string's distance through the flux law, played that swing
    // on every note as a tremolo: the envelope strayed 0.4 to 1.1 dB from a
    // smooth decay over 60 to 600 ms, every partial together, where the Strat
    // recorded direct strays 0.04 to 0.12 (IDMT-SMT-Guitar dataset 1, neck
    // pickup: the open low E, D and high E, A3 on the G, A4 on the high E).
    // Scaled by the period, the bleed takes w / 4 a second on every note,
    // which damps the loop critically: the slope goes in about 0.1 s without
    // swinging back, and those notes stray 0.06 to 0.18 dB.
    const float meanBleed = (openJoinPending ? openJoinFade : 1.0f)
                          * dcBleed * static_cast<float>(historyLength);
    const float invLength = historyLength > 0 ? 1.0f / static_cast<float>(historyLength) : 0.0f;
    {
        const Float2 mean = Float2::Of(static_cast<float>(poles.historySum),
                                       static_cast<float>(top.historySum))
            * Float2::Splat(invLength);
        const Float2 dc = Float2::Of(poles.dcMean, top.dcMean);
        const Float2 nextDc = dc + Float2::Splat(dcPole) * (mean - dc);
        poles.dcMean = nextDc[0];
        top.dcMean = nextDc[1];
        const size_t rw = static_cast<size_t>(write & railMask);
        const size_t lw = static_cast<size_t>((write + leftOffset) & railMask);
        const Float2 refl = Float2::Of(-poles.left[lw], -top.left[lw])
            + Float2::Splat(meanBleed) * nextDc;
        poles.right[rw] = refl[0];
        top.right[rw] = refl[1];
    }

    // Fret end.
    if (rampRemaining > 0)
    {
        loopDelay += loopDelayStep;
        if (--rampRemaining == 0)
            loopDelay = loopDelayTarget;
    }
    skipped = -1;
    if (leftLength < leftTarget)
        skipped = leftLength++;
    else if (leftLength > leftTarget)
        --leftLength;
    if (stretchCountdown-- == 0)
        measureStretch();
    stretch += stretchStep;
    // Both planes share the string's tension, and so its stretch.
    const double readAt = loopDelay - stretch - leftLength;
    const double topAt = readAt - topShortfall + neckDelay;
    if (topAt != top.loopTapPosition && readAt != poles.loopTapPosition)
    {
        top.loopTapPosition = topAt;
        poles.loopTapPosition = readAt;
        loopTapPair(topAt, readAt, top.loopTap, poles.loopTap);
    }
    else
    {
        if (topAt != top.loopTapPosition)
        {
            top.loopTapPosition = topAt;
            top.loopTap = loopTapAt(topAt);
        }
        if (readAt != poles.loopTapPosition)
        {
            poles.loopTapPosition = readAt;
            poles.loopTap = loopTapAt(readAt);
        }
    }
    // Process top and poles loop filter + wrap + 4-stage allpass together in Float2.
    float polesAtFret = 0.0f;
    float topAtFret = 0.0f;
    readRightPair(poles.loopTap, top.loopTap, polesAtFret, topAtFret);
    const Float2 atFret = Float2::Of(polesAtFret, topAtFret);
    const Float2 lGain = Float2::Splat(lossGain);
    const Float2 lZero = Float2::Splat(lossZero);
    const Float2 lPole = Float2::Splat(lossPole);
    const Float2 lInput = Float2::Of(poles.lossInput, top.lossInput);
    Float2 lState = Float2::Of(poles.lossState, top.lossState);
    lState = lGain * (atFret + lZero * lInput) - lPole * lState;
    poles.lossState = lState[0];
    top.lossState = lState[1];
    poles.lossInput = atFret[0];
    top.lossInput = atFret[1];
    Float2 y = lState;
    if (wrapPole != 0.0f)
    {
        const Float2 wp = Float2::Splat(wrapPole);
        const Float2 oneMinusWp = Float2::Splat(1.0f - wrapPole);
        const Float2 wState = oneMinusWp * y + wp * Float2::Of(poles.wrapState, top.wrapState);
        poles.wrapState = wState[0];
        top.wrapState = wState[1];
        y = wState;
    }
    const Float2 a = Float2::Splat(allpassCoefficient);
    const Float2 s0 = Float2::Of(poles.allpassState[0], top.allpassState[0]);
    const Float2 s1 = Float2::Of(poles.allpassState[1], top.allpassState[1]);
    const Float2 s2 = Float2::Of(poles.allpassState[2], top.allpassState[2]);
    const Float2 s3 = Float2::Of(poles.allpassState[3], top.allpassState[3]);
    const Float2 w0 = y - a * s0; y = a * w0 + s0;
    const Float2 w1 = y - a * s1; y = a * w1 + s1;
    const Float2 w2 = y - a * s2; y = a * w2 + s2;
    const Float2 w3 = y - a * s3; y = a * w3 + s3;
    poles.allpassState[0] = w0[0];
    top.allpassState[0] = w0[1];
    poles.allpassState[1] = w1[0];
    top.allpassState[1] = w1[1];
    poles.allpassState[2] = w2[0];
    top.allpassState[2] = w2[1];
    poles.allpassState[3] = w3[0];
    top.allpassState[3] = w3[1];
    const float topArriving = y[1];
    leaveFret(top, activeFretReflect * topArriving);
    // A crown collision depends on local displacement and actual clearance,
    // not a travelling wave's velocity at the termination. In particular
    // there is no following crown above the guitar's last fret. Leave the
    // bare string symmetric until a positioned, passive contact is supplied.
    arrivingAtNeck = y[0];
    return arrestGain * arrivingAtNeck;
}

void StratString::leave(float neckVelocity, std::array<float, tapCount>& towardPoles,
                        std::array<float, tapCount>& alongTop, bool readMiddle) noexcept
{
    const double forceBefore = force;
    float fretMotion = 0.0f;
    if (pressPosition < pressLength)
    {
        // The string's end at the fret goes down with the finger and stops
        // on the fret at pressLanding of a quarter-cosine's full speed, the
        // fingertip's flesh having taken the rest: a blend of a stroke that
        // lands at full speed, sin(pi u / 2), and one that lands at rest,
        // sin(pi u), each covering the height h.
        ++pressPosition;
        const double u = static_cast<double>(pressPosition) / pressLength;
        fretMotion = static_cast<float>(
            pressDepth * 0.5 * pi * sampleRate / pressLength
            * (pressLanding * protocodus::dsp::math::Sin(0.5 * pi * u)
               + (1.0 - pressLanding) * protocodus::dsp::math::Sin(pi * u)));
    }
    const float scaledNeck = arrestGain != 1.0f && arrestGain > 0.0f
        ? neckVelocity / arrestGain
        : neckVelocity;
    leaveFret(poles, activeNeckCoupling * (scaledNeck + fretMotion) + activeFretReflect * arrivingAtNeck);

    if (pickArrestRemaining > 0)
    {
        --pickArrestRemaining;
        const double u = static_cast<double>(pickArrestLength - pickArrestRemaining)
                       / static_cast<double>(pickArrestLength);
        constexpr double targetGain = 0.25; // -12 dB smooth pick-contact arrest
        arrestGain = static_cast<float>(
            1.0 - (1.0 - targetGain) * (0.5 - 0.5 * protocodus::dsp::math::Cos(pi * u)));
    }
    else if (stickRemaining > 0)
    {
        // The pick pushes its point of the string at the stroke's speed less
        // what the arriving waves already give it. The pick's read spans its
        // own last three injections; take them out.
        const double arriving = readRight(poles, pick) + readLeft(poles, pick)
            - 2.0 * (pickOverlap[0] * injected[0] + pickOverlap[1] * injected[1]
                     + pickOverlap[2] * injected[2]);
        // The hand reaches the string through a spring, its grip and the
        // pick's bend: f' = k (v - arriving - f / 2Z), stepped by exact
        // exponential integration.
        // The string takes f less what the DC blocker below holds back, so
        // the spring is told how far the string really moved.
        const double g = activeContactStiffness / sampleRate;
        const double twoZ = 2.0 * characteristicImpedance;
        const double heldBack = forceHeld - blockCoefficient * blockedForce - stickBase;
        const double settled = twoZ * (stickSpeed - arriving) + heldBack;
        contact = settled + (contact - settled) * math::Exp(-g / twoZ);
        const double minContact = -stickBase;
        if ((contact - minContact) * stickLimit < 0.0)
            contact = minContact; // the string is moving ahead of the pick
        force = stickBase + contact;
        const bool slips = scalarAbs(contact) >= scalarAbs(stickLimit);
        if (slips || --stickRemaining == 0)
        {
            stickRemaining = 0;
            force = stickBase + (slips ? stickLimit : contact);
            startRelease(force, stickBase, stickRelease);
        }
    }
    else if (releasePosition < releaseLength)
    {
        // The bent tip lets go as a spring does from rest: its force falls
        // as the cosine of a quarter period and reaches nothing at full
        // speed, so the string leaves it at a corner, and that corner is
        // the attack's top octave. A Strat recorded direct (IDMT-SMT-Guitar
        // dataset 1, neck pickup, 78 notes, the first 50 ms, rendered at
        // 88.2 kHz) holds 2 to 5 kHz within 2.0 dB of this law and of a
        // raised cosine over the whole release alike, each with its own
        // fitted time (StratPerformer); the raised cosine, smooth at both
        // ends, then leaves 10 to 16 kHz 7 to 16 dB under the recording,
        // this one 1 to 6. Over 10 to 260 ms the recording's B and high E
        // hold 16 kHz 63 to 65 dB under their strongest band, this law 64
        // to 65, the raised cosine 79; the '62 reference and a clean
        // electric library hold 71 to 79.
        ++releasePosition;
        const double u = clamp(releasePosition * releaseRate, 0.0, 1.0);
        const bool finished = releasePosition >= releaseLength;
        constexpr double fleshBlend = 0.34;
        const double quarterCos = 1.0 - protocodus::dsp::math::Cos(0.5 * pi * u);
        const double raisedCos = 0.5 * (1.0 - protocodus::dsp::math::Cos(pi * u));
        double shape = (1.0 - fleshBlend) * quarterCos + fleshBlend * raisedCos;
        double stretchGain = 1.0;
        if (stickRelease > 0.0 && activeWrapScrape > 0.0)
        {
            // Keep the plectrum edge snap and wound wrap-ridge scrape in the
            // physical 2.5–5.5 kHz band with constant transient energy when
            // palm-bracing stretches a wound-string release past ~0.75 ms,
            // while staying proportional to u on unmuted and plain-string strokes.
            const double palmStretch = spec->wrapMetres > 0.0
                ? clamp((static_cast<double>(releaseLength) / sampleRate) / pickScrapeRefSeconds, 1.0, 3.5)
                : 1.0;
            const double clickEnd = clamp((0.50 / palmStretch) * pickClickJitter, 0.15, 0.70);
            stretchGain = protocodus::dsp::math::Sqrt(palmStretch);
            if (u < clickEnd)
            {
                const double uc = u / clickEnd;
                shape += activeWrapScrape * pickEdgeClickDepth * stretchGain
                    * protocodus::dsp::math::Sin(2.0 * pi * uc) * protocodus::dsp::math::Sin(pi * uc);
            }
            if (spec->wrapMetres > 0.0)
            {
                const double wraps = (pickBevelMetres / spec->wrapMetres) * palmStretch * pickScrapeJitter;
                shape += activeWrapScrape * pickWrapDepth * stretchGain
                    * protocodus::dsp::math::Sin(pi * u) * protocodus::dsp::math::Sin(2.0 * pi * wraps * u * u);
            }
            else
            {
                shape += activeWrapScrape * pickPlainScrapeDepth
                    * protocodus::dsp::math::Sin(pi * u)
                    * protocodus::dsp::math::Sin(2.0 * pi * 3.0 * pickScrapeJitter * u);
            }
        }
        if (stickRelease > 0.0 && activeWrapScrape > 0.0
            && pickTransientDepth > 0.0 && pickBaseNoiseState != 0u)
        {
            const auto nextWhite = [](std::uint32_t& st) noexcept {
                st ^= st << 13;
                st ^= st >> 17;
                st ^= st << 5;
                return static_cast<float>(static_cast<std::int32_t>(st))
                    * (1.0f / 2147483648.0f);
            };
            float white = nextWhite(pickBaseNoiseState);
            if (pickNoiseBlend > 0.0f && pickStrokeNoiseState != 0u)
                white = (1.0f - pickNoiseBlend) * white + pickNoiseBlend * nextWhite(pickStrokeNoiseState);
            // Window white noise before the two-stage 7 kHz 1-pole HPF (unity
            // Nyquist gain) and taper to zero at u == 1 so the combined
            // release shape stays clamped inside [0, 1.08] and lands cleanly on forceEnd.
            const double w = (u > 0.0 && u < 1.0) ? protocodus::dsp::math::Sin(pi * u) : 0.0;
            const float x = static_cast<float>(w * static_cast<double>(white));
            const float g = 0.5f * (1.0f + pickHpPole);
            const float y1 = g * (x - pickHpX1) + pickHpPole * pickHpY1;
            const float y2 = g * (y1 - pickHpY1) + pickHpPole * pickHpY2;
            pickHpX1 = x;
            pickHpY1 = y1;
            pickHpY2 = y2;
            const double capped = pickTopCap.Low(static_cast<double>(y2));
            const double endTaper = finished
                ? 0.0
                : (u > 0.85 ? protocodus::dsp::math::Cos(0.5 * pi * (u - 0.85) / 0.15) : 1.0);
            const double clickRipple = clamp(
                0.28 * activeWrapScrape * pickTransientDepth * stretchGain
                    * static_cast<double>(pickNoiseGain) * endTaper * capped,
                -0.25, 0.25);
            shape += clickRipple;
        }
        shape = finished ? 1.0 : clamp(shape, 0.0, 1.04);
        force = forceStart + (forceEnd - forceStart) * shape;
    }
    // One-pole DC blocker on the force.
    blockedForce = force - forceHeld + blockCoefficient * blockedForce;
    // Linearity of the blocker: sum each oriented stroke's force changes,
    // then filter them. Turning a new pick cannot reverse the old pick's
    // stored tail, especially when a soft repick follows a hard stroke.
    topBlockedForce = pendingTopForce + topDrive * (force - forceBefore)
        + blockCoefficient * topBlockedForce;
    pendingTopForce = 0.0;
    forceHeld = force;
    if (scalarAbs(blockedForce) < 1e-9)
        blockedForce = 0.0;
    if (scalarAbs(topBlockedForce) < 1e-9)
        topBlockedForce = 0.0;
    const float v = static_cast<float>(blockedForce / (2.0 * characteristicImpedance));
    const float topVelocity = static_cast<float>(topBlockedForce / (2.0 * characteristicImpedance));
    injected = {v, injected[0], injected[1]};
    // The stroke drives both planes as hard, the top in its own sense;
    // StratEngine weighs what the pickup hears of each.
    if (v != 0.0f)
        inject(poles, pick, v);
    if (topVelocity != 0.0f)
        inject(top, pick, topVelocity);
    if (fingerActive)
    {
        // The finger presses mostly toward the poles and stirs a smaller share
        // along the top as it slides across the wraps and skin. This contact
        // has a fixed direction of its own; the picking hand's latest tilt
        // cannot turn the fretting hand's ongoing force.
        const float u = static_cast<float>(fingerForce() / (2.0 * characteristicImpedance));
        if (u != 0.0f)
        {
            inject(poles, fingerTap, u);
            inject(top, fingerTap, 0.35f * u);
        }
    }

    for (Damper& d : dampers)
    {
        if (d.absorptionRamp > 0)
        {
            d.absorption += d.absorptionStep;
            if (--d.absorptionRamp == 0)
                d.absorption = d.targetAbsorption;
        }
    }
    if (dampers[0].absorption != 0.0f || dampers[1].absorption != 0.0f)
    {
        damp();
    }

    for (int k = 0; k < tapCount; ++k)
    {
        if (!readMiddle && k == 1)
        {
            towardPoles[1] = 0.0f;
            alongTop[1] = 0.0f;
            continue;
        }
        const LoopTap& tap = taps[static_cast<size_t>(k)];
        readPickupPair(tap, towardPoles[static_cast<size_t>(k)], alongTop[static_cast<size_t>(k)]);
        const float overlap = coilPickOverlap[static_cast<size_t>(k)];
        if (overlap != 0.0f)
        {
            towardPoles[static_cast<size_t>(k)] -= overlap * v;
            alongTop[static_cast<size_t>(k)] -= overlap * topVelocity;
        }
        if (arrestGain != 1.0f)
        {
            towardPoles[static_cast<size_t>(k)] *= arrestGain;
            alongTop[static_cast<size_t>(k)] *= arrestGain;
        }
    }

    write = (write + 1) & railMask;
    if (pickArrestLength > 0 && pickArrestRemaining == 0)
        bakePickArrest();
    if (openJoinPending && openJoinWaitRemaining == 0)
    {
        if (openJoinDrainRemaining > 0)
            --openJoinDrainRemaining;
        if (openJoinFadeRemaining == 0 && openJoinDrainRemaining == 0)
            finishOpenJoin();
    }
}

} // namespace electry
