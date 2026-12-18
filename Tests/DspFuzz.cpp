// Stateful coverage-guided fuzzing of Electry's JUCE-free StratPerformer API.
// Every input starts from fresh state with bounded work/allocations, mixing
// raw IEEE floats, extreme sample rates, keyswitches, MPE bends, and controls.
#include "DSP/StratPerformer.h"
#include "FuzzHarness.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>

namespace
{
using protocodus::fuzz::Input;
using protocodus::fuzz::Require;
using protocodus::fuzz::Sentinels;

double finiteOrDefault(float value, double fallback) noexcept
{
    return std::isfinite(value) ? static_cast<double>(value) : fallback;
}
} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size)
{
    if (size == 0)
        return 0;

    Input input { data, size };
    auto performer = std::make_unique<electry::StratPerformer>();
    electry::StratControls controls;
    performer->prepare(input.Rate());

    Sentinels<256> audio;
    const auto render = [&](int count) {
        audio.Arm();
        performer->render(audio.Left(), audio.Right(), count);
        audio.Check(static_cast<std::size_t>(count));
        for (int s = 0; s < electry::StratEngine::stringCount; ++s)
        {
            const int note = performer->stringNote(s);
            Require(note == -1 || (note >= 0 && note <= 127));
            const double hz = performer->engine().fundamentalHz(s);
            Require(std::isfinite(hz) && hz >= 0.0);
        }
    };

    for (int step = 0; step < 64 && !input.Empty(); ++step)
    {
        // Pass raw scalars (including NaN/Inf) to exercise internal sanitization alongside bounded sweeps.
        const double raw = static_cast<double>(input.Scalar());
        switch (input.Pick(17))
        {
            case 0:
                controls.circuit.guitar = static_cast<electry::StratCircuit::Guitar>(input.Byte() & 1u);
                controls.circuit.position = static_cast<electry::StratCircuit::Position>(input.Pick(6));
                controls.circuit.volume = (step & 1) ? raw : finiteOrDefault(static_cast<float>(raw), 1.0);
                controls.circuit.toneNeck = raw;
                controls.circuit.toneMiddle = raw;
                performer->setControls(controls);
                break;
            case 1:
                controls.pickMetres = raw;
                controls.pick = raw;
                controls.strumSeconds = raw;
                controls.releaseNoise = raw;
                controls.playerNoise = raw;
                controls.outputDecibels = raw;
                controls.lookahead = (input.Byte() & 1u) != 0;
                controls.fingerBendWheel = (input.Byte() & 2u) != 0;
                controls.timingSync = (input.Byte() & 4u) != 0;
                controls.articulationTiming = raw;
                performer->setControls(controls);
                break;
            case 2:
                controls.amp.on = (input.Byte() & 1u) != 0;
                controls.amp.cabinetOn = (input.Byte() & 2u) != 0;
                controls.amp.amp = static_cast<protocodus::dsp::rigs::Amp>(input.Pick(4));
                controls.amp.controls.channel = static_cast<int>(input.Byte() % 4);
                controls.amp.controls.gain = raw;
                controls.amp.controls.bass = raw;
                controls.amp.controls.middle = raw;
                controls.amp.controls.treble = raw;
                controls.amp.controls.presence = raw;
                controls.amp.controls.master = raw;
                controls.amp.controls.contour = raw;
                controls.amp.cabinet = static_cast<protocodus::dsp::rigs::Cabinet>(input.Pick(4));
                controls.amp.room = raw;
                controls.amp.spring = raw;
                controls.amp.ampBlend = raw;
                controls.amp.cabBlend = raw;
                controls.amp.ampDryInvert = (input.Byte() & 4u) != 0;
                controls.amp.cabDryInvert = (input.Byte() & 8u) != 0;
                performer->setControls(controls);
                break;
            case 3:
                for (int side = 0; side < 2; ++side)
                {
                    auto& m = controls.amp.mics[static_cast<std::size_t>(side)];
                    m.on = (input.Byte() & 1u) != 0;
                    m.type = static_cast<int>(input.Byte() % 12);
                    m.position = finiteOrDefault(input.Scalar(), 0.0);
                    m.distance = finiteOrDefault(input.Scalar(), 0.03);
                    m.angle = finiteOrDefault(input.Scalar(), 0.0);
                    m.volume = finiteOrDefault(input.Scalar(), 1.0);
                    m.pan = finiteOrDefault(input.Scalar(), 0.0);
                    m.phaseInvert = (input.Byte() & 2u) != 0;
                }
                performer->setControls(controls);
                break;
            case 4:
                performer->noteOn(static_cast<int>(input.Pick(16)),
                                  static_cast<int>(input.Byte() & 0x7fu),
                                  static_cast<int>(input.Byte() & 0x7fu),
                                  static_cast<int>(input.Byte() % 8) - 1);
                break;
            case 5:
                performer->noteOff(static_cast<int>(input.Pick(16)),
                                   static_cast<int>(input.Byte() & 0x7fu));
                break;
            case 6:
                performer->pitchBend(static_cast<int>(input.Pick(16)), raw);
                break;
            case 7:
                performer->modWheel(raw);
                break;
            case 8:
                performer->channelPressure(raw);
                break;
            case 9:
                performer->sustain((input.Byte() & 1u) != 0);
                break;
            case 10:
                performer->setMasterTune(raw);
                break;
            case 11:
                performer->allNotesOff();
                break;
            case 12:
                performer->reset();
                break;
            case 13:
                performer->prepare(input.Rate());
                performer->setControls(controls);
                break;
            case 14:
            {
                constexpr int osFactors[3] {1, 2, 4};
                controls.oversampling = osFactors[input.Pick(3)];
                controls.doubleMode = (input.Byte() & 1u) != 0;
                controls.amp.doubleMode = controls.doubleMode;
                performer->setControls(controls);
                break;
            }
            case 15:
                controls.micLevel = raw;
                controls.micInvert = (input.Byte() & 1u) != 0;
                controls.micRoom = raw;
                controls.micAmp = raw;
                controls.micCab = raw;
                performer->setControls(controls);
                break;
            case 16:
                performer->setTempoBpm(raw);
                break;
        }
        render(1 + static_cast<int>(input.Byte() % 256));
    }

    return 0;
}
