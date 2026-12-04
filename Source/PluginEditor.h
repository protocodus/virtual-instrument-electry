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
                          bool dampDown, bool fingerPluck, std::uint8_t soloMask);

    void drawWhiteNote (int midiNoteNumber, juce::Graphics&,
                        juce::Rectangle<float> area, bool isDown, bool isOver,
                        juce::Colour lineColour, juce::Colour textColour) override;
    void drawBlackNote (int midiNoteNumber, juce::Graphics&,
                        juce::Rectangle<float> area, bool isDown, bool isOver,
                        juce::Colour noteFillColour) override;
    juce::String getWhiteNoteText (int midiNoteNumber) override;

private:
    int selectedStroke = 2;
    int selectedArticulation = 0;
    bool dampActive = false;
    bool fingersActive = false;
    std::uint8_t activeSoloMask = 0;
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
    void parentHierarchyChanged() override;
    void resized() override;

    juce::Slider slider;

private:
    juce::Label label;
};

class ElectryStatusDisplay final : public juce::Component
{
public:
    void setStatus (bool tele, int pickupPos, bool ampOn, int channel,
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
    int ampChan = 0;
    int voices = 0;
    int sympathetic = 0;
    bool isReady = false;
    double rate = 0.0;
    int mutePressure = 0;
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

    void timerCallback() override;
    void attachSlider (ElectryKnob&, const char* parameterId, float weight);
    void syncUiState();

    ElectryAudioProcessor& electryProcessor;
    ElectryLookAndFeel lookAndFeel;
    juce::TooltipWindow tooltipWindow { this, 600 };

    juce::Label logoLabel;
    juce::Label editionLabel;
    juce::ComboBox factoryProgramSelector;
    ElectryStatusDisplay statusDisplay;
    ElectryTextButton fingerBendButton { "FINGER BEND" };
    ElectryTextButton lookaheadButton { "LOOKAHEAD" };
    ElectryTextButton panicButton { "PANIC" };
    ElectryTextButton aboutButton { "ABOUT" };

    ElectryFretboardDisplay fretboardDisplay;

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
    std::array<std::unique_ptr<ElectryTextButton>, ElectryAudioProcessor::stringCount> soloButtons;

    // Guitar & picking controls
    ElectryChoiceStrip guitarStrip { "GUITAR", { "STRAT", "TELE" }, 2, "GUITAR" };
    ElectryChoiceStrip stratPickupStrip {
        "STRAT 5-WAY", { "BRG", "B+M", "MID", "M+N", "NCK" }, 5, "STRAT PICKUP"
    };
    ElectryChoiceStrip telePickupStrip {
        "TELE 3-WAY", { "BRG", "B+N", "NCK" }, 3, "TELE PICKUP"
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
    ElectryTextButton cabinetEnableButton { "CAB OFF" };
    ElectryChoiceStrip ampChannelStrip {
        "CHANNEL", { "CLEAN", "OD", "DIST" }, 3, "AMP CHANNEL"
    };
    ElectryChoiceStrip cabinetStrip {
        "CABINET", { "1x12 OPEN", "4x12 CLS", "4x12 MOD" }, 3, "CABINET"
    };
    ElectryKnob ampGainKnob { "GAIN" };
    ElectryKnob ampBassKnob { "BASS" };
    ElectryKnob ampMiddleKnob { "MIDDLE" };
    ElectryKnob ampTrebleKnob { "TREBLE" };
    ElectryKnob ampPresenceKnob { "PRESENCE" };
    ElectryKnob ampMasterKnob { "MASTER" };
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

    ElectryKeyboardComponent keyboard;

    std::unique_ptr<juce::ParameterAttachment> guitarAttachment;
    std::unique_ptr<juce::ParameterAttachment> stratPickupAttachment;
    std::unique_ptr<juce::ParameterAttachment> telePickupAttachment;
    std::unique_ptr<juce::ParameterAttachment> ampChannelAttachment;
    std::unique_ptr<juce::ParameterAttachment> cabinetAttachment;
    std::unique_ptr<ButtonAttachment> fingerBendAttachment;
    std::unique_ptr<ButtonAttachment> lookaheadAttachment;
    std::unique_ptr<ButtonAttachment> ampEnableAttachment;
    std::unique_ptr<ButtonAttachment> cabinetEnableAttachment;
    std::unique_ptr<ButtonAttachment> micLeftEnableAttachment;
    std::unique_ptr<ButtonAttachment> micLeftPhaseAttachment;
    std::unique_ptr<ButtonAttachment> micRightEnableAttachment;
    std::unique_ptr<ButtonAttachment> micRightPhaseAttachment;
    std::unique_ptr<ComboBoxAttachment> micLeftTypeAttachment;
    std::unique_ptr<ComboBoxAttachment> micRightTypeAttachment;
    std::vector<std::unique_ptr<SliderAttachment>> sliderAttachments;

    juce::Rectangle<int> articulationBounds, guitarBounds, ampBounds, micLeftBounds, micRightBounds, roomBounds;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ElectryAudioProcessorEditor)
};
