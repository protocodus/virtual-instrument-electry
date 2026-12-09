#pragma once

#include "ProtocodusDSP/Rigs/AmpStage.h"

#include <array>
#include <memory>

namespace electry
{

// The guitar's amp settings: amp circuit model, controls, cabinet, dual microphones, and room.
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
    int oversampling = 1; // 1 = 1x (default), 2 = 2x, 4 = 4x

    bool operator==(const AmpSettings& o) const noexcept;
};

// Thin Strat wrapper over ProtocodusDSP's shared Rigs::AmpStage host-rate processor.
class StratAmp
{
public:
    StratAmp();
    void prepare(double hostRate);
    void reset() noexcept;
    void setSettings(const AmpSettings& settings) noexcept;
    const AmpSettings& settings() const noexcept { return current; }
    void process(const float* jack, float* left, float* right, int samples) noexcept;
    bool engaged() const noexcept { return stage && stage->Engaged(); }
    int delaySamples() const noexcept { return stage ? stage->DelaySamples() : 0; }

    static constexpr double kJackVoltsPerPascal = 0.0216;
    static constexpr double kAmpVoltsPerJackVolt = 0.234;
    static constexpr double kDirectOutPerSpeakerVolt = 0.04;
    static constexpr double kDirectCabinetVoltsPerInput = 40.0;
    static constexpr double kWarmSeconds = 0.08;
    static constexpr double kFadeSeconds = 0.01;
    static constexpr double kControlSmoothSeconds = 0.010;

private:
    std::unique_ptr<protocodus::dsp::rigs::AmpStage> stage;
    AmpSettings current {};
};

} // namespace electry
