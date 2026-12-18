#pragma once

#include "ProtocodusDSP/Circuits/PickupNetwork.h"

#include <array>
#include <cstddef>

namespace electry
{

// The passive output network of a Stratocaster or a Telecaster: the coils'
// induced voltages in, the voltage at the amplifier input out.
//
// Wiring (vintage 5-way): switch pole A joins the selected coils to node X,
// the top of the Volume pot; pole B joins Tone 1 to X with the neck coil and
// Tone 2 with the middle coil, so position 4 carries both tones and the
// bridge coil none. The Volume wiper drives the jack, the cable and the amp
// input. Each coil is its induced voltage in series with its resistance and
// inductance, with its winding capacitance across the terminals.
//
// One network serves all five positions: an open contact is a zero
// conductance and a closed one a small resistance, so every state is a
// physical current or voltage and a switch or knob move needs no state
// mapping.
//
// The Telecaster (modern 3-way): its two coils sit in the neck and bridge
// slots, the middle slot is never connected, and one master Tone, Tone 1's
// branch, hangs on node X in every position. Position 1 is the bridge coil,
// 2 the two in parallel, 3 the neck coil; there is no blend or dark circuit.
//
// The network is discretised exactly for an input that is linear
// between samples (ramp invariance): no frequency warping, and the very fast
// modes the near-zero contact and pot-end resistances create decay at once
// instead of ringing at Nyquist as they would under the bilinear transform.
class StratCircuit
{
public:
    enum class Guitar
    {
        strat,
        tele
    };

    enum class Position
    {
        bridge,       // 1
        bridgeMiddle, // 2, in parallel
        middle,       // 3
        middleNeck,   // 4, in parallel
        neck,         // 5
        // The Telecaster's middle position, the neck and bridge coils in
        // parallel. On a Telecaster the Strat's positions play the Tele
        // position on their side of the switch (bridgeMiddle the bridge,
        // middle both, middleNeck the neck); on a Strat this one plays the
        // middle coil, as the vintage 5-way has no neck-and-bridge setting.
        bridgeNeck
    };

    struct Controls
    {
        Guitar guitar = Guitar::strat;
        Position position = Position::neck;
        // Knob rotations, 0 (knob at 0) to 1 (knob at 10).
        double volume = 1.0;
        double toneNeck = 1.0;   // Tone 1; the Telecaster's master Tone
        double toneMiddle = 1.0; // Tone 2; no Telecaster has it

        bool operator==(const Controls& other) const noexcept
        {
            return guitar == other.guitar && position == other.position && volume == other.volume
                && toneNeck == other.toneNeck
                && toneMiddle == other.toneMiddle;
        }
    };

    // Fender's Pure Vintage '57 Stratocaster set: 5.95 kOhm and 2.47 H for
    // each of neck, middle and bridge, Alnico 5, Formvar wire (Fender product
    // listing 0992385000). All three coils are alike and wound the same way,
    // with no reverse-wound middle.
    static constexpr double coilOhms = 5950.0;
    static constexpr double coilHenries = 2.47;
    // Reported, not measured on this design: Lemme gives 80 to 200 pF of
    // winding capacitance for pickups in general, a set of early-1970s Strat
    // pickups measured about 100 pF (Music Electronics Forum), and with
    // 2.47 H this puts the unloaded resonance at 10.1 kHz, inside the 10 to
    // 13 kHz reported for vintage-correct Strat coils (Jungmann 1994, via
    // arXiv:2409.19782).
    static constexpr double coilFarads = 100e-12;
    // The coil's loss, as one resistance across its terminals: alternating
    // flux drives eddy currents in the conductive Alnico rods inside the
    // bobbin, which damp the resonance the series resistance alone would leave
    // at Q 26. Zollner's equivalent circuit of a measured Stratocaster pickup
    // ("Physics of the Electric Guitar", 5.15, Strat-72: 5.88 kOhm, 2.19 H,
    // 133 pF) has 1.0 MOhm across its inductance, which across the terminals
    // is the same to 0.03 dB. It gives his sheet's impedance peaks (57.4, 51.9
    // and 49.6 dB re 1 kOhm unloaded and with 450 and 750 pF) and its peaks
    // of 3.8 and 4.8 dB into the 111 kOhm of the guitar's pots and an
    // amplifier with those cables, all within 0.1 dB.
    static constexpr double eddyOhms = 1.0e6;
    // 250 kOhm audio-taper Volume and Tones and 0.1 uF tone capacitors, the
    // vintage Stratocaster values; no treble bleed.
    static constexpr double potOhms = 250e3;
    static constexpr double toneFarads = 0.1e-6;
    // Voiced within the reported range: ~4.7 m of cable at about 100 pF/m (470 pF).
    // Lemme gives 300 to 1000 pF for ordinary guitar cables.
    static constexpr double cableFarads = 470e-12;

    // The Telecaster's coils: neck from Fender's Pure Vintage '52 Telecaster set
    // (0992119000, Alnico 3, enamel wire, flush poles: 7.2 kOhm and 2.4 H under
    // its chrome cover); bridge calibrated to Fender's Pure Vintage '64 spec
    // (6.6 kOhm and 2.68 H on its steel base plate), chosen by ear over the
    // darker 3.8 H '52 coil against a '58 Telecaster DI reference (2026-12-14).
    static constexpr double teleNeckOhms = 7200.0;
    static constexpr double teleNeckHenries = 2.4;
    static constexpr double teleBridgeOhms = 6600.0;
    static constexpr double teleBridgeHenries = 2.68;
    // Winding capacitance. The neck's, under its grounded cover: Zollner's
    // Tele-52 neck coil resonates unloaded at 8.3 kHz (5.15), 150 pF with
    // its 2.4 to 2.5 H. The bridge's is an estimate within Lemme's 80 to
    // 200 pF for pickups in general: more wire than a Strat's coil (100 pF)
    // on a wider bobbin, with its plate under it.
    static constexpr double teleNeckFarads = 150e-12;
    static constexpr double teleBridgeFarads = 120e-12;
    // Loss across each coil, as eddyOhms. The neck's cover, 0.5 mm of nickel
    // silver, is a shorted turn around it: the impedance of Zollner's
    // Tele-52 neck peaks at 49.1, 45.9 and 44.5 dB re 1 kOhm unloaded and
    // with 450 and 750 pF (5.15), which its 7.6 kOhm of wire leaves to a
    // parallel 320 kOhm within 0.2 dB at all three. Another Fender neck
    // pickup's output, read by laser with its cover on and off (5.10,
    // Fig. 5.10.15), puts the cover's own share at 370 kOhm: 270 kOhm with
    // rods that lose as a Strat's. What the cover does to the strings' field
    // on its way to the coil is the engine's (TeleCoils). The bridge coil's
    // rods lose as a Strat's, and the steel plate under it takes about 1 dB
    // more off the loaded peak (5.1, Fig. 5.1.4): 340 kOhm together, into
    // 111 kOhm with 450 to 700 pF. The steel bridge plate the coil hangs in
    // damps it further by an amount nothing here measures (README, Known
    // gaps).
    static constexpr double teleNeckEddyOhms = 320e3;
    static constexpr double teleBridgeEddyOhms = 340e3;
    // One master Tone of 250 kOhm, audio taper, with 0.022 uF: classic late-'50s/'60s
    // Telecaster value, matching the measured 50%-rotation rolloff of the '58
    // Telecaster DI reference and chosen in listening tests (2026-12-14).
    static constexpr double teleToneFarads = 0.022e-6;
    // The standard guitar-amplifier input.
    static constexpr double ampInputOhms = 1e6;
    // Numerical conventions, not voicing: a closed contact and each end of a
    // pot track keep 1 Ohm, so the network keeps one shape at every knob and
    // switch setting. Against the ideal 0 Ohm this moves the response by at
    // most 0.005 dB (both Tones at 0 in position 4, near their 320 Hz
    // resonance) and leaves Volume at 0 about 108 dB down.
    static constexpr double contactOhms = 1.0;
    static constexpr double potEndOhms = 1.0;

    // Fraction of the track below the wiper at a knob rotation: the usual
    // audio ("A") taper, 10 % of the track at half rotation, as the
    // exponential law (81^r - 1) / 80 through both ends and that point. Real
    // carbon tracks approximate it in two or three linear segments.
    static double audioTaper(double rotation) noexcept;

    static bool sameEffectiveControls(const Controls& a, const Controls& b) noexcept;

    void prepare(double sampleRate) noexcept;
    void setControls(const Controls& controls) noexcept;
    const Controls& controls() const noexcept { return current; }
    void reset() noexcept;

    // Induced voltages of the neck, middle and bridge coils at this sample;
    // returns the amplifier input voltage at the same instant.
    double process(double neck, double middle, double bridge) noexcept;

    static constexpr int stateCount = 9;
    static constexpr int inputCount = 3;

    bool isContractiveBalanced() const noexcept { return network.IsContractiveBalanced(); }
    const protocodus::dsp::math::ContractiveBalanceReport& contractiveReport() const noexcept
    {
        return network.ContractiveReport();
    }
    const protocodus::dsp::circuits::SwitchBusPickupNetwork<inputCount, 2>& pickupNetwork() const noexcept
    {
        return network;
    }

private:
    void updateCoefficients() noexcept;

    double sampleRate = 48000.0;
    bool prepared = false;
    Controls current;
    protocodus::dsp::circuits::SwitchBusPickupNetwork<inputCount, 2> network;
};

} // namespace electry
