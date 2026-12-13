#pragma once

#include "StratBody.h"
#include "ProtocodusDSP/Filters/Biquad.h"
#include "ProtocodusDSP/Filters/OnePole.h"
#include "ProtocodusDSP/Filters/DelayLine.h"
#include "ProtocodusDSP/Math/Complex.h"

#include <array>
#include <cstdint>

namespace electry
{

// One Stratocaster string as a two-rail digital waveguide of velocity waves,
// indexed from the bridge saddle. The pick, the pickups and the palm all sit
// near the bridge, so the rails are exact delays there; the losses, the
// stiffness dispersion and the tuning's fractional delay are lumped at the
// fret end, which is the only place a fret change or a bend moves.
//
//   bridge (-1) -> right-going rail -> fret: loss, dispersion, -1 -> left-going rail
//
// Positions on both rails count samples of travel from the bridge at the
// string's current wave speed, so a pickup's comb stays at the same harmonic
// numbers through a bend, as it does on the guitar.
//
// The string swings in two planes: toward the poles and along the top. Each
// has its own pair of rails. The pick, the palm and a fret act on both, and
// their ends differ by the in-plane speaking length (shorteningMetres).
// The pickup hears the resulting beats in each pair of partials
// (StratEngine reads both). Toward the poles the wood also yields
// under the fret, in the modes of the neck and body, and the strings that
// share it reach one another through it (StratBody).
class StratString
{
public:
    static constexpr int stringCount = 6;
    static constexpr int tapCount = 3;
    // 25.5 in.
    static constexpr double scaleMetres = 0.6477;
    // Tuning updates arrive this often, in the host's samples; the fret-end
    // delay ramps across one period so a bend never steps.
    static constexpr int controlPeriod = 32;

    struct Construction
    {
        double openHz;
        double kilogramsPerMetre;
        // Inharmonicity B of the open string at standard tension:
        // f_n = n f sqrt(1 + B n^2).
        double stiffness;
        // Open-string decay of the fundamental, the eighth harmonic and
        // one high frequency.
        double t60Fundamental;
        double t60EighthHarmonic;
        double highHz;
        double t60High;
        // A wound string's wraps: their own loss on the open string at
        // wrapHz, dB/s, on top of the rest (StratString.cpp); 0 for a plain
        // string.
        double wrapLoss;
        // Wrapped strings lose their upper partials faster than solid ones.
        bool wound;
        // The wrap wire's diameter, the pitch of the ridges a finger
        // sliding along the string rides over; 0 for a plain string.
        double wrapMetres;
    };
    static const Construction& construction(int stringIndex) noexcept;

    // A string run faster than its host (StratEngine) takes its tuning
    // updates every updateSamples of its own.
    void prepare(double sampleRate, int stringIndex, int updateSamples = controlPeriod) noexcept;
    // Clears residual motion on rest while keeping tuning, taps, and controls intact.
    void settle() noexcept;
    void reset() noexcept;

    // fret: 0 open, fractional while sliding, below 0 a string longer than
    // the open one (StratPerformer's keys under the low E). tensionRatio: tension over
    // the tuned string's at rest (the tremolo and finger bends). A fret change
    // without glide stops the string there at once; with glide the fret end
    // travels, as a slide does.
    void setTuning(double fret, double tensionRatio, bool glide = false) noexcept;
    double fundamentalHz() const noexcept { return fundamental; }

    // The setup that plays the fretted notes in tune (StratEngine::prepare):
    // the open string's speaking length from nut to saddle, and how far the
    // saddle sits behind the scale's end, metres. Call it before prepare.
    // Every position on the string (setTaps, pluck, setDamper, rub) is metres
    // from this saddle.
    void setIntonation(double openMetres, double saddleSetbackMetres) noexcept;
    // Where the player's tuner left the open string at rest: its pitch over
    // standard pitch (StratEngine::restPitch), with the host's master tune on
    // it. A string already sounding follows at the next setTuning.
    void setRestPitch(double ratio) noexcept
    {
        restPitch = ratio;
        tunedTension = -1.0;
    }
    // From the saddle to where `fret` stops the string, the nut at fret 0 and
    // past it below 0.
    double fretMetres(double fret) const noexcept;

    void setTaps(const std::array<double, tapCount>& metresFromBridge) noexcept;

    // The string lifted off its fret under the finger: the flesh, of this
    // resistance in kg/s, ends it instead of the fret, which the neck then no
    // longer feels, until the string is put back on a fret (0).
    void setFingerEnd(double kilogramsPerSecond) noexcept;
    // The nut of an open string is a rigid termination too; false only
    // while the released string ends on the fingertip's flesh.
    bool onFret() const noexcept { return !lifted; }
    bool isLifted() const noexcept { return lifted; }
    bool isJoiningOpen() const noexcept { return openJoinPending; }
    // Continuous neck-coupling share [0..1] across the lift transition so
    // releasing a fretted note ramps off the neck without a 1-sample click.
    float fretCoupling() const noexcept { return openJoinPending ? 0.0f : fretContact; }

    // The fretting finger's own force on the string where it touches it,
    // toward the poles: rubbing, the fingertip sliding along the string at
    // `speed` m/s while pressing on it with `newtons`, sent into the rails
    // as the pick's force is, half each way. Restate it every update period
    // (it ramps between); a speed of 0 ends it.
    void rub(double metresFromBridge, double speed, double newtons) noexcept;
    bool isRubbing() const noexcept { return rubTarget != 0.0f || rubSpeed != 0.0f; }
    // The finger taking the string down onto its fret: the string's end
    // there goes `depthMetres` toward the board over `seconds` and meets the
    // fret at landingScale times the speed the recordings' ticks give
    // (StratString.cpp). The string is already stopped at that fret
    // (setTuning).
    void press(double depthMetres, double seconds, double landingScale = 1.0) noexcept;

    // A fretboard below the speaking length. One crown stands for the
    // row beyond the finger. A nonpositive clearance removes the board.
    void setFretObstacle(double metresFromBridge, double clearanceMetres) noexcept;

    // A damper on the string (palm, a touching finger): a point, or a
    // contact spread evenly along a width of string centred there.
    // Resistance in kg/s, in all; 0 lifts it. Optional rampSeconds smooths
    // absorption engagement on a sounding string to avoid step clicks.
    static constexpr int damperCount = 2;
    void setDamper(int damper, double metresFromBridge, double kilogramsPerSecond,
                   double widthMetres = 0.0, double rampSeconds = 0.0) noexcept;

    // Check a stroke before touching either the pickup observer or the
    // string. Both use the same force and position, even on a repick.
    bool validStroke(double force, double position, double seconds, double speed,
                     double held, double stiffness, double scrape) const noexcept;

    // Plucks the string: the force at which it slips off the pick (its sign
    // the stroke's direction), the pick's distance from the bridge and the
    // time the release takes. With a stroke speed the hand first drives the
    // pick into the string at that speed, through the give of its grip, until
    // the string pushes back with the slip force; without one the string
    // starts held at that force, as a fingertip leaves it. Adds to whatever
    // is already sounding. With opposedPlanes the stroke sets the swing along
    // the top off in the other sense to the swing toward the poles, as a pick
    // leaving the string at the other tilt does (StratPerformer draws it).
    // With a heldShare the push starts from that share of the slip force,
    // taken up so slowly that the string stands at rest under it, as it does
    // under the whole force without a push. Pick roll (-1 to 1) changes
    // the speed of the wound string under a resting palm.
    void pluck(double forceNewtons, double metresFromBridge, double releaseSeconds,
               double strokeMetresPerSecond = 0.0, bool opposedPlanes = false,
               double heldShare = 0.0,
               double contactStiffnessNewtonsPerMetre = contactStiffness,
               double wrapScrapeScale = 1.0,
               double strokeSeed = 0.0,
               double pickTransient = 0.0,
               double pickJitter = 0.0, double pickRoll = 0.0) noexcept;
    // The spring between the hand and the string: fitted with the stroke
    // (StratPerformer's heldShare and pushRatio) to the attacks of two Strats
    // recorded direct. 400 and 1600 N/m leave the neck pickup's first swing
    // after the release at 0.57 and 0.75 of the largest that follows (0.71
    // here, the recordings 0.86 and 0.90) and the first 260 ms 3.0 and 3.2 dB
    // off one of them in third octaves (2.7 here).
    static constexpr double contactStiffness = 800.0;

    // Where a wound string's wraps loss is stated.
    static constexpr double wrapHz = 2800.0;

    // Measured reference shortening in metres for the swing along the
    // top. The B and high E scale it by their bending length in prepare().
    static const double inPlaneShortening;
    // The share of an open string's loss that goes per second rather than
    // per round trip, wound and plain (StratString.cpp).
    static const double woundPerSecondShare;
    static const double plainPerSecondShare;
    // What a fretted string's loss is multiplied by, the finger behind the
    // fret taking its share (StratString.cpp).
    static const double fretFingerLoss;
    // Where the string ends on the wood: the shape of each of its modes
    // under this string's fret, the nut's if open (StratBody).
    const StratBody::Port& fretPort() const noexcept { return bodyPort; }

    // One sample on a guitar of its own; writes the string's velocity (m/s)
    // under each tap, toward the poles and along the top.
    void process(std::array<float, tapCount>& towardPoles,
                 std::array<float, tapCount>& alongTop) noexcept;
    // The same sample in two halves, so that strings sharing a neck meet at
    // it: arrive() returns the velocity of the wave arriving at the fret
    // toward the poles, and leave() reflects it off the fret moving at the
    // neck's velocity there (StratBody::velocityAt) and finishes the sample.
    float arrive() noexcept;
    void leave(float neckVelocity, std::array<float, tapCount>& towardPoles,
               std::array<float, tapCount>& alongTop, bool readMiddle = true) noexcept;
    // The latest stroke set the swing along the top against its own.
    bool planesOpposed() const noexcept { return topDrive < 0.0f; }
    // A release or its high-passed tail is still driving the string.
    bool isDriven() const noexcept
    {
        return pickArrestRemaining > 0 || stickRemaining > 0 || releasePosition < releaseLength
            || blockedForce != 0.0 || topBlockedForce != 0.0 || pendingTopForce != 0.0
            || fingerActive || pressPosition < pressLength
            || openJoinPending || fretContactRamp > 0;
    }

    // Waveguide characteristic impedance sqrt(T mu) at the current tension.
    double impedance() const noexcept { return characteristicImpedance; }
    // For a microphone over the strings (StringMic), after leave(): metres
    // along the string a rail sample, and each plane's velocity (m/s) every
    // `stride` rail samples from the saddle to the fret end, at most
    // `maxPoints` of them; returns how many it wrote.
    double metresPerSample() const noexcept
    {
        return leftLength == leftTarget ? settledSpacing : movingSpacing;
    }
    int velocities(float* towardPoles, float* alongTop, int stride, int maxPoints) const noexcept
    {
        if (stride <= 0 || maxPoints <= 0 || !towardPoles || !alongTop)
            return 0;
        const int count = leftLength / stride + 1;
        const int points = count < maxPoints ? count : maxPoints;
        // Split at each wrap. A group of four microphone points reads
        // the two rails in opposite directions, with the same gain
        // and the same sum per point as the single reads at the ends.
        using protocodus::dsp::math::Float4;
        const float gain = arrestGain;
        const Float4 scale = Float4::Splat(gain);
        int r = (write - 1) & railMask;
        int l = (write - 1 + leftOffset) & railMask;
        for (int i = 0; i < points;)
        {
            // Points before r would pass below 0 or l past the rail's end.
            const int toEnd = (r < railMask - l ? r : railMask - l) / stride + 1;
            const int run = points - i < toEnd ? points - i : toEnd;
            const float* pr = poles.right.data() + r;
            const float* pl = poles.left.data() + l;
            const float* tr = top.right.data() + r;
            const float* tl = top.left.data() + l;
            int j = 0;
            if (stride == 1)
            {
                const auto take = [&](const float* right, const float* left) {
                    const Float4 v = Float4::Load(right - 3);
                    return scale * (Float4::Of(v[3], v[2], v[1], v[0]) + Float4::Load(left));
                };
                for (; j + 4 <= run; j += 4)
                {
                    take(pr - j, pl + j).Store(towardPoles + i + j);
                    take(tr - j, tl + j).Store(alongTop + i + j);
                }
            }
            else if (stride == 2)
            {
                const auto take = [&](const float* right, const float* left) {
                    const Float4 a = Float4::Load(right - 3), b = Float4::Load(right - 7);
                    const Float4 c = Float4::Load(left), d = Float4::Load(left + 4);
                    return scale * (Float4::Of(a[3], a[1], b[3], b[1]) + Float4::Of(c[0], c[2], d[0], d[2]));
                };
                // The two loads span eight cells to read offsets 0,
                // 2, 4, 6. Only do this when another point follows,
                // so even the unused eighth cell precedes the wrap.
                for (; j + 4 < run; j += 4)
                {
                    take(pr - 2 * j, pl + 2 * j).Store(towardPoles + i + j);
                    take(tr - 2 * j, tl + 2 * j).Store(alongTop + i + j);
                }
            }
            for (; j < run; ++j)
            {
                towardPoles[i + j] = gain * (pr[-j * stride] + pl[j * stride]);
                alongTop[i + j] = gain * (tr[-j * stride] + tl[j * stride]);
            }
            i += run;
            if (i == points)
                break; // an arbitrarily large stride can give just one point
            r = (r - run * stride) & railMask;
            l = (l + run * stride) & railMask;
        }
        return points;
    }
    // How far a force held at the latest pluck's point bends the speaking
    // length aside at a point (metres from the bridge), at rest: the
    // deflected rest that a pluck's held force leaves out of the rails.
    double restingDeflection(double forceNewtons, double atMetres) const noexcept;

    // The dispersion section count and its coefficient for the current
    // stiffness, exposed for the tuning check.
    static constexpr int dispersionSections = 4;
    static double allpassPhaseDelay(double omega, double coefficient) noexcept;
    static double allpassPhaseDelay(double omega, double sine, double cosine,
                                    double coefficient) noexcept;
    // The loss filter k (1 + zero z^-1) / (1 + pole z^-1).
    static double lossPhaseDelay(double omega, double zero, double pole) noexcept;
    static double lossPhaseDelay(double omega, double sine, double cosine,
                                 double zero, double pole) noexcept;
    float lossFilterGain() const noexcept { return lossGain; }
    float lossFilterZero() const noexcept { return lossZero; }
    float lossFilterPole() const noexcept { return lossPole; }

private:
    static constexpr int railSize = 8192;
    static constexpr int railMask = railSize - 1;
    // Rail L slot for position s is write + leftOffset + s.
    static constexpr int leftOffset = 8;

    struct Tap
    {
        int base = 1;
        float weight[4] {0.0f, 1.0f, 0.0f, 0.0f};
    };
    static Tap tapAt(double position) noexcept;
    // The fret end reads once per round trip, so its interpolator's top-end
    // loss adds to the string's on every trip: seventh order keeps it under
    // 4 dB/s on the high E at 8 kHz (third order loses 75, more than the
    // string's own 37).
    protocodus::dsp::filters::Lagrange7TapPair fretTap;

    struct LoopTap
    {
        // When the physical aperture is wider than the eight-sample
        // stencil, keep the three cubic reads at their actual positions.
        bool wide = false;
        Tap center {}, near {}, far {};
        int base = 3;
        float weight[8] {0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    };
    static LoopTap pickupTapAt(double position, double halfApertureSamples, double maxPosition) noexcept;

    // One plane of the swing: its rails and its fret end's filter states.
    struct Plane
    {
        float lossInput = 0.0f;
        float lossState = 0.0f;
        float wrapState = 0.0f;
        std::array<float, dispersionSections> allpassState {};
        float dcMean = 0.0f;
        double historySum = 0.0;
        std::array<float, railSize> right {};
        std::array<float, railSize> left {};
    };
    // Writes the fret's reflection onto the left rail.
    void leaveFret(Plane& plane, float reflected) noexcept;
    // Where the left rail grew this sample, -1 if it did not.
    int skipped = -1;
    float arrivingAtNeck = 0.0f;
    float activeFretReflect = -1.0f;
    float activeNeckCoupling = 1.0f;

    void designDispersion(double stiffnessNow, double f0) noexcept;
    double positionSamples(double metres) const noexcept;
    float readRight(const Plane& plane, const Tap& tap) const noexcept;
    float readLeft(const Plane& plane, const Tap& tap) const noexcept;
    void readPickupPair(const LoopTap& tap, float& towardPoles, float& alongTop) const noexcept;
    void clearLeft(int fromPosition, int toPosition) noexcept;
    void clearRight(int fromPosition, int toPosition) noexcept;
    void inject(Plane& plane, const Tap& at, float velocity) noexcept;
    struct Crown
    {
        double metres = 0.0;
        double clearance = 0.0;
        double displacement = 0.0;
        double lineShare = 0.0;
        double stiffness = 0.0;
        double a = 0.0, b = 0.0;
        double dt = 0.0;
        int position = 0; // zero outside the speaking string
    };
    Crown crown {};
    void meetCrown(float fretMotion) noexcept;

    // Every damper on both planes.
    void damp() noexcept;

    double sampleRate = 48000.0;
    const Construction* spec = nullptr;
    int stringIdx = 0;
    int write = 0;

    // Fret end.
    double fret = 0.0;
    double fundamental = 0.0;
    double intonedOpen = scaleMetres;
    double saddleSetback = 0.0;
    double restPitch = 1.0;
    double samplesPerMetre = 0.0;
    double characteristicImpedance = 0.0;
    void updateMicSpacing(double speakingMetres) noexcept;
    double movingSpacing = 0.0, settledSpacing = 0.0;
    int leftLength = 0;       // rail L, integer
    int leftTarget = 0;       // where a glide is taking it
    // The whole loop in samples less the fret-end filters' phase delay;
    // rail R is read at loopDelay - leftLength.
    double baseLoopDelay = 0.0;
    double damperDelay = 0.0;
    double loopDelay = 0.0;
    double loopDelayTarget = 0.0;
    double loopDelayStep = 0.0;
    int rampRemaining = 0;
    int rampSamples = controlPeriod;
    bool tuned = false;
    // What the last full setTuning was given and left (setTuning's skip);
    // a tension of -1 asks for the next one in full.
    double tunedTension = -1.0;
    int tunedLeftLength = -1;
    // The in-plane length difference at the supports, then its
    // round-trip delay at the current wave speed.
    double shorteningMetres = 0.0;
    double topShortfall = 0.0;

    // Tension modulation, the twang of a hard pluck: the swinging string
    // stretches and its tension rises with its energy, so the loop shortens by
    // stretchSamplesPerJoule times that energy, measured every control period
    // and ramped between.
    double stretchSamplesPerJoule = 0.0;
    double stretchStiffness = 0.0;
    double stretch = 0.0;
    double stretchStep = 0.0;
    int stretchCountdown = 0;
    // The last historyLength arrivals at the bridge, as running sums of the
    // samples (Plane::historySum) and of their squares, recounted every so
    // often.
    double historySquares = 0.0;
    float dcPole = 0.0f;
    float dcBleed = 0.0f;
    int historyLength = 0;
    int recountCountdown = 0;
    void measureStretch() noexcept;

    // The loop filter through the open string's measured losses, with the
    // per-second share scaled to the current trip's time.
    void designLoss(double share) noexcept;
    double designedLossShare = -1.0;
    float lossGain = 1.0f;
    float pickLossGain = 1.0f;
    double pickLossRemaining = 0.0;
    float lossZero = 0.0f;
    float lossPole = 0.0f;
    // The wraps: a one-pole lowpass (1 - p) / (1 - p z^-1), unity at DC.
    float wrapPole = 0.0f;
    // The guitar process() plays on.
    StratBody ownBody;
    StratBody::Port bodyPort {};
    // Off the fret, the finger's end: the share of an arriving wave it
    // sends back inverted, (R - Z) / (R + Z).
    bool lifted = false;
    float fingerEnd = 0.0f;
    float fretContact = 1.0f;
    float fretContactStep = 0.0f;
    int fretContactRamp = 0;
    // Smooth impedance-matched drain before joining open string length after
    // leaving a lifted fretted note.
    bool openJoinPending = false;
    int openJoinWaitRemaining = 0;
    int openJoinFadeRemaining = 0;
    int openJoinFadeLength = 0;
    int openJoinDrainRemaining = 0;
    double openJoinTension = 1.0;
    void finishOpenJoin() noexcept;
    // The yielding fret's phase delay at the fundamental, samples: the loop
    // takes it out so a fretted note stays in tune, and the plane along the
    // top, whose fret does not yield, puts it back.
    double neckDelay = 0.0;
    double neckPhaseDelay(double omega) const noexcept;
    double designedStiffness = -1.0;
    float allpassCoefficient = 0.0f;
    float openDispersion = 0.0f;
    double openDispersionHz = -1.0;

    std::array<double, tapCount> tapMetres {};
    std::array<LoopTap, tapCount> taps {};

    struct Damper
    {
        double metres = 0.0;
        double resistance = 0.0;
        double width = 0.0;
        int position = 0; // the first sample point it covers
        int count = 1;
        float absorption = 0.0f; // live per-sample absorption
        float targetAbsorption = 0.0f;
        float absorptionStep = 0.0f;
        int absorptionRamp = 0;
        // A point between two samples: its share of the next one, which it
        // reads and loads with the current one in proportion.
        float next = 0.0f;
    };
    std::array<Damper, damperCount> dampers {};

    // The pick's force as a step the release ramps through, injected at the
    // pick into both rails. It is high-passed far below any string's
    // fundamental so a finished release leaves nothing to carry.
    double pickMetres = 0.13;
    Tap pick {};
    double force = 0.0;
    float topDrive = 1.0f; // the latest stroke's sense along the top, +-1
    double forceStart = 0.0;
    double forceEnd = 0.0;
    int releaseLength = 0;
    int releasePosition = 0;
    double releaseRate = 1.0;
    double releaseLead = 0.0; // fraction of the slip sample already spent releasing
    // While the pick carries the string: its speed, the force the string
    // slips at, the force before the contact, and the release to follow.
    int pickArrestLength = 0;
    int pickArrestRemaining = 0;
    float arrestGain = 1.0f;
    void bakePickArrest() noexcept;
    int stickRemaining = 0;
    double contact = 0.0;
    double stickSpeed = 0.0;
    double stickLimit = 0.0;
    double stickBase = 0.0;
    double stickRelease = 0.0;
    double activeContactStiffness = contactStiffness;
    double activeWrapScrape = 1.0;
    std::uint32_t pickBaseNoiseState = 0u;
    std::uint32_t pickStrokeNoiseState = 0u;
    float pickNoiseBlend = 0.0f;
    float pickHpPole = 0.59f;
    std::array<double, 4> pickNoise {};
    double pickNoiseTick = 0.0;
    double noiseAtSlip(double ageSamples) noexcept;
    // The wound string sliding under the heel after the pick lets go.
    struct PalmContact
    {
        protocodus::dsp::filters::Biquad texture {};
        std::uint32_t seed = 0;
        float previous = 0.0f, current = 0.0f;
        float phase = 0.0f, step = 0.0f;
        float depth = 0.0f;
        int remaining = 0;
    } palm;
    float palmLoss(float mean) noexcept;
    float pickHpX1 = 0.0f;
    float pickHpY1 = 0.0f;
    float pickHpY2 = 0.0f;
    protocodus::dsp::filters::OnePole pickTopCap {};
    double pickTransientDepth = 0.0;
    // Geometry and band limit of this release, fixed at slip.
    double edgeGain = 1.0;
    double clickEnd = 0.5;
    double clickGain = 1.0;
    double scrapeCycles = 0.0;
    double pickScrapeJitter = 1.0;
    double pickClickJitter = 1.0;
    void startRelease(double from, double to, double seconds) noexcept;
    void updatePickOverlaps() noexcept;
    std::array<double, 3> pickOverlap {};
    std::array<float, tapCount> coilPickOverlap {};
    std::array<float, 3> injected {};
    double forceHeld = 0.0;
    double blockedForce = 0.0;
    // Each stroke's tilt applies only to that stroke's force change. The
    // previous stroke's high-pass tail keeps its own direction when the
    // next pick turns; pendingTopForce completes an interrupted old contact
    // in its old direction before the next one starts.
    double topBlockedForce = 0.0;
    double pendingTopForce = 0.0;
    double blockCoefficient = 0.0;
    void placeDampers() noexcept;
    void placeDampers(double lastUsable) noexcept;
    double damperPhaseDelay(double omega) const noexcept;
    void updateDamperTuning() noexcept;
    double lastUsablePosition() const noexcept;

    // The fretting finger: its rubbing force, and the fret end's press.
    float fingerForce() noexcept;
    bool fingerActive = false;
    double fingerMetres = 0.0;
    Tap fingerTap {};
    float rubSpeed = 0.0f, rubTarget = 0.0f, rubStep = 0.0f;
    float rubNewtons = 0.0f;
    int rubRemaining = 0;
    double rubPhase = 0.0;
    static constexpr std::uint32_t rubNoiseSeed = 0x2545F491u;
    std::uint32_t rubNoise = rubNoiseSeed; // xorshift32
    float rubRough = 0.0f, rubRoughNext = 0.0f;
    double roughClock = 0.0, roughStep = 1.0;
    float rubbing() noexcept;
    float nextRough(float last) noexcept;
    double pressDepth = 0.0;
    double pressLanding = 0.0;
    int pressPosition = 0, pressLength = 0;
    float roughPole = 0.0f;
    protocodus::dsp::filters::OnePole rubLp1 {}, rubLp2 {};

    // Toward the poles: the plane the pick's contact is solved in, the
    // stretch measured on and the pickup's distance follows (kept after hot
    // scalars for L1 data-cache locality).
    Plane poles;
    Plane top;
};

} // namespace electry
