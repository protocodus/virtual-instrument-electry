// The guitar's wood (StratBody): what it yields under each string at the nut
// against Fleischer's readings, where its shapes put the dead and the live
// frets, two strings on it against the port equations solved in complex
// numbers, and that it only ever takes energy from the strings.
#include "DSP/StratBody.h"
#include "DSP/StratString.h"

#include <array>
#include <cmath>
#include <complex>
#include <cstdio>
#include <limits>

namespace
{
using electry::StratBody;

constexpr double pi = 3.14159265358979323846;

int failures = 0;

void check(bool condition, const char* what)
{
    if (!condition)
    {
        ++failures;
        std::printf("FAIL: %s\n", what);
    }
}

// How far along the open string a fret stops it, from the saddle.
double alongAt(double fret) { return std::pow(2.0, -fret / 12.0); }

double conductance(int mode, int string, double fret)
{
    const double shape = StratBody::port(string, alongAt(fret))[static_cast<size_t>(mode)];
    return shape * shape;
}

// The missing loss measured against the old 423 Hz neck below 160 Hz.
// Use the actual mode shapes and impedances so a future change in the
// measured modes cannot silently count the same loss again.
void testLowRegisterDecay()
{
    using electry::StratString;
    double sum = 0.0;
    int count = 0;
    for (int s = 0; s < StratBody::stringCount; ++s)
    {
        const auto& spec = StratString::construction(s);
        const double z = spec.kilogramsPerMetre * 2.0 * StratString::scaleMetres * spec.openHz;
        for (int fret = 0; fret <= 12; ++fret)
        {
            const double f = spec.openHz / alongAt(fret);
            if (f >= 160.0)
                break;
            const auto realPart = [f](double hz, double q, double peak) {
                const double x = q * (f / hz - hz / f);
                return peak / (1.0 + x * x);
            };
            double delta = -realPart(423.0, 9.6, 5.8e-3);
            for (int k = 0; k < StratBody::modeCount; ++k)
            {
                const auto& mode = StratBody::modes[static_cast<size_t>(k)];
                delta += realPart(mode.hz, mode.q, conductance(k, s, fret));
            }
            sum += 40.0 / std::log(10.0) * z * f * delta;
            ++count;
        }
    }
    std::printf("extra neck loss below 160 Hz: %.2f dB/s over %d notes\n", sum / count, count);
    // With the provisional 130 Hz broad mode retired (3.12.0, Docs/decisions.md
    // 2026-12-14), only Fleischer's three measured modes remain: about 1.1 dB/s
    // of the old 2.8 dB/s estimate. Three DI references confirmed the fuller
    // estimate made C3/D3/G2 fade faster than the real instruments.
    check(count == 21 && std::abs(sum / count - 1.08) < 0.1,
          "the three measured modes leave the low register its DI-matched sustain");
}

void testNut()
{
    // Fleischer, Beitraege zur Vibro- und Psychoakustik 2/01, Fig. 46: the
    // conductance at the nut under each string, low E to high E, at each
    // mode's peak, s/kg (the low E's and the high E's largest from his
    // text, where the plots clip). One shape with one twist cannot meet all
    // six strings of a mode; the worst it leaves is 0.005 s/kg, a third of
    // the largest reading.
    const double read[StratBody::shapedCount][StratBody::stringCount] = {
        {0.020, 0.016, 0.0121, 0.0107, 0.0135, 0.0087},
        {0.0, 0.002, 0.0024, 0.0042, 0.0068, 0.0133},
        {0.0065, 0.0074, 0.0079, 0.0124, 0.0135, 0.017},
    };
    double worst = 0.0;
    for (int k = 0; k < StratBody::shapedCount; ++k)
    {
        std::printf("%.0f Hz at the nut, s/kg:", StratBody::modes[static_cast<size_t>(k)].hz);
        for (int s = 0; s < StratBody::stringCount; ++s)
        {
            const double g = conductance(k, s, 0.0);
            std::printf(" %.4f (%.4f)", g, read[k][s]);
            worst = std::fmax(worst, std::fabs(g - read[k][s]));
        }
        std::printf("\n");
    }
    check(worst < 0.0055, "the nut yields under each string what was measured there");
    // The twist: the second bending's lower half favours the bass strings,
    // its upper half and the third bending the treble strings.
    check(conductance(0, 0, 0.0) > 2.0 * conductance(0, 5, 0.0)
              && conductance(1, 5, 0.0) > 5.0 * conductance(1, 0, 0.0)
              && conductance(2, 5, 0.0) > 1.5 * conductance(2, 0, 0.0),
          "each mode's twist favours the side it was measured on");
    // The broad mode is retired (3.12.0): it yields nothing under any fret.
    bool silent = StratBody::broadConductance == 0.0;
    for (int s = 0; s < StratBody::stringCount; ++s)
        for (double fret : {0.0, 7.0, 21.0})
            silent = silent && conductance(StratBody::shapedCount, s, fret) == 0.0;
    check(silent, "the retired broad mode yields nothing under any fret");
}

void testFrets()
{
    // Where each shape moves and where it rests, on the D string.
    const auto strongest = [](int mode, int string) {
        int best = 0;
        for (int fret = 1; fret <= 21; ++fret)
            if (conductance(mode, string, fret) > conductance(mode, string, best))
                best = fret;
        return best;
    };
    const auto quietest = [](int mode, int string, int from, int to) {
        int best = from;
        for (int fret = from; fret <= to; ++fret)
            if (conductance(mode, string, fret) < conductance(mode, string, best))
                best = fret;
        return best;
    };
    const auto strongestFrom = [](int mode, int string, int from, int to) {
        int best = from;
        for (int fret = from; fret <= to; ++fret)
            if (conductance(mode, string, fret) > conductance(mode, string, best))
                best = fret;
        return best;
    };
    const int low = strongest(0, 2), lowNode = quietest(0, 2, 6, 21);
    const int high = strongestFrom(2, 4, 5, 21), highNode = quietest(2, 4, 0, 8);
    std::printf("190 Hz on the D string: strongest at fret %d (%.4f s/kg, the nut %.4f), "
                "at rest at fret %d\n",
                low, conductance(0, 2, low), conductance(0, 2, 0.0), lowNode);
    std::printf("432 Hz on the B string: past the nut strongest at fret %d (%.4f s/kg), at rest at fret %d\n",
                high, conductance(2, 4, high), highNode);
    // Fleischer and Zwicker's Strat (Beitraege 1/96, Fig. 22) is dead on
    // the D at frets 4 and 6 and on the B at 10, and its ridge at 200 Hz
    // "has its maximum near the nut" (p. 62).
    check(low >= 2 && low <= 5 && lowNode >= 13 && lowNode <= 17,
          "the second bending moves most in the low frets and rests past the octave");
    check(high >= 9 && high <= 11 && highNode >= 3 && highNode <= 5,
          "the third bending rests near fret 4 and moves most near fret 10");
    // The one resonance StratString once had under every fret, fitted to
    // the Strat recorded direct (IDMT-SMT-Guitar, its 78 notes: six strings,
    // the nut to fret 12): 5.8e-3 s/kg. The measured third bending's mean
    // over those notes should not be another instrument's.
    double mean = 0.0;
    for (int s = 0; s < StratBody::stringCount; ++s)
        for (int fret = 0; fret <= 12; ++fret)
            mean += conductance(2, s, fret) / (StratBody::stringCount * 13);
    std::printf("432 Hz over the nut to fret 12 of every string: %.4f s/kg\n", mean);
    check(mean > 0.8 * 5.8e-3 && mean < 1.2 * 5.8e-3,
          "the third bending's mean over the frets is the recorded Strat's");
    // Across the strings the shape is a twist, a line.
    const double bass = StratBody::shape(1, 0.9, -1.0), middle = StratBody::shape(1, 0.9, 0.0),
                 treble = StratBody::shape(1, 0.9, 1.0);
    check(std::fabs(bass + treble - 2.0 * middle) < 1e-12 && StratBody::shape(1, 1.5, 0.3) == StratBody::shape(1, 1.0, 0.3)
              && StratBody::shape(StratBody::shapedCount, 0.5, 0.0) == 0.0,
          "a shape is a line across the strings, ends at the nut and the saddle, and the broad mode has none");
}

// Mode k's admittance per unit shape squared at w radians a sample: the
// analog resonance at the frequency its bilinear transform maps w to.
std::complex<double> modeResponse(size_t k, double w, double rate)
{
    const double centre = 2.0 * pi * StratBody::modes[k].hz;
    const double band = centre / StratBody::modes[k].q;
    const std::complex<double> s(0.0, centre / std::tan(centre / (2.0 * rate)) * std::tan(0.5 * w));
    return band * s / (s * s + band * s + centre * centre);
}

void testTwoStrings()
{
    // The D at fret 5 sounds its G3 into the wood; the open G beside it is
    // moved at its nut. In steady state the two frets' velocities are
    // v = (1 + Y Z)^-1 Y Z 2 a, Y the modes' admittance between the two
    // ports and Z the strings' impedances.
    const double rate = 96000.0;
    const std::array<StratBody::Port, 2> ports {StratBody::port(2, alongAt(5.0)), StratBody::port(3, 1.0)};
    const std::array<double, 2> z {0.43, 0.29};
    double worst = 0.0;
    for (double hz : {110.0, 196.0, 240.0, 440.0})
    {
        const double w = 2.0 * pi * hz / rate;
        std::complex<double> y[2][2] {};
        for (size_t k = 0; k < StratBody::modeCount; ++k)
            for (int i = 0; i < 2; ++i)
                for (int j = 0; j < 2; ++j)
                    y[i][j] += static_cast<double>(ports[static_cast<size_t>(i)][k])
                        * ports[static_cast<size_t>(j)][k] * modeResponse(k, w, rate);
        // Only the first string brings a wave: a = (1, 0).
        const std::complex<double> m00 = 1.0 + y[0][0] * z[0], m01 = y[0][1] * z[1],
                                   m10 = y[1][0] * z[0], m11 = 1.0 + y[1][1] * z[1];
        const std::complex<double> r0 = 2.0 * y[0][0] * z[0], r1 = 2.0 * y[1][0] * z[0];
        const std::complex<double> det = m00 * m11 - m01 * m10;
        const std::complex<double> want[2] {(r0 * m11 - m01 * r1) / det, (m00 * r1 - m10 * r0) / det};

        StratBody body;
        body.prepare(rate);
        const int settle = static_cast<int>(rate), span = static_cast<int>(rate);
        std::complex<double> got[2] {};
        for (int n = 0; n < settle + span; ++n)
        {
            body.begin();
            body.arrive(ports[0], static_cast<float>(z[0]), static_cast<float>(std::cos(w * n)));
            body.arrive(ports[1], static_cast<float>(z[1]), 0.0f);
            body.move();
            if (n >= settle)
                for (size_t i = 0; i < 2; ++i)
                    got[i] += static_cast<double>(body.velocityAt(ports[i]))
                        * std::polar(2.0 / span, -w * n);
        }
        for (int i = 0; i < 2; ++i)
            worst = std::fmax(worst, std::abs(got[i] - want[i]) / std::abs(want[i]));
        std::printf("%.0f Hz: the played string's fret moves at %.2e of its wave, the other's at %.2e\n",
                    hz, std::abs(got[0]), std::abs(got[1]));
    }
    std::printf("two strings on the wood: within %.2e of the port equations\n", worst);
    check(worst < 1e-4, "strings sharing the wood move it as the port equations say");
}

void testPickupMounts()
{
    const auto saddle = StratBody::pickupPort(0.0);
    const auto bridge = StratBody::pickupPort(0.041 / electry::StratString::scaleMetres);
    const auto neck = StratBody::pickupPort(0.25);
    check(saddle == StratBody::Port {}, "the pickup cannot hear common motion with the saddle");
    check(bridge != neck && bridge != saddle && neck != saddle,
          "neck and bridge pickups ride different parts of the measured body");
    check(bridge.back() == 0.0f && neck.back() == 0.0f,
          "the bearing loss has no physical pickup motion");

    // Exercise both a held load and changing frets. A reused body must
    // give a new body's answers after a reset, a load change or a rate
    // change, even if the last chord of one run starts the next.
    StratBody body;
    for (double rate : {44100.0, 96000.0, 192000.0})
    {
        body.prepare(rate);
        for (double fret : {0.0, 12.0, 12.0, 5.0, 0.0})
        {
            body.reset();
            StratBody fresh;
            fresh.prepare(rate);
            const auto fretPort = StratBody::port(2, alongAt(fret));
            const auto nut = StratBody::port(3, 1.0);
            bool same = true;
            double error = 0.0, peak = 0.0;
            for (int n = 0; n < 128; ++n)
            {
                for (auto* wood : {&body, &fresh})
                {
                    wood->begin();
                    wood->arrive(fretPort, 0.43f, n == 0 ? 1.0f : 0.0f);
                    wood->arrive(nut, 0.29f, n == 20 ? -0.5f : 0.0f);
                    wood->move();
                }
                same = same && body.velocityAt(bridge) == fresh.velocityAt(bridge)
                    && body.velocityAt(neck) == fresh.velocityAt(neck);
                double want = 0.0;
                for (int k = 0; k < StratBody::shapedCount; ++k)
                    want += (StratBody::shape(k, 0.25, 0.0) - StratBody::shape(k, 0.0, 0.0))
                        * body.modeVelocity(k);
                peak = std::fmax(peak, std::abs(want));
                error = std::fmax(error, std::abs(body.velocityAt(neck) - want));
            }
            check(same, "a change of chord or sample rate refreshes the wood's load");
            check(peak > 0.0 && error < 1e-6 * peak,
                  "a mounted pickup follows the physical modes relative to the saddle");
        }
    }
}

void testPassive()
{
    // Six strings throwing noise at it from every fret: what they have
    // given the wood, the sum of force times velocity, never falls below
    // nothing, and with them gone it comes to rest.
    const double rate = 48000.0;
    StratBody body;
    body.prepare(rate);
    std::array<StratBody::Port, StratBody::stringCount> ports {};
    const std::array<float, StratBody::stringCount> z {0.72f, 0.58f, 0.43f, 0.29f, 0.21f, 0.16f};
    unsigned seed = 12345u;
    const auto random = [&seed] {
        seed = seed * 1664525u + 1013904223u;
        return static_cast<float>(seed >> 8) / 8388608.0f - 1.0f;
    };
    double given = 0.0, least = 0.0;
    for (int n = 0; n < 4 * 48000; ++n)
    {
        if (n % 4800 == 0)
            for (int s = 0; s < StratBody::stringCount; ++s)
                ports[static_cast<size_t>(s)] = StratBody::port(s, alongAt(static_cast<double>((n / 4800 * 7 + s * 5) % 22)));
        std::array<float, StratBody::stringCount> arriving {};
        body.begin();
        for (size_t s = 0; s < ports.size(); ++s)
        {
            arriving[s] = n < 3 * 48000 ? random() : 0.0f;
            body.arrive(ports[s], z[s], arriving[s]);
        }
        body.move();
        for (size_t s = 0; s < ports.size(); ++s)
        {
            const double v = body.velocityAt(ports[s]);
            given += z[s] * (2.0 * arriving[s] - v) * v;
        }
        least = std::fmin(least, given);
    }
    std::printf("six strings' noise: the wood took %.3g, never under %.3g; an upper bound of its speed after 1 s alone %.3g\n",
                given, least, static_cast<double>(body.speed()));
    check(given > 0.0 && least > -1e-9 * given, "the wood only takes energy from the strings");
    check(body.speed() < 1e-12f, "left alone the wood comes to rest");
}

void testBoundsAndNaNGuards()
{
    const double nan = std::numeric_limits<double>::quiet_NaN();
    check(StratBody::shape(-1, 0.5, 0.0) == 0.0, "StratBody::shape rejects negative mode index");
    check(StratBody::shape(StratBody::shapedCount, 0.5, 0.0) == 0.0,
          "StratBody::shape rejects out-of-range mode index");
    check(std::isfinite(StratBody::shape(0, nan, 0.0)) && std::isfinite(StratBody::shape(0, 0.5, nan)),
          "StratBody::shape sanitizes NaN coordinates");
}
} // namespace

int main()
{
    testNut();
    testLowRegisterDecay();
    testFrets();
    testTwoStrings();
    testPickupMounts();
    testPassive();
    testBoundsAndNaNGuards();
    if (failures == 0)
        std::printf("StratBody: all checks passed\n");
    return failures == 0 ? 0 : 1;
}
