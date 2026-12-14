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
    int pointStride(int string) const noexcept { return stride[static_cast<size_t>(string)]; }

    // One sample of one string's points, after its leave(): `points` of each
    // plane's velocity (m/s, toward the poles and along the top), every
    // pointStride() rail samples from the saddle, metresPerSample along the
    // string a rail sample.
    void add(int string, const float* towardPoles, const float* alongTop, int points,
             double metresPerSample) noexcept;
    // The same, with the velocities written in place beforehand, to
    // towardPolesSlot(string) and alongTopSlot(string), maxPoints each.
    float* towardPolesSlot(int string) noexcept { return lines[static_cast<size_t>(string)].heldZ[static_cast<size_t>(lane)].data(); }
    float* alongTopSlot(int string) noexcept { return lines[static_cast<size_t>(string)].heldY[static_cast<size_t>(lane)].data(); }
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
    // Four samples' sources go to the air together, each entry a four-lane
    // multiply-add. A source reaches the microphone 8 cm away at the
    // earliest, 10 samples at 44.1 kHz, so a block is in the ring before
    // the first of its samples is due (design() holds every delay to a
    // block at rates under 17 kHz, where 8 cm is less).
    static constexpr int block = 4;
    static constexpr int ringSize = 2048; // over 0.8 m at 384 kHz
    static constexpr int ringMask = ringSize - 1;
    static constexpr int images = 2;      // the string and its image in the top
    static constexpr int sources = images * maxPoints;
    // Each source reaches the two samples either side of its delay.
    static constexpr int entries = 2 * sources;

    void design(int string, double metresPerPoint, int points) noexcept;
    void designWood() noexcept;
    // Sends a string's staged samples to the air, `head` being the ring's
    // place for the block's first sample.
    void scatter(int string, int head) noexcept;
    struct Line;
    // Makes the block's sources from the velocities add() kept, lane by
    // lane in the order they came, as add() would have made them a sample
    // at a time: done four samples at once, each source's four lanes are
    // one vector.
    void stage(Line& line) const noexcept;

    // One string's sources: each point and its image. A source's sample is
    // its velocities and their derivatives weighted (n near, f far; z toward
    // the poles, y along the top); the air takes it at its delay, split
    // between two samples. Entries are kept in the order of the samples
    // they reach: each of a run of samples (`bins` of them from firstSlot)
    // sums its own.
    struct Entry
    {
        std::uint32_t staged = 0; // the source's first lane in `staged`
        float weight = 0.0f;
    };
    struct Line
    {
        std::array<float, sources> nz {}, ny {}, fz {}, fy {};
        // A block's samples of each source, its four lanes together.
        std::array<float, sources * block> staged {};
        // A block's velocities of each point as add() was given them, lane
        // by lane, and how many points each lane had.
        std::array<std::array<float, maxPoints>, block> heldZ {}, heldY {};
        std::array<int, block> held {};
        std::array<Entry, entries> entry {};
        static_assert(entries <= 65535 && ringSize <= 65535);
        std::array<std::uint16_t, ringSize + 1> binStart {};
        std::array<std::uint16_t, maxPoints> lastSlot {};
        int firstSlot = 0;
        int bins = 0;
        std::array<float, maxPoints> lastZ {}, lastY {};
        double designedMetres = 0.0; // metres a point the weights were made for
        int previousPoints = 0;     // potentially nonzero prefix of the last staged block
        int designedPoints = 0;
        unsigned staging = 0;        // the block's lanes add() has held
        bool primed = false;         // lastZ and lastY hold the previous sample
    };

    std::array<Line, stringCount> lines {};
    // design()'s working space, kept here rather than on the audio thread's stack.
    std::array<int, sources> slot {};
    std::array<float, sources> split {};
    std::array<int, ringSize> fill {};
    // The air: block - 1 more slots past the end take a block's last lanes
    // where it runs over, and are folded back onto the start.
    std::array<float, ringSize + block - 1> ring {};
    int head = 0;
    int lane = 0; // the sample within the block
    double rate = 48000.0;
    std::array<int, stringCount> stride {};
    double lastRing = 0.0;
    bool primedOut = false;

    // The wood, saddle to nut, a point every eightieth of the scale (8 mm).
    static constexpr int woodPoints = 81;
    static constexpr int woodModes = StratBody::shapedCount;
    // Mode by mode, a lane a point, rounded up to whole Float4s (the
    // points past the nut have no shape and no weight).
    static constexpr int woodLanes = (woodPoints + 3) / 4 * 4;
    std::array<std::array<float, woodLanes>, woodModes> woodShape {};
    std::array<float, woodLanes> woodNear {}, woodFar {}, woodLast {}, woodSource {};
    std::array<float, woodPoints> woodSplit {};
    std::array<int, woodPoints> woodSlot {};
    bool woodPrimed = false;
};

inline void StringMic::prepare(double stringRate) noexcept
{
    rate = sanitizeSampleRate(stringRate);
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
            // The body: 1-3/4 in thick (spec); about 28 cm across under the
            // strings between the saddles and the neck pocket (estimate,
            // between the waist and the horns of a Stratocaster's outline);
            // its middle 9 mm to the guard (StringMic::design), the guard
            // 2.3 mm (estimate) and half the body under the strings.
            halfWidth = 0.14;
            halfDepth = 0.5 * 1.75 * inch;
            below = 0.009 + 0.0023 + halfDepth;
        }
        else
        {
            // The neck: 1.650 in wide at the nut and about 2.2 in at the
            // 21st fret (spec, Fender's American Standard), 22 mm deep with
            // its fingerboard (estimate, a "C" profile's 0.82 to 0.90 in),
            // its middle 3 mm (an ordinary action over the frets, estimate)
            // and half its depth under the strings.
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
        delay = delay < 1.0 ? 1.0 : delay;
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

inline void StringMic::addWood(const float* modeVelocity) noexcept
{
    using protocodus::dsp::math::Float4;
    using protocodus::dsp::math::MulAdd;
    // Four points at a time, each lane the scalar sum's arithmetic in its
    // order (MulAdd, so a compiler contracting `v += s * m` contracts these
    // alike).
    const Float4 perSecond = Float4::Splat(static_cast<float>(rate));
    for (int p = 0; p < woodLanes; p += 4)
    {
        Float4 v = Float4::Splat(0.0f);
        for (int m = 0; m < woodModes; ++m)
            v = MulAdd(v, Float4::Load(woodShape[static_cast<size_t>(m)].data() + p), Float4::Splat(modeVelocity[m]));
        const Float4 a = woodPrimed ? (v - Float4::Load(woodLast.data() + p)) * perSecond : Float4::Splat(0.0f);
        v.Store(woodLast.data() + p);
        MulAdd(Float4::Load(woodNear.data() + p) * v, Float4::Load(woodFar.data() + p), a).Store(woodSource.data() + p);
    }
    for (int p = 0; p < woodPoints; ++p)
    {
        const size_t q = static_cast<size_t>(p);
        const float source = woodSource[q];
        // next() reads `head` this sample: a delay of d samples lands d on.
        ring[static_cast<size_t>((head + woodSlot[q]) & ringMask)] += (1.0f - woodSplit[q]) * source;
        ring[static_cast<size_t>((head + woodSlot[q] + 1) & ringMask)] += woodSplit[q] * source;
    }
    woodPrimed = true;
}

inline void StringMic::reset() noexcept
{
    ring.fill(0.0f);
    head = 0;
    lane = 0;
    lastRing = 0.0;
    primedOut = false;
    woodLast.fill(0.0f);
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
            delay = delay < block ? block : delay;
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
    // Every source's two entries, bin by bin.
    line.firstSlot = lowest;
    line.bins = highest - lowest + 1;
    for (int b = 0; b <= line.bins; ++b)
        line.binStart[static_cast<size_t>(b)] = 0;
    for (int i = 0; i < images; ++i)
        for (int p = 0; p < points; ++p)
        {
            const int b = slot[static_cast<size_t>(i * maxPoints + p)] - lowest;
            ++line.binStart[static_cast<size_t>(b + 1)];
            ++line.binStart[static_cast<size_t>(b + 2)];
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
            Entry& now = line.entry[static_cast<size_t>(fill[static_cast<size_t>(b)]++)];
            Entry& later = line.entry[static_cast<size_t>(fill[static_cast<size_t>(b + 1)]++)];
            now = {static_cast<std::uint32_t>(q * block), 1.0f - split[q]};
            later = {static_cast<std::uint32_t>(q * block), split[q]};
        }
    line.designedMetres = metresPerPoint;
    line.designedPoints = points;
    line.previousPoints = points;
}

inline void StringMic::stage(Line& line) const noexcept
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
    float* staged = line.staged.data();
    const int points = line.held[0];
    if (line.staging == (1u << block) - 1 && line.held[1] == points && line.held[2] == points
        && line.held[3] == points)
    {
        // Every lane held, each with the same points: each lane's derivative
        // is taken from the lane before, the first's from the last block.
        // MulAdd, so that a compiler contracting the scalar loop's
        // multiply-adds contracts these alike.
        // Four points at a time the lanes are the points, a row each sample,
        // and the sources are made a sample at a time as add() would; the
        // two rows of sources are then turned to a source's four samples.
        const float* z[block] = {line.heldZ[0].data(), line.heldZ[1].data(), line.heldZ[2].data(),
                                 line.heldZ[3].data()};
        const float* y[block] = {line.heldY[0].data(), line.heldY[1].data(), line.heldY[2].data(),
                                 line.heldY[3].data()};
        const Float4 perLane = Float4::Splat(perSecond);
        int p = 0;
        for (; p + 4 <= points; p += 4)
        {
            const int q = maxPoints + p;
            const Float4 nzp = Float4::Load(nz + p), nyp = Float4::Load(ny + p);
            const Float4 fzp = Float4::Load(fz + p), fyp = Float4::Load(fy + p);
            const Float4 nzq = Float4::Load(nz + q), nyq = Float4::Load(ny + q);
            const Float4 fzq = Float4::Load(fz + q), fyq = Float4::Load(fy + q);
            Float4 beforeZ = Float4::Load(lastZ + p), beforeY = Float4::Load(lastY + p);
            Float4 near[block], image[block];
            for (int l = 0; l < block; ++l)
            {
                const Float4 vz = Float4::Load(z[l] + p), vy = Float4::Load(y[l] + p);
                const Float4 az = (vz - beforeZ) * perLane;
                const Float4 ay = (vy - beforeY) * perLane;
                near[l] = MulAdd(MulAdd(MulAdd(nzp * vz, nyp, vy), fzp, az), fyp, ay);
                image[l] = MulAdd(MulAdd(MulAdd(nzq * vz, nyq, vy), fzq, az), fyq, ay);
                beforeZ = vz;
                beforeY = vy;
            }
            beforeZ.Store(lastZ + p);
            beforeY.Store(lastY + p);
            protocodus::dsp::math::Transpose4x4(near[0], near[1], near[2], near[3]);
            protocodus::dsp::math::Transpose4x4(image[0], image[1], image[2], image[3]);
            for (int j = 0; j < 4; ++j)
            {
                near[j].Store(staged + (p + j) * block);
                image[j].Store(staged + (q + j) * block);
            }
        }
        for (; p < points; ++p)
        {
            const int q = maxPoints + p;
            for (int l = 0; l < block; ++l)
            {
                const float vz = z[l][p], vy = y[l][p];
                const float az = (vz - lastZ[p]) * perSecond;
                const float ay = (vy - lastY[p]) * perSecond;
                staged[p * block + l] = nz[p] * vz + ny[p] * vy + fz[p] * az + fy[p] * ay;
                staged[q * block + l] = nz[q] * vz + ny[q] * vy + fz[q] * az + fy[q] * ay;
                lastZ[p] = vz;
                lastY[p] = vy;
            }
        }
        // Outside the previous block's span both the staged sources and
        // their derivative histories are already zero.
        for (int p = points; p < line.previousPoints; ++p)
        {
            for (int l = 0; l < block; ++l)
            {
                staged[p * block + l] = 0.0f;
                staged[(maxPoints + p) * block + l] = 0.0f;
            }
            lastZ[p] = 0.0f;
            lastY[p] = 0.0f;
        }
        line.previousPoints = points;
        return;
    }
    line.previousPoints = designed;
    // Otherwise a sample at a time, as add() came. A lane add() did not
    // hold (the string came to rest within the block, or the block was sent
    // early) is silent and leaves the last velocities as they were. Past a
    // lane's points the string is still (past a fret): silent, and its
    // points start again from rest.
    for (int l = 0; l < block; ++l)
    {
        if ((line.staging & (1u << l)) == 0)
        {
            for (int p = 0; p < designed; ++p)
            {
                staged[p * block + l] = 0.0f;
                staged[(maxPoints + p) * block + l] = 0.0f;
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
            staged[p * block + l] = nz[p] * vz + ny[p] * vy + fz[p] * az + fy[p] * ay;
            staged[q * block + l] = nz[q] * vz + ny[q] * vy + fz[q] * az + fy[q] * ay;
            lastZ[p] = vz;
            lastY[p] = vy;
        }
        for (int p = count; p < designed; ++p)
        {
            staged[p * block + l] = 0.0f;
            staged[(maxPoints + p) * block + l] = 0.0f;
            lastZ[p] = 0.0f;
            lastY[p] = 0.0f;
        }
    }
}

inline void StringMic::scatter(int string, int at) noexcept
{
    using protocodus::dsp::math::Float4;
    Line& line = lines[static_cast<size_t>(string)];
    if (line.staging == 0)
        return;
    stage(line);
    const int last = line.lastSlot[static_cast<size_t>(line.previousPoints - 1)];
    const int bins = last + 1 - line.firstSlot;
    line.staging = 0;
    const float* staged = line.staged.data();
    const Entry* entry = line.entry.data();
    const auto* start = line.binStart.data();
    float* air = ring.data();
    // Adjacent bins overlap by three samples. Carry those lanes in a
    // register instead of reloading a four-float window immediately after
    // a shifted store. Finish the window at wrap before restarting at 0,
    // preserving the ring extension and each sample's summation order.
    int b = 0;
    while (b < bins)
    {
        const int offset = (at + line.firstSlot + b) & ringMask;
        const int end = protocodus::dsp::math::Min(bins, b + ringSize - offset);
        float* to = air + offset;
        Float4 window = Float4::Load(to);
        for (;;)
        {
            Float4 sum = Float4::Splat(0.0f);
            for (int e = start[b]; e < start[b + 1]; ++e)
                sum += Float4::Splat(entry[e].weight) * Float4::Load(staged + entry[e].staged);
            window += sum;
            if (++b == end)
                break;
            *to++ = window[0];
            window = Float4::Of(window[1], window[2], window[3], to[3]);
        }
        window.Store(to);
    }
    for (int j = 0; j < block - 1; ++j)
    {
        ring[static_cast<size_t>(j)] += ring[static_cast<size_t>(ringSize + j)];
        ring[static_cast<size_t>(ringSize + j)] = 0.0f;
    }
}

inline void StringMic::add(int string, const float* towardPoles, const float* alongTop, int points,
                           double metresPerSample) noexcept
{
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
    if (++lane == block)
    {
        lane = 0;
        const int at = (head - block) & ringMask;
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
