// The microphone over the strings (StringMic) against the exact retarded
// integral, worked out here independently in complex amplitudes: a string
// held in one standing wave, sin(n pi x / L) cos(w t), toward the poles or
// along the top, and the pressure it makes at the microphone, string and
// image, near and far terms, every point's own delay R / c,
//   P = sum over string and image of the integral over x of
//       rho a^2 / 2 cos(T) V sin(n pi x / L) e^(-i w R / c)
//       [ i w e^(-i w / 2 fs) / R^2  -  w^2 e^(-i w / fs) / (c R) ] dx,
// by the trapezoid rule on 20000 intervals. The two factors e^(-i w / 2 fs)
// and e^(-i w / fs) are the half sample and the sample the microphone's
// backward differences lag its near and far terms by, as its header says;
// everything else it must get right: the geometry, the delays, the image,
// the weights and the sum over its points.
#include "DSP/StringMic.h"
#include "DSP/StratEngine.h"
#include "DSP/StratBody.h"

#include <cmath>
#include <complex>
#include <cstdio>
#include <limits>
#include <memory>
#include <vector>

namespace
{
int failures = 0;

void check(bool condition, const char* what)
{
    if (!condition)
    {
        ++failures;
        std::printf("FAIL: %s\n", what);
    }
}

constexpr double pi = 3.14159265358979323846;
constexpr double rho = 1.204, c = 343.2;
constexpr double inch = 0.0254;
constexpr double gauge[6] = {0.046 * inch, 0.036 * inch, 0.026 * inch, 0.017 * inch, 0.013 * inch, 0.010 * inch};
constexpr double micAlong = 0.10, micHeight = 0.08, topDepth = 0.009;
constexpr double saddleSpread = 0.0524, nutSpread = 0.035, scale = 0.6477;

struct Case
{
    const char* name;
    int string;
    double rate;
    double metresPerSample; // along the string a rail sample
    int mode;
    double hz;
    bool towardPoles;
};

std::complex<double> exact(const Case& k, double length)
{
    using C = std::complex<double>;
    const double w = 2.0 * pi * k.hz;
    const double a = 0.5 * gauge[k.string];
    const int intervals = 20000;
    C sum = 0.0;
    for (int j = 0; j <= intervals; ++j)
    {
        const double x = length * j / intervals;
        const double y = (k.string - 2.5) / 5.0 * (saddleSpread + (nutSpread - saddleSpread) * x / scale);
        const double shape = std::sin(k.mode * pi * x / length);
        C here = 0.0;
        for (int image = 0; image < 2; ++image)
        {
            const double dz = image == 0 ? micHeight : micHeight + 2.0 * topDepth;
            const double dx = micAlong - x, dy = -y;
            const double r = std::sqrt(dx * dx + dy * dy + dz * dz);
            const double cosT = k.towardPoles ? (image == 0 ? -dz / r : dz / r) : dy / r;
            const C near = C(0.0, w) * std::exp(C(0.0, -w / (2.0 * k.rate))) / (r * r);
            const C far = -w * w * std::exp(C(0.0, -w / k.rate)) / (c * r);
            here += rho * a * a / 2.0 * cosT * shape * std::exp(C(0.0, -w * r / c)) * (near + far);
        }
        sum += (j == 0 || j == intervals ? 0.5 : 1.0) * here;
    }
    return sum * (length / intervals);
}

// Drives the microphone with the standing wave and fits the pressure's
// steady state at the drive's frequency.
std::complex<double> measured(const Case& k, double& length)
{
    auto mic = std::make_unique<electry::StringMic>();
    mic->prepare(k.rate);
    const int stride = mic->pointStride(k.string);
    const double spacing = k.metresPerSample * stride;
    const int points = static_cast<int>(scale / spacing) + 1;
    length = (points - 1) * spacing;
    std::vector<float> wave(static_cast<size_t>(points)), still(static_cast<size_t>(points), 0.0f);
    std::vector<double> shape(static_cast<size_t>(points));
    for (int p = 0; p < points; ++p)
        shape[static_cast<size_t>(p)] = std::sin(k.mode * pi * p * spacing / length);
    const double w = 2.0 * pi * k.hz / k.rate;
    const int settle = static_cast<int>(0.05 * k.rate), total = settle + static_cast<int>(0.2 * k.rate);
    double cc = 0.0, ss = 0.0, cs = 0.0, pc = 0.0, ps = 0.0;
    for (int t = 0; t < total; ++t)
    {
        const double drive = std::cos(w * t);
        for (int p = 0; p < points; ++p)
            wave[static_cast<size_t>(p)] = static_cast<float>(shape[static_cast<size_t>(p)] * drive);
        if (k.towardPoles)
            mic->add(k.string, wave.data(), still.data(), points, k.metresPerSample);
        else
            mic->add(k.string, still.data(), wave.data(), points, k.metresPerSample);
        const double pressure = mic->next();
        if (t < settle)
            continue;
        const double co = std::cos(w * t), si = std::sin(w * t);
        cc += co * co;
        ss += si * si;
        cs += co * si;
        pc += pressure * co;
        ps += pressure * si;
    }
    // pressure = A cos + B sin = Re((A - iB) e^(iwt)).
    const double det = cc * ss - cs * cs;
    const double A = (pc * ss - ps * cs) / det, B = (ps * cc - pc * cs) / det;
    return {A, -B};
}

void run(const Case& k)
{
    double length = 0.0;
    const std::complex<double> got = measured(k, length);
    const std::complex<double> want = exact(k, length);
    const double db = 20.0 * std::log10(std::abs(got) / std::abs(want));
    const double degrees = std::arg(got / want) * 180.0 / pi;
    std::printf("%-34s %+.3f dB %+.2f deg (%.3g Pa per m/s)\n", k.name, db, degrees, std::abs(want));
    // What the microphone's header allows besides the two lags: its linear
    // interpolation of each delay loses cos(w / 2) at worst (0.47 dB at
    // 5 kHz at 48 kHz) and its two differences sin(w / 2) / (w / 2) each
    // (0.16 dB each there), 0.78 dB together; the phase of the
    // interpolation is within 0.3 degrees of the delay's at 5 kHz.
    char what[160];
    std::snprintf(what, sizeof what, "%s: level within 0.8 dB of the exact integral", k.name);
    check(std::fabs(db) <= 0.8, what);
    std::snprintf(what, sizeof what, "%s: phase within 1 degree of the exact integral", k.name);
    check(std::fabs(degrees) <= 1.0, what);
}
// The wood (StringMic::addWood) against the same retarded integral over a
// line of the neck and body, saddle to nut, each StratBody mode alone in
// steady motion: the body 1-3/4 in thick and 0.28 m across up to the 16th
// fret, its middle 9 + 2.3 mm + half its thickness under the strings; the
// neck 1.650 in wide at the nut and 2.2 in at the 21st fret, 22 mm deep,
// its middle 3 + 11 mm under them; a cross section moving square to its
// width as a line of dipoles of moment pi (b^2 + b c) v, no image.
std::complex<double> exactWood(int mode, double hz, double rate)
{
    using C = std::complex<double>;
    const double w = 2.0 * pi * hz;
    const double joint = scale * std::pow(2.0, -16.0 / 12.0), fret21 = scale * std::pow(2.0, -21.0 / 12.0);
    const int intervals = 20000;
    C sum = 0.0;
    for (int j = 0; j <= intervals; ++j)
    {
        const double x = scale * j / intervals;
        const bool body = x < joint;
        const double b = body ? 0.14 : 0.5 * inch * (1.650 + 0.55 * (scale - x) / (scale - fret21));
        const double cc = body ? 0.5 * 1.75 * inch : 0.011;
        const double below = body ? 0.009 + 0.0023 + cc : 0.003 + cc;
        const double dx = micAlong - x, dz = micHeight + below;
        const double r = std::sqrt(dx * dx + dz * dz);
        const double cosT = -dz / r;
        const C near = C(0.0, w) * std::exp(C(0.0, -w / (2.0 * rate))) / (r * r);
        const C far = -w * w * std::exp(C(0.0, -w / rate)) / (c * r);
        const double v = electry::StratBody::shape(mode, x / scale, 0.0);
        sum += (j == 0 || j == intervals ? 0.5 : 1.0)
            * (rho * (b * b + b * cc) / 4.0 * cosT * v * std::exp(C(0.0, -w * r / c)) * (near + far));
    }
    return sum * (scale / intervals);
}

void runWood(int mode, double hz, double rate)
{
    auto mic = std::make_unique<electry::StringMic>();
    mic->prepare(rate);
    const double w = 2.0 * pi * hz / rate;
    const int settle = static_cast<int>(0.05 * rate), total = settle + static_cast<int>(0.2 * rate);
    double cc = 0.0, ss = 0.0, cs = 0.0, pc = 0.0, ps = 0.0;
    for (int t = 0; t < total; ++t)
    {
        float velocity[electry::StratBody::shapedCount] {};
        velocity[mode] = static_cast<float>(std::cos(w * t));
        mic->addWood(velocity);
        const double pressure = mic->next();
        if (t < settle)
            continue;
        const double co = std::cos(w * t), si = std::sin(w * t);
        cc += co * co;
        ss += si * si;
        cs += co * si;
        pc += pressure * co;
        ps += pressure * si;
    }
    const double det = cc * ss - cs * cs;
    const std::complex<double> got {(pc * ss - ps * cs) / det, -(ps * cc - pc * cs) / det};
    const std::complex<double> want = exactWood(mode, hz, rate);
    const double db = 20.0 * std::log10(std::abs(got) / std::abs(want));
    const double degrees = std::arg(got / want) * 180.0 / pi;
    std::printf("wood mode %d, %4.0f Hz at %.0f kHz      %+.3f dB %+.2f deg (%.3g Pa per m/s)\n", mode, hz,
                rate / 1000.0, db, degrees, std::abs(want));
    // 81 points against 20000 intervals: the step from body to neck falls
    // between two of them (0.15 dB and 0.5 degrees at 432 Hz).
    char what[160];
    std::snprintf(what, sizeof what, "wood mode %d at %.0f Hz: level within 0.3 dB of the exact integral", mode, hz);
    check(std::fabs(db) <= 0.3, what);
    std::snprintf(what, sizeof what, "wood mode %d at %.0f Hz: phase within 1 degree of the exact integral", mode, hz);
    check(std::fabs(degrees) <= 1.0, what);
}
void checkRetune()
{
    // One point near the old end moves. Shorten the speaking length and
    // change the wave speed mid-block. With all velocities now zero, no
    // acceleration from that old point can return when the string grows.
    auto mic = std::make_unique<electry::StringMic>();
    for (bool reset : {false, true})
    {
        mic->prepare(48000.0);
        float z[80] {}, y[80] {};
        z[72] = 0.1f;
        mic->add(0, z, y, 80, 0.002);
        mic->next();
        if (reset)
        {
            mic->reset();
            mic->prepare(48000.0);
        }
        z[72] = 0.0f;
        for (int n = 0; n < 128; ++n)
        {
            mic->add(0, z, y, 32, 0.0021);
            mic->next();
        }
        bool quiet = true;
        for (int n = 0; n < 128; ++n)
        {
            mic->add(0, z, y, 80, 0.002);
            quiet = mic->next() == 0.0 && quiet;
        }
        check(quiet, "reopened end has no stale acceleration");
    }

    mic->prepare(384000.0);
    auto s = std::make_unique<electry::StratString>();
    s->prepare(384000.0, 0, 128);
    s->pluck(0.5, 0.1, 0.0008);
    std::array<float, 3> poles {}, top {};
    std::array<float, electry::StringMic::maxPoints> z {}, y {};
    for (int n = 0; n < 512; ++n)
        s->process(poles, top);
    const int initialPoints = s->velocities(z.data(), y.data(), mic->pointStride(0),
                                            static_cast<int>(z.size()));
    s->setTuning(0.0, 1.4);
    check(s->velocities(z.data(), y.data(), mic->pointStride(0), static_cast<int>(z.size())) == initialPoints,
          "changing wave speed preserves the live radiating points before the split has moved");
    for (double ratio : {1.4, 16.0, 1.0})
    {
        s->setTuning(0.0, ratio);
        bool inRange = true;
        double previous = s->metresPerSample();
        int gridChanges = 0;
        for (int n = 0; n < 4096; ++n)
        {
            s->process(poles, top);
            const int stride = mic->pointStride(0);
            const int points = s->velocities(z.data(), y.data(), stride, static_cast<int>(z.size()));
            const double spacing = s->metresPerSample();
            if (spacing != previous)
                ++gridChanges;
            previous = spacing;
            inRange = inRange && (points - 1) * stride * s->metresPerSample() <= s->fretMetres(0.0) + 1e-12;
        }
        check(inRange, "mic points stay on the physical string through a bend");
        check(gridChanges <= 1, "mic grid changes only at the destination of a split walk");
    }
    // A held tone must not develop a pressure spike as the moving
    // sources return to their resting positions on a whole-tone release.
    for (int factor : {1, 4})
        for (int index : {0, 5})
        {
            auto bent = std::make_unique<electry::StratEngine>();
            bent->prepare(96000.0);
            bent->setOversampling(factor);
            bent->pluck(index, 0.5, 0.10, 0.0008);
            const auto peak = [&]() {
                float jack[2048], air[2048];
                bent->process(jack, air, 2048);
                float value = 0.0f;
                for (float v : air)
                {
                    if (!std::isfinite(v))
                        return -1.0f;
                    if (std::abs(v) > value)
                        value = std::abs(v);
                }
                return value;
            };
            for (int i = 0; i < 5; ++i)
                peak();
            bent->setBend(index, std::exp2(2.0 / 12.0));
            peak();
            const float held = peak();
            bent->setBend(index, 1.0);
            const float released = peak();
            check(held > 0.0f && released > 0.0f && released < 1.5f * held,
                  "whole-tone bend release keeps the mic peak within 3.6 dB of the held note");
        }

    auto engine = std::make_unique<electry::StratEngine>();
    engine->prepare(96000.0);
    engine->setOversampling(4);
    engine->pluck(0, 0.5, 0.10, 0.0008);
    float jack[2048], air[2048];
    engine->process(jack, air, 2048);
    engine->setBend(0, 4.0);
    engine->process(jack, air, 2048);
    bool audible = false;
    for (float v : air)
        audible = audible || std::abs(v) > 0.0f;
    check(audible, "mic still sounds after a large bend at 384 kHz");
}

// Read each selected point independently as a two-point grid, which
// exercises the scalar tail even where the full grid takes four at a time.
void checkRailReads()
{
    auto s = std::make_unique<electry::StratString>();
    s->prepare(192000.0, 0, 64);
    s->pluck(0.75, 0.13, 0.0007);
    std::array<float, 3> poles {}, top {};
    std::array<float, electry::StringMic::maxPoints> z {}, y {};
    bool same = true;
    int checked = 0;
    for (int n = 0; n < 16640; ++n)
    {
        if (n == 7950)
            s->pluck(-0.4, 0.09, 0.0008);
        s->process(poles, top);
        // Include both sides of each 8192-cell rail wrap.
        if (n % 199 != 0 && (n + 16) % 8192 > 32)
            continue;
        for (int stride : {1, 2, 4})
        {
            for (int limit : {4, 5, 6, 9, 12, 1151})
            {
                z[static_cast<size_t>(limit)] = y[static_cast<size_t>(limit)] = 17.0f;
                const int points = s->velocities(z.data(), y.data(), stride, limit);
                same = same && points > 0 && points <= limit
                    && z[static_cast<size_t>(limit)] == 17.0f && y[static_cast<size_t>(limit)] == 17.0f;
                for (int k = 0; k < points; ++k)
                {
                    float a[2] {}, b[2] {};
                    const int count = s->velocities(a, b, k > 0 ? k * stride : 1, 2);
                    const int last = k > 0 ? 1 : 0;
                    same = same && count > last && z[static_cast<size_t>(k)] == a[last]
                                && y[static_cast<size_t>(k)] == b[last];
                    if (a[last] != 0.0f && b[last] != 0.0f)
                        ++checked;
                }
            }
        }
    }
    check(checked > 1000 && same, "all microphone points match both rails through wraps and a new stroke");
    check(s->velocities(z.data(), y.data(), 0, 12) == 0
          && s->velocities(z.data(), y.data(), -1, 12) == 0
          && s->velocities(z.data(), y.data(), 2, -1) == 0
          && s->velocities(nullptr, y.data(), 1, 8) == 0
          && s->velocities(z.data(), nullptr, 1, 8) == 0
          && s->velocities(z.data(), y.data(), std::numeric_limits<int>::max(), 12) == 1,
          "invalid or empty microphone grids are safe");
}

// Shortening a string on a fixed grid gives exactly the same radiation
// as leaving the unused part at rest. Include points closer to the mic
// than the saddle and repeat across an air-ring wrap.
// Small tuning changes intentionally reuse weights while playing. A reset
// must make the next take independent of the tuning on the previous take.
void checkResetGrid()
{
    auto fresh = std::make_unique<electry::StringMic>();
    auto used = std::make_unique<electry::StringMic>();
    fresh->prepare(48000.0);
    used->prepare(48000.0);
    constexpr int length = 192;
    float z[length] {}, y[length] {};
    for (int n = 0; n < 128; ++n)
    {
        used->add(0, z, y, length, 0.002);
        used->next();
    }
    used->reset();
    bool same = true;
    for (int n = 0; n < 512; ++n)
    {
        for (int p = 0; p < length; ++p)
            z[p] = 0.0001f * ((n + p) % 17);
        fresh->add(0, z, y, length, 0.002001);
        used->add(0, z, y, length, 0.002001);
        if (fresh->next() != used->next()) same = false;
    }
    check(same, "a reset rebuilds the microphone grid even for a small detune");
}

void checkShortenedGrid()
{
    auto full = std::make_unique<electry::StringMic>();
    auto shortGrid = std::make_unique<electry::StringMic>();
    full->prepare(48000.0);
    shortGrid->prepare(48000.0);
    constexpr int length = 192;
    float z[length] {}, y[length] {};
    bool same = true;
    for (int points : {length, 40, 4, 176, 8, length})
        for (int n = 0; n < 512; ++n)
        {
            // Come to rest before shortening so the reference has no
            // acceleration left at the removed points.
            for (int p = 0; p < points; ++p)
                z[p] = n == 511 ? 0.0f : 0.0001f * ((n + p) % 17);
            shortGrid->add(0, z, y, points, 0.002);
            full->add(0, z, y, length, 0.002);
            if (shortGrid->next() != full->next())
                same = false;
        }
    check(same, "a shortened microphone grid matches a silent tail sample for sample");
}

void checkBoundsAndLowRates()
{
    static_assert(alignof(electry::StringMic) <= 8,
                  "StringMic must stay within 8-byte alignment for phdsp64 targets");
    auto mic = std::make_unique<electry::StringMic>();
    mic->prepare(48000.0);
    check(mic->pointStride(-1) == 1 && mic->pointStride(99) == 1,
          "out-of-range pointStride returns safe fallback");
    check(mic->towardPolesSlot(-1) == nullptr && mic->towardPolesSlot(99) == nullptr,
          "out-of-range towardPolesSlot returns nullptr");
    check(mic->alongTopSlot(-1) == nullptr && mic->alongTopSlot(99) == nullptr,
          "out-of-range alongTopSlot returns nullptr");
    mic->add(-1, nullptr, nullptr, 16, 0.002);
    mic->add(99, 16, 0.002);
    mic->addWood(nullptr);
    float dummy[4] {0.0f, 0.0f, 0.0f, 0.0f};
    mic->add(0, nullptr, dummy, 4, 0.002);
    mic->add(0, dummy, nullptr, 4, 0.002);
    check(std::isfinite(mic->next()), "invalid StringMic calls leave output finite");

    for (const double sr : {8000.0, 16000.0})
    {
        mic->prepare(sr);
        float z[64] {}, y[64] {}, wood[electry::StratBody::shapedCount] {0.001f, -0.0005f, 0.0002f};
        for (int n = 0; n < 128; ++n)
        {
            z[0] = n == 0 ? 0.01f : 0.0f;
            mic->addWood(wood);
            mic->add(0, z, y, 64, 0.01);
            const double p = mic->next();
            check(std::isfinite(p), "low sample-rate StringMic stays finite");
        }
    }
}
} // namespace

int main()
{
    checkRailReads();
    checkShortenedGrid();
    checkResetGrid();
    checkRetune();
    // The strings' rail spacing at their open pitches: twice the scale a
    // period, over the rate.
    const double lowE = 2.0 * scale * 82.41, a = 2.0 * scale * 110.0, highE = 2.0 * scale * 329.63;
    const Case cases[] = {
        {"low E, mode 1, 200 Hz, toward poles", 0, 48000.0, lowE / 48000.0, 1, 200.0, true},
        {"low E, mode 3, 1 kHz, toward poles", 0, 48000.0, lowE / 48000.0, 3, 1000.0, true},
        {"low E, mode 2, 700 Hz, along top", 0, 48000.0, lowE / 48000.0, 2, 700.0, false},
        {"high E, mode 2, 2 kHz, along top", 5, 48000.0, highE / 48000.0, 2, 2000.0, false},
        {"high E, mode 10, 5 kHz, toward poles", 5, 48000.0, highE / 48000.0, 10, 5000.0, true},
        {"A at 96 kHz, mode 2, 3 kHz, poles", 1, 96000.0, a / 96000.0, 2, 3000.0, true},
    };
    for (const Case& k : cases)
        run(k);
    runWood(0, 190.0, 48000.0);
    runWood(1, 235.0, 48000.0);
    runWood(2, 432.0, 48000.0);
    runWood(2, 2000.0, 96000.0);
    checkBoundsAndLowRates();
    if (failures == 0)
        std::printf("PASS: the microphone hears the exact retarded integral\n");
    return failures == 0 ? 0 : 1;
}
