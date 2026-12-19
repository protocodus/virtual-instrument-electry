// The performer as a guitarist: chord shapes on the strings a player would
// use, strums that cross the strings in order and alternate, releases that
// stop a note unless the pedal is down and quiet the free strings with it,
// legato and slides on the ringing
// string, harmonics at their pitch, pinch harmonics, the palm, the arm and
// finger bends, the stroke and damping keyswitches, and the same sound
// whatever the host's block size.
#include "DSP/StratPerformer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <tuple>
#include <utility>
#include <vector>

namespace
{
using electry::StratEngine;
using electry::StratPerformer;
using electry::StratString;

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
// The output limiter's ceiling in volts (10 V is 0 dBFS), with float rounding.
constexpr float ceilingVolts = 10.0f * static_cast<float>(electry::StratPerformer::outputCeiling) * 1.0001f;
constexpr int openNote[6] = {40, 45, 50, 55, 59, 64};

// What a fret plays over the open string on the intonated guitar
// (StratEngine::intonation): the open speaking length over the length from
// the fret to the set-back saddle. The bridge's tension ratio comes on top.
double fretRatio(int s, double fret)
{
    const auto [open, setback] = StratEngine::intonation(s);
    return fret > 0.0 ? open / (StratString::scaleMetres * std::pow(2.0, -fret / 12.0) + setback)
                      : 1.0;
}

// The open string where the player tuned it (StratEngine::restPitch).
double tunedHz(int s)
{
    return StratString::construction(s).openHz * StratEngine::restPitch(s);
}

std::unique_ptr<StratPerformer> makePerformer()
{
    auto p = std::make_unique<StratPerformer>();
    p->prepare(rate);
    return p;
}

std::vector<float> render(StratPerformer& p, double seconds, int block = 480)
{
    std::vector<float> out(static_cast<size_t>(seconds * rate));
    for (size_t done = 0; done < out.size();)
    {
        const int n = static_cast<int>(std::min<size_t>(static_cast<size_t>(block),
                                                        out.size() - done));
        p.render(out.data() + done, n);
        done += static_cast<size_t>(n);
    }
    return out;
}

double level(const std::vector<float>& x, double start, double length, double f)
{
    const int a = static_cast<int>(start * rate), n = static_cast<int>(length * rate);
    std::complex<double> sum = 0.0;
    for (int i = 0; i < n; ++i)
        sum += static_cast<double>(x[static_cast<size_t>(a + i)])
            * (0.5 - 0.5 * std::cos(2.0 * pi * (i + 0.5) / n))
            * std::polar(1.0, -2.0 * pi * f * (a + i) / rate);
    return 20.0 * std::log10(std::abs(sum) + 1e-30);
}

double energy(const std::vector<float>& x, double start, double length)
{
    double sum = 0.0;
    for (int i = static_cast<int>(start * rate); i < static_cast<int>((start + length) * rate); ++i)
        sum += static_cast<double>(x[static_cast<size_t>(i)]) * x[static_cast<size_t>(i)];
    return sum;
}

void testChordShapes()
{
    struct Shape
    {
        const char* name;
        int notes[6];
        int frets[6]; // -1 not played
    };
    const Shape shapes[] = {
        {"E", {40, 47, 52, 56, 59, 64}, {0, 2, 2, 1, 0, 0}},
        {"A", {45, 52, 57, 61, 64, 0}, {-1, 0, 2, 2, 2, 0}},
        {"G", {43, 47, 50, 55, 59, 67}, {3, 2, 0, 0, 0, 3}},
        {"D", {50, 57, 62, 66, 0, 0}, {-1, -1, 0, 2, 3, 2}},
        {"C", {48, 52, 55, 60, 64, 0}, {-1, 3, 2, 0, 1, 0}},
        {"F", {41, 48, 53, 57, 60, 65}, {1, 3, 3, 2, 1, 1}},
    };
    auto p = makePerformer();
    for (const Shape& shape : shapes)
    {
        for (int n : shape.notes)
            if (n > 0)
                p->noteOn(0, n, 100);
        render(*p, 0.1);
        bool same = true;
        for (int s = 0; s < 6; ++s)
            same = same
                && (shape.frets[s] < 0 ? p->stringNote(s) < 0
                                       : p->stringFret(s) == shape.frets[s]
                                             && p->stringNote(s) == openNote[s] + shape.frets[s]);
        if (!same)
            std::printf("  shape %s differs\n", shape.name);
        check(same, "open chords take the shapes a guitarist plays");
        for (int n : shape.notes)
            if (n > 0)
                p->noteOff(0, n);
        render(*p, 0.05);
    }
}

// First sample at which each string is struck. (Sounding will not do: a
// stroke sets the others moving through the neck at once.)
std::array<int, 6> onsets(StratPerformer& p, int samples)
{
    std::array<int, 6> first {};
    first.fill(-1);
    float y = 0.0f;
    for (int i = 0; i < samples; ++i)
    {
        p.render(&y, 1);
        for (int s = 0; s < 6; ++s)
            if (first[static_cast<size_t>(s)] < 0 && p.engine().isDriven(s))
                first[static_cast<size_t>(s)] = i;
    }
    return first;
}

bool paced(const std::array<int, 6>& onset, std::initializer_list<int> order, int pace)
{
    int expected = 0;
    for (int s : order)
    {
        if (onset[static_cast<size_t>(s)] != expected)
            return false;
        expected += pace;
    }
    return true;
}

void testStrums()
{
    electry::StratControls controls;
    // Every stroke here is at velocity 100, which crosses a string in 10 ms
    // at this setting (strumTravelSeconds).
    controls.strumSeconds = 0.010 * 100.0 / 77.0;
    const int pace = static_cast<int>(std::lround(StratPerformer::strumTravelSeconds(controls.strumSeconds, 100) * rate));

    // A stroke from rest goes down, low string first, at the strum pace.
    auto p = makePerformer();
    p->setControls(controls);
    for (int n : {40, 47, 52, 56, 59, 64})
        p->noteOn(0, n, 100);
    const auto down = onsets(*p, 6 * pace);
    bool ordered = true;
    for (int s = 0; s < 6; ++s)
        ordered = ordered && down[static_cast<size_t>(s)] == s * pace;
    check(ordered, "a down-stroke crosses the strings low to high at the strum pace");

    // One that follows quickly comes back up, high string first.
    auto q = makePerformer();
    q->setControls(controls);
    q->noteOn(0, 40, 100);
    render(*q, 0.1, 1);
    for (int n : {45, 52, 57, 61, 64})
        q->noteOn(0, n, 100);
    const auto up = onsets(*q, 12 * pace);
    check(paced(up, {5, 4, 3, 2, 1}, pace), "a stroke that follows quickly goes up, high to low");
    // A slow strum still alternates: an upstroke 0.75 s on, a quarter at
    // 80 bpm (owner, 2026-11-23; it was a downstroke past 0.35 s).
    auto slow = makePerformer();
    slow->setControls(controls);
    slow->noteOn(0, 40, 100);
    render(*slow, 0.75, 1);
    for (int n : {45, 52, 57, 61, 64})
        slow->noteOn(0, n, 100);
    check(paced(onsets(*slow, 12 * pace), {5, 4, 3, 2, 1}, pace),
          "a slow strum's next stroke still comes back up");
    // After the hand has rested it starts down again.
    auto r = makePerformer();
    r->setControls(controls);
    r->noteOn(0, 64, 100);
    render(*r, 2.5, 1);
    for (int n : {40, 47, 52, 56, 59})
        r->noteOn(0, n, 100);
    const auto again = onsets(*r, 12 * pace);
    check(paced(again, {0, 1, 2, 3, 4}, pace), "after a rest the next stroke goes down");

    // A harder stroke crosses the strings faster: the setting is the pace at
    // velocity 77, and a soft stroke is at most twice as slow.
    const auto lastOnset = [&](int velocity) {
        auto h = makePerformer();
        h->setControls(controls);
        for (int n : {40, 47, 52, 56, 59, 64})
            h->noteOn(0, n, velocity);
        return onsets(*h, static_cast<int>(12 * controls.strumSeconds * rate))[5];
    };
    const auto across = [&](double factor) { return std::lround(5 * factor * controls.strumSeconds * rate); };
    check(lastOnset(77) == across(1.0) && lastOnset(127) == across(77.0 / 127.0)
              && lastOnset(20) == across(2.0) && lastOnset(127) < lastOnset(77),
          "the stroke's velocity sets its pace across the strings");
}

// Measure the actual string drive, not the level or brightest point of an
// attack. Open strings exclude anticipatory fretting noises from the probe.
void testPickTiming()
{
    for (const bool lookahead : {false, true})
        for (const double feel : {0.0, 0.25, 1.0})
            for (const double spread : {0.0, 0.00325})
            {
                auto p = makePerformer();
                electry::StratControls controls;
                controls.playerNoise = feel;
                controls.lookahead = lookahead;
                controls.strumSeconds = spread;
                p->setControls(controls);
                // The strings are struck before the output limiter's delay.
                const int latency = p->latencySamples() - protocodus::OutputStage<1>::DelayFor(rate);

                // Unaligned MIDI offsets on successive strings, including a
                // repick. A nonzero strum setting leaves each single on time.
                for (const int s : {0, 2})
                {
                    render(*p, 0.037, 17);
                    p->noteOn(0, openNote[s], 90, s);
                    const auto first = onsets(*p, latency + 1);
                    check(first[static_cast<size_t>(s)] == latency,
                          "single strokes keep their MIDI frames at every Player Feel setting");
                    p->noteOff(0, openNote[s]);
                }
                // isDriven includes the DC-blocked pick tail. Let that force
                // expire before using it to observe a repick on the same string.
                render(*p, 1.7);
                p->noteOn(0, openNote[0], 100, 0);
                check(onsets(*p, latency + 1)[0] == latency,
                      "a repick keeps its MIDI frame at every Player Feel setting");
                render(*p, 0.073, 31);

                // Force the direction and skip a string in the shape. Only
                // distance crossed, strum pace and velocity affect the offset.
                p->noteOn(0, StratPerformer::firstStrokeKey, 1);
                for (const int s : {1, 3, 4})
                    p->noteOn(0, openNote[s], 100, s);
                const double travel = StratPerformer::strumTravelSeconds(spread, 100);
                const auto chord = onsets(*p, latency + static_cast<int>(std::lround(3 * travel * rate)) + 1);
                for (const int s : {1, 3, 4})
                    check(chord[static_cast<size_t>(s)] == latency + std::lround((s - 1) * travel * rate),
                          "a chord has only the explicit strum distance at every Player Feel setting");
            }
}

// The stroke keyswitches: G1 latches downstrokes, G#1 upstrokes and A1 the
// alternating hand of testStrums.
void testStrokeKeys()
{
    electry::StratControls controls;
    // Every stroke here is at velocity 100, which crosses a string in 10 ms
    // at this setting (strumTravelSeconds).
    controls.strumSeconds = 0.010 * 100.0 / 77.0;
    const int pace = static_cast<int>(std::lround(StratPerformer::strumTravelSeconds(controls.strumSeconds, 100) * rate));

    auto p = makePerformer();
    p->setControls(controls);
    p->noteOn(0, StratPerformer::firstStrokeKey + 1, 1);
    check(p->stroke() == StratPerformer::Stroke::up, "G#1 latches upstrokes");
    for (int n : {40, 47, 52, 56, 59, 64})
        p->noteOn(0, n, 100);
    const auto up = onsets(*p, 6 * pace);
    bool ordered = true;
    for (int s = 0; s < 6; ++s)
        ordered = ordered && up[static_cast<size_t>(s)] == (5 - s) * pace;
    check(ordered, "an upstroke from rest crosses the strings high to low");

    auto q = makePerformer();
    q->setControls(controls);
    q->noteOn(0, StratPerformer::firstStrokeKey, 1);
    q->noteOn(0, 40, 100);
    render(*q, 0.1, 1);
    for (int n : {45, 52, 57, 61, 64})
        q->noteOn(0, n, 100);
    const auto down = onsets(*q, 12 * pace);
    check(paced(down, {1, 2, 3, 4, 5}, pace), "with downstrokes latched a quick second stroke goes down too");

    // Back to alternating after upstrokes: from rest down, then a quick one up.
    auto r = makePerformer();
    r->setControls(controls);
    r->noteOn(0, StratPerformer::firstStrokeKey + 1, 1);
    r->noteOn(0, StratPerformer::firstStrokeKey + 2, 1);
    check(r->stroke() == StratPerformer::Stroke::alternate, "A1 latches alternate strokes");
    r->noteOn(0, 40, 100);
    render(*r, 0.1, 1);
    for (int n : {45, 52, 57, 61, 64})
        r->noteOn(0, n, 100);
    const auto back = onsets(*r, 12 * pace);
    check(paced(back, {5, 4, 3, 2, 1}, pace), "alternating again, a quick stroke after one from rest goes up");
}

// B1 latches the fingers: plucked further from the bridge and let go more
// slowly, a note keeps its fundamental and loses its top against the pick's.
void testFingerKey()
{
    const auto tilt = [](bool fingers) {
        auto p = makePerformer();
        if (fingers)
            p->noteOn(0, StratPerformer::fingerKey, 1);
        p->noteOn(0, 45, 100);
        const auto x = render(*p, 0.3);
        return level(x, 0.02, 0.2, 110.0 * 12.0) - level(x, 0.02, 0.2, 110.0);
    };
    check(tilt(true) < tilt(false) - 3.0, "a finger-plucked note is darker than a picked one");

    auto p = makePerformer();
    p->noteOn(0, StratPerformer::fingerKey, 1);
    check(p->isFingerPlucking(), "B1 latches finger plucking");
    p->noteOn(0, StratPerformer::firstStrokeKey, 1);
    check(!p->isFingerPlucking(), "G1 takes the pick back");

    // The fingers ignore the stroke latched before them.
    const auto chord = [](int strokeKey, bool fingers) {
        auto q = makePerformer();
        q->noteOn(0, strokeKey, 1);
        if (fingers)
            q->noteOn(0, StratPerformer::fingerKey, 1);
        for (int n : {45, 52, 57, 61, 64})
            q->noteOn(0, n, 100);
        return render(*q, 0.3);
    };
    const int down = StratPerformer::firstStrokeKey, up = down + 1;
    check(chord(up, false) != chord(down, false), "the pick's upstroke is not its downstroke");
    check(chord(up, true) == chord(down, true) && chord(down + 2, true) == chord(down, true),
          "the fingers pluck alike whatever stroke is latched");
}

void testReleasedChordCancelsLatePick()
{
    enum class Stop { lift, sustain, damp };
    for (Stop stop : {Stop::lift, Stop::sustain, Stop::damp})
    {
        const bool pedal = stop == Stop::sustain;
        auto p = makePerformer();
        electry::StratControls c;
        c.strumSeconds = 0.040;
        c.timingSync = true;
        c.articulationTiming = 1.0;
        p->setTempoBpm(40.0);
        p->setControls(c);
        p->sustain(pedal);
        p->noteOn(0, 40, 34, 0);
        p->noteOn(0, 64, 34, 5);
        check(p->hasActiveNotes(), "a pending chord counts before the first render");
        render(*p, 0.030);
        p->noteOff(0, 40);
        p->noteOff(0, 64);
        render(*p, 0.040);
        if (stop == Stop::damp)
            p->noteOn(0, StratPerformer::dampKey, 100);
        render(*p, 0.030);
        if (stop == Stop::damp)
            p->noteOff(0, StratPerformer::dampKey);
        render(*p, 0.180);
        // Here the chord grace period has expired. Only a pedal can
        // keep the high E under the hand for its pick at 600 ms.
        check(p->stringNote(5) == (pedal ? 64 : -1), "only the pedal retains the late string");
        render(*p, 0.310);
        // Detect the high string independently of any low E tail.
        const auto first = onsets(*p, static_cast<int>(0.020 * rate));
        check(first[5] == (pedal ? static_cast<int>(0.010 * rate) : -1),
              "only the sustained chord gets a late high E attack at 600 ms");
        const auto tail = render(*p, 0.220);
        check(pedal ? energy(tail, 0.03, 0.15) > 1.0 : energy(tail, 0.03, 0.15) < 0.01,
              "an unplayed string sounds only while the chord still belongs to the hand");
    }
    auto p = makePerformer();
    electry::StratControls c;
    c.lookahead = c.doubleMode = true;
    p->setControls(c);
    p->pitchBend(0, 0.1);
    check(!p->hasActiveNotes(), "a waiting pitch wheel message alone is idle");
    p->noteOn(0, 64, 96);
    p->noteOff(0, 64);
    check(p->hasActiveNotes(), "a released key still in lookahead counts in Double");
    p->reset();
    check(!p->hasActiveNotes(), "reset clears the playing state of both guitars");
    p->setControls(c);
    p->noteOn(0, StratPerformer::firstArticulationKey
                     + static_cast<int>(StratPerformer::Articulation::harmonic), 100);
    p->noteOn(0, StratPerformer::highestHarmonic, 90);
    check(p->hasActiveNotes(), "the keyswitch making a queued harmonic playable can also be queued");
}

void testNewNoteOwnsAQueuedString()
{
    struct Case { int string, before, note; };
    constexpr std::array<Case, 4> cases {{{5,64,64}, {5,64,65}, {3,55,55}, {3,55,57}}};
    std::array<std::vector<float>, cases.size()> picked;
    for (int articulation : {24, 26, 27}) // sustain, legato, slide
        for (size_t index = 0; index < cases.size(); ++index)
        {
            const Case c = cases[index];
            auto p = makePerformer();
            electry::StratControls controls;
            controls.strumSeconds = 0.040;
            p->setControls(controls);
            p->noteOn(0, 40, 100, 0);
            p->noteOn(0, c.before, 100, c.string); // reached by the slow strum later
            render(*p, 0.010);
            p->noteOn(0, articulation, 1);
            p->noteOn(0, c.note, 100, c.string); // a new stroke takes it first
            const auto first = render(*p, 0.010);
            if (articulation == 24)
                picked[index] = first;
            else
                check(first == picked[index],
                      "a queued note cannot start a legato line before its picked onset");
            check(p->engine().isDriven(c.string),
                  "taking an unstruck queued string supplies a replacement pluck");
            const double pitch = p->engine().fundamentalHz(c.string);
            render(*p, 0.250);
            check(p->stringNote(c.string) == c.note
                      && p->stringFret(c.string) == c.note - openNote[c.string],
                  "a later note retains ownership past a superseded strum's due time");
            check(p->engine().fundamentalHz(c.string) == pitch,
                  "a superseded queued strike cannot retune the string's current note");
            check(p->stringNote(0) == 40,
                  "legato honors the explicit string instead of stealing an older line");
            check(energy(first, 0.0, 0.01) > 0.0,
                  "replacing a queued note produces sound");
        }
}

void testFirstUpstrokePickPosition()
{
    // A downstroke at L/3 has a third-partial pluck null. The explicit
    // upstroke catches 2.5 mm nearer the bridge, so its null must move even
    // on the very first stroke. This spatial-mode oracle does not depend
    // on fitting an attack centroid or a new release-time constant.
    for (int fret : {0, 5, 12})
    {
        double notch[2] {};
        for (int up = 0; up < 2; ++up)
        {
            auto p = makePerformer();
            electry::StratControls controls;
            controls.circuit.position = electry::StratCircuit::Position::bridge;
            // The pick lands at L/3 on the high E: the control less that
            // string's place on the hand's slant.
            controls.pickMetres = p->engine().fretMetres(5, fret) / 3.0 - StratPerformer::pickLineMetres(5);
            p->setControls(controls);
            p->noteOn(0, StratPerformer::firstStrokeKey + up, 1);
            p->noteOn(0, 64 + fret, 1, 5);
            const auto y = render(*p, 0.25);
            const double hz = p->engine().fundamentalHz(5);
            const double b = StratString::construction(5).stiffness * std::pow(2.0, fret / 6.0);
            const auto partial = [&](int h) {
                return level(y, 0.02, 0.2,
                             h * hz * std::sqrt((1.0 + b * h * h) / (1.0 + b)));
            };
            notch[up] = partial(3) - 0.5 * (partial(2) + partial(4));
        }
        check(notch[1] > notch[0] + 10.0,
              "the first explicit upstroke moves the spatial pluck null");
    }
}

void testGestureBoundsAtEveryHostRate()
{
    // The shipping wrapper accepts these rates. Exercise valid MIDI extremes
    // and overlapping queued gestures through the public performer, with
    // guard samples around irregular host blocks. This is a bounds/finite
    // check, not a claim that a 48-semitone MPE bend is a playable guitar bend.
    for (double hostRate : {44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0})
    {
        auto p = std::make_unique<StratPerformer>();
        p->prepare(hostRate);
        std::uint32_t random = 0x19791957u;
        const auto draw = [&]() {
            random ^= random << 13;
            random ^= random >> 17;
            random ^= random << 5;
            return random;
        };
        bool valid = true;
        for (int event = 0; event < 2048; ++event)
        {
            const int note = static_cast<int>(draw() % 128u);
            const int channel = static_cast<int>(draw() % 16u);
            switch (draw() % 10u)
            {
                case 0: case 1: case 2:
                    p->noteOn(channel, note, 1 + static_cast<int>(draw() % 127u));
                    break;
                case 3: p->noteOff(channel, note); break;
                case 4: p->pitchBend(channel, (draw() & 1u) ? 1.0 : -1.0); break;
                case 5: p->modWheel((draw() & 1u) ? 1.0 : 0.0); break;
                case 6: p->sustain((draw() & 1u) != 0); break;
                case 7: p->channelPressure((draw() & 1u) ? 1.0 : 0.0); break;
                case 8:
                {
                    auto controls = p->controls();
                    controls.lookahead = (draw() & 1u) != 0;
                    controls.strumSeconds = (draw() & 1u) ? 0.040 : 0.0;
                    controls.pickMetres = (draw() & 1u) ? 0.025 : 0.250;
                    controls.pick = (draw() & 1u) ? 1.0 : 0.0;
                    controls.circuit.position = static_cast<electry::StratCircuit::Position>(draw() % 5u);
                    p->setControls(controls);
                    break;
                }
                case 9: p->allNotesOff(); break;
            }
            constexpr float sentinel = 12345.0f;
            std::array<float, 259> out;
            out.fill(sentinel);
            const int count = 1 + static_cast<int>(draw() % 257u);
            p->render(out.data() + 1, count);
            valid = valid && out[0] == sentinel && out[static_cast<size_t>(count + 1)] == sentinel;
            for (int i = 1; i <= count; ++i)
                valid = valid && std::isfinite(out[static_cast<size_t>(i)])
                    && std::abs(out[static_cast<size_t>(i)]) <= ceilingVolts;
        }
        check(valid, "extreme valid gestures stay finite and inside their host buffers");
    }
}

// Match the fretted G, B and high E examples from the dry neck comparison.
// Measure relative to onset so latency and the initial finger landing do
// not change the windows. The old median was about 5.6 dB.
void testPlainPickDecay()
{
    std::array<double, 4> loss {};
    const int keys[] {57, 64, 66, 69};
    const int strings[] {3, 4, 5, 5};
    for (size_t i = 0; i < loss.size(); ++i)
    {
        auto p = makePerformer();
        electry::StratControls c;
        c.playerNoise = 0.30;
        c.lookahead = true;
        p->setControls(c);
        p->noteOn(0, 31, 100);
        render(*p, 0.020);
        p->noteOff(0, 31);
        render(*p, 0.030);
        p->noteOn(0, keys[i], 96, strings[i]);
        const auto y = render(*p, 1.25);
        float peak = 0.0f;
        for (float v : y)
            peak = std::max(peak, std::abs(v));
        size_t first = 0;
        while (first < y.size() && std::abs(y[first]) < 0.08f * peak)
            ++first;
        check(peak > 0.001f && first < 0.10 * rate, "the plain string speaks on time");
        if (first >= 0.10 * rate)
            return;
        const double t = first / rate;
        const double early = energy(y, t + 0.021, 0.050);
        const double body = energy(y, t + 0.505, 0.100);
        loss[i] = 10.0 * std::log10(2.0 * early / body);
        check(energy(y, t + 1.005, 0.100) > 0.05 * body, "the plain string retains its sustain");
    }
    std::sort(loss.begin(), loss.end());
    const double median = 0.5 * (loss[1] + loss[2]);
    std::printf("upper plain pick decay %.2f dB\n", median);
    check(median > 7.0 && median < 10.5, "a picked plain string settles after its attack");
}

void testShortChordRelease()
{
    auto p = makePerformer();
    for (int n : {42, 49, 54})
        p->noteOn(0, n, 99);
    const auto chord = render(*p, 0.090);
    for (int n : {42, 49, 54})
        p->noteOff(0, n);
    const auto rest = render(*p, 0.100);
    const double held = energy(chord, 0.050, 0.035);
    check(held > 1e-10 && energy(rest, 0.060, 0.035) < 0.05 * held,
          "a short chord leaves the rest clear before the next sixteenth");
}

// Key-up ends the mute gesture. It must not uncover the old vibration,
// even when Damp interrupted a pending strum release.
void testDampTap()
{
    for (int root : {40, 42})
        for (double tap : {0.020, 0.033, 0.075, 0.125, 0.400})
        {
            auto p = makePerformer();
            for (int n : {root, root + 7, root + 12})
                p->noteOn(0, n, 99);
            const auto chord = render(*p, 0.106);
            const double ringing = energy(chord, 0.056, 0.045);
            for (int n : {root, root + 7, root + 12})
                p->noteOff(0, n);
            render(*p, 0.001);
            p->noteOn(0, StratPerformer::dampKey, 100);
            render(*p, tap);
            p->noteOff(0, StratPerformer::dampKey);
            const auto tail = render(*p, 0.700 - tap);
            const double late = energy(tail, 0.550 - tap, 0.100);
            check(ringing > 1e-10 && late < 1e-4 * ringing,
                  "a short Damp tap cannot bring back an open or fretted chord");
            p->noteOn(0, root, 99);
            check(energy(render(*p, 0.150), 0.050, 0.090) > 0.01 * ringing,
                  "the string speaks again on the next stroke after Damp");
        }
}

// A#1 held lays the fretting hand across the strings: a chord the pedal holds
// stops, a stroke under it is muted, and the strings ring again once it lifts.
void testDampAll()
{
    const auto chord = [](StratPerformer& p) {
        for (int n : {40, 47, 52, 56, 59, 64})
            p.noteOn(0, n, 100);
    };
    auto free = makePerformer();
    free->sustain(true);
    chord(*free);
    render(*free, 0.3);
    const auto ringing = render(*free, 0.5);

    auto p = makePerformer();
    p->sustain(true);
    chord(*p);
    render(*p, 0.3);
    p->noteOn(0, StratPerformer::dampKey, 1);
    check(p->isDamping(), "A#1 lays the hand on the strings");
    const auto choked = render(*p, 0.5);
    const double stopped = energy(choked, 0.3, 0.2) / energy(ringing, 0.3, 0.2);
    std::printf("damp all: the held chord %.1f dB under its free ring\n",
                10.0 * std::log10(stopped));
    check(stopped < 1e-4, "damping stops a chord the pedal holds");
    bool cleared = true;
    for (int s = 0; s < 6; ++s)
        cleared = cleared && p->stringNote(s) < 0;
    check(cleared, "damping lets go of every string");

    const auto decay = [](const std::vector<float>& y) {
        return energy(y, 0.15, 0.1) / energy(y, 0.0, 0.05);
    };
    p->sustain(false);
    p->noteOn(0, 64, 100);
    const auto muted = render(*p, 0.3);
    p->noteOff(0, 64);
    p->noteOff(0, StratPerformer::dampKey);
    check(!p->isDamping(), "releasing A#1 lifts the hand");
    render(*p, 0.5);
    p->noteOn(0, 64, 100);
    const auto open = render(*p, 0.3);
    std::printf("damp all: a stroke under the hand keeps %.1f dB, after it lifts %.1f dB\n",
                10.0 * std::log10(decay(muted)), 10.0 * std::log10(decay(open)));
    check(decay(muted) < 1e-3 * decay(open), "a stroke under the damping hand is muted");
    check(decay(open) > 0.1, "the strings ring once the hand lifts");
}

void testReleaseAndPedal()
{
    const auto ring = [](bool pedal) {
        auto p = makePerformer();
        if (pedal)
            p->sustain(true);
        // The B-flat on the G string's 3rd fret.
        p->noteOn(0, 58, 100);
        render(*p, 0.2);
        p->noteOff(0, 58);
        const auto y = render(*p, 0.6);
        return energy(y, 0.4, 0.2) / energy(y, 0.0, 0.05);
    };
    const double released = ring(false), held = ring(true);
    std::printf("after release %.1f dB, held by the pedal %.1f dB\n",
                10.0 * std::log10(released), 10.0 * std::log10(held));
    check(released < 1e-3 * held, "a released note stops unless the pedal holds it");

    auto p = makePerformer();
    p->sustain(true);
    p->noteOn(0, 57, 100);
    render(*p, 0.1);
    p->noteOff(0, 57);
    render(*p, 0.1);
    const int s = [&] {
        for (int k = 0; k < 6; ++k)
            if (p->stringNote(k) == 57)
                return k;
        return -1;
    }();
    check(s >= 0, "the pedal keeps a released note on its string");
    p->sustain(false);
    check(s >= 0 && p->stringNote(s) < 0, "lifting the pedal releases it");
}

// A strummed chord let go just before the next strum keeps ringing into it,
// as a strumming hand keeps the shape (owner, 2026-11-23: Slow Strum sounded
// muted at every restrum); let go with no strum after, it stops once the
// grace runs out, and a single note let go still stops at once.
// A chord change finds its shape the same with the fretting lookahead as
// without: the fingers the hand sent ahead are the shape it plays. (The
// search once pruned the prepared shape away and played C3 at the low E's
// 8th fret and D3 at its 10th.)
void testChordChangeShapes()
{
    const int G[] = {43, 47, 50, 55, 59, 67}, C[] = {48, 52, 55, 62, 67}, D[] = {50, 57, 62, 66};
    // Each string's fret after G, C and D, strummed as Slow Strum does:
    // keys up 37 ms before the next chord.
    const auto shapes = [&](bool lookahead) {
        auto p = makePerformer();
        electry::StratControls controls;
        controls.lookahead = lookahead;
        controls.strumSeconds = 0.010;
        p->setControls(controls);
        std::array<std::array<int, 6>, 3> fret {};
        const auto strum = [&](const int* notes, int count, int index) {
            for (int i = 0; i < count; ++i)
                p->noteOn(0, notes[i], 100);
            render(*p, 0.713);
            for (int s = 0; s < 6; ++s)
                fret[static_cast<size_t>(index)][static_cast<size_t>(s)]
                    = p->stringNote(s) >= 0 ? p->stringFret(s) : -1;
            for (int i = 0; i < count; ++i)
                p->noteOff(0, notes[i]);
            render(*p, 0.037);
        };
        strum(G, 6, 0);
        strum(C, 5, 1);
        strum(D, 4, 2);
        return fret;
    };
    const auto plain = shapes(false), ahead = shapes(true);
    const std::array<int, 6> c {-1, 3, 2, 0, 3, 3}, d {-1, -1, 0, 2, 3, 2};
    check(plain == ahead, "the lookahead plays a chord change on the strings it plays without");
    check(plain[1] == c && plain[2] == d, "C and D take their open shapes after G");
}

void testStrumHoldsTheShape()
{
    const int G[] = {43, 47, 50, 55, 59, 67};
    // dB under the ringing before the key-up, late in the gap and 0.2 s on.
    // The restrum's notes come `spread` apart, as a humanised chord's do.
    const auto gap = [&](bool chord, bool strumAgain, bool keysUp, double seconds, double spread) {
        auto p = makePerformer();
        if (chord)
            for (int n : G)
                p->noteOn(0, n, 100);
        else
            p->noteOn(0, 55, 100);
        const double ringing = energy(render(*p, 0.5), 0.45, 0.05);
        if (keysUp)
            for (int n : G)
                p->noteOff(0, n);
        const auto y = render(*p, seconds);
        std::vector<float> z;
        if (strumAgain)
            for (int n : G)
            {
                p->noteOn(0, n, 76);
                const auto part = render(*p, spread);
                z.insert(z.end(), part.begin(), part.end());
            }
        const auto rest = render(*p, 0.3);
        z.insert(z.end(), rest.begin(), rest.end());
        return std::array<double, 2> {10.0 * std::log10(energy(y, seconds - 0.012, 0.012) / ringing),
                                      10.0 * std::log10(energy(z, 0.2, 0.05) / ringing)};
    };
    // 37 ms: Slow Strum's key-up before each restrum; 100 ms the most a
    // played or humanised chord change is taken to leave (owner).
    bool rings = true;
    for (const double seconds : {0.037, 0.100})
        for (const double spread : {0.0, 0.008})
        {
            const auto kept = gap(true, true, false, seconds, spread);
            const auto held = gap(true, true, true, seconds, spread);
            std::printf("strum gap %.0f ms, notes %.0f ms apart: let go %.1f / %.1f dB, "
                        "kept down %.1f / %.1f dB\n", 1e3 * seconds, 1e3 * spread,
                        held[0], held[1], kept[0], kept[1]);
            rings = rings && std::abs(held[0] - kept[0]) < 0.5 && std::abs(held[1] - kept[1]) < 1.0;
        }
    check(rings, "a chord let go up to 100 ms before the next strum rings into it as if held");
    const auto letGo = gap(true, false, true, 0.037, 0.0), single = gap(false, false, true, 0.037, 0.0);
    std::printf("chord let go then nothing %.1f dB 0.2 s on; single note %.1f dB in the gap\n",
                letGo[1], single[0]);
    check(letGo[1] < -30.0, "a chord let go with no strum after stops once the grace runs out");
    check(single[0] < -10.0, "a single note let go still stops at once");
}

// The A on the G string's 2nd fret drives the open A at its octave through
// the neck (StratString's neck); a free string that hears the B-flat rings at
// its own pitch. The hand that lets the A go stops both, and lifts at the
// next stroke.
void testRestingHand()
{
    auto p = makePerformer();
    p->noteOn(0, 57, 100);
    render(*p, 0.2);
    p->noteOff(0, 57);
    const auto y = render(*p, 0.6);
    const double left = energy(y, 0.4, 0.2) / energy(y, 0.0, 0.05);
    std::printf("after an A, the open A %.1f dB\n", 10.0 * std::log10(left));
    check(left < 1e-5, "the hand that lets a note go stops the open string it drives");

    const auto sympathy = [](bool afterRelease) {
        auto q = makePerformer();
        if (afterRelease)
        {
            q->noteOn(0, 57, 100);
            render(*q, 0.2);
            q->noteOff(0, 57);
            render(*q, 0.3);
        }
        q->noteOn(0, 58, 100);
        const auto z = render(*q, 1.0);
        return level(z, 0.5, 0.4, 110.0);
    };
    // The open A's own level, not its level over the B-flat's: the second
    // B-flat is the hand's next stroke, not a copy of the first, and need not
    // sustain as the first did (3.12.0's pick place left it 3.9 dB under, 3.11.0's
    // 1.9) while the open A rang the same, 0.1 dB apart, under both.
    const double fresh = sympathy(false), after = sympathy(true);
    std::printf("open A under a B-flat: fresh %.1f dB, after a release %.1f dB\n", fresh, after);
    check(std::abs(after - fresh) < 1.0, "the free strings ring again from the next stroke");
}

void testReleaseLift()
{
    // A released fretted note stops fast, even over a node of the open
    // string the finger then lies on (StratPerformer.cpp, liftSeconds): the
    // high E at the 12th and 7th frets, the low E at the 3rd.
    // The finger lying beside the fret alone let them fall 14, 16 and 11 dB.
    struct Case
    {
        int note, string;
        double least;
    };
    for (const Case c : {Case {76, 5, 20.0}, Case {71, 5, 20.0}, Case {43, 0, 13.0}})
    {
        auto p = makePerformer();
        p->noteOn(0, c.note, 90);
        auto held = render(*p, 0.4);
        check(p->stringNote(c.string) == c.note, "the note is on the string the test means");
        p->noteOff(0, c.note);
        auto after = render(*p, 0.2);
        held.insert(held.end(), after.begin(), after.end());
        // The steepest 20 ms fall of its 4 ms energy around the release.
        double fall = 0.0;
        for (double t = 0.39; t < 0.46; t += 0.001)
            fall = std::max(fall, 10.0 * std::log10(energy(held, t, 0.004) / energy(held, t + 0.02, 0.004)));
        std::printf("release of note %d: falls %.1f dB in 20 ms\n", c.note, fall);
        check(fall > c.least, "a released fretted note stops");
    }

    // The same note again within the lift sounds on its fret and rings.
    auto p = makePerformer();
    p->noteOn(0, 76, 90);
    render(*p, 0.3);
    p->noteOff(0, 76);
    render(*p, 0.005);
    p->noteOn(0, 76, 90);
    const auto again = render(*p, 0.6);
    const double want = tunedHz(5) * fretRatio(5, 12.0)
        * std::sqrt(p->engine().bridge().tensionRatio(5));
    check(std::abs(p->engine().fundamentalHz(5) / want - 1.0) < 1e-9
              && level(again, 0.45, 0.1, 659.26) > level(again, 0.05, 0.1, 659.26) - 12.0,
          "a note struck again as the finger lifts rings on its fret");
}

void testLegatoAndSlide()
{
    // Hammer-on: the next note sounds on the same string without a pick.
    auto p = makePerformer();
    p->noteOn(0, 26, 1);
    p->noteOn(0, 69, 100);
    render(*p, 0.2);
    int s = -1;
    for (int k = 0; k < 6; ++k)
        if (p->stringNote(k) == 69)
            s = k;
    p->noteOn(0, 71, 100);
    render(*p, 0.01);
    check(s >= 0 && p->stringNote(s) == 71
              && p->stringFret(s) == 71 - openNote[s],
          "a hammer-on moves the ringing string's fret");

    // Slide: the finger travels, then rests on the target in tune.
    int middle = -1;
    auto q = makePerformer();
    q->noteOn(0, 27, 1);
    q->noteOn(0, 62, 100);
    render(*q, 0.2);
    for (int k = 0; k < 6; ++k)
        if (q->stringNote(k) == 62)
            s = k;
    const int from = q->stringFret(s);
    q->noteOn(0, 67, 100);
    // Frets stop the string all the way: every control period of the slide
    // it sounds a fret, one after another, and every fret between.
    // fretRatio turned round: the fret a pitch is stopped at.
    const auto fretFrom = [&](double hz) {
        const double open = tunedHz(s) * std::sqrt(q->engine().bridge().tensionRatio(s));
        const auto [length, setback] = StratEngine::intonation(s);
        return -12.0 * std::log2((length * open / hz - setback) / StratString::scaleMetres);
    };
    bool fretted = true, inOrder = true;
    int visited = 0;
    double last = fretFrom(q->engine().fundamentalHz(s));
    for (int i = 0; i < 400; ++i)
    {
        render(*q, 0.0005);
        const double at = fretFrom(q->engine().fundamentalHz(s));
        fretted = fretted && std::abs(at - std::floor(at + 0.5)) < 1e-6;
        if (std::floor(at + 0.5) != std::floor(last + 0.5))
        {
            inOrder = inOrder && std::floor(at + 0.5) == std::floor(last + 0.5) + 1.0;
            ++visited;
        }
        last = at;
        if (i == 99)
            middle = q->stringFret(s);
    }
    check(fretted && inOrder && visited == 67 - openNote[s] - from,
          "a slide steps through every fret between");
    // The fretting finger stretches the string (StratEngine::fretPressMetres),
    // and the bridge's tension ratio carries it.
    const double want = tunedHz(s) * fretRatio(s, 67 - openNote[s])
        * std::sqrt(q->engine().bridge().tensionRatio(s));
    check(middle > from && middle < 67 - openNote[s], "a slide's finger passes the frets between");
    check(q->stringNote(s) == 67
              && std::abs(q->engine().fundamentalHz(s) / want - 1.0) < 1e-9,
          "a slide lands in tune");
}

// Every articulation with the rest of the hand: a slide after a rest, a
// repeated note under Legato or Slide, the Damp hand over a line, chords
// under the articulations that start below the note, Vibrato on an open
// string's note.
void testArticulationsTogether()
{
    const auto stringOf = [](const StratPerformer& p, int note) {
        for (int k = 0; k < 6; ++k)
            if (p.stringNote(k) == note)
                return k;
        return -1;
    };
    // The phrase played twice: Normal, then with `key` latched.
    const auto both = [](int key, const auto& play) {
        auto plain = makePerformer();
        auto first = play(*plain);
        auto styled = makePerformer();
        styled->noteOn(0, key, 1);
        return std::make_pair(std::move(first), play(*styled));
    };
    const auto db = [](double a, double b) { return 10.0 * std::log10(a / b); };

    // A slide after the finger let go of the last note (a rest of 80 ms, as
    // a phrase leaves): the release took that note down 26 to 30 dB, so
    // the new note is picked where the finger rests and slides, up or down,
    // to its fret on that string, sounding as a picked note does.
    for (int to : {67, 59})
    {
        int line = -1, from = -1;
        const auto [plain, slid] = both(27, [&](StratPerformer& p) {
            p.noteOn(0, 62, 100);
            render(p, 0.3);
            line = stringOf(p, 62);
            from = line >= 0 ? p.stringFret(line) : -1;
            p.noteOff(0, 62);
            render(p, 0.08);
            p.noteOn(0, to, 100);
            auto y = render(p, 0.6);
            return std::make_tuple(std::move(y), stringOf(p, to), line);
        });
        const auto& [y0, s0, l0] = plain;
        const auto& [y1, s1, l1] = slid;
        std::printf("slide after a rest to %d: %+.1f dB against picking it\n", to,
                    db(energy(y1, 0.35, 0.2), energy(y0, 0.35, 0.2)));
        check(s1 == l1 && from > 0, "a slide after a rest stays on the line's string");
        check(std::abs(db(energy(y1, 0.35, 0.2), energy(y0, 0.35, 0.2))) < 9.0,
              "a slide after a rest sounds as a picked note does");
    }

    // A repeated note: no finger moves to the fret it is on, so Legato and
    // Slide pick it again.
    for (int key : {26, 27})
    {
        const auto [plain, styled] = both(key, [](StratPerformer& p) {
            p.noteOn(0, 64, 100);
            render(p, 0.2);
            p.noteOff(0, 64);
            render(p, 0.05);
            p.noteOn(0, 64, 100);
            return render(p, 0.2);
        });
        std::printf("repeated note under %s: %+.1f dB against picking it\n",
                    key == 26 ? "Legato" : "Slide",
                    db(energy(styled, 0.01, 0.1), energy(plain, 0.01, 0.1)));
        check(db(energy(styled, 0.01, 0.1), energy(plain, 0.01, 0.1)) > -3.0,
              "Legato and Slide pick a repeated note");
    }

    // Under the Damp hand nothing rings, a line included: Legato and Slide
    // notes are muted strokes, as their notes are without the articulation.
    for (int key : {26, 27})
    {
        const auto [plain, styled] = both(key, [](StratPerformer& p) {
            p.noteOn(0, StratPerformer::dampKey, 100);
            p.noteOn(0, 60, 100);
            render(p, 0.2);
            p.noteOff(0, 60);
            p.noteOn(0, 62, 100);
            return render(p, 0.3);
        });
        const auto ring = [](const std::vector<float>& y) {
            return energy(y, 0.15, 0.1) / energy(y, 0.0, 0.05);
        };
        std::printf("Damp under %s: the second note keeps %.1f dB (%.1f dB without)\n",
                    key == 26 ? "Legato" : "Slide", 10.0 * std::log10(ring(styled)),
                    10.0 * std::log10(ring(plain)));
        check(energy(styled, 0.0, 0.05) > 0.1 * energy(plain, 0.0, 0.05)
                  && ring(styled) < 10.0 * ring(plain),
              "the Damp hand mutes a Legato or Slide note as it mutes any");
    }

    // Bend, Half bend and Slide in start a single note below it. A chord
    // keeps its shape and every note of it, a soloed string too, and so
    // does a chord under Legato, which is struck.
    for (int key : {30, 38, 36, 26})
        for (int solo : {-1, 3})
        {
            auto p = makePerformer();
            p->noteOn(0, key, 1);
            if (solo >= 0)
                p->noteOn(0, StratPerformer::firstSoloKey + solo, 100);
            bool all = true;
            for (int n : {40, 47, 52, 56, 59, 64})
                p->noteOn(0, n, 96);
            render(*p, 0.5);
            for (int n : {40, 47, 52, 56, 59, 64})
            {
                all = all && stringOf(*p, n) >= 0;
                p->noteOff(0, n);
            }
            for (int n : {45, 52, 57, 61, 64})
                p->noteOn(0, n, 96);
            render(*p, 0.5);
            for (int n : {45, 52, 57, 61, 64})
                all = all && stringOf(*p, n) >= 0;
            if (!all)
                std::printf("chord under key %d, solo %d, lost a note\n", key, solo);
            check(all, "a chord under an articulation keeps every note");
        }

    // Vibrato needs a finger on the string: E4 alone goes to a fret, and
    // an open chord keeps its open strings.
    {
        auto p = makePerformer();
        p->noteOn(0, 37, 1);
        p->noteOn(0, 64, 100);
        render(*p, 0.2);
        const int s = stringOf(*p, 64);
        check(s >= 0 && p->stringFret(s) > 0, "Vibrato plays an open string's note at a fret");
        p->noteOff(0, 64);
        render(*p, 0.2);
        for (int n : {40, 47, 52, 56, 59, 64})
            p->noteOn(0, n, 96);
        render(*p, 0.3);
        check(p->stringNote(0) == 40 && p->stringNote(5) == 64 && p->stringFret(5) == 0,
              "Vibrato keeps an open chord's open strings");
    }
}

void testQueuedStrokeHand()
{
    // At 40 ms per string the hand is still crossing the chord when
    // the next style is selected. Only the next stroke may use it.
    for (bool ahead : {false, true})
        for (bool plucked : {false, true})
        {
            const auto take = [&](bool change) {
                auto p = makePerformer();
                auto c = p->controls();
                c.lookahead = ahead;
                c.strumSeconds = 0.040;
                p->setControls(c);
                const auto latch = [&](int key) {
                    p->noteOn(0, key, 100);
                    p->noteOff(0, key);
                };
                latch(plucked ? 35 : 31);
                for (int n : {40, 47, 52, 56, 59, 64})
                    p->noteOn(0, n, 77);
                render(*p, 0.020);
                if (change)
                    latch(plucked ? 31 : 35);
                auto chord = render(*p, 0.30);
                p->noteOn(0, 67, 94);
                return std::make_pair(chord, render(*p, 0.16));
            };
            const auto a = take(false), b = take(true);
            check(a.first == b.first, "all six strings keep the hand that started the sweep");
            check(a.second != b.second, "the next stroke takes the new hand");
        }
}

void testTabbedOctaveHarmonic()
{
    auto p = makePerformer();
    p->noteOn(0, 28, 90);
    p->noteOff(0, 28);
    // An A is also available on the open A string. A tab calls for
    // stopping the E at fret five and touching its octave instead.
    p->noteOn(0, 57, 88, 0);
    render(*p, 0.10);
    check(p->stringNote(0) == 57 && p->stringFret(0) == 5,
          "an artificial octave honors a playable tabbed string");
}

void testHarmonicStrum()
{
    const auto take = [](bool chord, double strum) {
        auto p = makePerformer();
        auto c = p->controls();
        c.strumSeconds = strum;
        p->setControls(c);
        p->noteOn(0, StratPerformer::firstArticulationKey + 4, 127);
        p->noteOn(0, 52, 100);
        if (chord) p->noteOn(0, 57, 100);
        return render(*p, 0.080);
    };
    const auto lead = take(false, 0.04);
    const auto spread = take(true, 0.04);
    const auto together = take(true, 0.0);
    const auto early = static_cast<size_t>(rate * 0.010);
    check(std::equal(lead.begin(), lead.begin() + early, spread.begin()),
          "the first harmonic keeps its onset when strummed");
    check(!std::equal(lead.begin(), lead.begin() + early, together.begin()) && lead != spread,
          "Strum spaces harmonic attacks across the strings");
}

void testHarmonics()
{
    // Natural harmonics on the low E (12th and 7th fret), the high E (12th)
    // and the G (7th), an octave harmonic over a fretted note, and on the
    // strings a tab names: the A's 5th fret (the 4th partial; untabbed, the
    // D's 7th takes it) and the D's 4th (the 5th partial).
    const int tabbed[][2] = {{52, -1}, {59, -1}, {76, -1}, {74, -1}, {85, -1},
                             {69, 1}, {78, 2}};
    for (const auto& t : tabbed)
    {
        const int note = t[0];
        auto p = makePerformer();
        p->noteOn(0, 28, 1);
        p->noteOn(0, note, 110, t[1]);
        const auto y = render(*p, 1.0);
        int s = -1;
        for (int k = 0; k < 6; ++k)
            if (p->stringNote(k) == note)
                s = k;
        if (s < 0 || (t[1] >= 0 && s != t[1]))
        {
            check(false, "a harmonic finds a string, the one a tab names");
            continue;
        }
        const double base = p->engine().fundamentalHz(s);
        const double tempered = 440.0 * std::pow(2.0, (note - 69) / 12.0);
        const double k = std::round(tempered / base);
        const double b = StratString::construction(s).stiffness
            * std::pow(2.0, p->stringFret(s) / 6.0);
        const double partial = k * base * std::sqrt((1.0 + b * k * k) / (1.0 + b));
        // The touch lasts 0.2 s; listen after it lifts.
        const double harmonic = level(y, 0.3, 0.6, tempered);
        const double fundamental = level(y, 0.3, 0.6, base);
        check(std::abs(1200.0 * std::log2(partial / tempered)) < 20.0,
              "a harmonic is the note asked for");
        std::printf("harmonic %d on string %d: %.1f dB over the fundamental\n", note, s,
                    harmonic - fundamental);
        check(harmonic > fundamental + 25.0, "a harmonic leaves out the string's fundamental");
    }
}

// A pinch at the ordinary pick position, 130 mm from the bridge: its node a
// fifth of the string from the bridge is within reach, so the 5th partial
// comes out of the fundamental, open or at the 12th fret (2/5 of half the
// string), where an ordinary stroke from there leaves it far under. The low
// E's own fundamental lasts longest under the thumb.
void testPinch()
{
    // The thumb picks the node: whichever partial it keeps, from the 3rd to
    // the 12th, must come out of the stroke. The pick strikes the low E and A
    // nearest the bridge (StratPerformer's pickLine), where the node within
    // reach is the 7th partial's, which their wraps drain: there it comes out
    // of the stroke but stays under the fundamental.
    for (int note : {40, 45, 50, 55, 59, 64, 76})
    {
        const auto pluck = [note](bool pinch) {
            auto p = makePerformer();
            if (pinch)
                p->noteOn(0, StratPerformer::firstArticulationKey + 5, 1);
            p->noteOn(0, note, 110);
            const auto y = render(*p, 0.8);
            int s = 0;
            for (int k = 0; k < 6; ++k)
                s = p->stringNote(k) == note ? k : s;
            const double base = p->engine().fundamentalHz(s);
            const double b = StratString::construction(s).stiffness
                * std::pow(2.0, p->stringFret(s) / 6.0);
            std::vector<double> over;
            for (int k = 3; k <= 12; ++k)
            {
                const double partial = k * base * std::sqrt((1.0 + k * k * b) / (1.0 + b));
                // A pinched partial now rings at the tempered interval.
                // Compare it with the same partial on the free string.
                const double interval = std::round(12.0 * std::log2(k));
                const double heard = pinch ? 440.0 * std::exp2((note + interval - 69) / 12.0) : partial;
                over.push_back(heard < 0.45 * rate
                                   ? level(y, 0.2, 0.5, heard) - level(y, 0.2, 0.5, pinch ? heard / k : base)
                                   : -1e9);
            }
            return over;
        };
        const auto pinched = pluck(true), ordinary = pluck(false);
        size_t kept = 0;
        for (size_t k = 1; k < pinched.size(); ++k)
            if (pinched[k] - ordinary[k] > pinched[kept] - ordinary[kept])
                kept = k;
        std::printf("pinch %d: partial %zu %.1f dB over the fundamental (ordinary %.1f)\n", note,
                    kept + 3, pinched[kept], ordinary[kept]);
        check(note < 50 || pinched[kept] > 0.0, "a pinch's harmonic rings over the fundamental");
        check(pinched[kept] > ordinary[kept] + 20.0,
              "a pinch brings its harmonic out of an ordinary stroke");
    }
}

void testPalm()
{
    // What the palm (controlled by the mod wheel across all play modes) adds
    // to a partial, dB/s between two windows, at a pressure (0 = lightest rest
    // at wheel 0.1, 1 = heaviest press at wheel 1.0).
    // Played softly: a hard note starts sharp and settles (StratString's
    // tension modulation), and its level at the partial's resting frequency
    // would read low early; at velocity 100 the open G's third partial then
    // seems to decay at 0.4 dB/s, against 3.4 at velocity 20.
    const auto addedDecay = [](int note, int partial, double pressure, double from, double to,
                               double window) {
        double decay[2] {};
        for (int palm = 0; palm < 2; ++palm)
        {
            auto p = makePerformer();
            if (palm == 1)
                p->modWheel(0.1 + 0.9 * pressure);
            p->noteOn(0, note, 20);
            const auto y = render(*p, to + window);
            int s = 0;
            for (int k = 0; k < 6; ++k)
                s = p->stringNote(k) == note ? k : s;
            const double b = StratString::construction(s).stiffness
                * std::pow(2.0, p->stringFret(s) / 6.0);
            const double f = partial * p->engine().fundamentalHz(s)
                * std::sqrt((1.0 + b * partial * partial) / (1.0 + b));
            decay[palm] = (level(y, from, window, f) - level(y, to, window, f)) / (to - from);
        }
        return decay[1] - decay[0];
    };
    // The recorded Strat's lightest rest damps every string alike. Read
    // over 0.2 to 0.6 s: every open string's third partial is another open
    // string's note or partial (the low E's is the B string's), and that
    // string rings along through the neck (StratBody) in the free take only,
    // the palm lying on it too. By 1.1 s it had built up enough to add
    // 1.6 dB/s to the low E's reading.
    double lightest = 1e9, heaviest = 0.0;
    for (int s = 0; s < 6; ++s)
    {
        const double added = addedDecay(openNote[s], 3, 0.0, 0.2, 0.6, 0.1);
        std::printf("lightest palm on open string %d adds %.1f dB/s to partial 3\n", s, added);
        lightest = added < lightest ? added : lightest;
        heaviest = added > heaviest ? added : heaviest;
    }
    check(lightest > 0.0 && heaviest < 1.1 * lightest, "a light palm damps every string alike");
    const double light = addedDecay(40, 1, 0.0, 0.2, 1.1, 0.1),
                 middle = addedDecay(40, 1, 0.5, 0.2, 1.1, 0.1),
                 heavy = addedDecay(40, 1, 1.0, 0.2, 1.1, 0.1);
    std::printf("palm on the low E's fundamental: %.1f, %.1f, %.1f dB/s at 0, 0.5, 1\n", light,
                middle, heavy);
    check(light < middle && middle < heavy, "a harder palm damps more");
    check(heavy > 48.0 && heavy < 85.0, "a fully seated heel shortens the low E without choking it");
    // Its heaviest mutes took the high E's fundamental at fret 5 down at 405
    // and 490 dB/s more than an open-handed note (quantizes to ~623 dB/s at 1x
    // 44.1 kHz and 405..490 dB/s at 2x 88.2 kHz).
    const double pressed = addedDecay(69, 1, 1.0, 0.03, 0.08, 0.02);
    std::printf("full palm on the high E's fret 5 (1x): %.0f dB/s\n", pressed);
    check(pressed > 365.0 && pressed < 700.0, "a full palm at 1x damps firmly");
    {
        double decay2x[2] {};
        for (int palm = 0; palm < 2; ++palm)
        {
            auto p = makePerformer();
            auto c = p->controls();
            c.oversampling = 2;
            p->setControls(c);
            if (palm == 1)
                p->modWheel(1.0);
            p->noteOn(0, 69, 20);
            const auto y = render(*p, 0.08 + 0.02);
            int s = 0;
            for (int k = 0; k < 6; ++k)
                s = p->stringNote(k) == 69 ? k : s;
            const double f = p->engine().fundamentalHz(s);
            decay2x[palm] = (level(y, 0.03, 0.02, f) - level(y, 0.08, 0.02, f)) / (0.08 - 0.03);
        }
        const double pressed2x = decay2x[1] - decay2x[0];
        std::printf("full palm on the high E's fret 5 (2x): %.0f dB/s\n", pressed2x);
        check(pressed2x > 365.0 && pressed2x < 540.0, "a full palm at 2x damps as the recorded heaviest mutes");
    }
}

void testPalmPickAttack()
{
    // Clean El. Guitar's medium downstrokes on these two training pitches
    // have little energy in harmonics 5–12 at 8–48 ms (median of three takes,
    // −56 and −59 dB relative to H1). The model was at −21 and −30 dB.
    // Keep a margin on the corrected −31 and −43 dB without locking exact spectra.
    struct Attack { int note; double ceilingDb; };
    for (const Attack attack : {Attack{44, -26.0}, Attack{55, -36.0}})
    {
        auto p = makePerformer();
        p->modWheel(1.0);
        p->noteOn(0, attack.note, 68);
        const auto y = render(*p, 0.055);
        const double hz = 440.0 * std::pow(2.0, (attack.note - 69) / 12.0);
        const double fundamental = level(y, 0.008, 0.040, hz);
        double relativePower = 0.0;
        for (int n = 5; n <= 12; ++n)
            relativePower += std::pow(10.0, (level(y, 0.008, 0.040, n * hz) - fundamental) / 10.0);
        const double upper = 10.0 * std::log10(relativePower);
        std::printf("palm-muted MIDI %d: harmonics 5–12 %.1f dB re fundamental\n", attack.note, upper);
        check(upper < attack.ceilingDb, "the upper harmonics recede in a palm-muted pick attack");
    }
}

// Straight sixteenths at 100 BPM with no MIDI or Player Noise variation.
// A hand carries some motion into the next stroke without looping a bar
// or turning timbre changes into large jumps in level.
void testMutedRun()
{
    auto p = makePerformer();
    auto c = p->controls();
    c.circuit.position = electry::StratCircuit::Position::bridge;
    c.pickMetres = 0.1015;
    c.pick = 0.60;
    c.playerNoise = 0.0;
    c.lookahead = false;
    c.strumSeconds = 0.002;
    p->setControls(c);
    constexpr int strokes = 64;
    const auto run = [&](bool chord, bool dead, int block) {
        p->reset();
        p->modWheel(dead ? 0.0 : 1.0);
        p->noteOn(0, 31, 100);
        p->noteOn(0, dead ? 25 : 24, 100); // reset preserves the selected articulation
        std::array<double, strokes> colour {}, levels {};
        std::vector<float> take;
        for (int i = 0; i < strokes; ++i)
        {
            for (int note : {40, 47, 52})
                if (chord || note == 40)
                    p->noteOn(0, note, 106);
            const auto x = render(*p, 0.104, block);
            for (int note : {40, 47, 52})
                if (chord || note == 40)
                    p->noteOff(0, note);
            const auto tail = render(*p, 0.046, block);
            take.insert(take.end(), x.begin(), x.end());
            take.insert(take.end(), tail.begin(), tail.end());
            // First differences emphasize the edge of the attack.
            // Normalize by the same 12 ms window to reject simple gain changes.
            double bite = 0.0;
            for (size_t j = 1; j < static_cast<size_t>(0.012 * rate); ++j)
            {
                const double change = x[j] - x[j - 1];
                bite += change * change;
            }
            const double power = energy(x, 0.0, 0.103);
            check(power > 1e-8 && std::isfinite(power), "each muted strike sounds");
            levels[i] = 10.0 * std::log10(power + 1e-20);
            colour[i] = 10.0 * std::log10((bite + 1e-20) / (energy(x, 0.0, 0.012) + 1e-20));
        }
        double mean = 0.0, variance = 0.0, neighbour = 0.0, bar = 0.0;
        for (double v : colour)
            mean += v / strokes;
        for (int i = 0; i < strokes; ++i)
        {
            const double v = colour[i] - mean;
            variance += v * v;
            if (i > 0)
                neighbour += v * (colour[i - 1] - mean);
            if (i >= 16)
                bar += std::abs(colour[i] - colour[i - 16]);
        }
        const auto bounds = std::minmax_element(levels.begin(), levels.end());
        const double range = *bounds.second - *bounds.first;
        const double sd = std::sqrt(variance / strokes);
        const double memory = neighbour / (variance + 1e-20);
        std::printf("Muted run chord %d dead %d: attack SD %.2f dB, adjacent %.2f, bar %.2f, range %.2f dB\n",
                    chord, dead, sd, memory, bar / (strokes - 16), range);
        check(sd > 0.55 && sd < 4.0 && range < 14.0, "muted tone changes with controlled dynamics");
        check(memory > 0.10 && memory < 0.95, "the next muted stroke carries some of the previous gesture");
        check(bar / (strokes - 16) > 0.4, "identical MIDI bars do not repeat the same pick pattern");
        return take;
    };
    const auto first = run(true, false, 64);
    run(false, false, 64);
    run(true, true, 64);
    check(first == run(true, false, 317), "a reset reproduces the muted run across block boundaries");
}

// A picked winding still moves under the heel after the pick lets go.
// Check the middle of the stroke separately from the edge and the rest.
// Fast repeated E5s must separate at the speaker, even in Double with
// the amp nearly dimed. Compare equal-length windows before the next
// pick, with the same note length and velocity at each pressure.
void testDistortedPalmMutes()
{
    namespace rigs = protocodus::dsp::rigs;
    auto p = makePerformer();
    auto c = p->controls();
    c.circuit.position = electry::StratCircuit::Position::bridge;
    c.pickMetres = 0.1116;
    c.pick = 0.49;
    c.strumSeconds = 0.00184;
    c.releaseNoise = 0.14;
    c.articulationTiming = 0.35;
    c.amp.on = c.amp.cabinetOn = c.doubleMode = true;
    c.amp.amp = rigs::Amp::CaliforniaLead;
    c.amp.cabinet = rigs::Cabinet::Modern412;
    c.amp.controls = {2, 0.904, 0.94, 0.012, 0.545, 0.885, 0.69, 0.5};
    c.amp.inputEq = {0.325, 0.89};
    c.amp.cabEq = {0.856, 1.0};
    c.amp.room = 0.265;
    p->setControls(c);
    const auto gap = [&](int wheel) {
        p->reset();
        p->modWheel(wheel / 127.0);
        p->noteOn(0, 31, 108);
        p->noteOff(0, 31);
        render(*p, 0.15);
        std::array<double, 9> drops {};
        for (auto& drop : drops)
        {
            for (int key : {40, 47, 52})
                p->noteOn(0, key, 106);
            const auto body = render(*p, 0.104, 64);
            for (int key : {40, 47, 52})
                p->noteOff(0, key);
            const auto rest = render(*p, 0.046, 64);
            const double attack = energy(body, 0.014, 0.015);
            const double tail = energy(rest, 0.030, 0.015);
            check(attack > 1e-5 && std::isfinite(tail), "a distorted mute keeps its attack");
            drop = 10.0 * std::log10(attack / (tail + 1e-20));
        }
        std::sort(drops.begin(), drops.end());
        return drops[drops.size() / 2];
    };
    const double loose = gap(85), firm = gap(115), full = gap(127);
    std::printf("Distorted E5 decay at CC1 85, 115, 127: %.1f, %.1f, %.1f dB\n", loose, firm, full);
    check(full > 6.0 && full < 20.0, "a tight chug leaves room for the next pick");
    check(full > firm + 1.0 && firm > loose + 1.0, "palm pressure controls separation through distortion");
}

void testPalmContact()
{
    const auto stroke = [](int velocity, double pressure, bool fingers, int factor, int block) {
        auto p = makePerformer();
        auto c = p->controls();
        c.circuit.position = electry::StratCircuit::Position::bridge;
        c.pickMetres = 0.110;
        c.pick = 0.58;
        c.oversampling = factor;
        p->setControls(c);
        p->modWheel(pressure);
        if (fingers)
            p->noteOn(0, 35, 100);
        p->noteOn(0, 40, velocity);
        auto y = render(*p, 0.125, block);
        p->noteOff(0, 40);
        const auto rest = render(*p, 0.170, block);
        y.insert(y.end(), rest.begin(), rest.end());
        return y;
    };
    const auto band = [](const std::vector<float>& y, double t, double dur, int low, int high) {
        double power = 0.0;
        const double step = std::max(25.0, 1.0 / dur);
        for (double freq = low; freq <= high; freq += step)
            power += std::pow(10.0, level(y, t, dur, freq) / 10.0);
        return 10.0 * std::log10(power + 1e-30);
    };
    double baseline = 0.0;
    for (int factor : {1, 2, 4})
    {
        const auto hard = stroke(112, 0.95, false, factor, 64);
        const auto soft = stroke(60, 0.95, false, factor, 64);
        const auto finger = stroke(112, 0.95, true, factor, 64);
        const auto light = stroke(112, 0.35, false, factor, 64);
        // Probe the 20-45 ms early slip texture (2000-5200 Hz) after the initial
        // pluck transient while keeping the settled body (45-95 ms) free of
        // 1-2.5 kHz comb resonance.
        const double rub = band(hard, 0.020, 0.025, 2000, 5200);
        const double body = band(hard, 0.020, 0.025, 50, 500);
        const double quiet = band(soft, 0.020, 0.025, 2000, 5200);
        const double skin = band(finger, 0.020, 0.025, 2000, 5200);
        const double tail = band(hard, 0.230, 0.030, 2000, 5200);
        const double drop = band(light, 0.090, 0.030, 50, 500) - band(hard, 0.090, 0.030, 50, 500);
        const double lateComb = band(hard, 0.045, 0.050, 1000, 2500) - band(hard, 0.045, 0.050, 50, 250);
        std::printf("Palm %dx body %.1f hard %.1f rel %.1f vs soft %.1f vs finger %.1f tail %.1f drop %.1f lateComb %.1f\n",
                    factor, body, rub, rub - body, rub - quiet, rub - skin, tail - rub, drop, lateComb);
        check(rub - body > -24.0 && rub - body < -4.0, "an accent has early palm texture below the pitched body");
        check(rub - quiet > 12.0 && rub - skin > 14.0, "velocity and plectrum control the scrape");
        check(tail < rub - 50.0, "the rough contact cannot leave a sustained noise floor");
        check(drop > 3.0, "firm contact shortens the low string more than a light palm");
        check(lateComb <= -15.0, "settled palm body stays free of 1-2.5 kHz comb resonance");
        if (factor == 1)
            baseline = rub - body;
        else
            check(std::abs(rub - body - baseline) < 2.0, "palm texture tracks physical time across rail rates");
        check(hard == stroke(112, 0.95, false, factor, 317), "palm contact is independent of host block boundaries");
    }
}

void testWheelAndPressure()
{
    // The mod wheel lays the palm down across all play modes: off at the
    // bottom, a lighter touch in the middle, and full palm mute at the top.
    const auto take = [](double wheel, bool harmonic = false) {
        auto p = makePerformer();
        if (harmonic)
            p->noteOn(0, 28, 1);
        p->modWheel(wheel);
        p->noteOn(0, harmonic ? 52 : 45, 90);
        return render(*p, 0.6);
    };
    const auto open = take(0.0), half = take(0.4), top = take(1.0);
    const double late = energy(open, 0.4, 0.2), lateHalf = energy(half, 0.4, 0.2),
                 lateMuted = energy(top, 0.4, 0.2);
    std::printf("open A, its last 0.2 s: half wheel %.1f dB, full wheel %.1f dB from open\n",
                10.0 * std::log10(lateHalf / late), 10.0 * std::log10(lateMuted / late));
    check(lateMuted < lateHalf && lateHalf < late, "the palm mutes more as the wheel rises");
    const auto harmOpen = take(0.0, true), harmMuted = take(0.8, true);
    check(energy(harmMuted, 0.3, 0.2) < 0.1 * energy(harmOpen, 0.3, 0.2),
          "the mod wheel palm-mutes across play modes including harmonics");

    // Channel pressure rocks fretted notes; an open string has no finger to rock it.
    const auto rocked = [](int note, double pressure) {
        auto p = makePerformer();
        p->channelPressure(pressure);
        p->noteOn(0, note, 90);
        return render(*p, 0.6);
    };
    check(rocked(47, 1.0) != rocked(47, 0.0), "channel pressure gives a fretted note vibrato");
    check(rocked(45, 1.0) == rocked(45, 0.0), "channel pressure leaves an open string alone");
}

// Decay of the octave band around `hz`, dB/s, over the first 80 ms after
// the band's loudest 10 ms frame (Hann frames 5 ms apart, the band's DFT bins
// summed), until it first falls 30 dB below that.
double bandDecay(const std::vector<float>& x, double hz)
{
    const double length = 0.010, hop = 0.005;
    std::vector<double> frames;
    for (double start = 0.0; start + length <= x.size() / rate; start += hop)
    {
        double sum = 0.0;
        for (double f = std::ceil(hz / std::sqrt(2.0) * length) / length; f < hz * std::sqrt(2.0);
             f += 1.0 / length)
            sum += std::pow(10.0, level(x, start, length, f) / 10.0);
        frames.push_back(10.0 * std::log10(sum + 1e-30));
    }
    size_t peak = 0;
    for (size_t i = 0; i < frames.size(); ++i)
        peak = frames[i] > frames[peak] ? i : peak;
    double st = 0.0, sy = 0.0, stt = 0.0, sty = 0.0;
    int n = 0;
    for (size_t i = peak; i < frames.size() && i <= peak + 16 && frames[i] > frames[peak] - 30.0;
         ++i, ++n)
    {
        const double t = hop * static_cast<double>(i - peak);
        st += t;
        sy += frames[i];
        stt += t * t;
        sty += t * frames[i];
    }
    return n < 3 ? 0.0 : -(n * sty - st * sy) / (n * stt - st * st);
}

void testDeadNotes()
{
    // The recorded Strat's dead notes at frets 3, 8 and 14 lost their 2 kHz
    // octave at 830 to 2360 dB/s and their 4 kHz octave at 980 to 2540.
    // The performer picks the string, so a note is played once.
    double slowest2 = 1e9, slowest4 = 1e9;
    for (int note = openNote[0] + 3; note <= openNote[5] + 14; note += 2)
    {
        auto p = makePerformer();
        p->noteOn(0, 25, 1);
        p->noteOn(0, note, 100);
        const auto y = render(*p, 0.15);
        int s = 0;
        for (int k = 0; k < 6; ++k)
            s = p->stringNote(k) == note ? k : s;
        const double two = bandDecay(y, 2000.0), four = bandDecay(y, 4000.0);
        std::printf("dead note %d, string %d fret %d: 2 kHz %.0f dB/s, 4 kHz %.0f dB/s\n", note,
                    s, note - openNote[s], two, four);
        slowest2 = two < slowest2 ? two : slowest2;
        slowest4 = four < slowest4 ? four : slowest4;
    }
    check(slowest2 > 0.8 * 830.0 && slowest4 > 0.8 * 980.0,
          "a dead note's top dies as fast as the recorded dead notes'");
}

void testArmAndBends()
{
    auto p = makePerformer();
    p->noteOn(0, 64, 100);
    p->noteOn(1, 69, 100); // B string, 10th fret, on a member channel
    render(*p, 0.05);
    p->pitchBend(0, -0.5);
    p->pitchBend(1, 2.0 / 48.0);
    render(*p, 0.01);
    bool tuned = true;
    for (int s = 0; s < 6; ++s)
    {
        const double fret = p->stringNote(s) >= 0 ? p->stringFret(s) : 0.0;
        const double want = tunedHz(s) * fretRatio(s, fret)
            * std::sqrt(p->engine().bridge().tensionRatio(s));
        tuned = tuned && std::abs(p->engine().fundamentalHz(s) / want - 1.0) < 1e-9;
    }
    check(tuned, "every string follows the bridge");
    int bent = -1;
    for (int s = 0; s < 6; ++s)
        if (p->stringNote(s) == 69)
            bent = s;
    // The pitch the string would have unbent: the same arm, and the same
    // fretting fingers stretching their strings.
    electry::StratBridge reference;
    reference.setArm(-0.5);
    for (int s = 0; s < 6; ++s)
        if (p->stringNote(s) >= 0 && p->stringFret(s) > 0)
            reference.setPress(s, electry::StratEngine::fretPressMetres
                                      + electry::StratEngine::actionStretchMetres(p->stringFret(s)));
    check(bent >= 0
              && std::abs(p->engine().bridge().tensionRatio(bent)
                          / (std::pow(2.0, 4.0 / 12.0) * reference.tensionRatio(bent)) - 1.0)
                  < 1e-9,
          "a member channel's bend takes its string a whole tone up");

    // A stream of arm messages is one movement: the arm glides from each to
    // the next over the time between them instead of stepping.
    const auto angleAt = [](double position) {
        electry::StratBridge b;
        b.setArm(position);
        return b.angle();
    };
    auto q = makePerformer();
    q->noteOn(0, 45, 90);
    render(*q, 0.05);
    q->pitchBend(0, -0.2);
    render(*q, 0.02);
    q->pitchBend(0, -0.4);
    render(*q, 0.01);
    const double between = q->engine().bridge().angle();
    render(*q, 0.015);
    const double arrived = q->engine().bridge().angle();
    check(between > angleAt(-0.2) && between < angleAt(-0.4), "the arm glides between messages");
    check(std::abs(arrived / angleAt(-0.4) - 1.0) < 1e-12, "and arrives as the next one is due");
    render(*q, 0.3);
    q->pitchBend(0, 0.0);
    render(*q, 0.001);
    check(q->engine().bridge().angle() == 0.0, "a message after a pause is a jump");

    // Let the next message arrive exactly when the previous glide is due
    // to finish. Even a stream faster than the string control clock must
    // reach that endpoint, with and without the delayed MIDI queue.
    for (bool ahead : {false, true})
        for (int step : {8, 32, 64})
        {
            auto d = makePerformer();
            auto c = d->controls();
            c.lookahead = ahead;
            d->setControls(c);
            d->noteOn(0, 69, 90, 5);
            constexpr int delay = static_cast<int>(StratPerformer::lookaheadSeconds * rate);
            std::array<float, delay + 1> out {};
            for (int i = 0; i < 96; ++i)
            {
                d->pitchBend(0, -0.5 * i / 95.0);
                d->render(out.data(), step);
            }
            d->pitchBend(0, -0.6);
            d->render(out.data(), ahead ? delay + 1 : 1);
            check(std::abs(d->engine().bridge().angle() - angleAt(-0.5)) < 1e-12,
                  "dense wheel messages advance the arm even when they coincide with every control tick");
        }
}

// The frequency the windowed spectrum peaks at within `span` of a guess.
double peakHz(const std::vector<float>& x, double start, double length, double guess, double span)
{
    double low = guess - span, high = guess + span;
    for (int i = 0; i < 40; ++i)
    {
        const double a = low + 0.382 * (high - low), b = low + 0.618 * (high - low);
        if (level(x, start, length, a) < level(x, start, length, b))
            low = a;
        else
            high = b;
    }
    return 0.5 * (low + high);
}

// Each open string, picked at the ordinary stroke by a fresh hand, reads in
// tune on a tuner once the attack has passed (StratEngine::restPitch): its
// fundamental over 0.4 to 0.8 s within 0.3 cents of equal temperament from
// A4 = 440 Hz.
void testTunedAtTheOrdinaryStroke()
{
    double worst = 0.0;
    std::printf("open strings at the ordinary stroke, cents over 0.4-0.8 s:");
    for (int s = 0; s < 6; ++s)
    {
        auto p = makePerformer();
        p->noteOn(0, openNote[s], 77, s);
        const auto y = render(*p, 0.8);
        const double tempered = 440.0 * std::pow(2.0, (openNote[s] - 69) / 12.0);
        const double off = 1200.0 * std::log2(peakHz(y, 0.4, 0.4, tempered, 2.0) / tempered);
        std::printf(" %+.2f", off);
        worst = std::max(worst, std::abs(off));
    }
    std::printf("\n");
    check(worst < 0.3, "every open string reads in tune at the ordinary stroke");
}

std::vector<float> performance(int block, bool lookahead = false)
{
    auto p = makePerformer();
    electry::StratControls controls;
    controls.lookahead = lookahead;
    p->setControls(controls);
    std::vector<float> out(static_cast<size_t>(1.2 * rate));
    struct Step
    {
        int at;
        void (*act)(StratPerformer&);
    };
    const Step steps[] = {
        {0, [](StratPerformer& q) { for (int n : {40, 47, 52, 56, 59, 64}) q.noteOn(0, n, 100); }},
        {9000, [](StratPerformer& q) { q.channelPressure(0.8); q.modWheel(0.3); q.pitchBend(0, -0.3); }},
        {14001, [](StratPerformer& q) { for (int n : {40, 47, 52, 56, 59, 64}) q.noteOff(0, n); }},
        {14001, [](StratPerformer& q) { q.noteOn(0, 27, 1); q.noteOn(0, 62, 90); }},
        {20000, [](StratPerformer& q) { q.noteOn(0, 66, 90); }},
        {33333, [](StratPerformer& q) { q.noteOn(0, 28, 1); q.noteOn(0, 64, 120); }},
        {45000, [](StratPerformer& q) { q.allNotesOff(); }},
    };
    size_t done = 0;
    for (const Step& step : steps)
    {
        while (done < static_cast<size_t>(step.at))
        {
            const int n = static_cast<int>(std::min<size_t>(static_cast<size_t>(block),
                                                            static_cast<size_t>(step.at) - done));
            p->render(out.data() + done, n);
            done += static_cast<size_t>(n);
        }
        step.act(*p);
    }
    while (done < out.size())
    {
        const int n = static_cast<int>(std::min<size_t>(static_cast<size_t>(block), out.size() - done));
        p->render(out.data() + done, n);
        done += static_cast<size_t>(n);
    }
    return out;
}

void testTilt()
{
    // Sixteen strokes of the open A: the swing along the top starts with the
    // stroke's or against it, changing from stroke to stroke, and a fresh
    // performer starts with it. The hand's scatter (testScatter) makes every
    // stroke after the first sound different anyway, so the tilt is read from
    // the string; StratString's own tests hear what it does.
    auto p = makePerformer();
    int opposed = 0;
    bool firstWith = true;
    for (int k = 0; k < 16; ++k)
    {
        p->noteOn(0, 45, 90);
        render(*p, 0.05);
        const bool against = p->engine().planesOpposed(1);
        firstWith = k > 0 ? firstWith : !against;
        opposed += against ? 1 : 0;
        p->noteOff(0, 45);
        render(*p, 0.5);
    }
    std::printf("tilt: %d of 16 strokes against the top\n", opposed);
    check(firstWith, "a fresh performer's first stroke sets the planes off together");
    check(opposed >= 5 && opposed <= 11, "the hand's tilt changes from stroke to stroke");
}

// The hand's scatter: the first stroke after a reset lands where the controls
// put it, sample for sample; the strokes after it differ in force and in where
// they land, by about the 0.9 dB and 6 mm the recorded player's notes spread.
// Strokes are compared at one tilt, which moves the level by itself.
void testScatter()
{
    const double f0 = StratString::construction(3).openHz;
    auto q = makePerformer();
    q->noteOn(0, 55, 100);
    const auto fresh = render(*q, 0.25);
    auto p = makePerformer();
    std::vector<double> fundamental, third;
    bool firstSame = true;
    for (int k = 0; k < 24; ++k)
    {
        p->noteOn(0, 55, 100);
        const auto y = render(*p, 0.25);
        const bool against = p->engine().planesOpposed(3);
        p->noteOff(0, 55);
        render(*p, 0.25);
        if (k == 0)
            firstSame = y == fresh;
        if (against)
            continue;
        fundamental.push_back(level(y, 0.02, 0.2, f0));
        third.push_back(level(y, 0.02, 0.2, 3.0 * f0) - fundamental.back());
    }
    check(firstSame, "the first stroke lands where the controls put it");
    const auto sd = [](const std::vector<double>& v) {
        double m = 0.0, s = 0.0;
        for (double x : v)
            m += x / static_cast<double>(v.size());
        for (double x : v)
            s += (x - m) * (x - m) / static_cast<double>(v.size() - 1);
        return std::sqrt(s);
    };
    std::printf("scatter over %zu strokes with the planes together: fundamental SD %.2f dB, "
                "3rd partial's balance SD %.2f dB\n",
                fundamental.size(), sd(fundamental), sd(third));
    check(fundamental.size() >= 6, "enough strokes share a tilt");
    check(sd(fundamental) > 0.3 && sd(fundamental) < 2.0, "strokes differ in force as a player's do");
    check(sd(third) > 0.1, "strokes differ in where they land");
}

void testBlockPartition()
{
    const auto reference = performance(1);
    bool same = true;
    for (int block : {5, 64, 480, 4096})
        same = same && performance(block) == reference;
    check(same, "any block size gives the same bits");
    check(performance(480) == performance(480), "the same performance gives the same bits");
    const auto ahead = performance(1, true);
    bool aheadSame = true;
    for (int block : {5, 480, 4096})
        aheadSame = aheadSame && performance(block, true) == ahead;
    check(aheadSame, "with the lookahead too, any block size gives the same bits");
}

// The lookahead delays everything by its 50 ms and spends them on the
// fretting hand: the finger reaches its fret before the pick, with a tick
// far under the note, and the note lands as late as the latency says.
void testLookahead()
{
    const auto play = [](bool lookahead, int& latency) {
        auto p = makePerformer();
        electry::StratControls controls;
        controls.lookahead = lookahead;
        p->setControls(controls);
        latency = p->latencySamples();
        // The C on the B string's 1st fret.
        p->noteOn(0, 60, 100);
        return render(*p, 0.4);
    };
    int off = 0, on = 0;
    const auto plain = play(false, off), ahead = play(true, on);
    // Both carry the output limiter's look-ahead; the lookahead adds its 50 ms.
    const int limiterDelay = protocodus::OutputStage<1>::DelayFor(rate);
    check(off == limiterDelay && on - off == static_cast<int>(StratPerformer::lookaheadSeconds * rate),
          "the lookahead reports its 50 ms as latency, and only the limiter's without it");
    const auto onset = [](const std::vector<float>& x) {
        float peak = 0.0f;
        for (float v : x)
            peak = std::max(peak, std::abs(v));
        size_t i = 0;
        while (std::abs(x[i]) < 0.3f * peak)
            ++i;
        return std::make_pair(static_cast<int>(i), peak);
    };
    const auto [plainOnset, plainPeak] = onset(plain);
    const auto [aheadOnset, aheadPeak] = onset(ahead);
    std::printf("lookahead: attack %d samples later, peak %.1f dB against without\n",
                aheadOnset - plainOnset, 20.0 * std::log10(aheadPeak / plainPeak));
    check(std::abs(aheadOnset - plainOnset - (on - off)) < static_cast<int>(0.002 * rate),
          "the pick lands the latency later");
    float before = 0.0f;
    for (int i = 0; i < aheadOnset - static_cast<int>(0.003 * rate); ++i)
        before = std::max(before, std::abs(ahead[static_cast<size_t>(i)]));
    const double tick = 20.0 * std::log10(before / aheadPeak + 1e-30);
    std::printf("the finger's tick before the pick: %.1f dB under the note\n", -tick);
    check(tick > -80.0 && tick < -25.0, "the finger reaches its fret audibly but quietly before the pick");
    float plainBefore = 0.0f;
    for (int i = 0; i < plainOnset - static_cast<int>(0.003 * rate); ++i)
        plainBefore = std::max(plainBefore, std::abs(plain[static_cast<size_t>(i)]));
    check(plainBefore < 1e-6f, "without the lookahead nothing sounds before the pick");
}

// The fretting hand's scatter: with the lookahead on, the finger reaches its
// fret before each pick, the first time after a reset as the controls put
// it and every time after at a speed of its own, so the ticks before the
// notes spread about as the recorded player's do (6.2 dB, StratPerformer.cpp).
void testFrettingHandScatter()
{
    electry::StratControls controls;
    controls.lookahead = true;
    // The C on the B string's 1st fret, picked, and let go.
    const auto play = [](StratPerformer& p) {
        p.noteOn(0, 60, 90);
        const auto y = render(p, 0.4);
        p.noteOff(0, 60);
        render(p, 0.3);
        // The steepest step before the pick: the tick's sharp edge.
        const int pick = p.latencySamples();
        double tick = 0.0;
        for (int i = pick - static_cast<int>(0.045 * rate); i < pick - static_cast<int>(0.003 * rate); ++i)
            tick = std::max(tick, std::abs(static_cast<double>(y[static_cast<size_t>(i)])
                                           - y[static_cast<size_t>(i - 1)]));
        return 20.0 * std::log10(tick + 1e-30);
    };
    auto fresh = makePerformer();
    fresh->setControls(controls);
    const double first = play(*fresh);
    auto p = makePerformer();
    p->setControls(controls);
    std::vector<double> ticks;
    for (int k = 0; k < 24; ++k)
        ticks.push_back(play(*p));
    check(ticks[0] == first, "the first landing after a reset is as the controls put it");
    double mean = 0.0, spread = 0.0;
    for (size_t k = 1; k < ticks.size(); ++k)
        mean += ticks[k] / static_cast<double>(ticks.size() - 1);
    for (size_t k = 1; k < ticks.size(); ++k)
        spread += (ticks[k] - mean) * (ticks[k] - mean) / static_cast<double>(ticks.size() - 2);
    spread = std::sqrt(spread);
    std::printf("the fretting finger's ticks over %zu landings: SD %.1f dB\n", ticks.size() - 1, spread);
    check(spread > 3.0 && spread < 9.0, "every landing ticks at its own level");
}

// Release noise: the fingertip brushing off a string as a note is released,
// scaled by StratControls::releaseNoise from 0 (silent) to 1 (full).
void testReleaseNoise()
{
    const auto releaseEnergy = [](double amount) {
        auto p = makePerformer();
        electry::StratControls controls;
        controls.releaseNoise = amount;
        p->setControls(controls);
        // Play a high fretted note, let it decay under the palm until quiet,
        // then release the key to isolate the finger-lift release brush.
        p->modWheel(1.0);
        p->noteOn(0, 76, 10);
        render(*p, 1.0);
        p->modWheel(0.0);
        render(*p, 0.1);
        p->noteOff(0, 76);
        const auto y = render(*p, 0.05);
        return 10.0 * std::log10(energy(y, 0.0, 0.03) + 1e-30);
    };
    const double silent = releaseEnergy(0.0), half = releaseEnergy(0.5), full = releaseEnergy(1.0);
    std::printf("release noise (0, 0.5, 1.0): %.1f, %.1f, %.1f dB\n", silent, half, full);
    check(half > silent + 4.5 && full > half + 4.5 && full > silent + 9.5,
          "releaseNoise scales the finger-lift release brush from silent to full");
}

// The D's 0.15 mm windings make a small timing error easy to hear. Move
// the key-up within a control period, align the releases, and subtract
// a silent lift to exclude the different phases of the decaying string.
void testReleaseBrushTiming()
{
    const auto brushes = [](double amount) {
        auto p = makePerformer();
        auto c = p->controls();
        c.lookahead = true;
        c.playerNoise = 0.3;
        c.releaseNoise = amount;
        p->setControls(c);
        std::array<std::vector<float>, 3> takes;
        const int offsets[] = {0, 15, 31};
        for (size_t i = 0; i < takes.size(); ++i)
        {
            p->reset();
            p->modWheel(1.0);
            p->noteOn(0, 50, 22, 2);
            render(*p, 0.3);
            float extra[32] {};
            p->render(extra, offsets[i]);
            p->noteOff(0, 50);
            takes[i] = render(*p, 0.10);
        }
        return takes;
    };
    const auto dry = brushes(0.0), wet = brushes(0.5);
    for (size_t i = 1; i < wet.size(); ++i)
    {
        double power = 0.0, difference = 0.0;
        for (size_t k = 0; k < wet[i].size(); ++k)
        {
            const double x = wet[i][k] - dry[i][k];
            const double error = x - (wet[0][k] - dry[0][k]);
            power += x * x;
            difference += error * error;
        }
        // At 48 kHz a one-tick lag changed the brush by up to -2 dB.
        // Leave headroom for interpolation between the control ticks.
        check(power > 1e-8 && difference < 0.004 * power,
              "shifting key-up within the control grid preserves the brush to 24 dB");
    }
}

// Release noise scales the brush alone. The following fret landing must
// have the same scatter even after a silent release or pull-off.
void testReleaseScatter()
{
    const auto play = [](double noise, bool pullOff) {
        auto p = makePerformer();
        auto c = p->controls();
        c.lookahead = true;
        c.playerNoise = 0.3;
        c.releaseNoise = noise;
        p->setControls(c);
        p->noteOn(0, 52, 80, 1);
        render(*p, 0.14);
        if (pullOff)
        {
            p->noteOn(0, 26, 1); // legato
            p->noteOn(0, 50, 80, 1);
            render(*p, 0.10);
            p->noteOn(0, 24, 1); // sustain
        }
        else
        {
            p->noteOff(0, 52);
            render(*p, 0.10);
            p->noteOn(0, 50, 80, 1);
            render(*p, 0.10);
            p->noteOff(0, 50);
        }
        // Mute the strings and let the body settle without resetting the
        // hand's random sequence. Listen to the next landing and pick.
        p->noteOn(0, StratPerformer::dampKey, 1);
        p->modWheel(1.0);
        render(*p, 2.0);
        p->noteOff(0, StratPerformer::dampKey);
        p->modWheel(0.0);
        render(*p, 0.10);
        p->noteOn(0, 60, 85, 4);
        return render(*p, 0.1);
    };
    for (const bool legato : {false, true})
    {
        const auto dry = play(0.0, legato), wet = play(0.5, legato);
        double error = 0.0;
        // The 50 ms lookahead contains the landing before the pick.
        for (size_t i = 0; i < static_cast<size_t>(0.05 * rate); ++i)
        {
            const double d = wet[i] - dry[i];
            error += d * d;
        }
        const double tick = energy(dry, 0.0, 0.05);
        check(tick > 1e-6 && error < 1e-8 * tick,
              "silencing a release or pull-off leaves the next fret landing unchanged");
    }
}

} // namespace

// Bend, Slide in, Vibrato and Half bend (F#1 and C2 to D2): a bend is struck
// a whole tone low on the note's string and pushed up to it; a slide in starts
// three frets low and lands on the note's fret; the Vibrato key rocks a
// fretted note.
void testGestureKeys()
{
    const auto stringOf = [](const StratPerformer& p, int note) {
        for (int k = 0; k < 6; ++k)
            if (p.stringNote(k) == note)
                return k;
        return -1;
    };
    const auto cents = [](double hz, double want) { return 1200.0 * std::log2(hz / want); };
    const auto open = [](const StratPerformer& p, int s) {
        return tunedHz(s) * std::sqrt(p.engine().bridge().tensionRatio(s));
    };

    auto p = makePerformer();
    p->noteOn(0, 30, 1);
    check(p->articulation() == StratPerformer::Articulation::bend, "F#1 latches Bend");
    p->noteOn(0, 69, 100);
    render(*p, 0.002);
    int s = stringOf(*p, 69);
    check(s >= 0 && p->stringFret(s) == 69 - 2 - openNote[s], "a bend is struck two frets low");
    if (s >= 0)
    {
        const double low = open(*p, s) * fretRatio(s, 69 - 2 - openNote[s]);
        std::printf("bend: struck %+.1f cents from two frets low\n", cents(p->engine().fundamentalHz(s), low));
        check(std::abs(cents(p->engine().fundamentalHz(s), low)) < 5.0,
              "a bend starts a whole tone below the note");
        render(*p, 0.6);
        const double high = low * std::pow(2.0, 2.0 / 12.0);
        std::printf("bend: reaches %+.1f cents from the note\n", cents(p->engine().fundamentalHz(s), high));
        check(std::abs(cents(p->engine().fundamentalHz(s), high)) < 5.0, "a bend reaches the note");
    }

    auto q = makePerformer();
    q->noteOn(0, 36, 1);
    check(q->articulation() == StratPerformer::Articulation::slideIn, "C2 latches Slide in");
    q->noteOn(0, 70, 100);
    render(*q, 0.005);
    s = stringOf(*q, 70);
    check(s >= 0 && q->stringFret(s) == 70 - 3 - openNote[s], "a slide in starts three frets low");
    render(*q, 0.5);
    check(s >= 0 && q->stringFret(s) == 70 - openNote[s]
              && std::abs(q->engine().fundamentalHz(s)
                              / (open(*q, s) * fretRatio(s, 70 - openNote[s])) - 1.0) < 1e-9,
          "a slide in lands on the note in tune");

    // An open string's note has nowhere below to come from: it plays plain.
    auto r = makePerformer();
    r->noteOn(0, 30, 1);
    r->noteOn(0, 40, 100);
    render(*r, 0.3);
    check(r->stringNote(0) == 40 && r->stringFret(0) == 0, "a bend below the low E plays it plain");
    // A note whose shift lands on an open string comes up from its first fret.
    auto u = makePerformer();
    u->noteOn(0, 36, 1);
    u->noteOn(0, 67, 100);
    render(*u, 0.005);
    s = stringOf(*u, 67);
    check(s >= 0 && u->stringFret(s) >= 1 && u->stringFret(s) < 67 - openNote[s],
          "a slide in never starts from the open string");

    const auto rocked = [](int key) {
        auto v = makePerformer();
        v->noteOn(0, key, 1);
        v->noteOn(0, 66, 90);
        return render(*v, 0.6);
    };
    check(rocked(37) != rocked(24), "the Vibrato key rocks a fretted note");
    auto v = makePerformer();
    v->noteOn(0, 37, 1);
    check(v->articulation() == StratPerformer::Articulation::vibrato, "C#2 latches Vibrato");
    v->noteOn(0, 38, 1);
    check(v->articulation() == StratPerformer::Articulation::halfBend, "D2 latches Half bend");
    v->noteOn(0, 69, 100);
    render(*v, 0.002);
    s = stringOf(*v, 69);
    check(s >= 0 && v->stringFret(s) == 69 - 1 - openNote[s], "a half bend is struck a fret low");
    if (s >= 0)
    {
        const double low = open(*v, s) * fretRatio(s, 69 - 1 - openNote[s]);
        render(*v, 0.6);
        check(std::abs(cents(v->engine().fundamentalHz(s), low * std::pow(2.0, 1.0 / 12.0))) < 5.0,
              "a half bend reaches the note");
    }
    v->noteOn(0, 24, 1);
    check(v->articulation() == StratPerformer::Articulation::sustain, "C1 takes Vibrato back");
}

void testLookaheadAndEventInvariants()
{
    // 1. After a chord is released, all six strings fall silent within 2.5 s
    // (against ~28 s before the 0 Hz saddle bleed) without a residual DC offset.
    {
        auto p = makePerformer();
        for (int n : {40, 47, 52, 56, 59, 64})
            p->noteOn(0, n, 110);
        render(*p, 0.5);
        for (int n : {40, 47, 52, 56, 59, 64})
            p->noteOff(0, n);
        render(*p, 2.3);
        const auto tail = render(*p, 0.2);
        bool anySounding = false;
        for (int s = 0; s < 6; ++s)
            anySounding = anySounding || p->engine().isSounding(s);
        double mean = 0.0;
        for (float v : tail)
            mean += v / static_cast<double>(tail.size());
        check(!anySounding && std::abs(mean) < 1e-8,
              "released strings fall completely silent within 2.5 s without a DC tail");
    }

    // 2. Lookahead chord assignment does not depend on MIDI note arrival order.
    {
        const auto playChord = [](bool reverseOrder) {
            auto p = makePerformer();
            electry::StratControls controls;
            controls.lookahead = true;
            p->setControls(controls);
            const int chord[] = {48, 52, 55, 60, 64};
            if (reverseOrder)
                for (int i = 4; i >= 0; --i)
                    p->noteOn(0, chord[i], 95);
            else
                for (int i = 0; i < 5; ++i)
                    p->noteOn(0, chord[i], 95);
            return render(*p, 0.15);
        };
        check(playChord(false) == playChord(true),
              "lookahead prepares and strikes a chord identically regardless of MIDI note order");
    }

    // 3. Lookahead honours gesture keyswitches (Bend does not pre-press the
    // unbent target fret; Vibrato does pre-press the fret before the pick).
    {
        electry::StratControls controls;
        controls.lookahead = true;
        auto bendPerf = makePerformer();
        bendPerf->setControls(controls);
        bendPerf->noteOn(0, 30, 1); // F#1: Bend
        bendPerf->noteOn(0, 69, 100);
        const auto bendOut = render(*bendPerf, 0.045); // before 50 ms latency expires
        float bendPrePick = 0.0f;
        for (float v : bendOut)
            bendPrePick = std::max(bendPrePick, std::abs(v));
        check(bendPrePick < 1e-6f, "a queued Bend gesture does not pre-press the unbent fret");

        auto vibPerf = makePerformer();
        vibPerf->setControls(controls);
        vibPerf->noteOn(0, 37, 1); // C#2: Vibrato gesture
        vibPerf->noteOn(0, 60, 100);
        const auto vibOut = render(*vibPerf, 0.045);
        float vibPrePick = 0.0f;
        for (float v : vibOut)
            vibPrePick = std::max(vibPrePick, std::abs(v));
        check(vibPrePick > 1e-5f, "a queued Vibrato gesture pre-presses the fret during lookahead");
    }

    // 4. Releasing a natural harmonic early (at 80 ms, before its 200 ms node
    // touch lifts) cancels the pending liftTouch so the resting finger damper
    // is not wiped out at 200 ms.
    {
        const auto harmonicTail = [](bool releaseEarly) {
            auto p = makePerformer();
            p->noteOn(0, 28, 1); // Harmonic
            p->noteOn(0, 76, 110, 5); // 12th-fret harmonic on high E (touch lasts 200 ms)
            render(*p, 0.08);
            if (releaseEarly)
                p->noteOff(0, 76); // Released at 80 ms
            const auto y = render(*p, 0.5); // Spans past the old t = 200 ms liftTouch
            return energy(y, 0.3, 0.2);
        };
        check(harmonicTail(true) < 1e-4 * harmonicTail(false),
              "releasing a harmonic early cancels its pending liftTouch");
    }

    // 5. Striking a second fretted note while another fretted string is mid-
    // vibrato eases the held string's pitch smoothly instead of stepping.
    {
        auto p = makePerformer();
        p->channelPressure(1.0);
        p->noteOn(0, 50, 90, 1); // A string, 5th fret
        render(*p, 0.18);        // well into the first vibrato cycle
        const double beforeHz = p->engine().fundamentalHz(1);
        p->noteOn(0, 62, 90, 3); // G string, 7th fret
        render(*p, static_cast<double>(StratEngine::controlPeriod) / rate);
        const double stepCents = std::abs(1200.0 * std::log2(p->engine().fundamentalHz(1) / beforeHz));
        check(stepCents < 5.0,
              "striking a new fretted string does not snap a held string's vibrato pitch");
    }

    // 6. The output limiter holds extreme +12 dB strums at its -0.5 dBFS
    // ceiling, and lets them up to it.
    {
        electry::StratControls controls;
        controls.outputDecibels = 12.0;
        // The velocity-127 chord crosses its strings 8 ms apart, as it did
        // before the stroke's velocity set the pace.
        controls.strumSeconds = 0.008 * 127.0 / 77.0;
        auto chord = makePerformer();
        chord->setControls(controls);
        for (int n : {40, 47, 52, 56, 59, 64})
            chord->noteOn(0, n, 127);
        const auto out = render(*chord, 0.4);
        float peak = 0.0f;
        for (float v : out)
            peak = std::max(peak, std::abs(v));
        std::printf("limiter: +12 dB strum peak %.2f V\n", peak);
        check(peak <= ceilingVolts, "the limiter keeps +12 dB 6-string strums at -0.5 dBFS");
        check(peak > 9.4, "and lets them up to it, past the shared limiter's own -1.5 dBFS");
    }

    // 7. Pick gauge (StratControls::pick) shapes plectrum stiffness and
    // grip-slide release across wound and plain strings: a heavy pick (1.0)
    // produces a brighter 2-5 kHz attack on the wound low E than a thin pick (0.0).
    {
        const auto attackTop = [](double pickGauge) {
            auto p = makePerformer();
            electry::StratControls controls;
            controls.pick = pickGauge;
            p->setControls(controls);
            p->noteOn(0, 40, 100); // Open low E (.046w)
            const auto y = render(*p, 0.05);
            const double f0 = StratString::construction(0).openHz;
            double high = 0.0;
            for (int n = 28; n <= 45; ++n)
                high += std::pow(10.0, 0.1 * level(y, 0.002, 0.025, n * f0));
            return 10.0 * std::log10(high) - level(y, 0.002, 0.025, 2.0 * f0);
        };
        const double thin = attackTop(0.0);
        const double medium = attackTop(0.5);
        const double heavy = attackTop(1.0);
        std::printf("pick gauge on open E2 (2.3-3.7 kHz vs 2nd partial): thin %.1f, medium %.1f, heavy %.1f dB\n",
                    thin, medium, heavy);
        check(heavy > medium + 1.0 && medium > thin + 1.0,
              "a heavier pick gauge brightens the wound-string attack transient");
    }

    // 8. Pick position (StratControls::pickMetres) combines comb-filter node
    // placement with boundary-stiffness slip speed: picking near the bridge
    // (0.040 m) produces a markedly brighter upper-register attack than over
    // the neck (0.180 m).
    {
        const auto pickBrightness = [](double metres) {
            auto p = makePerformer();
            electry::StratControls controls;
            controls.pickMetres = metres;
            p->setControls(controls);
            p->noteOn(0, 50, 100, 2); // Open D3
            const auto y = render(*p, 0.06);
            const double f0 = StratString::construction(2).openHz;
            double high = 0.0;
            for (int n = 10; n <= 20; ++n)
                high += std::pow(10.0, 0.1 * level(y, 0.002, 0.03, n * f0));
            return 10.0 * std::log10(high) - level(y, 0.002, 0.03, f0);
        };
        const double bridgePick = pickBrightness(0.040);
        const double neckPick = pickBrightness(0.180);
        std::printf("pick position on D3 (10th-20th partials re f0): bridge %.1f dB, neck %.1f dB\n",
                    bridgePick, neckPick);
        check(bridgePick > neckPick + 4.0,
              "picking near the bridge saddle produces a crisper, brighter attack than over the neck");
    }

    // 9. Legato pull-off hooks the string in the opposed horizontal plane,
    // contrasting with a downward hammer-on.
    {
        auto p = makePerformer();
        p->noteOn(0, 26, 1); // Legato
        p->noteOn(0, 62, 100, 3); // G string, 7th fret
        render(*p, 0.08);
        p->noteOn(0, 64, 100, 3); // Hammer-on to 9th fret
        render(*p, 0.02);
        const bool hammerOpposed = p->engine().planesOpposed(3);
        render(*p, 0.06);
        p->noteOn(0, 62, 100, 3); // Pull-off back to 7th fret
        render(*p, 0.02);
        const bool pullOpposed = p->engine().planesOpposed(3);
        check(!hammerOpposed && pullOpposed,
              "a hammer-on strikes in the vertical plane while a pull-off hooks laterally");
    }
}

// A sequencer's back-to-back notes: the old key lets go in the same frame the
// new one goes down, in either order, or a moment before it. The move starts
// from the fret the finger was on, not from the nut.
void testBackToBackLegato()
{
    for (int order = 0; order < 3; ++order)
    {
        const auto move = [order](StratPerformer& p, int from, int to) {
            if (order == 0)
            {
                p.noteOn(0, to, 100, 3);
                p.noteOff(0, from);
            }
            else
            {
                p.noteOff(0, from);
                if (order == 2)
                    render(p, 0.03);
                p.noteOn(0, to, 100, 3);
            }
        };
        auto p = makePerformer();
        p->noteOn(0, 26, 1); // Hammer-on
        p->noteOn(0, 62, 100, 3); // G string, 7th fret
        render(*p, 0.08);
        move(*p, 62, 64); // hammer to the 9th
        render(*p, 0.02);
        const bool hammerOpposed = p->engine().planesOpposed(3);
        render(*p, 0.06);
        move(*p, 64, 62); // pull back to the 7th
        render(*p, 0.02);
        check(p->stringNote(3) == 62 && !hammerOpposed && p->engine().planesOpposed(3),
              "a back-to-back pull-off hooks the string from the fret it leaves");

        auto q = makePerformer();
        q->noteOn(0, 27, 1); // Slide
        q->noteOn(0, 62, 100, 3);
        render(*q, 0.08);
        const double start = q->engine().fundamentalHz(3);
        move(*q, 62, 67);
        double lowest = start;
        for (int i = 0; i < 100; ++i)
        {
            render(*q, 0.004);
            lowest = std::min(lowest, q->engine().fundamentalHz(3));
        }
        check(q->stringNote(3) == 67 && lowest > 0.999 * start,
              "a back-to-back slide goes up from its own fret, never back to the nut");
    }
}

// C0 to F0, held, solo the strings: notes go to a soloed string first, to the
// others only when no soloed string can take them.
void testSoloStrings()
{
    const auto stringOf = [](const StratPerformer& p, int note) {
        for (int k = 0; k < 6; ++k)
            if (p.stringNote(k) == note)
                return k;
        return -1;
    };
    {
        auto p = makePerformer();
        p->noteOn(0, 12, 1); // solo the low E
        p->noteOn(0, 59, 100);
        render(*p, 0.05);
        check(p->soloStrings() == 1 && stringOf(*p, 59) == 0 && p->stringFret(0) == 19,
              "a soloed string takes a note another string would play open");
    }
    {
        auto p = makePerformer();
        p->noteOn(0, 17, 1); // solo the high E
        p->noteOn(0, 40, 100);
        render(*p, 0.05);
        check(stringOf(*p, 40) == 0, "a note below the soloed string's range plays on another");
    }
    {
        auto p = makePerformer();
        p->noteOn(0, 15, 1); // solo the G
        p->noteOn(0, 62, 100);
        render(*p, 0.05);
        p->noteOn(0, 67, 100); // overlapping keys: the line stays on the G
        render(*p, 0.05);
        check(stringOf(*p, 67) == 3 && stringOf(*p, 62) < 0,
              "an overlapping note re-frets the soloed string its line is on");
    }
    {
        auto p = makePerformer();
        p->noteOn(0, 15, 1); // the G and the B
        p->noteOn(0, 16, 1);
        p->noteOn(0, 64, 100);
        p->noteOn(0, 67, 100);
        p->noteOn(0, 71, 100);
        render(*p, 0.1);
        const int a = stringOf(*p, 64), b = stringOf(*p, 67), c = stringOf(*p, 71);
        const int onSolo = (a == 3 || a == 4) + (b == 3 || b == 4) + (c == 3 || c == 4);
        check(a >= 0 && b >= 0 && c >= 0 && onSolo == 2,
              "a chord fills the soloed strings and the rest plays on the others");
    }
    {
        // Not latching: a solo lasts while its key is held.
        auto p = makePerformer();
        p->noteOn(0, 12, 1);
        p->noteOn(0, 13, 1);
        render(*p, 0.01);
        const bool both = p->soloStrings() == 3;
        p->noteOff(0, 12);
        render(*p, 0.01);
        const bool oneLeft = p->soloStrings() == 2;
        p->noteOff(0, 13);
        render(*p, 0.01);
        const bool released = p->soloStrings() == 0;
        p->noteOn(0, 12, 1);
        p->noteOn(0, 12, 1); // pressed again while held: still soloed
        render(*p, 0.01);
        const bool notToggled = p->soloStrings() == 1;
        p->noteOff(0, 12);
        p->noteOn(0, 14, 1);
        p->noteOn(0, 18, 1); // F#0 is no key any more: the solo held on
        render(*p, 0.01);
        const bool f18Ignored = p->soloStrings() == 4;
        p->noteOff(0, 18);
        p->noteOff(0, 14);
        render(*p, 0.01);
        check(both && oneLeft && released && notToggled && f18Ignored && p->soloStrings() == 0,
              "a solo key solos its string only while held, and F#0 does nothing");
        p->noteOn(0, 59, 100); // after the solo keys let go, the note plays where it would
        render(*p, 0.05);
        check(stringOf(*p, 59) != 0, "a released solo no longer steers notes");
    }
    {
        // Hammer-on: the line on the soloed string goes on, though a newer
        // line rings on another string.
        auto p = makePerformer();
        p->noteOn(0, 16, 1); // solo the B
        p->noteOn(0, 26, 1); // Hammer-on
        p->noteOn(0, 62, 100); // B string, 3rd fret
        render(*p, 0.05);
        p->noteOn(0, 60, 100, 3); // the G's 5th fret, asked for
        render(*p, 0.05);
        p->noteOn(0, 63, 100); // hammer on the B, not the newer G
        render(*p, 0.02);
        check(stringOf(*p, 63) == 4, "legato continues the soloed string's line first");
    }
    {
        // Read ahead: the lookahead's fretting hand sees a solo key sent
        // with the notes.
        auto p = makePerformer();
        auto c = p->controls();
        c.lookahead = true;
        p->setControls(c);
        p->noteOn(0, 12, 1);
        p->noteOn(0, 59, 100);
        render(*p, 0.15);
        check(stringOf(*p, 59) == 0, "the lookahead plays a soloed note where the solo puts it");
    }
}

void testFingerWheel()
{
    auto p = makePerformer();
    auto config = p->controls();
    config.fingerBendWheel = true;
    p->setControls(config);
    p->noteOn(0, 60, 90, 2);
    render(*p, .080);
    p->noteOn(0, 67, 90, 4);
    render(*p, .080);
    const auto cents = [&](int s) {
        return 1200.0 * std::log2(p->engine().bridge().bendRatio(s));
    };
    p->pitchBend(0, 1.0);
    render(*p, .004);
    const double start = cents(4);
    render(*p, .030);
    const double moving = cents(4);
    render(*p, .200);
    check(start >= 0.0 && start < 20.0 && moving > 80.0 && moving < 180.0
          && std::abs(cents(4) - 200.0) < .1 && cents(2) == 0.0,
          "finger wheel progressively pulls the last fretted string to pitch");
    p->pitchBend(0, 0.0);
    render(*p, .008);
    check(cents(4) > 100.0 && cents(4) < 199.0, "finger unloads gradually on a wheel release");
    render(*p, .160);
    check(std::abs(cents(4)) < .1, "finger release settles on the fret");
    p->noteOn(0, 40, 90, 0);
    render(*p, .050);
    p->pitchBend(0, 1.0);
    render(*p, .180);
    check(cents(4) == 0.0 && cents(0) == 0.0, "an open note cannot transfer the pull to an older fretted note");
    p->pitchBend(0, -.22);
    render(*p, .150);
    check(p->engine().bridge().tensionRatio(0) < 1.0, "negative finger-mode wheel still dips the arm");
    p->pitchBend(0, .7);
    render(*p, .150);
    config.fingerBendWheel = false;
    p->setControls(config);
    render(*p, .180);
    check(p->engine().bridge().tensionRatio(0) > 1.0, "changing bend mode routes the held wheel to the bridge");
    std::printf("finger bend wheel: 4ms %.2f cents, 34ms %.2f cents\n", start, moving);
}

// The Telecaster supports downward pitch-bend whammy dives while positive
// wheel pulls the last fretted string.
void testTeleWheel()
{
    auto p = makePerformer();
    auto config = p->controls();
    config.circuit.guitar = electry::StratCircuit::Guitar::tele;
    p->setControls(config);
    p->noteOn(0, 67, 90, 4);
    render(*p, .080);
    p->pitchBend(0, 1.0);
    render(*p, .250);
    check(std::abs(1200.0 * std::log2(p->engine().bridge().bendRatio(4)) - 200.0) < .1,
          "the Tele's wheel pulls the last fretted string");
    p->pitchBend(0, -1.0);
    render(*p, .250);
    check(p->engine().bridge().angle() > 0.0 && p->engine().bridge().tensionRatio(0) < 1.0,
          "below centre the Tele's wheel dives the whammy bridge");
}

// A floating bridge uses the same plate and six independent string
// tensions on either pickup layout, including across mode and rate changes.
void testFloatingWheel()
{
    auto p = std::make_unique<StratPerformer>();
    p->prepare(rate, StratEngine::TeleBridge::floating);
    auto c = p->controls();
    c.doubleMode = true;
    p->setControls(c);
    p->noteOn(0, 60, 90, 2);
    p->noteOn(0, 67, 90, 4);
    render(*p, .120);
    const auto& bridge = p->engine().bridge();
    p->pitchBend(0, 1.0);
    render(*p, .180);
    const double up = bridge.angle();
    check(up < 0 && bridge.tensionRatio(0) > 1, "Whammy lifts the bridge pitch");
    c.circuit.guitar = electry::StratCircuit::Guitar::tele;
    p->setControls(c);
    render(*p, .120);
    check(bridge.angle() == up, "changing coils preserves the held arm");
    for (int os : {1, 2, 4})
    {
        c.oversampling = os;
        p->setControls(c);
        render(*p, .120);
        check(bridge.angle() == up, "T-style pull-up survives oversampling changes");
        c.fingerBendWheel = true;
        p->setControls(c);
        render(*p, .220);
        check(bridge.angle() == 0.0 && bridge.bendRatio(2) == 1.0 &&
              std::abs(1200.0 * std::log2(bridge.bendRatio(4)) - 200) < .1,
              "Combined transfers a held pull to the last fretted string");
        p->pitchBend(0, -.5);
        render(*p, .200);
        const double dive = bridge.angle();
        c.fingerBendWheel = false;
        p->setControls(c);
        render(*p, .100);
        check(dive > 0 && bridge.angle() == dive, "both lower halves make the same dive");
        p->pitchBend(0, 1.0);
        render(*p, .180);
        check(bridge.angle() == up && bridge.bendRatio(4) == 1.0,
              "Whammy moves the T-style bridge both ways without finger pull");
    }
    p->pitchBend(0, 0.0);
    render(*p, .200);
    check(bridge.angle() == 0.0, "return to centre restores neutral plate angle");
}

void testPlayerNoise()
{
    const auto setup = [](double noise) {
        auto p = makePerformer();
        auto c = p->controls();
        c.playerNoise = noise;
        p->setControls(c);
        return p;
    };
    auto dry = setup(-0.5), wet = setup(2.0);
    check(dry->controls().playerNoise == 0.0 && wet->controls().playerNoise == 1.0
              && !(dry->controls() == wet->controls()),
          "player noise is normalized and participates in the controls snapshot");
    const auto idle = render(*wet, 0.1);
    check(std::all_of(idle.begin(), idle.end(), [](float x) { return x == 0.0f; }),
          "the moving hands are silent at rest");

    // The force of a fretted attack stretches its own string. A lighter
    // stroke or a lower setting reduces the rise; the finger then settles.
    const auto excessCents = [&](int string, int fret, int velocity, double amount, bool harmonic) {
        auto a = setup(0.0), b = setup(amount);
        if (harmonic)
        {
            a->noteOn(0, 28, 90);
            b->noteOn(0, 28, 90);
        }
        a->noteOn(0, openNote[string] + fret, velocity, string);
        b->noteOn(0, openNote[string] + fret, velocity, string);
        std::array<double, 2> cents {};
        const double duration[] = {0.007, 0.105};
        for (size_t i = 0; i < cents.size(); ++i)
        {
            render(*a, duration[i]);
            render(*b, duration[i]);
            cents[i] = 1200.0 * std::log2(b->engine().fundamentalHz(string)
                                          / a->engine().fundamentalHz(string));
        }
        return cents;
    };
    const auto soft = excessCents(0, 5, 45, 0.45, false);
    const auto hard = excessCents(0, 5, 119, 0.45, false);
    const auto full = excessCents(0, 5, 127, 1.0, false);
    const auto open = excessCents(0, 0, 119, 1.0, false);
    const auto harmonic = excessCents(0, 12, 119, 1.0, true);
    std::printf("Player Noise fret pressure at 7 ms: soft %.2f, firm %.2f cents (45%%); full %.2f; settled %.4f\n",
                soft[0], hard[0], full[0], full[1]);
    check(soft[0] > 0.0 && soft[0] < hard[0] && hard[0] < full[0] && full[0] < 20.0
              && std::abs(full[1]) < 0.001 && open[0] == 0.0 && harmonic[0] == 0.0,
          "fretting force produces a small, bounded and relaxing rise only on stopped notes");

    const auto phrase = [&](double amount, int block) {
        auto player = setup(amount);
        auto controls = player->controls();
        controls.lookahead = true;
        player->setControls(controls);
        std::vector<float> signal;
        for (int note : {43, 47, 45, 48})
        {
            player->noteOn(0, note, 95, 0);
            auto hit = render(*player, 0.12, block);
            player->noteOff(0, note);
            auto lift = render(*player, 0.085, block);
            signal.insert(signal.end(), hit.begin(), hit.end());
            signal.insert(signal.end(), lift.begin(), lift.end());
        }
        return signal;
    };
    const auto a = phrase(0.0, 97);
    const auto b = phrase(0.45, 97);
    const auto mild = phrase(0.30, 97);
    const auto maxFeel = phrase(1.0, 97);
    check(b == phrase(0.45, 251), "pick and finger gestures are deterministic across host block sizes");
    auto relDiffDb = [&](const std::vector<float>& ref, const std::vector<float>& alt) {
        double difference = 0.0, energy = 0.0;
        for (size_t i = 0; i < ref.size(); ++i)
        {
            difference += (ref[i] - alt[i]) * (ref[i] - alt[i]);
            energy += ref[i] * ref[i];
        }
        return 10.0 * std::log10(difference / energy);
    };
    const double relative = relDiffDb(a, b);
    const double mildDb = relDiffDb(a, mild);
    const double maxDb = relDiffDb(a, maxFeel);
    std::printf("Player Noise phrase diff: 30%%=%.1f dB, 45%%=%.1f dB, 100%%=%.1f dB\n",
                mildDb, relative, maxDb);
    check(std::isfinite(relative) && relative > -38.0 && mildDb < maxDb && maxDb > -18.0,
          "player noise audibly scales from 30% default up to 100%");
}

// A lifted fret can leave the open string at its original pitch with
// a slightly different dispersion fit and the rail split from the lift.
void testResetRestoresOpenStrings()
{
    auto p = makePerformer();
    auto c = p->controls();
    c.lookahead = true;
    c.playerNoise = 0.3;
    c.fingerBendWheel = true;
    p->setControls(c);
    for (const int s : {0, 3})
    {
        const auto open = [&] {
            p->reset();
            p->noteOn(0, openNote[s], 42, s);
            return render(*p, 0.30);
        };
        const auto reference = open();
        check(energy(reference, 0.1, 0.1) > 1e-8, "open string sounds after reset");
        p->reset();
        const int fretted = openNote[s] + (s == 0 ? 3 : 12);
        p->noteOn(0, fretted, 115, s);
        render(*p, 0.30);
        p->noteOff(0, fretted);
        render(*p, 0.20);
        check(open() == reference, "reset after a fret lift restores the exact open string");
        p->pitchBend(0, -0.15);
        render(*p, 0.10);
        check(open() == reference, "reset during a tremolo dip restores the exact open string");
    }
}

// What a reset forgets and what it keeps. It starts the sound and the held
// keys again: a solo key whose note-off then never comes must not leave its
// string soloed. What a keyswitch latched stays latched, the fingers as much
// as the articulation and the stroke.
void testResetForgetsHeldKeys()
{
    auto p = makePerformer();
    p->noteOn(0, 12, 100); // hold the low E's solo
    p->noteOn(0, 25, 100); // latch Dead
    p->noteOn(0, 32, 100); // latch Up
    p->noteOn(0, 35, 100); // latch the fingers
    p->reset();
    check(p->soloStrings() == 0, "a reset lets go of a held solo key");
    check(p->articulation() == StratPerformer::Articulation::deadNote
              && p->stroke() == StratPerformer::Stroke::up && p->isFingerPlucking(),
          "a reset keeps every latched keyswitch, the fingers included");
    p->noteOn(0, 14, 100);
    p->allNotesOff();
    check(p->soloStrings() == 0, "all notes off lets go of a held solo key");
}

void testAllNotesOffEndsThePhrase()
{
    const auto firstNote = [](int key, double gap) {
        auto p = makePerformer();
        p->noteOn(0, key, 100);
        p->noteOn(0, 43, 95, 0);
        render(*p, 0.1);
        p->allNotesOff();
        render(*p, gap);
        p->noteOn(0, 46, 95, 0);
        return render(*p, 0.1);
    };
    for (double gap : {0.0, 0.05})
    {
        const auto picked = firstNote(24, gap);
        check(firstNote(26, gap) == picked, "legato cannot continue a line across all notes off");
        check(firstNote(27, gap) == picked, "a slide cannot continue a line across all notes off");
    }

    // The new chord window starts at 20 ms, even though its first key
    // lies within the old 30 ms window and its second lies outside it.
    for (bool chord : {false, true})
    {
        auto p = makePerformer();
        p->noteOn(0, 43, 95, 0);
        render(*p, 0.02);
        p->allNotesOff();
        p->noteOn(0, 59, 95, 4);
        render(*p, 0.02);
        if (chord)
            p->noteOn(0, 64, 95, 5);
        render(*p, 0.04);
        p->noteOff(0, 59);
        check(p->stringNote(4) == (chord ? 59 : -1),
              "only a new chord gets strum grace after all notes off");
    }

    // Lookahead has already pressed the third fret, but no key owns
    // that string until the pick arrives at 50 ms.
    auto p = makePerformer();
    auto c = p->controls();
    c.lookahead = true;
    p->setControls(c);
    const double open = p->engine().fundamentalHz(0);
    p->noteOn(0, 43, 95, 0);
    render(*p, 0.02);
    check(p->stringNote(0) == -1 && p->engine().fundamentalHz(0) > 95.0,
          "the hand presses G before the pick arrives");
    p->allNotesOff();
    const auto tail = render(*p, 0.3);
    check(std::abs(p->engine().fundamentalHz(0) - open) < 0.01 && energy(tail, 0.2, 0.09) < 1e-4,
          "all notes off releases a prepared fret and damps its landing");
}

// The frequency in `x` that answers strongest within 120 cents of `wanted`,
// in cents from it, read over 0.1 to 0.4 s.
double centsFrom(const std::vector<float>& x, double fs, double wanted)
{
    const auto a = static_cast<size_t>(0.1 * fs), b = static_cast<size_t>(0.4 * fs);
    double best = -1.0, at = 0.0;
    for (int c = -120; c <= 120; ++c)
    {
        const double w = 2.0 * pi * wanted * std::pow(2.0, c / 1200.0) / fs;
        std::complex<double> sum;
        for (size_t i = a; i < b; ++i)
        {
            const double window = 0.5
                - 0.5 * std::cos(2.0 * pi * static_cast<double>(i - a) / static_cast<double>(b - a));
            sum += window * x[i] * std::polar(1.0, -w * static_cast<double>(i - a));
        }
        if (std::norm(sum) > best)
        {
            best = std::norm(sum);
            at = c;
        }
    }
    return at;
}

// A key sounds only where a guitar can play it (owner, 2026-12-01: "only
// those physically possible", replacing 2.6.0's every piano key): 40 to 85 on
// the frets at its own pitch, and above them a bend pushing the 21st fret up
// (Bend to 87, Half bend to 86) or a harmonic up to 97, the octave over the
// high E's 21st fret. Every other key, the keyswitches included, is silent.
void testPlayableKeys()
{
    struct Latch
    {
        int key;          // the articulation's keyswitch, -1 none (Sustain)
        int highest;      // the highest key it plays
        double settled;   // when its pitch has settled, seconds
        const char* name;
    };
    for (const double fs : {44100.0, 48000.0, 96000.0})
    {
        auto p = std::make_unique<StratPerformer>();
        p->prepare(fs);
        for (const Latch& l : {Latch {-1, 85, 0.0, "fretted"}, Latch {28, 97, 0.0, "harmonic"},
                               Latch {30, 87, 0.2, "bend"}, Latch {38, 86, 0.2, "half bend"}})
            for (int note = 0; note < 128; ++note)
            {
                // Each latch's own keys over 85 and the one past them; the
                // rest once, fretted.
                if (l.key >= 0 && (note <= 85 || note > l.highest + 1))
                    continue;
                p->noteOn(0, 24, 100); // Normal (Sustain)
                p->noteOn(0, 33, 100); // Alternate stroke (clears fingers)
                p->reset();
                if (l.key >= 0)
                    p->noteOn(0, l.key, 100);
                const bool plays = note >= 40 && note <= l.highest;
                check(p->plays(note) == plays, "plays() says which keys sound");
                p->noteOn(0, note, 100);
                std::vector<float> x(static_cast<size_t>((0.4 + l.settled) * fs));
                p->render(x.data(), static_cast<int>(x.size()));
                float peak = 0.0f;
                for (const float v : x)
                    peak = std::max(peak, std::abs(v));
                if (!plays)
                {
                    if (peak > 1e-4f)
                    {
                        std::printf("key %d at %.0f Hz, %s: peak %.5f\n", note, fs, l.name,
                                    static_cast<double>(peak));
                        check(false, "a key no guitar can play is silent");
                    }
                    continue;
                }
                const std::vector<float> tail(x.begin() + static_cast<std::ptrdiff_t>(l.settled * fs), x.end());
                const double cents = centsFrom(tail, fs, 440.0 * std::pow(2.0, (note - 69) / 12.0));
                if (peak < 0.02f || std::abs(cents) > 25.0)
                {
                    std::printf("key %d at %.0f Hz, %s: peak %.4f, %+.0f cents\n", note, fs, l.name,
                                static_cast<double>(peak), cents);
                    check(false, "every key a guitar can play sounds at its own pitch");
                }
            }
    }
}

// A host's master tune moves every string alike and leaves 0 untouched.
void testMasterTune()
{
    const auto play = [](int note, double cents, bool midway) {
        auto p = makePerformer();
        if (!midway)
            p->setMasterTune(cents);
        p->noteOn(0, note, 100);
        if (midway)
        {
            std::vector<float> lead(2400);
            p->render(lead.data(), 2400);
            p->setMasterTune(cents);
        }
        std::vector<float> x(static_cast<size_t>(0.5 * rate));
        p->render(x.data(), static_cast<int>(x.size()));
        return x;
    };
    for (const int note : {40, 57, 76})
    {
        const double wanted = 440.0 * std::pow(2.0, (note - 69) / 12.0);
        const auto plain = play(note, 0.0, false);
        const double base = centsFrom(plain, rate, wanted);
        for (const double tune : {-50.0, 50.0})
            for (const bool midway : {false, true})
                check(std::abs(centsFrom(play(note, tune, midway), rate, wanted) - base - tune) < 6.0,
                      "the master tune moves a string by its cents, struck or ringing");
        auto untouched = makePerformer();
        untouched->noteOn(0, note, 100);
        std::vector<float> x(plain.size());
        untouched->render(x.data(), static_cast<int>(x.size()));
        check(x == plain, "a master tune of 0 is bit-identical");
    }
}

void testRubStopsOnInterrupt()
{
    const auto setup = [] {
        auto p = makePerformer();
        auto c = p->controls();
        c.releaseNoise = 1.0;
        p->setControls(c);
        return p;
    };
    const auto drainAndCheck = [](StratPerformer& p, const char* label) {
        render(p, 0.01);
        check(!p.engine().isRubbing(0), label);
        p.allNotesOff();
        render(p, 1.0);
        check(!p.engine().isRubbing(0) && !p.engine().isDriven(0), label);
    };
    {
        auto p = setup();
        p->noteOn(0, 45, 100, 0);
        render(*p, 0.03);
        p->noteOff(0, 45);
        render(*p, 0.002);
        p->noteOn(0, 47, 100, 0);
        drainAndCheck(*p, "re-picking mid-release does not leave rub active");
    }
    {
        auto p = setup();
        p->noteOn(0, 45, 100, 0);
        render(*p, 0.03);
        p->noteOff(0, 45);
        render(*p, 0.002);
        p->noteOn(0, 28, 1); // Harmonic
        p->noteOn(0, 47, 100, 0);
        drainAndCheck(*p, "playing a harmonic mid-release stops rub");
    }
    {
        auto p = setup();
        p->noteOn(0, 45, 100, 0);
        render(*p, 0.03);
        p->noteOff(0, 45);
        render(*p, 0.002);
        p->noteOn(0, 34, 1); // Damp
        drainAndCheck(*p, "damping mid-release stops rub");
    }
    {
        auto p = makePerformer();
        auto c = p->controls();
        c.releaseNoise = 0.0;
        p->setControls(c);
        p->noteOn(0, 45, 100, 0);
        render(*p, 0.04);
        p->noteOn(0, 27, 1); // Slide
        p->noteOn(0, 50, 100);
        render(*p, 0.02);
        p->allNotesOff();
        drainAndCheck(*p, "allNotesOff mid-slide with releaseNoise=0 stops rub");
    }
}

void testOpenPullOffAndBentLegato()
{
    {
        auto p = makePerformer();
        auto c = p->controls();
        c.fingerBendWheel = true;
        p->setControls(c);
        p->noteOn(0, 26, 1); // Hammer-on / Pull-off
        p->noteOn(0, 45, 100, 0);
        render(*p, 0.05);
        p->noteOn(0, 40, 100); // Pull off to open E2
        render(*p, 0.05);
        p->channelPressure(1.0);
        p->pitchBend(0, 1.0);
        render(*p, 0.12);
        check(p->stringFret(0) == 0 && p->engine().bridge().bendRatio(0) == 1.0,
              "pull-off to an open string clears fretted state and ignores vibrato/wheel bend");
    }
    {
        auto p = makePerformer();
        auto c = p->controls();
        c.fingerBendWheel = true;
        p->setControls(c);
        p->noteOn(0, 45, 100, 0);
        render(*p, 0.05);
        p->pitchBend(0, 1.0);
        render(*p, 0.12);
        p->noteOff(0, 45);
        render(*p, 0.01);
        p->noteOn(0, 26, 1);
        p->pitchBend(0, 0.0);
        p->noteOn(0, 47, 100);
        render(*p, 0.06);
        check(p->engine().bridge().bendRatio(0) == 1.0,
              "legato onto a previously bent released string resets stale bend");
    }
    {
        auto p = makePerformer();
        auto c = p->controls();
        c.releaseNoise = 0.0;
        p->setControls(c);
        p->noteOn(0, 45, 100, 0);
        render(*p, 0.04);
        p->noteOn(0, 27, 1); // Slide down to open E2
        p->noteOn(0, 40, 100);
        render(*p, 0.30);
        p->channelPressure(1.0);
        render(*p, 0.08);
        check(p->stringFret(0) == 0 && p->engine().bridge().bendRatio(0) == 1.0,
              "sliding down to an open string leaves it unfretted");
    }

    // On the way down, the finger clears the first fret before its
    // travel ends. Look at that first open pitch, both for a ringing
    // string with vibrato and a picked slide with the finger wheel held.
    for (bool picked : {false, true})
    {
        auto p = makePerformer();
        auto c = p->controls();
        c.fingerBendWheel = true;
        c.articulationTiming = 1.0;
        p->setControls(c);
        p->noteOn(0, 27, 100);
        p->noteOn(0, 67, 96, 5);
        render(*p, 0.2);
        if (picked)
        {
            p->noteOff(0, 67);
            render(*p, 0.08);
            p->pitchBend(0, 1.0);
        }
        else
            p->channelPressure(1.0);
        p->noteOn(0, 64, 96, 5);
        bool bent = false;
        std::array<float, StratEngine::controlPeriod> out {};
        for (int i = 0; i < 480; ++i)
        {
            p->render(out.data(), StratEngine::controlPeriod);
            if (p->stringFret(5) == 0)
                break;
            bent = bent || p->engine().bridge().bendRatio(5) > 1.001;
        }
        check(bent && p->stringFret(5) == 0 && p->engine().bridge().bendRatio(5) == 1.0
                  && std::abs(p->engine().fundamentalHz(5) - tunedHz(5)) < 0.01,
              "the first open pitch of a descending slide is free of finger bend and vibrato");
    }
}

void testConnectedLookaheadFretNoise()
{
    const auto runPhrase = [](double relNoise, double playNoise, int block) {
        auto p = makePerformer();
        auto c = p->controls();
        c.lookahead = true;
        c.releaseNoise = relNoise;
        c.playerNoise = playNoise;
        p->setControls(c);
        std::vector<float> out;
        auto append = [&](const std::vector<float>& chunk) {
            out.insert(out.end(), chunk.begin(), chunk.end());
        };
        p->noteOn(0, 12, 1); // solo E2 string
        p->noteOn(0, 45, 95);
        append(render(*p, 0.10, block));
        p->noteOff(0, 45);
        append(render(*p, 0.025, block)); // 25 ms gap < 35 ms pressSeconds
        p->noteOn(0, 48, 95);
        append(render(*p, 0.10, block));
        return out;
    };
    const auto a = runPhrase(0.0, 0.0, 128);
    const auto b = runPhrase(1.0, 1.0, 128);
    const auto b2 = runPhrase(1.0, 1.0, 257);
    double diff = 0.0;
    for (size_t i = 0; i < a.size(); ++i)
    {
        check(std::isfinite(b[i]), "connected lookahead phrase stays finite");
        const double d = b[i] - a[i];
        diff += d * d;
    }
    check(diff > 1e-6 && b == b2,
          "tight lookahead transition budgets shift/press noise deterministically across blocks");
}

void testPickEdgeCases()
{
    for (const bool up : {false, true})
        for (const bool useFingers : {false, true})
            for (const int note : {StratPerformer::highestNote})
            {
                auto p = makePerformer();
                auto c = p->controls();
                c.pickMetres = 0.250;
                p->setControls(c);
                p->noteOn(0, up ? 32 : 31, 1);
                if (useFingers)
                    p->noteOn(0, 35, 1);
                p->noteOn(0, note, 100);
                const auto x = render(*p, 0.45);
                float peak = 0.0f;
                bool ok = true;
                for (const float v : x)
                {
                    if (!std::isfinite(v))
                        ok = false;
                    peak = std::max(peak, std::abs(v));
                }
                const double wanted = 440.0 * std::pow(2.0, (note - 69) / 12.0);
                const double cents = centsFrom(x, rate, wanted);
                check(ok && peak > 0.01f && std::abs(cents) < 25.0,
                      "the highest fret stays in tune across stroke and finger modes");
            }

    const auto playOpen = [](double gauge, bool useFingers) {
        auto p = makePerformer();
        auto c = p->controls();
        c.pick = gauge;
        p->setControls(c);
        if (useFingers)
            p->noteOn(0, 35, 1);
        p->noteOn(0, 40, 110, 0);
        return render(*p, 0.08);
    };
    const auto thin = playOpen(0.0, false);
    const auto heavy = playOpen(1.0, false);
    const auto fing = playOpen(1.0, true);
    double thinHeavyDiff = 0.0, pickFingerDiff = 0.0;
    for (size_t i = 0; i < thin.size(); ++i)
    {
        thinHeavyDiff += (thin[i] - heavy[i]) * (thin[i] - heavy[i]);
        pickFingerDiff += (heavy[i] - fing[i]) * (heavy[i] - fing[i]);
    }
    check(thinHeavyDiff > 1e-4 && pickFingerDiff > 1e-4,
          "pick gauge and fingers mode shape the attack distinctly");
}

void testAllControlsAndKeyswitchesHaveSoundImpact()
{
    const auto rmsDiff = [](const std::vector<float>& a, const std::vector<float>& b) {
        const size_t n = std::min(a.size(), b.size());
        double s = 0.0;
        for (size_t i = 0; i < n; ++i)
        {
            const double d = static_cast<double>(a[i]) - static_cast<double>(b[i]);
            s += d * d;
        }
        return std::sqrt(s / static_cast<double>(n));
    };
    const auto renderControls = [](const electry::StratControls& c, bool chord = false,
                                   bool bend = false) {
        auto p = makePerformer();
        p->setControls(c);
        p->noteOn(0, 45, 100);
        if (chord)
        {
            p->noteOn(0, 52, 100);
            p->noteOn(0, 57, 100);
            p->noteOn(0, 64, 100);
        }
        auto x = render(*p, 0.06);
        if (bend)
            p->pitchBend(0, 0.8);
        p->noteOff(0, 45);
        const auto tail = render(*p, 0.08);
        x.insert(x.end(), tail.begin(), tail.end());
        return x;
    };

    const electry::StratControls base;
    check(rmsDiff(renderControls(base),
                  renderControls([&] { auto c = base; c.circuit.position = electry::StratCircuit::Position::bridge; return c; }()))
              > 1e-3,
          "pickup switch position has audible impact");
    check(rmsDiff(renderControls(base),
                  renderControls([&] { auto c = base; c.circuit.volume = 0.3; return c; }()))
              > 1e-3,
          "circuit volume has audible impact");
    check(rmsDiff(renderControls(base),
                  renderControls([&] { auto c = base; c.circuit.toneNeck = 0.0; return c; }()))
              > 1e-3,
          "neck tone knob has audible impact");
    {
        auto midBase = base;
        midBase.circuit.position = electry::StratCircuit::Position::middle;
        auto midToned = midBase;
        midToned.circuit.toneMiddle = 0.0;
        check(rmsDiff(renderControls(midBase), renderControls(midToned)) > 1e-3,
              "middle tone knob has audible impact");
    }
    check(rmsDiff(renderControls(base),
                  renderControls([&] { auto c = base; c.pickMetres = 0.22; return c; }()))
              > 1e-3,
          "pick position has audible impact");
    check(rmsDiff(renderControls(base),
                  renderControls([&] { auto c = base; c.pick = 0.0; return c; }()))
              > 1e-4,
          "pick gauge has audible impact");
    check(rmsDiff(renderControls(base, true),
                  renderControls([&] { auto c = base; c.strumSeconds = 0.025; return c; }(), true))
              > 1e-3,
          "strum speed has audible impact");
    check(rmsDiff(renderControls(base),
                  renderControls([&] { auto c = base; c.releaseNoise = 1.0; return c; }()))
              > 1e-4,
          "release noise has audible impact");
    check(rmsDiff(renderControls(base),
                  renderControls([&] { auto c = base; c.playerNoise = 1.0; return c; }()))
              > 1e-4,
          "player noise has audible impact");
    check(rmsDiff(renderControls(base),
                  renderControls([&] { auto c = base; c.amp.on = true; c.amp.cabinetOn = true; return c; }()))
              > 1e-3,
          "the amp has audible impact");
    check(rmsDiff(renderControls(base),
                  renderControls([&] { auto c = base; c.outputDecibels = -6.0; return c; }()))
              > 1e-3,
          "output gain has audible impact");
    check(rmsDiff(renderControls(base, false, true),
                  renderControls([&] { auto c = base; c.fingerBendWheel = true; return c; }(),
                                 false, true))
              > 1e-3,
          "fingerBendWheel has audible impact");
    check(rmsDiff(renderControls(base),
                  renderControls([&] { auto c = base; c.lookahead = true; return c; }()))
              > 1e-3,
          "lookahead switch shifts event timing cleanly");

    // Performance controllers and Master Tune
    {
        auto p0 = makePerformer(), p1 = makePerformer();
        p0->noteOn(0, 45, 100);
        p1->noteOn(0, 45, 100);
        p1->pitchBend(0, -1.0);
        check(rmsDiff(render(*p0, 0.15), render(*p1, 0.15)) > 1e-3, "pitch bend arm has audible impact");
    }
    {
        auto p0 = makePerformer(), p1 = makePerformer();
        p0->noteOn(0, 45, 100);
        p1->setMasterTune(40.0);
        p1->noteOn(0, 45, 100);
        check(rmsDiff(render(*p0, 0.12), render(*p1, 0.12)) > 1e-3, "master tune has audible impact");
    }
    {
        auto p0 = makePerformer(), p1 = makePerformer();
        p0->noteOn(0, 45, 100);
        p1->noteOn(0, 45, 100);
        p1->modWheel(0.9);
        check(rmsDiff(render(*p0, 0.15), render(*p1, 0.15)) > 1e-3, "mod wheel palm mute has audible impact");
    }
    {
        auto p0 = makePerformer(), p1 = makePerformer();
        p0->noteOn(0, 47, 100);
        p1->noteOn(0, 47, 100);
        p1->channelPressure(1.0);
        check(rmsDiff(render(*p0, 0.25), render(*p1, 0.25)) > 1e-3, "channel pressure vibrato has audible impact");
    }
    {
        auto p0 = makePerformer(), p1 = makePerformer();
        p0->noteOn(0, 45, 100);
        p1->sustain(true);
        p1->noteOn(0, 45, 100);
        render(*p0, 0.04);
        render(*p1, 0.04);
        p0->noteOff(0, 45);
        p1->noteOff(0, 45);
        check(rmsDiff(render(*p0, 0.15), render(*p1, 0.15)) > 1e-3, "sustain pedal has audible impact");
    }

    // All 21 keyswitch notes (12..17 solos, 24..38 articulations/strokes/damp/fingers)
    const auto ksRef = [] {
        auto p = makePerformer();
        p->noteOn(0, 24, 1); // Sustain
        p->noteOn(0, 31, 1); // Downstroke
        p->noteOn(0, 48, 100);
        auto a = render(*p, 0.05);
        p->noteOn(0, 52, 100);
        auto b = render(*p, 0.30);
        a.insert(a.end(), b.begin(), b.end());
        return a;
    }();
    {
        auto p = makePerformer();
        p->noteOn(0, 25, 1); // Mute first
        p->noteOn(0, 24, 1); // Sustain restores ordinary notes
        p->noteOn(0, 32, 1); // Upstroke first
        p->noteOn(0, 31, 1); // Downstroke restores downstrokes
        p->noteOn(0, 48, 100);
        auto a = render(*p, 0.05);
        p->noteOn(0, 52, 100);
        auto b = render(*p, 0.30);
        a.insert(a.end(), b.begin(), b.end());
        check(a == ksRef, "Sustain and Downstroke keyswitches restore normal downstrokes");
    }
    for (int key = 25; key <= 38; ++key)
    {
        if (key == 31)
            continue;
        auto p = makePerformer();
        if (key == 32 || key == 33 || key == 35)
        {
            p->noteOn(0, key, 1);
            p->noteOn(0, 48, 100);
            auto a = render(*p, 0.05);
            p->noteOn(0, 52, 100);
            auto b = render(*p, 0.30);
            a.insert(a.end(), b.begin(), b.end());
            check(rmsDiff(ksRef, a) > 1e-4, "stroke/finger keyswitch impacts audio");
        }
        else if (key == 34)
        {
            p->noteOn(0, 48, 100);
            auto a = render(*p, 0.05);
            p->noteOn(0, 34, 1);
            auto b = render(*p, 0.30);
            a.insert(a.end(), b.begin(), b.end());
            check(rmsDiff(ksRef, a) > 1e-3, "damp keyswitch stops ringing sound");
        }
        else
        {
            p->noteOn(0, 31, 1);
            p->noteOn(0, 48, 100);
            auto a = render(*p, 0.05);
            p->noteOn(0, key, 1);
            p->noteOn(0, 52, 100);
            auto b = render(*p, 0.30);
            a.insert(a.end(), b.begin(), b.end());
            check(rmsDiff(ksRef, a) > 1e-4, "articulation/gesture keyswitch impacts audio");
        }
    }
    for (int s = 0; s < 6; ++s)
    {
        auto p = makePerformer();
        p->noteOn(0, 12 + s, 1);
        p->noteOn(0, openNote[s] + 5, 100);
        render(*p, 0.02);
        check((p->soloStrings() & (1u << s)) != 0 && p->stringNote(s) == openNote[s] + 5,
              "every solo key C0..F0 routes notes onto its soloed string");
    }
}

double peakCentsFrom(const std::vector<float>& x, double fs, double startSeconds,
                     double lengthSeconds, double expectedHz)
{
    const size_t start = static_cast<size_t>(startSeconds * fs);
    const size_t length = static_cast<size_t>(lengthSeconds * fs);
    if (start + length > x.size() || length < 2)
        return 0.0;
    const auto mag = [&](double f) {
        std::complex<double> sum = 0.0;
        const std::complex<double> step = std::polar(1.0, -2.0 * pi * f / fs);
        std::complex<double> phasor = 1.0;
        for (size_t i = 0; i < length; ++i)
        {
            const double window = 0.5
                - 0.5 * std::cos(2.0 * pi * static_cast<double>(i) / static_cast<double>(length - 1));
            sum += static_cast<double>(x[start + i]) * window * phasor;
            phasor *= step;
        }
        return std::norm(sum);
    };
    const double lo = -180.0, hi = 180.0;
    constexpr int grid = 36;
    const double gridStep = (hi - lo) / grid;
    double bestC = 0.0, bestMag = -1.0;
    for (int k = 0; k <= grid; ++k)
    {
        const double c = lo + k * gridStep;
        const double m = mag(expectedHz * std::pow(2.0, c / 1200.0));
        if (m > bestMag)
        {
            bestMag = m;
            bestC = c;
        }
    }
    double a = bestC - gridStep, b = bestC + gridStep;
    constexpr double golden = 0.6180339887498949;
    double x1 = b - golden * (b - a), x2 = a + golden * (b - a);
    double m1 = mag(expectedHz * std::pow(2.0, x1 / 1200.0));
    double m2 = mag(expectedHz * std::pow(2.0, x2 / 1200.0));
    for (int it = 0; it < 24; ++it)
    {
        if (m1 > m2)
        {
            b = x2; x2 = x1; m2 = m1;
            x1 = b - golden * (b - a);
            m1 = mag(expectedHz * std::pow(2.0, x1 / 1200.0));
        }
        else
        {
            a = x1; x1 = x2; m1 = m2;
            x2 = a + golden * (b - a);
            m2 = mag(expectedHz * std::pow(2.0, x2 / 1200.0));
        }
    }
    return 0.5 * (a + b);
}

// Release a slide partway through and start the next one in the same
// frame. The finger has crossed onto the final fret, but is still moving.
// There is no later fret crossing to correct a fractional speaking length.
void testInterruptedSlideTuning()
{
    for (bool lookahead : {false, true})
    {
        auto p = makePerformer();
        auto c = p->controls();
        c.lookahead = lookahead;
        c.playerNoise = 0.3;
        p->setControls(c);
        constexpr int s = 4; // B string
        p->noteOn(0, 27, 1); // Slide
        p->noteOn(0, 62, 77, s);
        render(*p, 0.15);
        p->noteOff(0, 62);
        p->noteOn(0, 67, 77, s);
        render(*p, 0.08);
        p->noteOff(0, 67);
        p->noteOn(0, 64, 77, s);
        const auto audio = render(*p, 0.65, 64);
        const double target = 440.0 * std::pow(2.0, -5.0 / 12.0);
        const double cents = peakCentsFrom(audio, rate, 0.16, 0.45, target);
        check(p->stringNote(s) == 64 && p->stringFret(s) == 5 && std::abs(cents) < 2.5,
              "an interrupted slide sounds the fret shown on the board, with or without lookahead");
    }
}

// Different fingerings of the same key have different speaking lengths,
// tension and coupling to the neck. Test actual sound on the requested
// string after the attack, including notes the automatic player assigns
// elsewhere.
void testEveryFingering()
{
    auto p = makePerformer();
    double worst = 0.0;
    for (int s = 0; s < StratEngine::stringCount; ++s)
        for (int fret = 0; fret <= StratPerformer::frets; ++fret)
        {
            const int key = openNote[s] + fret;
            p->reset();
            p->noteOn(0, key, 77, s);
            const auto y = render(*p, 0.85);
            const double target = 440.0 * std::exp2((key - 69) / 12.0);
            const double error = peakCentsFrom(y, rate, 0.35, 0.45, target);
            if (!(std::abs(error) <= 1.0))
                std::printf("string %d fret %d MIDI %d: %+.4f cents\n", s, fret, key, error);
            check(p->stringNote(s) == key && std::abs(error) <= 1.0,
                  "every string and fret plays within one cent of equal temperament");
            worst = std::max(worst, std::abs(error));
        }
    std::printf("every fingering at velocity 77: %.3f cents worst\n", worst);
}

void testMutedPlainStrings()
{
    using Circuit = electry::StratCircuit;
    double worst = 0.0;
    for (double fs : {44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0})
    {
        auto p = std::make_unique<StratPerformer>();
        p->prepare(fs, StratEngine::TeleBridge::floating);
        for (auto model : {Circuit::Guitar::strat, Circuit::Guitar::tele})
        {
            auto c = p->controls();
            c.circuit.guitar = model;
            c.circuit.position = Circuit::Position::bridge;
            p->setControls(c);
            for (double pressure : {0.50, 0.90, 1.0})
                for (int s = 3; s < StratEngine::stringCount; ++s)
                {
                    p->reset();
                    p->modWheel(pressure);
                    p->noteOn(0, 69, 77, s);
                    std::vector<float> y(static_cast<size_t>(0.10 * fs));
                    p->render(y.data(), static_cast<int>(y.size()));
                    const double err = peakCentsFrom(y, fs, 0.008, 0.080, 440.0);
                    if (!(std::abs(err) <= 1.0))
                        std::printf("muted A4 on string %d at %.0f Hz, wheel %.2f: %+.4f cents\n",
                                    s, fs, pressure, err);
                    check(p->stringNote(s) == 69 && std::abs(err) <= 1.0,
                          "the muted A4 is in tune on every plain string at the bridge pickup");
                    worst = std::max(worst, std::abs(err));
                }
        }
    }
    std::printf("muted A4 at the bridge: %.3f cents worst\n", worst);
}

void testAllTonesTuned()
{
    auto p = makePerformer();
    double worstKey = 0.0;
    for (int note = StratPerformer::lowestNote; note <= StratPerformer::highestNote; ++note)
    {
        p->reset();
        p->noteOn(0, note, 77);
        const auto y = render(*p, 0.85);
        const double target = 440.0 * std::pow(2.0, (note - 69) / 12.0);
        const double err = std::abs(peakCentsFrom(y, rate, 0.35, 0.45, target));
        worstKey = std::max(worstKey, err);
    }
    std::printf("all Strat keys (40..85) at ordinary velocity: %.2f cents worst\n", worstKey);
    check(worstKey <= 1.0, "every Strat key is accurately tuned");

    auto tele = makePerformer();
    auto tc = tele->controls();
    tc.circuit.guitar = electry::StratCircuit::Guitar::tele;
    tele->setControls(tc);
    double worstTele = 0.0;
    for (int note : {40, 45, 50, 55, 59, 64, 76, 85})
    {
        tele->reset();
        tele->noteOn(0, note, 77);
        const auto y = render(*tele, 0.85);
        const double target = 440.0 * std::pow(2.0, (note - 69) / 12.0);
        const double err = std::abs(peakCentsFrom(y, rate, 0.35, 0.45, target));
        worstTele = std::max(worstTele, err);
    }
    std::printf("Telecaster sweep: %.2f cents worst\n", worstTele);
    check(worstTele <= 1.0, "Telecaster notes are accurately tuned");

    // Check the sounding pitch, including the open fifth partial when
    // requested by tablature. Its nearest tempered note can also be
    // reached with an octave harmonic on a stopped string.
    constexpr int harmonic = StratPerformer::firstArticulationKey
        + static_cast<int>(StratPerformer::Articulation::harmonic);
    const auto targetHz = [](int key) { return 440.0 * std::exp2((key - 69) / 12.0); };
    double worstHarm = 0.0;
    for (int note = StratPerformer::lowestNote; note <= StratPerformer::highestHarmonic; ++note)
    {
        p->reset();
        p->noteOn(0, harmonic, 100);
        p->noteOn(0, note, 77);
        const auto y = render(*p, 0.70);
        const double err = peakCentsFrom(y, rate, 0.22, 0.40, targetHz(note));
        check(std::abs(err) <= 1.0, "automatic harmonic selection stays within one cent");
        worstHarm = std::max(worstHarm, std::abs(err));
    }

    double worstPalm = 0.0;
    for (int s = 0; s < StratEngine::stringCount; ++s)
        for (int fret = 0; fret <= StratPerformer::frets; ++fret)
        {
            const int key = openNote[s] + fret;
            if (fret >= 0 && key + 12 <= StratPerformer::highestHarmonic)
            {
                p->reset();
                p->noteOn(0, harmonic, 100);
                p->noteOn(0, key + 12, 77, s);
                const auto y = render(*p, 0.70);
                const double err = peakCentsFrom(y, rate, 0.22, 0.40, targetHz(key + 12));
                if (!(std::abs(err) <= 1.0))
                    std::printf("harmonic string %d MIDI %d: %+.4f cents\n", s, key + 12, err);
                check(p->stringNote(s) == key + 12 && std::abs(err) <= 1.0,
                      "each tabbed harmonic sounds within one cent on its own string");
                worstHarm = std::max(worstHarm, std::abs(err));
            }

            p->reset();
            p->noteOn(0, StratPerformer::firstArticulationKey, 100);
            p->modWheel(1.0);
            p->noteOn(0, key, 77, s);
            const double length = 0.080;
            const auto y = render(*p, 0.010 + length);
            const double err = peakCentsFrom(y, rate, 0.008, length, targetHz(key));
            if (!(std::abs(err) <= 1.0))
                std::printf("full palm string %d fret %d: %+.4f cents\n", s, fret, err);
            check(p->stringNote(s) == key && std::abs(err) <= 1.0,
                  "the full palm stays within one cent on every string and fret");
            worstPalm = std::max(worstPalm, std::abs(err));
        }
    std::printf("all strings: harmonics %.3f cents, full palm %.3f cents worst\n", worstHarm, worstPalm);

    // Sweeping the mod wheel on ringing notes keeps pitch steady without clicks.
    for (int note : {55, 64})
    {
        p->reset();
        p->noteOn(0, 24, 100);
        p->noteOn(0, note, 77);
        std::vector<float> out(48000);
        double maxDiff = 0.0;
        for (int b = 0; b < 48000 / 64; ++b)
        {
            const double t = b * 64.0 / rate;
            double mw = 0.0;
            if (t >= 0.15 && t < 0.35)
                mw = (t - 0.15) / 0.20;
            else if (t >= 0.35 && t < 0.50)
                mw = 1.0;
            else if (t >= 0.50 && t < 0.70)
                mw = 1.0 - (t - 0.50) / 0.20;
            p->modWheel(mw);
            p->render(out.data() + b * 64, 64);
        }
        for (size_t i = 4800; i + 1 < out.size(); ++i)
            maxDiff = std::max<double>(maxDiff, std::abs(out[i + 1] - out[i]));
        const double target = 440.0 * std::pow(2.0, (note - 69) / 12.0);
        check(std::abs(peakCentsFrom(out, rate, 0.05, 0.10, target)) < 4.0
                  && std::abs(peakCentsFrom(out, rate, 0.25, 0.10, target)) < 4.0
                  && std::abs(peakCentsFrom(out, rate, 0.35, 0.08, target)) < 4.0
                  && maxDiff < 0.2,
              "live mod wheel palm-mute sweep keeps ringing notes in tune and click-free");
    }
}

void testPerformerStateFixes()
{
    // Releasing or damping an extended low key (< E2) returns string 0 to open E2.
    {
        auto p = makePerformer();
        p->noteOn(0, 21, 77);
        render(*p, 0.1);
        p->noteOff(0, 21);
        render(*p, 0.1);
        check(std::abs(p->engine().fundamentalHz(0) - tunedHz(0)) < 1.0,
              "releasing an extended low key restores open string 0 tuning");

        p->reset();
        p->noteOn(0, 21, 77);
        render(*p, 0.1);
        p->noteOn(0, 34, 100); // Damp key
        render(*p, 0.01);
        check(std::abs(p->engine().fundamentalHz(0) - tunedHz(0)) < 1.0,
              "damping an extended low key restores open string 0 tuning");
    }

    // A single continuation in the chord's grace window takes over its
    // string. It survives the old letGo and stops at its own key-up.
    for (int key : {26, 27})
    {
        auto p = makePerformer();
        p->noteOn(0, 40, 77);
        p->noteOn(0, 47, 77);
        p->noteOn(0, 52, 77);
        render(*p, 0.3);
        p->noteOff(0, 40);
        p->noteOff(0, 47);
        p->noteOff(0, 52);
        render(*p, 0.05);
        p->noteOn(0, key, 100);
        p->noteOn(0, 54, 77);
        const auto line = render(*p, 0.2);
        check(p->stringNote(2) == 54, "legato inside a chord grace window cancels pending letGo");
        p->noteOff(0, 54);
        const auto tail = render(*p, 0.1);
        check(p->stringNote(2) == -1 && energy(tail, 0.06, 0.04) < 0.01 * energy(line, 0.16, 0.04),
              "a single hammer-on or slide inherits no strum grace from the previous chord");
    }

    // Pending leaveString from a prior release must not un-fret a queued chord string.
    {
        auto p = makePerformer();
        auto c = p->controls();
        c.strumSeconds = 0.030;
        p->setControls(c);
        p->noteOn(0, 43, 77); // fret 3 on string 0
        render(*p, 0.1);
        p->noteOff(0, 43);
        render(*p, 0.002);
        p->noteOn(0, 32, 100); // Upstroke: string 0 is struck last (+150 ms)
        for (int n : {43, 47, 52, 56, 59, 64})
            p->noteOn(0, n, 77);
        render(*p, 0.04); // past leaveString (~15 ms), before string 0 strike (150 ms)
        check(p->engine().fundamentalHz(0) > 95.0,
              "a pending leaveString does not un-fret a newly assigned slow-strum string");
    }
}

void testArticulationAndPickBalance()
{
    // 1. Chained and late legato (including half-step fret 12->13->12 on the high E)
    // retains clear fundamental sustain relative to a picked reference note.
    {
        const auto pickEnergy = [](int s, int note) {
            auto p = makePerformer();
            p->noteOn(0, note, 95, s);
            const auto y = render(*p, 0.30);
            return energy(y, 0.02, 0.25);
        };
        struct Case { int s, fromNote, toNote; };
        for (const Case c : {Case{1, 50, 52}, Case{3, 60, 62}, Case{5, 76, 77}})
        {
            const double refE = pickEnergy(c.s, c.toNote);
            auto p = makePerformer();
            p->noteOn(0, c.fromNote, 30, c.s);
            render(*p, 1.50);
            p->noteOn(0, 26, 110); // Legato
            p->noteOn(0, c.toNote, 95, c.s);
            p->noteOff(0, c.fromNote);
            const auto ho = render(*p, 0.30);
            p->noteOn(0, c.fromNote, 95, c.s);
            p->noteOff(0, c.toNote);
            const auto po = render(*p, 0.30);
            const double hoDb = 10.0 * std::log10(energy(ho, 0.02, 0.25) / refE);
            const double poDb = 10.0 * std::log10(energy(po, 0.02, 0.25) / refE);
            std::printf("legato string %d %d->%d: HO %+.1f dB, PO %+.1f dB vs picked\n", c.s,
                        c.fromNote, c.toNote, hoDb, poDb);
            check(hoDb > -11.0 && poDb > -11.0,
                  "late hammer-on and half-step pull-off remain clearly audible vs picked reference");
        }
    }

    // 2. Picked attacks (funk chords, dead scratches, palm-muted chugs) carry a stronger
    // upper-band transient over a quiescent/fingered attack.
    {
        const auto hiEnergy = [](int ks, double wheel, std::initializer_list<int> notes) {
            auto p = makePerformer();
            auto c = p->controls();
            c.circuit.position = electry::StratCircuit::Position::bridgeMiddle;
            c.pick = 0.65;
            p->setControls(c);
            p->modWheel(wheel);
            p->noteOn(0, ks, 110);
            for (int n : notes)
                p->noteOn(0, n, 96);
            const auto y = render(*p, 0.025);
            double bandSum = 0.0;
            // 3.12.0 shifted pick shaping (`pickHpPole` 3.8->5.0 kHz, `pickTopCap` 9.0->9.5 kHz)
            // into the 4-10 kHz attack band; keep the 20 ms attack window undiluted.
            for (int f = 4000; f <= 10000; f += 250)
                bandSum += std::pow(10.0, level(y, 0.0, 0.020, static_cast<double>(f)) / 10.0);
            return 10.0 * std::log10(bandSum);
        };
        const double funkPicked = hiEnergy(24, 0.0, {57, 62, 66, 69});
        const double funkFingers = hiEnergy(35, 0.0, {57, 62, 66, 69});
        const double deadPicked = hiEnergy(25, 0.0, {57, 62, 66, 69});
        const double palmPicked = hiEnergy(24, 0.85, {45, 52});
        const double palmFingers = hiEnergy(35, 0.85, {45, 52});
        std::printf("pick attack 4-10 kHz: funk %+.1f vs fingers %+.1f, dead %.1f, palm %+.1f vs fingers %+.1f\n",
                    funkPicked, funkFingers, deadPicked, palmPicked, palmFingers);
        check(funkPicked > funkFingers + 2.0 && palmPicked > palmFingers + 3.0 && deadPicked > funkPicked - 10.0,
              "picked funk chords, dead scratches and palm mutes carry clear plectrum bite");
    }

    // 3. Natural harmonics and pinch harmonics stay audibly balanced across Neck & Bridge.
    {
        const auto relHarm = [](electry::StratCircuit::Position pos, int ks, int note, int s) {
            auto make = [pos]() {
                auto p = makePerformer();
                auto c = p->controls();
                c.circuit.position = pos;
                c.pickMetres = 0.085;
                c.pick = 0.70;
                p->setControls(c);
                return p;
            };
            auto pn = make(), ph = make();
            pn->noteOn(0, 24, 110);
            pn->noteOn(0, note, 105, s);
            ph->noteOn(0, ks, 110);
            ph->noteOn(0, note, 105, s);
            const auto yn = render(*pn, 0.60);
            const auto yh = render(*ph, 0.60);
            return 10.0 * std::log10(energy(yh, 0.02, 0.55) / energy(yn, 0.02, 0.55));
        };
        const double h12 = relHarm(electry::StratCircuit::Position::neck, 28, 76, 5);
        const double h7 = relHarm(electry::StratCircuit::Position::neck, 28, 59, 0);
        const double pNeckG13 = relHarm(electry::StratCircuit::Position::neck, 29, 68, 3);
        const double pBrG13 = relHarm(electry::StratCircuit::Position::bridge, 29, 68, 3);
        const double pBrE13 = relHarm(electry::StratCircuit::Position::bridge, 29, 77, 5);
        std::printf("harmonic/pinch balance: H12 %+.1f, H7 %+.1f, PinchNeck %+.1f, PinchBrG13 %+.1f, PinchBrF5 %+.1f dB\n",
                    h12, h7, pNeckG13, pBrG13, pBrE13);
        check(h12 > -9.0 && h7 > -10.0 && pNeckG13 > -10.0 && pBrG13 > -10.0 && pBrE13 > -10.0,
              "natural and pinch harmonics stay audibly present across Neck and Bridge");
    }
}

void testFrettedReleaseClean()
{
    const auto band2to8k = [](const std::vector<float>& x, int start, int count) {
        double sum = 0.0;
        for (int f = 2000; f <= 8000; f += 500)
        {
            const double w = 2.0 * pi * static_cast<double>(f) / rate;
            double c = 0.0, s = 0.0;
            for (int i = 0; i < count; ++i)
            {
                const double v = static_cast<double>(x[static_cast<size_t>(start + i)]);
                c += v * std::cos(w * i);
                s += v * std::sin(w * i);
            }
            sum += (c * c + s * s) / std::max(1, count * count);
        }
        return 10.0 * std::log10(std::max(sum, 1e-30));
    };

    for (const int note : {41, 45, 52, 57})
    {
        auto p = makePerformer();
        auto c = p->controls();
        c.releaseNoise = 0.0;
        c.lookahead = false;
        p->setControls(c);
        p->noteOn(0, note, 110);
        const auto sustain = render(*p, 0.25);
        const double pre = band2to8k(sustain, static_cast<int>(0.215 * rate), static_cast<int>(0.025 * rate));
        const double preRmsDb = 10.0 * std::log10(std::max(energy(sustain, 0.215, 0.025), 1e-30));

        p->noteOff(0, note);
        const auto rel = render(*p, 0.14);
        double worst = -300.0;
        for (int off = 0; off <= static_cast<int>(0.115 * rate); off += static_cast<int>(0.005 * rate))
            worst = std::max(worst, band2to8k(rel, off, static_cast<int>(0.020 * rate)));

        std::printf("performer fretted release note=%d: pre2-8k %.1f, preRMS %.1f, worst post %.1f dB\n",
                    note, pre, preRmsDb, worst);
        check(worst < preRmsDb - 18.0 && worst < -30.0,
              "releasing a fretted note produces no 2-8 kHz waveguide click");
    }
}

void testHandContinuity()
{
    using Player = StratPerformer;
    // A downward ornament that starts on an open-string pitch needs
    // both notes on the neighbouring string, under the same finger span.
    constexpr int lead = 64, lower = 4;
    for (const int articulation : {2, 3})
        for (const int block : {31, 512})
        {
            auto p = makePerformer();
            auto controls = p->controls();
            controls.lookahead = true;
            p->setControls(controls);
            p->noteOn(0, lead, 96);
            render(*p, 0.028, block);
            p->noteOn(0, Player::firstArticulationKey + articulation, 90);
            render(*p, 0.007, block);
            p->noteOn(0, lead - 2, 90);
            render(*p, 0.028, block);
            check(p->stringNote(lower) == lead && p->stringFret(lower) == 5,
                  "lookahead starts a descending ornament on a stopped unison");
            render(*p, 0.18, block);
            check(p->stringNote(lower) == lead - 2 && p->stringFret(lower) == 3
                      && p->stringNote(lower + 1) != lead,
                  "a descending slide or pull stays on one string");
        }
    for (const int mode : {0, 1, 2, 3, 4})
    {
        auto p = makePerformer();
        auto controls = p->controls();
        controls.lookahead = true;
        p->setControls(controls);
        p->noteOn(0, lead, 96, mode == 0 ? lower + 1 : -1);
        render(*p, 0.025);
        if (mode == 4)
        {
            p->noteOff(0, lead);
            render(*p, 0.005);
        }
        if (mode != 1)
            p->noteOn(0, Player::firstArticulationKey + 2, 90);
        p->noteOn(0, lead - 2, 90);
        if (mode == 2)
            p->noteOn(0, lead + 4, 90);
        if (mode == 3)
            p->noteOff(0, lead - 2);
        render(*p, 0.035);
        check(p->stringNote(lower + 1) == lead,
              "an explicit string, plain second attack, chord, gap or cancelled note keeps the open lead");
    }
    {
        auto p = makePerformer();
        for (int k : {41, 48, 54, 59, 63})
            p->noteOn(0, k, 95);
        render(*p, 0.06);
        // F, C, F#, B, D#: the pinky can stop the top three together.
        check(p->stringFret(0) == 1 && p->stringFret(1) == 3 && p->stringFret(2) == 4
                  && p->stringFret(3) == 4 && p->stringFret(4) == 4,
              "a partial barre above the index replaces a seven-fret reach");
    }
    for (bool skip : {false, true})
    {
        auto p = makePerformer();
        p->noteOn(0, Player::firstStrokeKey + 2, 100);
        p->noteOn(0, 40, 100, 0);
        render(*p, skip ? 0.08 : 0.42);
        p->noteOn(0, skip ? 50 : 45, 100, skip ? 2 : 1);
        render(*p, 0.03);
        check(p->lastStrokeWasUp(), "a skipped string or a long gap breaks an economy sweep");
    }
}

void testBiomechanicalHandAndErgonomics()
{
    // 1. High-position closed continuity & narrow fret-width 5-fret reach at fret 12..16.
    {
        auto p = makePerformer();
        p->noteOn(0, 52 + 12, 90); // G string 12th fret (or D 14th) -> E4 (64) or F#4 (66)
        p->noteOn(0, 66, 95);      // D string 16th or G 11th
        render(*p, 0.05);
        p->noteOff(0, 64);
        p->noteOff(0, 66);
        render(*p, 0.01);
        // After high notes around fret 12, open pitch E4 (64) in closed line stays fretted if anchor >= 5,
        // or verify B minor barre {47, 54, 59, 62, 66} voices {-1, 2, 4, 4, 3, 2}.
        auto q = makePerformer();
        for (int n : {47, 54, 59, 62, 66})
            q->noteOn(0, n, 100);
        render(*q, 0.05);
        std::array<int, 6> bm {};
        for (int s = 0; s < 6; ++s)
            bm[static_cast<size_t>(s)] = q->stringNote(s) >= 0 ? q->stringFret(s) : -1;
        const std::array<int, 6> expectedBm {-1, 2, 4, 4, 3, 2};
        check(bm == expectedBm, "biomechanical barre solver voices B minor as {-1,2,4,4,3,2}");

        // Closed-position solo run: anchor moved up to fret 12 prefers closed G=64 on B/G over open string 5.
        auto r = makePerformer();
        r->noteOn(0, 76, 95); // E5 on string 5 fret 12 -> moves hand anchor to 12
        render(*r, 0.05);
        r->noteOff(0, 76);
        render(*r, 0.01);
        r->noteOn(0, 64, 95); // E4 -> with hand at 12, stays closed instead of open high E
        render(*r, 0.05);
        int playedOn = -1, playedFret = -1;
        for (int s = 0; s < 6; ++s)
            if (r->stringNote(s) == 64)
            {
                playedOn = s;
                playedFret = r->stringFret(s);
            }
        check(playedOn >= 0 && playedFret > 0, "high-neck line stays on fretted strings instead of jumping to open");
    }

    // 2. Fret-width-aware stretch cost (low frets vs high frets) and shift distance/speed cost.
    {
        // High-neck 5-fret span (frets 12..17) is physically compact (~81 mm < 105 mm) and stays playable.
        auto hi = makePerformer();
        for (int n : {62, 67, 71, 81})
            hi->noteOn(0, n, 100);
        render(*hi, 0.05);
        check(hi->stringNote(2) == 62 && hi->stringFret(2) == 12
                  && hi->stringNote(5) == 81 && hi->stringFret(5) == 17,
              "high-position 5-fret reach {12..17} is physically compact");

        // Low-position wide stretch: holding F2 (fret 1 on E2) avoids stretching to A2 fret 5 (~128 mm)
        // when open D3 (fret 0) sits ergonomically under the hand.
        auto lo = makePerformer();
        lo->noteOn(0, 41, 100); // E2 fret 1
        render(*lo, 0.05);
        lo->noteOn(0, 50, 100); // D3
        render(*lo, 0.05);
        check(lo->stringNote(2) == 50 && lo->stringFret(2) == 0,
              "low-position solver avoids wide 1->5 physical fret stretch");

        // Shift distance/speed cost: a rapid follow-up note after E5 (fret 12) keeps A4 (69)
        // near the hand's upper-neck position (frets 10..14) instead of jumping down to E4 fret 5.
        auto sh = makePerformer();
        sh->noteOn(0, 76, 95); // E4 fret 12 -> anchor at 12
        render(*sh, 0.03);
        sh->noteOff(0, 76);
        render(*sh, 0.02);
        sh->noteOn(0, 69, 95); // A4 -> G3 f14 or B3 f10, never E4 f5
        render(*sh, 0.05);
        int fretA4 = -1;
        for (int s = 0; s < 6; ++s)
            if (sh->stringNote(s) == 69)
                fretA4 = sh->stringFret(s);
        check(fretA4 >= 9, "rapid note after fret 12 stays in ergonomic neighborhood (no 7-fret jump)");
    }

    // 3. Alternate & economy picking on single-note lines and chords.
    {
        auto ek = makePerformer();
        // Same-string repetitions strictly alternate down -> up -> down.
        ek->noteOn(0, 40, 100, 0);
        render(*ek, 0.06);
        check(!ek->lastStrokeWasUp(), "first stroke on E2 is a downstroke");
        ek->noteOn(0, 40, 100, 0);
        render(*ek, 0.06);
        check(ek->lastStrokeWasUp(), "same-string repetition alternates to upstroke");
        ek->noteOn(0, 40, 100, 0);
        render(*ek, 0.06);
        check(!ek->lastStrokeWasUp(), "same-string repetition alternates back to downstroke");

        // Ascending string crossings after a downstroke sweep with economy downstrokes.
        for (const auto [s, note] : std::array<std::pair<int, int>, 3> {{{1, 45}, {2, 50}, {3, 55}}})
        {
            ek->noteOn(0, note, 100, s);
            render(*ek, 0.06);
            check(!ek->lastStrokeWasUp(), "ascending string crossing continues with economy downstroke");
        }

        // Descending crossing after a downstroke flips to upstroke (outside picking),
        // then subsequent descending string crossings sweep with economy upstrokes.
        ek->noteOn(0, 50, 100, 2); // G3 -> D3 after downstroke -> alternates to upstroke
        render(*ek, 0.06);
        check(ek->lastStrokeWasUp(), "descending crossing after downstroke alternates to upstroke");
        for (const auto [s, note] : std::array<std::pair<int, int>, 2> {{{1, 45}, {0, 40}}})
        {
            ek->noteOn(0, note, 100, s);
            render(*ek, 0.06);
            check(ek->lastStrokeWasUp(), "descending string crossing continues with economy upstroke");
        }
    }

    // 4. Open-string release while left hand is up the neck still mutes cleanly via picking hand.
    {
        auto p = makePerformer();
        p->noteOn(0, 76, 95); // sets anchor to fret 12
        render(*p, 0.05);
        p->noteOff(0, 76);
        render(*p, 0.02);
        p->noteOn(0, 40, 100, 0); // explicit open E2
        render(*p, 0.12);
        const auto ring = render(*p, 0.05);
        p->noteOff(0, 40);
        const auto decay = render(*p, 0.35);
        const double eRing = energy(ring, 0.0, 0.05);
        const double eAfter = energy(decay, 0.20, 0.10);
        check(eAfter < 1e-3 * eRing, "open string released with hand up the neck damps cleanly");
    }
}

void testRapidFrettedToOpenAndLookaheadChordAttack()
{
    // 1. Bridge pickup: open E2 plucked ~48 ms after releasing G2 (fret 3) must not
    // suppress attack or swell back over 20..200 ms.
    {
        auto p = makePerformer();
        electry::StratControls ctrl;
        ctrl.circuit.position = electry::StratCircuit::Position::bridge;
        ctrl.pickMetres = 0.060;
        ctrl.pick = 0.75;
        p->setControls(ctrl);
        p->noteOn(0, 43, 100);
        render(*p, 0.14);
        p->noteOff(0, 43);
        render(*p, 0.048);
        p->noteOn(0, 40, 105);
        const auto after = render(*p, 0.25);
        const double f0 = tunedHz(0);
        const double a0 = level(after, 0.00, 0.04, f0);
        const double a20 = level(after, 0.02, 0.04, f0);
        const double a160 = level(after, 0.16, 0.04, f0);
        check(a160 - a0 < 1.0 && a160 - a20 < 1.5,
              "bridge open E2 attack after fretted release does not compress and swell");
    }

    // 2. Lookahead middleNeck chord transition picking near middle coil (90 mm):
    // neither chord note suppresses attack or swells over 40..200 ms.
    {
        auto p = makePerformer();
        electry::StratControls ctrl;
        ctrl.circuit.position = electry::StratCircuit::Position::middleNeck;
        ctrl.pickMetres = 0.090;
        ctrl.pick = 0.35;
        ctrl.strumSeconds = 0.005;
        ctrl.lookahead = true;
        p->setControls(ctrl);

        p->noteOn(0, 69, 98);
        p->noteOn(0, 73, 98);
        render(*p, 0.600);
        p->noteOff(0, 69);
        p->noteOff(0, 73);
        render(*p, 0.067);
        p->noteOn(0, 68, 92);
        p->noteOn(0, 71, 92);
        render(*p, 0.050); // lookahead buffer before scheduled chord fire
        const auto ch = render(*p, 0.25);
        const double e0 = energy(ch, 0.00, 0.04);
        const double e40 = energy(ch, 0.04, 0.04);
        const double e160 = energy(ch, 0.16, 0.04);
        check(e0 > 0.0 && e40 <= 1.25 * e0 && e160 <= 1.25 * e0,
              "lookahead chord attack near middle coil does not suppress and swell");
    }
}

void testDownUpStrokeBalance()
{
    using Position = electry::StratCircuit::Position;
    const auto peakDb = [](const std::vector<float>& x, double start, double length) {
        double pk = 0.0;
        const int a = static_cast<int>(start * rate);
        const int b = static_cast<int>((start + length) * rate);
        for (int i = a; i < b; ++i)
            pk = std::max(pk, static_cast<double>(std::abs(x[static_cast<size_t>(i)])));
        return 20.0 * std::log10(std::max(pk, 1e-12));
    };

    for (const int vel : {90, 120})
        for (const Position pos : {Position::bridge, Position::middle, Position::middleNeck, Position::neck})
            for (const int s : {0, 3, 5})
            {
                const auto playOne = [&](int strokeKey) {
                    auto p = makePerformer();
                    auto c = p->controls();
                    c.circuit.position = pos;
                    p->setControls(c);
                    p->noteOn(0, strokeKey, 100);
                    p->noteOff(0, strokeKey);
                    p->noteOn(0, openNote[s], vel);
                    return render(*p, 0.12);
                };
                const auto down = playOne(StratPerformer::firstStrokeKey);
                const auto up = playOne(StratPerformer::firstStrokeKey + 1);
                const double rmsDiff = std::abs(10.0 * std::log10(energy(down, 0.01, 0.09) / energy(up, 0.01, 0.09)));
                const double pkDiff = std::abs(peakDb(down, 0.0, 0.05) - peakDb(up, 0.0, 0.05));
                check(rmsDiff <= 1.5 && pkDiff <= 2.0,
                      "downstroke and upstroke stay balanced across pickups and pole nonlinearity");
            }

    // Palm-muted power chord on Bridge Twang (60 mm pick position) DOWN vs UP.
    const auto palmChord = [&](int strokeKey, int velocity, double pressure) {
        auto p = makePerformer();
        auto c = p->controls();
        c.circuit.position = Position::bridge;
        c.pickMetres = 0.060;
        c.pick = 0.75;
        p->setControls(c);
        p->modWheel(pressure);
        p->noteOn(0, strokeKey, 100);
        p->noteOff(0, strokeKey);
        render(*p, 0.01);
        for (int n : {40, 47, 52})
            p->noteOn(0, n, velocity);
        return render(*p, 0.08);
    };
    for (double pressure : {0.50, 0.75, 1.0})
        for (int velocity : {77, 96, 110, 127})
        {
            const auto palmD = palmChord(StratPerformer::firstStrokeKey, velocity, pressure);
            const auto palmU = palmChord(StratPerformer::firstStrokeKey + 1, velocity, pressure);
            const double ratio = energy(palmD, 0.0, 0.06) / energy(palmU, 0.0, 0.06);
            const double diff = 10.0 * std::log10(ratio);
            std::printf("palm %.2f velocity %d, down vs up %+.3f dB\n", pressure, velocity, diff);
            check(std::abs(diff) <= 2.0, "palm-muted power chord downstroke and upstroke stay balanced");
        }
}

void testLookaheadPreservesReleaseMute()
{
    auto p = makePerformer();
    auto c = p->controls();
    c.circuit.position = electry::StratCircuit::Position::bridge;
    c.pickMetres = 0.060;
    c.pick = 0.75;
    c.lookahead = true;
    p->setControls(c);

    p->noteOn(0, 40, 96);
    const auto hold = render(*p, 0.240);
    p->noteOff(0, 40);
    const auto gap = render(*p, 0.048);
    p->noteOn(0, 43, 86);
    const auto tail = render(*p, 0.150);

    std::vector<float> full;
    full.insert(full.end(), hold.begin(), hold.end());
    full.insert(full.end(), gap.begin(), gap.end());
    full.insert(full.end(), tail.begin(), tail.end());

    const int lat = p->latencySamples();
    const double ringStart = static_cast<double>(lat + static_cast<int>(0.02 * rate)) / rate;
    const double gapMidStart = static_cast<double>(hold.size() + lat + static_cast<int>(0.015 * rate)) / rate;
    const double eRing = energy(full, ringStart, 0.10);
    const double eGapMid = energy(full, gapMidStart, 0.012);
    const double dropDb = 10.0 * std::log10(eGapMid / (0.012 / 0.10) / eRing);
    std::printf("lookahead gap 15..27ms vs ringing E2: %.1f dB\n", dropDb);
    check(dropDb < -10.0,
          "lookahead press waits for release mute rather than stripping damper[1] early");
}

void testRapidRepluckStaysControlled()
{
    for (const int strokeKs : {StratPerformer::firstStrokeKey, StratPerformer::firstStrokeKey + 2})
    {
        std::array<double, 8> isoRms {}, isoPk {};
        {
            auto iso = makePerformer();
            auto c = iso->controls();
            c.circuit.position = electry::StratCircuit::Position::bridge;
            iso->setControls(c);
            iso->noteOn(0, strokeKs, 100);
            iso->noteOff(0, strokeKs);
            for (int k = 0; k < 8; ++k)
            {
                iso->noteOn(0, 55, 96);
                const auto seg = render(*iso, 0.10);
                iso->noteOff(0, 55);
                render(*iso, 0.80);
                isoRms[static_cast<size_t>(k)]
                    = 10.0 * std::log10(energy(seg, 0.01, 0.06) / (0.06 * rate) + 1e-24);
                double pkVal = 0.0;
                for (int i = 0; i < static_cast<int>(0.025 * rate); ++i)
                    pkVal = std::max(pkVal, static_cast<double>(std::abs(seg[static_cast<size_t>(i)])));
                isoPk[static_cast<size_t>(k)] = 20.0 * std::log10(std::max(pkVal, 1e-12));
            }
        }
        for (const double dt : {0.0995, 0.10204})
        {
            auto p = makePerformer();
            auto c = p->controls();
            c.circuit.position = electry::StratCircuit::Position::bridge;
            p->setControls(c);
            p->noteOn(0, strokeKs, 100);
            p->noteOff(0, strokeKs);
            p->sustain(true);
            double worstDelta = 0.0;
            for (int k = 0; k < 8; ++k)
            {
                p->noteOn(0, 55, 96);
                const auto seg = render(*p, dt);
                p->noteOff(0, 55);
                const double rms
                    = 10.0 * std::log10(energy(seg, 0.01, 0.06) / (0.06 * rate) + 1e-24);
                double pkVal = 0.0;
                for (int i = 0; i < static_cast<int>(0.025 * rate); ++i)
                    pkVal = std::max(pkVal, static_cast<double>(std::abs(seg[static_cast<size_t>(i)])));
                const double pk = 20.0 * std::log10(std::max(pkVal, 1e-12));
                if (k > 0)
                {
                    worstDelta = std::max(worstDelta, std::abs(rms - isoRms[static_cast<size_t>(k)]));
                    worstDelta = std::max(worstDelta, std::abs(pk - isoPk[static_cast<size_t>(k)]));
                }
            }
            check(worstDelta <= 3.0,
                  "rapid performer re-plucks on a ringing string stay within 3 dB of isolated strokes");
        }
    }
}

void testRealismUpgrades()
{
    // 1. Repeated identical strokes with playerNoise = 0.50 produce greater harmonic
    // spectral variation vs playerNoise = 0.0 while remaining bit-exact across block sizes.
    {
        const auto runRepeats = [](double playerNoise, int blockSize) {
            auto p = makePerformer();
            auto c = p->controls();
            c.playerNoise = playerNoise;
            c.circuit.position = electry::StratCircuit::Position::bridge;
            p->setControls(c);
            p->noteOn(0, StratPerformer::firstStrokeKey, 100);
            p->noteOff(0, StratPerformer::firstStrokeKey);
            std::vector<std::vector<float>> segs;
            for (int k = 0; k < 10; ++k)
            {
                p->noteOn(0, 52, 108, 2);
                segs.push_back(render(*p, 0.12, blockSize));
                p->noteOff(0, 52);
                render(*p, 0.18, blockSize);
            }
            return segs;
        };
        const auto clean = runRepeats(0.0, 251);
        const auto humanA = runRepeats(0.50, 97);
        const auto humanB = runRepeats(0.50, 251);
        check(humanA == humanB, "repeated strokes with playerNoise stay bit-exact across block sizes");
        const auto meanCosineDistance = [](const std::vector<std::vector<float>>& segs) {
            constexpr double note52Hz = 164.813778;
            std::vector<std::vector<double>> specs;
            for (size_t k = 1; k < segs.size(); ++k)
            {
                std::vector<double> v;
                for (int n = 2; n <= 36; ++n)
                    v.push_back(std::pow(10.0, level(segs[k], 0.0, 0.035, n * note52Hz) / 20.0));
                specs.push_back(std::move(v));
            }
            double distSum = 0.0;
            for (size_t i = 0; i + 1 < specs.size(); ++i)
            {
                double dot = 0.0, na = 0.0, nb = 0.0;
                for (size_t b = 0; b < specs[i].size(); ++b)
                {
                    dot += specs[i][b] * specs[i + 1][b];
                    na += specs[i][b] * specs[i][b];
                    nb += specs[i + 1][b] * specs[i + 1][b];
                }
                const double sim = dot / std::max(std::sqrt(na * nb), 1e-30);
                distSum += 1.0 - std::clamp(sim, -1.0, 1.0);
            }
            return distSum / static_cast<double>(specs.size() - 1);
        };
        const double humanDist = meanCosineDistance(humanA);
        const double cleanDist = meanCosineDistance(clean);
        std::printf("repeated-note attack cosine dist: playerNoise 0.50 %.5f vs 0.0 %.5f\n",
                    humanDist, cleanDist);
        check(humanDist > cleanDist && humanDist > 0.001,
              "playerNoise varies repeated strokes beyond identical deterministic repetitions");

        const auto openProbe = [](double noise) {
            auto p = makePerformer();
            auto c = p->controls();
            c.playerNoise = noise;
            p->setControls(c);
            p->noteOn(0, 40, 100, 0);
            return render(*p, 0.02);
        };
        const auto o0 = openProbe(0.0);
        const auto oTiny = openProbe(0.001);
        const auto oFull = openProbe(1.0);
        double ea = 0.0, eb = 0.0, ec = 0.0;
        for (size_t i = 0; i < o0.size(); ++i)
        {
            ea += static_cast<double>(o0[i]) * o0[i];
            eb += static_cast<double>(oTiny[i] - o0[i]) * (oTiny[i] - o0[i]);
            ec += static_cast<double>(oFull[i] - o0[i]) * (oFull[i] - o0[i]);
        }
        const double tinyDiffDb = 10.0 * std::log10(std::max(eb, 1e-30) / std::max(ea, 1e-30));
        const double fullDiffDb = 10.0 * std::log10(std::max(ec, 1e-30) / std::max(ea, 1e-30));
        std::printf("playerNoise continuity open E (0.001 vs 1.0 re 0): %.1f dB vs %.1f dB\n",
                    tinyDiffDb, fullDiffDb);
        check(tinyDiffDb < -45.0 && tinyDiffDb < fullDiffDb - 15.0,
              "playerNoise adjusts pick excitation continuously from 0 without a step");
    }

    // 2. KS_DEAD (note 25) funk chuck suppresses open-string fundamental bleed
    // while retaining a crisp 2-6 kHz attack snap.
    {
        auto pDead = makePerformer();
        pDead->noteOn(0, 25, 110); // Dead note
        for (int n : {57, 62, 66, 69})
            pDead->noteOn(0, n, 100);
        const auto yDead = render(*pDead, 0.25);

        auto pRing = makePerformer();
        pRing->noteOn(0, 24, 110); // Sustain
        for (int n : {57, 62, 66, 69})
            pRing->noteOn(0, n, 100);
        const auto yRing = render(*pRing, 0.25);

        double deadOpenBleed = -300.0;
        for (const double fOpen : {110.000, 146.832, 195.998, 246.942, 329.628})
            deadOpenBleed = std::max(deadOpenBleed, level(yDead, 0.04, 0.14, fOpen));
        double deadAtkHi = 0.0;
        for (int f = 2000; f <= 6000; f += 250)
            deadAtkHi += std::pow(10.0, level(yDead, 0.0, 0.025, f) / 10.0);
        const double deadAtkDb = 10.0 * std::log10(deadAtkHi);
        double ringLow = 0.0;
        for (const double fNote : {220.0, 293.665, 369.994, 440.0})
            ringLow += std::pow(10.0, level(yRing, 0.04, 0.14, fNote) / 10.0);
        const double ringLowDb = 10.0 * std::log10(ringLow);
        std::printf("KS_DEAD funk chuck: max open bleed %.1f dB, ring %.1f dB, 2-6kHz atk %.1f dB\n",
                    deadOpenBleed, ringLowDb, deadAtkDb);
        check(deadOpenBleed < deadAtkDb - 20.0 && deadAtkDb > -5.0,
              "KS_DEAD funk chuck kills open-string fundamental bleed while keeping 2-6 kHz attack snap");
    }

    // 3. Activity-gated rig floor under high-gain amp + playerNoise > 0:
    // holds a quiet analog floor during musical pauses, responds live to playerNoise
    // automation, hum-cancels in Strat pos 2/4, decays cleanly when idle,
    // and stays bit-exact across block sizes.
    {
        const auto renderHighGain = [](electry::StratCircuit::Position pos, int blockSize,
                                       double pNoise = 0.35) {
            auto p = makePerformer();
            auto c = p->controls();
            c.circuit.position = pos;
            c.playerNoise = pNoise;
            c.amp.on = true;
            c.amp.controls.channel = 1;
            c.amp.controls.gain = 0.7;
            c.amp.room = 0.0;
            p->setControls(c);

            const auto preIdle = render(*p, 0.25, blockSize);
            p->noteOn(0, 40, 105);
            p->noteOn(0, 47, 105);
            const auto strike = render(*p, 0.15, blockSize);
            p->noteOn(0, StratPerformer::dampKey, 127);
            p->noteOff(0, 40);
            p->noteOff(0, 47);
            const auto muted = render(*p, 0.65, blockSize);
            const auto pause = render(*p, 0.35, blockSize);
            const auto idle = render(*p, 2.80, blockSize);
            p->noteOff(0, StratPerformer::dampKey);
            return std::make_tuple(preIdle, strike, muted, pause, idle);
        };
        const auto [pre1, s1a, m1a, p1a, i1a] = renderHighGain(electry::StratCircuit::Position::bridge, 37);
        const auto [pre2, s1b, m1b, p1b, i1b] = renderHighGain(electry::StratCircuit::Position::bridge, 480);
        const auto [preNoFloor, s0, m0, p0, i0] = renderHighGain(electry::StratCircuit::Position::bridge, 480, 0.0);
        const auto [preS2, s2, m2, p2, i2] = renderHighGain(electry::StratCircuit::Position::bridgeMiddle, 480);

        check(pre1 == pre2 && s1a == s1b && m1a == m1b && p1a == p1b && i1a == i1b,
              "high-gain rig floor output is bit-exact across block sizes 37 vs 480");
        check(pre2 == preNoFloor, "rig floor adds zero signal before any note is played");

        const double pauseRmsDb = 10.0 * std::log10(energy(p1b, 0.15, 0.15) / (0.15 * rate) + 1e-30);
        const double humBridgeDb = level(p1b, 0.05, 0.25, 60.0);
        const double humPos2Db = level(p2, 0.05, 0.25, 60.0);
        float idleTailMax = 0.0f;
        for (size_t i = static_cast<size_t>(2.6 * rate); i < i1b.size(); ++i)
            idleTailMax = std::max(idleTailMax, std::abs(i1b[i]));
        std::printf("rig floor: pauseRMS %.1f dB, 60Hz bridge %.1f vs pos2 %.1f dB, idleTail %.6g\n",
                    pauseRmsDb, humBridgeDb, humPos2Db, idleTailMax);
        check(pauseRmsDb > -100.0, "active high-gain amp holds physical noise floor across pauses");
        check(humPos2Db < humBridgeDb - 10.0, "Strat bridge+middle position hum-cancels 60 Hz mains hum");
        check(idleTailMax < 1e-5f, "rig floor decays cleanly below -100 dB when idle");

        // Live Player Feel automation mid-pause with amp on raises the rig floor without another pluck.
        auto pAuto = makePerformer();
        auto ca = pAuto->controls();
        ca.circuit.position = electry::StratCircuit::Position::bridge;
        ca.playerNoise = 0.0;
        ca.amp.on = true;
        ca.amp.controls.channel = 1;
        ca.amp.controls.gain = 0.7;
        ca.amp.room = 0.0;
        pAuto->setControls(ca);
        pAuto->noteOn(0, 40, 105);
        render(*pAuto, 0.15);
        pAuto->noteOn(0, StratPerformer::dampKey, 127);
        pAuto->noteOff(0, 40);
        render(*pAuto, 0.55);
        const auto pauseOff = render(*pAuto, 0.15);
        ca.playerNoise = 0.5;
        pAuto->setControls(ca);
        const auto pauseLiveOn = render(*pAuto, 0.15);
        const double offRms = 10.0 * std::log10(energy(pauseOff, 0.02, 0.10) / (0.10 * rate) + 1e-30);
        const double liveRms = 10.0 * std::log10(energy(pauseLiveOn, 0.02, 0.10) / (0.10 * rate) + 1e-30);
        std::printf("rig floor live automation: off %.1f vs live 0.5 %.1f dB\n", offRms, liveRms);
        // The floor read -74.9 dB at the amp's direct out when 3df6205 set it
        // (StratPerformer::setControls holds it in the volts the amp hears).
        // The direct out's trim moves it with the playing, so the bound
        // moves with the trim from the 0.0293 it had then.
        const double directTrimDb = 20.0 * std::log10(electry::StratAmp::kDirectOutPerSpeakerVolt / 0.0293);
        check(liveRms > -75.0 + directTrimDb && liveRms > offRms + 15.0,
              "automating playerNoise while amp is on updates the live rig floor");
    }
}

void testRenderNullAndEmptyGuards()
{
    auto p = makePerformer();
    p->noteOn(0, 40, 100);
    std::vector<float> left(64, 0.25f);
    std::vector<float> right(64, -0.5f);
    p->render(nullptr, right.data(), 64);
    p->render(left.data(), nullptr, 64);
    p->render(left.data(), right.data(), 0);
    p->render(left.data(), right.data(), -16);
    p->render(nullptr, 64);
    p->render(left.data(), 0);
    p->render(left.data(), -16);
    const bool untouched = std::all_of(left.begin(), left.end(), [](float v) { return v == 0.25f; })
        && std::all_of(right.begin(), right.end(), [](float v) { return v == -0.5f; });
    check(untouched, "StratPerformer::render safely ignores null buffers and non-positive sample counts");
}

void testArticulationTiming()
{
    auto measureBendAtMs = [](bool sync, double timing, double bpm, double measureSeconds) {
        electry::StratControls c;
        c.timingSync = sync;
        c.articulationTiming = timing;
        StratPerformer p;
        p.prepare(rate);
        p.setTempoBpm(bpm);
        p.setControls(c);
        p.noteOn(0, StratPerformer::firstArticulationKey + 6, 100); // Bend
        p.noteOn(0, 62, 100, 3); // D4 explicitly on G string
        std::vector<float> buf(static_cast<size_t>(measureSeconds * rate));
        p.render(buf.data(), static_cast<int>(buf.size()));
        const double f = p.engine().fundamentalHz(3);
        return f;
    };

    // Free timing: 0.0 (0.5x duration) completes bend before 150 ms; 1.0 (2.0x) is still at unbent pitch.
    const double freeFastHz = measureBendAtMs(false, 0.0, 120.0, 0.15);
    const double freeSlowHz = measureBendAtMs(false, 1.0, 120.0, 0.15);
    check(freeFastHz > freeSlowHz * 1.08,
          "Free articulationTiming 0.0 bends faster than 1.0");

    // Tempo Sync: 160 BPM completes 1/16 bend faster than 80 BPM at 115 ms.
    const double syncFastBpmHz = measureBendAtMs(true, 0.25, 160.0, 0.115);
    const double syncSlowBpmHz = measureBendAtMs(true, 0.25, 80.0, 0.115);
    check(syncFastBpmHz > syncSlowBpmHz * 1.06,
          "Tempo Sync bend follows host BPM");

    // Extreme BPM and division bounds stay finite.
    const double extremeSlow = measureBendAtMs(true, 1.0, 40.0, 0.65);
    const double extremeFast = measureBendAtMs(true, 0.0, 240.0, 0.06);
    check(extremeSlow > 100.0 && extremeFast > 100.0,
          "Extreme articulation timing bounds remain physical");
}

void testSpringReverbAndSingleMonoMic()
{
    auto renderTailRms = [](bool cabOn, double spring) {
        auto p = makePerformer();
        auto c = p->controls();
        c.amp.on = true;
        c.amp.cabinetOn = cabOn;
        c.amp.controls = {0, 0.45, 0.5, 0.5, 0.5, 0.5, 0.6, 0.5};
        c.amp.room = 0.0;
        c.amp.spring = spring;
        p->setControls(c);
        p->noteOn(0, 52, 110);
        std::vector<float> dummyL(4800), dummyR(4800);
        p->render(dummyL.data(), dummyR.data(), 4800);
        p->noteOff(0, 52);
        std::vector<float> l(28800), r(28800);
        p->render(l.data(), r.data(), 28800);
        double tail = 0.0;
        for (int i = 12000; i < 28800; ++i)
            tail += static_cast<double>(l[i]) * l[i];
        return std::sqrt(tail / 16800.0);
    };
    const double cabDry = renderTailRms(true, 0.0);
    const double cabSpring = renderTailRms(true, 0.75);
    const double directDry = renderTailRms(false, 0.0);
    const double directSpring = renderTailRms(false, 0.75);
    check(cabSpring > cabDry + 1.0e-3 && directSpring > directDry + 1.0e-3,
          "Spring reverb creates clear pre-cab and direct-out tails");

    // Single enabled microphone plays bit-exact mono on both L and R regardless of pan.
    auto p = makePerformer();
    auto c = p->controls();
    c.amp.on = true;
    c.amp.cabinetOn = true;
    c.amp.mics[0].on = true;
    c.amp.mics[0].pan = -1.0;
    c.amp.mics[1].on = false;
    c.amp.room = 0.8;
    p->setControls(c);
    p->noteOn(0, 55, 100);
    std::vector<float> l(9600), r(9600);
    p->render(l.data(), r.data(), 9600);
    double maxDiff = 0.0, peak = 0.0;
    for (int i = 0; i < 9600; ++i)
    {
        maxDiff = std::max(maxDiff, static_cast<double>(std::abs(l[i] - r[i])));
        peak = std::max(peak, static_cast<double>(std::abs(l[i])));
    }
    check(peak > 1.0e-3 && maxDiff == 0.0,
          "single enabled mic outputs bit-exact mono on L and R");

    // Disabling Right Mic preserves Left-channel loudness (no -3.01 dB constant-power center drop).
    auto measurePerfRms = [](bool rightOn) {
        auto pp = makePerformer();
        auto cc = pp->controls();
        cc.amp.on = true;
        cc.amp.cabinetOn = true;
        cc.amp.room = 0.0;
        cc.amp.spring = 0.0;
        cc.amp.mics[0] = {true, 0, 0.02, 0.04, 0.0, 1.0, -1.0, false};
        cc.amp.mics[1] = {rightOn, 0, 0.02, 0.04, 0.0, 1.0, 1.0, false};
        pp->setControls(cc);
        pp->noteOn(0, 55, 100);
        std::vector<float> bufL(9600), bufR(9600);
        pp->render(bufL.data(), bufR.data(), 9600);
        double sq = 0.0;
        for (int i = 2400; i < 9600; ++i)
        {
            if (!rightOn)
                check(bufL[static_cast<size_t>(i)] == bufR[static_cast<size_t>(i)],
                      "single mic remains bit-exact mono");
            sq += static_cast<double>(bufL[static_cast<size_t>(i)]) * bufL[static_cast<size_t>(i)];
        }
        return std::sqrt(sq / 7200.0);
    };
    const double dualHardL = measurePerfRms(true);
    const double singleMono = measurePerfRms(false);
    check(dualHardL > 1.0e-3 && singleMono > 0.95 * dualHardL && singleMono < 1.05 * dualHardL,
          "disabling one mic compensates centered pan gain to maintain loudness");
}

void testDoubleJoinsGesture()
{
    // Turn Double on during an arm movement, or while the wheel and
    // releases of Damp and sustain are still in the lookahead queue.
    for (bool ahead : {false, true})
    {
        auto p = makePerformer();
        auto c = p->controls();
        c.lookahead = ahead;
        p->setControls(c);
        if (ahead)
        {
            p->noteOn(0, StratPerformer::dampKey, 90);
            p->sustain(true);
            render(*p, 0.06);
            p->noteOff(0, StratPerformer::dampKey);
            p->sustain(false);
        }
        else
        {
            p->pitchBend(0, 0.0);
            render(*p, 0.05);
        }
        p->pitchBend(0, -0.5);
        render(*p, 0.01);
        c.doubleMode = true;
        p->setControls(c);
        p->noteOn(0, 69, 87, 5);
        std::vector<float> l(14400), r(14400);
        p->render(l.data(), r.data(), 14400);
        const double target = p->engine().fundamentalHz(5);
        const double ringing = energy(r, 0.18, 0.10);
        check(ringing > 0.1 * energy(l, 0.18, 0.10),
              "Double follows the release of the damping hand waiting in lookahead");
        check(level(r, 0.12, 0.16, target) > level(r, 0.12, 0.16, 440.0) + 18.0,
              "Double finishes the same arm movement as the main guitar");
        p->noteOff(0, 69);
        p->render(l.data(), r.data(), 14400);
        check(energy(r, 0.18, 0.10) < 0.001 * ringing,
              "Double follows pedal-up even when it joined before that message played");
    }
}

void testDoubleKeyswitchTiming()
{
    // Selecting Normal again between notes must not spend a timing draw
    // or hold either player behind a redundant keyswitch release.
    for (bool lookahead : {false, true})
    {
        const auto take = [lookahead](bool key) {
            auto p = makePerformer();
            auto c = p->controls();
            c.lookahead = lookahead;
            c.doubleMode = c.amp.doubleMode = true;
            p->setControls(c);
            if (key) p->noteOn(0, StratPerformer::firstArticulationKey, 127);
            float l[8] {}, r[8] {};
            p->render(l, r, 8);
            if (key) p->noteOff(0, StratPerformer::firstArticulationKey);
            p->noteOn(0, 48, 108);
            std::vector<float> audio(2 * 6400);
            p->render(audio.data(), audio.data() + 6400, 6400);
            return audio;
        };
        check(take(true) == take(false), "Double timing depends on played notes, independent of keyswitches");
    }
}

void testDoubleMode()
{
    // Single mode bypassed jack is bit-exact mono.
    {
        auto p = makePerformer();
        p->noteOn(0, 52, 100);
        std::vector<float> l(4800), r(4800);
        p->render(l.data(), r.data(), 4800);
        check(l == r, "single mode bypassed jack is bit-exact mono");
    }

    // Double mode renders two independent guitars -> two opposite-side amps/cabs/mics.
    auto p = makePerformer();
    auto c = p->controls();
    c.doubleMode = true;
    c.amp.doubleMode = true;
    c.amp.on = true;
    c.amp.cabinetOn = true;
    c.amp.controls = {1, 0.55, 0.5, 0.5, 0.5, 0.5, 0.65, 0.5};
    c.amp.mics[0] = {true, 5, 0.02, 0.05, 0.0, 1.0, -1.0, false};
    c.amp.mics[1] = {true, 5, 0.02, 0.05, 0.0, 1.0, 1.0, false};
    c.amp.room = 0.0;
    p->setControls(c);
    p->noteOn(0, 48, 105);
    p->noteOn(0, 55, 100);
    std::vector<float> l(12000), r(12000);
    p->render(l.data(), r.data(), 12000);
    double rmsL = 0.0, rmsR = 0.0, rmsDiff = 0.0;
    for (size_t i = 0; i < l.size(); ++i)
    {
        check(std::isfinite(l[i]) && std::isfinite(r[i]), "Double mode stays finite");
        rmsL += static_cast<double>(l[i]) * l[i];
        rmsR += static_cast<double>(r[i]) * r[i];
        const double d = static_cast<double>(l[i]) - r[i];
        rmsDiff += d * d;
    }
    rmsL = std::sqrt(rmsL / l.size());
    rmsR = std::sqrt(rmsR / l.size());
    rmsDiff = std::sqrt(rmsDiff / l.size());
    check(rmsL > 1.0e-3 && rmsR > 1.0e-3 && rmsDiff > 0.1 * rmsL,
          "Double mode decorrelates L/R with independent dual takes even on identical settings");
}

// The string mic adds a dry microphone on top of the rig after the cabinet,
// which keeps its own level (owner, 2026-12-11): the mic and its inverse
// average back to the rig alone, bit for bit within float rounding. In
// Double each guitar's microphone sounds on its own side.
void testStringMicSends()
{
    for (bool twin : {false, true})
    {
        const auto take = [&](bool amp, bool cab, double toAmp, double toCab, double room) {
            auto p = makePerformer();
            auto c = p->controls();
            c.doubleMode = twin;
            c.amp.on = amp;
            c.amp.cabinetOn = cab;
            c.amp.mixer = {true, 0.0, 1.0, 1.0, true};
            c.outputDecibels = -24.0;
            c.micLevel = 0.0;
            c.micAmp = toAmp;
            c.micCab = toCab;
            c.micRoom = room;
            p->setControls(c);
            p->reset();
            p->noteOn(0, 48, 100);
            std::vector<float> v(24000);
            p->render(v.data(), v.data() + 12000, 12000);
            return v;
        };
        const auto silent = take(false, false, 1, 1, 0);
        const auto room = take(false, false, 0, 0, 1);
        const auto direct = take(true, false, 0, 0, 0);
        const auto head = take(true, false, 1, 0, 0);
        const auto plain = take(true, true, 0, 0, 0);
        const auto driven = take(true, true, 0, 1, 0);
        const auto clean = take(false, true, 0, 0, 0);
        const auto speaker = take(false, true, 0, 1, 0);
        for (size_t start : {0u, 12000u})
        {
            double acoustic = 0.0, ampDiff = 0.0, cabDiff = 0.0, cleanDiff = 0.0;
            for (size_t i = start; i < start + 12000; ++i)
            {
                check(silent[i] == 0.0f, "bypassed mic sends stay silent");
                acoustic += std::abs(room[i]);
                ampDiff += std::abs(head[i] - direct[i]);
                cabDiff += std::abs(driven[i] - plain[i]);
                cleanDiff += std::abs(speaker[i] - clean[i]);
            }
            check(acoustic > 0.01, "mic room works alone");
            check(ampDiff > 0.01, "mic can drive the amp alone");
            check(cabDiff > 0.01 && cleanDiff > 0.01, "cabinet send works with and without the amp");
        }
    }
}

void testStringMicAdds()
{
    for (const bool twin : {false, true})
    {
        const auto take = [&](double level, bool invert, std::vector<float>& l, std::vector<float>& r) {
            auto p = makePerformer();
            auto c = p->controls();
            c.doubleMode = twin;
            c.amp.on = true;
            c.outputDecibels = -24.0; // the limiter stays idle, so sums are linear
            c.micLevel = level;
            c.micInvert = invert;
            p->setControls(c);
            p->reset();
            p->noteOn(0, 48, 100);
            p->noteOn(0, 55, 100);
            l.assign(9600, 0.0f);
            r.assign(9600, 0.0f);
            p->render(l.data(), r.data(), 9600);
        };
        std::vector<float> l0, r0, la, ra, lb, rb;
        take(0.0, false, l0, r0);
        take(1.0, false, la, ra);
        take(1.0, true, lb, rb);
        double worst = 0.0, rig = 0.0, micL = 0.0, micR = 0.0, cross = 0.0;
        for (size_t i = 0; i < l0.size(); ++i)
        {
            worst = std::max(worst, std::abs(0.5 * (la[i] + lb[i]) - l0[i]));
            worst = std::max(worst, std::abs(0.5 * (ra[i] + rb[i]) - r0[i]));
            rig += static_cast<double>(l0[i]) * l0[i];
            const double ml = 0.5 * (la[i] - lb[i]), mr = 0.5 * (ra[i] - rb[i]);
            micL += ml * ml;
            micR += mr * mr;
            cross += ml * mr;
        }
        const double rigRms = std::sqrt(rig / l0.size());
        check(worst < 1.0e-5 * (1.0 + rigRms * 1.0e3), twin ? "Double: the string mic leaves the rig as it is"
                                                           : "the string mic leaves the rig as it is");
        check(micL > 0.0 && micR > 0.0, "the string mic sounds at full level");
        const double correlation = cross / std::sqrt(micL * micR);
        if (twin)
            check(correlation < 0.99, "Double: each guitar's string mic sounds on its own side");
        else
            check(correlation > 0.999999, "one guitar's string mic sounds alike on both sides");
    }
}

// The amp's oversampling delay also lines up the dry string microphone.
// Listen to that mic alone and change the amp, including mid-fade.
void testStringMicFollowsAmpDelay()
{
    constexpr int frames = 4096;
    const auto engaged = [](int frame) {
        return (frame >= 1792 && frame < 1920) || (frame >= 2304 && frame < 3200);
    };
    for (const bool twin : {false, true})
    {
        auto p = makePerformer();
        auto c = p->controls();
        c.circuit.volume = 0.0;
        c.micLevel = 1.0;
        c.doubleMode = twin;
        c.oversampling = twin ? 4 : 1;
        c.amp.amp = protocodus::dsp::rigs::Amp::CaliforniaLead;
        c.amp.ampBlend = 0.0;
        p->setControls(c);
        p->reset();
        const int base = p->latencySamples();
        std::vector<float> l(frames), r(frames), a(frames), b(frames);
        p->noteOn(0, 52, 112);
        p->render(l.data(), r.data(), frames);
        p->reset();
        p->noteOn(0, 52, 112);
        int lag = 0;
        for (int i = 0; i < frames; i += 64)
        {
            c.amp.on = engaged(i);
            p->setControls(c);
            if (c.amp.on)
                lag = p->latencySamples() - base;
            p->render(a.data() + i, b.data() + i, 64);
        }
        if (lag <= 0 || lag >= 64)
        {
            check(false, "the amp changes the mic alignment");
            continue;
        }
        const int limiter = protocodus::OutputStage<1>::DelayFor(rate);
        double worst = 0.0;
        int progress = 0;
        constexpr int fade = static_cast<int>(rate * 0.010);
        for (int i = 1792; i < frames - limiter; ++i)
        {
            progress = std::clamp(progress + (engaged(i) ? 1 : -1), 0, fade);
            const double mix = static_cast<double>(progress) / fade;
            const size_t j = static_cast<size_t>(i + limiter);
            const size_t k = j - static_cast<size_t>(lag);
            worst = std::max(worst, std::abs(a[j] - ((1.0 - mix) * l[j] + mix * l[k])));
            worst = std::max(worst, std::abs(b[j] - ((1.0 - mix) * r[j] + mix * r[k])));
        }
        check(worst < 5.0e-5, "string mic glides between amp delays without skipping or repeating a segment");
    }
}

void testVibratoResetDoubleToggleAndSilenceReentry()
{
    // 1. Releasing or allNotesOff-ing a bent/vibrato fretted note resets open-string bend to 1.0.
    {
        auto p = makePerformer();
        p->noteOn(0, 69, 96, 5); // A4 on string 5 fret 5
        p->channelPressure(1.0);
        render(*p, 0.25);
        p->noteOff(0, 69);
        render(*p, 0.25); // allow openJoinPending fade-out to complete
        const double openHz = p->engine().fundamentalHz(5);
        const double centsErr = 1200.0 * std::log2(openHz / tunedHz(5));
        check(std::abs(p->engine().bridge().bendRatio(5) - 1.0) < 1e-9 && std::abs(centsErr) < 0.5,
              "open string returns to tuned pitch after vibrato noteOff");

        p->noteOn(0, 69, 96, 5);
        p->channelPressure(1.0);
        render(*p, 0.20);
        p->noteOff(0, 69);
        p->allNotesOff();
        render(*p, 0.25);
        const double afterPanicHz = p->engine().fundamentalHz(5);
        const double panicCents = 1200.0 * std::log2(afterPanicHz / tunedHz(5));
        check(std::abs(p->engine().bridge().bendRatio(5) - 1.0) < 1e-9 && std::abs(panicCents) < 0.5,
              "open string returns to tuned pitch after allNotesOff during release");
    }

    // 2. Toggling doubleMode via either StratControls::doubleMode or amp.doubleMode persists across repeated setControls.
    {
        auto p = makePerformer();
        auto c = p->controls();
        c.doubleMode = true;
        p->setControls(c);
        check(p->controls().doubleMode && p->controls().amp.doubleMode, "doubleMode enables both flags");

        c = p->controls();
        c.doubleMode = false;
        p->setControls(c);
        check(!p->controls().doubleMode && !p->controls().amp.doubleMode,
              "toggling doubleMode off via StratControls disables double mode cleanly");

        p->noteOn(0, 40, 90);
        std::vector<float> l(4800), r(4800);
        p->render(l.data(), r.data(), 4800);
        check(l == r, "disabled doubleMode renders identical L/R mono jack output");

        // Setting only amp.doubleMode = true (while c.doubleMode remains false) must persist on repeated setControls.
        auto pAmp = makePerformer();
        auto ampOnly = pAmp->controls();
        ampOnly.doubleMode = false;
        ampOnly.amp.doubleMode = true;
        pAmp->setControls(ampOnly);
        pAmp->setControls(ampOnly);
        check(pAmp->controls().doubleMode && pAmp->controls().amp.doubleMode,
              "setting only amp.doubleMode persists across repeated setControls calls");
    }

    // 3. Single reset() during active palm-muted ring and sustain lift is bit-exact against a fresh instance.
    {
        auto dirty = makePerformer();
        dirty->noteOn(0, 57, 100);
        dirty->modWheel(0.7);
        std::vector<float> tmp(12000);
        dirty->render(tmp.data(), 12000);
        dirty->reset();
        dirty->noteOn(0, 45, 100);
        std::vector<float> yDirty(12000), yFresh(12000);
        dirty->render(yDirty.data(), 12000);

        auto fresh = makePerformer();
        fresh->noteOn(0, 45, 100);
        fresh->render(yFresh.data(), 12000);
        check(yDirty == yFresh, "single reset after active palm mute is bit-exact with fresh instance");

        // Single reset during sustain release / openJoinPending with pitch bend + modWheel is bit-exact against fresh.
        dirty->reset();
        dirty->sustain(true);
        dirty->modWheel(0.7);
        dirty->pitchBend(0, 0.75);
        dirty->noteOn(0, 57, 100);
        dirty->render(tmp.data(), 4800);
        dirty->noteOff(0, 57);
        dirty->render(tmp.data(), 2400);
        dirty->sustain(false);
        dirty->render(tmp.data(), 1200);
        dirty->reset();
        dirty->noteOn(0, 50, 100);
        dirty->render(yDirty.data(), 12000);

        auto freshB = makePerformer();
        freshB->noteOn(0, 50, 100);
        freshB->render(yFresh.data(), 12000);
        check(yDirty == yFresh, "single reset during sustain lift/openJoin with bend is bit-exact with fresh instance");
    }

    // 4. Silence drain and re-entry: muted note drains to zero motion and retriggers cleanly.
    {
        auto p = makePerformer();
        p->noteOn(0, 40, 100);
        render(*p, 0.15);
        p->noteOn(0, StratPerformer::dampKey, 127);
        p->noteOff(0, 40);
        const auto tail = render(*p, 2.0);
        double latePeak = 0.0;
        for (size_t i = tail.size() - 4800; i < tail.size(); ++i)
            latePeak = std::max(latePeak, static_cast<double>(std::abs(tail[i])));
        check(latePeak < 1.0e-5, "damped performer drains to silence");
        p->noteOn(0, 40, 100);
        const auto re = render(*p, 0.15);
        double rePeak = 0.0;
        for (float v : re)
            rePeak = std::max(rePeak, static_cast<double>(std::abs(v)));
        check(rePeak > 1.0e-2 && std::isfinite(rePeak), "performer retriggers cleanly after silence drain");
    }
}

// Double's two takes never land together: at each note one guitar, drawn at
// random, starts 1 to 5 ms after the other (StratPerformer::noteOn), and a
// note shorter than that still sounds on both and lets go of both.
void testDoubleLateGuitar()
{
    auto p = makePerformer();
    auto c = p->controls();
    c.doubleMode = true; // amp off: the main guitar on the left, the double on the right
    p->setControls(c);
    const auto onset = [](const std::vector<float>& x) {
        for (size_t i = 0; i < x.size(); ++i)
            if (std::abs(x[i]) > 1.0e-4f)
                return static_cast<double>(i);
        return -1.0;
    };
    bool leftLate = false, rightLate = false, inRange = true;
    for (int k = 0; k < 12; ++k)
    {
        p->noteOn(0, 57, 96);
        std::vector<float> l(4800), r(4800);
        p->render(l.data(), r.data(), 4800);
        const double lagMs = (onset(l) - onset(r)) * 1000.0 / rate;
        leftLate = leftLate || lagMs > 0.0;
        rightLate = rightLate || lagMs < 0.0;
        inRange = inRange && std::abs(lagMs) > 0.7 && std::abs(lagMs) < 5.5;
        p->noteOff(0, 57);
        std::vector<float> tl(24000), tr(24000);
        p->render(tl.data(), tr.data(), 24000);
    }
    check(inRange, "Double: the late guitar starts 1 to 5 ms after the other");
    check(leftLate && rightLate, "Double: either guitar may be the late one");

    // A note released before its late guitar has started still sounds on
    // both sides, then both let go.
    p->allNotesOff();
    std::vector<float> l(9600), r(9600);
    p->render(l.data(), r.data(), 9600);
    p->noteOn(0, 64, 100);
    p->render(l.data(), r.data(), 24); // half a millisecond
    p->noteOff(0, 64);
    p->render(l.data(), r.data(), 9600);
    double el = 0.0, er = 0.0;
    for (size_t i = 0; i < l.size(); ++i)
    {
        el += static_cast<double>(l[i]) * l[i];
        er += static_cast<double>(r[i]) * r[i];
    }
    check(el > 0.0 && er > 0.0, "Double: a very short note sounds on both guitars");
    std::vector<float> tail(48000 * 3), tailR(48000 * 3);
    p->render(tail.data(), tailR.data(), static_cast<int>(tail.size()));
    double late = 0.0;
    for (size_t i = tail.size() - 4800; i < tail.size(); ++i)
        late = std::max(late, static_cast<double>(std::max(std::abs(tail[i]), std::abs(tailR[i]))));
    check(late < 1.0e-3, "Double: a very short note lets go of both guitars");
}

void testChugAttackAndLowEnd()
{
    namespace rigs = protocodus::dsp::rigs;
    const auto bandDb = [](const std::vector<float>& x, double t0, double dur, int fLo, int fHi) {
        double pwr = 0.0;
        const double step = std::max(20.0, 1.0 / dur);
        for (double f = fLo; f <= fHi; f += step)
            pwr += std::pow(10.0, level(x, t0, dur, f) / 10.0);
        return 10.0 * std::log10(pwr + 1e-30);
    };

    // 1. Heavy dry E2 palm chug: low-end body dominates settled 1000-2200 Hz comb band,
    //    natural peak-to-body crest (no detached click spike), and strong body retention vs open.
    {
        auto renderDryE2 = [](double wheel) {
            auto p = makePerformer();
            auto c = p->controls();
            c.circuit.position = electry::StratCircuit::Position::bridge;
            c.pickMetres = 0.056;
            c.pick = 0.94;
            c.oversampling = 2;
            p->setControls(c);
            p->modWheel(wheel);
            p->noteOn(0, 31, 100);
            p->noteOff(0, 31);
            p->noteOn(0, 40, 118);
            return render(*p, 0.12, 64);
        };
        const auto dry = renderDryE2(0.95);
        const auto dryOpen = renderDryE2(0.0);
        const double lo = bandDb(dry, 0.015, 0.080, 60, 240);
        const double mid = bandDb(dry, 0.015, 0.080, 1000, 2200);
        double pkAtk = 0.0;
        for (int i = 0; i < static_cast<int>(0.015 * rate); ++i)
            pkAtk = std::max(pkAtk, static_cast<double>(std::abs(dry[static_cast<size_t>(i)])));
        const double rmsBody = std::sqrt(energy(dry, 0.015, 0.045) / (0.045 * rate) + 1e-30);
        const double rmsOpenBody = std::sqrt(energy(dryOpen, 0.015, 0.045) / (0.045 * rate) + 1e-30);
        const double pkToBodyDb = 20.0 * std::log10((pkAtk + 1e-30) / (rmsBody + 1e-30));
        const double bodyDropDb = 20.0 * std::log10((rmsBody + 1e-30) / (rmsOpenBody + 1e-30));
        std::printf("Dry E2 chug (15-95ms): 60-240=%.1f dB, 1-2.2k=%.1f dB (diff %.1f dB) | pk-body=%.1f dB, bodyVsOpen=%.1f dB\n",
                    lo, mid, mid - lo, pkToBodyDb, bodyDropDb);
        check(mid - lo <= -15.0, "dry E2 palm chug suppresses 1-2.2 kHz comb buzz");
        check(pkToBodyDb <= 21.5, "dry E2 palm chug avoids detached pick-click spike");
        check(bodyDropDb >= -9.0, "dry E2 palm chug retains body energy to drive high-gain preamps");
    }

    // 2. Distorted CaliforniaLead + Modern412 E2 chug: crisp attack, deep low-end, clean body.
    {
        auto p = makePerformer();
        auto c = p->controls();
        c.circuit.position = electry::StratCircuit::Position::bridge;
        c.pickMetres = 0.056;
        c.pick = 0.94;
        c.oversampling = 2;
        c.amp.on = true;
        c.amp.cabinetOn = true;
        c.amp.amp = rigs::Amp::CaliforniaLead;
        c.amp.cabinet = rigs::Cabinet::Modern412;
        c.amp.controls = {2, 0.71, 0.62, 0.30, 0.62, 0.60, 0.66, 0.5};
        c.amp.mics[0] = {true, 5, 0.045, 0.03, 0.30, 0.90, -0.95, false};
        c.amp.mics[1] = {false, 6, 0.0, 0.03, 0.0, 1.0, 0.0, false};
        c.amp.room = 0.0;
        c.amp.oversampling = 2;
        p->setControls(c);
        p->reset();
        p->modWheel(0.95);
        render(*p, 0.10, 64);
        p->noteOn(0, 31, 100);
        p->noteOff(0, 31);
        p->noteOn(0, 40, 118);
        const auto ampOut = render(*p, 0.12, 64);
        const double atkHi = bandDb(ampOut, 0.0, 0.012, 2000, 6500);
        const double atkTot = bandDb(ampOut, 0.0, 0.012, 50, 8000);
        const double fundLo = bandDb(ampOut, 0.015, 0.080, 60, 120);
        const double bodyLo = bandDb(ampOut, 0.015, 0.080, 60, 240);
        const double bodyMid = bandDb(ampOut, 0.015, 0.080, 1000, 2200);
        const double bodyMidHigh = bandDb(ampOut, 0.015, 0.080, 450, 4500);
        const double bodyTot = bandDb(ampOut, 0.015, 0.080, 50, 8000);
        std::printf("Amp E2 chug: atk2-6.5k=%+.1f dB | 60-120=%+.1f dB 1-2.2k-vs-lo=%+.1f dB 450-4.5k=%+.1f dB\n",
                    atkHi - atkTot, fundLo - bodyTot, bodyMid - bodyLo, bodyMidHigh - bodyTot);
        check(atkHi - atkTot > -12.0, "distorted E2 chug attack carries clear 2-6.5 kHz plectrum snap");
        check(fundLo - bodyTot >= -15.5, "distorted E2 chug preserves 60-120 Hz low-end weight");
        check(bodyMid - bodyLo <= -14.0, "distorted E2 chug keeps 1-2.2 kHz body clean below low end");
        check(bodyMidHigh - bodyTot >= -18.5, "distorted E2 chug preserves saturated mid/high grind");
    }

    // 3. Monotonic pick-position clearance under palm mute + preserved open-wheel stroke.
    {
        auto renderPos = [](double wheel, double pickMetres) {
            auto p = makePerformer();
            auto c = p->controls();
            c.circuit.position = electry::StratCircuit::Position::bridge;
            c.pickMetres = pickMetres;
            p->setControls(c);
            p->modWheel(wheel);
            p->noteOn(0, 40, 110);
            return render(*p, 0.06, 64);
        };
        const auto nearBridge = renderPos(0.95, 0.035);
        const auto midBridge = renderPos(0.95, 0.075);
        const auto farBridge = renderPos(0.95, 0.120);
        const double eNear = bandDb(nearBridge, 0.005, 0.045, 80, 200);
        const double eMid = bandDb(midBridge, 0.005, 0.045, 80, 200);
        const double eFar = bandDb(farBridge, 0.005, 0.045, 80, 200);
        std::printf("Palm pickMetres low-band (35/75/120 mm): %.2f / %.2f / %.2f dB\n", eNear, eMid, eFar);
        check(eNear < eMid && eMid < eFar, "pickMetres stays strictly monotonic under palm mute");

        const auto openA = renderPos(0.0, 0.109);
        const auto openB = renderPos(0.0, 0.109);
        check(openA == openB && energy(openA, 0.0, 0.06) > 1e-4, "unmuted wheel=0 stroke remains deterministic and full");
    }
}

void testPhase23PerformerFixes()
{
    // 1. Oldest-order duplicate noteOff releases the earlier note first.
    {
        auto p = makePerformer();
        p->noteOn(0, 64, 90, 5); // older on high E
        render(*p, 0.02);
        p->noteOn(0, 64, 90, 4); // newer on B fret 5
        render(*p, 0.02);
        p->noteOff(0, 64);
        render(*p, 0.01);
        check(p->stringNote(5) == -1 && p->stringNote(4) == 64,
              "duplicate noteOff releases oldest active string first");
    }

    // 2. MPE member-channel pitch bend bypasses fingerBendWheel slew.
    {
        auto p = makePerformer();
        auto c = p->controls();
        c.fingerBendWheel = true;
        p->setControls(c);
        p->noteOn(2, 67, 100);
        render(*p, 0.02);
        p->pitchBend(2, 0.5); // saturates MPE member bend clamp (4 semitones)
        render(*p, 0.002);    // < 14 ms wheel smoothing
        int bendStr = -1;
        for (int s = 0; s < electry::StratEngine::stringCount; ++s)
            if (p->stringNote(s) == 67)
                bendStr = s;
        check(bendStr >= 0 && p->engine().bridge().bendRatio(bendStr) > 1.25,
              "MPE member-channel bend bypasses fingerWheel slew immediately");
    }

    // 3. Double-stop bend containing 86..87 places both strings instead of dropping top note.
    {
        auto p = makePerformer();
        p->noteOn(0, 30, 100); // Bend (+2)
        render(*p, 0.002);
        p->noteOn(0, 79, 95);
        p->noteOn(0, 87, 95);
        render(*p, 0.02);
        check(p->stringNote(4) == 79 && p->stringNote(5) == 87 && p->stringFret(5) == 21,
              "double-stop with note 87 in Bend places both strings properly");

        p->reset();
        p->noteOn(0, 38, 100); // Half bend (+1)
        render(*p, 0.002);
        p->noteOn(0, 76, 95);
        p->noteOn(0, 86, 95);
        render(*p, 0.02);
        check(p->stringNote(4) == 76 && p->stringNote(5) == 86 && p->stringFret(5) == 21,
              "double-stop with note 86 in Half bend places both strings properly");
    }

    // 4. Turning lookahead off flushes distinct timestamps without merging or cancelling strokes,
    //    and 0-length delayed notes do not leave prepared fingers stuck.
    {
        auto p = makePerformer();
        auto c = p->controls();
        c.lookahead = true;
        p->setControls(c);
        p->noteOn(0, 52, 95);
        render(*p, 0.015);
        p->noteOff(0, 52);
        render(*p, 0.005);
        p->noteOn(0, 57, 95);
        c.lookahead = false;
        p->setControls(c);
        render(*p, 0.01);
        int note57Str = -1;
        for (int s = 0; s < electry::StratEngine::stringCount; ++s)
            if (p->stringNote(s) == 57)
                note57Str = s;
        check(p->stringNote(2) != 52 && note57Str >= 0,
              "turning lookahead off flushes queued timestamps sequentially");

        // 0-length delayed note under lookahead leaves string free/open.
        auto p0 = makePerformer();
        p0->setControls(c);
        c.lookahead = true;
        p0->setControls(c);
        p0->noteOn(0, 62, 100);
        p0->noteOff(0, 62);
        render(*p0, 0.08);
        bool anyHeld = false;
        for (int s = 0; s < electry::StratEngine::stringCount; ++s)
            anyHeld = anyHeld || p0->stringNote(s) >= 0;
        check(!anyHeld, "0-length delayed note under lookahead leaves no hung note or finger");
    }

    // 5. Queued MidiKind::pedal release in lookahead prepareNotes lets finger release & prepare next note.
    {
        auto p = makePerformer();
        auto c = p->controls();
        c.lookahead = true;
        p->setControls(c);
        p->sustain(true);
        p->noteOn(0, 52, 95, 2);
        render(*p, 0.06);
        p->noteOff(0, 52);
        p->sustain(false); // queued in delayed before next note
        p->noteOn(0, 55, 95, 2);
        const auto y = render(*p, 0.12);
        check(p->stringNote(2) == 55 && energy(y, 0.06, 0.05) > 0.0,
              "queued sustain-off in lookahead allows next note on same string cleanly");
    }

    // 6. Oversampling switch preserves slot-1 touch/damp damper; pre-prepare masterTune syncs Double.
    {
        auto p = std::make_unique<StratPerformer>();
        p->setMasterTune(50.0);
        p->prepare(rate);
        auto c = p->controls();
        c.doubleMode = true;
        p->setControls(c);
        p->noteOn(0, 40, 90, 0);
        render(*p, 0.02);
        const double expectedHz = tunedHz(0) * std::pow(2.0, 50.0 / 1200.0);
        check(std::abs(p->engine().fundamentalHz(0) - expectedHz) < 0.5,
              "pre-prepare setMasterTune persists into prepare");

        auto damped = makePerformer();
        auto undamped = makePerformer();
        damped->noteOn(0, 34, 100); // Damp all strings
        render(*damped, 0.01);
        auto cd = damped->controls();
        cd.oversampling = 2;
        damped->setControls(cd);
        auto cu = undamped->controls();
        cu.oversampling = 2;
        undamped->setControls(cu);
        damped->noteOn(0, 40, 100, 0);
        undamped->noteOn(0, 40, 100, 0);
        const auto yD = render(*damped, 0.15);
        const auto yU = render(*undamped, 0.15);
        check(energy(yD, 0.04, 0.10) < 0.02 * energy(yU, 0.04, 0.10),
              "oversampling switch preserves active slot-1 damping");
    }

    // 7. micInvert snap on wake produces opposite polarity without zero-crossing dip.
    {
        auto pJack = makePerformer();
        auto pNormal = makePerformer();
        auto pInv = makePerformer();
        auto cn = pNormal->controls();
        cn.micLevel = 1.0;
        pNormal->setControls(cn);
        auto ci = pInv->controls();
        ci.micLevel = 0.0;
        ci.micInvert = true;
        pInv->setControls(ci);
        render(*pInv, 0.02); // stay idle with micInvert true
        ci.micLevel = 1.0;
        pInv->setControls(ci);
        pJack->noteOn(0, 40, 100, 0);
        pNormal->noteOn(0, 40, 100, 0);
        pInv->noteOn(0, 40, 100, 0);
        const auto yJ = render(*pJack, 0.04);
        const auto yN = render(*pNormal, 0.04);
        const auto yI = render(*pInv, 0.04);
        double dot = 0.0, normSq = 0.0;
        for (size_t i = 0; i < yN.size(); ++i)
        {
            const double mn = static_cast<double>(yN[i]) - yJ[i];
            const double mi = static_cast<double>(yI[i]) - yJ[i];
            dot += mn * mi;
            normSq += mn * mn;
        }
        check(normSq > 0.0 && dot < -0.95 * normSq,
              "micInvert snapped on wake inverts mic output immediately without flip fade");
    }

    // 8. MPE member pitchBend takes effect even when `now % 32 != 0` and vibrato cancel restores unity.
    {
        auto p = makePerformer();
        p->noteOn(2, 67, 100);
        // Advance 1000 samples so `now % 32 == 8` (never landing on multiple of 32 with 512-sample blocks).
        std::vector<float> dummyL(1000), dummyR(1000);
        p->render(dummyL.data(), dummyR.data(), 1000);
        p->pitchBend(2, 0.5);
        std::vector<float> bL(512), bR(512);
        p->render(bL.data(), bR.data(), 512);
        int s = -1;
        for (int i = 0; i < electry::StratEngine::stringCount; ++i)
            if (p->stringNote(i) == 67)
                s = i;
        check(s >= 0 && std::abs(p->engine().bridge().bendRatio(s) - std::pow(2.0, 4.0 / 12.0)) < 1e-3,
              "MPE bend updates on non-multiple-of-32 block boundaries");

        // Latched vibrato cancelled back to sustain while `now % 32 != 0` must restore unity pitch.
        auto pVib = makePerformer();
        pVib->noteOn(0, 67, 100);
        pVib->noteOn(0, 29, 100); // Vibrato keyswitch (F0)
        pVib->noteOff(0, 29);
        pVib->render(dummyL.data(), dummyR.data(), 1000);
        pVib->noteOn(0, 24, 100); // Sustain keyswitch (C0)
        pVib->noteOff(0, 24);
        pVib->render(bL.data(), bR.data(), 512);
        pVib->render(bL.data(), bR.data(), 512);
        int sv = -1;
        for (int i = 0; i < electry::StratEngine::stringCount; ++i)
            if (pVib->stringNote(i) == 67)
                sv = i;
        check(sv >= 0 && std::abs(pVib->engine().bridge().bendRatio(sv) - 1.0) < 0.01,
              "cancelling latched vibrato restores zero bend across power-of-2 blocks");
    }

    // 9. micInvert == true still sends signal to micRoom when micRoom > 0.
    {
        auto pNorm = makePerformer();
        auto pInv = makePerformer();
        auto cn = pNorm->controls();
        cn.micAmp = 0.0;
        cn.micCab = 0.0;
        cn.micLevel = 0.0;
        cn.micRoom = 1.0;
        pNorm->setControls(cn);
        auto ci = cn;
        ci.micInvert = true;
        pInv->setControls(ci);
        pNorm->noteOn(0, 40, 100, 0);
        pInv->noteOn(0, 40, 100, 0);
        const auto yN = render(*pNorm, 0.12);
        const auto yI = render(*pInv, 0.12);
        check(energy(yI, 0.01, 0.10) > 0.5 * energy(yN, 0.01, 0.10),
              "micInvert still drives micRoom on settled fast path");
    }

    // 10. Pre-prepare modWheel does not emit NaN/divide-by-zero; disabling lookahead releases prepared state.
    {
        auto unprepped = std::make_unique<StratPerformer>();
        unprepped->modWheel(0.8);
        auto p = makePerformer();
        auto c = p->controls();
        c.lookahead = true;
        c.doubleMode = true;
        p->setControls(c);
        p->noteOn(0, 52, 95);
        render(*p, 0.002); // allow prepareNotes to fret ahead of due
        c.lookahead = false;
        p->setControls(c);
        const auto y = render(*p, 0.06);
        bool finite = true;
        for (float v : y)
            if (!std::isfinite(v))
                finite = false;
        check(finite, "turning lookahead off cleanly handles prepared state");
    }

    // 11. vibratoPhase continues advancing on held fretted notes so immediate aftertouch vibrato applies at trigger.
    {
        auto renderAftertouchCase = [&](bool withPressure) {
            auto p = makePerformer();
            p->noteOn(0, 48, 100);
            std::vector<float> a(static_cast<size_t>(45 * 64)), aR(static_cast<size_t>(45 * 64));
            p->render(a.data(), aR.data(), 45 * 64);
            if (withPressure)
                p->channelPressure(1.0);
            std::vector<float> one(1), oneR(1);
            p->render(one.data(), oneR.data(), 1);
            p->noteOff(0, 48);
            std::vector<float> b(static_cast<size_t>(90 * 64)), bR(static_cast<size_t>(90 * 64));
            p->render(b.data(), bR.data(), 90 * 64);
            a.push_back(one[0]);
            a.insert(a.end(), b.begin(), b.end());
            return a;
        };
        const auto base = renderAftertouchCase(false);
        const auto wet = renderAftertouchCase(true);
        double sum = 0.0;
        for (size_t i = 0; i < base.size(); ++i)
        {
            const double d = static_cast<double>(base[i]) - static_cast<double>(wet[i]);
            sum += d * d;
        }
        const double rms = std::sqrt(sum / static_cast<double>(base.size()));
        check(rms > 1e-4, "channelPressure applied right before noteOff modulates held fretted string");
    }
}

void testCloseChugAndMuteVariety()
{
    const auto bandPower = [](const std::vector<float>& x, double t0, double dur, int fLo, int fHi) {
        double pwr = 0.0;
        const double step = std::max(25.0, 1.0 / dur);
        for (double f = fLo; f <= fHi; f += step)
            pwr += std::pow(10.0, level(x, t0, dur, f) / 10.0);
        return 10.0 * std::log10(pwr + 1e-30);
    };
    const auto cosineCorr = [](const std::vector<float>& a, const std::vector<float>& b) {
        const size_t n = std::min(a.size(), b.size());
        double dot = 0.0, na = 0.0, nb = 0.0;
        for (size_t i = 0; i < n; ++i)
        {
            const double va = a[i], vb = b[i];
            dot += va * vb;
            na += va * va;
            nb += vb * vb;
        }
        return dot / std::max(std::sqrt(na * nb), 1e-30);
    };
    const auto diffCosineCorr = [](const std::vector<float>& a, const std::vector<float>& b, size_t samples) {
        const size_t n = std::min(samples, std::min(a.size(), b.size()));
        double dot = 0.0, na = 0.0, nb = 0.0;
        for (size_t i = 1; i < n; ++i)
        {
            const double da = static_cast<double>(a[i]) - a[i - 1];
            const double db = static_cast<double>(b[i]) - b[i - 1];
            dot += da * db;
            na += da * da;
            nb += db * db;
        }
        return dot / std::max(std::sqrt(na * nb), 1e-30);
    };

    // 1. Consecutive rapid dry E2 chugs (105 ms spacing, playerNoise = 0.0) exhibit genuine
    //    stroke-to-stroke waveform and high/low-band timbral variety while remaining deterministic.
    const auto runRapidChugs = [&](int blockSize) {
        auto p = makePerformer();
        auto c = p->controls();
        c.circuit.position = electry::StratCircuit::Position::bridge;
        c.pickMetres = 0.056;
        c.pick = 0.94;
        c.playerNoise = 0.0;
        c.oversampling = 2;
        p->setControls(c);
        p->modWheel(0.95);
        p->noteOn(0, 31, 100); // DOWN
        p->noteOff(0, 31);
        std::vector<std::vector<float>> hits;
        for (int k = 0; k < 8; ++k)
        {
            p->noteOn(0, 40, 116, 0);
            auto seg = render(*p, 0.090, blockSize);
            p->noteOff(0, 40);
            render(*p, 0.015, blockSize);
            hits.push_back(std::move(seg));
        }
        return hits;
    };
    const auto chugs64 = runRapidChugs(64);
    const auto chugs251 = runRapidChugs(251);
    check(chugs64 == chugs251, "rapid chug variety is deterministic across host block sizes");
    double corrSum = 0.0, maxDiffCorr = -1.0;
    int corrCount = 0;
    double minHi = 1e9, maxHi = -1e9, minLo = 1e9, maxLo = -1e9;
    const size_t atkSamples = static_cast<size_t>(0.035 * rate);
    for (size_t k = 1; k < chugs64.size(); ++k)
    {
        if (k >= 2)
        {
            corrSum += std::abs(cosineCorr(chugs64[k - 1], chugs64[k]));
            ++corrCount;
            maxDiffCorr = std::max(maxDiffCorr, std::abs(diffCosineCorr(chugs64[k - 1], chugs64[k], atkSamples)));
        }
        const double lo = bandPower(chugs64[k], 0.005, 0.070, 60, 130);
        const double hi = bandPower(chugs64[k], 0.000, 0.035, 1400, 5000);
        minLo = std::min(minLo, lo);
        maxLo = std::max(maxLo, lo);
        minHi = std::min(minHi, hi);
        maxHi = std::max(maxHi, hi);
    }
    const double meanCorr = corrSum / std::max(corrCount, 1);
    std::printf("Close dry E2 chugs (105ms, PF=0): mean|corr|=%.3f, maxDiff|corr|=%.3f, hiRange=%.2f dB, loRange=%.2f dB\n",
                meanCorr, maxDiffCorr, maxHi - minHi, maxLo - minLo);
    check(meanCorr < 0.90 && maxDiffCorr < 0.90,
          "consecutive close dry chugs do not repeat identical waveforms or attack transients");
    check((maxHi - minHi) > 2.0 && (maxLo - minLo) > 1.5,
          "consecutive close dry chugs show audible spectral and attack variety");

    // 2. Close follow-up chug (90 ms gap) differs audibly from wide-spaced chug (450 ms gap)
    //    at identical MIDI velocity and modWheel.
    const auto followChug = [&](double gapSec) {
        auto p = makePerformer();
        auto c = p->controls();
        c.circuit.position = electry::StratCircuit::Position::bridge;
        c.pickMetres = 0.056;
        c.pick = 0.94;
        c.playerNoise = 0.0;
        p->setControls(c);
        p->modWheel(0.95);
        p->noteOn(0, 31, 100);
        p->noteOff(0, 31);
        p->noteOn(0, 40, 116, 0);
        render(*p, 0.060);
        p->noteOff(0, 40);
        render(*p, gapSec - 0.060);
        p->noteOn(0, 40, 116, 0);
        return render(*p, 0.080);
    };
    const auto chugClose = followChug(0.090);
    const auto chugWide = followChug(0.550);
    double diffSum = 0.0, wideSum = 0.0;
    for (size_t i = 0; i < chugClose.size(); ++i)
    {
        const double d = static_cast<double>(chugClose[i]) - chugWide[i];
        diffSum += d * d;
        wideSum += static_cast<double>(chugWide[i]) * chugWide[i];
    }
    const double relProxDb = 10.0 * std::log10((diffSum + 1e-24) / (wideSum + 1e-24));
    std::printf("Close (90ms) vs wide (550ms) E2 chug relative diff: %.1f dB\n", relProxDb);
    check(relProxDb > -18.0, "close chug proximity produces an audible difference vs wide spacing");

    // 3. Consecutive Dead notes (KS 25) and Damp notes (KS 34) with playerNoise = 0.0 carry clear
    //    timbre variety and proximity impact while keeping fundamental suppressed.
    for (const int ks : {25, 34})
    {
        auto p = makePerformer();
        auto c = p->controls();
        c.circuit.position = electry::StratCircuit::Position::bridge;
        c.pick = 0.90;
        c.playerNoise = 0.0;
        p->setControls(c);
        p->noteOn(0, 31, 100);
        p->noteOff(0, 31);
        if (ks == 25)
        {
            p->noteOn(0, 25, 100);
            p->noteOff(0, 25);
        }
        else
            p->noteOn(0, 34, 100);

        std::vector<std::vector<float>> mutes;
        for (int k = 0; k < 6; ++k)
        {
            p->noteOn(0, 42, 110, 0);
            auto seg = render(*p, 0.075);
            p->noteOff(0, 42);
            render(*p, 0.020);
            mutes.push_back(std::move(seg));
        }
        double muteHiMin = 1e9, muteHiMax = -1e9, mutePkMin = 1e9, mutePkMax = -1e9;
        double muteDiffCorrSum = 0.0, muteSpecDistSum = 0.0;
        int mutePairCount = 0;
        std::vector<double> prevSpec;
        for (size_t k = 1; k < mutes.size(); ++k)
        {
            std::vector<double> spec;
            for (int f = 150; f <= 5000; f += 150)
                spec.push_back(std::pow(10.0, level(mutes[k], 0.0, 0.035, static_cast<double>(f)) / 20.0));
            if (k >= 2)
            {
                muteDiffCorrSum += std::abs(diffCosineCorr(mutes[k - 1], mutes[k], atkSamples));
                double dot = 0.0, na = 0.0, nb = 0.0;
                for (size_t b = 0; b < spec.size(); ++b)
                {
                    dot += prevSpec[b] * spec[b];
                    na += prevSpec[b] * prevSpec[b];
                    nb += spec[b] * spec[b];
                }
                muteSpecDistSum += 1.0 - std::clamp(dot / std::max(std::sqrt(na * nb), 1e-30), -1.0, 1.0);
                ++mutePairCount;
            }
            prevSpec = std::move(spec);
            const double hi = bandPower(mutes[k], 0.0, 0.040, 1200, 5000);
            double pkVal = 0.0;
            for (int i = 0; i < static_cast<int>(0.025 * rate); ++i)
                pkVal = std::max(pkVal, static_cast<double>(std::abs(mutes[k][static_cast<size_t>(i)])));
            const double pkDb = 20.0 * std::log10(std::max(pkVal, 1e-12));
            muteHiMin = std::min(muteHiMin, hi);
            muteHiMax = std::max(muteHiMax, hi);
            mutePkMin = std::min(mutePkMin, pkDb);
            mutePkMax = std::max(mutePkMax, pkDb);
        }
        const double muteMeanDiffCorr = muteDiffCorrSum / std::max(mutePairCount, 1);
        const double muteMeanSpecDist = muteSpecDistSum / std::max(mutePairCount, 1);
        const double fBleed = bandPower(mutes.back(), 0.025, 0.045, 70, 120);
        const double atkHi = bandPower(mutes.back(), 0.0, 0.025, 1200, 5000);
        std::printf("Close mutes KS=%d: meanDiff|corr|=%.3f, specDist=%.4f, hiRange=%.2f dB, pkRange=%.2f dB, bleed-atk=%.1f dB\n",
                    ks, muteMeanDiffCorr, muteMeanSpecDist, muteHiMax - muteHiMin, mutePkMax - mutePkMin, fBleed - atkHi);
        check(muteMeanDiffCorr < 0.80 && muteMeanSpecDist >= 0.015
                  && (muteHiMax - muteHiMin) > 2.0 && (mutePkMax - mutePkMin) > 0.8 && fBleed < atkHi,
              "consecutive close mutes vary cleanly while keeping pitch damped");
    }
}

int main()
{
    testHandContinuity();
    testFingerWheel();
    testTeleWheel();
    testFloatingWheel();
    testChordShapes();
    testStrums();
    testPickTiming();
    testStrokeKeys();
    testNewNoteOwnsAQueuedString();
    testReleasedChordCancelsLatePick();
    testFirstUpstrokePickPosition();
    testGestureBoundsAtEveryHostRate();
    testFingerKey();
    testPlainPickDecay();
    testShortChordRelease();
    testDampTap();
    testDampAll();
    testReleaseAndPedal();
    testStrumHoldsTheShape();
    testChordChangeShapes();
    testRestingHand();
    testReleaseLift();
    testLegatoAndSlide();
    testArticulationsTogether();
    testBackToBackLegato();
    testSoloStrings();
    testResetRestoresOpenStrings();
    testResetForgetsHeldKeys();
    testAllNotesOffEndsThePhrase();
    testPlayableKeys();
    testMasterTune();
    testGestureKeys();
    testTabbedOctaveHarmonic();
    testQueuedStrokeHand();
    testHarmonicStrum();
    testHarmonics();
    testPinch();
    testPalm();
    testPalmPickAttack();
    testPalmContact();
    testMutedRun();
    testDistortedPalmMutes();
    testWheelAndPressure();
    testDeadNotes();
    testArmAndBends();
    testTunedAtTheOrdinaryStroke();
    testTilt();
    testScatter();
    testBlockPartition();
    testLookahead();
    testFrettingHandScatter();
    testReleaseNoise();
    testReleaseBrushTiming();
    testReleaseScatter();
    testPlayerNoise();
    testLookaheadAndEventInvariants();
    testRubStopsOnInterrupt();
    testOpenPullOffAndBentLegato();
    testConnectedLookaheadFretNoise();
    testPickEdgeCases();
    testAllControlsAndKeyswitchesHaveSoundImpact();
    testInterruptedSlideTuning();
    testEveryFingering();
    testAllTonesTuned();
    testMutedPlainStrings();
    testPerformerStateFixes();
    testArticulationAndPickBalance();
    testFrettedReleaseClean();
    testBiomechanicalHandAndErgonomics();
    testRapidFrettedToOpenAndLookaheadChordAttack();
    testDownUpStrokeBalance();
    testLookaheadPreservesReleaseMute();
    testRapidRepluckStaysControlled();
    testRealismUpgrades();
    testRenderNullAndEmptyGuards();
    testArticulationTiming();
    testSpringReverbAndSingleMonoMic();
    testDoubleJoinsGesture();
    testDoubleKeyswitchTiming();
    testDoubleMode();
    testStringMicAdds();
    testStringMicSends();
    testStringMicFollowsAmpDelay();
    testDoubleLateGuitar();
    testVibratoResetDoubleToggleAndSilenceReentry();
    testPhase23PerformerFixes();
    testChugAttackAndLowEnd();
    testCloseChugAndMuteVariety();
    if (failures == 0)
        std::printf("StratPerformer: all checks passed\n");
    return failures == 0 ? 0 : 1;
}
