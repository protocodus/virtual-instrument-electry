#pragma once

#include "ProtocodusDSP/Circuits/PickupNetwork.h"
#include "ProtocodusDSP/Filters/OnePole.h"
#include "ProtocodusDSP/Control/Smoother.h"
#include "ProtocodusDSP/Oversampling/LinearPhaseHalfband.h"
#include "ProtocodusDSP/Pickups/MagneticPickup.h"
#include "ProtocodusDSP/Rigs/InstrumentTaps.h"
#include "StratBridge.h"
#include "StratCircuit.h"
#include "StratString.h"
#include "StringMic.h"

#include <array>
#include <utility>

namespace electry
{

// What a Telecaster's two coils make of the EMF a Strat coil would read in
// their places: each coil's own sensitivity, and the neck coil's cover between
// it and the strings. Their losses and capacitances are the circuit's
// (StratCircuit).
class TeleCoils
{
public:
    // Each coil's sensitivity over a Strat coil's, dB. The neck's is measured:
    // Zollner marks each pickup's low-frequency sensitivity on its data sheet
    // against a Stratocaster pickup's ("Physics of the Electric Guitar", 5.15),
    // and his Tele-52 neck stands 1.8 dB under his Strat-72, the pair the
    // circuit's losses come from. Bridge sensitivity follows the same turns +
    // base-plate estimate for the 2.68 H Pure Vintage '64 bridge coil:
    // sqrt((2.68 / 1.06) / 2.47) gives +0.10 dB, and the steel base plate
    // itself gives +0.6 dB (5.1, Fig. 5.1.4): +0.7 dB total.
    static constexpr double neckDb = -1.8;
    static constexpr double bridgeDb = 0.7;
    // The neck coil's cover, 0.5 mm of nickel silver, is thin against its skin
    // depth (2.7 mm at 10 kHz), so the eddy currents the strings' field
    // drives in it oppose that field as a first-order lag, which the coil's
    // impedance does not show. Zollner read one Fender Telecaster neck
    // pickup's output by laser with its cover on and off, into 110 kOhm and
    // 700 pF (Fig. 5.10.15): on, it gives 0.5 dB less at 2 kHz, 1.4 at 3, 1.7
    // from 3.5 to 4.5 and 1.2 to 1.6 from 5.5 to 9.5 kHz. The loss the cover
    // adds to the circuit (StratCircuit) gives most of that up to the
    // resonance and almost none of it above 6 kHz; with that loss, a corner
    // at 13 kHz follows the reading within 0.4 dB at each of 18 points from
    // 1.25 to 9.5 kHz, 0.15 dB rms (StratEngineTests).
    static constexpr double coverHz = 13000.0;

    void prepare(double sampleRate) noexcept;
    void reset() noexcept;
    // One sample: the EMF at the neck and bridge coils' places in, the coils'
    // own out.
    void process(double& neck, double& bridge) noexcept;

private:
    double neckGain = 1.0, bridgeGain = 1.0;
    protocodus::dsp::circuits::CoverEddyFilter coverFilter;
};

// The guitar from the strings to the jack: six strings on the stabilized
// tremolo, the three single coils reading them, and the passive circuit. As a
// Telecaster (StratCircuit::Guitar) the same strings run over its two coils
// (TeleCoils). The T-style bridge can be dive-only or fully floating.
// It plays what it is told, string by string; MIDI,
// fingering and articulations belong to the performer. Large (the string rails):
// construct it on the heap.
class StratEngine
{
public:
    static constexpr int stringCount = StratString::stringCount;
    static constexpr int coilCount = 3; // neck, middle, bridge
    static constexpr int controlPeriod = StratString::controlPeriod;

    // Coil centre under a string, metres from that string's saddle.
    static double coilMetres(StratCircuit::Guitar guitar, int coil, int stringIndex) noexcept;

    enum class TeleBridge { diveOnly, floating };
    void prepare(double sampleRate, TeleBridge bridgeType = TeleBridge::diveOnly) noexcept;
    bool allowsPullUp(StratCircuit::Guitar model) const noexcept
    {
        return model != StratCircuit::Guitar::tele || teleBridge == TeleBridge::floating;
    }
    void reset() noexcept;
    void setOversampling(int factor) noexcept;
    int oversamplingFactor() const noexcept { return oversampling; }
    static int resolveOversampling(int requested, double hostRate) noexcept;
    int delaySamples() const noexcept
    {
        if (oversampling <= 1)
            return 0;
        if (oversampling == 2)
            return decimator.LatencySamples();
        return static_cast<int>(decimator.BaseRateDelaySamples() + 0.5 * decimator2.BaseRateDelaySamples() + 0.5);
    }
    // A change of guitar fades the jack from the former guitar's coils and
    // circuit to the new one's over 4 ms, both reading the same strings.
    void setControls(const StratCircuit::Controls& controls) noexcept;
    const StratCircuit::Controls& controls() const noexcept { return live().circuit.controls(); }

    // A fret change without glide stops the string there at once, so a pluck
    // in the same sample sounds the new note. A glide, the arm and finger
    // bends follow at the next control period; restate them at least that
    // often for a smooth gesture. Any fret above 0 is pressed, which
    // stretches the string by fretPressMetres (StratBridge::setPress).
    void setFret(int stringIndex, double fret, bool glide = false) noexcept;
    // Excess axial length held by the fretting finger beyond the calibrated press.
    void setExtraFretPress(int stringIndex, double metres) noexcept;
    // The fretting finger lets the string up off its fret: until the next
    // setFret the flesh, of this resistance in kg/s, ends the string there.
    void liftFromFret(int stringIndex, double kilogramsPerSecond) noexcept;
    // How far a fretting finger stretches a string (StratEngine.cpp has the
    // measurement).
    static const double fretPressMetres;
    // The string's height over a fret's crown, the action, at fret 1 to 21.
    static double actionMetres(double fret) noexcept;
    // How much longer the string is taken down onto that fret's crown than
    // on its straight line from nut to saddle.
    static double actionStretchMetres(double fret) noexcept;
    // The open string's speaking length and the saddle's setback, metres,
    // that play this string's fretted notes in tune (StratEngine.cpp).
    static std::pair<double, double> intonation(int stringIndex) noexcept;
    // The open string's pitch at rest over standard pitch, where the player
    // tuned it (StratEngine.cpp).
    static double restPitch(int stringIndex) noexcept;
    // The host's master tune, as a pitch ratio over standard: every string
    // retuned at the tuner. A ringing string follows within a control period.
    void setMasterTune(double pitchRatio) noexcept;
    // Per-string static detune in cents (used for slight setup variance between
    // independent guitars in Double mode).
    void setStringDetuneCents(const std::array<double, stringCount>& cents) noexcept;
    // StratString::fretMetres: from the string's saddle to where `fret`
    // stops it, the nut at fret 0, metres.
    double fretMetres(int stringIndex, double fret) const noexcept;
    // The tremolo arm, -1 full dive to +1 full pull-up (StratBridge). A
    // dive-only bridge stops at neutral on the way up.
    void setArm(double position) noexcept;
    // A finger bend to `pitchRatio` over the string's unbent pitch.
    void setBend(int stringIndex, double pitchRatio) noexcept;
    const StratBridge& bridge() const noexcept { return tremolo; }
    void setDamper(int stringIndex, int damper, double metresFromBridge,
                   double kilogramsPerSecond, double widthMetres = 0.0,
                   double rampSeconds = 0.0) noexcept;
    // StratString::rub: the fretting finger's own force.
    void rub(int stringIndex, double metresFromBridge, double speed, double newtons) noexcept;
    // A finger taking the string down to `fret` (setFret, then
    // StratString::press).
    void press(int stringIndex, double fret, double depthMetres, double seconds,
               double landingScale = 1.0) noexcept;
    // StratString::pluck.
    void pluck(int stringIndex, double forceNewtons, double metresFromBridge,
               double releaseSeconds, double strokeMetresPerSecond = 0.0,
               bool opposedPlanes = false, double heldShare = 0.0,
               double contactStiffnessNewtonsPerMetre = StratString::contactStiffness,
               double wrapScrapeScale = 1.0,
               double strokeSeed = 0.0,
               double pickTransient = 0.0,
               double pickJitter = 0.0, double pickRoll = 0.0,
               StrokeTuning tuning = {}) noexcept;

    double fundamentalHz(int stringIndex) const noexcept;
    // Moving under a pickup, from its own stroke or another's through the
    // neck, above 200 dB under a pluck.
    bool isSounding(int stringIndex) const noexcept;
    // A pick or a finger is driving it (StratString::isDriven).
    bool isDriven(int stringIndex) const noexcept;
    // A finger rub is active on the string (StratString::isRubbing).
    bool isRubbing(int stringIndex) const noexcept;
    // StratString::planesOpposed.
    bool planesOpposed(int stringIndex) const noexcept;

    // Writes `samples` of the voltage at the jack.
    void process(float* jackVolts, int samples) noexcept { process(jackVolts, nullptr, samples); }
    // And, where micPascals is given, of the sound at the microphone over the
    // strings (StringMic), on the jack's latency. The microphone runs only
    // while it is asked for, and starts clean when it is asked again.
    using CoilBuffers = std::array<float*, coilCount>;
    void process(float* jackVolts, float* micPascals, int samples, CoilBuffers coils = {}) noexcept;

private:
    struct Pending
    {
        double fret = 0.0;
        bool glide = false;
        bool changed = false;
    };
    void applyPending() noexcept;
    // One guitar's coils over the strings: where they stand on the body,
    // each string's place over them and the field's memory of its swing
    // there, and the coils' own filter and circuit to the jack.
    struct Coils
    {
        // The straight pickups share their motion across the six strings.
        // The slanted bridge coil samples the body at each pole.
        StratBody::Port neckMount {}, middleMount {};
        std::array<StratBody::Port, stringCount> bridgeMounts {};
        std::array<std::array<float, coilCount>, stringCount> gapSteps {};
        std::array<std::array<float, coilCount>, stringCount> swing {};
        std::array<std::array<float, coilCount>, stringCount> swingTop {};
        std::array<std::array<float, coilCount>, stringCount> bendOffset {};
        TeleCoils teleCoils;
        StratCircuit circuit;
        protocodus::dsp::control::StateCrossfade<StratCircuit> pickupFade;

        StratCircuit::Guitar guitar() const noexcept { return circuit.controls().guitar; }
        bool hasMiddle() const noexcept { return guitar() != StratCircuit::Guitar::tele; }
        // The coils' EMF through their filter and circuit: the jack's voltage
        // at the same instant. Optionally writes post-coil voltages to `recordedEmf`.
        double jack(const float (&emf)[coilCount], float* recordedEmf = nullptr) noexcept;
    };
    Coils& live() noexcept { return coilBank[static_cast<size_t>(liveSlot)]; }
    const Coils& live() const noexcept { return coilBank[static_cast<size_t>(liveSlot)]; }
    Coils& former() noexcept { return coilBank[static_cast<size_t>(liveSlot ^ 1)]; }
    const Coils& former() const noexcept { return coilBank[static_cast<size_t>(liveSlot ^ 1)]; }
    bool guitarFading() const noexcept { return !guitarFade.Settled(); }
    void placePickups(Coils& coils) noexcept;
    // The string's place over each coil at its fret and bend.
    void updateCoilGeometry(int stringIndex) noexcept;
    // Every string's taps under the live coils and, while the guitar fades,
    // the former ones.
    void placeTaps() noexcept;
    // One sample of every sounding string, and of every string while the
    // neck moves, summed into each coil's EMF, the live guitar's and, while
    // the guitar fades, the former's.
    void stepStrings(float (&emf)[coilCount], float (&formerEmf)[coilCount]) noexcept;
    // The jack's voltage at the same instant.
    double stepCircuit(const float (&emf)[coilCount], const float (&formerEmf)[coilCount],
                       float* recordedEmf = nullptr) noexcept;

    std::array<StratString, stringCount> strings {};
    double masterTune = 1.0;
    std::array<double, stringCount> stringDetuneRatio {{1.0, 1.0, 1.0, 1.0, 1.0, 1.0}};
    TeleBridge teleBridge = TeleBridge::diveOnly;
    StratBody body;
    std::array<Pending, stringCount> pending {};
    std::array<bool, stringCount> geometryDirty {};
    std::array<int, stringCount> quietSamples {};
    std::array<int, stringCount> quietLimit {};
    std::array<bool, stringCount> resting {};
    // One flux table, with separate motion for each string at each coil.
    protocodus::dsp::pickups::MagneticPickup pickupField;
    std::array<float, stringCount> steel {};
    std::array<double, stringCount> gapSetSpeaking {};
    double hostSampleRate = 48000.0;
    double stringRate = 48000.0; // the strings', coils' and circuit's rate
    StratBridge tremolo;
    bool prepared = false;
    bool anyPending = false;
    bool bridgeMoved = false;
    bool bodyAtRest = true;
    // The guitar playing, and the one it is changing from: the jack's weight
    // of the live guitar rises from 0 to 1 over guitarFadeSeconds.
    static constexpr double guitarFadeSeconds = 0.004;
    std::array<Coils, 2> coilBank {};
    int liveSlot = 0;
    protocodus::dsp::control::QuinticGlide guitarFade;
    bool jackSounded = false; // since the last reset
    int phase = 0;

    // Requested oversampling factor (1, 2, or 4), clamped so internal stringRate <= 384 kHz.
    int requestedOversampling = 1;
    int oversampling = 1;
    protocodus::dsp::oversampling::KaiserHalfband2xN<16, float, 1> decimator {};
    protocodus::dsp::oversampling::KaiserHalfband2xN<8, float, 1> decimator2 {};
    protocodus::dsp::rigs::PickupRecorder<coilCount, decltype(decimator), decltype(decimator2)> recorder;

    // The microphone over the strings, and its own decimators, made as the
    // jack's so it keeps their latency.
    StringMic mic;
    bool micRunning = false;
    protocodus::dsp::oversampling::KaiserHalfband2xN<16, float, 1> micDecimator {};
    protocodus::dsp::oversampling::KaiserHalfband2xN<8, float, 1> micDecimator2 {};
    void startMic() noexcept;
    float micSample() noexcept;
};

} // namespace electry
