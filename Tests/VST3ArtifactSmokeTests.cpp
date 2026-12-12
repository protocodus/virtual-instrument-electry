#include <juce_audio_processors_headless/juce_audio_processors_headless.h>

#include "ArtifactParameters.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <string>
#include <vector>

namespace
{
int failures = 0;

void expect (bool condition, const std::string& message)
{
    if (condition)
        return;

    ++failures;
    std::cerr << "FAIL: " << message << '\n';
}

std::unique_ptr<juce::AudioPluginInstance> instantiate (
    const juce::AudioPluginFormatManager& manager,
    const juce::PluginDescription& description)
{
    juce::String error;
    auto result = manager.createPluginInstance (description, 48000.0, 256, error);
    expect (result != nullptr,
            "could not instantiate the VST3: " + error.toStdString());
    return result;
}

void flushParameters (juce::AudioPluginInstance& plugin)
{
    juce::AudioBuffer<float> audio (std::max (plugin.getTotalNumOutputChannels(), 2),
                                    256);
    juce::MidiBuffer midi;
    audio.clear();
    plugin.processBlock (audio, midi);
}

template <std::size_t Size>
std::vector<juce::AudioProcessorParameter*> findProductParameters (
    juce::AudioPluginInstance& plugin,
    const std::array<const char*, Size>& expectedNames)
{
    std::vector<juce::AudioProcessorParameter*> result;
    result.reserve (Size);

    // JUCE's VST3 host adapter also exposes synthetic per-channel MIDI
    // controller parameters. The product contract is the exact, unique set of
    // Electry names below, not the wrapper-level getParameters() count.
    for (const auto& expected : expectedNames)
    {
        juce::AudioProcessorParameter* match = nullptr;
        int matches = 0;
        for (auto* parameter : plugin.getParameters())
            if (parameter != nullptr && parameter->getName (128) == expected)
            {
                match = parameter;
                ++matches;
            }

        expect (matches == 1,
                std::string (matches == 0 ? "missing VST3 parameter: "
                                          : "duplicate VST3 parameter: ") + expected);
        if (matches == 1)
            result.push_back (match);
    }

    expect (result.size() == Size,
            "VST3 does not expose the exact unique 53-parameter Electry surface");
    return result;
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;

    expect (argc == 2, "expected the exact built VST3 bundle path");
    if (argc != 2)
        return 1;

    const juce::File bundle (juce::String::fromUTF8 (argv[1]));
    expect (bundle.exists() && bundle.hasFileExtension (".vst3"),
            "built VST3 bundle does not exist: "
                + bundle.getFullPathName().toStdString());

    juce::AudioPluginFormatManager manager;
    manager.addFormat (std::make_unique<juce::VST3PluginFormatHeadless>());
    auto* const format = manager.getFormat (0);

    juce::OwnedArray<juce::PluginDescription> descriptions;
    if (format != nullptr)
        format->findAllTypesForFile (descriptions, bundle.getFullPathName());

    expect (descriptions.size() == 1,
            "expected one audio component in the VST3 bundle, found "
                + std::to_string (descriptions.size()));
    if (descriptions.size() != 1)
        return 1;

    const auto& description = *descriptions[0];
    expect (description.name == "Electry", "wrong VST3 name");
    expect (description.manufacturerName == "Protocodus",
            "wrong VST3 manufacturer");
    expect (description.version == ELECTRY_EXPECTED_VERSION,
            "wrong VST3 version: " + description.version.toStdString());
    expect (description.pluginFormatName == "VST3", "wrong plug-in format");
    expect (description.isInstrument, "VST3 is not described as an instrument");
    expect (juce::File (description.fileOrIdentifier) == bundle,
            "scanner did not describe the requested VST3 bundle");

    auto plugin = instantiate (manager, description);
    if (plugin == nullptr)
        return 1;

    expect (plugin->getName() == "Electry", "instantiated processor has wrong name");
    expect (plugin->acceptsMidi() && ! plugin->producesMidi(),
            "instantiated processor has wrong MIDI capabilities");
    expect (plugin->getTotalNumInputChannels() == 0
                && plugin->getTotalNumOutputChannels() == 2,
            "instantiated VST3 is not a zero-input, stereo instrument");

    using electry::testing::kParameterNames;
    const auto productParameters = findProductParameters (*plugin, kParameterNames);
    if (productParameters.size() != kParameterNames.size())
        return 1;
    constexpr std::size_t ampEnabledIndex = 16;
    auto* const ampEnabled = productParameters[ampEnabledIndex];
    expect (ampEnabled->isDiscrete() && ampEnabled->getNumSteps() == 2
                && ampEnabled->isAutomatable(),
            "VST3 Amp enabled must expose an automatable two-state parameter");
    expect (std::abs (ampEnabled->getDefaultValue()) < 1.0e-6f
                && std::abs (ampEnabled->getValue()) < 1.0e-6f,
            "VST3 Amp enabled must default to Off");
    expect (ampEnabled->getText (0.0f, 128) == "Off"
                && ampEnabled->getText (1.0f, 128) == "On",
            "VST3 Amp enabled must name both toggle states");

    expect (plugin->getNumPrograms() == 19,
            "VST3 does not expose 19 factory programs");
    const std::array<juce::String, 19> expectedPrograms {
        "Init (S-Style Neck)",
        "S Clean Studio", "T Clean Studio",
        "S Glassy Chime", "T Glassy Chime",
        "S Funk Quack", "T Funk Quack",
        "S Warm Blues", "T Warm Blues",
        "S British Crunch", "T British Crunch",
        "S Vintage Drive", "T Vintage Drive",
        "S Hot Rod Lead", "T Hot Rod Lead",
        "S British Rock", "T British Rock",
        "S Modern Metal", "T Modern Metal"
    };
    for (int index = 0; index < static_cast<int> (expectedPrograms.size()); ++index)
        expect (plugin->getProgramName (index) == expectedPrograms[static_cast<std::size_t> (index)],
                "wrong VST3 program at index " + std::to_string (index));

    plugin->prepareToPlay (48000.0, 256);
    plugin->setNonRealtime (true);

    plugin->setCurrentProgram (0);
    flushParameters (*plugin);
    expect (std::abs (ampEnabled->getValue()) < 1.0e-6f,
            "VST3 Init preset unexpectedly enabled Amp");

    // A host may automate a switch with a fractional value that maps to
    // the saved state. Restore into this same instance and read the controller.
    juce::MemoryBlock initState;
    plugin->getStateInformation (initState);
    expect (initState.getSize() > 0, "VST3 returned empty Init state");
    int twoStateControls = 0;
    for (auto* parameter : productParameters)
        if (parameter->getNumSteps() == 2)
        {
            expect (juce::exactlyEqual (parameter->getValue(), parameter->getDefaultValue()),
                    "VST3 Init differs from the default for " + parameter->getName (128).toStdString());
            parameter->setValueNotifyingHost (parameter->getDefaultValue() > 0.5f ? 0.75f : 0.25f);
            ++twoStateControls;
        }
    expect (twoStateControls == 14, "expected 13 switches and the two-way Guitar choice, got "
                                    + std::to_string (twoStateControls));
    flushParameters (*plugin);
    plugin->setStateInformation (initState.getData(), static_cast<int> (initState.getSize()));
    for (auto* parameter : productParameters)
        if (parameter->getNumSteps() == 2)
            expect (juce::exactlyEqual (parameter->getValue(), parameter->getDefaultValue()),
                    "VST3 restored a fractional two-state control: " + parameter->getName (128).toStdString());
    flushParameters (*plugin);

    plugin->setCurrentProgram (1);
    flushParameters (*plugin);
    expect (ampEnabled->getValue() > 0.5f,
            "VST3 S Clean Studio preset did not enable Amp");

    std::vector<float> programValues;
    programValues.reserve (productParameters.size());
    for (auto* parameter : productParameters)
        programValues.push_back (parameter->getValue());

    std::vector<float> savedValues;
    savedValues.reserve (productParameters.size());
    for (std::size_t index = 0; index < productParameters.size(); ++index)
    {
        auto* const parameter = productParameters[index];
        float requested = static_cast<float> (index + 1)
                        / static_cast<float> (productParameters.size() + 1);
        requested = parameter->getValueForText (parameter->getText (requested, 128));
        parameter->setValueNotifyingHost (requested);
    }
    ampEnabled->setValueNotifyingHost (1.0f);
    flushParameters (*plugin);
    expect (std::abs (ampEnabled->getValue() - 1.0f) < 1.0e-6f,
            "VST3 parameter poison did not enable Amp before saving state");
    for (auto* parameter : productParameters)
        savedValues.push_back (parameter->getValue());
    expect (! std::equal (savedValues.begin(), savedValues.end(),
                          programValues.begin(),
                          [] (float left, float right)
                          {
                              return std::abs (left - right) < 1.0e-5f;
                          }),
            "post-program parameter poison did not change the Electry state");

    juce::MemoryBlock state;
    plugin->getStateInformation (state);
    expect (state.getSize() > 0, "VST3 returned empty state");

    auto restored = instantiate (manager, description);
    if (restored != nullptr)
    {
        const auto restoredProductParameters = findProductParameters (
            *restored, kParameterNames);
        restored->prepareToPlay (48000.0, 256);
        restored->setNonRealtime (true);
        restored->setStateInformation (state.getData(), static_cast<int> (state.getSize()));
        flushParameters (*restored);

        expect (restored->getCurrentProgram() == 1,
                "factory program did not survive the VST3 state round-trip");
        expect (restoredProductParameters.size() == savedValues.size(),
                "Electry parameter count changed across the VST3 state round-trip");
        if (restoredProductParameters.size() == savedValues.size())
            for (std::size_t index = 0; index < savedValues.size(); ++index)
            {
                const auto actual = restoredProductParameters[index]->getValue();
                expect (std::abs (actual - savedValues[index]) < 1.0e-5f,
                        std::string ("Electry parameter ") + kParameterNames[index]
                            + " did not survive the VST3 state round-trip (expected "
                            + std::to_string (savedValues[index]) + ", got "
                            + std::to_string (actual) + ")");
            }

        if (restoredProductParameters.size() == kParameterNames.size())
        {
            auto* const restoredAmpEnabled = restoredProductParameters[ampEnabledIndex];
            restoredAmpEnabled->setValueNotifyingHost (0.0f);
            flushParameters (*restored);
            expect (std::abs (restoredAmpEnabled->getValue()) < 1.0e-6f,
                    "VST3 Amp enabled could not be switched Off");
            juce::MemoryBlock offState;
            restored->getStateInformation (offState);
            expect (offState.getSize() > 0, "VST3 returned empty explicit-Off state");
            restoredAmpEnabled->setValueNotifyingHost (1.0f);
            flushParameters (*restored);
            expect (std::abs (restoredAmpEnabled->getValue() - 1.0f) < 1.0e-6f,
                    "VST3 Amp enabled could not be switched On before restoring Off");
            restored->setStateInformation (offState.getData(),
                                             static_cast<int> (offState.getSize()));
            flushParameters (*restored);
            expect (std::abs (restoredAmpEnabled->getValue()) < 1.0e-6f,
                    "VST3 state restore did not preserve explicit Amp Off");
        }
    }

    juce::AudioBuffer<float> audio (std::max (plugin->getTotalNumOutputChannels(), 2),
                                    256);
    double energy = 0.0;
    float peak = 0.0f;
    bool finite = true;
    for (int block = 0; block < 96; ++block)
    {
        audio.clear();
        juce::MidiBuffer midi;
        if (block == 0)
            midi.addEvent (juce::MidiMessage::noteOn (1, 40, 0.9f), 0);
        if (block == 72)
            midi.addEvent (juce::MidiMessage::noteOff (1, 40), 0);

        plugin->processBlock (audio, midi);
        for (int channel = 0; channel < audio.getNumChannels(); ++channel)
            for (int sample = 0; sample < audio.getNumSamples(); ++sample)
            {
                const float value = audio.getSample (channel, sample);
                finite = finite && std::isfinite (value);
                peak = std::max (peak, std::abs (value));
                energy += static_cast<double> (value) * value;
            }
    }
    expect (finite, "VST3 render produced a non-finite sample");
    expect (peak > 1.0e-6f && energy > 1.0e-8,
            "VST3 MIDI render was silent");

    if (restored != nullptr)
        restored->releaseResources();
    plugin->releaseResources();

    if (failures == 0)
        std::cout << "Electry built VST3 artifact smoke test passed "
                  << "(" << productParameters.size() << " product parameters, JUCE wrapper parameters excluded)\n";
    return failures == 0 ? 0 : 1;
}
