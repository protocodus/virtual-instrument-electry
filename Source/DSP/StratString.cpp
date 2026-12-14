#include "StratString.h"
#include <limits>
#include "DspCompatibility.h"
#include "ProtocodusDSP/Filters/Biquad.h"
#include "ProtocodusDSP/Filters/DelayLine.h"
#include "ProtocodusDSP/Filters/WaveguideDesign.h"
#include "ProtocodusDSP/Math/Builtins.h"
#include "ProtocodusDSP/Math/FastMath.h"
#include "ProtocodusDSP/Math/RandomBits.h"
#include "ProtocodusDSP/Math/Simd.h"
#include "ProtocodusDSP/Modal/FretboardAdmittance.h"

namespace electry
{
namespace
{
namespace math = protocodus::dsp::math;
namespace filters = protocodus::dsp::filters;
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

// The neck is not rigid under the fret: toward the poles, the direction it
// was measured in, the string ends on the wood's modes under its fret, and
// the strings that share the neck reach one another through them. StratBody.h
// has the modes, their shapes and where each number comes from; bodyPort is
// their shape under this string's fret, set with its tuning.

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
    return filters::WaveguideAllpassDelay(omega, s, c, a);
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
    return filters::WaveguideLossDelay(omega, s, c, zero, pole);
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
        const Tap c = Tap::Lagrange3(pos);
        const int shift = c.base - out.base;
        for (int i = 0; i < 4; ++i)
            out.weight[shift + i] = c.weight[i];
        return out;
    }

    const Tap center = Tap::Lagrange3(pos);
    const Tap minus = Tap::Lagrange3(pos - delta);
    const Tap plus = Tap::Lagrange3(pos + delta);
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

    ownBody.prepare(sampleRate);

    // 5 Hz, an octave under the lowest note the tremolo can dive to.
    blockCoefficient = math::Exp(-2.0 * pi * 5.0 / sampleRate);
    // The saddle's 0 Hz bleed (arrive): its low-pass corner, and the bleed per
    // sample of the period that damps the loop critically.
    constexpr double dcHz = 3.5;
    dcPole = static_cast<float>(1.0 - math::Exp(-2.0 * pi * dcHz / sampleRate));
    dcBleed = static_cast<float>(0.25 * 2.0 * pi * dcHz / sampleRate);
    rubOsc.Prepare(sampleRate);
    rubLp1.Set(2000.0, sampleRate);
    rubLp2.Set(2000.0, sampleRate);
    pickHpPole = static_cast<float>(math::Exp(-2.0 * pi * 3800.0 / sampleRate));
    pickTopCap.Set(9000.0, sampleRate);
    pickNoiseGain = static_cast<float>(math::Sqrt(sampleRate / 48000.0));

    tuned = false;
    openDispersionHz = -1.0;
    reset();
    setTuning(0.0, 1.0);
}

void StratString::settle() noexcept
{
    bridge.Reset();
    fretFilter.Reset();
    for (Plane* plane : {&poles, &top})
    {
        plane->right.fill(0.0f);
        plane->left.fill(0.0f);
    }
    ownBody.reset();
    arrivingAtNeck = 0.0f;
    injected.fill(0.0f);
    pickHpX1 = 0.0f;
    pickHpY1 = 0.0f;
    pickHpY2 = 0.0f;
    pickTopCap.Reset();
}

void StratString::reset() noexcept
{
    settle();
    // Keep the current tuning usable for a pluck immediately after reset.
    // The next tuning request must start without the previous performance's
    // loss and dispersion hysteresis or its bend-dependent rail split.
    tunedTension = -1.0;
    designedLossShare = -1.0;
    designedStiffness = -1.0;
    fretTap = {};
    write = 0;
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
        d.SetTarget(0.0f, 0);
    fingerActive = false;
    rubSpeed = rubTarget = rubStep = rubNewtons = 0.0f;
    rubRemaining = 0;
    rubOsc.Reset(rubNoiseSeed);
    rubLp1.Reset();
    rubLp2.Reset();
    pressPosition = pressLength = 0;
}

void StratString::setFingerEnd(double kilogramsPerSecond) noexcept
{
    if (!isFinite(kilogramsPerSecond))
        return;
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
    filters::WaveguideLossTargets targets {
        spec->openHz, spec->t60Fundamental, spec->t60EighthHarmonic, spec->highHz,
        spec->t60High, wrapHz, spec->wrapLoss
    };
    // The per-trip fit above covers one octave. Beyond it, increasing
    // both the trip rate and the loss at higher frequencies drained the
    // plain strings' top twice over. On the high E at fret 21, partials
    // 2 and 4 lost 36 and 76 dB/s. The '62 gives 18 and 21, SummerOf84
    // 26 and 55 (early envelopes, Docs/validation/fender-2026-12-12.md).
    // Keep the low-frequency end loss per trip. Hold only the *extra*
    // loss above it to its rate per second at the octave, as for friction
    // distributed along the wire. Rates add in inverse T60. This leaves
    // the filter passive and preserves the separately fitted wound strings.
    if (!spec->wound && fundamental > 2.0 * spec->openHz)
    {
        const double ratio = fundamental / spec->openHz;
        const double scale = (2.0 - plainPerSecondShare)
            / (plainPerSecondShare + (1.0 - plainPerSecondShare) * ratio);
        const double base = 1.0 / spec->t60Fundamental;
        const auto limitExcess = [base, scale](double t60) {
            return 1.0 / (base + (1.0 / t60 - base) * scale);
        };
        targets.t60EighthHarmonic = limitExcess(spec->t60EighthHarmonic);
        targets.t60High = limitExcess(spec->t60High);
    }
    // The guitar fit reaches a ratio of 0.9994 on the low E at 192 kHz.
    // Clamp the ratio monotonically at 0.9999 to keep the pole inside
    // the unit circle without a discontinuity at unity.
    loss = filters::DesignWaveguideLoss(targets, share, sampleRate,
                                        filters::WaveguideRootLimit::Ratio);
}

void StratString::designDispersion(double stiffnessNow, double f0) noexcept
{
    designedStiffness = stiffnessNow;
    allpassCoefficient = filters::FitWaveguideDispersion<-950>(
        sampleRate, f0, stiffnessNow, loss, dispersionSections);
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
            openJoinDrainRemaining = openJoinFadeLength + static_cast<int>(math::Ceil(split.Total())) + 16;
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
    if (tuned && !glide && newFret == fret && tensionRatio == tunedTension
        && split.SettledAt(tunedLeftLength))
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
    constexpr double refit = 0.02;
    const bool firstTuning = designedStiffness < 0.0;
    if (firstTuning || math::Abs(stiffnessNow / designedStiffness - 1.0) > refit)
    {
        const float previous = allpassCoefficient;
        // The performer restores all six strings on an audio reset.
        // Reuse the last open fit only at the same pitch and with exact
        // loss at rest. A bend can have the same f0 with a different fit.
        const bool atRest = firstTuning && fret == 0.0 && tensionRatio == 1.0;
        if (atRest && fundamental == openDispersionHz)
        {
            designedStiffness = stiffnessNow;
            allpassCoefficient = openDispersion;
        }
        else
        {
            designDispersion(stiffnessNow, fundamental);
            if (atRest)
            {
                openDispersionHz = fundamental;
                openDispersion = allpassCoefficient;
            }
        }
        if (tuned)
            fretFilter.Refit(previous, allpassCoefficient, refit);
    }

    const double w0 = 2.0 * pi * fundamental / sampleRate;
    double s0 = 0.0, c0 = 0.0;
    math::SinCos(w0, s0, c0);
    bodyPort = StratBody::port(stringIdx, speaking / intonedOpen);
    neckDelay = neckPhaseDelay(w0);
    const double filterDelay
        = filters::WaveguideFret<dispersionSections, filters::WrapBypass::Hold>::PhaseDelay(
              w0, s0, c0, loss, allpassCoefficient)
        + neckDelay;
    baseLoopDelay = sampleRate / fundamental - filterDelay;
    double total = split.Bound(baseLoopDelay);
    damperDelay = 0.0;
    if (dampers[0].resistance > 0.0)
    {
        const double provisionalUsable = static_cast<double>(static_cast<int>(0.5 * total)) - 3.0;
        placeDampers(provisionalUsable);
        damperDelay = damperPhaseDelay(w0);
        total = split.Bound(baseLoopDelay - damperDelay);
    }
    const int halfWhole = static_cast<int>(0.5 * total);

    // A large pitch jump can shorten the round trip faster than the
    // left rail can walk (one cell per sample). If the right rail would
    // run out of history for its eight taps, move the split as on a
    // refret. The converse jump must also fit on the right rail.
    const bool relocate = split.NeedsRelocation(total, bridge.Stretch(), topShortfall, neckDelay);
    const bool silentStart = firstTuning && bridge.Length() == 0 && !isDriven();
    if (!tuned || silentStart || relocate || (fretMoved && !glide))
    {
        // Stop the string at the new fret now. Waves beyond a shorter
        // string are trapped behind the finger; a longer string has nothing
        // on its new length yet, and the right-going wave beyond the old fret
        // was already reflected there.
        if (tuned)
        {
            if (arrestGain != 1.0f)
                bakePickArrest();
            const int oldLeft = split.Left();
            if (halfWhole < oldLeft)
                clearLeft(halfWhole, oldLeft + 3);
            else
                clearLeft(oldLeft, halfWhole + 3);
            const double oldRead = split.Total() - oldLeft;
            const double newRead = total - halfWhole;
            if (newRead > oldRead)
                clearRight(static_cast<int>(oldRead) + 5,
                           static_cast<int>(newRead) + 5);
        }
        split.Snap(total);
        tuned = true;
        updateMicSpacing(speaking);
        setTaps(tapMetres);
        placeDampers();
        tunedLeftLength = split.Left();
        return;
    }

    split.Aim(total, rampSamples, glide);
    updateMicSpacing(speaking);
    setTaps(tapMetres);
    placeDampers();
    // The skip above needs the rails where this call placed the taps: a
    // left rail still walking to its target has not arrived there yet.
    tunedLeftLength = split.StableLeft();
}

void StratString::updateMicSpacing(double speakingMetres) noexcept
{
    // Do not drop moving sources on a bend and differentiate them
    // against silence on release. Fit the entire walk between saddle
    // and fret, then restore the physical spacing at its destination.
    // Two fixed grids avoid redesigning hundreds of mic paths at each
    // one-cell step. Retargeting or damping computes both again.
    const double spacing = 1.0 / samplesPerMetre;
    const int longest = math::Max(split.Left(), split.TargetLeft());
    movingSpacing = longest * spacing > speakingMetres ? speakingMetres / longest : spacing;
    settledSpacing = split.TargetLeft() * spacing > speakingMetres ? speakingMetres / split.TargetLeft() : spacing;
}

double StratString::lastUsablePosition() const noexcept
{
    return split.LastTap();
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
    pick = Tap::Lagrange3(clamp(positionSamples(pickMetres), 1.0, maxPos));
    fingerTap = Tap::Lagrange3(clamp(positionSamples(fingerMetres), 1.0, maxPos));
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
        const float target = d.Place(samplesPerMetre, lastUsablePosition(),
                                     characteristicImpedance, fundamental, sampleRate);
        const int steps = math::Max(1, static_cast<int>(rampSeconds * sampleRate));
        d.SetTarget(target, steps);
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
    return dampers[0].PhaseDelay(omega, dampers[0].absorption);
}

void StratString::updateDamperTuning() noexcept
{
    const double w0 = 2.0 * pi * fundamental / sampleRate;
    const double nextDelay = damperPhaseDelay(w0);
    if (nextDelay == damperDelay)
        return;
    damperDelay = nextDelay;
    const double total = split.Bound(baseLoopDelay - damperDelay);
    const int halfWhole = static_cast<int>(0.5 * total);
    if (!isDriven() && bridge.Squares() <= 1e-15)
    {
        const int oldLeft = split.Left();
        if (halfWhole < oldLeft)
            clearLeft(halfWhole, oldLeft + 3);
        else if (halfWhole > oldLeft)
            clearLeft(oldLeft, halfWhole + 3);
        const double oldRead = split.Total() - oldLeft;
        const double newRead = total - halfWhole;
        if (newRead > oldRead)
            clearRight(static_cast<int>(oldRead) + 5,
                       static_cast<int>(newRead) + 5);
        split.Snap(total);
        updateMicSpacing(fretMetres(fret));
        setTaps(tapMetres);
        placeDampers();
        tunedLeftLength = split.Left();
        return;
    }
    split.Aim(total, rampSamples, false);
    updateMicSpacing(fretMetres(fret));
    setTaps(tapMetres);
    placeDampers();
    tunedLeftLength = split.StableLeft();
}

void StratString::placeDampers() noexcept
{
    placeDampers(lastUsablePosition());
}

void StratString::placeDampers(double lastUsable) noexcept
{
    if (!tuned || spec == nullptr || characteristicImpedance <= 0.0)
        return;
    for (Damper& d : dampers)
    {
        const float target = d.Place(samplesPerMetre, lastUsable, characteristicImpedance,
                                     fundamental, sampleRate);
        d.targetAbsorption = target;
        if (d.absorptionRamp == 0)
            d.absorption = target;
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
    const int minL = -bridge.Length() - 4;
    const int maxL = math::Max(split.Left(), split.TargetLeft()) + 4;
    const int maxR = static_cast<int>(math::Ceil(math::Max(split.Total(), split.TargetTotal()))) + 8;
    for (Plane* plane : {&poles, &top})
    {
        for (int s = minL; s <= maxL; ++s)
            plane->left[static_cast<size_t>((write + leftOffset + s) & railMask)] *= g;
        for (int s = 0; s <= maxR; ++s)
            plane->right[static_cast<size_t>((write - s) & railMask)] *= g;
    }
    fretFilter.Scale(g);
    bridge.ScaleHistory(g);
    for (float& x : injected)
        x *= g;
    blockedForce *= static_cast<double>(g);
    topBlockedForce *= static_cast<double>(g);
    arrestGain = 1.0f;
    pickArrestLength = pickArrestRemaining = 0;
}

bool StratString::validStroke(double force, double position, double seconds, double speed,
                              double held, double stiffness, double scrape) const noexcept
{
    return isFinite(force) && isFinite(position) && isFinite(seconds)
        && seconds * sampleRate <= std::numeric_limits<int>::max()
        && isFinite(speed) && isFinite(held) && isFinite(stiffness) && isFinite(scrape);
}

void StratString::pluck(double forceNewtons, double metresFromBridge,
                        double releaseSeconds, double strokeMetresPerSecond,
                        bool opposedPlanes, double heldShare,
                        double contactStiffnessNewtonsPerMetre,
                        double wrapScrapeScale, double strokeSeed,
                        double pickTransient, double pickJitter) noexcept
{
    if (!tuned || spec == nullptr
        || !validStroke(forceNewtons, metresFromBridge, releaseSeconds, strokeMetresPerSecond,
                        heldShare, contactStiffnessNewtonsPerMetre, wrapScrapeScale))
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
            st = math::XorShift32(st);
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
    bridge.Remeasure();
    pickArrestLength = pickArrestRemaining = 0;
    arrestGain = 1.0f;
    stickRemaining = 0;
    pickMetres = metresFromBridge;
    pick = Tap::Lagrange3(clamp(positionSamples(pickMetres), 1.0, lastUsablePosition()));
    updatePickOverlaps();
    if (strokeMetresPerSecond > 0.0 && forceNewtons != 0.0)
    {
        const double priorRms = bridge.Length() > 0
            ? math::Sqrt(math::Max(0.0, bridge.Squares()) / static_cast<double>(bridge.Length()))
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
    if (!isFinite(metresFromBridge) || !isFinite(speed) || !isFinite(newtons))
        return;
    if (speed == 0.0 && !isRubbing())
        return;
    if (speed != 0.0)
    {
        if (!fingerActive || rubSpeed == 0.0f)
        {
            fingerMetres = metresFromBridge;
            fingerTap = Tap::Lagrange3(clamp(positionSamples(fingerMetres), 1.0, lastUsablePosition()));
        }
        else if (math::Abs(metresFromBridge - fingerMetres) * samplesPerMetre >= 0.5)
        {
            fingerMetres = metresFromBridge;
            fingerTap = Tap::Lagrange3(clamp(positionSamples(fingerMetres), 1.0, lastUsablePosition()));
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
    if (!isFinite(depthMetres) || !isFinite(seconds) || !isFinite(landingScale)
        || seconds * sampleRate > std::numeric_limits<int>::max())
        return;
    pressDepth = depthMetres;
    // Up to twice the rigid stroke's speed the path still runs one way,
    // starting slower and landing faster: a finger driven into the fret.
    pressLanding = math::Min(landingShare * landingScale, 2.0);
    pressPosition = 0;
    pressLength = seconds > 0.0 ? math::Max(1, static_cast<int>(math::Ceil(seconds * sampleRate))) : 1;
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
    // The flesh rides over each wrap in turn and adds skin roughness on a
    // fixed 96 kHz clock via ProtocodusDSP's StringRub, shaped by a two-stage
    // skin-contact low-pass so slides sound warm and tactile.
    const float speed = rubSpeed;
    const double speedScale = static_cast<double>(speed) / (static_cast<double>(speed) + ridgeSpeed);
    const float f = rubOsc.Process(speed, spec->wrapMetres,
                                   ridgeDepth * speedScale,
                                   static_cast<double>(roughness) * speedScale);
    const double shaped = rubLp2.Low(rubLp1.Low(static_cast<double>(f)));
    return rubNewtons * static_cast<float>(shaped);
}

double StratString::neckPhaseDelay(double omega) const noexcept
{
    double conductances[StratBody::modeCount] {};
    for (size_t k = 0; k < StratBody::modeCount; ++k)
        conductances[k] = static_cast<double>(bodyPort[k]) * bodyPort[k];
    return protocodus::dsp::modal::NeckPhaseDelay(
        omega, sampleRate, characteristicImpedance,
        StratBody::modes.data(), conductances, StratBody::modeCount);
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
    fretFilter.Reset();
    bridge.ClearHistory();
    pickArrestLength = pickArrestRemaining = 0;
    arrestGain = 1.0f;
    setTuning(0.0, openJoinTension, false);
    clearLeft(0, split.Left() + 3);
    clearRight(0, static_cast<int>(split.Total() - split.Left()) + 5);
}

void StratString::process(std::array<float, tapCount>& towardPoles,
                          std::array<float, tapCount>& alongTop) noexcept
{
    const float z = static_cast<float>(characteristicImpedance);
    const float y = arrive();
    const float coupling = fretCoupling();
    ownBody.begin();
    if (coupling > 0.0f)
        ownBody.arrive(bodyPort, coupling * z, y);
    ownBody.move();
    leave(ownBody.velocityAt(bodyPort), towardPoles, alongTop);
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
                || (bridge.Length() > 0 && bridge.Squares() <= 1e-10 * static_cast<double>(bridge.Length())))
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

    // Bridge: a rigid saddle reflects the arriving wave inverted, bleeding
    // the low-passed period mean at 3.5 Hz to damp the standing 0 Hz slope.
    const float bleed = (openJoinPending ? openJoinFade : 1.0f) * dcBleed;
    bridge.Reflect(write, write + leftOffset,
                   poles.right, poles.left, top.right, top.left,
                   dcPole, bleed);

    // Fret end.
    split.Advance();
    const double stretchNow = bridge.AdvanceStretch(
        poles.left, top.left, write + leftOffset,
        railSize - split.Left() - 2 * leftOffset,
        sampleRate, fundamental, characteristicImpedance, stretchSamplesPerJoule);
    // Both planes share the string's tension, and so its stretch.
    const double readAt = split.Total() - stretchNow - split.Left();
    const double topAt = readAt - topShortfall + neckDelay;
    const Float2 atFret = fretTap.Read(poles.right, top.right, write, readAt, topAt);
    const Float2 y = fretFilter.Process(atFret, loss, allpassCoefficient);
    split.Reflect(top.left, write, activeFretReflect * y[1]);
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
    split.Reflect(poles.left, write,
                  activeNeckCoupling * (scaledNeck + fretMotion) + activeFretReflect * arrivingAtNeck);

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
        const double arriving = pick.ReadRight(poles.right, write)
            + pick.ReadLeft(poles.left, write + leftOffset)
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
            float white = math::SignedXorShift32(pickBaseNoiseState);
            if (pickNoiseBlend > 0.0f && pickStrokeNoiseState != 0u)
                white = (1.0f - pickNoiseBlend) * white
                    + pickNoiseBlend * math::SignedXorShift32(pickStrokeNoiseState);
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
        pick.Inject(poles.right, poles.left, write, write + leftOffset, v);
    if (topVelocity != 0.0f)
        pick.Inject(top.right, top.left, write, write + leftOffset, topVelocity);
    if (fingerActive)
    {
        // The finger presses mostly toward the poles and stirs a smaller share
        // along the top as it slides across the wraps and skin. This contact
        // has a fixed direction of its own; the picking hand's latest tilt
        // cannot turn the fretting hand's ongoing force.
        const float u = static_cast<float>(fingerForce() / (2.0 * characteristicImpedance));
        if (u != 0.0f)
        {
            fingerTap.Inject(poles.right, poles.left, write, write + leftOffset, u);
            fingerTap.Inject(top.right, top.left, write, write + leftOffset, 0.35f * u);
        }
    }

    for (Damper& d : dampers)
    {
        d.Advance();
        d.Scatter(write, write + leftOffset, poles.right, poles.left, top.right, top.left);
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
        const Float2 pair = tap.ReadPair(write, write + leftOffset,
                                         poles.right, poles.left, top.right, top.left);
        towardPoles[static_cast<size_t>(k)] = pair[0];
        alongTop[static_cast<size_t>(k)] = pair[1];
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
