#include "StratCircuit.h"

#include "DspCompatibility.h"
#include "ProtocodusDSP/Circuits/LinearCircuit.h"
#include "ProtocodusDSP/Math/Builtins.h"

namespace electry
{
namespace
{

struct Wiring
{
    bool coil[3];   // neck, middle, bridge
    bool tone[2];   // Tone 1 (neck; the Tele's master), Tone 2 (middle)
};

Wiring wiringFor(StratCircuit::Guitar guitar, StratCircuit::Position position) noexcept
{
    using Position = StratCircuit::Position;
    if (guitar == StratCircuit::Guitar::tele)
    {
        switch (position)
        {
            case Position::bridge:
            case Position::bridgeMiddle:
                return {{false, false, true}, {true, false}};
            case Position::middle:
            case Position::bridgeNeck:
                return {{true, false, true}, {true, false}};
            case Position::middleNeck:
            case Position::neck:
            default:
                return {{true, false, false}, {true, false}};
        }
    }
    switch (position)
    {
        case Position::bridge:
            return {{false, false, true}, {false, false}};
        case Position::bridgeMiddle:
            return {{false, true, true}, {false, true}};
        case Position::middle:
        case Position::bridgeNeck:
            return {{false, true, false}, {false, true}};
        case Position::middleNeck:
            return {{true, true, false}, {true, true}};
        case Position::neck:
        default:
            return {{true, false, false}, {true, false}};
    }
}

struct Coil
{
    double ohms, henries, farads, eddyOhms;
};

// Neck, middle and bridge coils of the guitar played; the Tele's middle slot
// is never wired, so its coil only keeps the network's shape.
std::array<Coil, 3> coilsFor(StratCircuit::Guitar guitar) noexcept
{
    using C = StratCircuit;
    const Coil strat {C::coilOhms, C::coilHenries, C::coilFarads, C::eddyOhms};
    if (guitar == C::Guitar::tele)
        return {Coil {C::teleNeckOhms, C::teleNeckHenries, C::teleNeckFarads, C::teleNeckEddyOhms},
                strat,
                Coil {C::teleBridgeOhms, C::teleBridgeHenries, C::teleBridgeFarads,
                      C::teleBridgeEddyOhms}};
    return {strat, strat, strat};
}

} // namespace

double StratCircuit::audioTaper(double rotation) noexcept
{
    return protocodus::dsp::circuits::TaperFraction(protocodus::dsp::circuits::Taper::Audio, rotation);
}

void StratCircuit::prepare(double rate) noexcept
{
    sampleRate = sanitizeSampleRate(rate);
    updateCoefficients();
    reset();
}

void StratCircuit::setControls(const Controls& controls) noexcept
{
    Controls sanitized = controls;
    sanitized.volume = sanitizeClamped(controls.volume, 0.0, 1.0, 1.0);
    sanitized.toneNeck = sanitizeClamped(controls.toneNeck, 0.0, 1.0, 1.0);
    sanitized.toneMiddle = sanitizeClamped(controls.toneMiddle, 0.0, 1.0, 1.0);
    if (sanitized == current)
        return;
    current = sanitized;
    updateCoefficients();
}

void StratCircuit::reset() noexcept
{
    solver.Reset();
    lastInput.fill(0.0);
}

void StratCircuit::updateCoefficients() noexcept
{
    // States: coil currents (neck, middle, bridge) 0-2, coil terminal
    // voltages 3-5, tone capacitor voltages 6-7, jack voltage 8. Node X has
    // no capacitance of its own; its voltage is the conductance-weighted mean
    // of the nodes joined to it. The currents are carried times the coil's
    // characteristic impedance, sqrt(L / C), so they are volts like the other
    // states: unscaled, the matrix spans ten decades and the exponential's
    // squarings lose six digits (1e-6 against 4e-11 relative, checked
    // against SciPy's expm).
    const Wiring wiring = wiringFor(current.guitar, current.position);
    const std::array<Coil, 3> coils = coilsFor(current.guitar);
    const double toneFarads = current.guitar == Guitar::tele ? teleToneFarads : StratCircuit::toneFarads;
    const double volume = audioTaper(current.volume);

    double coilConductance[3];
    for (int k = 0; k < 3; ++k)
        coilConductance[k] = wiring.coil[k] ? 1.0 / contactOhms : 0.0;
    const double toneRotation[2] = {current.toneNeck, current.toneMiddle};
    double toneConductance[2];
    for (int t = 0; t < 2; ++t)
        toneConductance[t] = wiring.tone[t]
            ? 1.0 / (contactOhms + audioTaper(toneRotation[t]) * potOhms)
            : 0.0;
    const double topConductance
        = 1.0 / ((1.0 - volume) * potOhms + potEndOhms);
    const double groundConductance
        = 1.0 / (volume * potOhms + potEndOhms) + 1.0 / ampInputOhms;

    double total = topConductance;
    for (double g : coilConductance)
        total += g;
    for (double g : toneConductance)
        total += g;
    // Node X voltage as weights over the state vector.
    double nodeX[stateCount] {};
    for (int k = 0; k < 3; ++k)
        nodeX[3 + k] = coilConductance[k] / total;
    for (int t = 0; t < 2; ++t)
        nodeX[6 + t] = toneConductance[t] / total;
    nodeX[8] = topConductance / total;

    double a[stateCount * stateCount] {};
    // A branch of conductance g from node X into a capacitor C.
    const auto feedFromX = [&](int row, double g, double c) {
        for (int j = 0; j < stateCount; ++j)
            a[row * stateCount + j] += g * nodeX[j] / c;
        a[row * stateCount + row] -= g / c;
    };
    double coilImpedance[3];
    for (int k = 0; k < 3; ++k)
    {
        const Coil& coil = coils[static_cast<size_t>(k)];
        coilImpedance[k] = protocodus::dsp::math::Sqrt(coil.henries / coil.farads);
        a[k * stateCount + k] = -coil.ohms / coil.henries;
        a[k * stateCount + 3 + k] = -coilImpedance[k] / coil.henries;
        a[(3 + k) * stateCount + k] = 1.0 / (coilImpedance[k] * coil.farads);
        a[(3 + k) * stateCount + 3 + k] -= 1.0 / (coil.eddyOhms * coil.farads);
        feedFromX(3 + k, coilConductance[k], coil.farads);
    }
    for (int t = 0; t < 2; ++t)
        feedFromX(6 + t, toneConductance[t], toneFarads);
    feedFromX(8, topConductance, cableFarads);
    a[8 * stateCount + 8] -= groundConductance / cableFarads;

    double b[stateCount * inputCount] {};
    for (int k = 0; k < inputCount; ++k)
        b[k * inputCount + k] = coilImpedance[k] / coils[static_cast<size_t>(k)].henries;

    if (!solver.Discretize(sampleRate, a, b, stateCount, inputCount, 1))
        return;

    double c[stateCount] {};
    c[8] = 1.0;
    solver.SetOutputMatrices(c, nullptr);

    std::array<std::size_t, stateCount> activeStates {};
    std::size_t activeStateCount = 0;
    std::array<std::size_t, inputCount> activeInputs {};
    std::size_t activeInputCount = 0;
    for (int k = 0; k < 3; ++k)
    {
        connectedCoil[static_cast<size_t>(k)] = wiring.coil[k];
        if (wiring.coil[k])
        {
            activeInputs[activeInputCount++] = static_cast<std::size_t>(k);
            activeStates[activeStateCount++] = static_cast<std::size_t>(k);
            activeStates[activeStateCount++] = static_cast<std::size_t>(3 + k);
        }
    }
    for (int t = 0; t < 2; ++t)
        if (wiring.tone[t])
            activeStates[activeStateCount++] = static_cast<std::size_t>(6 + t);
    activeStates[activeStateCount++] = 8;
    solver.SetActiveSubspace(activeStates.data(), activeStateCount, activeInputs.data(), activeInputCount);
}

double StratCircuit::process(double neck, double middle,
                             double bridge) noexcept
{
    const double input[inputCount] = {
        isFinite(neck) ? neck : 0.0,
        isFinite(middle) ? middle : 0.0,
        isFinite(bridge) ? bridge : 0.0,
    };
    if (solver.IsIdle() && input[0] == 0.0 && input[1] == 0.0 && input[2] == 0.0)
        return 0.0;

    // Disconnected coils still track their own 2-state tank so switching to
    // them mid-note needs no state mapping.
    for (int k = 0; k < inputCount; ++k)
    {
        if (connectedCoil[static_cast<size_t>(k)])
            continue;
        const std::size_t r0 = static_cast<std::size_t>(k);
        const std::size_t r1 = static_cast<std::size_t>(3 + k);
        const double s0 = solver.State(r0);
        const double s1 = solver.State(r1);
        const double u0 = lastInput[static_cast<size_t>(k)];
        const double u1 = input[k];
        if (s0 != 0.0 || s1 != 0.0 || u0 != 0.0 || u1 != 0.0)
        {
            const double sum0 = solver.Phi(r0, r0) * s0
                + solver.Phi(r0, r1) * s1
                + solver.PreviousInputGain(r0, r0) * u0
                + solver.CurrentInputGain(r0, r0) * u1;
            const double sum1 = solver.Phi(r1, r0) * s0
                + solver.Phi(r1, r1) * s1
                + solver.PreviousInputGain(r1, r0) * u0
                + solver.CurrentInputGain(r1, r0) * u1;
            solver.SetState(r0, scalarAbs(sum0) < 1e-30 ? 0.0 : sum0);
            solver.SetState(r1, scalarAbs(sum1) < 1e-30 ? 0.0 : sum1);
        }
    }

    double out = 0.0;
    solver.Process(input, &out);
    for (int k = 0; k < inputCount; ++k)
        lastInput[static_cast<size_t>(k)] = input[k];
    return out;
}

} // namespace electry
