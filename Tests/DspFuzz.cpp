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
        switch (input.Pick(14))
        {
            case 0:
                controls.circuit.guitar = static_cast<electry::StratCircuit::Guitar>(input.Byte() & 1u);
                controls.circuit.position = static_cast<electry::StratCircuit::Position>(input.Pick(6));
                controls.circuit.volume = finiteOrDefault(input.Scalar(), 1.0);
                controls.circuit.toneNeck = finiteOrDefault(input.Scalar(), 1.0);
                controls.circuit.toneMiddle = finiteOrDefault(input.Scalar(), 1.0);
                performer->setControls(controls);
                break;
            case 1:
                controls.pickMetres = finiteOrDefault(input.Scalar(), 0.109);
                controls.pick = finiteOrDefault(input.Scalar(), 0.5);
                controls.strumSeconds = finiteOrDefault(input.Scalar(), 0.008);
                controls.releaseNoise = finiteOrDefault(input.Scalar(), 0.5);
                controls.playerNoise = finiteOrDefault(input.Scalar(), 0.0);
                controls.outputDecibels = finiteOrDefault(input.Scalar(), 0.0);
                controls.lookahead = (input.Byte() & 1u) != 0;
                controls.fingerBendWheel = (input.Byte() & 2u) != 0;
                performer->setControls(controls);
                break;
            case 2:
                controls.amp.on = (input.Byte() & 1u) != 0;
                controls.amp.cabinetOn = (input.Byte() & 2u) != 0;
                controls.amp.controls.channel = static_cast<int>(input.Byte() % 4);
                controls.amp.controls.gain = finiteOrDefault(input.Scalar(), 0.5);
                controls.amp.controls.bass = finiteOrDefault(input.Scalar(), 0.5);
                controls.amp.controls.middle = finiteOrDefault(input.Scalar(), 0.5);
                controls.amp.controls.treble = finiteOrDefault(input.Scalar(), 0.5);
                controls.amp.controls.presence = finiteOrDefault(input.Scalar(), 0.5);
                controls.amp.controls.master = finiteOrDefault(input.Scalar(), 0.5);
                controls.amp.cabinet = static_cast<protocodus::dsp::rigs::Cabinet>(input.Pick(4));
                controls.amp.room = finiteOrDefault(input.Scalar(), 1.0);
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
                performer->pitchBend(static_cast<int>(input.Pick(16)),
                                     finiteOrDefault(input.Scalar(), 0.0));
                break;
            case 7:
                performer->modWheel(finiteOrDefault(input.Scalar(), 0.0));
                break;
            case 8:
                performer->channelPressure(finiteOrDefault(input.Scalar(), 0.0));
                break;
            case 9:
                performer->sustain((input.Byte() & 1u) != 0);
                break;
            case 10:
                performer->setMasterTune(finiteOrDefault(input.Scalar(), 0.0));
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
        }
        render(1 + static_cast<int>(input.Byte() % 256));
    }

    return 0;
}
