#include "StratAmp.h"

namespace electry
{
namespace
{
namespace rigs = protocodus::dsp::rigs;

template<class T> T clampValue(T value, T low, T high) noexcept
{
    return value < low ? low : value > high ? high : value;
}

bool sameMic(const rigs::MicPlacement& a, const rigs::MicPlacement& b) noexcept
{
    return a.on == b.on && a.type == b.type && a.position == b.position && a.distance == b.distance
        && a.angle == b.angle && a.volume == b.volume && a.pan == b.pan
        && a.phaseInvert == b.phaseInvert;
}

bool sameControls(const rigs::AmpControls& a, const rigs::AmpControls& b) noexcept
{
    return a.channel == b.channel && a.gain == b.gain && a.bass == b.bass
        && a.middle == b.middle && a.treble == b.treble && a.presence == b.presence
        && a.master == b.master && a.contour == b.contour;
}

rigs::AmpStageSettings toStageSettings(const AmpSettings& s) noexcept
{
    rigs::AmpStageSettings next;
    next.mixer = s.mixer;
    next.inputEq = s.inputEq;
    next.cabEq = s.cabEq;
    next.on = s.on;
    next.cabinetOn = s.cabinetOn;
    next.amp = (s.amp == rigs::Amp::BritishCrunch || s.amp == rigs::Amp::CaliforniaLead)
                   ? s.amp
                   : rigs::Amp::HotRod;
    next.controls = s.controls;
    const int cabIdx = clampValue(static_cast<int>(s.cabinet),
                                  static_cast<int>(rigs::Cabinet::OpenCombo),
                                  static_cast<int>(rigs::Cabinet::Modern412));
    next.cabinet = static_cast<rigs::Cabinet>(cabIdx);
    next.mics = s.mics;
    next.room = s.room;
    next.spring = s.spring;
    next.oversampling = s.oversampling >= 4 ? 4 : (s.oversampling == 2 ? 2 : 1);
    next.doubleMode = s.doubleMode;
    next.ampBlend = s.ampBlend;
    next.cabBlend = s.cabBlend;
    next.ampDryInvert = s.ampDryInvert;
    next.cabDryInvert = s.cabDryInvert;
    return next;
}
} // namespace

bool AmpSettings::operator==(const AmpSettings& o) const noexcept
{
    return on == o.on && cabinetOn == o.cabinetOn && amp == o.amp
        && sameControls(controls, o.controls) && cabinet == o.cabinet
        && sameMic(mics[0], o.mics[0]) && sameMic(mics[1], o.mics[1]) && room == o.room
        && spring == o.spring && oversampling == o.oversampling && doubleMode == o.doubleMode
        && ampBlend == o.ampBlend && cabBlend == o.cabBlend && ampDryInvert == o.ampDryInvert
        && cabDryInvert == o.cabDryInvert && mixer == o.mixer && inputEq == o.inputEq && cabEq == o.cabEq;
}

StratAmp::StratAmp(bool allocateStage)
    : stage(allocateStage ? std::make_unique<rigs::AmpStage>() : nullptr)
{
}

void StratAmp::prepare(double hostRate, bool lowCpuMode)
{
    if (!stage)
        stage = std::make_unique<rigs::AmpStage>();
    useLowCpuMode = lowCpuMode;
    rigs::AmpStageConfig config {};
    config.ampVoltsPerInput = kAmpVoltsPerJackVolt;
    config.outputVoltsPerPascal = kJackVoltsPerPascal;
    config.useCabinetNormalization = true;
    config.warmSeconds = kWarmSeconds;
    config.fadeSeconds = kFadeSeconds;
    config.controlSmoothSeconds = kControlSmoothSeconds;
    config.directOutPerSpeakerVolt = kDirectOutPerSpeakerVolt;
    config.directCabinetVoltsPerInput = kDirectCabinetVoltsPerInput;
    config.fastPowerAmp = useLowCpuMode;
    config.hybridPowerAmpRate = useLowCpuMode;
    config.adaptiveLeadPreamp = useLowCpuMode;
    config.useCaptureRoom = true;
    config.useSpringReverb = true;
    config.enableDualMono = true;
    config.monoSingleMic = true;
    config.buildBassAmps = false;
    config.bassEq = false;
    if (!prepared)
        stage->SetSettings(toStageSettings(current));
    stage->Prepare(hostRate, config);
    prepared = true;
    const rigs::AmpStageSettings& sanitized = stage->Settings();
    current.mixer = sanitized.mixer;
    current.inputEq = sanitized.inputEq;
    current.cabEq = sanitized.cabEq;
    current.on = sanitized.on;
    current.cabinetOn = sanitized.cabinetOn;
    current.amp = sanitized.amp;
    current.controls = sanitized.controls;
    current.cabinet = sanitized.cabinet;
    current.mics = sanitized.mics;
    current.room = sanitized.room;
    current.spring = sanitized.spring;
    current.oversampling = sanitized.oversampling;
    current.doubleMode = sanitized.doubleMode;
    current.ampBlend = sanitized.ampBlend;
    current.cabBlend = sanitized.cabBlend;
    reset();
}

void StratAmp::reset() noexcept
{
    if (stage)
        stage->Reset();
}

void StratAmp::setSettings(const AmpSettings& s) noexcept
{
    if (prepared && s == current)
        return;
    current = s;
    if (!stage)
        return;
    stage->SetSettings(toStageSettings(s));
    const rigs::AmpStageSettings& sanitized = stage->Settings();
    current.mixer = sanitized.mixer;
    current.inputEq = sanitized.inputEq;
    current.cabEq = sanitized.cabEq;
    current.on = sanitized.on;
    current.cabinetOn = sanitized.cabinetOn;
    current.amp = sanitized.amp;
    current.controls = sanitized.controls;
    current.cabinet = sanitized.cabinet;
    current.mics = sanitized.mics;
    current.room = sanitized.room;
    current.spring = sanitized.spring;
    current.oversampling = sanitized.oversampling;
    current.doubleMode = sanitized.doubleMode;
    current.ampBlend = sanitized.ampBlend;
    current.cabBlend = sanitized.cabBlend;
}

void StratAmp::process(const float* jack, float* left, float* right, int samples, Sends sends,
                     protocodus::dsp::rigs::AmpTaps taps) noexcept
{
    if (!stage)
    {
        if (samples > 0 && left && right)
        {
            for (int i = 0; i < samples; ++i)
            {
                const float raw = jack ? jack[i] : 0.0f;
                const float x = protocodus::dsp::math::IsFinite(raw) ? raw : 0.0f;
                taps.Bypass(i, x, x);
                left[i] = x;
                right[i] = x;
            }
        }
        return;
    }
    stage->Process(jack, left, right, samples, sends, taps);
}

void StratAmp::processDual(const float* jackL, const float* jackR, float* left, float* right, int samples,
                           Sends sendL, Sends sendR,
                     protocodus::dsp::rigs::AmpTaps taps) noexcept
{
    if (!stage)
    {
        if (samples > 0 && left && right)
        {
            for (int i = 0; i < samples; ++i)
            {
                const float rawL = jackL ? jackL[i] : 0.0f;
                const float rawR = jackR ? jackR[i] : 0.0f;
                const float l = protocodus::dsp::math::IsFinite(rawL) ? rawL : 0.0f;
                const float r = protocodus::dsp::math::IsFinite(rawR) ? rawR : 0.0f;
                taps.Bypass(i, l, r);
                left[i] = l;
                right[i] = r;
            }
        }
        return;
    }
    stage->ProcessDual(jackL, jackR, left, right, samples, sendL, sendR, taps);
}

} // namespace electry
