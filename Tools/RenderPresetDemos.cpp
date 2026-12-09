// Curated factory rig demos (G3), rendered from Docs/audio/midi through
// ElectryAudioProcessor so each demo reproduces the host plugin's exact output.
#include "PluginProcessor.h"
#include "PresetDemoRenderer.h"

#include <juce_events/juce_events.h>

#include <cstring>
#include <vector>

namespace
{
struct Showcase
{
    const char* name;
    std::size_t preset;
};

constexpr Showcase showcases[] {
    { "Full Range", 0 },
    { "S-Style Pickups", 3 },
    { "T-Style Twang", 10 },
    { "Lead Stack", 17 },
};

class ElectryVoice final : public protocodus::demos::Voice
{
public:
    ElectryVoice(std::size_t preset, double rate, int maxBlockFrames)
    {
        processor.setCurrentProgram(static_cast<int>(preset));
        processor.setRateAndBufferSizeDetails(rate, maxBlockFrames);
        processor.prepareToPlay(rate, maxBlockFrames);
        buffer.setSize(std::max({ 2, processor.getTotalNumInputChannels(),
                                  processor.getTotalNumOutputChannels() }),
                       maxBlockFrames);
    }

    ~ElectryVoice() override { processor.releaseResources(); }

    void Midi(const std::uint8_t* bytes, int size) override { midi.addEvent(bytes, size, 0); }

    void Render(float* left, float* right, int frames) override
    {
        buffer.setSize(buffer.getNumChannels(), frames, false, false, true);
        buffer.clear();
        processor.processBlock(buffer, midi);
        midi.clear();
        std::copy_n(buffer.getReadPointer(0), frames, left);
        std::copy_n(buffer.getReadPointer(1), frames, right);
    }

private:
    ElectryAudioProcessor processor;
    juce::AudioBuffer<float> buffer;
    juce::MidiBuffer midi;
};
} // namespace

int main(int argc, char** argv)
{
    const bool more = argc > 1 && std::strcmp(argv[1], "--more") == 0;
    if (more)
    {
        argv[1] = argv[0];
        ++argv;
        --argc;
    }

    const juce::ScopedJuceInitialiser_GUI juce;
    protocodus::demos::Instrument instrument;
    instrument.name = "Electry";
    std::vector<std::size_t> presetFor;
    if (more)
        for (const auto& showcase : showcases)
        {
            instrument.presets.emplace_back(showcase.name);
            presetFor.push_back(showcase.preset);
        }
    else
    {
        ElectryAudioProcessor processor;
        for (int program = 0; program < processor.getNumPrograms(); ++program)
        {
            instrument.presets.push_back(processor.getProgramName(program).toStdString());
            presetFor.push_back(static_cast<std::size_t>(program));
        }
    }
    instrument.cpuBudget = 0.4;
    instrument.open = [presetFor](std::size_t demo, double rate, int maxBlockFrames, std::uint32_t) {
        return std::make_unique<ElectryVoice>(presetFor[demo], rate, maxBlockFrames);
    };
    return protocodus::demos::Main(argc, argv, instrument);
}
