#pragma once

#include <JuceHeader.h>

#include "DSP/StratPerformer.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <limits>

namespace electry::parameters
{
inline constexpr auto guitar           = "guitar";
inline constexpr auto pickupSelector   = "pickupSelector";
inline constexpr auto telePickup       = "telePickup";
inline constexpr auto volume           = "volume";
inline constexpr auto toneNeck         = "toneNeck";
inline constexpr auto toneMiddle       = "toneMiddle";
inline constexpr auto pickPosition     = "pickPosition";
inline constexpr auto pick             = "pick";
inline constexpr auto strum            = "strum";
inline constexpr auto releaseNoise     = "releaseNoise";
inline constexpr auto playerNoise      = "playerNoise";
inline constexpr auto timingSync       = "timingSync";
inline constexpr auto articulationTiming = "articulationTiming";
inline constexpr auto fingerBend       = "fingerBend";
inline constexpr auto lookahead        = "lookahead";
inline constexpr auto output           = "output";

inline constexpr auto ampEnabled       = "ampEnabled";
inline constexpr auto cabinetEnabled   = "cabinetEnabled";
inline constexpr auto ampModel         = "ampModel";
inline constexpr auto ampChannel       = "ampChannel";
inline constexpr auto ampGain          = "ampGain";
inline constexpr auto ampBass          = "ampBass";
inline constexpr auto ampMiddle        = "ampMiddle";
inline constexpr auto ampTreble        = "ampTreble";
inline constexpr auto ampPresence      = "ampPresence";
inline constexpr auto ampMaster        = "ampMaster";
inline constexpr auto cabinet          = "cabinet";

inline constexpr auto micLeftEnabled   = "micLeftEnabled";
inline constexpr auto micLeftType      = "micLeftType";
inline constexpr auto micLeftPosition  = "micLeftPosition";
inline constexpr auto micLeftDistance  = "micLeftDistance";
inline constexpr auto micLeftAngle     = "micLeftAngle";
inline constexpr auto micLeftVolume    = "micLeftVolume";
inline constexpr auto micLeftPan       = "micLeftPan";
inline constexpr auto micLeftPhase     = "micLeftPhase";

inline constexpr auto micRightEnabled  = "micRightEnabled";
inline constexpr auto micRightType     = "micRightType";
inline constexpr auto micRightPosition = "micRightPosition";
inline constexpr auto micRightDistance = "micRightDistance";
inline constexpr auto micRightAngle    = "micRightAngle";
inline constexpr auto micRightVolume   = "micRightVolume";
inline constexpr auto micRightPan      = "micRightPan";
inline constexpr auto micRightPhase    = "micRightPhase";

inline constexpr auto room             = "room";
inline constexpr auto spring           = "spring";
inline constexpr auto doubleMode       = "doubleMode";
inline constexpr auto oversampling     = "oversampling";
inline constexpr auto ampMix           = "ampMix";
inline constexpr auto ampDryPhase      = "ampDryPhase";
inline constexpr auto cabinetMix       = "cabinetMix";
inline constexpr auto cabinetDryPhase  = "cabinetDryPhase";
inline constexpr auto stringMicMix     = "stringMicMix";
inline constexpr auto stringMicPhase   = "stringMicPhase";
} // namespace electry::parameters

struct StringDisplaySnapshot
{
    int note = -1;
    int fret = 0;
    bool sounding = false;
    bool driven = false;
};

class ElectryAudioProcessor final : public juce::AudioProcessor,
                                    private juce::MidiKeyboardState::Listener,
                                    private juce::AudioProcessorValueTreeState::Listener,
                                    private juce::AsyncUpdater
{
public:
    static constexpr int stringCount = electry::StratEngine::stringCount;

    ElectryAudioProcessor();
    ~ElectryAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    bool supportsMPE() const override { return true; }

    // Open-string decay + room ring-out; host tail length covers full ring-out.
    static constexpr double maximumTailLengthSeconds = 18.0;
    double getTailLengthSeconds() const override { return maximumTailLengthSeconds; }

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destinationData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // Message-thread entry points used by the editor. All route through the
    // bounded lock-free UI queue onto the audio thread.
    void triggerKeyswitch (int midiNote, bool isDown = true);
    void requestPanic() noexcept { panicRequested.store (true, std::memory_order_release); }

    int getActiveVoiceCount() const noexcept
    {
        return activeVoiceCount.load (std::memory_order_relaxed);
    }
    int getSympatheticStringCount() const noexcept
    {
        return sympatheticStringCount.load (std::memory_order_relaxed);
    }
    StringDisplaySnapshot getStringDisplaySnapshot (int stringIndex) const noexcept;
    int getCurrentStrokeIndex() const noexcept
    {
        return strokeIndex.load (std::memory_order_relaxed);
    }
    int getCurrentArticulationIndex() const noexcept
    {
        return articulationIndex.load (std::memory_order_relaxed);
    }
    bool isDampingActive() const noexcept
    {
        return dampingActive.load (std::memory_order_relaxed);
    }
    bool isFingerPluckingActive() const noexcept
    {
        return fingerPluckingActive.load (std::memory_order_relaxed);
    }
    std::uint8_t getSoloStringMask() const noexcept
    {
        return soloStringMaskForDisplay.load (std::memory_order_relaxed);
    }
    int getMidiMutePressureForDisplay() const noexcept
    {
        return midiMutePressureForDisplay.load (std::memory_order_relaxed);
    }
    double getCurrentSampleRateForDisplay() const noexcept
    {
        return displaySampleRate.load (std::memory_order_relaxed);
    }
    std::uint64_t getActiveMidiNotesLo() const noexcept
    {
        return activeMidiNotesLo.load (std::memory_order_relaxed);
    }
    std::uint64_t getActiveMidiNotesHi() const noexcept
    {
        return activeMidiNotesHi.load (std::memory_order_relaxed);
    }
    bool isEngineReady() const noexcept
    {
        return engineReady.load (std::memory_order_acquire);
    }

    static float decodePitchBend14 (juce::uint8 data1, juce::uint8 data2) noexcept;

private:
    std::atomic<bool> timingSyncForFormatting { false };

public:
    juce::AudioProcessorValueTreeState parameters;
    juce::MidiKeyboardState keyboardState;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout (
        const std::atomic<bool>* syncState = nullptr);

private:
    struct ParameterPointers
    {
        std::atomic<float>* guitar = nullptr;
        std::atomic<float>* pickupSelector = nullptr;
        std::atomic<float>* telePickup = nullptr;
        std::atomic<float>* volume = nullptr;
        std::atomic<float>* toneNeck = nullptr;
        std::atomic<float>* toneMiddle = nullptr;
        std::atomic<float>* pickPosition = nullptr;
        std::atomic<float>* pick = nullptr;
        std::atomic<float>* strum = nullptr;
        std::atomic<float>* releaseNoise = nullptr;
        std::atomic<float>* playerNoise = nullptr;
        std::atomic<float>* timingSync = nullptr;
        std::atomic<float>* articulationTiming = nullptr;
        std::atomic<float>* fingerBend = nullptr;
        std::atomic<float>* lookahead = nullptr;
        std::atomic<float>* output = nullptr;

        std::atomic<float>* ampEnabled = nullptr;
        std::atomic<float>* cabinetEnabled = nullptr;
        std::atomic<float>* ampModel = nullptr;
        std::atomic<float>* ampChannel = nullptr;
        std::atomic<float>* ampGain = nullptr;
        std::atomic<float>* ampBass = nullptr;
        std::atomic<float>* ampMiddle = nullptr;
        std::atomic<float>* ampTreble = nullptr;
        std::atomic<float>* ampPresence = nullptr;
        std::atomic<float>* ampMaster = nullptr;
        std::atomic<float>* cabinet = nullptr;

        std::atomic<float>* micLeftEnabled = nullptr;
        std::atomic<float>* micLeftType = nullptr;
        std::atomic<float>* micLeftPosition = nullptr;
        std::atomic<float>* micLeftDistance = nullptr;
        std::atomic<float>* micLeftAngle = nullptr;
        std::atomic<float>* micLeftVolume = nullptr;
        std::atomic<float>* micLeftPan = nullptr;
        std::atomic<float>* micLeftPhase = nullptr;

        std::atomic<float>* micRightEnabled = nullptr;
        std::atomic<float>* micRightType = nullptr;
        std::atomic<float>* micRightPosition = nullptr;
        std::atomic<float>* micRightDistance = nullptr;
        std::atomic<float>* micRightAngle = nullptr;
        std::atomic<float>* micRightVolume = nullptr;
        std::atomic<float>* micRightPan = nullptr;
        std::atomic<float>* micRightPhase = nullptr;

        std::atomic<float>* room = nullptr;
        std::atomic<float>* spring = nullptr;
        std::atomic<float>* doubleMode = nullptr;
        std::atomic<float>* oversampling = nullptr;
        std::atomic<float>* ampMix = nullptr;
        std::atomic<float>* ampDryPhase = nullptr;
        std::atomic<float>* cabinetMix = nullptr;
        std::atomic<float>* cabinetDryPhase = nullptr;
        std::atomic<float>* stringMicMix = nullptr;
        std::atomic<float>* stringMicPhase = nullptr;
    } parameterPointers;

    struct UiMidiEvent
    {
        int note = 60;
        float velocity = 0.0f;
        bool noteOn = false;
    };

    static constexpr unsigned uiQueueCapacity = 128;
    std::array<UiMidiEvent, uiQueueCapacity> uiMidiQueue {};
    std::atomic<unsigned> uiWriteIndex { 0 };
    std::atomic<unsigned> uiReadIndex { 0 };

    void handleNoteOn (juce::MidiKeyboardState*, int midiChannel,
                       int midiNoteNumber, float velocity) override;
    void handleNoteOff (juce::MidiKeyboardState*, int midiChannel,
                        int midiNoteNumber, float velocity) override;
    void parameterChanged (const juce::String& parameterID, float newValue) override;
    void handleAsyncUpdate() override;
    void enqueueUiMidiEvent (int note, float velocity, bool isNoteOn) noexcept;
    void discardUiMidiEvents() noexcept;
    void drainUiMidiEvents() noexcept;

    int performerChannelForMidiChannel (int midiChannel) const noexcept;
    void dispatchMidiData (const juce::uint8* data, int numBytes) noexcept;
    bool processMpeController (const juce::uint8* data, int numBytes) noexcept;
    void dispatchPitchWheel (int midiChannel, float bend) noexcept;
    void setActiveMidiNote (int midiChannel, int note, bool down) noexcept;
    void clearChannelPressureIfReleased (int midiChannel) noexcept;
    void clearActiveMidiNotes() noexcept;
    void updatePerformerControls() noexcept;
    void publishDisplayState() noexcept;

    electry::StratPerformer performer;
    std::atomic<bool> panicRequested { false };
    std::atomic<bool> engineReady { false };
    std::atomic<int> reportedLatencySamples { -1 };
    std::atomic<int> activeVoiceCount { 0 };
    std::atomic<int> sympatheticStringCount { 0 };
    std::atomic<int> currentProgram { 0 };
    std::atomic<int> strokeIndex { static_cast<int> (electry::StratPerformer::Stroke::alternate) };
    std::atomic<int> articulationIndex { 0 };
    std::atomic<bool> dampingActive { false };
    std::atomic<bool> fingerPluckingActive { false };
    std::atomic<std::uint8_t> soloStringMaskForDisplay { 0 };
    std::atomic<int> midiMutePressureForDisplay { 0 };
    std::atomic<double> displaySampleRate { 0.0 };
    std::atomic<std::uint64_t> activeMidiNotesLo { 0 };
    std::atomic<std::uint64_t> activeMidiNotesHi { 0 };
    std::array<std::uint16_t, 128> activeMidiChannelMask {};
    std::array<std::atomic<std::uint32_t>, stringCount> packedStrings {};

    juce::MPEZoneLayout mpeZoneLayout;
    juce::MidiRPNDetector mpeRpnDetector;
    float lowerPerNotePitchBendRange { 48.0f };
    float lowerMasterPitchBendRange { 2.0f };
    float upperPerNotePitchBendRange { 48.0f };
    float upperMasterPitchBendRange { 2.0f };
    std::array<float, 16> mpeMemberPressure {};
    float cachedMicLeftVolumeDb { std::numeric_limits<float>::quiet_NaN() };
    double cachedMicLeftGain { 1.0 };
    float cachedMicRightVolumeDb { std::numeric_limits<float>::quiet_NaN() };
    double cachedMicRightGain { 1.0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ElectryAudioProcessor)
};
