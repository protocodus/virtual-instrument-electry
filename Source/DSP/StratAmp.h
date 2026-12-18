#pragma once

#include "ProtocodusDSP/Rigs/AmpStage.h"

#include <array>
#include <memory>

namespace electry
{

// The guitar's amp settings: amp circuit model, controls, cabinet, dual microphones, room, and each
// section's dry/wet mix.
struct AmpSettings
{
    bool on = false;
    bool cabinetOn = false;
    protocodus::dsp::rigs::Amp amp = protocodus::dsp::rigs::Amp::HotRod;
    protocodus::dsp::rigs::AmpControls controls {};
    protocodus::dsp::rigs::Cabinet cabinet = protocodus::dsp::rigs::Cabinet::OpenCombo;
    std::array<protocodus::dsp::rigs::MicPlacement, 2> mics {{
        {true, 5, 0.0, 0.03, 0.0, 1.0, -1.0, false},
        {true, 5, 0.0, 0.03, 0.0, 1.0,  1.0, false}
    }}; // left, right
    double room = 1.0;
    double spring = 0.0;
    int oversampling = 1; // 1 = 1x (default), 2 = 2x, 4 = 4x
    bool doubleMode = false;
    // Each section's share of the sound, 0 to 1, the rest its dry signal
    // (AmpStageSettings): the amp's is the guitar straight into the cabinet,
    // the cabinet's what feeds it, straight out. At 1, as before the mix.
    double ampBlend = 1.0;
    double cabBlend = 1.0;
    bool ampDryInvert = false;
    bool cabDryInvert = false;
    protocodus::dsp::rigs::AmpOutputMixer mixer {};
    protocodus::dsp::rigs::ToneSettings inputEq {}, cabEq {};

    bool operator==(const AmpSettings& o) const noexcept;
};

// Thin Strat wrapper over ProtocodusDSP's shared Rigs::AmpStage host-rate processor.
class StratAmp
{
public:
    // Low-CPU guitar amp mode (Candidate P): FastImplicit power-amp solver,
    // host-rate power amps, and adaptive 2x CaliforniaLead preamp at 1x host
    // oversampling. Set to false to re-enable full 29-node MNA FullCircuit
    // and uniform oversampling across preamp and power amp.
    static constexpr bool kLowCpuAmpMode = true;

    explicit StratAmp(bool allocateStage = true);
    void prepare(double hostRate, bool lowCpuMode = kLowCpuAmpMode);
    void reset() noexcept;
    void setSettings(const AmpSettings& settings) noexcept;
    const AmpSettings& settings() const noexcept { return current; }
    using Sends = protocodus::dsp::rigs::AmpSends;
    void process(const float* jack, float* left, float* right, int samples, Sends sends = {},
                     protocodus::dsp::rigs::AmpTaps taps = {}) noexcept;
    void processDual(const float* jackL, const float* jackR, float* left, float* right, int samples,
                     Sends sendL = {}, Sends sendR = {},
                     protocodus::dsp::rigs::AmpTaps taps = {}) noexcept;
    bool engaged() const noexcept { return prepared && stage && stage->Engaged(); }
    int delaySamples() const noexcept { return (prepared && stage) ? stage->DelaySamples() : 0; }
    bool lowCpuAmpMode() const noexcept { return useLowCpuMode; }

    // The output's levels on Reason's meter (ElectryStratLevels, typical
    // playing; owner, 2026-12-10: switching the cabinet on must not lose
    // level, nor push the playing into the limiter). The cabinet reads -11.5
    // VU at the defaults, the highest whole half dB at which the loudest
    // chords stay out of the red (-1 VU, here -1.1; at -11.0 they read -0.8).
    // The amp's direct out reads as the cabinet does, the median over the
    // three amps' three channels (the cabinet then reads -0.8 to +0.5 dB from
    // it), and the cabinet alone reads as the jack alone does (-15.8 VU).
    // Pin all three again whenever kAmpVoltsPerJackVolt changes: the cabinet
    // alone shares kJackVoltsPerPascal with the amp's cabinet.
    static constexpr double kJackVoltsPerPascal = 0.0210;
    // The amp hears a Strat's own volts: an open E chord at the ordinary
    // stroke from the neck and the middle coils reads the geometric mean of
    // Elliott's 76 and 72 mV RMS (StratAmpTests' AmpHearsAStrat measures it).
    // Measured again for every change to the jack's level.
    static constexpr double kAmpVoltsPerJackVolt = 0.266;
    static constexpr double kDirectOutPerSpeakerVolt = 0.0263;
    static constexpr double kDirectCabinetVoltsPerInput = 53.7;
    static constexpr double kWarmSeconds = 0.08;
    static constexpr double kFadeSeconds = 0.01;
    static constexpr double kControlSmoothSeconds = 0.010;

private:
    std::unique_ptr<protocodus::dsp::rigs::AmpStage> stage;
    AmpSettings current {};
    bool useLowCpuMode = kLowCpuAmpMode;
    bool prepared = false;
};

} // namespace electry
