#include "StratCircuit.h"

#include "DspCompatibility.h"
#include "ProtocodusDSP/Circuits/LinearCircuit.h"

namespace electry
{
namespace
{

namespace circuits = protocodus::dsp::circuits;
using Network = circuits::SwitchBusPickupNetwork<StratCircuit::inputCount, 2>;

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

Network::Configuration buildConfig(const StratCircuit::Controls& controls) noexcept
{
    using C = StratCircuit;
    const Wiring wiring = wiringFor(controls.guitar, controls.position);
    Network::Configuration config;
    const circuits::CoilSpec strat {C::coilOhms, C::coilHenries, C::coilFarads, C::eddyOhms};
    if (controls.guitar == C::Guitar::tele)
    {
        config.coils = {
            circuits::CoilSpec {C::teleNeckOhms, C::teleNeckHenries, C::teleNeckFarads, C::teleNeckEddyOhms},
            strat,
            circuits::CoilSpec {C::teleBridgeOhms, C::teleBridgeHenries, C::teleBridgeFarads,
                                C::teleBridgeEddyOhms}
        };
    }
    else
    {
        config.coils = {strat, strat, strat};
    }
    for (std::size_t k = 0; k < 3; ++k)
        config.coilConnected[k] = wiring.coil[k];
    config.toneRotation = {controls.toneNeck, controls.toneMiddle};
    config.toneConnected = {wiring.tone[0], wiring.tone[1]};
    config.volumeRotation = controls.volume;
    config.load.potOhms = C::potOhms;
    config.load.toneFarads = controls.guitar == C::Guitar::tele ? C::teleToneFarads : C::toneFarads;
    config.load.cableFarads = C::cableFarads;
    config.load.ampInputOhms = C::ampInputOhms;
    config.load.contactOhms = C::contactOhms;
    config.load.potEndOhms = C::potEndOhms;
    config.load.volumeTaper = circuits::Taper::Audio;
    config.load.toneTaper = circuits::Taper::Audio;
    return config;
}

} // namespace

double StratCircuit::audioTaper(double rotation) noexcept
{
    return circuits::TaperFraction(circuits::Taper::Audio, rotation);
}

void StratCircuit::prepare(double rate) noexcept
{
    sampleRate = sanitizeSampleRate(rate);
    network.SetContractiveBalanced(true);
    network.Prepare(sampleRate, buildConfig(current));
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
    network.Reset();
}

void StratCircuit::updateCoefficients() noexcept
{
    network.Configure(buildConfig(current));
}

double StratCircuit::process(double neck, double middle,
                             double bridge) noexcept
{
    const double input[inputCount] = {neck, middle, bridge};
    return network.Process(input);
}

} // namespace electry
