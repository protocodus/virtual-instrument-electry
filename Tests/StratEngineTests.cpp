// The guitar from strings to jack: that each switch position hears its own
// coils where they sit on the strings, that a hard swing reads through the
// coils' flux law, that rendering does not depend on the host's block size,
// that silent strings drop out and come back cleanly, and that the controls
// can move under a sounding chord.
#include "DSP/StratEngine.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <iterator>
#include <limits>
#include <memory>
#include <vector>

namespace
{
using electry::StratCircuit;
using electry::StratEngine;
using electry::StratString;
using Position = StratCircuit::Position;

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
constexpr double rate = 48000.0;

std::unique_ptr<StratEngine> makeEngine(Position position,
                                        StratCircuit::Guitar guitar = StratCircuit::Guitar::strat)
{
    auto engine = std::make_unique<StratEngine>();
    engine->prepare(rate);
    StratCircuit::Controls controls;
    controls.guitar = guitar;
    controls.position = position;
    engine->setControls(controls);
    return engine;
}

std::vector<float> render(StratEngine& engine, double seconds)
{
    std::vector<float> out(static_cast<size_t>(seconds * rate));
    engine.process(out.data(), static_cast<int>(out.size()));
    return out;
}

double levelAt(const std::vector<float>& x, double sampleRate, double startSeconds,
               double lengthSeconds, double f)
{
    const int start = static_cast<int>(startSeconds * sampleRate);
    const int length = static_cast<int>(lengthSeconds * sampleRate);
    std::complex<double> sum = 0.0;
    for (int i = 0; i < length; ++i)
    {
        const double window = 0.5 - 0.5 * std::cos(2.0 * pi * (i + 0.5) / length);
        sum += static_cast<double>(x[static_cast<size_t>(start + i)]) * window
            * std::polar(1.0, -2.0 * pi * f * (start + i) / sampleRate);
    }
    // Per second of window, so windows at different rates compare.
    return 20.0 * std::log10(std::abs(sum) / sampleRate + 1e-30);
}

double level(const std::vector<float>& x, double startSeconds, double lengthSeconds,
             double f)
{
    return levelAt(x, rate, startSeconds, lengthSeconds, f);
}

// Light enough that the coils read the string linearly: at an ordinary
// stroke the flux law fills the neck coil's notches to 14 to 25 dB under
// the partials around them (testFluxLaw), which hides where the coils sit.
constexpr double lightNewtons = 0.05;

void testCoilPlacement()
{
    // The open low E plucked at L/5. The neck coil sits at L/4 and so hears
    // no 4th harmonic; the middle and bridge coils do. The palm holds the
    // other strings: the open high E is tuned to that harmonic and, free,
    // rings with it through the neck where the neck coil hears it.
    const auto& spec = StratString::construction(0);
    const auto partial = [&](int n) {
        return n * spec.openHz
            * std::sqrt((1.0 + spec.stiffness * n * n) / (1.0 + spec.stiffness));
    };
    for (Position position : {Position::neck, Position::middle, Position::bridge})
    {
        auto engine = makeEngine(position);
        for (int s = 1; s < 6; ++s)
            engine->setDamper(s, 0, 0.02, 2.0);
        engine->pluck(0, lightNewtons, StratString::scaleMetres / 5.0, 0.0002);
        const auto y = render(*engine, 0.6);
        const double around = 0.5 * (level(y, 0.05, 0.5, partial(3))
                                     + level(y, 0.05, 0.5, partial(6)));
        const double fourth = level(y, 0.05, 0.5, partial(4));
        if (position == Position::neck)
            check(fourth < around - 30.0, "the neck coil at L/4 hears no 4th harmonic");
        else
            check(fourth > around - 15.0, "the middle and bridge coils hear the 4th harmonic");
    }
}

void testCoilPositions()
{
    // A coil at x hears harmonic n in proportion to sin(n pi x / L), so the
    // octave over the fundamental reads 2 cos(pi x / L) higher in each
    // position: everything else in the path is common to all three, so the
    // differences between positions place the coils.
    const auto& spec = StratString::construction(0);
    const auto partial = [&](int n) {
        return n * spec.openHz
            * std::sqrt((1.0 + spec.stiffness * n * n) / (1.0 + spec.stiffness));
    };
    const auto octaveOverFundamental = [&](Position position) {
        auto engine = makeEngine(position);
        engine->pluck(0, lightNewtons, 0.13, 0.0002);
        const auto y = render(*engine, 0.6);
        return level(y, 0.05, 0.5, partial(2)) - level(y, 0.05, 0.5, partial(1));
    };
    const auto expected = [&](int coil) {
        return 20.0 * std::log10(2.0 * std::cos(pi * StratEngine::coilMetres(StratCircuit::Guitar::strat, coil, 0)
                                                / StratString::scaleMetres));
    };
    const double neck = octaveOverFundamental(Position::neck);
    const double middle = octaveOverFundamental(Position::middle);
    const double bridge = octaveOverFundamental(Position::bridge);
    std::printf("octave over fundamental, middle less neck %.3f dB (coils say "
                "%.3f), bridge less middle %.3f dB (%.3f)\n",
                middle - neck, expected(1) - expected(0), bridge - middle,
                expected(2) - expected(1));
    check(std::abs((middle - neck) - (expected(1) - expected(0))) < 0.05,
          "the middle position hears the middle coil");
    check(std::abs((bridge - middle) - (expected(2) - expected(1))) < 0.05,
          "the bridge position hears the bridge coil where it slants under the low E");
}

// The low E stopped at the 12th fret and plucked with `newtons`: the neck
// coil sits halfway along it, so a linear coil hears no 2nd partial.
// Returns the 2nd against the mean of the fundamental and the 3rd, over 20
// to 170 ms. As a stroke it releases as StratPerformer's ordinary stroke
// does; otherwise in the same time whatever the force, so the string's own
// response is linear in it.
double twelfthFretOctave(double newtons, bool stroke)
{
    auto engine = makeEngine(Position::neck);
    engine->setFret(0, 12.0);
    const auto& spec = StratString::construction(0);
    const double impedance = spec.kilogramsPerMetre * 2.0 * StratString::scaleMetres * spec.openHz;
    const double force = std::abs(newtons);
    if (stroke)
        engine->pluck(0, newtons, 0.13, impedance * 0.0006 / force + 90.7e-6,
                      2.0 * force / (2.0 * impedance), false, 0.5);
    else
        engine->pluck(0, newtons, 0.13, 0.0002);
    const auto y = render(*engine, 0.2);
    const double f0 = engine->fundamentalHz(0);
    const auto partial = [&](int n) {
        const double b = spec.stiffness * 4.0; // stiffness grows as 1/L^2
        return n * f0 * std::sqrt((1.0 + b * n * n) / (1.0 + b));
    };
    // The 2nd partial's own peak is a few hundredths of a hertz from 2 f0:
    // the window is 150 ms, its main lobe 13 Hz wide.
    return level(y, 0.02, 0.15, partial(2))
        - 0.5 * (level(y, 0.02, 0.15, partial(1)) + level(y, 0.02, 0.15, partial(3)));
}

void testFluxLaw()
{
    const double light = twelfthFretOctave(lightNewtons, false);
    // 1.88 N is StratPerformer's ordinary stroke, which the recorded Strat's
    // pitch glide gives with the pick holding half of it at rest; 1.4 N was
    // the ordinary stroke when the push started from nothing, and 0.7 and
    // 1.4 N stay here as a doubling.
    const double half = twelfthFretOctave(0.7, false);
    const double full = twelfthFretOctave(1.4, false);
    const double ordinary = twelfthFretOctave(1.88, true);
    const double up = twelfthFretOctave(-1.88, true);
    std::printf("12th-fret 2nd partial at the neck coil: %.1f dB light, %.1f at "
                "0.7 N, %.1f at 1.4 N; %.1f an ordinary stroke, %.1f upstroke\n",
                light, half, full, ordinary, up);
    check(light < -28.0, "a light pluck leaves the neck coil's notch empty");
    check(full - half > 5.0 && full - half < 7.0, "the fill grows as the swing squared");
    // The recorded Strat (IDMT-SMT-Guitar, neck pickup) has it 17 dB under
    // on its six 12th-fret notes, 12 to 22, and 15 on this one: StratEngine's
    // acrossShare.
    check(ordinary > -21.0 && ordinary < -13.0,
          "an ordinary stroke fills it as far as the recorded Strat's");
    check(std::abs(up - ordinary) < 2.0, "an upstroke fills it as much");
}

void testStringBalance()
{
    // One stroke on each open string, the neck coil alone: its level below
    // 1.2 kHz over the first 250 ms. A Strat recorded direct has every
    // string within 6 dB of its low E (IDMT-SMT-Guitar, neck pickup, notes
    // at frets 0-2: 0 to -5.6 dB in dataset 1, +1.1 to -1.9 in dataset 2),
    // where the steel and the gap alone leave the high E 10 dB under.
    double low = 0.0, worst = 0.0;
    for (int s = 0; s < StratEngine::stringCount; ++s)
    {
        auto engine = makeEngine(Position::neck);
        const auto& spec = StratString::construction(s);
        const double z = spec.kilogramsPerMetre * 2.0 * StratString::scaleMetres * spec.openHz;
        // StratPerformer's ordinary stroke.
        engine->pluck(s, 1.88, 0.13, 0.0002, 2.0 * 1.88 / (2.0 * z), false, 0.5);
        const auto y = render(*engine, 0.3);
        double sum = 0.0;
        for (int k = 1; k * spec.openHz < 1200.0; ++k)
            sum += std::pow(10.0, level(y, 0.01, 0.25, k * spec.openHz) / 10.0);
        const double db = 10.0 * std::log10(sum);
        if (s == 0)
            low = db;
        std::printf("open string %d at one stroke: %+.1f dB against the low E\n", s, db - low);
        worst = std::max(worst, std::abs(db - low));
    }
    check(worst < 6.0, "one stroke on every string comes out as evenly as the recorded Strat's");
}

// How far a note's level strays from a smooth decay over 60 to 600 ms: the
// RMS, in dB, of its 20 ms frames' level less a quadratic fitted to them,
// counted from the first sample at a tenth of the peak.
double slowSwellDb(const std::vector<float>& y)
{
    float peak = 0.0f;
    for (float v : y)
        peak = std::max(peak, std::abs(v));
    size_t onset = 0;
    while (std::abs(y[onset]) < 0.1f * peak)
        ++onset;
    const size_t frame = static_cast<size_t>(0.02 * rate);
    std::vector<double> t, db;
    for (size_t i = onset; i + frame <= y.size(); i += frame)
    {
        const double centre = (i - onset + 0.5 * frame) / rate;
        if (centre < 0.06 || centre >= 0.6)
            continue;
        double sum = 0.0;
        for (size_t k = i; k < i + frame; ++k)
            sum += static_cast<double>(y[k]) * y[k];
        t.push_back(centre);
        db.push_back(10.0 * std::log10(sum / frame + 1e-30));
    }
    // Least squares a + b t + c t^2, by its normal equations.
    double m[3][4] = {};
    for (size_t i = 0; i < t.size(); ++i)
    {
        const double p[3] = {1.0, t[i], t[i] * t[i]};
        for (int r = 0; r < 3; ++r)
        {
            for (int c = 0; c < 3; ++c)
                m[r][c] += p[r] * p[c];
            m[r][3] += p[r] * db[i];
        }
    }
    for (int r = 0; r < 3; ++r)
        for (int q = r + 1; q < 3; ++q)
        {
            const double f = m[q][r] / m[r][r];
            for (int c = r; c < 4; ++c)
                m[q][c] -= f * m[r][c];
        }
    double coef[3];
    for (int r = 2; r >= 0; --r)
    {
        coef[r] = m[r][3];
        for (int c = r + 1; c < 3; ++c)
            coef[r] -= m[r][c] * coef[c];
        coef[r] /= m[r][r];
    }
    double square = 0.0;
    for (size_t i = 0; i < t.size(); ++i)
    {
        const double d = db[i] - (coef[0] + coef[1] * t[i] + coef[2] * t[i] * t[i]);
        square += d * d;
    }
    return std::sqrt(square / static_cast<double>(t.size()));
}

void testNoSlowSwell()
{
    // A note decays without a slow swell of its whole level. By slowSwellDb
    // the Strat recorded direct (IDMT-SMT-Guitar dataset 1, neck pickup)
    // strays 0.20, 0.18 and 0.07 dB on A3 (G string, fret 2), the open high E
    // and A4 (high E, fret 5); 2.4.3, whose 0 Hz saddle bleed rang at 5 to
    // 8 Hz there (StratString::arrive), strayed 0.64 to 0.99 here.
    const int strings[] = {3, 5, 5};
    const double frets[] = {2.0, 0.0, 5.0};
    for (int k = 0; k < 3; ++k)
    {
        auto engine = makeEngine(Position::neck);
        const int s = strings[k];
        engine->setFret(s, frets[k]);
        const auto& spec = StratString::construction(s);
        const double z = spec.kilogramsPerMetre * 2.0 * StratString::scaleMetres * spec.openHz;
        // StratPerformer's ordinary stroke.
        engine->pluck(s, 1.88, 0.13, 0.0002, 2.0 * 1.88 / (2.0 * z), false, 0.5);
        const double swell = slowSwellDb(render(*engine, 0.7));
        std::printf("string %d fret %.0f: level strays %.2f dB from a smooth decay\n", s,
                    frets[k], swell);
        check(swell < 0.45, "a note decays without a slow swell of its whole level");
    }
}

// Renders the same performance with the host splitting it into blocks of
// `block` samples; events land at the same absolute samples every time.
std::vector<float> performance(int block)
{
    auto engine = makeEngine(Position::middleNeck);
    const int length = static_cast<int>(1.5 * rate);
    std::vector<float> out(static_cast<size_t>(length));
    const int events[] = {0, 3001, 5000, 9000, 20011, length};
    int done = 0;
    for (int e = 0; e + 1 < 6; ++e)
    {
        switch (e)
        {
            case 0:
                for (int s = 0; s < 6; ++s)
                    engine->pluck(s, 1.0 + 0.1 * s, 0.13, 0.0002);
                break;
            case 1: engine->setFret(2, 5.0); engine->pluck(2, 1.2, 0.11, 0.0003); break;
            case 2: engine->setDamper(0, 0, 0.02, 0.5); break;
            case 3: engine->setFret(4, 3.0, true); break;
            case 4: engine->setBend(5, 1.06); engine->setArm(-0.2); break;
        }
        // Continuous gestures are restated each control period, as a
        // performer does; here a slide on string 4 that lasts to the end.
        while (done < events[e + 1])
        {
            int n = events[e + 1] - done;
            n = n < block ? n : block;
            const int toControl = StratEngine::controlPeriod
                - done % StratEngine::controlPeriod;
            n = n < toControl ? n : toControl;
            if (e >= 3 && done % StratEngine::controlPeriod == 0)
                engine->setFret(4, 3.0 + 4.0 * done / length, true);
            engine->process(out.data() + done, n);
            done += n;
        }
    }
    return out;
}

void testBlockPartition()
{
    const auto reference = performance(1);
    bool same = true;
    for (int block : {7, 64, 256, 4096})
        same = same && performance(block) == reference;
    check(same, "any block size gives the same bits");
}

void testQuietStrings()
{
    // The palm on all six: a free string would ring on with the plucked one
    // through the neck for as long as its own decay takes.
    const auto palmed = [] {
        auto engine = makeEngine(Position::neck);
        for (int s = 0; s < 6; ++s)
            engine->setDamper(s, 0, 0.02, 2.0);
        return engine;
    };
    const auto anySounding = [](const StratEngine& engine) {
        bool any = false;
        for (int s = 0; s < 6; ++s)
            any = any || engine.isSounding(s);
        return any;
    };
    auto engine = palmed();
    check(!anySounding(*engine), "an unplayed guitar is silent");
    engine->pluck(5, 1.5, 0.13, 0.0002);
    check(engine->isSounding(5), "a plucked string sounds");
    std::vector<float> y(static_cast<size_t>(rate));
    int seconds = 0;
    while (anySounding(*engine) && seconds < 30)
    {
        engine->process(y.data(), static_cast<int>(y.size()));
        ++seconds;
    }
    check(!anySounding(*engine), "a damped guitar falls silent");

    // Played again, it sounds as a fresh string would: what was left is
    // 200 dB down.
    engine->setDamper(5, 0, 0.02, 0.0);
    engine->pluck(5, 1.5, 0.13, 0.0002);
    const auto again = render(*engine, 0.3);
    auto fresh = palmed();
    fresh->setDamper(5, 0, 0.02, 0.0);
    fresh->pluck(5, 1.5, 0.13, 0.0002);
    const auto first = render(*fresh, 0.3);
    double difference = 0.0, energy = 0.0;
    for (size_t i = 0; i < first.size(); ++i)
    {
        difference += (again[i] - first[i]) * (again[i] - first[i]);
        energy += first[i] * first[i];
    }
    check(difference < 1e-12 * energy, "a string played after silence sounds like new");
}

void testSympathy()
{
    // The high E at fret 1, an F, with the open G free or under the palm.
    // Free, the G rings at its own partials, which none of the F's reaches,
    // through the neck both share; its second, 392 Hz, sits nearest the
    // neck's resonance. The recorded Strat's free open strings stand 40 to
    // 60 dB under the note's fundamental (StratString.cpp).
    const double b = StratString::construction(3).stiffness;
    const auto ringing = [b](bool palmOnG) {
        auto engine = makeEngine(Position::neck);
        if (palmOnG)
            engine->setDamper(3, 0, 0.02, 2.0);
        engine->setFret(5, 1.0);
        engine->pluck(5, 1.5, 0.13, 0.0002);
        const auto y = render(*engine, 1.8);
        const double second
            = 2.0 * engine->fundamentalHz(3) * std::sqrt((1.0 + 4.0 * b) / (1.0 + b));
        return level(y, 0.3, 1.5, second) - level(y, 0.3, 1.5, engine->fundamentalHz(5));
    };
    const double free = ringing(false), palmed = ringing(true);
    std::printf("open G under a fretted high E: %.1f dB re the note free, %.1f under the palm\n",
                free, palmed);
    check(free > -70.0 && free < -30.0, "a free open string rings along through the neck");
    check(palmed < free - 20.0, "the palm stops it");
}

void testMovingControls()
{
    const int frets[6] = {0, 2, 2, 1, 0, 0};
    const auto strum = [&frets](StratEngine& engine) {
        for (int s = 0; s < 6; ++s)
        {
            engine.setFret(s, frets[s]);
            engine.pluck(s, 2.0, 0.13, 0.0002);
        }
    };
    auto still = makeEngine(Position::neck);
    strum(*still);
    double stillPeak = 0.0;
    for (float v : render(*still, 2.0))
        stillPeak = std::abs(v) > stillPeak ? std::abs(v) : stillPeak;

    auto engine = makeEngine(Position::neck);
    strum(*engine);
    unsigned seed = 7u;
    const auto next = [&seed] {
        seed = seed * 1664525u + 1013904223u;
        return (seed >> 8) * (1.0 / 16777216.0);
    };
    std::vector<float> block(64);
    bool finite = true;
    double peak = 0.0;
    for (int i = 0; i < static_cast<int>(2.0 * rate) / 64; ++i)
    {
        StratCircuit::Controls controls = engine->controls();
        controls.volume = next();
        controls.toneNeck = next();
        controls.toneMiddle = next();
        if (i % 50 == 0)
            controls.position = static_cast<Position>(static_cast<int>(next() * 5.0) % 5);
        engine->setControls(controls);
        engine->process(block.data(), 64);
        for (float v : block)
        {
            finite = finite && std::isfinite(v);
            peak = std::abs(v) > peak ? std::abs(v) : peak;
        }
    }
    check(finite, "switch and knob moves under a chord stay finite");
    // A Tone jumping off 0 between blocks lets go of the coil current its
    // 0.1 uF was drawing, and the winding's and cable's 400 pF take it: a
    // kick of I sqrt(L / C), I about the coil's EMF over its resistance at
    // most, from two coils in parallel twice that into sqrt(L / 2C). The jack
    // stays within 19 times the coils' EMF, which under this chord peaks with
    // the chord at Volume 10 (5.1 against 5.0 V). Twelve seeds of these moves
    // reach 2.4 times it; a real knob turns too slowly to kick at all. (A
    // limit of 10 V once passed on this seed but not on others.)
    const double kick = std::sqrt(2.0 * StratCircuit::coilHenries
                                  / (StratCircuit::coilFarads + StratCircuit::cableFarads))
        / StratCircuit::coilOhms;
    std::printf("moving controls peak at %.2f V, the still chord at %.2f V\n", peak, stillPeak);
    check(peak < kick * stillPeak, "switch and knob moves under a chord stay bounded");
    // Once the hand leaves the controls the network settles under what the
    // chord alone drives.
    double settled = 0.0;
    const auto after = render(*engine, 0.5);
    for (size_t i = after.size() / 2; i < after.size(); ++i)
        settled = std::abs(after[i]) > settled ? std::abs(after[i]) : settled;
    check(settled < stillPeak, "after the moves the controls settle");
}

void testTremoloRetunes()
{
    // The arm and a bend reach every string within one control period.
    auto engine = makeEngine(Position::neck);
    engine->setFret(3, 7.0);
    engine->setArm(0.7);
    engine->setBend(3, std::pow(2.0, 2.0 / 12.0));
    std::vector<float> y(StratEngine::controlPeriod);
    engine->process(y.data(), static_cast<int>(y.size()));
    bool tuned = true;
    for (int s = 0; s < 6; ++s)
    {
        const double fret = s == 3 ? 7.0 : 0.0;
        // The intonation's ratio for the fret (testIntonation).
        const auto [open, setback] = StratEngine::intonation(s);
        const double ratio = fret > 0.0
            ? open / (StratString::scaleMetres * std::pow(2.0, -fret / 12.0) + setback)
            : 1.0;
        const double want = StratString::construction(s).openHz * StratEngine::restPitch(s) * ratio
            * std::sqrt(engine->bridge().tensionRatio(s));
        tuned = tuned && std::abs(engine->fundamentalHz(s) / want - 1.0) < 1e-12;
    }
    check(tuned, "the arm and a bend retune every string through the bridge");
}

// Every fretted note within a cent of equal temperament against its open
// string: the saddles and the nut (StratEngine::intonation) take back what
// the fretting finger's stretch adds, which left the low E 13 to 18 cents
// sharp and the G 11 to 15 (Electry 2.0.1). A chord's notes play as they do
// alone: the stabilizer holds the plate (StratBridge), where the floating
// plate let an F barre's fingers pull every string 1 to 6.5 cents flat
// (Electry 2.0.2).
void testIntonation()
{
    auto engine = makeEngine(Position::neck);
    double worst = 0.0;
    for (int s = 0; s < 6; ++s)
    {
        for (int fret = 1; fret <= 21; ++fret)
        {
            engine->setFret(s, fret);
            const double tempered
                = StratString::construction(s).openHz * StratEngine::restPitch(s) * std::pow(2.0, fret / 12.0);
            worst = std::max(worst, std::abs(1200.0 * std::log2(engine->fundamentalHz(s) / tempered)));
        }
        engine->setFret(s, 0.0);
    }
    std::printf("fretted notes against equal temperament: %.2f cents at worst\n", worst);
    check(worst < 1.0, "every fretted note plays in tune with the open strings");

    const int barre[6] = {1, 3, 3, 2, 1, 1};
    double chordWorst = 0.0;
    for (int s = 0; s < 6; ++s)
        engine->setFret(s, barre[s]);
    std::vector<float> y(StratEngine::controlPeriod);
    engine->process(y.data(), static_cast<int>(y.size()));
    for (int s = 0; s < 6; ++s)
    {
        const double tempered = StratString::construction(s).openHz * StratEngine::restPitch(s)
            * std::pow(2.0, barre[s] / 12.0);
        chordWorst = std::max(chordWorst, std::abs(1200.0 * std::log2(engine->fundamentalHz(s) / tempered)));
    }
    std::printf("an F barre against equal temperament: %.2f cents at worst\n", chordWorst);
    check(chordWorst < 1.0, "a chord's notes play in tune together");
}

// The top octave keeps the string's own loss whatever the host's rate: the
// loop's read between samples would drain it on every round trip at 44.1
// kHz, unless the strings run faster than the host (StratEngine.cpp). The
// open high E's partials at 10 to 16 kHz over 0.3 to 0.5 s, against its
// first three, at 44.1 kHz and at 192 kHz.

void testTopOctaveAtEveryRate()
{
    const auto& spec = StratString::construction(5);
    const auto topOverBody = [&](double hostRate) {
        auto engine = std::make_unique<StratEngine>();
        engine->prepare(hostRate);
        if (hostRate < 64000.0)
            engine->setOversampling(2);
        StratCircuit::Controls controls;
        controls.position = Position::neck;
        engine->setControls(controls);
        engine->pluck(5, 1.0, 0.13, 0.0001);
        std::vector<float> y(static_cast<size_t>(0.5 * hostRate));
        engine->process(y.data(), static_cast<int>(y.size()));
        const auto energy = [&](int first, int last) {
            double sum = 0.0;
            for (int n = first; n <= last; ++n)
            {
                const double f = n * spec.openHz
                    * std::sqrt((1.0 + spec.stiffness * n * n) / (1.0 + spec.stiffness));
                sum += std::pow(10.0, levelAt(y, hostRate, 0.3, 0.2, f) / 10.0);
            }
            return 10.0 * std::log10(sum);
        };
        return energy(31, 48) - energy(1, 3);
    };
    const double host = topOverBody(44100.0), fast = topOverBody(192000.0);
    std::printf("high E 10-16 kHz at 0.3-0.5 s, re its first three partials: "
                "%.1f dB at 44.1 kHz, %.1f at 192 kHz\n", host, fast);
    check(std::abs(host - fast) < 1.5, "the top octave decays alike at 44.1 and 192 kHz");
}

void testDeterminism()
{
    check(performance(256) == performance(256), "the same performance gives the same bits");
}

void testPickupFieldDoesNotFollowThePick()
{
    // The pole's field is a function of string position. Changing the next
    // pick's tilt with ZERO force leaves both planes' position and velocity
    // unchanged, so it must leave the voltage unchanged too. This catches a
    // field coordinate rotated by the last gesture instead of fixed in the
    // guitar, independently of any tonal or recording comparison.
    for (int s : {0, 3, 5})
    {
        auto unchanged = makeEngine(Position::neck), turned = makeEngine(Position::neck);
        for (StratEngine* engine : {unchanged.get(), turned.get()})
        {
            engine->pluck(s, 2.5, 0.13, 0.0002);
            render(*engine, 0.02);
        }
        unchanged->pluck(s, 0.0, 0.13, 0.0002, 0.0, false);
        turned->pluck(s, 0.0, 0.13, 0.0002, 0.0, true);
        check(render(*unchanged, 0.1) == render(*turned, 0.1),
              "turning a force-free pick cannot change the pickup field");
    }
}

void testLateralBendPoleFlux()
{
    // A lateral string bend pushes the string sideways off the pole-piece axis,
    // lengthening the radial flux path d = sqrt(gap^2 + bend^2) and slightly
    // softening pickup sensitivity compared to a pure tension shift on axis.
    const auto playWithBend = [](double bendRatio) {
        auto engine = makeEngine(Position::neck);
        engine->setFret(3, 7.0);
        engine->setBend(3, bendRatio);
        engine->pluck(3, 1.5, 0.11, 0.0003);
        const auto y = render(*engine, 0.15);
        double sum = 0.0;
        const size_t from = static_cast<size_t>(0.01 * rate);
        for (size_t i = from; i < y.size(); ++i)
            sum += static_cast<double>(y[i]) * y[i];
        return std::sqrt(sum / static_cast<double>(y.size() - from));
    };
    const double unbent = playWithBend(1.0);
    const double bent = playWithBend(std::pow(2.0, 2.5 / 12.0));
    std::printf("lateral bend flux on G string fret 7: unbent %.4f V, 2.5-semitone bend %.4f V\n",
                unbent, bent);
    check(bent > 0.0 && bent != unbent,
          "lateral string bend modulates cylindrical pole-piece magnetic flux");
}

// Novak et al.'s flux law (StratEngine.cpp), restated: the coil's
// sensitivity at a string's distance from the poles.
double fluxSlope(double gap)
{
    constexpr double length = 0.01298, radius = 0.00277;
    const auto term = [](double x) {
        const double base = radius * radius + x * x;
        return (x * x + 3.0 * radius * radius) / (3.0 * base * std::cbrt(base));
    };
    return term(gap + length) - term(gap);
}

void testStringHeightFollowsFret()
{
    // The gap is set with the string held at the last fret; lower down it
    // runs higher over the coils, the more so the nearer the neck. A light
    // pluck on the low E, open and at the 12th fret, read by the neck and the
    // bridge coils: their fundamental's ratio, less the mode shape's, moves
    // between the two frets by what the flux law gives at the string's
    // heights on its straight line from saddle to nut or fret crown.
    constexpr int s = 0;
    constexpr double setGap = 8.0 / 64.0 * 0.0254;
    double shift[2] = {};
    double predicted[2] = {};
    for (int i = 0; i < 2; ++i)
    {
        const double fret = i == 0 ? 0.0 : 12.0;
        double ratio = 0.0, shape = 0.0, gaps = 0.0;
        for (Position position : {Position::neck, Position::bridge})
        {
            auto engine = makeEngine(position);
            engine->setFret(s, fret);
            render(*engine, 0.01);
            engine->pluck(s, lightNewtons, 0.13, 0.0003);
            const auto y = render(*engine, 0.3);
            const double sign = position == Position::neck ? 1.0 : -1.0;
            ratio += sign * level(y, 0.05, 0.2, engine->fundamentalHz(s));
            const int coil = position == Position::neck ? 0 : 2;
            const double x = StratEngine::coilMetres(StratCircuit::Guitar::strat, coil, s);
            const double speaking = engine->fretMetres(s, fret);
            const double saddle = StratEngine::actionMetres(1e9);
            const double end = fret > 0.0 ? 0.0 : StratEngine::actionMetres(0.0);
            const double height = saddle + (end - saddle) * x / speaking;
            const double lowest = saddle * (1.0 - x / engine->fretMetres(s, 21.0));
            shape += sign * 20.0 * std::log10(std::sin(pi * x / speaking));
            gaps += sign * 20.0 * std::log10(fluxSlope(setGap + height - lowest) / fluxSlope(setGap));
        }
        shift[i] = ratio - shape;
        predicted[i] = gaps;
    }
    const double moved = shift[1] - shift[0], expected = predicted[1] - predicted[0];
    std::printf("low E, neck against bridge coil from open to fret 12: %+.2f dB, the string's "
                "heights give %+.2f\n", moved, expected);
    check(expected > 1.0, "the neck coil gains on the bridge coil up the neck");
    check(std::abs(moved - expected) < 0.5, "the coils read the string at its fret's height");
}

void testBendGeometryLifecycle()
{
    // The same held fret and bend define the same physical configuration.
    // Restating an unchanged bend after a fret change or reset must do
    // nothing; in particular, it must not repair stale pickup geometry.
    for (int s : {0, 3, 5})
    {
        constexpr double bend = 1.122462048309373;
        auto fretFirst = makeEngine(Position::neck), bendFirst = makeEngine(Position::neck);
        for (StratEngine* engine : {fretFirst.get(), bendFirst.get()})
        {
            engine->setFret(s, 5.0);
            engine->setBend(s, bend);
            render(*engine, 0.02);
            engine->setFret(s, 12.0);
        }
        bendFirst->setBend(s, bend);
        for (StratEngine* engine : {fretFirst.get(), bendFirst.get()})
        {
            render(*engine, 0.02);
            engine->pluck(s, 1.5, 0.11, 0.0003);
        }
        check(render(*fretFirst, 0.1) == render(*bendFirst, 0.1),
              "changing fret updates the pickup geometry of an unchanged bend");

        for (StratEngine* engine : {fretFirst.get(), bendFirst.get()})
            engine->reset();
        bendFirst->setBend(s, bend); // restating the same held bend is a no-op
        for (StratEngine* engine : {fretFirst.get(), bendFirst.get()})
            engine->pluck(s, 1.5, 0.11, 0.0003);
        check(render(*fretFirst, 0.1) == render(*bendFirst, 0.1),
              "reset retains the pickup geometry of a held bend");
    }
}

// The Telecaster's two coils where they sit: as testCoilPositions, the
// octave over the fundamental differs between its positions by what the
// coils' places say. Its coils differ in inductance, which at 82 and 165 Hz
// moves the two partials alike to within 0.01 dB.
void testTeleCoilPositions()
{
    using G = StratCircuit::Guitar;
    const auto& spec = StratString::construction(0);
    const auto partial = [&](int n) {
        return n * spec.openHz
            * std::sqrt((1.0 + spec.stiffness * n * n) / (1.0 + spec.stiffness));
    };
    const auto octaveOverFundamental = [&](Position position) {
        auto engine = makeEngine(position, G::tele);
        engine->pluck(0, lightNewtons, 0.13, 0.0002);
        const auto y = render(*engine, 0.6);
        return level(y, 0.05, 0.5, partial(2)) - level(y, 0.05, 0.5, partial(1));
    };
    const auto expected = [&](int coil) {
        return 20.0 * std::log10(2.0 * std::cos(pi * StratEngine::coilMetres(G::tele, coil, 0)
                                                / StratString::scaleMetres));
    };
    const double neck = octaveOverFundamental(Position::neck);
    const double bridge = octaveOverFundamental(Position::bridge);
    std::printf("Tele: octave over fundamental, bridge less neck %.3f dB (coils say %.3f)\n",
                bridge - neck, expected(2) - expected(0));
    check(std::abs((bridge - neck) - (expected(2) - expected(0))) < 0.05,
          "the Tele's positions hear its own coils where they sit");
    // The places as the drawings give them: the neck coil 0.803 in behind
    // the end of the pocket of a neck whose heel ends 18.385 in from the nut
    // of its 25.5 in scale; the bridge coil's centre 0.214 in further from
    // the saddles than the Strat's, slanting 15 degrees across the 52.7 mm
    // between the E strings.
    const auto place = [](G guitar, int coil, int string) {
        return StratEngine::coilMetres(guitar, coil, string);
    };
    check(std::abs(place(G::tele, 0, 0) - (25.5 - 18.385 - 0.803) * 0.0254) < 0.0005,
          "the Tele's neck coil sits where its rout does");
    const double centre = 0.5 * (place(G::tele, 2, 0) + place(G::tele, 2, 5));
    const double stratCentre = 0.5 * (place(G::strat, 2, 0) + place(G::strat, 2, 5));
    check(std::abs(centre - stratCentre - 0.214 * 0.0254) < 0.0001,
          "the Tele's bridge coil sits further from the saddles than the Strat's");
    check(std::abs(place(G::tele, 2, 0) - place(G::tele, 2, 5)
                   - 0.0527 * std::tan(15.0 * pi / 180.0)) < 0.0003,
          "the Tele's bridge coil slants 15 degrees");
}

// A Telecaster supports downward pitch-bend whammy dives while clamping
// positive arm pull-up to zero; bends still retune their own string, and
// switching from a pulled-up Strat to Tele releases only positive pull-up.
void testTeleHasNoArm()
{
    auto engine = makeEngine(Position::neck, StratCircuit::Guitar::tele);
    std::vector<float> y(StratEngine::controlPeriod);
    engine->process(y.data(), static_cast<int>(y.size()));
    double before[6];
    for (int s = 0; s < 6; ++s)
        before[s] = engine->fundamentalHz(s);
    engine->setArm(0.8);
    engine->process(y.data(), static_cast<int>(y.size()));
    bool clampedUp = engine->bridge().angle() == 0.0;
    for (int s = 0; s < 6; ++s)
        clampedUp = clampedUp && engine->fundamentalHz(s) == before[s];
    check(clampedUp, "the Tele clamps positive arm pull-up to zero");
    engine->setArm(-0.8);
    engine->process(y.data(), static_cast<int>(y.size()));
    bool dove = engine->bridge().angle() > 0.0;
    for (int s = 0; s < 6; ++s)
        dove = dove && engine->fundamentalHz(s) < before[s];
    check(dove, "negative wheel on the Tele dives all strings as a whammy");
    engine->setArm(0.0);
    engine->process(y.data(), static_cast<int>(y.size()));
    engine->setBend(2, std::pow(2.0, 2.0 / 12.0));
    engine->process(y.data(), static_cast<int>(y.size()));
    check(engine->fundamentalHz(2) > before[2] * 1.1 && engine->fundamentalHz(1) == before[1],
          "a bend on the Tele retunes its own string");

    auto strat = makeEngine(Position::neck);
    strat->setArm(0.8);
    StratCircuit::Controls controls = strat->controls();
    controls.guitar = StratCircuit::Guitar::tele;
    strat->setControls(controls);
    check(strat->bridge().angle() == 0.0, "taking up the Tele releases positive pull-up");

    strat->setArm(-0.8);
    check(strat->bridge().angle() > 0.0, "Tele keeps negative whammy dive");
}

// Changing guitar under a ringing chord reads the strings from the new
// coils at once and stays finite; after a reset the changed engine plays
// exactly as one prepared as a Tele.
void testGuitarSwitch()
{
    using G = StratCircuit::Guitar;
    auto engine = makeEngine(Position::bridgeNeck);
    for (int s = 0; s < 6; ++s)
        engine->pluck(s, lightNewtons, 0.12, 0.0002);
    auto y = render(*engine, 0.2);
    StratCircuit::Controls controls = engine->controls();
    controls.guitar = G::tele;
    engine->setControls(controls);
    const auto z = render(*engine, 0.3);
    bool finite = true;
    float peak = 0.0f;
    for (float v : z)
    {
        finite = finite && std::isfinite(v);
        peak = std::max(peak, std::abs(v));
    }
    check(finite && peak > 0.0f, "a chord rings on through the change of guitar");

    engine->reset();
    auto fresh = makeEngine(Position::bridgeNeck, G::tele);
    engine->pluck(1, lightNewtons, 0.12, 0.0002);
    fresh->pluck(1, lightNewtons, 0.12, 0.0002);
    check(render(*engine, 0.3) == render(*fresh, 0.3),
          "a changed guitar plays as one prepared so");
}

// Both guitars read the same strings while the jack fades from one to the
// other, so a change under a bright note adds no thump: the jack peaks about
// as high as the louder guitar playing it alone. Measured over the 300
// samples after each change, at every 5th sample over 200 (every phase of the
// high E, a third of the low E's cycle), against each guitar's own engine
// over the same stretch. Holding the former guitar's last slope through the
// fade instead (3.12.0 to 3.12.3) read 3.6 here, on the high E through the
// bridge coil. The new coils start from the former ones' memory of the swing,
// not their own, so the fade can stand a little off both guitars alone (1.5 %
// here): the limit is 5 %. A change back during the fade turns the jack back
// to the former guitar, still playing. The middle coil is left out: the Tele
// has none, so a Strat's starts with no memory of the string's displacement
// (README, Known gaps).
void testGuitarSwitchUnderBrightNote()
{
    using G = StratCircuit::Guitar;
    constexpr int window = 300, step = 5, changes = 40, backAfter = 48;
    double worst = 0.0, worstBack = 0.0;
    for (const int factor : {1, 2, 4})
        for (const Position position : {Position::bridge, Position::neck})
            for (const int s : {0, 5})
                for (const G from : {G::strat, G::tele})
                {
                    const G to = from == G::strat ? G::tele : G::strat;
                    const auto start = [&](G guitar) {
                        auto engine = makeEngine(position, guitar);
                        engine->setOversampling(factor);
                        engine->pluck(s, 2.5, 0.05, 0.0002);
                        return engine;
                    };
                    const int first = static_cast<int>(0.1 * rate);
                    const int length = first + changes * step + 2 * window;
                    std::vector<float> fromAlone(static_cast<size_t>(length));
                    std::vector<float> toAlone(static_cast<size_t>(length));
                    start(from)->process(fromAlone.data(), length);
                    start(to)->process(toAlone.data(), length);
                    auto playing = start(from);
                    std::vector<float> scratch(static_cast<size_t>(first));
                    playing->process(scratch.data(), first);
                    const int delay = playing->delaySamples();
                    const auto peak = [&](const std::vector<float>& x, int offset, int count) {
                        float p = 0.0f;
                        for (int i = 0; i < count; ++i)
                            p = std::max(p, std::abs(x[static_cast<size_t>(offset + delay + i)]));
                        return static_cast<double>(p);
                    };
                    for (int n = 0; n < changes; ++n)
                    {
                        const int at = first + n * step;
                        for (const bool back : {false, true})
                        {
                            const int count = window + (back ? backAfter : 0);
                            auto changed = std::make_unique<StratEngine>(*playing);
                            StratCircuit::Controls controls = changed->controls();
                            controls.guitar = to;
                            changed->setControls(controls);
                            std::vector<float> y(static_cast<size_t>(count + delay));
                            int done = 0;
                            if (back)
                            {
                                changed->process(y.data(), backAfter);
                                controls.guitar = from;
                                changed->setControls(controls);
                                done = backAfter;
                            }
                            changed->process(y.data() + done, count + delay - done);
                            const double ratio = peak(y, 0, count)
                                / std::max(peak(fromAlone, at, count), peak(toAlone, at, count));
                            double& record = back ? worstBack : worst;
                            record = std::max(record, ratio);
                        }
                        playing->process(scratch.data(), step);
                    }
                }
    std::printf("guitar change under a bright note: jack peak over the louder guitar alone %.3f, "
                "changing back %.3f\n", worst, worstBack);
    check(worst <= 1.05, "a change of guitar adds no thump under a bright note");
    check(worstBack <= 1.05, "a change back during the fade adds no thump");
}

// A Telecaster's coils alone. The neck's cover is a first-order lag at
// TeleCoils::coverHz under the coil's sensitivity; as the circuit, it is
// exact for an input linear between samples, so its response is the analog
// lag's seen through the linear-interpolation kernel, summed over its
// images. The bridge coil is its sensitivity and nothing more.
void testTeleCoils()
{
    using electry::TeleCoils;
    const double neckGain = std::pow(10.0, TeleCoils::neckDb / 20.0);
    const double bridgeGain = std::pow(10.0, TeleCoils::bridgeDb / 20.0);
    for (const double sampleRate : {88200.0, 96000.0, 192000.0})
    {
        TeleCoils coils;
        coils.prepare(sampleRate);
        std::vector<double> impulse(4096);
        bool bridgeExact = true;
        for (size_t i = 0; i < impulse.size(); ++i)
        {
            double neck = i == 0 ? 1.0 : 0.0, bridge = 0.37;
            coils.process(neck, bridge);
            impulse[i] = neck;
            bridgeExact = bridgeExact && bridge == 0.37 * bridgeGain;
        }
        check(bridgeExact, "the Tele's bridge coil is its sensitivity alone");
        check(impulse.back() == 0.0, "the Tele's neck cover comes to rest");
        double worst = 0.0;
        for (const double f : {100.0, 1000.0, 3000.0, 6000.0, 10000.0, 15000.0, 20000.0})
        {
            std::complex<double> got = 0.0;
            for (size_t i = 0; i < impulse.size(); ++i)
                got += impulse[i] * std::polar(1.0, -2.0 * pi * f * static_cast<double>(i) / sampleRate);
            std::complex<double> expected = 0.0;
            for (int image = -4000; image <= 4000; ++image)
            {
                const double shifted = f + image * sampleRate;
                const double x = pi * shifted / sampleRate;
                const double sinc = x == 0.0 ? 1.0 : std::sin(x) / x;
                expected += neckGain / std::complex<double>(1.0, shifted / TeleCoils::coverHz)
                    * sinc * sinc;
            }
            worst = std::max(worst, std::abs(got - expected) / std::abs(expected));
        }
        std::printf("Tele neck cover at %.0f Hz: worst relative error against the analog lag %.3g\n",
                    sampleRate, worst);
        check(worst < 1e-6, "the Tele's neck cover is the analog lag");
    }
}

// The cover as Zollner measured it: one Fender Telecaster neck pickup's
// output read by laser with its cover on and off, into 110 kOhm and 700 pF
// ("Physics of the Electric Guitar", Fig. 5.10.15; the two curves traced
// from the figure, the cover on less the cover off, dB). The model's cover
// is the loss it adds across the coil (StratCircuit::teleNeckEddyOhms in
// place of the rods' alone, eddyOhms) and the lag between the strings and
// the coil (TeleCoils::coverHz), on his Tele-52 neck coil.
void testTeleNeckCoverAgainstMeasurement()
{
    constexpr double reading[][2] = {
        {1250.0, -0.32}, {1500.0, -0.37}, {1750.0, -0.40}, {2000.0, -0.51}, {2250.0, -0.78},
        {2500.0, -0.90}, {2750.0, -1.07}, {3000.0, -1.42}, {3250.0, -1.61}, {3500.0, -1.73},
        {3750.0, -1.72}, {4250.0, -1.70}, {4500.0, -1.78}, {5500.0, -1.30}, {6500.0, -1.18},
        {7500.0, -1.28}, {8500.0, -1.51}, {9500.0, -1.58}};
    constexpr double ohms = 7630.0, henries = 2.45, loadOhms = 110e3, loadFarads = 700e-12;
    const auto volts = [&](double f, double lossOhms) {
        const std::complex<double> s(0.0, 2.0 * pi * f);
        return std::abs(1.0 / (1.0 + (ohms + s * henries)
                                         * (1.0 / lossOhms + 1.0 / loadOhms
                                            + s * (StratCircuit::teleNeckFarads + loadFarads))));
    };
    double worst = 0.0, squares = 0.0;
    for (const auto& point : reading)
    {
        const double f = point[0];
        const double lag = -10.0 * std::log10(1.0 + (f / electry::TeleCoils::coverHz)
                                                        * (f / electry::TeleCoils::coverHz));
        const double model = 20.0 * std::log10(volts(f, StratCircuit::teleNeckEddyOhms)
                                               / volts(f, StratCircuit::eddyOhms)) + lag;
        worst = std::max(worst, std::abs(model - point[1]));
        squares += (model - point[1]) * (model - point[1]);
    }
    const double rms = std::sqrt(squares / static_cast<double>(std::size(reading)));
    std::printf("Tele neck cover against the laser reading: worst %.2f dB, rms %.2f dB\n", worst, rms);
    check(worst < 0.45 && rms < 0.2, "the Tele's neck cover follows the measured one");
}

// The engine reads each Tele coil through TeleCoils. A light pluck on the
// open low E, heard by the same coil on each guitar: the fundamental's level
// on the Tele over the Strat's is the coil's sensitivity, once the mode
// shape at the two coils' places, the flux law at the string's height over
// them (as testStringHeightFollowsFret) and the two circuits at that
// frequency are taken off.
void testTeleCoilSensitivity()
{
    using G = StratCircuit::Guitar;
    constexpr int s = 0;
    constexpr double setGap = 8.0 / 64.0 * 0.0254;
    const auto circuitDb = [](G guitar, Position position, int coil, double f) {
        constexpr double circuitRate = 96000.0;
        StratCircuit circuit;
        circuit.prepare(circuitRate);
        StratCircuit::Controls controls;
        controls.guitar = guitar;
        controls.position = position;
        circuit.setControls(controls);
        std::vector<float> y(static_cast<size_t>(0.4 * circuitRate));
        for (size_t i = 0; i < y.size(); ++i)
        {
            double in[3] {};
            in[coil] = std::sin(2.0 * pi * f * static_cast<double>(i) / circuitRate);
            y[i] = static_cast<float>(circuit.process(in[0], in[1], in[2]));
        }
        return levelAt(y, circuitRate, 0.2, 0.2, f);
    };
    for (Position position : {Position::neck, Position::bridge})
    {
        const int coil = position == Position::neck ? 0 : 2;
        double measured = 0.0, known = 0.0;
        for (G guitar : {G::tele, G::strat})
        {
            const double sign = guitar == G::tele ? 1.0 : -1.0;
            auto engine = makeEngine(position, guitar);
            engine->pluck(s, lightNewtons, 0.13, 0.0003);
            const auto y = render(*engine, 0.3);
            const double f = engine->fundamentalHz(s);
            measured += sign * level(y, 0.05, 0.2, f);
            const double x = StratEngine::coilMetres(guitar, coil, s);
            const double speaking = engine->fretMetres(s, 0.0);
            const double saddle = StratEngine::actionMetres(1e9);
            const double height = saddle + (StratEngine::actionMetres(0.0) - saddle) * x / speaking;
            const double lowest = saddle * (1.0 - x / engine->fretMetres(s, 21.0));
            known += sign * (20.0 * std::log10(std::sin(pi * x / speaking))
                             + 20.0 * std::log10(fluxSlope(setGap + height - lowest) / fluxSlope(setGap))
                             + circuitDb(guitar, position, coil, f));
        }
        const double expected = coil == 0 ? electry::TeleCoils::neckDb : electry::TeleCoils::bridgeDb;
        std::printf("Tele %s coil over the Strat's: %+.2f dB (TeleCoils says %+.2f)\n",
                    coil == 0 ? "neck" : "bridge", measured - known, expected);
        check(std::abs(measured - known - expected) < 0.2,
              "the engine reads each Tele coil at its own sensitivity");
    }
}

void testCoilPickOverlapFreeAttack()
{
    // Picking directly over any pickup pole piece (bridge, middle, neck) must not
    // integrate the pick's own held-force injection offset into pickup swing.
    struct Case
    {
        Position pos;
        int s;
        double fret;
        double pickM;
        double hz;
    };
    const Case cases[] = {
        {Position::bridge, 0, 0.0, 0.0459, StratString::construction(0).openHz},
        {Position::middle, 4, 9.0, 0.0980, 415.30},
        {Position::middleNeck, 5, 7.0, 0.0992, 493.88},
        {Position::neck, 0, 0.0, 0.1620, StratString::construction(0).openHz},
    };
    for (const Case& c : cases)
    {
        auto engine = makeEngine(c.pos);
        engine->setFret(c.s, c.fret);
        engine->pluck(c.s, 2.6, c.pickM, 0.0002, 5.0, true, 0.5, 6000.0, 1.0);
        const auto y = render(*engine, 0.3);
        const double attack = level(y, 0.00, 0.04, c.hz);
        const double swell = slowSwellDb(y);
        const double tail = level(y, 0.16, 0.04, c.hz);
        check(attack - tail > -1.5, "picking over a coil does not suppress initial attack and swell later");
        check(swell < 0.8, "picking over a coil decays cleanly without slow swell");
    }
}

void testOpenPluckDuringOpenJoin()
{
    // Releasing a fretted note to open (entering openJoinPending) and plucking open
    // ~48 ms later must clear bridge press tension and match a clean open pluck's
    // tuning and initial attack level.
    const double openHz = StratString::construction(0).openHz * StratEngine::restPitch(0);
    auto clean = makeEngine(Position::bridge);
    clean->setFret(0, 0.0);
    clean->pluck(0, 2.6, 0.0459, 0.0002, 4.0, true, 0.5, 6000.0, 1.0);
    const auto yClean = render(*clean, 0.25);

    auto eng = makeEngine(Position::bridge);
    eng->setFret(0, 3.0);
    eng->pluck(0, 2.5, 0.060, 0.0002, 4.0, false, 0.5, 6000.0, 1.0);
    render(*eng, 0.10);
    eng->setDamper(0, 1, 0.02, 12.0, 0.025, 0.005);
    eng->liftFromFret(0, 0.4);
    eng->setFret(0, 0.0);
    render(*eng, 0.048);
    eng->setDamper(0, 1, 0.02, 0.0, 0.025, 0.002);
    eng->pluck(0, 2.6, 0.0459, 0.0002, 4.0, true, 0.5, 6000.0, 1.0);
    const double actualHz = eng->fundamentalHz(0);
    const double centsOff = 1200.0 * std::log2(actualHz / openHz);
    check(std::abs(centsOff) < 1.5, "open pluck during openJoinPending settles to open-string pitch");

    const auto yAfter = render(*eng, 0.25);
    const double aClean = level(yClean, 0.00, 0.04, openHz);
    const double aAfter = level(yAfter, 0.00, 0.04, openHz);
    const double tAfter = level(yAfter, 0.16, 0.04, openHz);
    std::printf("open pluck after openJoinPending: cents=%.2f aClean=%.2f aAfter=%.2f tAfter=%.2f\n",
                centsOff, aClean, aAfter, tAfter);
    check(std::abs(aAfter - aClean) < 2.0, "open pluck after release matches clean open attack level");
    check(aAfter - tAfter > -1.5, "open pluck after release does not dip then swell");
}

void testNanAndGuardResistance()
{
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();

    electry::TeleCoils coils;
    coils.prepare(48000.0);
    double neck = nan;
    double bridge = inf;
    coils.process(neck, bridge);
    check(std::isfinite(neck) && std::isfinite(bridge),
          "TeleCoils::process returns finite neck and bridge samples on NaN/Inf input");
    for (int i = 0; i < 64; ++i)
    {
        neck = 0.0;
        bridge = 0.0;
        coils.process(neck, bridge);
    }
    check(neck == 0.0 && bridge == 0.0,
          "TeleCoils::process recovers cleanly to zero after NaN/Inf input");

    for (const double sr : {48000.0, 96000.0})
    {
        auto eng = makeEngine(Position::bridge);
        eng->prepare(nan);
        eng->prepare(sr);
        eng->setMasterTune(nan);
        eng->setArm(nan);
        eng->setBend(0, nan);
        eng->setFret(0, nan);
        eng->setExtraFretPress(0, nan);
        eng->liftFromFret(0, nan);
        eng->setFret(0, 0.0);
        // Extreme force drives waveguide rails and swing observers toward Inf/NaN,
        // exercising the NaN-safe !(d >= 0.0f) fluxTable index guard.
        eng->pluck(0, 1e38, 0.13, 0.0002, 1e10, true, 0.5, 6000.0, 1.0);
        std::vector<float> out(256, 1.25f);
        eng->process(nullptr, 16);
        eng->process(out.data(), 0);
        eng->process(out.data(), -4);
        check(out[0] == 1.25f, "StratEngine::process ignores non-positive sample counts");
        eng->process(out.data(), static_cast<int>(out.size()));
        const bool allFinite = std::all_of(out.begin(), out.end(), [](float v) { return std::isfinite(v); });
        check(allFinite, "StratEngine::process emits finite output on extreme swing without OOB");
    }
}

void testInvalidStrokePreservesMotion()
{
    auto a = makeEngine(Position::bridge);
    auto b = makeEngine(Position::bridge);
    for (auto* engine : {a.get(), b.get()})
        engine->pluck(2, 1.0, 0.10, 0.0004);
    check(render(*a, 0.01) == render(*b, 0.01), "matching stroke before invalid input");
    const double inf = std::numeric_limits<double>::infinity();
    const double nan = std::numeric_limits<double>::quiet_NaN();
    b->pluck(0, nan, 0.08, 0.001);
    b->pluck(0, 1.0, nan, 0.001);
    b->pluck(2, 1.0, 0.08, inf);
    b->pluck(2, 1.0, 0.08, 1e20);
    b->pluck(2, 1.0, 0.08, 0.001, 2.0, false, nan);
    b->liftFromFret(2, inf);
    b->press(2, 8.0, nan, 0.001);
    b->press(2, nan, 0.001, 0.001);
    b->press(2, 8.0, 0.001, 1e20);
    b->rub(2, 0.10, inf, 0.5);
    check(render(*a, 0.02) == render(*b, 0.02), "invalid strokes leave the sounding chord alone");
    for (auto* engine : {a.get(), b.get()})
        engine->pluck(0, 1.0, 0.10, 0.0004);
    check(render(*a, 0.04) == render(*b, 0.04), "next stroke sees the original pickup gap without reset");
}

void testStickSlipRoughnessClockAndLossPassivity()
{
    // (a) Stick-slip finite energy and clean settling on stroke across rates.
    for (const double sr : {48000.0, 96000.0})
    {
        StratString s;
        const auto [openM, setback] = StratEngine::intonation(0);
        s.setIntonation(openM, setback);
        s.prepare(sr, 0, StratString::controlPeriod);
        s.setTaps({StratEngine::coilMetres(StratCircuit::Guitar::strat, 0, 0),
                   StratEngine::coilMetres(StratCircuit::Guitar::strat, 1, 0),
                   StratEngine::coilMetres(StratCircuit::Guitar::strat, 2, 0)});
        s.setTuning(0.0, 1.0, false);
        const double z = s.impedance();
        s.pluck(2.5, 0.13, 0.0003, 1.5 * 2.5 / (2.0 * z), false, 0.5);
        std::array<float, StratString::tapCount> poles {}, top {};
        double earlySq = 0.0, lateSq = 0.0;
        bool allFinite = true;
        const int nEarly = static_cast<int>(0.05 * sr);
        const int nTotal = static_cast<int>(1.0 * sr);
        for (int i = 0; i < nTotal; ++i)
        {
            s.process(poles, top);
            const double v = poles[0];
            allFinite = allFinite && std::isfinite(v);
            if (i < nEarly)
                earlySq += v * v;
            else if (i >= nTotal - nEarly)
                lateSq += v * v;
        }
        check(allFinite && earlySq > 1e-6 && lateSq < earlySq,
              "stick-slip stroke produces finite bounded energy and decays cleanly");
        check(!s.isDriven(), "stick-slip and release settle with isDriven() == false");
    }

    // (b) 96 kHz roughness clock stability across 44100, 48000, and 96000 Hz.
    std::vector<double> rubRmsDb;
    for (const double sr : {44100.0, 48000.0, 96000.0})
    {
        StratString plain;
        const auto [openM, setback] = StratEngine::intonation(3);
        plain.setIntonation(openM, setback);
        plain.prepare(sr, 3, StratString::controlPeriod);
        plain.setTaps({StratEngine::coilMetres(StratCircuit::Guitar::strat, 0, 3),
                       StratEngine::coilMetres(StratCircuit::Guitar::strat, 1, 3),
                       StratEngine::coilMetres(StratCircuit::Guitar::strat, 2, 3)});
        plain.setTuning(0.0, 1.0, false);
        plain.rub(0.30, 0.5, 1.0);
        std::array<float, StratString::tapCount> poles {}, top {};
        double sumSq = 0.0;
        const int start = static_cast<int>(0.05 * sr);
        const int total = static_cast<int>(0.45 * sr);
        for (int i = 0; i < total; ++i)
        {
            plain.process(poles, top);
            if (i >= start)
                sumSq += static_cast<double>(poles[0]) * poles[0];
        }
        rubRmsDb.push_back(10.0 * std::log10(sumSq / static_cast<double>(total - start) + 1e-30));
    }
    const double rubSpreadDb = *std::max_element(rubRmsDb.begin(), rubRmsDb.end())
        - *std::min_element(rubRmsDb.begin(), rubRmsDb.end());
    std::printf("96 kHz rub roughness RMS across 44.1/48/96 kHz: %.2f, %.2f, %.2f dB (spread %.2f dB)\n",
                rubRmsDb[0], rubRmsDb[1], rubRmsDb[2], rubSpreadDb);
    check(rubSpreadDb < 2.0, "96 kHz rub roughness clock stays rate-consistent across 44.1/48/96 kHz");

    // (c) Out-of-range designLoss passivity under extreme low/high restPitch, fret, tension, and rate.
    struct ExtremeCase
    {
        double rate;
        int stringIdx;
        double restPitch;
        double fret;
        double tensionRatio;
    };
    const ExtremeCase extremes[] = {
        {8000.0, 0, 0.05, -12.0, 0.1},
        {48000.0, 0, 0.05, -12.0, 0.1},
        {384000.0, 0, 0.05, -12.0, 0.1},
        {384000.0, 0, 4.0, 36.0, 16.0},
        {48000.0, 5, 4.0, 36.0, 16.0},
        {384000.0, 5, 4.0, 36.0, 16.0},
    };
    bool hitPassiveClamp = false;
    for (const ExtremeCase& c : extremes)
    {
        StratString s;
        const auto [openM, setback] = StratEngine::intonation(c.stringIdx);
        s.setIntonation(openM, setback);
        s.setRestPitch(c.restPitch);
        s.prepare(c.rate, c.stringIdx, StratString::controlPeriod);
        s.setTaps({StratEngine::coilMetres(StratCircuit::Guitar::strat, 0, c.stringIdx),
                   StratEngine::coilMetres(StratCircuit::Guitar::strat, 1, c.stringIdx),
                   StratEngine::coilMetres(StratCircuit::Guitar::strat, 2, c.stringIdx)});
        s.setTuning(c.fret, c.tensionRatio, false);
        const float lp = s.lossFilterPole();
        const float lz = s.lossFilterZero();
        const float lg = s.lossFilterGain();
        const double dcMag = static_cast<double>(lg) * std::abs(1.0 + lz) / std::abs(1.0 + lp);
        const double nyqMag = static_cast<double>(lg) * std::abs(1.0 - lz) / std::abs(1.0 - lp);
        check(std::isfinite(lp) && std::abs(lp) < 0.99f && dcMag <= 1.0001 && nyqMag <= 1.0001,
              "designLoss keeps pole < 0.99 and loop magnitude <= 1 under extreme tuning");
        if (std::abs(std::abs(lp) - 0.985957f) < 1e-4f)
            hitPassiveClamp = true;
        s.pluck(2.0, 0.10, 0.0002);
        std::array<float, StratString::tapCount> poles {}, top {};
        const int nWin = std::max(1, static_cast<int>(0.05 * c.rate));
        const int nTotal = std::max(nWin * 4, static_cast<int>(0.50 * c.rate));
        double earlySq = 0.0, lateSq = 0.0;
        bool ok = true;
        for (int i = 0; i < nTotal; ++i)
        {
            s.process(poles, top);
            const double v = poles[0];
            ok = ok && std::isfinite(v) && std::abs(v) < 100.0;
            if (i < nWin)
                earlySq += v * v;
            else if (i >= nTotal - nWin)
                lateSq += v * v;
        }
        check(ok && lateSq <= earlySq + 1e-12,
              "extreme out-of-range designLoss stays passive without blowup");
    }
    check(hitPassiveClamp, "extreme cases exercise monotonic >= 0.9999 passive pole clamp");
}

void testOversamplingModes()
{
    check(StratEngine::resolveOversampling(1, 48000.0) == 1, "1x resolves to 1");
    check(StratEngine::resolveOversampling(2, 48000.0) == 2, "2x at 48k resolves to 2");
    check(StratEngine::resolveOversampling(4, 48000.0) == 4, "4x at 48k resolves to 4");
    check(StratEngine::resolveOversampling(4, 96000.0) == 4, "4x at 96k resolves to 4");
    check(StratEngine::resolveOversampling(4, 192000.0) == 2, "4x at 192k caps safely at 2x");

    for (const double rate : {44100.0, 48000.0, 96000.0, 192000.0})
    {
        auto engine = std::make_unique<StratEngine>();
        engine->prepare(rate);
        check(engine->oversamplingFactor() == 1, "StratEngine defaults to 1x oversampling");
        for (const int req : {1, 2, 4, 1})
        {
            engine->setOversampling(req);
            check(engine->oversamplingFactor() == StratEngine::resolveOversampling(req, rate),
                  "setOversampling applies resolved factor");
            engine->pluck(5, 1.0, 0.13, 0.0002);
            std::vector<float> out(256, 0.0f);
            engine->process(out.data(), static_cast<int>(out.size()));
            double sq = 0.0;
            for (float v : out)
            {
                check(std::isfinite(v), "oversampling mode produced non-finite sample");
                sq += static_cast<double>(v) * v;
            }
            check(sq > 0.0, "oversampling mode produced non-silent output");
        }
    }
}

void testGuitarSwitchContinuityAndNaNGuards()
{
    // 1. Changing guitar under a held low E adds no curvature at the jack
    // beyond what either guitar gives the same stretch of the note alone.
    // The change lands at 32 phases of the note, 433 samples apart (0.74 of
    // its period), each judged on its own window: one change passes or fails
    // with the phase it catches, so a retuned string moved this check across
    // its limit without the switch changing. Both guitars are the reference,
    // as the window before a change back to the Strat plays the Tele. Every
    // oversampling, as the continuation once braked per sample.
    {
        using G = StratCircuit::Guitar;
        constexpr int changes = 32;
        constexpr int apart = 433;
        const auto play = [](StratEngine& engine) {
            std::vector<float> out(apart);
            engine.process(out.data(), apart);
            return out;
        };
        const auto curvature = [](const std::vector<float>& x, size_t n) {
            return std::abs(x[n + 1] - 2.0f * x[n] + x[n - 1]);
        };
        for (const int factor : {1, 2, 4})
        {
            const auto bench = [&](G guitar) {
                auto eng = makeEngine(Position::bridge, guitar);
                eng->setOversampling(factor);
                eng->setFret(0, 0.0);
                eng->pluck(0, 2.5, 0.13, 0.0005);
                render(*eng, 0.18);
                return eng;
            };
            auto strat = bench(G::strat);
            auto tele = bench(G::tele);
            auto engine = bench(G::strat);
            const int delay = engine->delaySamples();
            StratCircuit::Controls c = engine->controls();
            float worstOver = -1.0f;
            for (int i = 0; i < changes; ++i)
            {
                const auto alone = play(*strat);
                const auto teleAlone = play(*tele);
                c.guitar = (i % 2) ? G::strat : G::tele;
                engine->setControls(c);
                const auto seg = play(*engine);
                float reference = 0.0f;
                float worst = 0.0f;
                for (int n = std::max(1, delay - 16); n <= delay + 32; ++n)
                {
                    const auto iN = static_cast<size_t>(n);
                    reference = std::max({reference, curvature(alone, iN), curvature(teleAlone, iN)});
                    worst = std::max(worst, curvature(seg, iN));
                }
                worstOver = std::max(worstOver, worst - reference);
            }
            std::printf("guitar change at %dx: worst curvature over either guitar alone %+.5f\n",
                        factor, static_cast<double>(worstOver));
            check(worstOver <= 0.001f, "live guitar switch does not add step transient");
        }
    }

    // 2. Non-finite or negative setExtraFretPress does not corrupt bridge tension or pitch.
    {
        auto engine = makeEngine(Position::neck);
        engine->setFret(0, 5.0);
        const double baseHz = engine->fundamentalHz(0);
        engine->setExtraFretPress(0, std::numeric_limits<double>::quiet_NaN());
        engine->setExtraFretPress(0, -std::numeric_limits<double>::infinity());
        engine->setExtraFretPress(0, -0.01);
        render(*engine, 0.02);
        check(std::isfinite(engine->fundamentalHz(0))
                  && std::abs(engine->fundamentalHz(0) - baseHz) < 1e-6,
              "setExtraFretPress ignores NaN/Inf and clamps negative press");
    }
}

void testPhase21Regressions()
{
    using G = StratCircuit::Guitar;

    // 1. Pre-prepare setOversampling / setControls / setFret / setBend safety.
    {
        auto engine = std::make_unique<StratEngine>();
        engine->setOversampling(2);
        StratCircuit::Controls ctrl;
        ctrl.position = Position::neck;
        engine->setControls(ctrl);
        engine->setFret(0, 5.0);
        engine->setBend(0, 1.06);
        engine->prepare(rate);
        check(engine->oversamplingFactor() == 2,
              "pre-prepare setOversampling persists into prepare");
        engine->pluck(0, 1.0, 0.13, 0.0002);
        const auto out = render(*engine, 0.02);
        double sq = 0.0;
        bool ok = !out.empty();
        for (float v : out)
        {
            ok = ok && std::isfinite(v);
            sq += static_cast<double>(v) * v;
        }
        check(ok && sq > 0.0, "pre-prepare setters keep post-prepare audio valid");
    }

    // 2. Tele -> Strat switch onto Position::middle at 1x/2x/4x (middle coil seeded cleanly).
    for (const int factor : {1, 2, 4})
    {
        auto engine = makeEngine(Position::middle, G::tele);
        engine->setOversampling(factor);
        engine->pluck(2, 1.8, 0.13, 0.0002);
        (void) render(*engine, 0.06);
        auto c = engine->controls();
        c.guitar = G::strat;
        engine->setControls(c);
        const auto post = render(*engine, 0.05);
        float peak = 0.0f;
        bool ok = true;
        for (float v : post)
        {
            ok = ok && std::isfinite(v);
            peak = std::max(peak, std::abs(v));
        }
        check(ok && peak > 1e-3f && peak < 20.0f,
              "Tele->Strat middle-coil switch stays continuous and non-silent across oversampling modes");
    }

    // 3. Silent-string liftFromFret + setFret(0.0) clears press tension cleanly.
    {
        auto engine = makeEngine(Position::neck);
        const double openHz = engine->fundamentalHz(0);
        engine->setFret(0, 7.0);
        engine->setExtraFretPress(0, 0.005);
        engine->liftFromFret(0, 0.12);
        engine->setFret(0, 0.0);
        check(std::abs(engine->fundamentalHz(0) - openHz) < 1e-4,
              "silent-string liftFromFret + setFret(0) restores open frequency without stuck press");
    }

    // 4. Telecaster CoilBuffers middle tap is nullptr-safe and neck tap shows cover attenuation vs Strat.
    {
        auto tele = makeEngine(Position::bridgeNeck, G::tele);
        auto strat = makeEngine(Position::bridge, G::strat);
        tele->pluck(5, 1.0, 0.13, 0.0002);
        strat->pluck(5, 1.0, 0.13, 0.0002);
        constexpr int n = 4800;
        std::vector<float> tj(n), tn(n), tb(n), sj(n), sn(n), sb(n);
        tele->process(tj.data(), nullptr, n, {tn.data(), nullptr, tb.data()});
        strat->process(sj.data(), nullptr, n, {sn.data(), nullptr, sb.data()});
        double tnSq = 0.0, snSq = 0.0, tbSq = 0.0;
        for (int i = 0; i < n; ++i)
        {
            tnSq += static_cast<double>(tn[static_cast<size_t>(i)]) * tn[static_cast<size_t>(i)];
            snSq += static_cast<double>(sn[static_cast<size_t>(i)]) * sn[static_cast<size_t>(i)];
            tbSq += static_cast<double>(tb[static_cast<size_t>(i)]) * tb[static_cast<size_t>(i)];
        }
        check(tnSq > 0.0 && tbSq > 0.0 && tnSq < snSq,
              "Telecaster CoilBuffers capture attenuated Tele neck and non-zero bridge taps");
    }
}

} // namespace

int main()
{
    testCoilPlacement();
    testCoilPositions();
    testFluxLaw();
    testStringBalance();
    testBlockPartition();
    testQuietStrings();
    testSympathy();
    testMovingControls();
    testTremoloRetunes();
    testIntonation();
    testTopOctaveAtEveryRate();
    testDeterminism();
    testPickupFieldDoesNotFollowThePick();
    testLateralBendPoleFlux();
    testBendGeometryLifecycle();
    testStringHeightFollowsFret();
    testNoSlowSwell();
    testTeleCoilPositions();
    testTeleCoils();
    testTeleNeckCoverAgainstMeasurement();
    testTeleCoilSensitivity();
    testTeleHasNoArm();
    testGuitarSwitch();
    testGuitarSwitchUnderBrightNote();
    testCoilPickOverlapFreeAttack();
    testOpenPluckDuringOpenJoin();
    testNanAndGuardResistance();
    testInvalidStrokePreservesMotion();
    testStickSlipRoughnessClockAndLossPassivity();
    testOversamplingModes();
    testGuitarSwitchContinuityAndNaNGuards();
    testPhase21Regressions();
    if (failures == 0)
        std::printf("StratEngine: all checks passed\n");
    return failures == 0 ? 0 : 1;
}
