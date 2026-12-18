#pragma once

#include "DspCompatibility.h"
#include "StratString.h"

#include <array>
#include <cstdint>

namespace electry
{
// A microphone over the strings: the air the strings themselves push, as a
// studio's close microphone hears it, apart from the coils. It stands 8 cm
// above the strings over the middle pickup, 0.10 m from the saddles, on the
// strings' centre line: the owner chose that place by ear from three
// (2026-12-10, Docs/decisions.md).
//
// Each string is a line of dipoles. A cylinder of radius a moving across its
// axis at velocity v moves the air round it as the potential
// phi = -v a^2 cos(theta) / r, a line of dipoles of moment 2 pi a^2 v per
// metre, so a length dl of it gives at distance R
//   p = rho a^2 / 2 cos(T) [ v'(t - R/c) / R^2 + v''(t - R/c) / (c R) ] dl,
// T between its motion and the line to the microphone: the near term's
// incompressible flow and the far term's sound. The guitar's top under the
// strings is a rigid plane, so each string has an image as far below it,
// moving the same way along the top and the other way toward the poles.
//
// Every point of every string is a source carried to the microphone by its
// own delay, R / c: the supersonic high E (427 m/s) radiates as a line, and
// the subsonic strings cancel along their length but at their ends, as
// strings do.
//
// The wood radiates too (addWood), in StratBody's three measured modes: the
// strings drive them at their frets and feel them back there, and here the
// neck and the body under the strings push the air as they move. Along the
// scale every point of the wood moves square to the fretboard at
// sum_k shape_k(along, 0) w_k (StratBody), and a length dl of it is a line
// of dipoles as a string is, of moment pi (b^2 + b c) v dl for a cross
// section of half-width b across the motion and half-depth c along it: the
// added mass of an elliptic cylinder moving along its c axis, rho pi b^2,
// with the wood it displaces, pi b c (a circle, b = c = a, gives a string's
// 2 pi a^2). So the same p as a string's with a^2 = (b^2 + b c) / 2, and no
// image: the wood is the surface the strings' images stand in for. Left out:
// the twist across the neck (a quadrupole, unmeasured on the body), the body
// behind the saddles (no shape measured there), the broad 130 Hz mode (no
// shape) and the body's finite length (every point radiates as part of an
// endless line) (README, Known gaps).
//
// v' and v'' are backward differences, so the near term lags half a sample
// and the far term a whole one; the delays are linearly interpolated. With
// those two lags, a standing wave's pressure matches the exact retarded
// integral within 0.64 dB and 0.2 degrees up to 5 kHz at 48 kHz
// (Electry.StringMic): the differences' and the interpolation's droop.
class StringMic
{
public:
    static constexpr int stringCount = 6;
    // Points a string can have. pointStride leaves fewer than
    // 56 kHz (1 + v / c) rail samples a second a point, v the open string's
    // speed; over the string slackened to a quarter of its tension, the
    // longest the engine sounds, that is 56000 (1 + v / c) 0.648 / (v / 2)
    // points: 891 for the low E, the most.
    static constexpr int maxPoints = 1152;

    // The rate the strings run at (StratEngine's string rate). The
    // microphone runs at it too: taken at the host's rate instead, the
    // strings' ultrasound would fold back, and the far term's v'' lifts it
    // by 12 dB an octave (5 dB louder at 2x, 2026-12-10).
    void prepare(double stringRate) noexcept;
    // Clears the air; the strings' last velocities are taken again on the
    // next sample, so a microphone switched on mid-note starts clean.
    void reset() noexcept;
    // Rail samples between two of a string's points. A point's sound reaches
    // the microphone (1 + c_string / c) times its spacing in rail samples
    // after its neighbour's at most, toward either end, so the points also
    // hear, all together, what the string carries at the rate of that
    // spacing: at the open string's speed it is kept at or above 28 kHz,
    // past the 2x and 4x decimators. At 44.1 or 48 kHz every rail sample is a
    // point, and the high E's 21.4 kHz is in the band (README, Known gaps).
    int pointStride(int string) const noexcept
    {
        return (string >= 0 && string < stringCount) ? stride[static_cast<size_t>(string)] : 1;
    }

    // One sample of one string's points, after its leave(): `points` of each
    // plane's velocity (m/s, toward the poles and along the top), every
    // pointStride() rail samples from the saddle, metresPerSample along the
    // string a rail sample.
    void add(int string, const float* towardPoles, const float* alongTop, int points,
             double metresPerSample) noexcept;
    // The same, with the velocities written in place beforehand, to
    // towardPolesSlot(string) and alongTopSlot(string), maxPoints each.
    float* towardPolesSlot(int string) noexcept
    {
        if (string < 0 || string >= stringCount)
            return nullptr;
        return lines[static_cast<size_t>(string)].heldZ[static_cast<size_t>(lane)].data();
    }
    float* alongTopSlot(int string) noexcept
    {
        if (string < 0 || string >= stringCount)
            return nullptr;
        return lines[static_cast<size_t>(string)].heldY[static_cast<size_t>(lane)].data();
    }
    void add(int string, int points, double metresPerSample) noexcept;
    // One sample of the wood: StratBody's shaped modes' velocities
    // (StratBody::modeVelocity), after its move(); before next().
    void addWood(const float* modeVelocity) noexcept;

    // The sound pressure at the microphone this sample, pascals; call once a
    // sample after every string's add().
    double next() noexcept;

    // Where the microphone stands, metres: from the saddles along the
    // strings, across them from their centre line toward the high E, and
    // above them.
    static constexpr double alongMetres = 0.10;
    static constexpr double acrossMetres = 0.0;
    static constexpr double heightMetres = 0.08;

private:
    // Up to eight samples' sources go to the air together, each entry two
    // four-lane multiply-adds. At 44.1+ kHz the closest source (8 cm) is
    // 10+ samples away; at lower rates activeBlock drops to 4 or 1 so every
    // block enters the ring before its first sample is due.
    static constexpr int maxBlock = 8;
    static constexpr int ringSize = 2048; // over 0.8 m at 384 kHz
    static constexpr int ringMask = ringSize - 1;
    static constexpr int images = 2;      // the string and its image in the top
    static constexpr int sources = images * maxPoints;
    // One entry per source holds both interpolation weights for adjacent bins.
    static constexpr int entries = sources;

    void design(int string, double metresPerPoint, int points) noexcept;
    void designWood() noexcept;
    // Sends a string's staged samples to the air, `head` being the ring's
    // place for the block's first sample.
    void scatter(int string, int head) noexcept;
    void scatterWood(int head) noexcept;
    void foldRingTail() noexcept;
    struct Line;
    // Makes the block's sources from the velocities add() kept, lane by
    // lane in the order they came, transposed to block-contiguous vectors in
    // the shared `staged` workspace.
    void stage(Line& line) noexcept;

    // One string's sources: each point and its image. A source's sample is
    // its velocities and their derivatives weighted (n near, f far; z toward
    // the poles, y along the top); the air splits it across two adjacent
    // samples with weights w0 = 1 - split and w1 = split. Entries are
    // bucketed by their first bin.
    struct Entry
    {
        std::uint32_t staged = 0; // the source's first lane in `staged`
        float w0 = 0.0f;
        float w1 = 0.0f;
    };
    struct Line
    {
        std::array<float, sources> nz {}, ny {}, fz {}, fy {};
        // A block's velocities of each point as add() was given them, lane
        // by lane, and how many points each lane had.
        std::array<std::array<float, maxPoints>, maxBlock> heldZ {}, heldY {};
        std::array<int, maxBlock> held {};
        std::array<Entry, entries> entry {};
        static_assert(entries <= 65535 && ringSize <= 65535);
        std::array<std::uint16_t, ringSize + 1> binStart {};
        std::array<std::uint16_t, maxPoints> lastSlot {};
        int firstSlot = 0;
        int bins = 0;
        std::array<float, maxPoints> lastZ {}, lastY {};
        double designedMetres = 0.0; // metres a point the weights were made for
        int previousPoints = 0;      // potentially nonzero prefix of the last staged block
        int designedPoints = 0;
        unsigned staging = 0;        // the block's lanes add() has held
        bool primed = false;         // lastZ and lastY hold the previous sample
    };

    std::array<Line, stringCount> lines {};
    // Shared scratch for stage() + design() (kept off the audio stack and out of each Line).
    std::array<float, sources * maxBlock> staged {};
    std::array<int, sources> slot {};
    std::array<float, sources> split {};
    std::array<int, ringSize> fill {};
    // The air: maxBlock - 1 extra slots past the end absorb block tail writes
    // when crossing ringSize and are folded back onto the start when wrapped.
    std::array<float, ringSize + maxBlock - 1> ring {};
    int activeBlock = 4;
    int head = 0;
    int lane = 0; // the sample within the block
    double rate = 48000.0;
    std::array<int, stringCount> stride {};
    double lastRing = 0.0;
    bool primedOut = false;

    // The wood, saddle to nut, a point every eightieth of the scale (8 mm).
    static constexpr int woodPoints = 81;
    static constexpr int woodModes = StratBody::shapedCount;
    std::array<std::array<float, woodPoints>, woodModes> woodShape {};
    std::array<float, woodPoints> woodNear {}, woodFar {}, woodLast {};
    std::array<float, woodPoints> woodSplit {};
    std::array<int, woodPoints> woodSlot {};
    std::array<std::array<float, woodModes>, maxBlock> woodHeld {};
    unsigned woodStaged = 0;
    bool woodPrimed = false;
};

inline void StringMic::prepare(double stringRate) noexcept
{
    rate = sanitizeSampleRate(stringRate);
    activeBlock = rate >= 35000.0 ? 8 : (rate >= 18000.0 ? 4 : 1);
    constexpr double c = 343.2; // air at 20 C, m/s (spec)
    for (int s = 0; s < stringCount; ++s)
    {
        // The open string's wave speed: twice its length a period.
        const double speed = 2.0 * StratString::scaleMetres * StratString::construction(s).openHz;
        int& points = stride[static_cast<size_t>(s)];
        points = 1;
        while (points < 8 && rate / (2 * points * (1.0 + speed / c)) >= 28000.0)
            points *= 2;
    }
    for (Line& line : lines)
        line.designedPoints = 0;
    designWood();
    reset();
}

inline void StringMic::designWood() noexcept
{
    constexpr double rho = 1.204, c = 343.2; // air at 20 C (spec)
    constexpr double scale = StratString::scaleMetres;
    constexpr double inch = 0.0254;
    // The neck meets the body at the 16th fret (spec, Fender's neck pocket).
    const double joint = scale * protocodus::dsp::math::Pow(2.0, -16.0 / 12.0);
    const double fret21 = scale * protocodus::dsp::math::Pow(2.0, -21.0 / 12.0);
    const double dl = scale / (woodPoints - 1);
    for (int p = 0; p < woodPoints; ++p)
    {
        const double x = p * dl; // from the saddles
        double halfWidth, halfDepth, below;
        if (x < joint)
        {
            halfWidth = 0.14;
            halfDepth = 0.5 * 1.75 * inch;
            below = 0.009 + 0.0023 + halfDepth;
        }
        else
        {
            const double toNut = (scale - x) / (scale - fret21);
            halfWidth = 0.5 * (1.650 * inch + (2.2 - 1.650) * inch * toNut);
            halfDepth = 0.011;
            below = 0.003 + halfDepth;
        }
        const double ends = (p == 0 || p == woodPoints - 1) ? 0.5 : 1.0;
        const double k = rho * (halfWidth * halfWidth + halfWidth * halfDepth) / 4.0 * dl * ends;
        const double dx = alongMetres - x, dy = acrossMetres, dz = heightMetres + below;
        const double r = protocodus::dsp::math::Sqrt(dx * dx + dy * dy + dz * dz);
        // Square to the fretboard, toward the poles, is down, away from the
        // microphone, as the strings' (StratString::leave's neck velocity).
        const double cosZ = -dz / r;
        double delay = r / c * rate;
        delay = delay < activeBlock ? activeBlock : delay;
        const int whole = static_cast<int>(delay);
        const size_t q = static_cast<size_t>(p);
        woodSlot[q] = whole;
        woodSplit[q] = static_cast<float>(delay - whole);
        woodNear[q] = static_cast<float>(k * cosZ / (r * r));
        woodFar[q] = static_cast<float>(k * cosZ / (c * r));
        for (int m = 0; m < woodModes; ++m)
            woodShape[static_cast<size_t>(m)][q] = static_cast<float>(StratBody::shape(m, x / scale, 0.0));
    }
}

inline void StringMic::foldRingTail() noexcept
{
    for (int j = 0; j < activeBlock - 1; ++j)
    {
        ring[static_cast<size_t>(j)] += ring[static_cast<size_t>(ringSize + j)];
        ring[static_cast<size_t>(ringSize + j)] = 0.0f;
    }
}

inline void StringMic::addWood(const float* modeVelocity) noexcept
{
    if (!modeVelocity)
        return;
    for (int m = 0; m < woodModes; ++m)
        woodHeld[static_cast<size_t>(lane)][static_cast<size_t>(m)]
            = isFinite(modeVelocity[m]) ? modeVelocity[m] : 0.0f;
    woodStaged |= 1u << lane;
}

inline void StringMic::scatterWood(int at) noexcept
{
    if (woodStaged == 0)
        return;
    using protocodus::dsp::math::Float4;
    using protocodus::dsp::math::MulAdd;
    const float perSecond = static_cast<float>(rate);
    const unsigned stagedMask = woodStaged;
    woodStaged = 0;
    const bool fullBlock = (stagedMask == (1u << activeBlock) - 1);
    float* air = ring.data();
    bool wrappedTail = false;

    if (activeBlock == 8 && fullBlock)
    {
        const Float4 m0Lo = Float4::Of(woodHeld[0][0], woodHeld[1][0], woodHeld[2][0], woodHeld[3][0]);
        const Float4 m0Hi = Float4::Of(woodHeld[4][0], woodHeld[5][0], woodHeld[6][0], woodHeld[7][0]);
        const Float4 m1Lo = Float4::Of(woodHeld[0][1], woodHeld[1][1], woodHeld[2][1], woodHeld[3][1]);
        const Float4 m1Hi = Float4::Of(woodHeld[4][1], woodHeld[5][1], woodHeld[6][1], woodHeld[7][1]);
        const Float4 m2Lo = Float4::Of(woodHeld[0][2], woodHeld[1][2], woodHeld[2][2], woodHeld[3][2]);
        const Float4 m2Hi = Float4::Of(woodHeld[4][2], woodHeld[5][2], woodHeld[6][2], woodHeld[7][2]);
        const Float4 perLane = Float4::Splat(perSecond);
        for (int p = 0; p < woodPoints; ++p)
        {
            const size_t q = static_cast<size_t>(p);
            const Float4 s0 = Float4::Splat(woodShape[0][q]);
            const Float4 s1 = Float4::Splat(woodShape[1][q]);
            const Float4 s2 = Float4::Splat(woodShape[2][q]);
            const Float4 vLo = MulAdd(MulAdd(s0 * m0Lo, s1, m1Lo), s2, m2Lo);
            const Float4 vHi = MulAdd(MulAdd(s0 * m0Hi, s1, m1Hi), s2, m2Hi);
            const Float4 prevLo = Float4::Of(woodLast[q], vLo[0], vLo[1], vLo[2]);
            const Float4 prevHi = Float4::Of(vLo[3], vHi[0], vHi[1], vHi[2]);
            Float4 aLo = (vLo - prevLo) * perLane;
            const Float4 aHi = (vHi - prevHi) * perLane;
            if (!woodPrimed)
                aLo = Float4::Of(0.0f, aLo[1], aLo[2], aLo[3]);
            woodLast[q] = vHi[3];
            const Float4 near = Float4::Splat(woodNear[q]);
            const Float4 far = Float4::Splat(woodFar[q]);
            const Float4 srcLo = MulAdd(near * vLo, far, aLo);
            const Float4 srcHi = MulAdd(near * vHi, far, aHi);
            const Float4 w1 = Float4::Splat(woodSplit[q]);
            const Float4 w0 = Float4::Splat(1.0f - woodSplit[q]);
            const int b0 = (at + woodSlot[q]) & ringMask;
            const int b1 = (b0 + 1) & ringMask;
            if (b0 > ringSize - 8 || b1 > ringSize - 8)
                wrappedTail = true;
            (Float4::Load(air + b0) + w0 * srcLo).Store(air + b0);
            (Float4::Load(air + b0 + 4) + w0 * srcHi).Store(air + b0 + 4);
            (Float4::Load(air + b1) + w1 * srcLo).Store(air + b1);
            (Float4::Load(air + b1 + 4) + w1 * srcHi).Store(air + b1 + 4);
        }
        woodPrimed = true;
    }
    else
    {
        for (int l = 0; l < activeBlock; ++l)
        {
            if ((stagedMask & (1u << l)) == 0)
                continue;
            const auto& mv = woodHeld[static_cast<size_t>(l)];
            for (int p = 0; p < woodPoints; ++p)
            {
                const size_t q = static_cast<size_t>(p);
                float v = 0.0f;
                for (int m = 0; m < woodModes; ++m)
                    v += woodShape[static_cast<size_t>(m)][q] * mv[static_cast<size_t>(m)];
                const float a = woodPrimed ? (v - woodLast[q]) * perSecond : 0.0f;
                woodLast[q] = v;
                const float src = woodNear[q] * v + woodFar[q] * a;
                const int b0 = (at + l + woodSlot[q]) & ringMask;
                const int b1 = (b0 + 1) & ringMask;
                air[b0] += (1.0f - woodSplit[q]) * src;
                air[b1] += woodSplit[q] * src;
            }
            woodPrimed = true;
        }
    }
    if (wrappedTail)
        foldRingTail();
}

inline void StringMic::reset() noexcept
{
    ring.fill(0.0f);
    head = 0;
    lane = 0;
    lastRing = 0.0;
    primedOut = false;
    woodLast.fill(0.0f);
    woodStaged = 0;
    woodPrimed = false;
    for (Line& line : lines)
    {
        line.lastZ.fill(0.0f);
        line.lastY.fill(0.0f);
        // A new take must not inherit the previous tuning through the
        // small-change tolerance in add(). Rebuild on the first input.
        line.designedPoints = line.previousPoints = 0;
        line.designedMetres = 0.0;
        line.primed = false;
        line.staging = 0;
    }
}

inline void StringMic::design(int string, double metresPerPoint, int points) noexcept
{
    Line& line = lines[static_cast<size_t>(string)];
    // Air at 20 C (spec): density, kg/m^3, and the speed of sound, m/s.
    constexpr double rho = 1.204, c = 343.2;
    // Fender's 10-46 set (StratString.cpp): the outer diameter pushes the
    // air, wraps and all (spec).
    constexpr double inch = 0.0254;
    constexpr double gauge[stringCount] = {0.046 * inch, 0.036 * inch, 0.026 * inch,
                                           0.017 * inch, 0.013 * inch, 0.010 * inch};
    // E to E across the saddles, 2-1/16 in (spec, Fender's American
    // Standard), and across the nut, 35 mm (estimate: a 1.650 in nut less
    // its edges).
    constexpr double saddleSpread = 0.0524, nutSpread = 0.035;
    // The strings stand 9 mm over the pickguard (estimate: the pickups'
    // poles sit 2 to 3 mm under them and the guard 6 to 7 mm under those);
    // over the neck the same plane stands in for the fingerboard.
    constexpr double topDepth = 0.009;
    const double a = 0.5 * gauge[string];
    const double k = rho * a * a / 2.0 * metresPerPoint;
    int lowest = ringSize, highest = 0;
    for (int p = 0; p < points; ++p)
    {
        const double x = p * metresPerPoint;
        const double spread = saddleSpread + (nutSpread - saddleSpread) * (x / StratString::scaleMetres);
        const double y = (string - 2.5) / 5.0 * spread;
        const double dx = alongMetres - x, dy = acrossMetres - y;
        for (int i = 0; i < images; ++i)
        {
            const double dz = i == 0 ? heightMetres : heightMetres + 2.0 * topDepth;
            const double r = protocodus::dsp::math::Sqrt(dx * dx + dy * dy + dz * dz);
            // Toward the poles is down, away from the microphone; the
            // image moves up.
            const double cosZ = i == 0 ? -dz / r : dz / r;
            const double cosY = dy / r;
            double delay = r / c * rate;
            delay = delay < activeBlock ? activeBlock : delay;
            const int whole = static_cast<int>(delay);
            const size_t q = static_cast<size_t>(i * maxPoints + p);
            slot[q] = whole;
            split[q] = static_cast<float>(delay - whole);
            line.nz[q] = static_cast<float>(k * cosZ / (r * r));
            line.ny[q] = static_cast<float>(k * cosY / (r * r));
            line.fz[q] = static_cast<float>(k * cosZ / (c * r));
            line.fy[q] = static_cast<float>(k * cosY / (c * r));
            lowest = whole < lowest ? whole : lowest;
            highest = whole + 1 > highest ? whole + 1 : highest;
        }
        // A shorter grid uses a prefix of these points. Both images
        // and both interpolation taps count, including earlier points
        // whose delays exceed this one's near the microphone.
        line.lastSlot[static_cast<size_t>(p)] = static_cast<std::uint16_t>(highest);
    }
    // A redesign at a shorter length discards the old fret end. When
    // these points return their derivative must start from rest, just
    // like the tail cleared in stage() for a fixed design.
    for (int p = points; p < line.designedPoints; ++p)
        line.lastZ[static_cast<size_t>(p)] = line.lastY[static_cast<size_t>(p)] = 0.0f;
    // One entry per source, bucketed at its primary delay bin.
    line.firstSlot = lowest;
    line.bins = highest - lowest + 1;
    for (int b = 0; b <= line.bins; ++b)
        line.binStart[static_cast<size_t>(b)] = 0;
    for (int i = 0; i < images; ++i)
        for (int p = 0; p < points; ++p)
        {
            const int b = slot[static_cast<size_t>(i * maxPoints + p)] - lowest;
            ++line.binStart[static_cast<size_t>(b + 1)];
        }
    for (int b = 0; b < line.bins; ++b)
        line.binStart[static_cast<size_t>(b + 1)] += line.binStart[static_cast<size_t>(b)];
    for (int b = 0; b < line.bins; ++b)
        fill[static_cast<size_t>(b)] = line.binStart[static_cast<size_t>(b)];
    for (int i = 0; i < images; ++i)
        for (int p = 0; p < points; ++p)
        {
            const size_t q = static_cast<size_t>(i * maxPoints + p);
            const int b = slot[q] - lowest;
            const float w1 = split[q];
            line.entry[static_cast<size_t>(fill[static_cast<size_t>(b)]++)]
                = {static_cast<std::uint32_t>(q * maxBlock), 1.0f - w1, w1};
        }
    line.designedMetres = metresPerPoint;
    line.designedPoints = points;
    line.previousPoints = points;
}

inline void StringMic::stage(Line& line) noexcept
{
    using protocodus::dsp::math::Float4;
    using protocodus::dsp::math::MulAdd;
    const float perSecond = static_cast<float>(rate);
    const int designed = line.designedPoints;
    const float* nz = line.nz.data();
    const float* ny = line.ny.data();
    const float* fz = line.fz.data();
    const float* fy = line.fy.data();
    float* lastZ = line.lastZ.data();
    float* lastY = line.lastY.data();
    float* stagedPtr = staged.data();
    const int points = line.held[0];
    bool uniformBlock = (line.staging == (1u << activeBlock) - 1);
    for (int l = 1; uniformBlock && l < activeBlock; ++l)
        uniformBlock = (line.held[static_cast<size_t>(l)] == points);

    if (uniformBlock && activeBlock >= 4)
    {
        const float* z[maxBlock] {};
        const float* y[maxBlock] {};
        for (int l = 0; l < activeBlock; ++l)
        {
            z[l] = line.heldZ[static_cast<size_t>(l)].data();
            y[l] = line.heldY[static_cast<size_t>(l)].data();
        }
        const Float4 perLane = Float4::Splat(perSecond);
        const int halves = activeBlock / 4;
        int p = 0;
        for (; p + 4 <= points; p += 4)
        {
            const int q = maxPoints + p;
            const Float4 nzp = Float4::Load(nz + p), nyp = Float4::Load(ny + p);
            const Float4 fzp = Float4::Load(fz + p), fyp = Float4::Load(fy + p);
            const Float4 nzq = Float4::Load(nz + q), nyq = Float4::Load(ny + q);
            const Float4 fzq = Float4::Load(fz + q), fyq = Float4::Load(fy + q);
            Float4 beforeZ = Float4::Load(lastZ + p), beforeY = Float4::Load(lastY + p);
            for (int h = 0; h < halves; ++h)
            {
                const int base = h * 4;
                Float4 near[4], image[4];
                for (int l = 0; l < 4; ++l)
                {
                    const Float4 vz = Float4::Load(z[base + l] + p);
                    const Float4 vy = Float4::Load(y[base + l] + p);
                    const Float4 az = (vz - beforeZ) * perLane;
                    const Float4 ay = (vy - beforeY) * perLane;
                    near[l] = MulAdd(MulAdd(MulAdd(nzp * vz, nyp, vy), fzp, az), fyp, ay);
                    image[l] = MulAdd(MulAdd(MulAdd(nzq * vz, nyq, vy), fzq, az), fyq, ay);
                    beforeZ = vz;
                    beforeY = vy;
                }
                protocodus::dsp::math::Transpose4x4(near[0], near[1], near[2], near[3]);
                protocodus::dsp::math::Transpose4x4(image[0], image[1], image[2], image[3]);
                for (int j = 0; j < 4; ++j)
                {
                    near[j].Store(stagedPtr + (p + j) * maxBlock + base);
                    image[j].Store(stagedPtr + (q + j) * maxBlock + base);
                }
            }
            beforeZ.Store(lastZ + p);
            beforeY.Store(lastY + p);
        }
        for (; p < points; ++p)
        {
            const int q = maxPoints + p;
            for (int l = 0; l < activeBlock; ++l)
            {
                const float vz = z[l][p], vy = y[l][p];
                const float az = (vz - lastZ[p]) * perSecond;
                const float ay = (vy - lastY[p]) * perSecond;
                stagedPtr[p * maxBlock + l] = nz[p] * vz + ny[p] * vy + fz[p] * az + fy[p] * ay;
                stagedPtr[q * maxBlock + l] = nz[q] * vz + ny[q] * vy + fz[q] * az + fy[q] * ay;
                lastZ[p] = vz;
                lastY[p] = vy;
            }
        }
        for (int pZero = points; pZero < line.previousPoints; ++pZero)
        {
            lastZ[pZero] = 0.0f;
            lastY[pZero] = 0.0f;
        }
        // Clear the full designed span in shared scratch so residual samples from
        // another string cannot bleed into entries at p >= points whose delay
        // slot falls within the active [firstSlot, lastSlot] span.
        for (int pZero = points; pZero < designed; ++pZero)
        {
            for (int l = 0; l < activeBlock; ++l)
            {
                stagedPtr[pZero * maxBlock + l] = 0.0f;
                stagedPtr[(maxPoints + pZero) * maxBlock + l] = 0.0f;
            }
        }
        line.previousPoints = points;
        return;
    }

    line.previousPoints = designed;
    for (int l = 0; l < activeBlock; ++l)
    {
        if ((line.staging & (1u << l)) == 0)
        {
            for (int p = 0; p < designed; ++p)
            {
                stagedPtr[p * maxBlock + l] = 0.0f;
                stagedPtr[(maxPoints + p) * maxBlock + l] = 0.0f;
            }
            continue;
        }
        const float* heldZ = line.heldZ[static_cast<size_t>(l)].data();
        const float* heldY = line.heldY[static_cast<size_t>(l)].data();
        const int count = line.held[static_cast<size_t>(l)];
        for (int p = 0; p < count; ++p)
        {
            const float vz = heldZ[p], vy = heldY[p];
            const float az = (vz - lastZ[p]) * perSecond;
            const float ay = (vy - lastY[p]) * perSecond;
            const int q = maxPoints + p;
            stagedPtr[p * maxBlock + l] = nz[p] * vz + ny[p] * vy + fz[p] * az + fy[p] * ay;
            stagedPtr[q * maxBlock + l] = nz[q] * vz + ny[q] * vy + fz[q] * az + fy[q] * ay;
            lastZ[p] = vz;
            lastY[p] = vy;
        }
        for (int p = count; p < designed; ++p)
        {
            stagedPtr[p * maxBlock + l] = 0.0f;
            stagedPtr[(maxPoints + p) * maxBlock + l] = 0.0f;
            lastZ[p] = 0.0f;
            lastY[p] = 0.0f;
        }
    }
}

inline void StringMic::scatter(int string, int at) noexcept
{
    using protocodus::dsp::math::Float4;
    using protocodus::dsp::math::MulAdd;
    Line& line = lines[static_cast<size_t>(string)];
    if (line.staging == 0)
        return;
    stage(line);
    if (line.previousPoints <= 0)
    {
        line.staging = 0;
        return;
    }
    const int last = line.lastSlot[static_cast<size_t>(line.previousPoints - 1)];
    const int bins = last + 1 - line.firstSlot;
    line.staging = 0;
    const float* stagedPtr = staged.data();
    const Entry* entry = line.entry.data();
    const auto* start = line.binStart.data();
    float* air = ring.data();
    bool wrappedTail = false;
    int b = 0;
    if (activeBlock == 8)
    {
        Float4 carryLo = Float4::Splat(0.0f);
        Float4 carryHi = Float4::Splat(0.0f);
        while (b < bins)
        {
            const int offset = (at + line.firstSlot + b) & ringMask;
            const int end = protocodus::dsp::math::Min(bins, b + ringSize - offset);
            if (offset + (end - b - 1) > ringSize - 8)
                wrappedTail = true;
            float* to = air + offset;
            Float4 winLo = Float4::Load(to);
            Float4 winHi = Float4::Load(to + 4);
            for (;;)
            {
                Float4 sum0Lo = carryLo;
                Float4 sum0Hi = carryHi;
                Float4 sum1Lo = Float4::Splat(0.0f);
                Float4 sum1Hi = Float4::Splat(0.0f);
                for (int e = start[b]; e < start[b + 1]; ++e)
                {
                    const float* sptr = stagedPtr + entry[e].staged;
                    const Float4 vLo = Float4::Load(sptr);
                    const Float4 vHi = Float4::Load(sptr + 4);
                    const Float4 w0 = Float4::Splat(entry[e].w0);
                    const Float4 w1 = Float4::Splat(entry[e].w1);
                    sum0Lo = MulAdd(sum0Lo, w0, vLo);
                    sum0Hi = MulAdd(sum0Hi, w0, vHi);
                    sum1Lo = MulAdd(sum1Lo, w1, vLo);
                    sum1Hi = MulAdd(sum1Hi, w1, vHi);
                }
                winLo += sum0Lo;
                winHi += sum0Hi;
                carryLo = sum1Lo;
                carryHi = sum1Hi;
                if (++b == end)
                    break;
                *to++ = winLo[0];
                winLo = Float4::Of(winLo[1], winLo[2], winLo[3], winHi[0]);
                winHi = Float4::Of(winHi[1], winHi[2], winHi[3], to[7]);
            }
            winLo.Store(to);
            winHi.Store(to + 4);
        }
    }
    else if (activeBlock == 4)
    {
        Float4 carry = Float4::Splat(0.0f);
        while (b < bins)
        {
            const int offset = (at + line.firstSlot + b) & ringMask;
            const int end = protocodus::dsp::math::Min(bins, b + ringSize - offset);
            if (offset + (end - b - 1) > ringSize - 4)
                wrappedTail = true;
            float* to = air + offset;
            Float4 window = Float4::Load(to);
            for (;;)
            {
                Float4 sum0 = carry;
                Float4 sum1 = Float4::Splat(0.0f);
                for (int e = start[b]; e < start[b + 1]; ++e)
                {
                    const Float4 v = Float4::Load(stagedPtr + entry[e].staged);
                    sum0 = MulAdd(sum0, Float4::Splat(entry[e].w0), v);
                    sum1 = MulAdd(sum1, Float4::Splat(entry[e].w1), v);
                }
                window += sum0;
                carry = sum1;
                if (++b == end)
                    break;
                *to++ = window[0];
                window = Float4::Of(window[1], window[2], window[3], to[3]);
            }
            window.Store(to);
        }
    }
    else
    {
        float carry = 0.0f;
        while (b < bins)
        {
            const int offset = (at + line.firstSlot + b) & ringMask;
            float sum0 = carry;
            float sum1 = 0.0f;
            for (int e = start[b]; e < start[b + 1]; ++e)
            {
                const float v = stagedPtr[entry[e].staged];
                sum0 += entry[e].w0 * v;
                sum1 += entry[e].w1 * v;
            }
            air[offset] += sum0;
            carry = sum1;
            ++b;
        }
    }
    if (wrappedTail)
        foldRingTail();
}

inline void StringMic::add(int string, const float* towardPoles, const float* alongTop, int points,
                           double metresPerSample) noexcept
{
    if (string < 0 || string >= stringCount || !towardPoles || !alongTop || points <= 0)
        return;
    points = points < maxPoints ? points : maxPoints;
    float* heldZ = towardPolesSlot(string);
    float* heldY = alongTopSlot(string);
    for (int p = 0; p < points; ++p)
    {
        heldZ[p] = towardPoles[p];
        heldY[p] = alongTop[p];
    }
    add(string, points, metresPerSample);
}

inline void StringMic::add(int string, int points, double metresPerSample) noexcept
{
    if (string < 0 || string >= stringCount)
        return;
    Line& line = lines[static_cast<size_t>(string)];
    const double metresPerPoint = metresPerSample * stride[static_cast<size_t>(string)];
    if (points <= 0 || !(metresPerPoint > 0.0) || !isFinite(metresPerPoint))
        return;
    points = points < maxPoints ? points : maxPoints;
    // The longest supported string (-12 frets) is two open lengths.
    // Even at 384 kHz this span fits the air ring, including the image
    // and both interpolation taps. Reject nonphysical extensions from
    // direct callers before constructing a delay table.
    constexpr double maxLength = 1.5; // metres, includes saddle setback
    if ((points - 1) * metresPerPoint > maxLength)
        points = 1 + static_cast<int>(maxLength / metresPerPoint);
    // A bend or the arm moves each point along the string as the wave speed
    // changes; the weights follow once a point at the nut has moved 0.6 mm.
    // The block's earlier samples leave with the weights they were made for
    // (stage() reads only the lanes before this one).
    if (points > line.designedPoints
        || protocodus::dsp::math::Abs(metresPerPoint - line.designedMetres) > 1.0e-3 * line.designedMetres)
    {
        scatter(string, (head - lane) & ringMask);
        design(string, metresPerPoint, points);
    }
    float* heldZ = line.heldZ[static_cast<size_t>(lane)].data();
    float* heldY = line.heldY[static_cast<size_t>(lane)].data();
    if (!line.primed)
    {
        // The first sample's derivative is 0.
        for (int p = 0; p < points; ++p)
        {
            line.lastZ[static_cast<size_t>(p)] = heldZ[p];
            line.lastY[static_cast<size_t>(p)] = heldY[p];
        }
        line.primed = true;
    }
    line.held[static_cast<size_t>(lane)] = points;
    line.staging |= 1u << lane;
}

inline double StringMic::next() noexcept
{
    const double arrived = ring[static_cast<size_t>(head)];
    ring[static_cast<size_t>(head)] = 0.0f;
    head = (head + 1) & ringMask;
    if (++lane == activeBlock)
    {
        lane = 0;
        const int at = (head - activeBlock) & ringMask;
        scatterWood(at);
        for (int s = 0; s < stringCount; ++s)
            scatter(s, at);
    }
    // The ring holds v and v' weighted; one more difference makes the
    // pressure's v' and v''.
    const double p = primedOut ? (arrived - lastRing) * rate : 0.0;
    lastRing = arrived;
    primedOut = true;
    return p;
}

} // namespace electry
