// The amp in Electry's output (StratAmp): off, both sides are the jack's
// sound bit for bit, as before the amp; on, two microphones placed apart
// give two different sides; switching it on and off crosses over without a
// step; the sound is the same however the host cuts its blocks; a reset
// while it plays leaves nothing that is not a number; and it hears the jack
// at a Strat's own volts. The amp's own
// circuits, cabinets and microphones are ProtocodusDSP's (its Rigs suite).
#include "DSP/StratPerformer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <limits>
#include <memory>
#include <vector>

namespace
{
using electry::StratControls;
using electry::StratPerformer;

int failures = 0;

void check(bool condition, const char* what)
{
    if (!condition)
    {
        ++failures;
        std::printf("FAIL: %s\n", what);
    }
}

constexpr double rate = 48000.0;

struct Stereo
{
    std::vector<float> left, right;
};

std::unique_ptr<StratPerformer> makePerformer(const StratControls& controls)
{
    auto p = std::make_unique<StratPerformer>();
    p->prepare(rate);
    p->setControls(controls);
    return p;
}

Stereo render(StratPerformer& p, double seconds, int block = 480)
{
    Stereo out;
    out.left.resize(static_cast<size_t>(seconds * rate));
    out.right.resize(out.left.size());
    for (size_t done = 0; done < out.left.size();)
    {
        const int n = static_cast<int>(std::min<size_t>(static_cast<size_t>(block), out.left.size() - done));
        p.render(out.left.data() + done, out.right.data() + done, n);
        done += static_cast<size_t>(n);
    }
    return out;
}

void strum(StratPerformer& p, int velocity = 100)
{
    for (int n : {40, 47, 52, 56, 59, 64})
        p.noteOn(0, n, velocity);
}

double rms(const std::vector<float>& x, size_t from, size_t to)
{
    double sum = 0.0;
    for (size_t i = from; i < to; ++i)
        sum += static_cast<double>(x[i]) * x[i];
    return std::sqrt(sum / static_cast<double>(to - from));
}

float largestStep(const std::vector<float>& x, size_t from, size_t to)
{
    float step = 0.0f;
    for (size_t i = from + 1; i < to; ++i)
        step = std::max(step, std::abs(x[i] - x[i - 1]));
    return step;
}

bool finite(const Stereo& s)
{
    for (size_t i = 0; i < s.left.size(); ++i)
        if (!std::isfinite(s.left[i]) || !std::isfinite(s.right[i]))
            return false;
    return true;
}

StratControls withAmp()
{
    StratControls c;
    c.amp.on = true;
    c.amp.cabinetOn = true;
    c.amp.mics[0].position = 0.02;
    c.amp.mics[0].distance = 0.03;
    c.amp.mics[1].type = 6; // the ribbon
    c.amp.mics[1].distance = 0.3;
    return c;
}

// Off, both sides are the jack's, and the mono render is that jack.
void OffIsTheJack()
{
    const StratControls off;
    auto stereo = makePerformer(off);
    auto mono = makePerformer(off);
    strum(*stereo);
    strum(*mono);
    const Stereo s = render(*stereo, 1.0);
    std::vector<float> m(s.left.size());
    mono->render(m.data(), static_cast<int>(m.size()));
    bool same = true;
    for (size_t i = 0; i < m.size(); ++i)
        same = same && s.left[i] == s.right[i] && s.left[i] == m[i];
    check(same, "with the amp off, both sides are the jack's, bit for bit");
    check(rms(m, 0, m.size()) > 0.05, "and the jack plays");
}

// On, the two microphones hear the cabinet from two places.
void TwoMicrophonesTwoSides()
{
    auto p = makePerformer(withAmp());
    render(*p, 0.2); // past the warm-up
    strum(*p);
    const Stereo s = render(*p, 1.0);
    const double l = rms(s.left, 0, s.left.size()), r = rms(s.right, 0, s.right.size());
    double difference = 0.0;
    for (size_t i = 0; i < s.left.size(); ++i)
        difference += std::pow(static_cast<double>(s.left[i]) - s.right[i], 2.0);
    difference = std::sqrt(difference / static_cast<double>(s.left.size()));
    std::printf("amp on: left %.3f V, right %.3f V RMS, their difference %.3f V\n", l, r, difference);
    check(finite(s), "the amp's output is finite");
    check(l > 0.02 && r > 0.02, "both microphones hear the amp");
    check(difference > 0.1 * std::min(l, r), "two microphones placed apart give two sides");
}

// Switching on and off while a chord rings: no step larger than the
// playing's own.
void SwitchingCrossesOver()
{
    StratControls off = withAmp();
    off.amp.on = false;
    off.amp.cabinetOn = false;
    auto p = makePerformer(off);
    strum(*p);
    const Stereo before = render(*p, 0.3);
    p->setControls(withAmp());
    const Stereo on = render(*p, 0.4);
    p->setControls(off);
    const Stereo after = render(*p, 0.2);
    const float playing = std::max(largestStep(before.left, 0, before.left.size()),
                                   largestStep(on.left, on.left.size() / 2, on.left.size()));
    const float switching = std::max(largestStep(on.left, 0, on.left.size() / 2),
                                     largestStep(after.left, 0, after.left.size()));
    std::printf("switching: largest step %.4f V, the playing's own %.4f V\n", switching, playing);
    check(finite(on) && finite(after), "switching leaves the output finite");
    check(switching <= 1.5f * playing, "switching the amp on and off steps no more than the playing does");
    // Off again, and past the cross-over, both sides are the jack's.
    const Stereo later = render(*p, 0.1);
    bool same = true;
    for (size_t i = 0; i < later.left.size(); ++i)
        same = same && later.left[i] == later.right[i];
    check(same, "switched off, both sides are the jack's again");
}

// The same sound however the host cuts its blocks.
void BlocksDoNotMatter()
{
    auto a = makePerformer(withAmp());
    auto b = makePerformer(withAmp());
    strum(*a);
    strum(*b);
    const Stereo x = render(*a, 0.5, 480), y = render(*b, 0.5, 37);
    bool same = true;
    for (size_t i = 0; i < x.left.size(); ++i)
        same = same && x.left[i] == y.left[i] && x.right[i] == y.right[i];
    check(same, "the amp's output does not depend on the block size");
}

// The amp hears a Strat's own volts: an open E chord at the ordinary stroke,
// read over 4 s from the neck and the middle coils, scaled by
// kAmpVoltsPerJackVolt, gives the geometric mean of Elliott's 76 and 72 mV
// RMS (StratAmp.h) within 0.5 dB.
void AmpHearsAStrat()
{
    double product = 1.0;
    for (const auto position : {electry::StratCircuit::Position::neck, electry::StratCircuit::Position::middle})
    {
        StratControls c;
        c.outputDecibels = 0.0;
        c.circuit.position = position;
        auto p = makePerformer(c);
        for (int n : {40, 47, 52, 56, 59, 64})
            p->noteOn(0, n, 77);
        std::vector<float> x(static_cast<size_t>(4.0 * rate));
        p->render(x.data(), static_cast<int>(x.size()));
        product *= rms(x, 0, x.size());
    }
    const double heard = electry::StratAmp::kAmpVoltsPerJackVolt * std::sqrt(product);
    const double measured = std::sqrt(0.076 * 0.072);
    std::printf("open E chord at the amp: %.1f mV RMS, Elliott's %.1f mV\n", 1e3 * heard, 1e3 * measured);
    check(std::abs(20.0 * std::log10(heard / measured)) < 0.5, "the amp hears a Strat's own volts");
}

// The room's share: none leaves the cabinet alone, with nothing of the
// chord left 0.3 s after the strings are damped where the whole room still
// sounds, and a share changed while a chord rings steps no more than the
// playing does.
void RoomIsAShare()
{
    double tails[2];
    for (const double share : {1.0, 0.0})
    {
        StratControls c = withAmp();
        c.amp.room = share;
        auto p = makePerformer(c);
        render(*p, 0.2); // past the warm-up
        strum(*p);
        render(*p, 0.5);
        p->allNotesOff();
        const Stereo s = render(*p, 0.6);
        check(finite(s), "the room's share leaves the output finite");
        tails[share > 0.5 ? 0 : 1] = rms(s.left, s.left.size() / 2, s.left.size());
    }
    std::printf("room: the tail 0.3 s on %.2e V with the whole room, %.2e V with none\n", tails[0], tails[1]);
    check(tails[1] < 0.1 * tails[0], "with no room, the room's tail is gone");

    StratControls c = withAmp();
    auto p = makePerformer(c);
    render(*p, 0.2);
    strum(*p);
    const Stereo before = render(*p, 0.3);
    c.amp.room = 0.0;
    p->setControls(c);
    const Stereo after = render(*p, 0.3);
    const float playing = largestStep(before.left, before.left.size() / 2, before.left.size());
    const float turning = largestStep(after.left, 0, after.left.size() / 10);
    std::printf("room: turning it off steps %.4f V, the playing's own %.4f V\n", turning, playing);
    check(turning <= 1.5f * playing, "turning the room down steps no more than the playing does");
}

// A reset while the amp plays: finite, and the next chord comes through it.
void ResetWhilePlaying()
{
    auto p = makePerformer(withAmp());
    strum(*p, 127);
    render(*p, 0.5);
    p->reset();
    const Stereo hush = render(*p, 0.2);
    strum(*p);
    const Stereo next = render(*p, 0.5);
    check(finite(hush) && finite(next), "a reset while the amp plays leaves the output finite");
    check(rms(next.left, next.left.size() / 2, next.left.size()) > 0.02, "and the next chord plays through it");
}

void KnobAutomationStaysSmooth()
{
    StratControls c = withAmp();
    c.amp.controls.channel = 1;
    auto p = makePerformer(c);
    render(*p, 0.2);
    strum(*p);
    const Stereo baseline = render(*p, 0.1);
    const float refStep = largestStep(baseline.left, 0, baseline.left.size());

    double worstJump = 0.0;
    for (int step = 0; step < 12; ++step)
    {
        c.amp.controls.gain = (step % 2 == 0) ? 0.95 : 0.15;
        c.amp.controls.treble = (step % 2 == 0) ? 0.90 : 0.10;
        c.amp.controls.presence = (step % 2 == 0) ? 0.90 : 0.10;
        p->setControls(c);
        const Stereo seg = render(*p, 0.015);
        worstJump = std::max<double>(worstJump, largestStep(seg.left, 0, seg.left.size()));
    }
    std::printf("knob sweep: max step %.4f V vs ref %.4f V\n", worstJump, refStep);
    check(finite(baseline) && worstJump <= std::max(0.15, 2.5 * refStep),
          "sweeping amp knobs stays bounded and step-free");
}
void MicVolumePanAndPhase()
{
    StratControls base = withAmp();
    base.amp.mics[0] = {true, 5, 0.0, 0.03, 0.0, 1.0, 0.0, false};
    base.amp.mics[1] = {false, 5, 0.0, 0.03, 0.0, 1.0, 0.0, false};
    base.amp.room = 0.0;

    auto runPair = [&](const StratControls& c) {
        auto p = makePerformer(c);
        render(*p, 0.15);
        strum(*p);
        return render(*p, 0.4);
    };

    const Stereo center = runPair(base);
    double centerDiff = 0.0;
    for (size_t i = 0; i < center.left.size(); ++i)
        centerDiff = std::max(centerDiff, std::abs(static_cast<double>(center.left[i]) - center.right[i]));
    check(centerDiff < 1e-6, "centered single mic feeds both channels equally");

    // Single enabled mic always plays mono (L == R), even with hard pan.
    StratControls panLeftSingle = base;
    panLeftSingle.amp.mics[0].pan = -1.0;
    const Stereo singleLeft = runPair(panLeftSingle);
    double singleMonoDiff = 0.0;
    for (size_t i = 0; i < singleLeft.left.size(); ++i)
        singleMonoDiff = std::max(singleMonoDiff, std::abs(static_cast<double>(singleLeft.left[i]) - singleLeft.right[i]));
    check(rms(singleLeft.left, 0, singleLeft.left.size()) > 0.02 && singleMonoDiff == 0.0,
          "single enabled mic outputs mono on both channels even when panned");

    // With both mics enabled, hard-left pan on L while R is silent/quiet feeds left only.
    StratControls panLeft = base;
    panLeft.amp.mics[0].pan = -1.0;
    panLeft.amp.mics[1] = {true, 5, 0.0, 0.03, 0.0, 0.0, 1.0, false};
    const Stereo leftOnly = runPair(panLeft);
    check(rms(leftOnly.left, 0, leftOnly.left.size()) > 0.02
              && rms(leftOnly.right, 0, leftOnly.right.size()) == 0.0,
          "hard-left mic pan silences right channel");

    StratControls quiet = panLeft;
    quiet.amp.mics[0].volume = 0.5;
    const Stereo halfOut = runPair(quiet);
    const double ratio = rms(halfOut.left, 0, halfOut.left.size()) / rms(leftOnly.left, 0, leftOnly.left.size());
    check(std::abs(ratio - 0.5) < 0.02, "mic volume 0.5 scales output by -6 dB");

    StratControls canceled = base;
    canceled.amp.mics[1] = {true, 5, 0.0, 0.03, 0.0, 1.0, 0.0, true};
    const Stereo nulled = runPair(canceled);
    check(rms(nulled.left, 0, nulled.left.size()) < 1e-4, "identical centered mics with one phase-inverted cancel");
}

void IndependentAmpAndCabinet()
{
    // Amp ON, Cabinet OFF -> mono direct amp signal unaffected by mic toggles.
    StratControls ampOnly = withAmp();
    ampOnly.amp.on = true;
    ampOnly.amp.cabinetOn = false;
    auto pAmp = makePerformer(ampOnly);
    render(*pAmp, 0.2);
    strum(*pAmp);
    const Stereo outAmp = render(*pAmp, 0.6);
    check(finite(outAmp), "amp-only output is finite");
    bool mono = true;
    for (size_t i = 0; i < outAmp.left.size(); ++i)
        mono = mono && outAmp.left[i] == outAmp.right[i];
    check(mono && rms(outAmp.left, 0, outAmp.left.size()) > 0.02, "amp-only is mono direct out");

    // Amp OFF, Cabinet ON -> DI directly through speaker + stereo mics.
    StratControls cabOnly = withAmp();
    cabOnly.amp.on = false;
    cabOnly.amp.cabinetOn = true;
    cabOnly.amp.cabinet = protocodus::dsp::rigs::Cabinet::Modern412;
    auto pCab = makePerformer(cabOnly);
    render(*pCab, 0.2);
    strum(*pCab);
    const Stereo outCab = render(*pCab, 0.6);
    check(finite(outCab), "cab-only output is finite");
    double stereoDiff = 0.0;
    for (size_t i = 0; i < outCab.left.size(); ++i)
        stereoDiff += std::pow(static_cast<double>(outCab.left[i]) - outCab.right[i], 2.0);
    stereoDiff = std::sqrt(stereoDiff / static_cast<double>(outCab.left.size()));
    std::printf("independent modes: ampOnly %.3f V, cabOnly L %.3f V (diff %.3f V)\n",
                rms(outAmp.left, 0, outAmp.left.size()),
                rms(outCab.left, 0, outCab.left.size()), stereoDiff);
    check(rms(outCab.left, 0, outCab.left.size()) > 0.02 && stereoDiff > 0.005,
          "cab-only feeds stereo room and dual microphones");
}

void AmpModelsMicsAndDelaySamples()
{
    std::array<Stereo, 3> ampOuts {};
    const std::array<protocodus::dsp::rigs::Amp, 3> models {
        protocodus::dsp::rigs::Amp::HotRod,
        protocodus::dsp::rigs::Amp::BritishCrunch,
        protocodus::dsp::rigs::Amp::CaliforniaLead
    };
    for (std::size_t i = 0; i < models.size(); ++i)
    {
        StratControls c = withAmp();
        c.amp.amp = models[i];
        c.amp.controls.channel = 1;
        c.amp.controls.gain = 0.65;
        auto p = makePerformer(c);
        const int baselineLatency = StratPerformer{}.latencySamples();
        const int ampLatency = p->latencySamples();
        check(ampLatency >= baselineLatency, "amp stage exposes valid latency");
        render(*p, 0.2);
        strum(*p);
        ampOuts[i] = render(*p, 0.4);
        check(finite(ampOuts[i]) && rms(ampOuts[i].left, 0, ampOuts[i].left.size()) > 0.01,
              "amp model renders finite non-silent output");
    }
    double diff01 = 0.0, diff12 = 0.0;
    for (size_t i = 0; i < ampOuts[0].left.size(); ++i)
    {
        diff01 += std::abs(ampOuts[0].left[i] - ampOuts[1].left[i]);
        diff12 += std::abs(ampOuts[1].left[i] - ampOuts[2].left[i]);
    }
    check(diff01 > 1.0 && diff12 > 1.0, "American, British, and California circuits sound distinct");

    // Verify all 10 mic types (0..9) work including new Large Dynamic (8) and FET Condenser (9).
    std::array<Stereo, 2> newMics {};
    for (int idx = 0; idx < 2; ++idx)
    {
        StratControls c = withAmp();
        c.amp.mics[0].type = 8 + idx;
        c.amp.mics[1].on = false;
        auto p = makePerformer(c);
        render(*p, 0.2);
        strum(*p);
        newMics[static_cast<std::size_t>(idx)] = render(*p, 0.3);
        check(finite(newMics[static_cast<std::size_t>(idx)])
                  && rms(newMics[static_cast<std::size_t>(idx)].left, 0, newMics[static_cast<std::size_t>(idx)].left.size()) > 0.01,
              "extended mic type renders finite output");
    }

    // Bass amp enums passed via API are sanitized back to HotRod and render bit-identically.
    {
        StratControls bad;
        bad.amp.on = true;
        bad.amp.cabinetOn = true;
        bad.amp.amp = protocodus::dsp::rigs::Amp::BassTubeStudio;
        auto sanitized = makePerformer(bad);
        check(sanitized->controls().amp.amp == protocodus::dsp::rigs::Amp::HotRod,
              "StratAmp rejects non-guitar bass amp enum and falls back to HotRod");
        StratControls hot = bad;
        hot.amp.amp = protocodus::dsp::rigs::Amp::HotRod;
        auto hotP = makePerformer(hot);
        render(*sanitized, 0.15);
        render(*hotP, 0.15);
        strum(*sanitized);
        strum(*hotP);
        const Stereo a = render(*sanitized, 0.25);
        const Stereo b = render(*hotP, 0.25);
        bool bitExact = true;
        for (size_t i = 0; i < a.left.size(); ++i)
            bitExact = bitExact && a.left[i] == b.left[i] && a.right[i] == b.right[i];
        check(bitExact, "sanitized bass amp renders identically to HotRod");
    }

    // Selectable 1x / 2x / 4x oversampling reports 0 / 26 / 34 host samples delay at 48 kHz (amp 0/11/15 + engine 0/15/19) and finite output.
    // The engine's 2x figure is its decimator's, 15 since ProtocodusDSP 0.27.1 (a strum lags 1x by 15.35).
    {
        const std::array<std::pair<int, int>, 3> cases {{ {1, 0}, {2, 26}, {4, 34} }};
        const int baselineLatency = makePerformer(StratControls{})->latencySamples();
        for (const auto& [reqOs, expectedDelay] : cases)
        {
            StratControls c = withAmp();
            c.oversampling = reqOs;
            auto p = makePerformer(c);
            check(p->controls().oversampling == reqOs && p->controls().amp.oversampling == reqOs,
                  "performer preserves requested oversampling");
            check(p->latencySamples() == baselineLatency + expectedDelay,
                  "selectable oversampling reports exact expected combined engine+amp delay");
            render(*p, 0.15);
            strum(*p);
            const Stereo out = render(*p, 0.2);
            check(finite(out) && rms(out.left, 0, out.left.size()) > 0.01,
                  "selectable oversampling renders finite non-silent audio");
        }
    }

    // Candidate P adaptive lead preamp at 1x (48 kHz): CaliforniaLead adds 11 host samples while
    // HotRod and BritishCrunch add 0; live switching stays finite and bounded.
    {
        const int baselineLatency = makePerformer(StratControls{})->latencySamples();
        StratControls c = withAmp();
        c.oversampling = 1;
        c.amp.amp = protocodus::dsp::rigs::Amp::HotRod;
        auto p = makePerformer(c);
        check(p->latencySamples() == baselineLatency, "HotRod 1x keeps 0 amp delay in Candidate P");

        c.amp.amp = protocodus::dsp::rigs::Amp::BritishCrunch;
        p->setControls(c);
        check(p->latencySamples() == baselineLatency, "BritishCrunch 1x keeps 0 amp delay in Candidate P");

        c.amp.amp = protocodus::dsp::rigs::Amp::CaliforniaLead;
        p->setControls(c);
        check(p->latencySamples() == baselineLatency + 11, "CaliforniaLead 1x adds 11 samples preamp delay in Candidate P");

        render(*p, 0.15);
        strum(*p);
        const Stereo segLead = render(*p, 0.2);
        c.amp.amp = protocodus::dsp::rigs::Amp::HotRod;
        p->setControls(c);
        const Stereo segHot = render(*p, 0.25);
        const float playStep = largestStep(segLead.left, segLead.left.size() / 2, segLead.left.size());
        const float swStep = largestStep(segHot.left, 0, segHot.left.size() / 2);
        check(finite(segLead) && finite(segHot) && swStep <= 2.0f * playStep + 1.0e-3f,
              "live switching between CaliforniaLead (2x) and HotRod (1x) stays finite and click-free");
    }

    // Full-quality mode (lowCpuMode = false): all guitar models keep uniform rate and 0 delay at 1x, 11 at 2x.
    {
        electry::StratAmp fullAmp;
        fullAmp.prepare(48000.0, false);
        check(!fullAmp.lowCpuAmpMode(), "StratAmp exposes lowCpuAmpMode() == false when disabled");
        for (auto model : {protocodus::dsp::rigs::Amp::HotRod,
                           protocodus::dsp::rigs::Amp::BritishCrunch,
                           protocodus::dsp::rigs::Amp::CaliforniaLead})
        {
            electry::AmpSettings s;
            s.on = true;
            s.cabinetOn = true;
            s.amp = model;
            s.oversampling = 1;
            fullAmp.setSettings(s);
            check(fullAmp.delaySamples() == 0, "full-quality 1x reports 0 amp delay for all guitar models");
            s.oversampling = 2;
            fullAmp.setSettings(s);
            check(fullAmp.delaySamples() == 11, "full-quality 2x reports 11 amp delay for all guitar models");
            std::vector<float> in(2400), l(2400), r(2400);
            for (int i = 0; i < 2400; ++i)
                in[static_cast<size_t>(i)] = static_cast<float>(0.2 * std::sin(2.0 * 3.14159265358979323846 * 220.0 * i / 48000.0));
            fullAmp.process(in.data(), l.data(), r.data(), 2400);
            bool ok = true;
            for (int i = 0; i < 2400; ++i)
                ok = ok && std::isfinite(l[static_cast<size_t>(i)]) && std::isfinite(r[static_cast<size_t>(i)]);
            check(ok && rms(l, 1200, 2400) > 0.01, "full-quality StratAmp renders finite non-silent output");
        }
    }
}
void DcOffsetAndHeadroomCheck()
{
    StratControls c = withAmp();
    c.oversampling = 2;
    auto p = makePerformer(c);
    render(*p, 0.25);
    strum(*p);
    const Stereo s = render(*p, 1.0);
    check(finite(s), "amp + cab 2x renders finite output");
    double meanL = 0.0, meanR = 0.0;
    for (size_t i = s.left.size() / 2; i < s.left.size(); ++i)
    {
        meanL += s.left[i];
        meanR += s.right[i];
    }
    const double n = static_cast<double>(s.left.size() - s.left.size() / 2);
    check(std::abs(meanL / n) < 5e-3 && std::abs(meanR / n) < 5e-3,
          "amp + cab output settles with negligible DC offset");

    // Pre-prepare setSettings + process/processDual stays safe and passes finite input cleanly.
    electry::StratAmp coldAmp;
    electry::AmpSettings coldCfg;
    coldCfg.on = true;
    coldCfg.cabinetOn = true;
    coldAmp.setSettings(coldCfg);
    std::array<float, 16> coldIn {0.25f, -0.25f};
    std::array<float, 16> coldL {}, coldR {};
    coldAmp.process(coldIn.data(), coldL.data(), coldR.data(), 16);
    coldAmp.processDual(coldIn.data(), coldIn.data(), coldL.data(), coldR.data(), 16);
    check(!coldAmp.engaged() && coldL[0] == 0.25f && coldR[1] == -0.25f,
          "StratAmp handles setSettings/process/processDual before prepare safely");
}

void ColdPrepareAndContourCheck()
{
    electry::StratAmp amp;
    check(amp.delaySamples() == 0, "unprepared StratAmp reports 0 delaySamples");
    amp.prepare(48000.0);
    electry::AmpSettings s;
    s.on = true;
    s.cabinetOn = true;
    s.oversampling = 2;
    s.controls.contour = 0.2f;
    amp.setSettings(s);
    std::vector<float> in(512, 0.0f), l(512, 0.0f), r(512, 0.0f);
    for (size_t i = 0; i < in.size(); ++i)
        in[i] = 0.2f * std::sin(2.0f * 3.14159265f * 440.0f * static_cast<float>(i) / 48000.0f);
    amp.process(in.data(), l.data(), r.data(), 512);
    s.controls.contour = 0.9f;
    check(!(amp.settings() == s),
          "AmpSettings::operator== detects contour changes");
    amp.setSettings(s);
    check(std::abs(amp.settings().controls.contour - 0.9) < 1e-6,
          "StratAmp updates contour when changed via setSettings");
}

} // namespace

int main()
{
    OffIsTheJack();
    TwoMicrophonesTwoSides();
    SwitchingCrossesOver();
    BlocksDoNotMatter();
    ResetWhilePlaying();
    RoomIsAShare();
    AmpHearsAStrat();
    KnobAutomationStaysSmooth();
    MicVolumePanAndPhase();
    IndependentAmpAndCabinet();
    AmpModelsMicsAndDelaySamples();
    DcOffsetAndHeadroomCheck();
    ColdPrepareAndContourCheck();
    if (failures > 0)
    {
        std::printf("Electry.StratAmp: %d check(s) failed\n", failures);
        return 1;
    }
    std::printf("Electry.StratAmp: all checks passed\n");
    return 0;
}
