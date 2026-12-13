#include "StratString.h"
#include <limits>
#include "DspCompatibility.h"
#include "ProtocodusDSP/Filters/Biquad.h"
#include "ProtocodusDSP/Filters/DelayLine.h"
#include "ProtocodusDSP/Filters/WaveguideDesign.h"
#include "ProtocodusDSP/Math/Builtins.h"
#include "ProtocodusDSP/Math/FastMath.h"
#include "ProtocodusDSP/Math/Simd.h"
#include "ProtocodusDSP/Oscillators/Blep.h"

namespace electry
{
namespace
{
namespace math = protocodus::dsp::math;
namespace filters = protocodus::dsp::filters;
constexpr double pi = math::kPi;
// Young's modulus of the strings' steel.
constexpr double steelModulus = 207e9;

// Extra contact loss while a fretted plain string settles after a pick. A linear taper of
// 1.1/s to zero in 600 ms adds about 2.4 dB from 50 to 560 ms. The four
// upper-string EGFxSet neck examples lost about 3 dB more than our dry
// notes there. Leave the measured long decay and wound strings alone.
constexpr double pickLossSeconds = 0.60;
constexpr double pickLossPerSecond = 1.10;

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
constexpr double pickClockRate = 48000.0;
constexpr double palmTextureRate = 24000.0;
constexpr double palmContactSeconds = 0.090;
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
    const double delta = math::Min(halfApertureSamples, maxDelta);
    if (delta > 1.99)
    {
        // At high string clocks the old two-sample cap narrowed the
        // field as the rate rose, especially on the wound low E.
        out.wide = true;
        out.center = tapAt(pos);
        out.near = tapAt(pos - delta);
        out.far = tapAt(pos + delta);
        return out;
    }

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
    // The two directions need not be held equally tightly at the
    // ends. A plain wire bends into a support over sqrt(EI/T), or
    // L sqrt(B)/pi. Keep the same fraction of that length as on the
    // plain G. At nominal tension the B and high E then lose 0.40 and
    // 0.23 mm. This slows their upper beats without turning down the
    // sideways swing. A winding contacts the support through its wrap,
    // so keep the measured common value there. See the 3.8.0 checks.
    constexpr int plainG = 3;
    shorteningMetres = inPlaneShortening
        * (spec->wound ? 1.0 : math::Sqrt(spec->stiffness / strings[plainG].stiffness));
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
    roughPole = static_cast<float>(1.0 - math::Exp(-2.0 * pi * roughHz / roughClockRate));
    roughStep = roughClockRate / sampleRate;
    rubLp1.Set(2000.0, sampleRate);
    rubLp2.Set(2000.0, sampleRate);
    pickHpPole = static_cast<float>(math::Exp(-2.0 * pi * 3800.0 / pickClockRate));
    pickTopCap.Set(9000.0, pickClockRate);
    palm.texture = filters::Design(filters::Shape::BandPass, 1650.0, 0.88, 0.0, palmTextureRate);

    tuned = false;
    openDispersionHz = -1.0;
    reset();
    setTuning(0.0, 1.0);
}

void StratString::settle() noexcept
{
    palm.remaining = 0;
    crown.displacement = 0.0;
    stretchCountdown = recountCountdown = historyLength = 0;
    pickLossRemaining = 0.0;
    pickLossGain = 1.0f;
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
    ownBody.reset();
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
    // Keep the current tuning usable for a pluck immediately after reset.
    // The next tuning request must start without the previous performance's
    // loss and dispersion hysteresis or its bend-dependent rail split.
    tunedTension = -1.0;
    designedLossShare = -1.0;
    designedStiffness = -1.0;
    fretTap = {};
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
    // A mute is a gesture, unlike the held fret and bend. Clear
    // its geometry too, or the next tap placement restores its load.
    dampers = {};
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
    if (tuned && damperDelay != 0.0)
        updateDamperTuning();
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
        crown.displacement = 0.0;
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
    const auto loss = filters::DesignWaveguideLoss(targets, share, sampleRate,
                                                    filters::WaveguideRootLimit::Ratio);
    lossGain = loss.gain;
    lossZero = loss.zero;
    lossPole = loss.pole;
    wrapPole = loss.wrapPole;
}

void StratString::designDispersion(double stiffnessNow, double f0) noexcept
{
    designedStiffness = stiffnessNow;
    // At 384 kHz the low E needs about 90 samples of DC delay in
    // each section. The old -0.95 bound capped it at 39 and flattened
    // the upper partials on an oversampled string.
    allpassCoefficient = filters::FitWaveguideDispersion<-995>(
        sampleRate, f0, stiffnessNow, {lossGain, lossZero, lossPole, wrapPole},
        dispersionSections);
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
    topShortfall = 2.0 * shorteningMetres * samplesPerMetre;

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
        // Each section stores w = x - a w[-1], so a steady velocity x
        // leaves x / (1 + a). A refret or bend can change a from near -1
        // to 0, dumping a much larger velocity into the rail
        // even when the split stays put. Carry x over on a jump. Only
        // shrink the state, never boost it on the return.
        //
        // Scaling on every small upward refit would drain a held note
        // during vibrato.
        // Leave room for two ordinary refit steps, then blend to full
        // correction over the next two to avoid a step at the boundary.
        if (tuned && allpassCoefficient > previous)
        {
            const double ratio = (1.0 + allpassCoefficient) / (1.0 + previous);
            if (ratio > 1.0 + 2.0 * refit)
            {
                const double amount = math::Min(1.0, (ratio - 1.0 - 2.0 * refit) / (2.0 * refit));
                const float scale = static_cast<float>(1.0 + amount * (1.0 / ratio - 1.0));
                for (Plane* plane : {&poles, &top})
                    for (float& state : plane->allpassState)
                        state *= scale;
            }
        }
    }

    const double w0 = 2.0 * pi * fundamental / sampleRate;
    double s0 = 0.0, c0 = 0.0;
    math::SinCos(w0, s0, c0);
    bodyPort = StratBody::port(stringIdx, speaking / intonedOpen);
    neckDelay = neckPhaseDelay(w0);
    const double filterDelay = lossPhaseDelay(w0, s0, c0, lossZero, lossPole)
        - (wrapPole != 0.0f ? math::Arg(filters::WaveguideWrapResponse(s0, c0, wrapPole)) / w0 : 0.0)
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

    // A large pitch jump can shorten the round trip faster than the
    // left rail can walk (one cell per sample). If the right rail would
    // run out of history for its eight taps, move the split as on a
    // refret. The converse jump must also fit on the right rail.
    const double rightAtTarget = total - leftLength;
    const double minRead = 3.0 + stretch + math::Max(0.0, topShortfall - neckDelay);
    const bool relocate = rightAtTarget < minRead || rightAtTarget > railSize - 5.0;
    const bool silentStart = firstTuning && historyLength == 0 && !isDriven();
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
        updateMicSpacing(speaking);
        setTaps(tapMetres);
        placeDampers();
        tunedLeftLength = leftLength;
        return;
    }

    // A bend keeps the left rail and lets the right rail's read absorb the
    // change, until the split drifts from the string's middle; a glide
    // follows the middle. A split already in motion must follow the
    // new midpoint too. Otherwise a reversed bend inside the deadband
    // can keep lengthening the left rail until the right disappears.
    const double split = total - leftLength;
    if (glide || leftLength != leftTarget || math::Abs(split - half) > 0.1 * half + 2.0)
        leftTarget = halfWhole;
    loopDelayTarget = total;
    rampRemaining = rampSamples;
    loopDelayStep = (loopDelayTarget - loopDelay) / rampSamples;
    updateMicSpacing(speaking);
    setTaps(tapMetres);
    placeDampers();
    // The skip above needs the rails where this call placed the taps: a
    // left rail still walking to its target has not arrived there yet.
    tunedLeftLength = leftLength == leftTarget ? leftLength : -1;
}

void StratString::updateMicSpacing(double speakingMetres) noexcept
{
    // Do not drop moving sources on a bend and differentiate them
    // against silence on release. Fit the entire walk between saddle
    // and fret, then restore the physical spacing at its destination.
    // Two fixed grids avoid redesigning hundreds of mic paths at each
    // one-cell step. Retargeting or damping computes both again.
    const double spacing = 1.0 / samplesPerMetre;
    const int longest = math::Max(leftLength, leftTarget);
    movingSpacing = longest * spacing > speakingMetres ? speakingMetres / longest : spacing;
    settledSpacing = leftTarget * spacing > speakingMetres ? speakingMetres / leftTarget : spacing;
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
    setFretObstacle(crown.metres, crown.clearance);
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
        const auto overlap = [&](const auto& t) {
            double sum = 0.0;
            int j = t.base - pick.base;
            for (float weight : t.weight)
            {
                if (j >= 0 && j < 4)
                    sum += static_cast<double>(weight) * pick.weight[j];
                ++j;
            }
            return sum;
        };
        const double sum = tap.wide
            ? 0.5 * overlap(tap.center) + 0.25 * (overlap(tap.near) + overlap(tap.far))
            : overlap(tap);
        coilPickOverlap[static_cast<size_t>(k)] = static_cast<float>(sum);
    }
}

void StratString::setFretObstacle(double metresFromBridge, double clearanceMetres) noexcept
{
    crown.metres = metresFromBridge;
    crown.clearance = clearanceMetres;
    const double where = positionSamples(metresFromBridge);
    const double end = positionSamples(fretMetres(fret));
    const double last = lastUsablePosition();
    if (!(clearanceMetres > 0.0 && where >= 1.0 && where < end && last >= 1.0))
    {
        crown.position = 0;
        crown.displacement = 0.0;
        return;
    }
    // The end filters use part of the speaking length. In the last
    // few frets interpolate between the final readable point and the
    // stopped end. The same lever on the returning force preserves
    // work and lets contact vanish continuously at the final fret.
    const double x = math::Min(where, last);
    const double lever = where > x ? (end - where) / (end - x) : 1.0;
    crown.position = math::FloorToInt(x);
    crown.b = lever * (x - crown.position);
    crown.a = lever - crown.b;
    crown.lineShare = lever * x / end;
    crown.dt = 1.0 / sampleRate;
    // The row stands for several compliant contacts in
    // parallel. Its effective stiffness follows the remaining
    // length of fretboard that can still touch the speaking string.
    const double board = positionSamples(intonedOpen) - where;
    const double share = board > 0.0 ? math::Min((end - where) / board, 1.0) : 1.0;
    crown.stiffness = share / (0.003 * 0.001);
}

void StratString::meetCrown(float fretMotion) noexcept
{
    // Observe the normal velocity between rail points. A pressing
    // finger moves the string's rest line by x/L of its own motion.
    const int i = write - crown.position;
    const int j = write + leftOffset + crown.position;
    float& r0 = poles.right[static_cast<size_t>(i & railMask)];
    float& l0 = poles.left[static_cast<size_t>(j & railMask)];
    float& r1 = poles.right[static_cast<size_t>((i - 1) & railMask)];
    float& l1 = poles.left[static_cast<size_t>((j + 1) & railMask)];
    const double a = crown.a, b = crown.b;
    const double velocity = a * (r0 + l0) + b * (r1 + l1) - crown.lineShare * fretMotion;
    crown.displacement = blockCoefficient * crown.displacement + crown.dt * velocity;
    const double free = crown.displacement - crown.clearance;
    if (free <= 0.0)
        return;

    // The row meets the string progressively. Use Basstra's estimated
    // open-string relaxation time of 3 ms at 1 mm. For impedance Z,
    // F/(2Z) = k p^2 for penetration p. Scattering the force back into
    // the same two points that observed v gives mobility a^2 + b^2.
    // Implicit contact solves p + dt (a^2 + b^2) k p^2 = free. The
    // end-of-step force bounds the change in the convex spring energy,
    // so the fixed crown cannot supply energy even at a grazing touch.
    const double k = crown.stiffness;
    const double g = crown.dt * (a * a + b * b) * k;
    const double depth = free / (0.5 + math::Sqrt(0.25 + g * free));
    crown.displacement = crown.clearance + depth;
    const double dv = -k * depth * depth;
    const float near = static_cast<float>(a * dv);
    const float far = static_cast<float>(b * dv);
    r0 += near;
    l0 += near;
    r1 += far;
    l1 += far;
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
    if (damper == 0)
    {
        if (d.resistance == 0.0)
            palm.remaining = 0;
        if (tuned)
            updateDamperTuning();
    }
}

double StratString::damperPhaseDelay(double omega) const noexcept
{
    const Damper& d = dampers[0];
    if (d.targetAbsorption <= 0.0f || d.next > 0.0f || omega <= 0.0)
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
    // When the palm ramps in, absorb at the evolving resistance but
    // tune towards the final load. The ramp itself never calls setDamper.
    const double a = static_cast<double>(d.targetAbsorption);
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
            break;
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
        updateMicSpacing(fretMetres(fret));
        setTaps(tapMetres);
        placeDampers();
        tunedLeftLength = leftLength;
        return;
    }
    const double split = total - leftLength;
    if (leftLength != leftTarget || math::Abs(split - half) > 0.1 * half + 2.0)
        leftTarget = halfWhole;
    loopDelayTarget = total;
    rampRemaining = rampSamples;
    loopDelayStep = (loopDelayTarget - loopDelay) / rampSamples;
    updateMicSpacing(fretMetres(fret));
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
    // One return per period. Scale the passive loop loss with the
    // current pitch so a bend and a change of sample rate keep its time.
    if (pickLossRemaining > 0.0)
    {
        const double loss = pickLossPerSecond * pickLossRemaining / pickLossSeconds;
        pickLossGain = static_cast<float>(1.0 - loss / fundamental);
        pickLossRemaining -= controlPeriod / sampleRate;
    }
    else
        pickLossGain = 1.0f;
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
    crown.displacement *= g;
    historySquares *= static_cast<double>(g) * g;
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
                        double pickTransient, double pickJitter, double pickRoll) noexcept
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
    pickTopCap.Reset();
    pickNoise.fill(0.0);
    pickNoiseTick = 0.0;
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
    palm.remaining = 0;
    if (spec->wound && dampers[0].resistance > 0.0 && dampers[0].width > 0.0
        && forceNewtons != 0.0 && strokeMetresPerSecond > 0.0
        && pickTransientDepth > 0.0 && activeWrapScrape > 0.0)
    {
        palm.seed = pickStrokeNoiseState != 0u ? pickStrokeNoiseState : pickBaseNoiseState;
        // With more edge the string slips faster. The surface passes
        // under the heel sooner and excites a brighter, shorter rub.
        const double roll = sanitizeClamped(pickRoll, -1.0, 1.0, 0.0);
        const double speed = 1.0 + 0.32 * roll;
        palm.step = static_cast<float>(palmTextureRate * speed / sampleRate);
        if (roll != 0.0 && pickStrokeNoiseState == 0u)
            palm.seed = mixSeed(palm.seed ^ static_cast<std::uint32_t>((1.0 + roll) * 1.0e8));
        palm.previous = palm.current = palm.phase = 0.0f;
        palm.texture.Clear();
        // The pick gauge and stroke speed control how much the moving
        // winding disturbs the heel. Pressure already sets the mean load.
        // Below the slip threshold most of the winding stays seated. The
        // threshold spans a soft stroke through a firm accent, in newtons.
        const double load = clamp(math::Abs(forceNewtons) - 1.40, 0.0, 1.0);
        const double slip = 0.04 + 0.96 * load * load * (3.0 - 2.0 * load);
        // The winding slips less as the heel bears down. Scale the
        // contact variation only, leaving the pick edge intact.
        palm.depth = static_cast<float>(slip * clamp(
            0.49 * pickTransientDepth + 0.13 * strokeMetresPerSecond, 0.0, 1.0)
            / (1.0 + 0.105 * dampers[0].resistance));
        palm.remaining = static_cast<int>(sampleRate * palmContactSeconds / speed);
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
    pickLossRemaining = fret > 0.0 && !spec->wound && strokeMetresPerSecond > 0.0
        && forceNewtons != 0.0 && activeWrapScrape > 0.0 ? pickLossSeconds : 0.0;
    pickArrestLength = pickArrestRemaining = 0;
    arrestGain = 1.0f;
    stickRemaining = 0;
    pickMetres = metresFromBridge;
    if (crown.position != 0)
    {
        const double held = strokeMetresPerSecond > 0.0 ? heldShare * forceNewtons : forceNewtons;
        crown.displacement += restingDeflection(held, crown.metres);
    }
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
    // A slip part way through a sample can also finish within it.
    releaseRate = 1.0 / math::Max(samples, 1e-12);
    releasePosition = 0;
    releaseLead = 0.0;
    if (stickRelease <= 0.0 || activeWrapScrape <= 0.0)
        return;

    // The bevel sweeps a little farther under a braced hand. Use the
    // duration of the stroke, independent of how many samples it spans.
    const bool wound = spec->wrapMetres > 0.0;
    const double stretch = wound ? clamp(seconds / pickScrapeRefSeconds, 1.0, 3.5) : 1.0;
    edgeGain = math::Sqrt(stretch);
    clickEnd = clamp(0.50 * pickClickJitter / stretch, 0.15, 0.70);
    clickGain = clamp(0.5 * samples * clickEnd - 0.5, 0.0, 1.0);
    scrapeCycles = (wound ? pickBevelMetres * stretch / spec->wrapMetres : 3.0) * pickScrapeJitter;
}

double StratString::noiseAtSlip(double ageSamples) noexcept
{
    // One texture per pick stroke, even if the rails run at 2x or
    // 4x. Window and filter at the calibrated 48 kHz, then read the
    // four samples around the actual time since the tip slipped.
    const double tick = ageSamples * (pickClockRate / sampleRate);
    const double at = math::Floor(tick);
    while (pickNoiseTick < at + 2.0)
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
        const double u = ++pickNoiseTick / (stickRelease * pickClockRate);
        const double w = u < 1.0 ? math::Sin(pi * u) : 0.0;
        const float x = static_cast<float>(w * static_cast<double>(white));
        const float g = 0.5f * (1.0f + pickHpPole);
        const float y1 = g * (x - pickHpX1) + pickHpPole * pickHpY1;
        const float y2 = g * (y1 - pickHpY1) + pickHpPole * pickHpY2;
        pickHpX1 = x;
        pickHpY1 = y1;
        pickHpY2 = y2;
        pickNoise = {pickNoise[1], pickNoise[2], pickNoise[3], pickTopCap.Low(y2)};
    }
    return filters::InterpolateHermite3(pickNoise[0], pickNoise[1], pickNoise[2], pickNoise[3], tick - at);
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
    for (size_t k = 0; k < StratBody::modeCount; ++k)
    {
        const StratBody::Mode& mode = StratBody::modes[k];
        const double conductance = static_cast<double>(bodyPort[k]) * bodyPort[k];
        const double w = 2.0 * pi * mode.hz;
        const double c = w / math::Tan(w / (2.0 * sampleRate));
        const double bandwidth = w / mode.q;
        const double at = c * math::Tan(0.5 * omega);
        // Y = G b j at / (w^2 - at^2 + j b at)
        const double re = w * w - at * at, im = bandwidth * at;
        const double scale = characteristicImpedance * conductance * bandwidth * at / (re * re + im * im);
        zyRe += scale * im;
        zyIm += scale * re;
    }
    const double phase = math::Atan2(-zyIm, 1.0 - zyRe) - math::Atan2(zyIm, 1.0 + zyRe);
    return -phase / omega;
}

ELECTRY_FORCE_INLINE void StratString::readPickupPair(const LoopTap& tap, float& towardPoles,
                                                        float& alongTop) const noexcept
{
    if (tap.wide)
    {
        // Share the indices across the two planes, including when a
        // four-point stencil straddles the end of the circular buffer.
        const auto sample = [&](const Tap& t) {
            const int r = write - t.base;
            const int l = write + leftOffset + t.base;
            const auto right = [&](int i) {
                const size_t j = static_cast<size_t>((r - i) & railMask);
                return Float2::Of(poles.right[j], top.right[j]);
            };
            const auto left = [&](int i) {
                const size_t j = static_cast<size_t>((l + i) & railMask);
                return Float2::Of(poles.left[j], top.left[j]);
            };
            // Match readRight/readLeft on arm64. Clang contracts the
            // first product into the rounded second one, then each
            // successive product into the running sum.
            const Float2 w0 = Float2::Splat(t.weight[0]);
            const Float2 w1 = Float2::Splat(t.weight[1]);
            Float2 y = math::MulAdd(w1 * right(1), w0, right(0));
            Float2 z = math::MulAdd(w1 * left(1), w0, left(0));
            for (int i = 2; i < 4; ++i)
            {
                const Float2 weight = Float2::Splat(t.weight[i]);
                y = math::MulAdd(y, weight, right(i));
                z = math::MulAdd(z, weight, left(i));
            }
            return y + z;
        };
        const Float2 total = Float2::Splat(0.5f) * sample(tap.center)
            + Float2::Splat(0.25f) * (sample(tap.near) + sample(tap.far));
        towardPoles = total[0];
        alongTop = total[1];
        return;
    }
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

// Vary the load of the heel as a picked winding slides under it. Scattering
// the incident waves this way cannot inject a noise floor into a silent rail.
// The texture clock is independent of the oversampling factor.
float StratString::palmLoss(float mean) noexcept
{
    palm.phase += palm.step;
    while (palm.phase >= 1.0f)
    {
        palm.phase -= 1.0f;
        palm.seed ^= palm.seed << 13;
        palm.seed ^= palm.seed >> 17;
        palm.seed ^= palm.seed << 5;
        const float random = static_cast<float>(static_cast<std::int32_t>(palm.seed)) / 2147483648.0f;
        palm.previous = palm.current;
        palm.current = static_cast<float>(palm.texture.Process(random));
    }
    const float noise = palm.previous + palm.phase * (palm.current - palm.previous);
    // The string first slides, then settles into the heel. The loss
    // follows the remaining rail velocity even during this short window.
    const float remaining = static_cast<float>(--palm.remaining) * palm.step;
    constexpr float duration = static_cast<float>(palmContactSeconds * palmTextureRate);
    constexpr float rise = static_cast<float>(0.016 * palmTextureRate);
    constexpr float fall = static_cast<float>(0.050 * palmTextureRate);
    const float fade = math::Clamp(math::Min(remaining / fall, (duration - remaining) / rise), 0.0f, 1.0f);
    // Keep every instantaneous absorption passive, including a partial ramp.
    return mean + mean * (1.0f - mean) * palm.depth * fade * math::Clamp(noise * 1.6f, -1.0f, 1.0f);
}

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
        const float loss = &d == &dampers[0] && palm.remaining > 0
            ? palmLoss(d.absorption) : d.absorption;
        const int rStart = (write - d.position) & railMask;
        const int lStart = (write + leftOffset + d.position) & railMask;
        if (rStart >= d.count - 1 && lStart + d.count <= railSize)
        {
            const int low = rStart - (d.count - 1);
            dampSpanPair(poles.right.data() + low, poles.left.data() + lStart,
                         top.right.data() + low, top.left.data() + lStart,
                         d.count, loss);
            continue;
        }
        for (Plane* plane : {&poles, &top})
            for (int k = d.position; k < d.position + d.count; ++k)
            {
                float& r = plane->right[static_cast<size_t>((write - k) & railMask)];
                float& l = plane->left[static_cast<size_t>((write + leftOffset + k) & railMask)];
                const float v = loss * (r + l);
                r -= v;
                l -= v;
            }
    }
}

void StratString::finishOpenJoin() noexcept
{
    crown.displacement = 0.0;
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
    pickLossRemaining = 0.0;
    pickLossGain = 1.0f;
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
    const Float2 atFret = fretTap.Read(poles.right, top.right, write, readAt, topAt);
    const Float2 lGain = Float2::Splat(lossGain * pickLossGain);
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
    // bare string symmetric. The positioned contact runs in leave().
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

    bool sampleRelease = false;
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
        const double before = contact;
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
            // The spring reaches the slip force inside this sample.
            // Invert its exponential trajectory so even this sample
            // sees the actual age of the release. Otherwise the
            // grip lasts up to one sample longer at each rate.
            if (slips && scalarAbs(before) < scalarAbs(stickLimit) && settled != stickLimit)
            {
                const double ratio = (before - settled) / (stickLimit - settled);
                if (ratio > 1.0)
                    releaseLead = clamp(1.0 - (twoZ / g) * math::Log(ratio), 0.0, 1.0);
                sampleRelease = releaseLead > 0.0 && stickRelease > 0.0;
            }
        }
    }
    else if (releasePosition < releaseLength)
    {
        ++releasePosition;
        sampleRelease = true;
    }
    if (sampleRelease)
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
        const double u = clamp((releasePosition + releaseLead) * releaseRate, 0.0, 1.0);
        const bool finished = u >= 1.0 || releasePosition >= releaseLength;
        if (finished)
            releasePosition = releaseLength;
        constexpr double fleshBlend = 0.34;
        const double quarterCos = 1.0 - protocodus::dsp::math::Cos(0.5 * pi * u);
        const double raisedCos = 0.5 * (1.0 - protocodus::dsp::math::Cos(pi * u));
        double shape = (1.0 - fleshBlend) * quarterCos + fleshBlend * raisedCos;
        if (stickRelease > 0.0 && activeWrapScrape > 0.0)
        {
            if (u < clickEnd)
            {
                const double uc = u / clickEnd;
                shape += activeWrapScrape * pickEdgeClickDepth * edgeGain * clickGain
                    * math::Sin(2.0 * pi * uc) * math::Sin(pi * uc);
            }
            // The sine envelope spans half a cycle on either side of
            // the local frequency. Fade the scrape over that interval
            // as it crosses Nyquist, especially on short, hard strokes.
            const bool wound = spec->wrapMetres > 0.0;
            const double phase = scrapeCycles * u * (wound ? u : 1.0);
            const double turns = scrapeCycles * (wound ? 2.0 * u : 1.0);
            const double gain = clamp(0.5 * stickRelease * sampleRate - turns + 0.5, 0.0, 1.0);
            const double depth = wound ? pickWrapDepth : pickPlainScrapeDepth;
            shape += activeWrapScrape * depth * edgeGain * math::Sin(pi * u)
                * gain * math::Sin(2.0 * pi * phase);
        }
        if (!finished && stickRelease > 0.0 && activeWrapScrape > 0.0
            && pickTransientDepth > 0.0 && pickBaseNoiseState != 0u)
        {
            const double capped = noiseAtSlip(releasePosition + releaseLead);
            const double endTaper = u > 0.85 ? math::Cos(0.5 * pi * (u - 0.85) / 0.15) : 1.0;
            const double clickRipple = clamp(
                0.28 * activeWrapScrape * pickTransientDepth * edgeGain
                    * endTaper * capped,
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
    if (crown.position != 0 && !lifted && !openJoinPending)
        meetCrown(fretMotion);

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
