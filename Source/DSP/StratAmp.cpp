#include "StratAmp.h"

#include <cmath>

namespace electry
{
namespace
{
namespace rigs = protocodus::dsp::rigs;

template<class T> T clamp(T value, T low, T high) noexcept
{
    return value < low ? low : value > high ? high : value;
}

double knob(double value) noexcept { return value == value ? clamp(value, 0.0, 1.0) : 0.5; }

bool same(const rigs::MicPlacement& a, const rigs::MicPlacement& b) noexcept
{
    return a.on == b.on && a.type == b.type && a.position == b.position && a.distance == b.distance
        && a.angle == b.angle;
}

bool sameKnobs(const rigs::AmpControls& a, const rigs::AmpControls& b) noexcept
{
    return a.gain == b.gain && a.bass == b.bass && a.middle == b.middle
        && a.treble == b.treble && a.presence == b.presence && a.master == b.master;
}

bool same(const rigs::AmpControls& a, const rigs::AmpControls& b) noexcept
{
    return a.channel == b.channel && sameKnobs(a, b);
}

constexpr int kControlStepSamples = 16;
constexpr double kControlSmoothSeconds = 0.010;

// The zeroth-order modified Bessel function, for the Kaiser window.
double besselI0(double x) noexcept
{
    const double halfSquare = 0.25 * x * x;
    double term = 1.0, sum = 1.0;
    for (int k = 1; k < 64 && term >= 1.0e-18 * sum; ++k)
    {
        term *= halfSquare / (static_cast<double>(k) * k);
        sum += term;
    }
    return sum;
}
} // namespace

bool AmpSettings::operator==(const AmpSettings& o) const noexcept
{
    return on == o.on && same(controls, o.controls) && cabinet == o.cabinet && same(mics[0], o.mics[0])
        && same(mics[1], o.mics[1]) && room == o.room;
}

void StratAmp::Halfband::design() noexcept
{
    // sin(pi n / 2) / (pi n), zero at every even n, under a Kaiser window,
    // the odd taps scaled to sum to a quarter so that the kernel's DC gain
    // is exactly one.
    constexpr double beta = 7.5, pi = 3.14159265358979323846;
    const double edge = span + 1.0;
    double sum = 0.0;
    for (int m = 1; m <= oddTaps; ++m)
    {
        const double distance = 2.0 * m - 1.0, ratio = distance / edge;
        const double window = besselI0(beta * std::sqrt(1.0 - ratio * ratio)) / besselI0(beta);
        taps[static_cast<std::size_t>(m - 1)] = window * (m % 2 == 1 ? 1.0 : -1.0) / (pi * distance);
        sum += taps[static_cast<std::size_t>(m - 1)];
    }
    for (double& tap : taps)
        tap *= 0.25 / sum;
    clear();
}

void StratAmp::Halfband::upsample(double x, double& first, double& second) noexcept
{
    push(x);
    first = at(oddTaps);
    double sum = 0.0;
    for (int m = 1; m <= oddTaps; ++m)
        sum += taps[static_cast<std::size_t>(m - 1)] * (at(oddTaps + m - 1) + at(oddTaps - m));
    second = 2.0 * sum;
}

double StratAmp::Halfband::decimate(double first, double second) noexcept
{
    push(first);
    push(second);
    double sum = 0.5 * at(span);
    for (int m = 1; m <= oddTaps; ++m)
        sum += taps[static_cast<std::size_t>(m - 1)] * (at(span + 2 * m - 1) + at(span - 2 * m + 1));
    return sum;
}

StratAmp::StratAmp() : rig(std::make_unique<rigs::AmpRig>()) {}

void StratAmp::prepare(double hostRate)
{
    factor = hostRate < 88200.0 ? 2 : 1;
    rig->Prepare(factor * hostRate, hostRate);
    up.design();
    down.design();
    mixStep = 1.0 / (kFadeSeconds * hostRate);
    warmSamples = static_cast<int>(kWarmSeconds * hostRate);
    controlCoeff = 1.0 - std::exp(-static_cast<double>(kControlStepSamples) / (kControlSmoothSeconds * hostRate));
    controlCountdown = 0;
    controlsMoving = false;
    fresh = true;
    apply();
    reset();
}

void StratAmp::reset() noexcept
{
    up.clear();
    down.clear();
    mix = 0.0;
    warm = current.on ? warmSamples : 0;
    syncControls();
}

void StratAmp::setSettings(const AmpSettings& s) noexcept
{
    const bool switchedOn = s.on && !current.on;
    current.on = s.on;
    current.controls.channel = clamp(s.controls.channel, 0, 2);
    current.controls.gain = knob(s.controls.gain);
    current.controls.bass = knob(s.controls.bass);
    current.controls.middle = knob(s.controls.middle);
    current.controls.treble = knob(s.controls.treble);
    current.controls.presence = knob(s.controls.presence);
    current.controls.master = knob(s.controls.master);
    current.cabinet = static_cast<rigs::Cabinet>(clamp(static_cast<int>(s.cabinet), 0, 2));
    for (std::size_t side = 0; side < 2; ++side)
    {
        const rigs::MicPlacement& m = s.mics[side];
        rigs::MicPlacement& to = current.mics[side];
        to.on = m.on;
        to.type = clamp(m.type, 0, rigs::kMicrophoneTypes - 1);
        to.position = m.position == m.position ? clamp(m.position, 0.0, 0.15) : 0.0;
        to.distance = m.distance == m.distance ? clamp(m.distance, 0.01, 1.0) : 0.03;
        to.angle = m.angle == m.angle ? clamp(m.angle, 0.0, 1.5707963267948966) : 0.0;
    }
    current.room = s.room == s.room ? clamp(s.room, 0.0, 1.0) : 1.0;
    if (switchedOn && mix == 0.0)
        warm = warmSamples;
    apply();
}

void StratAmp::syncControls() noexcept
{
    slewedControls = current.controls;
    controlsMoving = false;
    controlCountdown = 0;
    if (!same(slewedControls, applied.controls))
    {
        rig->SetAmp(rigs::Amp::HotRod, slewedControls);
        applied.controls = slewedControls;
    }
}

void StratAmp::stepControls() noexcept
{
    const auto advance = [this](double& value, double target) noexcept {
        value += controlCoeff * (target - value);
        if (std::abs(target - value) < 1.0e-5)
            value = target;
    };
    slewedControls.channel = current.controls.channel;
    advance(slewedControls.gain, current.controls.gain);
    advance(slewedControls.bass, current.controls.bass);
    advance(slewedControls.middle, current.controls.middle);
    advance(slewedControls.treble, current.controls.treble);
    advance(slewedControls.presence, current.controls.presence);
    advance(slewedControls.master, current.controls.master);
    controlsMoving = !same(slewedControls, current.controls);
    if (!same(slewedControls, applied.controls))
    {
        rig->SetAmp(rigs::Amp::HotRod, slewedControls);
        applied.controls = slewedControls;
    }
}

void StratAmp::apply() noexcept
{
    if (fresh || !engaged())
    {
        slewedControls = current.controls;
        controlsMoving = false;
        controlCountdown = 0;
        if (fresh || !same(slewedControls, applied.controls))
            rig->SetAmp(rigs::Amp::HotRod, slewedControls);
        applied.controls = slewedControls;
    }
    else if (current.controls.channel != applied.controls.channel)
    {
        // Channel swaps crossfade cleanly inside AmpRig; target knobs arrive on the new channel.
        slewedControls = current.controls;
        controlsMoving = false;
        controlCountdown = 0;
        rig->SetAmp(rigs::Amp::HotRod, slewedControls);
        applied.controls = slewedControls;
    }
    else if (!sameKnobs(current.controls, slewedControls))
    {
        controlsMoving = true;
    }
    if (fresh || current.cabinet != applied.cabinet)
        rig->SetCabinet(current.cabinet);
    for (int side = 0; side < 2; ++side)
        if (fresh || !same(current.mics[static_cast<std::size_t>(side)], applied.mics[static_cast<std::size_t>(side)]))
            rig->SetMicrophone(side, current.mics[static_cast<std::size_t>(side)]);
    if (fresh || current.room != applied.room)
        rig->SetRoom(current.room);
    const rigs::AmpControls savedControls = applied.controls;
    applied = current;
    applied.controls = savedControls;
    fresh = false;
}

void StratAmp::process(const float* jack, float* left, float* right, int samples) noexcept
{
    if (!engaged())
    {
        if (controlsMoving)
            syncControls();
        for (int i = 0; i < samples; ++i)
            right[i] = left[i] = jack[i];
        return;
    }
    for (int i = 0; i < samples; ++i)
    {
        if (controlsMoving)
        {
            if (controlCountdown <= 0)
            {
                stepControls();
                controlCountdown = kControlStepSamples;
            }
            --controlCountdown;
        }
        const double in = jack[i], amp = kAmpVoltsPerJackVolt * in;
        double velocity;
        if (factor == 2)
        {
            double first, second;
            up.upsample(amp, first, second);
            const double a = rig->ProcessAmp(first);
            velocity = down.decimate(a, rig->ProcessAmp(second));
        }
        else
            velocity = rig->ProcessAmp(amp);
        double l, r;
        rig->Process(velocity, l, r);
        if (warm > 0)
            --warm;
        else
            mix = current.on ? (mix + mixStep < 1.0 ? mix + mixStep : 1.0) : (mix - mixStep > 0.0 ? mix - mixStep : 0.0);
        left[i] = static_cast<float>(in + mix * (kJackVoltsPerPascal * l - in));
        right[i] = static_cast<float>(in + mix * (kJackVoltsPerPascal * r - in));
    }
}

} // namespace electry
