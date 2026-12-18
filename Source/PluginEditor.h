#pragma once

#include <JuceHeader.h>

#include "PluginProcessor.h"

#include <array>
#include <functional>
#include <memory>
#include <vector>

class ElectryLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    ElectryLookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height,
                           float sliderPos, float rotaryStartAngle, float rotaryEndAngle,
                           juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&,
                               bool isHighlighted, bool isDown) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&,
                         bool isHighlighted, bool isDown) override;
    void drawLabel (juce::Graphics&, juce::Label&) override;
    void drawComboBox (juce::Graphics&, int width, int height,
                       bool isButtonDown, int buttonX, int buttonY,
                       int buttonW, int buttonH, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    juce::Label* createSliderTextBox (juce::Slider&) override;
    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
    std::unique_ptr<juce::FocusOutline> createFocusOutlineForComponent (
        juce::Component&) override;
};

class ElectryTextButton final : public juce::TextButton
{
public:
    using juce::TextButton::TextButton;

    std::function<bool (const juce::KeyPress&)> onNavigation;
    void paintButton (juce::Graphics&, bool isHighlighted, bool isDown) override;
    bool keyPressed (const juce::KeyPress&) override;
};

class ElectryKeyboardComponent final : public juce::MidiKeyboardComponent
{
public:
    explicit ElectryKeyboardComponent (juce::MidiKeyboardState&);

    void setStateDisplay (int strokeIdx, int articulationIdx,
                          bool dampDown, bool fingerPluck, std::uint8_t soloMask,
                          std::uint64_t midiNotesLo, std::uint64_t midiNotesHi);

    void drawWhiteNote (int midiNoteNumber, juce::Graphics&,
                        juce::Rectangle<float> area, bool isDown, bool isOver,
                        juce::Colour lineColour, juce::Colour textColour) override;
    void drawBlackNote (int midiNoteNumber, juce::Graphics&,
                        juce::Rectangle<float> area, bool isDown, bool isOver,
                        juce::Colour noteFillColour) override;
    juce::String getWhiteNoteText (int midiNoteNumber) override;

private:
    bool isExternalNoteDown (int midiNoteNumber) const noexcept;

    int selectedStroke = 2;
    int selectedArticulation = 0;
    bool dampActive = false;
    bool fingersActive = false;
    std::uint8_t activeSoloMask = 0;
    std::uint64_t externalNotesLo = 0;
    std::uint64_t externalNotesHi = 0;
};

class ElectryChoiceStrip final : public juce::Component
{
public:
    ElectryChoiceStrip (juce::String title, juce::StringArray choices,
                        int maximumColumns = 8,
                        juce::String accessibilityTitle = {});

    std::function<void (int)> onChoice;
    void setSelectedIndex (int newIndex);
    void setTooltipText (const juce::String& text);
    void setEnabledState (bool enabled);
    int getSelectedIndex() const noexcept { return selectedIndex; }
    ElectryTextButton* buttonAt (int index) const noexcept;

    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void activateChoice (int index);

    juce::String titleText;
    std::vector<std::unique_ptr<ElectryTextButton>> buttons;
    int maxColumns;
    int selectedIndex = 0;
};

class ElectryKnob final : public juce::Component
{
public:
    explicit ElectryKnob (juce::String name);
    void setLabelText (const juce::String& text);
    juce::String getLabelText() const { return label.getText(); }
    void parentHierarchyChanged() override;
    void resized() override;

    juce::Slider slider;

private:
    juce::Label label;
};

class ElectryStatusDisplay final : public juce::Component
{
public:
    void setStatus (bool tele, int pickupPos, bool ampOn, int modelIndex, int channel,
                    bool cabOn, int cabIndex,
                    int activeVoices, int sympatheticStrings,
                    bool ready, double sampleRate, int midiMute,
                    bool scheduleRepaint = true);
    juce::String getStatusText() const;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
    void paint (juce::Graphics&) override;

private:
    bool isTele = false;
    int pickup = 4;
    bool amp = false;
    int ampModelIdx = 0;
    int ampChan = 0;
    bool cab = false;
    int cabIdx = 0;
    int voices = 0;
    int sympathetic = 0;
    bool isReady = false;
    double rate = 0.0;
    int mutePressure = 0;
};

class ElectryMicView final : public juce::Component
{
public:
    void updateState (int cabIndex, bool cabEnabled, bool doubleEnabled,
                      const std::array<bool, 2>& micOn,
                      const std::array<float, 2>& posCm,
                      const std::array<float, 2>& distCm,
                      const std::array<float, 2>& angleDeg);
    void paint (juce::Graphics&) override;

private:
    int cabinetIndex = 0;
    bool cabOn = false;
    bool doubleMode = false;
    std::array<bool, 2> enabled {{ true, true }};
    std::array<float, 2> positionCm {{ 0.0f, 0.0f }};
    std::array<float, 2> distanceCm {{ 3.0f, 3.0f }};
    std::array<float, 2> angleDegrees {{ 0.0f, 0.0f }};
};

class ElectryFretboardDisplay final : public juce::Component,
                                       public juce::SettableTooltipClient
{
public:
    ElectryFretboardDisplay();

    std::function<void (int)> onStringTrigger;
    bool refresh (const ElectryAudioProcessor&, float frameSeconds);
    void setGuitarModel (bool tele, int pickupPosition, bool scheduleRepaint = true);

    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

private:
    struct StringRow
    {
        StringDisplaySnapshot state {};
        float level = 0.0f;
        float phase = 0.0f;
        bool wasDriven = false;
    };

    std::array<StringRow, ElectryAudioProcessor::stringCount> rows {};
    int selectedString = -1;
    int hoveredString = -1;
    std::uint8_t soloMask = 0;
    bool teleModel = false;
    int pickupPos = 4;
    int lastA11yActive = -1;
    bool lastA11yTele = false;

    void updateAccessibilityTitle();
    void triggerString (int stringIndex);
    int stringAtY (float y) const noexcept;
};

class ElectryAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                          private juce::Timer
{
public:
    explicit ElectryAudioProcessorEditor (ElectryAudioProcessor&);
    ~ElectryAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using ComboBoxAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

    enum class ActiveTab { play, amp };

    void timerCallback() override;
    void attachSlider (ElectryKnob&, const char* parameterId, float weight);
    void setActiveTab (ActiveTab tab);
    void updateTabVisibility();
    void syncUiState();

    ElectryAudioProcessor& electryProcessor;
    ElectryLookAndFeel lookAndFeel;
    juce::TooltipWindow tooltipWindow { this, 600 };
    ActiveTab activeTab = ActiveTab::play;

    juce::Label logoLabel;
    juce::Label editionLabel;
    juce::ComboBox factoryProgramSelector;
    ElectryStatusDisplay statusDisplay;
    ElectryTextButton playTabButton { "PLAY" };
    ElectryTextButton ampTabButton { "AMP & MICS" };
    ElectryTextButton fingerBendButton { "FINGER BEND" };
    ElectryTextButton lookaheadButton { "LOOKAHEAD" };
    juce::ComboBox oversamplingSelector;
    ElectryTextButton panicButton { "PANIC" };
    ElectryTextButton aboutButton { "ABOUT" };

    ElectryFretboardDisplay fretboardDisplay;
    ElectryMicView micView;

    // Performance & articulation
    ElectryChoiceStrip strokeStrip {
        "PICK STROKE", { "DOWN", "UP", "ALT", "FINGERS" }, 4, "PICK STROKE"
    };
    ElectryTextButton dampButton { "DAMP" };
    ElectryChoiceStrip articulationStrip {
        "PLAY STYLE",
        { "SUS", "MUT", "H/P", "SLD", "HRM", "PNC", "BND", "SL-IN", "VIB", "H-BND" },
        5, "PLAY STYLE"
    };
    juce::Label soloLabel;
    std::array<std::unique_ptr<ElectryTextButton>, ElectryAudioProcessor::stringCount> soloButtons;
    ElectryTextButton timingSyncButton { "SYNC" };
    ElectryKnob articulationTimingKnob { "TIMING" };

    // Guitar & picking controls
    ElectryChoiceStrip guitarStrip { "GUITAR", { "S-STYLE", "T-STYLE" }, 2, "GUITAR" };
    ElectryChoiceStrip stratPickupStrip {
        "S 5-WAY", { "BRG", "B+M", "MID", "M+N", "NCK" }, 5, "S PICKUP"
    };
    ElectryChoiceStrip telePickupStrip {
        "T 3-WAY", { "BRG", "B+N", "NCK" }, 3, "T PICKUP"
    };
    ElectryKnob volumeKnob { "VOLUME" };
    ElectryKnob toneNeckKnob { "TONE NECK" };
    ElectryKnob toneMiddleKnob { "TONE MID" };
    ElectryKnob pickPositionKnob { "PICK POS" };
    ElectryKnob pickKnob { "PICK" };
    ElectryKnob strumKnob { "STRUM" };
    ElectryKnob releaseNoiseKnob { "REL NOISE" };
    ElectryKnob playerNoiseKnob { "PLAYER FEEL" };

    // Amplifier & cabinet
    ElectryTextButton ampEnableButton { "AMP OFF" };
    ElectryTextButton ampDryPhaseButton { juce::CharPointer_UTF8 ("\xc3\x98") };
    ElectryTextButton cabinetEnableButton { "CAB OFF" };
    ElectryTextButton cabinetDryPhaseButton { juce::CharPointer_UTF8 ("\xc3\x98") };
    ElectryChoiceStrip ampModelStrip {
        "AMP MODEL", { "AMERICAN", "BRITISH", "CALIFORNIA" }, 3, "AMP MODEL"
    };
    ElectryChoiceStrip ampChannelStrip {
        "CHANNEL", { "CLEAN", "OD", "DIST" }, 3, "AMP CHANNEL"
    };
    ElectryChoiceStrip cabinetStrip {
        "CABINET", { "1x12 OPEN", "4x12 T", "4x12 V" }, 3, "CABINET"
    };
    ElectryKnob ampGainKnob { "GAIN" };
    ElectryKnob ampBassKnob { "BASS" };
    ElectryKnob ampMiddleKnob { "MIDDLE" };
    ElectryKnob ampTrebleKnob { "TREBLE" };
    ElectryKnob ampPresenceKnob { "PRESENCE" };
    ElectryKnob ampMasterKnob { "MASTER" };
    ElectryKnob ampMixKnob { "AMP MIX" };
    ElectryKnob cabinetMixKnob { "CAB MIX" };
    ElectryKnob outputKnob { "OUTPUT" };

    // Microphones & Room
    ElectryTextButton micLeftButton { "MIC L" };
    ElectryTextButton micLeftPhaseButton { juce::CharPointer_UTF8 ("\xc3\x98") };
    juce::ComboBox micLeftTypeBox;
    ElectryKnob micLeftPosKnob { "POS" };
    ElectryKnob micLeftDistKnob { "DIST" };
    ElectryKnob micLeftAngleKnob { "ANGLE" };
    ElectryKnob micLeftPanKnob { "PAN" };
    ElectryKnob micLeftVolKnob { "VOL" };

    ElectryTextButton micRightButton { "MIC R" };
    ElectryTextButton micRightPhaseButton { juce::CharPointer_UTF8 ("\xc3\x98") };
    juce::ComboBox micRightTypeBox;
    ElectryKnob micRightPosKnob { "POS" };
    ElectryKnob micRightDistKnob { "DIST" };
    ElectryKnob micRightAngleKnob { "ANGLE" };
    ElectryKnob micRightPanKnob { "PAN" };
    ElectryKnob micRightVolKnob { "VOL" };

    ElectryKnob roomKnob { "ROOM" };
    ElectryKnob stringMicKnob { "LEVEL" };
    ElectryTextButton stringMicPhaseButton { juce::CharPointer_UTF8 ("\xc3\x98") };
    ElectryKnob springKnob { "SPRING" };
    ElectryTextButton doubleModeButton { "DOUBLE" };

    ElectryKeyboardComponent keyboard;

    std::unique_ptr<juce::ParameterAttachment> guitarAttachment;
    std::unique_ptr<juce::ParameterAttachment> stratPickupAttachment;
    std::unique_ptr<juce::ParameterAttachment> telePickupAttachment;
    std::unique_ptr<juce::ParameterAttachment> ampModelAttachment;
    std::unique_ptr<juce::ParameterAttachment> ampChannelAttachment;
    std::unique_ptr<juce::ParameterAttachment> cabinetAttachment;
    std::unique_ptr<ButtonAttachment> timingSyncAttachment;
    std::unique_ptr<ButtonAttachment> fingerBendAttachment;
    std::unique_ptr<ButtonAttachment> lookaheadAttachment;
    std::unique_ptr<ComboBoxAttachment> oversamplingAttachment;
    std::unique_ptr<ButtonAttachment> ampEnableAttachment;
    std::unique_ptr<ButtonAttachment> cabinetEnableAttachment;
    std::unique_ptr<ButtonAttachment> ampDryPhaseAttachment;
    std::unique_ptr<ButtonAttachment> cabinetDryPhaseAttachment;
    std::unique_ptr<ButtonAttachment> stringMicPhaseAttachment;
    std::unique_ptr<ButtonAttachment> doubleModeAttachment;
    std::unique_ptr<ButtonAttachment> micLeftEnableAttachment;
    std::unique_ptr<ButtonAttachment> micLeftPhaseAttachment;
    std::unique_ptr<ButtonAttachment> micRightEnableAttachment;
    std::unique_ptr<ButtonAttachment> micRightPhaseAttachment;
    std::unique_ptr<ComboBoxAttachment> micLeftTypeAttachment;
    std::unique_ptr<ComboBoxAttachment> micRightTypeAttachment;
    std::vector<std::unique_ptr<SliderAttachment>> sliderAttachments;

    juce::Rectangle<int> articulationBounds, guitarBounds, ampBounds, micViewBounds, micLeftBounds, micRightBounds, roomBounds,
                          stringMicBounds;
    std::array<int, ElectryAudioProcessor::stringCount> fretboardAutoReleaseTicks {};
    int lastSyncOn = -1;
    int lastTeleState = -1;
    struct UiParamPointers
    {
        std::atomic<float>* guitar = nullptr;
        std::atomic<float>* pickupSelector = nullptr;
        std::atomic<float>* telePickup = nullptr;
        std::atomic<float>* toneMiddle = nullptr;
        std::atomic<float>* timingSync = nullptr;
        std::atomic<float>* ampEnabled = nullptr;
        std::atomic<float>* cabinetEnabled = nullptr;
        std::atomic<float>* ampModel = nullptr;
        std::atomic<float>* ampChannel = nullptr;
        std::atomic<float>* cabinet = nullptr;
        std::atomic<float>* ampMix = nullptr;
        std::atomic<float>* cabinetMix = nullptr;
        std::atomic<float>* micLeftEnabled = nullptr;
        std::atomic<float>* micLeftPosition = nullptr;
        std::atomic<float>* micLeftDistance = nullptr;
        std::atomic<float>* micLeftAngle = nullptr;
        std::atomic<float>* micRightEnabled = nullptr;
        std::atomic<float>* micRightPosition = nullptr;
        std::atomic<float>* micRightDistance = nullptr;
        std::atomic<float>* micRightAngle = nullptr;
        std::atomic<float>* stringMicMix = nullptr;
        std::atomic<float>* doubleMode = nullptr;
    } uiParams;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ElectryAudioProcessorEditor)
};
