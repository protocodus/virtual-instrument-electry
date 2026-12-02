#pragma once

#include "ProtocodusDSP/Rigs/AmpRig.h"

#include <array>
#include <memory>

namespace electry
{

// The amp the guitar is plugged into: its controls, its cabinet and the two
// microphones in front of it (ProtocodusDSP's Rigs/AmpRig.h).
struct AmpSettings
{
    bool on = false;
    protocodus::dsp::rigs::AmpControls controls {};
    protocodus::dsp::rigs::Cabinet cabinet = protocodus::dsp::rigs::Cabinet::OpenCombo;
    std::array<protocodus::dsp::rigs::MicPlacement, 2> mics {}; // left, right
    double room = 1.0; // the room's share at the microphones, 0 to 1

    bool operator==(const AmpSettings& o) const noexcept;
};

// The guitar's jack into a Hot Rod Deluxe on a living room's floor, heard by
// two microphones, one for each side. The amp's circuits run at twice the
// host's rate below 88.2 kHz (at the host's from there), behind Electry's
// halfband interpolator; the cone's velocity comes back through its
// decimator to the room and the microphones at the host's rate. Off, the
// jack goes to both sides as it is, bit for bit, and the rig costs nothing.
//
// Switched on, the rig runs for kWarmSeconds unheard while the jack still
// plays, so the transients of a circuit that was standing still die away
// and a channel or cabinet changed while it was off has gone through the
// rig's own switch (10 ms out, 50 ms held, 10 ms in), then the two cross
// over in kFadeSeconds; switched off, they cross back
// and the rig stops. reset() warms it up again the same way. prepare()
// allocates and settles the rig, nothing after it does.
class StratAmp
{
public:
    StratAmp();
    void prepare(double hostRate);
    void reset() noexcept;
    void setSettings(const AmpSettings& settings) noexcept;
    // Each sample: the jack's volts in, and each side out on the jack's
    // scale; `jack` may be `left`.
    void process(const float* jack, float* left, float* right, int samples) noexcept;
    bool engaged() const noexcept { return current.on || mix > 0.0; }

    // Pascals at a microphone to volts on the jack's scale (ours): typical
    // playing through the amp at its defaults reads on Reason's meter as it
    // does from the jack alone, -15.4 VU at Output 0 dB
    // (Tools/StratLevels.cpp, with and without --amp). The amp holds its
    // loudest chords 4.3 dB over typical playing where the jack has them 8.9
    // dB over, so they meet the limiter less.
    static constexpr double kJackVoltsPerPascal = 0.0216;
    // The jack's volts to the volts a Strat's coils give an amp's input.
    // The jack's level is a convention (StratEngine.cpp: 1 V per m/s under
    // the low E), but an amp's clipping hears absolute volts. Reported:
    // Elliott measured a Strat-style guitar's single coils (Samick TV
    // Twenty, light strings, into 10 MOhm) giving an open E chord 76 mV RMS
    // on the neck coil and 72 mV on the middle, over 4 s ("Guitar & Bass
    // Pickup Output Voltages", Elliott Sound Products, 2021). The same chord
    // at the ordinary stroke reads 282 and 355 mV here, read the same way
    // (Tests/StratAmpTests.cpp, AmpHearsAStrat): this is their geometric
    // mean, 12.6 dB down.
    static constexpr double kAmpVoltsPerJackVolt = 0.234;
    static constexpr double kWarmSeconds = 0.08;
    static constexpr double kFadeSeconds = 0.01;

private:
    // Electry's halfband pair from ElectryFx.cpp: a 23-tap Kaiser (beta 7.5)
    // kernel normalised to unity at DC, in double.
    struct Halfband
    {
        static constexpr int oddTaps = 6;
        static constexpr int span = 2 * oddTaps - 1;
        static constexpr int size = 32; // a power of two over 2 * span + 1
        std::array<double, oddTaps> taps {};
        std::array<double, 2 * size> history {};
        int write = 0;

        void design() noexcept;
        void clear() noexcept { history.fill(0.0); write = 0; }
        double at(int ago) const noexcept { return history[static_cast<std::size_t>(write - 1 - ago + size)]; }
        void push(double x) noexcept
        {
            history[static_cast<std::size_t>(write)] = history[static_cast<std::size_t>(write + size)] = x;
            write = (write + 1) & (size - 1);
        }
        void upsample(double x, double& first, double& second) noexcept;
        double decimate(double first, double second) noexcept;
    };

    void apply() noexcept;
    void syncControls() noexcept;
    void stepControls() noexcept;

    std::unique_ptr<protocodus::dsp::rigs::AmpRig> rig;
    AmpSettings current {}, applied {};
    protocodus::dsp::rigs::AmpControls slewedControls {};
    bool fresh = true; // nothing applied to the rig since prepare
    bool controlsMoving = false;
    Halfband up, down;
    int factor = 2;
    int controlCountdown = 0;
    double controlCoeff = 1.0;
    double mix = 0.0, mixStep = 0.0;
    int warm = 0, warmSamples = 0;
};

} // namespace electry
