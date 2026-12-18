#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace
{
constexpr double sampleRate = 48000.0;
constexpr int blockSize = 512;
int failureCount = 0;

void expect (bool condition, const std::string& message)
{
    if (! condition)
    {
        ++failureCount;
        std::cerr << "FAIL: " << message << '\n';
    }
}

struct ParameterExpectation
{
    const char* id;
    float defaultValue;
    float tolerance;
};

constexpr std::array<ParameterExpectation, 53> expectedParameters {{
    { electry::parameters::guitar,           0.0f,   1.0e-5f },
    { electry::parameters::pickupSelector,   4.0f,   1.0e-5f },
    { electry::parameters::telePickup,       0.0f,   1.0e-5f },
    { electry::parameters::volume,           1.0f,   1.0e-5f },
    { electry::parameters::toneNeck,         1.0f,   1.0e-5f },
    { electry::parameters::toneMiddle,       1.0f,   1.0e-5f },
    // 3.11.0's fitted pick line, chosen again by ear in 3.12.1 (Docs/decisions.md, 2026-12-16).
    { electry::parameters::pickPosition,     109.0f, 1.0e-4f },
    { electry::parameters::pick,             0.5f,   1.0e-5f },
    { electry::parameters::strum,            8.0f,   1.0e-4f },
    { electry::parameters::releaseNoise,     0.5f,   1.0e-5f },
    { electry::parameters::playerNoise,      0.0f,   1.0e-5f },
    { electry::parameters::timingSync,       0.0f,   1.0e-5f },
    { electry::parameters::articulationTiming, 0.5f, 1.0e-5f },
    { electry::parameters::fingerBend,       0.0f,   1.0e-5f },
    { electry::parameters::lookahead,        0.0f,   1.0e-5f },
    { electry::parameters::output,           0.0f,   1.0e-5f },
    { electry::parameters::ampEnabled,       0.0f,   1.0e-5f },
    { electry::parameters::cabinetEnabled,   0.0f,   1.0e-5f },
    { electry::parameters::ampModel,         0.0f,   1.0e-5f },
    { electry::parameters::ampChannel,       0.0f,   1.0e-5f },
    { electry::parameters::ampGain,          0.5f,   1.0e-5f },
    { electry::parameters::ampBass,          0.5f,   1.0e-5f },
    { electry::parameters::ampMiddle,        0.5f,   1.0e-5f },
    { electry::parameters::ampTreble,        0.5f,   1.0e-5f },
    { electry::parameters::ampPresence,      0.5f,   1.0e-5f },
    { electry::parameters::ampMaster,        0.5f,   1.0e-5f },
    { electry::parameters::cabinet,          0.0f,   1.0e-5f },
    { electry::parameters::micLeftEnabled,   1.0f,   1.0e-5f },
    { electry::parameters::micLeftType,      0.0f,   1.0e-5f },
    { electry::parameters::micLeftPosition,  0.0f,   1.0e-5f },
    { electry::parameters::micLeftDistance,  3.0f,   1.0e-4f },
    { electry::parameters::micLeftAngle,     0.0f,   1.0e-4f },
    { electry::parameters::micLeftVolume,    0.0f,   1.0e-4f },
    { electry::parameters::micLeftPan,    -100.0f,   1.0e-4f },
    { electry::parameters::micLeftPhase,     0.0f,   1.0e-5f },
    { electry::parameters::micRightEnabled,  1.0f,   1.0e-5f },
    { electry::parameters::micRightType,     0.0f,   1.0e-5f },
    { electry::parameters::micRightPosition, 0.0f,   1.0e-5f },
    { electry::parameters::micRightDistance, 3.0f,   1.0e-4f },
    { electry::parameters::micRightAngle,    0.0f,   1.0e-4f },
    { electry::parameters::micRightVolume,   0.0f,   1.0e-4f },
    { electry::parameters::micRightPan,    100.0f,   1.0e-4f },
    { electry::parameters::micRightPhase,    0.0f,   1.0e-5f },
    { electry::parameters::room,             1.0f,   1.0e-5f },
    { electry::parameters::spring,           0.0f,   1.0e-5f },
    { electry::parameters::doubleMode,       0.0f,   1.0e-5f },
    { electry::parameters::oversampling,     0.0f,   1.0e-5f },
    { electry::parameters::ampMix,           1.0f,   1.0e-5f },
    { electry::parameters::ampDryPhase,      0.0f,   1.0e-5f },
    { electry::parameters::cabinetMix,       1.0f,   1.0e-5f },
    { electry::parameters::cabinetDryPhase,  0.0f,   1.0e-5f },
    { electry::parameters::stringMicMix,     0.0f,   1.0e-5f },
    { electry::parameters::stringMicPhase,   0.0f,   1.0e-5f },
}};

float parameterValue (const ElectryAudioProcessor& processor, const char* id)
{
    const auto* value = processor.parameters.getRawParameterValue (id);
    expect (value != nullptr, std::string ("missing parameter ") + id);
    return value != nullptr ? value->load (std::memory_order_relaxed) : 0.0f;
}

void setParameterValue (ElectryAudioProcessor& processor, const char* id, float plainValue)
{
    auto* parameter = processor.parameters.getParameter (id);
    expect (parameter != nullptr, std::string ("cannot set missing parameter ") + id);
    if (parameter != nullptr)
        parameter->setValueNotifyingHost (parameter->convertTo0to1 (plainValue));
}

void renderBlock (ElectryAudioProcessor& processor, juce::AudioBuffer<float>& audio,
                  juce::MidiBuffer& midi, int numSamples = blockSize)
{
    audio.setSize (2, numSamples, false, false, true);
    audio.clear();
    processor.processBlock (audio, midi);
    midi.clear();
}

std::vector<float> renderSeconds (ElectryAudioProcessor& processor, double seconds, int channel = 0)
{
    juce::AudioBuffer<float> audio;
    juce::MidiBuffer empty;
    std::vector<float> out;
    int remaining = static_cast<int> (seconds * sampleRate);
    out.reserve (static_cast<std::size_t> (std::max (0, remaining)));
    while (remaining > 0)
    {
        const int n = std::min (blockSize, remaining);
        renderBlock (processor, audio, empty, n);
        const auto* ptr = audio.getReadPointer (channel);
        out.insert (out.end(), ptr, ptr + n);
        remaining -= n;
    }
    return out;
}

bool allFinite (const std::vector<float>& data)
{
    for (float x : data)
        if (! std::isfinite (x))
            return false;
    return true;
}

double rmsLevel (const std::vector<float>& data)
{
    if (data.empty())
        return 0.0;
    double sum = 0.0;
    for (float x : data)
        sum += static_cast<double> (x) * x;
    return std::sqrt (sum / static_cast<double> (data.size()));
}

double rmsDifference (const std::vector<float>& a, const std::vector<float>& b)
{
    const std::size_t n = std::min (a.size(), b.size());
    if (n == 0)
        return 0.0;
    double sum = 0.0;
    for (std::size_t i = 0; i < n; ++i)
    {
        const double d = static_cast<double> (a[i]) - static_cast<double> (b[i]);
        sum += d * d;
    }
    return std::sqrt (sum / static_cast<double> (n));
}

juce::Image renderEditorSnapshot (juce::AudioProcessorEditor& editor)
{
    editor.setOpaque (true);
    return editor.createComponentSnapshot (editor.getLocalBounds(), false, 1.0f);
}

void testParameterLayoutAndDefaults()
{
    auto p = std::make_unique<ElectryAudioProcessor>();
    expect (p->getParameters().size() == static_cast<int> (expectedParameters.size()),
            "processor does not expose exact 53 APVTS parameters");
    auto* const osParam = p->parameters.getParameter (electry::parameters::oversampling);
    expect (osParam != nullptr && ! osParam->isAutomatable(),
            "Oversampling parameter must exist and be non-automatable");

    std::set<std::string> uniqueIds;
    for (std::size_t i = 0; i < expectedParameters.size(); ++i)
    {
        const auto& e = expectedParameters[i];
        expect (uniqueIds.insert (e.id).second, std::string ("duplicate ID ") + e.id);
        const auto* indexed = dynamic_cast<juce::AudioProcessorParameterWithID*> (
            p->getParameters()[static_cast<int> (i)]);
        expect (indexed != nullptr && indexed->paramID == e.id,
                std::string ("parameter index drifted at ") + std::to_string (i));
        const float actual = parameterValue (*p, e.id);
        expect (std::abs (actual - e.defaultValue) <= e.tolerance,
                std::string ("wrong default for ") + e.id + ": " + std::to_string (actual));
    }

    for (const char* removed : { "bodyWood", "bodySize", "bodyShape", "construction",
                                 "scaleLength", "stringGauge", "vibratoDepth",
                                 "distortion", "compressor", "delay", "fxOversampling",
                                 "fxEnabled", "outputMode", "sympathetic", "resonanceDepth",
                                 "tremoloRate", "tone", "pickupType" })
        expect (p->parameters.getParameter (removed) == nullptr,
                std::string ("legacy 8-string/FX parameter still present: ") + removed);
}

void testFactoryProgramsAndFormatting()
{
    auto p = std::make_unique<ElectryAudioProcessor>();
    expect (p->getNumPrograms() == 19, "expected 19 factory programs");

    p->setCurrentProgram (2); // T Clean Studio
    expect (parameterValue (*p, electry::parameters::guitar) > 0.5f
                && parameterValue (*p, electry::parameters::ampEnabled) > 0.5f
                && parameterValue (*p, electry::parameters::cabinetEnabled) > 0.5f,
            "T Clean Studio did not switch to amped T-Style guitar");

    p->setCurrentProgram (13); // S Hot Rod Lead
    expect (parameterValue (*p, electry::parameters::ampEnabled) > 0.5f
                && std::abs (parameterValue (*p, electry::parameters::ampModel) - 0.0f) < 1e-4f
                && std::abs (parameterValue (*p, electry::parameters::ampChannel) - 2.0f) < 1e-4f
                && std::abs (parameterValue (*p, electry::parameters::cabinet) - 2.0f) < 1e-4f,
            "S Hot Rod Lead did not configure American + Distortion + 4x12 V");

    p->setCurrentProgram (9); // S British Crunch
    expect (parameterValue (*p, electry::parameters::ampEnabled) > 0.5f
                && std::abs (parameterValue (*p, electry::parameters::ampModel) - 1.0f) < 1e-4f
                && std::abs (parameterValue (*p, electry::parameters::ampChannel) - 1.0f) < 1e-4f,
            "S British Crunch did not configure British Overdrive channel");

    p->setCurrentProgram (17); // S Modern Metal
    expect (parameterValue (*p, electry::parameters::ampEnabled) > 0.5f
                && std::abs (parameterValue (*p, electry::parameters::ampModel) - 2.0f) < 1e-4f
                && std::abs (parameterValue (*p, electry::parameters::ampChannel) - 2.0f) < 1e-4f
                && std::abs (parameterValue (*p, electry::parameters::cabinet) - 2.0f) < 1e-4f,
            "S Modern Metal did not configure California + Distortion + 4x12 V");

    p->setCurrentProgram (5); // S Funk Quack
    expect (parameterValue (*p, electry::parameters::timingSync) > 0.5f
                && std::abs (parameterValue (*p, electry::parameters::articulationTiming) - 0.25f) < 1e-4f,
            "S Funk Quack did not enable Tempo Sync 1/16");

    p->setCurrentProgram (0); // Init
    expect (parameterValue (*p, electry::parameters::ampEnabled) < 0.5f
                && parameterValue (*p, electry::parameters::guitar) < 0.5f,
            "Init did not reset to DI S-Style");

    const auto checkText = [&] (const char* id, float val, const char* expected) {
        auto* param = p->parameters.getParameter (id);
        const auto got = param->getText (param->convertTo0to1 (val), 64);
        expect (got == expected, std::string ("text mismatch for ") + id + ": " + got.toStdString());
        const float roundTripped = param->convertFrom0to1 (param->getValueForText (got));
        expect (std::abs (roundTripped - val) < 0.25f,
                std::string ("text parse mismatch for ") + id);
    };
    checkText (electry::parameters::guitar, 0.0f, "S-Style");
    checkText (electry::parameters::guitar, 1.0f, "T-Style");
    checkText (electry::parameters::ampModel, 0.0f, "American");
    checkText (electry::parameters::ampModel, 1.0f, "British");
    checkText (electry::parameters::ampModel, 2.0f, "California");
    checkText (electry::parameters::cabinet, 0.0f, "1x12 Open");
    checkText (electry::parameters::cabinet, 1.0f, "4x12 T");
    checkText (electry::parameters::cabinet, 2.0f, "4x12 V");
    checkText (electry::parameters::micLeftType, 0.0f, "Dynamic");
    checkText (electry::parameters::micLeftType, 1.0f, "Large Dynamic");
    checkText (electry::parameters::micLeftType, 2.0f, "Ribbon");
    checkText (electry::parameters::micLeftType, 3.0f, "FET Condenser");
    checkText (electry::parameters::micLeftType, 4.0f, "Tube Condenser");
    checkText (electry::parameters::micLeftType, 5.0f, "Omni Condenser");
    setParameterValue (*p, electry::parameters::timingSync, 0.0f);
    checkText (electry::parameters::articulationTiming, 0.5f, "1.00x");
    setParameterValue (*p, electry::parameters::timingSync, 1.0f);
    checkText (electry::parameters::articulationTiming, 0.25f, "1/16");
    checkText (electry::parameters::articulationTiming, 0.75f, "1/8");
    setParameterValue (*p, electry::parameters::timingSync, 0.0f);
    checkText (electry::parameters::volume, 1.0f, "10.0");
    checkText (electry::parameters::pickPosition, 109.0f, "109 mm");
    checkText (electry::parameters::strum, 8.0f, "8.0 ms");
    checkText (electry::parameters::output, 6.0f, "+6.0 dB");
    checkText (electry::parameters::micLeftAngle, 45.0f, "45 deg");
    checkText (electry::parameters::micLeftVolume, -6.0f, "-6.0 dB");
    checkText (electry::parameters::micLeftPan, -50.0f, "L 50");
    checkText (electry::parameters::micLeftPan, 0.0f, "C");
    checkText (electry::parameters::micRightPan, 75.0f, "R 75");
    checkText (electry::parameters::room, 1.0f, "100%");
}

void testFractionalToggleRestore()
{
    auto processor = std::make_unique<ElectryAudioProcessor>();
    juce::MemoryBlock state;
    processor->getStateInformation (state);
    int toggles = 0;
    for (auto* parameter : processor->getParameters())
        if (parameter->isBoolean())
        {
            expect (juce::exactlyEqual (parameter->getValue(), parameter->getDefaultValue()),
                    "unexpected initial switch value for " + parameter->getName (128).toStdString());
            // The logical state stays the same, but the host float changes.
            parameter->setValueNotifyingHost (parameter->getDefaultValue() > 0.5f ? 0.75f : 0.25f);
            ++toggles;
        }

    expect (toggles == 13, "unexpected number of toggle parameters");
    processor->setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    for (auto* parameter : processor->getParameters())
        if (parameter->isBoolean())
            expect (juce::exactlyEqual (parameter->getValue(), parameter->getDefaultValue()),
                    "fractional toggle survived restore: " + parameter->getName (128).toStdString());
}

void testStateRoundTripAndMalformedChunks()
{
    auto p = std::make_unique<ElectryAudioProcessor>();
    p->setCurrentProgram (9); // S British Crunch
    setParameterValue (*p, electry::parameters::ampGain, 0.77f);
    setParameterValue (*p, electry::parameters::lookahead, 1.0f);

    juce::MemoryBlock state;
    p->getStateInformation (state);
    expect (state.getSize() > 0, "state serialization was empty");

    auto q = std::make_unique<ElectryAudioProcessor>();
    q->setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    expect (q->getCurrentProgram() == 9
                && std::abs (parameterValue (*q, electry::parameters::ampGain) - 0.77f) < 1e-3f
                && parameterValue (*q, electry::parameters::ampEnabled) > 0.5f
                && parameterValue (*q, electry::parameters::lookahead) > 0.5f,
            "state round-trip dropped preset or parameter values");

    // Hostile/corrupt XML payloads must not crash or inject invalid values.
    const char* badXml = "<!DOCTYPE foo><!ENTITY xxe \"abc\"><ELECTRY_STATE/>";
    q->setStateInformation (badXml, static_cast<int> (std::strlen (badXml)));
    q->setStateInformation (nullptr, 0);
}

void testAudioKeyswitchesAndStratTeleAmp()
{
    auto p = std::make_unique<ElectryAudioProcessor>();
    expect (p->acceptsMidi() && ! p->producesMidi() && p->supportsMPE(),
            "MIDI / MPE bus capability mismatch");

    p->prepareToPlay (sampleRate, blockSize);
    const int baseLatency = p->getLatencySamples();
    expect (baseLatency > 0 && baseLatency < 512, "unexpected base limiter latency");

    // Trigger Lookahead and verify host latency increases (~2400 samples + limiter).
    setParameterValue (*p, electry::parameters::lookahead, 1.0f);
    renderSeconds (*p, 0.02);
    expect (p->getLatencySamples() > baseLatency + 1500, "Lookahead did not report increased latency");
    setParameterValue (*p, electry::parameters::lookahead, 0.0f);
    renderSeconds (*p, 0.02);

    // Keyswitches + playable note audio.
    juce::AudioBuffer<float> buf;
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, electry::StratPerformer::firstStrokeKey + 1, (juce::uint8) 100), 0); // Up
    midi.addEvent (juce::MidiMessage::noteOn (1, electry::StratPerformer::firstArticulationKey + 2, (juce::uint8) 100), 0); // Legato
    midi.addEvent (juce::MidiMessage::noteOn (1, 40, (juce::uint8) 110), 10);
    renderBlock (*p, buf, midi, blockSize);
    const auto stratAudio = renderSeconds (*p, 0.25);
    expect (allFinite (stratAudio) && rmsLevel (stratAudio) > 0.01, "Strat note produced invalid or silent audio");
    expect (p->getCurrentStrokeIndex() == 1 && p->getCurrentArticulationIndex() == 2,
            "keyswitches did not update processor state display");

    // Switch to Tele bridge + Amp On -> stereo cabinet + room audio.
    setParameterValue (*p, electry::parameters::guitar, 1.0f);
    setParameterValue (*p, electry::parameters::ampEnabled, 1.0f);
    setParameterValue (*p, electry::parameters::cabinetEnabled, 1.0f);
    setParameterValue (*p, electry::parameters::micLeftPosition, 0.0f);
    setParameterValue (*p, electry::parameters::micRightType, 2.0f);
    setParameterValue (*p, electry::parameters::micRightDistance, 30.0f);
    renderSeconds (*p, 0.15); // warm up amp rig
    midi.addEvent (juce::MidiMessage::noteOn (1, 45, (juce::uint8) 115), 0);
    renderBlock (*p, buf, midi, blockSize);
    const auto left = renderSeconds (*p, 0.25, 0);
    // Re-trigger and capture both channels simultaneously.
    p->requestPanic();
    renderSeconds (*p, 0.02);
    midi.addEvent (juce::MidiMessage::noteOn (1, 45, (juce::uint8) 115), 0);
    renderBlock (*p, buf, midi, blockSize);
    juce::AudioBuffer<float> stereoBuf;
    juce::MidiBuffer empty;
    renderBlock (*p, stereoBuf, empty, 4096);
    std::vector<float> chL (stereoBuf.getReadPointer (0), stereoBuf.getReadPointer (0) + 4096);
    std::vector<float> chR (stereoBuf.getReadPointer (1), stereoBuf.getReadPointer (1) + 4096);
    expect (allFinite (chL) && allFinite (chR) && rmsLevel (chL) > 0.01 && rmsDifference (chL, chR) > 1e-3,
            "dual mics on Amp cabinet did not produce distinct finite stereo channels");

    // Verify runtime oversampling switching updates latency cleanly when amp is active (amp 11/15 + engine 15/19).
    const int baseAmpLatency = p->getLatencySamples();
    setParameterValue (*p, electry::parameters::oversampling, 1.0f); // 2x
    renderSeconds (*p, 0.02);
    expect (p->getLatencySamples() == baseAmpLatency + 26,
            "2x oversampling did not add 26 host samples of engine+amp latency at 48 kHz");
    setParameterValue (*p, electry::parameters::oversampling, 2.0f); // 4x
    renderSeconds (*p, 0.02);
    expect (p->getLatencySamples() == baseAmpLatency + 34,
            "4x oversampling did not add 34 host samples of engine+amp latency at 48 kHz");
    setParameterValue (*p, electry::parameters::oversampling, 0.0f); // back to 1x
    renderSeconds (*p, 0.02);
    expect (p->getLatencySamples() == baseAmpLatency,
            "1x oversampling did not return to zero engine+amp latency");

    // Verify turning amp off drops CaliforniaLead 1x latency immediately without getting stuck.
    setParameterValue (*p, electry::parameters::ampModel, 2.0f); // California
    renderSeconds (*p, 0.01);
    expect (p->getLatencySamples() == baseAmpLatency + 11,
            "California 1x did not add 11 samples of adaptive preamp latency");
    setParameterValue (*p, electry::parameters::ampEnabled, 0.0f);
    renderSeconds (*p, 0.002); // shorter than ampMix fade
    expect (p->getLatencySamples() == baseAmpLatency,
            "turning amp off did not drop amp latency immediately");
    setParameterValue (*p, electry::parameters::ampEnabled, 1.0f);
    setParameterValue (*p, electry::parameters::ampModel, 0.0f);
    renderSeconds (*p, 0.02);

    // Verify all 3 ampModel choices (American, British, California) produce distinct guitar outputs.
    setParameterValue (*p, electry::parameters::ampChannel, 1.0f);
    setParameterValue (*p, electry::parameters::ampGain, 0.65f);
    std::array<std::vector<float>, 3> modelWaves {};
    for (int m = 0; m < 3; ++m)
    {
        p->requestPanic();
        setParameterValue (*p, electry::parameters::ampModel, static_cast<float> (m));
        renderSeconds (*p, 0.15);
        juce::MidiBuffer mMidi;
        mMidi.addEvent (juce::MidiMessage::noteOn (1, 45, (juce::uint8) 110), 0);
        renderBlock (*p, buf, mMidi, blockSize);
        modelWaves[static_cast<std::size_t> (m)] = renderSeconds (*p, 0.12, 0);
        expect (allFinite (modelWaves[static_cast<std::size_t> (m)]) && rmsLevel (modelWaves[static_cast<std::size_t> (m)]) > 0.005,
                "ampModel choice produced silent or non-finite output");
    }
    expect (rmsDifference (modelWaves[0], modelWaves[1]) > 1e-3
                && rmsDifference (modelWaves[1], modelWaves[2]) > 1e-3,
            "ampModel 0/1/2 (American/British/California) did not route to distinct guitar circuits");

    // Verify all 18 factory programs render finite audio cleanly.
    for (int prog = 0; prog < p->getNumPrograms(); ++prog)
    {
        p->requestPanic();
        p->setCurrentProgram (prog);
        renderSeconds (*p, 0.12);
        juce::MidiBuffer pMidi;
        pMidi.addEvent (juce::MidiMessage::noteOn (1, 52, (juce::uint8) 105), 0);
        renderBlock (*p, buf, pMidi, blockSize);
        const auto seg = renderSeconds (*p, 0.10, 0);
        expect (allFinite (seg) && rmsLevel (seg) > 0.001,
                std::string ("factory program ") + std::to_string (prog) + " failed audio check");
    }

    // Mod wheel CC1, Panic / releaseResources lifecycle.
    midi.addEvent (juce::MidiMessage::controllerEvent (1, 1, 127), 0);
    renderBlock (*p, buf, midi, blockSize);
    expect (p->getMidiMutePressureForDisplay() == 127, "CC1 palm mute did not publish to display");
    p->releaseResources();
}

void testDecodePitchBendAndMpe()
{
    expect (std::abs (ElectryAudioProcessor::decodePitchBend14 (0x00, 0x40)) < 1e-6f, "center bend != 0");
    expect (std::abs (ElectryAudioProcessor::decodePitchBend14 (0x00, 0x00) + 1.0f) < 1e-6f, "min bend != -1");
    expect (std::abs (ElectryAudioProcessor::decodePitchBend14 (0x7f, 0x7f) - 1.0f) < 1e-6f, "max bend != +1");

    auto p = std::make_unique<ElectryAudioProcessor>();
    p->prepareToPlay (sampleRate, blockSize);
    juce::AudioBuffer<float> buf;
    juce::MidiBuffer midi;
    // Lower MPE zone with 15 member channels.
    for (const auto msg : juce::MPEMessages::setLowerZone (15))
        midi.addEvent (msg.getMessage(), 0);
    midi.addEvent (juce::MidiMessage::noteOn (2, 52, (juce::uint8) 100), 10);
    midi.addEvent (juce::MidiMessage::pitchWheel (2, 16383), 20);
    renderBlock (*p, buf, midi, blockSize);
    const auto out = renderSeconds (*p, 0.15);
    expect (allFinite (out) && rmsLevel (out) > 1e-3, "MPE member note/bend render failed");
    p->releaseResources();
}

void testEditorRenderingAndSnapshot()
{
    auto p = std::make_unique<ElectryAudioProcessor>();
    p->setCurrentProgram (8); // T Warm Blues so knobs showcase active Amp + Cab state
    p->prepareToPlay (sampleRate, blockSize);
    std::unique_ptr<juce::AudioProcessorEditor> editor (p->createEditor());
    expect (editor != nullptr, "processor did not create editor");
    if (editor == nullptr)
        return;

    expect (editor->getWidth() == 1180 && editor->getHeight() == 910,
            "editor size did not match 1180 x 910");

    auto& laf = editor->getLookAndFeel();
    const auto popupBg = laf.findColour (juce::PopupMenu::backgroundColourId);
    const auto popupHi = laf.findColour (juce::PopupMenu::highlightedBackgroundColourId);
    expect (popupBg == laf.findColour (juce::ComboBox::backgroundColourId)
                && popupHi == juce::Colour (0xfff17a4b),
            "popup palette mismatch");

    std::vector<ElectryKnob*> knobs;
    for (auto* child : editor->getChildren())
    {
        if (auto* knob = dynamic_cast<ElectryKnob*> (child))
            knobs.push_back (knob);
        if (child->isVisible())
            expect (editor->getLocalBounds().contains (child->getBounds()),
                    "child escaped editor bounds: " + child->getName().toStdString());
    }
    expect (knobs.size() == 31u, "expected 31 knob controls, got " + std::to_string (knobs.size()));

    const auto checkTabKnobs = [&] (const char* tabName)
    {
        for (std::size_t i = 0; i < knobs.size(); ++i)
        {
            auto* k = knobs[i];
            if (! k->isVisible())
                continue;
            expect (editor->getLocalBounds().contains (k->getBounds()),
                    std::string (tabName) + " knob outside editor bounds: " + k->getName().toStdString());
            expect (k->getWidth() >= 60 && k->getHeight() >= 96,
                    std::string (tabName) + " knob below minimum readable bounds: " + k->getName().toStdString());
            auto* param = p->parameters.getParameter (k->getComponentID());
            auto acc = k->slider.createAccessibilityHandler();
            expect (param != nullptr && acc != nullptr && k->slider.getWantsKeyboardFocus()
                        && k->slider.getTooltip().contains ("Double-click to reset to its default"),
                    "knob accessibility contract incomplete: " + k->getName().toStdString());
            for (std::size_t j = i + 1; j < knobs.size(); ++j)
                if (knobs[j]->isVisible())
                    expect (! k->getBounds().intersects (knobs[j]->getBounds()),
                            std::string (tabName) + " overlapping knobs: " + k->getName().toStdString()
                                + " and " + knobs[j]->getName().toStdString());
        }
    };

    checkTabKnobs ("PLAY");

    // Verify AMP & MICS tab switches cleanly without overlap or blank frames.
    juce::Button* playTab = nullptr;
    juce::Button* ampTab = nullptr;
    for (auto* child : editor->getChildren())
        if (auto* btn = dynamic_cast<juce::Button*> (child))
        {
            if (btn->getComponentID() == "playTab") playTab = btn;
            else if (btn->getComponentID() == "ampTab") ampTab = btn;
        }
    expect (playTab != nullptr && ampTab != nullptr, "missing PLAY / AMP & MICS tab buttons");
    expect (playTab != nullptr && playTab->getToggleState() && ampTab != nullptr && ! ampTab->getToggleState(),
            "PLAY tab button should be toggled on initially");
    ElectryKnob* toneNeck = nullptr;
    for (auto* k : knobs)
        if (k->getComponentID() == electry::parameters::toneNeck)
            toneNeck = k;
    expect (toneNeck != nullptr && toneNeck->getLabelText() == "TONE"
                && toneNeck->slider.getTooltip().startsWith ("Tone:"),
            "T-Style preset should label neck tone knob as TONE with matching tooltip");
    if (ampTab != nullptr)
    {
        // triggerClick() only posts the click, which this loop-less test never
        // delivers; onClick switches the tab now.
        ampTab->onClick();
        expect (ampTab->getToggleState() && ! playTab->getToggleState(),
                "AMP & MICS tab button should be toggled on after switch");
        checkTabKnobs ("AMP & MICS");
        const auto ampSnap = renderEditorSnapshot (*editor);
        int ampLit = 0;
        for (int y = 0; y < ampSnap.getHeight(); y += 8)
            for (int x = 0; x < ampSnap.getWidth(); x += 8)
                if (ampSnap.getPixelAt (x, y).getPerceivedBrightness() > 0.05f)
                    ++ampLit;
        expect (ampLit > 100, "AMP & MICS editor snapshot appears blank");
        const auto ampPath = juce::SystemStats::getEnvironmentVariable ("ELECTRY_AMP_SNAPSHOT", {});
        if (ampPath.isNotEmpty())
        {
            const juce::File file { ampPath };
            file.getParentDirectory().createDirectory();
            juce::FileOutputStream out { file };
            juce::PNGImageFormat png;
            expect (out.openedOk() && out.setPosition (0) && out.truncate()
                        && png.writeImageToStream (ampSnap, out),
                    "failed writing AMP & MICS editor PNG snapshot");
            out.flush();
        }
        if (playTab != nullptr)
            playTab->onClick();
    }

    // Export screenshot of the coherent Crunch Room state when requested by
    // RenderEditorScreenshot.cmake.
    const auto snapshot = renderEditorSnapshot (*editor);
    int lit = 0;
    for (int y = 0; y < snapshot.getHeight(); y += 8)
        for (int x = 0; x < snapshot.getWidth(); x += 8)
            if (snapshot.getPixelAt (x, y).getPerceivedBrightness() > 0.05f)
                ++lit;
    expect (lit > 100, "editor snapshot appears blank");

    const auto path = juce::SystemStats::getEnvironmentVariable ("ELECTRY_EDITOR_SNAPSHOT", {});
    if (path.isNotEmpty())
    {
        const juce::File file { path };
        file.getParentDirectory().createDirectory();
        juce::FileOutputStream out { file };
        juce::PNGImageFormat png;
        expect (out.openedOk() && out.setPosition (0) && out.truncate()
                    && png.writeImageToStream (snapshot, out),
                "failed writing editor PNG snapshot");
        out.flush();
    }

    p->releaseResources();
}

void testPhase31ProcessorFixes()
{
    // 1. setCurrentProgram preserves oversampling across factory program switches.
    {
        auto p = std::make_unique<ElectryAudioProcessor>();
        p->prepareToPlay (sampleRate, blockSize);
        p->setCurrentProgram (8); // T Warm Blues at 1x oversampling
        renderSeconds (*p, 0.02);
        const int bluesLatency1x = p->getLatencySamples();
        p->setCurrentProgram (0); // Init
        setParameterValue (*p, electry::parameters::oversampling, 2.0f); // 4x
        p->setCurrentProgram (8); // T Warm Blues must keep 4x oversampling
        expect (std::abs (parameterValue (*p, electry::parameters::oversampling) - 2.0f) < 1e-4f,
                "setCurrentProgram reset user oversampling choice");
        renderSeconds (*p, 0.02);
        expect (p->getLatencySamples() > bluesLatency1x + 20,
                "setCurrentProgram dropped oversampling engine+amp latency");
        p->releaseResources();
    }

    // 2. processBlockBypassed clears audio, clears MIDI bitmask, and resets sounding notes.
    {
        auto p = std::make_unique<ElectryAudioProcessor>();
        p->prepareToPlay (sampleRate, blockSize);
        juce::AudioBuffer<float> buf (2, blockSize);
        juce::MidiBuffer midi;
        midi.addEvent (juce::MidiMessage::noteOn (1, 52, (juce::uint8) 115), 0);
        renderBlock (*p, buf, midi, blockSize);
        const auto maskWhileHeld = p->getActiveMidiNotesLo();
        expect (((maskWhileHeld >> 52) & 1ull) != 0ull,
                "active MIDI note bitmask did not set note 52 on noteOn");
        buf.setSize (2, blockSize, false, false, true);
        for (int c = 0; c < 2; ++c)
            std::fill_n (buf.getWritePointer (c), blockSize, 0.5f);
        p->processBlockBypassed (buf, midi);
        std::vector<float> byp (buf.getReadPointer (0), buf.getReadPointer (0) + blockSize);
        expect (rmsLevel (byp) == 0.0 && p->getActiveMidiNotesLo() == 0ull
                    && p->getActiveVoiceCount() == 0,
                "processBlockBypassed did not silence buffer and reset active notes");
        p->releaseResources();
    }

    // 3. Same-sample CC 120 settles before Note On in the same sample position.
    {
        auto p = std::make_unique<ElectryAudioProcessor>();
        p->prepareToPlay (sampleRate, blockSize);
        juce::AudioBuffer<float> buf;
        juce::MidiBuffer midi;
        midi.addEvent (juce::MidiMessage::noteOn (1, 45, (juce::uint8) 100), 0);
        renderBlock (*p, buf, midi, blockSize);
        // Host sends Note On BEFORE CC 120 at sample 0 in buffer iteration order.
        midi.addEvent (juce::MidiMessage::noteOn (1, 55, (juce::uint8) 115), 0);
        midi.addEvent (juce::MidiMessage::controllerEvent (1, 120, 0), 0);
        renderBlock (*p, buf, midi, blockSize);
        const auto audio = renderSeconds (*p, 0.12);
        expect (p->getActiveVoiceCount() == 1 && rmsLevel (audio) > 0.005,
                "same-sample CC 120 wiped out co-located Note On");
        p->releaseResources();
    }

    // 4. Fractional AudioParameterChoice state restore normalizes host float.
    {
        auto p = std::make_unique<ElectryAudioProcessor>();
        juce::MemoryBlock state;
        p->getStateInformation (state);
        auto* guitarParam = p->parameters.getParameter (electry::parameters::guitar);
        expect (guitarParam != nullptr, "missing guitar parameter");
        if (guitarParam != nullptr)
        {
            guitarParam->setValueNotifyingHost (0.3f);
            p->setStateInformation (state.getData(), static_cast<int> (state.getSize()));
            expect (juce::exactlyEqual (guitarParam->getValue(), guitarParam->getDefaultValue()),
                    "fractional AudioParameterChoice value survived restore");
        }
    }

    // 5. MPE master pitch bend RPN 0 scales master bend & member channel pressure is isolated.
    {
        auto p = std::make_unique<ElectryAudioProcessor>();
        p->prepareToPlay (sampleRate, blockSize);
        juce::AudioBuffer<float> buf;
        juce::MidiBuffer midi;
        for (const auto msg : juce::MPEMessages::setLowerZone (15))
            midi.addEvent (msg.getMessage(), 0);
        // Set master channel 1 bend range = 4 semitones via RPN 0 (default 2).
        midi.addEvent (juce::MidiMessage::controllerEvent (1, 101, 0), 0);
        midi.addEvent (juce::MidiMessage::controllerEvent (1, 100, 0), 0);
        midi.addEvent (juce::MidiMessage::controllerEvent (1, 6, 4), 0);
        midi.addEvent (juce::MidiMessage::noteOn (2, 64, (juce::uint8) 100), 1);
        midi.addEvent (juce::MidiMessage::noteOn (3, 59, (juce::uint8) 100), 1);
        midi.addEvent (juce::MidiMessage::channelPressureChange (2, 100), 2);
        midi.addEvent (juce::MidiMessage::channelPressureChange (3, 90), 2);
        midi.addEvent (juce::MidiMessage::pitchWheel (1, 12288), 2); // +0.5 wheel * (4/2) -> +1.0
        renderBlock (*p, buf, midi, blockSize);
        // Release channel 2; channel 3 pressure stays intact without throwing/zeroing.
        midi.addEvent (juce::MidiMessage::noteOff (2, 64), 0);
        renderBlock (*p, buf, midi, blockSize);
        const auto tail = renderSeconds (*p, 0.08);
        expect (allFinite (tail) && p->getActiveVoiceCount() == 1 && rmsLevel (tail) > 0.005,
                "MPE master bend RPN 0 or member pressure release failed");

        // RPN 0 on member ch 16 under a 15-member lower zone must not misroute to upper master.
        midi.addEvent (juce::MidiMessage::controllerEvent (16, 101, 0), 0);
        midi.addEvent (juce::MidiMessage::controllerEvent (16, 100, 0), 0);
        midi.addEvent (juce::MidiMessage::controllerEvent (16, 6, 12), 0);
        midi.addEvent (juce::MidiMessage::noteOn (16, 67, (juce::uint8) 100), 1);
        midi.addEvent (juce::MidiMessage::pitchWheel (16, 16383), 2);
        renderBlock (*p, buf, midi, blockSize);
        // RPN 6 = 0 deactivates lower zone and must release held member notes on ch 3 and ch 16.
        for (const auto msg : juce::MPEMessages::setLowerZone (0))
            midi.addEvent (msg.getMessage(), 0);
        renderBlock (*p, buf, midi, blockSize);
        expect (p->getActiveVoiceCount() == 0 && p->getActiveMidiNotesLo() == 0ull
                    && p->getActiveMidiNotesHi() == 0ull,
                "MPE zone deactivation did not release active member notes");

        // CC 123 clears held notes/pressure; processBlockBypassed ignores pre-prepare calls & clears panic.
        midi.addEvent (juce::MidiMessage::noteOn (1, 52, (juce::uint8) 100), 0);
        midi.addEvent (juce::MidiMessage::channelPressureChange (1, 90), 1);
        midi.addEvent (juce::MidiMessage::controllerEvent (1, 123, 0), 2);
        renderBlock (*p, buf, midi, blockSize);
        p->requestPanic();
        buf.setSize (2, blockSize, false, false, true);
        p->processBlockBypassed (buf, midi);
        p->triggerKeyswitch (60, true);
        midi.clear();
        renderBlock (*p, buf, midi, blockSize);
        expect (p->getActiveVoiceCount() == 1,
                "processBlockBypassed left stale panicRequested that dropped freshly queued UI note");
        p->releaseResources();

        auto unprepped = std::make_unique<ElectryAudioProcessor>();
        juce::AudioBuffer<float> unpreppedBuf (2, blockSize);
        juce::MidiBuffer emptyMidi;
        unprepped->processBlockBypassed (unpreppedBuf, emptyMidi);
    }
}
} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI guiInitialiser;
    testParameterLayoutAndDefaults();
    testFactoryProgramsAndFormatting();
    testFractionalToggleRestore();
    testStateRoundTripAndMalformedChunks();
    testAudioKeyswitchesAndStratTeleAmp();
    testDecodePitchBendAndMpe();
    testPhase31ProcessorFixes();
    testEditorRenderingAndSnapshot();

    if (failureCount != 0)
    {
        std::cerr << failureCount << " Electry processor contract test(s) failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "All Electry 3.12.5 processor contract tests passed\n";
    return EXIT_SUCCESS;
}
