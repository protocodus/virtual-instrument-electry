#include "PluginEditor.h"

#include <algorithm>
#include <cmath>

namespace
{
namespace colours
{
const juce::Colour background { 0xff0a0c0f };
const juce::Colour panel { 0xff15181c };
const juce::Colour panelTop { 0xff21262c };
const juce::Colour panelOutline { 0xff3a4147 };
const juce::Colour binding { 0xffd2c8b6 };
const juce::Colour text { 0xfff1eee8 };
const juce::Colour dimText { 0xffabb0b5 };
const juce::Colour accent { 0xffbe492f };
const juce::Colour accentBright { 0xfff17a4b };
const juce::Colour accentDark { 0xff38231f };
const juce::Colour oxblood { 0xff2b1c1b };
const juce::Colour knobFace { 0xff171b20 };
const juce::Colour bakeliteEdge { 0xff080a0c };
const juce::Colour nickel { 0xffaeb7bd };
const juce::Colour warmBone { 0xffbec4c1 };
const juce::Colour ebony { 0xff101317 };
const juce::Colour keyswitchBlack { 0xff242b31 };
const juce::Colour rosewood { 0xff252b30 };
const juce::Colour rosewoodDark { 0xff0d1115 };
const juce::Colour fretWire { 0xff8d989f };
const juce::Colour sympatheticRing { 0xff91a8b8 };
const juce::Colour pickKeys { 0xffe1b96c };
const juce::Colour styleKeys { 0xffff8057 };
const juce::Colour gestureKeys { 0xffb69ae8 };
const juce::Colour soloKeys { 0xff65c9dd };
} // namespace colours

constexpr int editorWidth = 1180;
constexpr int editorHeight = 910;
constexpr int timerHz = 30;
constexpr int firstKeyboardNote = electry::StratPerformer::firstSoloKey; // 12 (C0)
constexpr int lastKeyboardNote = electry::StratPerformer::highestNote + 2; // 87 (D#6, bend reach)
constexpr auto visualWeightProperty = "electryVisualWeight";
constexpr float compactKnobWeight = 0.65f;

class ElectrySliderValueLabel final : public juce::Label
{
public:
    explicit ElectrySliderValueLabel (juce::Slider& owner) : slider (owner) {}

    juce::String getTooltip() override
    {
        if (const auto help = slider.getTooltip(); help.isNotEmpty())
        {
            const auto name = slider.getTitle().isNotEmpty() ? slider.getTitle() : slider.getName();
            return name.isNotEmpty() ? name + ". " + help : help;
        }
        return juce::Label::getTooltip();
    }

private:
    void mouseWheelMove (const juce::MouseEvent&,
                         const juce::MouseWheelDetails&) override {}

    juce::Slider& slider;
};

void layoutKnobRow (juce::Rectangle<int> area, std::initializer_list<ElectryKnob*> knobs,
                    int gap, int minWidth, int maxWidth)
{
    if (knobs.size() == 0 || area.isEmpty())
        return;
    const int n = static_cast<int> (knobs.size());
    const int rawWidth = (area.getWidth() - gap * (n - 1)) / n;
    const int w = juce::jlimit (minWidth, maxWidth, rawWidth);
    const int totalWidth = n * w + (n - 1) * gap;
    int x = area.getX() + juce::jmax (0, (area.getWidth() - totalWidth) / 2);
    const int h = area.getHeight();
    for (auto* k : knobs)
    {
        k->setBounds (x, area.getY(), w, h);
        x += w + gap;
    }
}

void drawPanelBox (juce::Graphics& g, juce::Rectangle<int> bounds, const char* title)
{
    if (bounds.isEmpty())
        return;
    const auto r = bounds.toFloat().reduced (0.5f);
    g.setGradientFill (juce::ColourGradient (
        colours::panelTop, r.getX(), r.getY(),
        colours::panel, r.getX(), r.getBottom(), false));
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (colours::panelOutline.withAlpha (0.85f));
    g.drawRoundedRectangle (r, 6.0f, 1.0f);

    if (title != nullptr && title[0] != '\0')
    {
        auto header = bounds.withHeight (22).reduced (10, 2);
        g.setColour (colours::binding.withAlpha (0.88f));
        g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
        g.drawText (title, header, juce::Justification::centredLeft);
        g.setColour (colours::panelOutline.withAlpha (0.45f));
        g.drawHorizontalLine (bounds.getY() + 23, r.getX() + 8.0f, r.getRight() - 8.0f);
    }
}

void drawFunctionDecoration (juce::Graphics& graphics, juce::Rectangle<float> area,
                             const juce::String& label, bool selected, bool blackKey,
                             juce::Colour groupColour)
{
    const auto badge = area.removeFromBottom (blackKey ? 18.0f : 22.0f)
                          .reduced (blackKey ? 0.8f : 1.5f, 3.0f);
    graphics.setColour (selected ? groupColour
                                 : colours::ebony.interpolatedWith (groupColour, 0.17f));
    graphics.fillRect (badge);
    graphics.setColour (groupColour.withAlpha (selected ? 1.0f : 0.75f));
    graphics.fillRect (badge.withHeight (selected ? 1.6f : 1.0f));
    graphics.setColour (selected ? colours::background
                                 : groupColour.interpolatedWith (colours::text, 0.55f));
    graphics.setFont (juce::FontOptions (blackKey ? 7.2f : 8.5f, juce::Font::bold));
    graphics.drawFittedText (label, badge.getSmallestIntegerContainer(),
                             juce::Justification::centred, 1, 0.72f);
}

struct KeyFunctionBadge
{
    juce::String text;
    juce::Colour colour;
    bool selected = false;
};

bool badgeForMidiNote (int note, int strokeIdx, int artIdx, bool dampDown,
                       bool fingerPluck, std::uint8_t soloMask,
                       KeyFunctionBadge& out) noexcept
{
    using SP = electry::StratPerformer;
    if (note >= SP::firstSoloKey && note < SP::soloKeyEnd)
    {
        const int s = note - SP::firstSoloKey;
        static constexpr std::array<const char*, 6> names { "S1", "S2", "S3", "S4", "S5", "S6" };
        out = { names[static_cast<std::size_t> (s)], colours::soloKeys,
                ((soloMask >> s) & 1u) != 0 };
        return true;
    }
    if (note >= SP::firstArticulationKey && note < SP::firstArticulationKey + SP::articulationCount)
    {
        const int idx = note - SP::firstArticulationKey;
        static constexpr std::array<const char*, 7> names {
            "SUS", "MUT", "H/P", "SLD", "HRM", "PNC", "BND"
        };
        out = { names[static_cast<std::size_t> (idx)], colours::styleKeys, artIdx == idx };
        return true;
    }
    if (note >= SP::firstStrokeKey && note < SP::firstStrokeKey + SP::strokeCount)
    {
        const int idx = note - SP::firstStrokeKey;
        static constexpr std::array<const char*, 3> names { "DN", "UP", "ALT" };
        out = { names[static_cast<std::size_t> (idx)], colours::pickKeys,
                ! fingerPluck && strokeIdx == idx };
        return true;
    }
    if (note == SP::dampKey)
    {
        out = { "DMP", colours::gestureKeys, dampDown };
        return true;
    }
    if (note == SP::fingerKey)
    {
        out = { "FNG", colours::pickKeys, fingerPluck };
        return true;
    }
    if (note >= SP::firstGestureKey && note < SP::firstGestureKey + SP::gestureCount)
    {
        const int idx = note - SP::firstGestureKey;
        static constexpr std::array<const char*, 3> names { "SLI", "VIB", "HBN" };
        out = { names[static_cast<std::size_t> (idx)], colours::styleKeys,
                artIdx == (SP::articulationCount + idx) };
        return true;
    }
    return false;
}

int articulationMidiNoteForIndex (int index) noexcept
{
    using SP = electry::StratPerformer;
    if (index < SP::articulationCount)
        return SP::firstArticulationKey + index;
    return SP::firstGestureKey + (index - SP::articulationCount);
}

juce::String midiNoteName (int midiNote)
{
    return juce::MidiMessage::getMidiNoteName (midiNote, true, true, 4);
}
} // namespace

// ---------------------------------------------------------------------------
// LookAndFeel
// ---------------------------------------------------------------------------

ElectryLookAndFeel::ElectryLookAndFeel()
{
    setColour (juce::ResizableWindow::backgroundColourId, colours::background);
    setColour (juce::Slider::textBoxTextColourId, colours::text);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxHighlightColourId, colours::accentDark);
    setColour (juce::Label::textColourId, colours::text);
    setColour (juce::ComboBox::backgroundColourId, colours::knobFace);
    setColour (juce::ComboBox::textColourId, colours::text);
    setColour (juce::ComboBox::outlineColourId, colours::panelOutline.withAlpha (0.75f));
    setColour (juce::ComboBox::arrowColourId, colours::accentBright);
    setColour (juce::PopupMenu::backgroundColourId, colours::knobFace);
    setColour (juce::PopupMenu::textColourId, colours::text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, colours::accentBright);
    setColour (juce::PopupMenu::highlightedTextColourId, colours::background);
    setColour (juce::PopupMenu::headerTextColourId, colours::dimText);
    setColour (juce::TextButton::buttonColourId, colours::knobFace);
    setColour (juce::TextButton::textColourOffId, colours::text);
    setColour (juce::TooltipWindow::backgroundColourId, colours::panelTop);
    setColour (juce::TooltipWindow::textColourId, colours::text);
    setColour (juce::TooltipWindow::outlineColourId, colours::panelOutline);
    setColour (juce::MidiKeyboardComponent::whiteNoteColourId, colours::warmBone);
    setColour (juce::MidiKeyboardComponent::blackNoteColourId, colours::ebony);
    setColour (juce::MidiKeyboardComponent::textLabelColourId, colours::rosewoodDark);
    setColour (juce::MidiKeyboardComponent::keySeparatorLineColourId, juce::Colour (0xff353c43));
    setColour (juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, colours::accent.withAlpha (0.35f));
    setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, colours::accent.withAlpha (0.7f));
}

void ElectryLookAndFeel::drawRotarySlider (juce::Graphics& graphics, int x, int y,
                                           int width, int height, float sliderPos,
                                           float rotaryStartAngle, float rotaryEndAngle,
                                           juce::Slider& slider)
{
    juce::Graphics::ScopedSaveState save (graphics);
    const auto visualWeight = juce::jlimit (
        0.45f, 1.0f,
        static_cast<float> (slider.getProperties().getWithDefault (visualWeightProperty, 0.82f)));
    const bool enabled = slider.isEnabled();
    const bool engaged = enabled && (slider.isMouseOverOrDragging() || slider.hasKeyboardFocus (true));
    const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (3.5f);
    const auto radius = juce::jmax (1.0f, std::min (bounds.getWidth(), bounds.getHeight()) * 0.5f);
    const auto centre = bounds.getCentre();
    const auto angle = rotaryStartAngle
        + juce::jlimit (0.0f, 1.0f, sliderPos) * (rotaryEndAngle - rotaryStartAngle);
    const auto opacity = enabled ? 1.0f : 0.50f;

    const int divisions = visualWeight < compactKnobWeight ? 2 : 4;
    for (int tick = 0; tick <= divisions; ++tick)
    {
        const auto tickAngle = juce::jmap (static_cast<float> (tick),
            0.0f, static_cast<float> (divisions), rotaryStartAngle, rotaryEndAngle);
        const bool major = tick == 0 || tick == divisions || tick * 2 == divisions;
        const auto outer = centre.getPointOnCircumference (radius, tickAngle);
        const auto inner = centre.getPointOnCircumference (radius - (major ? 2.6f : 1.6f), tickAngle);
        graphics.setColour (colours::binding.withAlpha ((major ? 0.45f : 0.23f) * opacity));
        graphics.drawLine ({ inner, outer }, major ? 0.9f : 0.65f);
    }

    const auto trackRadius = juce::jmax (1.0f, radius - 4.5f);
    juce::Path track, value;
    track.addCentredArc (centre.x, centre.y, trackRadius, trackRadius, 0.0f,
                         rotaryStartAngle, rotaryEndAngle, true);
    const bool bipolar = slider.getMinimum() < 0.0 && slider.getMaximum() > 0.0
                      && std::abs (slider.getMinimum() + slider.getMaximum()) < 1.0e-3;
    const auto arcStart = bipolar ? 0.5f * (rotaryStartAngle + rotaryEndAngle) : rotaryStartAngle;
    value.addCentredArc (centre.x, centre.y, trackRadius, trackRadius, 0.0f,
                         std::min (arcStart, angle), std::max (arcStart, angle), true);
    const juce::PathStrokeType arcStroke (1.25f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    graphics.setColour (colours::nickel.withAlpha (0.14f * opacity));
    graphics.strokePath (track, arcStroke);
    if (engaged)
    {
        graphics.setColour (colours::accent.withAlpha (0.12f));
        graphics.strokePath (value, juce::PathStrokeType (3.0f));
    }
    graphics.setColour (colours::accentBright.withAlpha ((engaged ? 1.0f : 0.80f) * opacity));
    graphics.strokePath (value, arcStroke);

    const auto metalRadius = radius * 0.75f;
    const auto metalBounds = juce::Rectangle<float> (
        centre.x - metalRadius, centre.y - metalRadius,
        2.0f * metalRadius, 2.0f * metalRadius);
    graphics.setColour (juce::Colours::black.withAlpha (0.36f * opacity));
    graphics.fillEllipse (metalBounds.expanded (0.8f).translated (0.0f, 1.8f));
    juce::ColourGradient bevel (colours::nickel.withAlpha (0.62f * opacity),
        metalBounds.getX(), metalBounds.getY(),
        colours::bakeliteEdge.withAlpha (opacity),
        metalBounds.getRight(), metalBounds.getBottom(), false);
    bevel.addColour (0.35, juce::Colour (0xff40464b).withAlpha (opacity));
    bevel.addColour (0.66, juce::Colour (0xff111417).withAlpha (opacity));
    graphics.setGradientFill (bevel);
    graphics.fillEllipse (metalBounds);

    const auto capBounds = metalBounds.reduced (juce::jmax (1.0f, metalRadius * 0.07f));
    const auto capRadius = capBounds.getWidth() * 0.5f;
    juce::ColourGradient cap (juce::Colour (0xff2c3136).withAlpha (opacity),
        centre.x - capRadius * 0.5f, capBounds.getY(),
        juce::Colour (0xff101215).withAlpha (opacity),
        centre.x + capRadius * 0.6f, capBounds.getBottom(), false);
    cap.addColour (0.54, colours::knobFace.withAlpha (opacity));
    graphics.setGradientFill (cap);
    graphics.fillEllipse (capBounds);

    const auto pointerOuter = centre.getPointOnCircumference (capRadius * 0.81f, angle);
    const auto pointerInner = centre.getPointOnCircumference (capRadius * 0.38f, angle);
    const auto pointerTip = centre.getPointOnCircumference (capRadius * 0.64f, angle);
    graphics.setColour ((enabled ? colours::text : colours::binding).withAlpha (0.92f * opacity));
    graphics.drawLine ({ pointerInner, pointerOuter }, 1.6f);
    graphics.setColour (colours::accentBright.withAlpha (opacity));
    graphics.drawLine ({ pointerTip, pointerOuter }, 1.6f);
    if (slider.hasKeyboardFocus (true) && enabled)
    {
        graphics.setColour (colours::binding.withAlpha (0.88f));
        graphics.strokePath (track, juce::PathStrokeType (0.7f));
    }
}

void ElectryLookAndFeel::drawButtonBackground (juce::Graphics& graphics,
                                               juce::Button& button,
                                               const juce::Colour& backgroundColour,
                                               bool isHighlighted, bool isDown)
{
    juce::Graphics::ScopedSaveState save (graphics);
    const auto bounds = button.getLocalBounds().toFloat().reduced (1.0f);
    const bool on = button.getToggleState();
    const bool enabled = button.isEnabled();
    if (! enabled)
        graphics.beginTransparencyLayer (0.55f);
    const auto cut = juce::jmin (3.5f, bounds.getHeight() * 0.17f);
    juce::Path shape;
    shape.startNewSubPath (bounds.getX() + cut, bounds.getY());
    shape.lineTo (bounds.getRight() - cut, bounds.getY());
    shape.lineTo (bounds.getRight(), bounds.getY() + cut);
    shape.lineTo (bounds.getRight(), bounds.getBottom() - cut);
    shape.lineTo (bounds.getRight() - cut, bounds.getBottom());
    shape.lineTo (bounds.getX() + cut, bounds.getBottom());
    shape.lineTo (bounds.getX(), bounds.getBottom() - cut);
    shape.lineTo (bounds.getX(), bounds.getY() + cut);
    shape.closeSubPath();

    auto fill = on ? backgroundColour.interpolatedWith (colours::oxblood, 0.64f) : backgroundColour;
    if (enabled && isDown) fill = fill.darker (0.10f);
    else if (enabled && isHighlighted) fill = fill.brighter (0.08f);

    graphics.setGradientFill (juce::ColourGradient (
        fill.brighter (on && enabled ? 0.08f : 0.03f), bounds.getCentreX(), bounds.getY(),
        fill.darker (0.18f), bounds.getCentreX(), bounds.getBottom(), false));
    graphics.fillPath (shape);
    graphics.setColour (on ? colours::accent.withAlpha (enabled ? 0.80f : 0.30f)
                           : colours::panelOutline.withAlpha (isHighlighted && enabled ? 0.78f : 0.45f));
    graphics.strokePath (shape, juce::PathStrokeType (on ? 1.0f : 0.75f));

    if (on)
    {
        const auto iw = juce::jmin (16.0f, bounds.getWidth() * 0.28f);
        graphics.setColour (colours::accentBright.withAlpha (enabled ? 0.94f : 0.38f));
        graphics.fillRoundedRectangle (bounds.getCentreX() - iw * 0.5f,
            bounds.getBottom() - 2.1f, iw, 1.1f, 0.55f);
    }
    if (enabled && button.hasKeyboardFocus (true))
    {
        graphics.setColour (colours::binding.withAlpha (0.90f));
        graphics.drawRect (bounds.reduced (2.0f), 0.8f);
    }
    if (! enabled)
        graphics.endTransparencyLayer();
}

void ElectryLookAndFeel::drawButtonText (juce::Graphics& graphics, juce::TextButton& button,
                                         bool isHighlighted, bool)
{
    graphics.setFont (getTextButtonFont (button, button.getHeight()));
    graphics.setColour (colours::text.withAlpha (button.isEnabled()
        ? (button.getToggleState() || isHighlighted ? 1.0f : 0.88f) : 0.60f));
    graphics.drawFittedText (button.getButtonText(), button.getLocalBounds().reduced (4, 1),
                             juce::Justification::centred, 1, 0.75f);
}

void ElectryLookAndFeel::drawLabel (juce::Graphics& graphics, juce::Label& label)
{
    if (dynamic_cast<juce::Slider*> (label.getParentComponent()) != nullptr && label.hasKeyboardFocus (true))
    {
        graphics.setColour (colours::accentDark.withAlpha (0.35f));
        graphics.fillRoundedRectangle (label.getLocalBounds().toFloat(), 3.0f);
    }
    LookAndFeel_V4::drawLabel (graphics, label);
}

void ElectryLookAndFeel::drawComboBox (juce::Graphics& graphics, int width, int height,
                                       bool, int, int, int, int, juce::ComboBox& box)
{
    const auto bounds = juce::Rectangle<int> (0, 0, width, height).toFloat().reduced (0.5f);
    graphics.setColour (colours::knobFace);
    graphics.fillRoundedRectangle (bounds, 4.0f);
    graphics.setColour (box.hasKeyboardFocus (true) ? colours::binding : colours::panelOutline);
    graphics.drawRoundedRectangle (bounds, 4.0f, 1.0f);

    const float arrowX = static_cast<float> (width - 14);
    const float arrowY = static_cast<float> (height) * 0.5f;
    juce::Path arrow;
    arrow.addTriangle (arrowX - 3.5f, arrowY - 2.0f,
                       arrowX + 3.5f, arrowY - 2.0f,
                       arrowX, arrowY + 2.5f);
    graphics.setColour (colours::accentBright.withAlpha (box.isEnabled() ? 0.9f : 0.45f));
    graphics.fillPath (arrow);
}

void ElectryLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (8, 1, box.getWidth() - 24, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
}

juce::Font ElectryLookAndFeel::getComboBoxFont (juce::ComboBox&)
{
    return juce::Font (juce::FontOptions (11.5f));
}

juce::Label* ElectryLookAndFeel::createSliderTextBox (juce::Slider& slider)
{
    auto* label = new ElectrySliderValueLabel (slider);
    label->setJustificationType (juce::Justification::centred);
    label->setKeyboardType (juce::TextInputTarget::decimalKeyboard);
    label->setFont (juce::FontOptions (10.5f));
    label->setWantsKeyboardFocus (true);
    label->setEditable (false, true, false);
    label->setColour (juce::Label::textColourId, slider.findColour (juce::Slider::textBoxTextColourId));
    label->setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
    label->setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
    return label;
}

juce::Font ElectryLookAndFeel::getTextButtonFont (juce::TextButton&, int buttonHeight)
{
    return juce::Font (juce::FontOptions (juce::jlimit (9.0f, 11.5f, buttonHeight * 0.42f),
                                          juce::Font::bold));
}

std::unique_ptr<juce::FocusOutline> ElectryLookAndFeel::createFocusOutlineForComponent (juce::Component&)
{
    return {};
}

// ---------------------------------------------------------------------------
// TextButton / ChoiceStrip / Knob / StatusDisplay
// ---------------------------------------------------------------------------

void ElectryTextButton::paintButton (juce::Graphics& graphics, bool isHighlighted, bool isDown)
{
    getLookAndFeel().drawButtonBackground (
        graphics, *this, findColour (buttonColourId), isHighlighted, isDown);
    getLookAndFeel().drawButtonText (graphics, *this, isHighlighted, isDown);
}

bool ElectryTextButton::keyPressed (const juce::KeyPress& key)
{
    if (onNavigation != nullptr && onNavigation (key))
        return true;
    if (key == juce::KeyPress::spaceKey)
    {
        triggerClick();
        return true;
    }
    return juce::TextButton::keyPressed (key);
}

ElectryChoiceStrip::ElectryChoiceStrip (juce::String title, juce::StringArray choices,
                                        int maximumColumns, juce::String accessibilityTitle)
    : titleText (std::move (title)), maxColumns (juce::jmax (1, maximumColumns))
{
    setTitle (accessibilityTitle.isNotEmpty() ? accessibilityTitle : titleText);
    for (int i = 0; i < choices.size(); ++i)
    {
        auto b = std::make_unique<ElectryTextButton> (choices[i]);
        b->setClickingTogglesState (false);
        b->setWantsKeyboardFocus (true);
        b->onClick = [this, i] { activateChoice (i); };
        b->onNavigation = [this, i] (const juce::KeyPress& key) -> bool
        {
            const int count = static_cast<int> (buttons.size());
            if (count == 0)
                return false;
            int next = -1;
            if (key == juce::KeyPress::leftKey || key == juce::KeyPress::upKey)
                next = (i - 1 + count) % count;
            else if (key == juce::KeyPress::rightKey || key == juce::KeyPress::downKey)
                next = (i + 1) % count;
            if (next < 0)
                return false;
            activateChoice (next);
            buttons[static_cast<std::size_t> (next)]->grabKeyboardFocus();
            return true;
        };
        addAndMakeVisible (*b);
        buttons.push_back (std::move (b));
    }
    setSelectedIndex (0);
}

void ElectryChoiceStrip::setSelectedIndex (int newIndex)
{
    if (buttons.empty())
        return;
    selectedIndex = juce::jlimit (0, static_cast<int> (buttons.size()) - 1, newIndex);
    for (int i = 0; i < static_cast<int> (buttons.size()); ++i)
        buttons[static_cast<std::size_t> (i)]->setToggleState (
            i == selectedIndex, juce::dontSendNotification);
}

void ElectryChoiceStrip::setTooltipText (const juce::String& text)
{
    for (auto& b : buttons)
        b->setTooltip (text);
}

void ElectryChoiceStrip::setEnabledState (bool enabled)
{
    setEnabled (enabled);
    for (auto& b : buttons)
        b->setEnabled (enabled);
}

ElectryTextButton* ElectryChoiceStrip::buttonAt (int index) const noexcept
{
    if (index < 0 || index >= static_cast<int> (buttons.size()))
        return nullptr;
    return buttons[static_cast<std::size_t> (index)].get();
}

void ElectryChoiceStrip::activateChoice (int index)
{
    setSelectedIndex (index);
    if (onChoice != nullptr)
        onChoice (index);
}

std::unique_ptr<juce::AccessibilityHandler> ElectryChoiceStrip::createAccessibilityHandler()
{
    return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::group);
}

void ElectryChoiceStrip::paint (juce::Graphics& graphics)
{
    if (titleText.isNotEmpty())
    {
        graphics.setColour (colours::dimText);
        graphics.setFont (juce::FontOptions (9.5f, juce::Font::bold));
        graphics.drawText (titleText, getLocalBounds().removeFromTop (14),
                           juce::Justification::centredLeft);
    }
}

void ElectryChoiceStrip::resized()
{
    if (buttons.empty())
        return;
    auto area = getLocalBounds();
    if (titleText.isNotEmpty())
        area.removeFromTop (15);
    const int count = static_cast<int> (buttons.size());
    const int cols = juce::jmin (maxColumns, count);
    const int rows = (count + cols - 1) / cols;
    const int gap = 3;
    const int rowH = juce::jmax (18, (area.getHeight() - gap * (rows - 1)) / rows);
    for (int r = 0; r < rows; ++r)
    {
        const int rowCount = juce::jmin (cols, count - r * cols);
        const int colW = juce::jmax (18, (area.getWidth() - gap * (cols - 1)) / cols);
        const int y = area.getY() + r * (rowH + gap);
        for (int c = 0; c < rowCount; ++c)
        {
            const int idx = r * cols + c;
            buttons[static_cast<std::size_t> (idx)]->setBounds (
                area.getX() + c * (colW + gap), y, colW, rowH);
        }
    }
}

ElectryKnob::ElectryKnob (juce::String name)
{
    setName (name);
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 64, 16);
    slider.setTitle (name);
    slider.setName (name);
    slider.setWantsKeyboardFocus (true);
    addAndMakeVisible (slider);

    label.setText (std::move (name), juce::dontSendNotification);
    label.setJustificationType (juce::Justification::centred);
    label.setFont (juce::FontOptions (10.0f, juce::Font::bold));
    label.setColour (juce::Label::textColourId, colours::dimText);
    label.setAccessible (false);
    addAndMakeVisible (label);
}

void ElectryKnob::setLabelText (const juce::String& text)
{
    if (label.getText() != text)
        label.setText (text, juce::dontSendNotification);
    if (slider.getTitle() != text)
        slider.setTitle (text);
    if (slider.getName() != text)
        slider.setName (text);
}

void ElectryKnob::parentHierarchyChanged()
{
    slider.sendLookAndFeelChange();
}

void ElectryKnob::resized()
{
    auto area = getLocalBounds();
    label.setBounds (area.removeFromTop (15));
    slider.setBounds (area);
}

void ElectryStatusDisplay::setStatus (bool tele, int pickupPos, bool ampOn, int modelIndex, int channel,
                                      bool cabOn, int cabIndex,
                                      int activeVoices, int sympatheticStrings,
                                      bool ready, double sampleRate, int midiMute,
                                      bool scheduleRepaint)
{
    if (isTele == tele && pickup == pickupPos && amp == ampOn
        && ampModelIdx == modelIndex && ampChan == channel
        && cab == cabOn && cabIdx == cabIndex
        && voices == activeVoices && sympathetic == sympatheticStrings
        && isReady == ready && rate == sampleRate && mutePressure == midiMute)
        return;
    isTele = tele;
    pickup = pickupPos;
    amp = ampOn;
    ampModelIdx = modelIndex;
    ampChan = channel;
    cab = cabOn;
    cabIdx = cabIndex;
    voices = activeVoices;
    sympathetic = sympatheticStrings;
    isReady = ready;
    rate = sampleRate;
    mutePressure = midiMute;
    if (scheduleRepaint)
        repaint();
}

juce::String ElectryStatusDisplay::getStatusText() const
{
    if (! isReady && rate <= 0.0)
        return "INITIALISING";
    static constexpr std::array<const char*, 5> stratPos { "BRG", "B+M", "MID", "M+N", "NCK" };
    static constexpr std::array<const char*, 3> telePos { "BRG", "B+N", "NCK" };
    static constexpr std::array<const char*, 3> ampModels { "AM", "BR", "CA" };
    static constexpr std::array<const char*, 3> ampCh { "CLEAN", "OD", "DIST" };
    static constexpr std::array<const char*, 3> cabNames { "1x12", "4x12T", "4x12V" };

    juce::String text = isTele ? "T-STYLE " : "S-STYLE ";
    text += isTele ? telePos[static_cast<std::size_t> (juce::jlimit (0, 2, pickup))]
                   : stratPos[static_cast<std::size_t> (juce::jlimit (0, 4, pickup))];
    if (amp)
    {
        text += juce::String (" | ") + ampModels[static_cast<std::size_t> (juce::jlimit (0, 2, ampModelIdx))]
              + " " + ampCh[static_cast<std::size_t> (juce::jlimit (0, 2, ampChan))];
    }
    else
    {
        text += " | DI";
    }
    if (cab)
        text += juce::String (" ") + cabNames[static_cast<std::size_t> (juce::jlimit (0, 2, cabIdx))];
    text += " | " + juce::String (voices) + (voices == 1 ? " STR" : " STRS");
    if (sympathetic > 0)
        text += " +" + juce::String (sympathetic) + " SYM";
    if (mutePressure > 0)
        text += " | PALM " + juce::String (juce::roundToInt (mutePressure / 1.27f)) + "%";
    return text;
}

std::unique_ptr<juce::AccessibilityHandler> ElectryStatusDisplay::createAccessibilityHandler()
{
    return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::staticText);
}

void ElectryStatusDisplay::paint (juce::Graphics& graphics)
{
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    graphics.setColour (colours::ebony);
    graphics.fillRoundedRectangle (r, 4.0f);
    graphics.setColour (colours::panelOutline);
    graphics.drawRoundedRectangle (r, 4.0f, 1.0f);
    graphics.setColour (isReady ? colours::binding : colours::dimText);
    graphics.setFont (juce::FontOptions (10.5f, juce::Font::bold));
    graphics.drawFittedText (getStatusText(), getLocalBounds().reduced (8, 2),
                             juce::Justification::centred, 1, 0.8f);
}

void ElectryMicView::updateState (int cabIndex, bool cabEnabled, bool doubleEnabled,
                                  const std::array<bool, 2>& micOn,
                                  const std::array<float, 2>& posCm,
                                  const std::array<float, 2>& distCm,
                                  const std::array<float, 2>& angleDeg)
{
    if (cabinetIndex == cabIndex && cabOn == cabEnabled && doubleMode == doubleEnabled
        && enabled == micOn && positionCm == posCm && distanceCm == distCm && angleDegrees == angleDeg)
        return;
    cabinetIndex = cabIndex;
    cabOn = cabEnabled;
    doubleMode = doubleEnabled;
    enabled = micOn;
    positionCm = posCm;
    distanceCm = distCm;
    angleDegrees = angleDeg;
    repaint();
}

void ElectryMicView::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat().reduced (1.0f);
    if (bounds.getWidth() < 40.0f || bounds.getHeight() < 40.0f)
        return;

    g.setColour (colours::ebony);
    g.fillRoundedRectangle (bounds, 5.0f);
    g.setColour (colours::panelOutline.withAlpha (0.8f));
    g.drawRoundedRectangle (bounds, 5.0f, 1.0f);

    const float axisY = bounds.getCentreY();
    const float maxPosHalfPx = juce::jmin (48.0f, bounds.getHeight() * 0.34f);
    const auto speakerCol = cabOn ? colours::nickel : colours::dimText.withAlpha (0.35f);
    static constexpr std::array<const char*, 3> cabTitle { "1x12 OPEN", "4x12 T", "4x12 V" };

    const auto drawSpeakerCab = [&] (juce::Rectangle<float> cabRect, bool facingRight, bool showTitle)
    {
        g.setColour (cabOn ? colours::panelTop : colours::panel);
        g.fillRoundedRectangle (cabRect, 4.0f);
        g.setColour (cabOn ? colours::binding.withAlpha (0.65f) : colours::panelOutline.withAlpha (0.45f));
        g.drawRoundedRectangle (cabRect, 4.0f, 1.2f);
        const float baffleEdge = facingRight ? cabRect.getRight() : cabRect.getX();
        const float dir = facingRight ? 1.0f : -1.0f;

        if (cabinetIndex == 0)
        {
            const float r = juce::jmin (30.0f, cabRect.getHeight() * 0.34f);
            const float cx = baffleEdge - dir * 14.0f;
            g.setColour (speakerCol.withAlpha (0.20f));
            g.fillEllipse (cx - r * 0.5f, axisY - r, r, 2.0f * r);
            g.setColour (speakerCol);
            g.drawLine (baffleEdge - dir * 2.0f, axisY - r, baffleEdge - dir * 18.0f, axisY - r * 0.35f, 2.0f);
            g.drawLine (baffleEdge - dir * 2.0f, axisY + r, baffleEdge - dir * 18.0f, axisY + r * 0.35f, 2.0f);
        }
        else
        {
            const float r = juce::jmin (18.0f, cabRect.getHeight() * 0.19f);
            for (const float offY : { -r * 1.15f, r * 1.15f })
            {
                const float cy = axisY + offY;
                g.setColour (speakerCol.withAlpha (0.18f));
                g.fillEllipse (baffleEdge - dir * 14.0f - r * 0.5f, cy - r, r, 2.0f * r);
                g.setColour (speakerCol);
                g.drawLine (baffleEdge - dir * 2.0f, cy - r, baffleEdge - dir * 16.0f, cy - r * 0.32f, 1.8f);
                g.drawLine (baffleEdge - dir * 2.0f, cy + r, baffleEdge - dir * 16.0f, cy + r * 0.32f, 1.8f);
            }
        }

        if (showTitle)
        {
            g.setColour (cabOn ? colours::binding : colours::dimText.withAlpha (0.55f));
            g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
            g.drawText (cabTitle[static_cast<std::size_t> (juce::jlimit (0, 2, cabinetIndex))],
                        cabRect.reduced (4.0f, 4.0f), juce::Justification::topLeft);
            if (! cabOn)
                g.drawText ("CAB OFF", cabRect.reduced (4.0f, 4.0f), juce::Justification::bottomLeft);
        }
    };

    const std::array<juce::Colour, 2> baseColours {
        juce::Colour (0xff5cd4ae), juce::Colour (0xfff6d155)
    };
    const auto drawMicMarker = [&] (int i, float mx, float my, float dx, float dy)
    {
        const bool active = cabOn && enabled[static_cast<std::size_t> (i)];
        const auto col = active ? baseColours[static_cast<std::size_t> (i)]
                                : baseColours[static_cast<std::size_t> (i)].interpolatedWith (colours::ebony, 0.65f);
        const float tipX = mx + 22.0f * dx;
        const float tipY = my + 22.0f * dy;

        g.setColour (col.withAlpha (active ? 0.90f : 0.45f));
        g.drawLine (mx, my, tipX, tipY, 2.0f);
        juce::Path arrow;
        arrow.addTriangle (tipX, tipY,
                           tipX - 6.0f * dx - 3.0f * dy, tipY - 6.0f * dy + 3.0f * dx,
                           tipX - 6.0f * dx + 3.0f * dy, tipY - 6.0f * dy - 3.0f * dx);
        g.fillPath (arrow);

        g.setColour (colours::ebony);
        g.fillEllipse (mx - 9.0f, my - 9.0f, 18.0f, 18.0f);
        g.setColour (col);
        g.fillEllipse (mx - 7.5f, my - 7.5f, 15.0f, 15.0f);
        g.setColour (colours::ebony);
        g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
        g.drawText (i == 0 ? "L" : "R",
                    juce::Rectangle<int> (juce::roundToInt (mx - 7.5f), juce::roundToInt (my - 7.5f), 15, 15),
                    juce::Justification::centred);
    };

    if (doubleMode)
    {
        const float leftBaffleX = bounds.getX() + 92.0f;
        const float rightBaffleX = bounds.getRight() - 92.0f;
        const float midX = bounds.getCentreX();
        const float span = juce::jmax (20.0f, (midX - leftBaffleX) - 14.0f);
        const auto xForDual = [&] (int sideIdx, float cm)
        {
            const float norm = static_cast<float> (std::log10 (juce::jlimit (1.0f, 100.0f, cm)) * 0.5);
            return sideIdx == 0 ? (leftBaffleX + 14.0f + norm * span)
                                : (rightBaffleX - 14.0f - norm * span);
        };

        g.setFont (juce::FontOptions (9.0f));
        for (const float cm : { 10.0f, 30.0f })
        {
            for (int sideIdx = 0; sideIdx < 2; ++sideIdx)
            {
                const float gx = xForDual (sideIdx, cm);
                g.setColour (colours::panelOutline.withAlpha (0.28f));
                g.drawVerticalLine (juce::roundToInt (gx), bounds.getY() + 8.0f, bounds.getBottom() - 18.0f);
                g.setColour (colours::dimText.withAlpha (0.65f));
                g.drawText (juce::String (juce::roundToInt (cm)),
                            juce::Rectangle<int> (juce::roundToInt (gx - 18.0f),
                                                  juce::roundToInt (bounds.getBottom() - 16.0f), 36, 13),
                            juce::Justification::centred);
            }
        }
        g.setColour (colours::dimText.withAlpha (0.65f));
        g.drawText ("100cm",
                    juce::Rectangle<int> (juce::roundToInt (midX - 18.0f),
                                          juce::roundToInt (bounds.getBottom() - 16.0f), 36, 13),
                    juce::Justification::centred);
        g.setColour (colours::panelOutline.withAlpha (0.45f));
        g.drawVerticalLine (juce::roundToInt (midX), bounds.getY() + 8.0f, bounds.getBottom() - 18.0f);
        g.setColour (colours::panelOutline.withAlpha (0.38f));
        g.drawHorizontalLine (juce::roundToInt (axisY), leftBaffleX, rightBaffleX);

        drawSpeakerCab (juce::Rectangle<float> (bounds.getX() + 14.0f, bounds.getY() + 14.0f,
                                              leftBaffleX - bounds.getX() - 14.0f, bounds.getHeight() - 28.0f),
                        true, true);
        drawSpeakerCab (juce::Rectangle<float> (rightBaffleX, bounds.getY() + 14.0f,
                                              bounds.getRight() - 14.0f - rightBaffleX, bounds.getHeight() - 28.0f),
                        false, false);

        for (int i = 0; i < 2; ++i)
        {
            const float side = i == 0 ? -1.0f : 1.0f;
            const float mx = xForDual (i, distanceCm[static_cast<std::size_t> (i)]);
            const float my = axisY + side * (juce::jlimit (0.0f, 15.0f, positionCm[static_cast<std::size_t> (i)]) / 15.0f) * maxPosHalfPx;
            const float rad = juce::degreesToRadians (juce::jlimit (0.0f, 90.0f, angleDegrees[static_cast<std::size_t> (i)]));
            const float dx = i == 0 ? -std::cos (rad) : std::cos (rad);
            const float dy = -side * std::sin (rad);
            drawMicMarker (i, mx, my, dx, dy);
        }
        return;
    }

    const float baffleX = bounds.getX() + 108.0f;
    const float roomRight = bounds.getRight() - 28.0f;

    const auto xForDist = [&] (float cm)
    {
        const float norm = static_cast<float> (std::log10 (juce::jlimit (1.0f, 100.0f, cm)) * 0.5);
        return baffleX + 18.0f + norm * juce::jmax (20.0f, roomRight - baffleX - 18.0f);
    };

    // Distance guide lines
    g.setFont (juce::FontOptions (9.0f));
    for (const float cm : { 3.0f, 10.0f, 30.0f, 100.0f })
    {
        const float gx = xForDist (cm);
        g.setColour (colours::panelOutline.withAlpha (0.30f));
        g.drawVerticalLine (juce::roundToInt (gx), bounds.getY() + 8.0f, bounds.getBottom() - 18.0f);
        g.setColour (colours::dimText.withAlpha (0.65f));
        g.drawText (juce::String (juce::roundToInt (cm)) + "cm",
                    juce::Rectangle<int> (juce::roundToInt (gx - 18.0f),
                                          juce::roundToInt (bounds.getBottom() - 16.0f), 36, 13),
                    juce::Justification::centred);
    }

    // Center axis
    g.setColour (colours::panelOutline.withAlpha (0.38f));
    g.drawHorizontalLine (juce::roundToInt (axisY), baffleX, roomRight);

    // Cabinet enclosure & speaker cone on the left
    drawSpeakerCab (juce::Rectangle<float> (bounds.getX() + 14.0f, bounds.getY() + 14.0f,
                                          baffleX - bounds.getX() - 14.0f, bounds.getHeight() - 28.0f),
                    true, true);

    // Draw Left (mint) and Right (gold) microphones
    for (int i = 0; i < 2; ++i)
    {
        const float side = i == 0 ? -1.0f : 1.0f;
        const float mx = xForDist (distanceCm[static_cast<std::size_t> (i)]);
        const float my = axisY + side * (juce::jlimit (0.0f, 15.0f, positionCm[static_cast<std::size_t> (i)]) / 15.0f) * maxPosHalfPx;
        const float rad = juce::degreesToRadians (juce::jlimit (0.0f, 90.0f, angleDegrees[static_cast<std::size_t> (i)]));
        const float dx = -std::cos (rad);
        const float dy = -side * std::sin (rad);
        drawMicMarker (i, mx, my, dx, dy);
    }
}

// ---------------------------------------------------------------------------
// Fretboard (6-string Strat/Tele live view)
// ---------------------------------------------------------------------------

ElectryFretboardDisplay::ElectryFretboardDisplay()
{
    setWantsKeyboardFocus (true);
    setTitle ("Live six-string fretboard");
    setTooltip ("Displays sounding strings, fretted pitches, and active pickup coils. Click a string to pluck its open pitch.");
}

void ElectryFretboardDisplay::setGuitarModel (bool tele, int pickupPosition, bool scheduleRepaint)
{
    if (teleModel == tele && pickupPos == pickupPosition)
        return;
    teleModel = tele;
    pickupPos = pickupPosition;
    if (scheduleRepaint)
        repaint();
}

bool ElectryFretboardDisplay::refresh (const ElectryAudioProcessor& processor, float frameSeconds)
{
    bool moving = false;
    const auto newSolo = processor.getSoloStringMask();
    if (newSolo != soloMask)
    {
        soloMask = newSolo;
        moving = true;
    }

    for (int s = 0; s < ElectryAudioProcessor::stringCount; ++s)
    {
        auto& row = rows[static_cast<std::size_t> (s)];
        const auto next = processor.getStringDisplaySnapshot (s);
        if (next.note != row.state.note || next.fret != row.state.fret
            || next.sounding != row.state.sounding || next.driven != row.state.driven)
        {
            if ((next.driven && ! row.wasDriven) || (next.note >= 0 && next.note != row.state.note))
                row.level = 1.0f;
            moving = true;
        }
        row.wasDriven = next.driven;
        row.state = next;

        const float target = next.sounding ? (next.note >= 0 ? 0.65f : 0.30f) : 0.0f;
        const float rate = target > row.level ? 24.0f : 3.5f;
        const float alpha = 1.0f - std::exp (-rate * frameSeconds);
        const float prevLevel = row.level;
        row.level += alpha * (target - row.level);
        if (row.level < 0.002f && target == 0.0f)
            row.level = 0.0f;
        if (std::abs (row.level - prevLevel) > 1.0e-4f || row.level > 0.01f)
            moving = true;

        row.phase = std::fmod (row.phase + frameSeconds * 42.0f + 0.15f * s, 6.2831853f);
    }

    updateAccessibilityTitle();
    return moving;
}

void ElectryFretboardDisplay::updateAccessibilityTitle()
{
    int active = 0;
    for (const auto& row : rows)
        if (row.state.sounding)
            ++active;
    if (active == lastA11yActive && teleModel == lastA11yTele)
        return;
    lastA11yActive = active;
    lastA11yTele = teleModel;
    setDescription (juce::String (active) + " strings active on " + (teleModel ? "T-Style" : "S-Style"));
}

int ElectryFretboardDisplay::stringAtY (float y) const noexcept
{
    const auto inner = getLocalBounds().toFloat().reduced (12.0f, 12.0f);
    if (! inner.contains (inner.getCentreX(), y))
        return -1;
    // Top row = string 5 (high E), bottom row = string 0 (low E).
    const float norm = (y - inner.getY()) / juce::jmax (1.0f, inner.getHeight());
    const int row = juce::jlimit (0, ElectryAudioProcessor::stringCount - 1,
                                  static_cast<int> (norm * ElectryAudioProcessor::stringCount));
    return ElectryAudioProcessor::stringCount - 1 - row;
}

void ElectryFretboardDisplay::mouseMove (const juce::MouseEvent& event)
{
    const int s = stringAtY (event.position.y);
    if (s != hoveredString)
    {
        hoveredString = s;
        repaint();
    }
}

void ElectryFretboardDisplay::mouseExit (const juce::MouseEvent&)
{
    if (hoveredString >= 0)
    {
        hoveredString = -1;
        repaint();
    }
}

void ElectryFretboardDisplay::mouseDown (const juce::MouseEvent& event)
{
    const int s = stringAtY (event.position.y);
    if (s >= 0)
        triggerString (s);
}

bool ElectryFretboardDisplay::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::upKey)
    {
        selectedString = selectedString < 0 ? 0 : juce::jmin (5, selectedString + 1);
        repaint();
        return true;
    }
    if (key == juce::KeyPress::downKey)
    {
        selectedString = selectedString < 0 ? 5 : juce::jmax (0, selectedString - 1);
        repaint();
        return true;
    }
    if ((key == juce::KeyPress::returnKey || key == juce::KeyPress::spaceKey) && selectedString >= 0)
    {
        triggerString (selectedString);
        return true;
    }
    return false;
}

void ElectryFretboardDisplay::triggerString (int stringIndex)
{
    selectedString = stringIndex;
    if (onStringTrigger != nullptr)
        onStringTrigger (stringIndex);
    repaint();
}

std::unique_ptr<juce::AccessibilityHandler> ElectryFretboardDisplay::createAccessibilityHandler()
{
    return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::group);
}

void ElectryFretboardDisplay::paint (juce::Graphics& graphics)
{
    const auto bounds = getLocalBounds().toFloat().reduced (0.5f);
    graphics.setColour (colours::rosewoodDark);
    graphics.fillRoundedRectangle (bounds, 6.0f);
    graphics.setColour (colours::panelOutline);
    graphics.drawRoundedRectangle (bounds, 6.0f, 1.0f);

    const float leftMargin = 46.0f;
    const float bridgeWidth = 170.0f;
    const auto neckArea = bounds.withTrimmedLeft (leftMargin).withTrimmedRight (bridgeWidth).reduced (0.0f, 8.0f);
    const auto bridgeArea = bounds.withLeft (neckArea.getRight() + 4.0f).reduced (6.0f, 8.0f);

    graphics.setGradientFill (juce::ColourGradient (
        colours::rosewood.brighter (0.04f), neckArea.getX(), neckArea.getY(),
        colours::rosewoodDark, neckArea.getX(), neckArea.getBottom(), false));
    graphics.fillRoundedRectangle (neckArea, 3.0f);

    // Fret positions (nut at x0 -> 21st fret).
    constexpr int frets = electry::StratPerformer::frets;
    auto fretX = [&] (int fret) -> float
    {
        const double ratio = 1.0 - std::pow (2.0, -static_cast<double> (fret) / 12.0);
        const double maxRatio = 1.0 - std::pow (2.0, -static_cast<double> (frets) / 12.0);
        return neckArea.getX() + static_cast<float> ((ratio / maxRatio) * neckArea.getWidth());
    };

    // Pearl dot inlays.
    for (int f : { 3, 5, 7, 9, 12, 15, 17, 19, 21 })
    {
        const float cx = 0.5f * (fretX (f - 1) + fretX (f));
        const float cy = neckArea.getCentreY();
        graphics.setColour (colours::warmBone.withAlpha (0.28f));
        if (f == 12)
        {
            graphics.fillEllipse (cx - 3.5f, cy - 22.0f, 7.0f, 7.0f);
            graphics.fillEllipse (cx - 3.5f, cy + 15.0f, 7.0f, 7.0f);
        }
        else
        {
            graphics.fillEllipse (cx - 3.5f, cy - 3.5f, 7.0f, 7.0f);
        }
    }

    // Nut and frets.
    graphics.setColour (colours::warmBone);
    graphics.fillRect (neckArea.getX() - 2.0f, neckArea.getY(), 4.0f, neckArea.getHeight());
    for (int f = 1; f <= frets; ++f)
    {
        const float x = fretX (f);
        graphics.setColour (colours::fretWire.withAlpha (0.65f));
        graphics.drawLine (x, neckArea.getY(), x, neckArea.getBottom(), 1.1f);
        if (f == 3 || f == 5 || f == 7 || f == 9 || f == 12 || f == 15 || f == 17 || f == 19 || f == 21)
        {
            graphics.setColour (colours::dimText.withAlpha (0.65f));
            graphics.setFont (juce::FontOptions (8.5f));
            graphics.drawText (juce::String (f), static_cast<int> (x - 10),
                               static_cast<int> (bounds.getBottom() - 12), 20, 10,
                               juce::Justification::centred);
        }
    }

    // Pickup coils at bridge area.
    const auto drawCoil = [&] (float xPos, float width, bool active, bool slanted)
    {
        const auto cr = juce::Rectangle<float> (xPos - width * 0.5f, bridgeArea.getY() + 6.0f,
                                                width, bridgeArea.getHeight() - 12.0f);
        juce::Path p;
        p.addRoundedRectangle (cr, 4.0f);
        if (slanted)
            p.applyTransform (juce::AffineTransform::rotation (-0.16f, cr.getCentreX(), cr.getCentreY()));
        graphics.setColour (active ? colours::accentDark.interpolatedWith (colours::ebony, 0.3f) : colours::ebony);
        graphics.fillPath (p);
        graphics.setColour (active ? colours::accentBright : colours::panelOutline);
        graphics.strokePath (p, juce::PathStrokeType (active ? 1.5f : 0.9f));
    };

    const bool brgOn = pickupPos == 0 || pickupPos == 1 || (teleModel && pickupPos == 5);
    const bool midOn = ! teleModel && (pickupPos == 1 || pickupPos == 2 || pickupPos == 3);
    const bool nckOn = pickupPos == 4 || (! teleModel && pickupPos == 3) || (teleModel && pickupPos == 5);
    drawCoil (bridgeArea.getX() + 34.0f, 18.0f, nckOn, false);
    if (! teleModel)
        drawCoil (bridgeArea.getX() + 78.0f, 18.0f, midOn, false);
    drawCoil (bridgeArea.getRight() - 36.0f, 18.0f, brgOn, true);

    static constexpr std::array<const char*, 6> stringLabels { "E2", "A2", "D3", "G3", "B3", "E4" };
    for (int s = 0; s < ElectryAudioProcessor::stringCount; ++s)
    {
        const int visualRow = ElectryAudioProcessor::stringCount - 1 - s;
        const float rowY = neckArea.getY()
            + (static_cast<float> (visualRow) + 0.5f) * (neckArea.getHeight() / 6.0f);
        const auto& row = rows[static_cast<std::size_t> (s)];
        const bool soloed = ((soloMask >> s) & 1u) != 0;
        const bool selected = s == selectedString;

        if (selected)
        {
            const auto tag = juce::Rectangle<float> (5.0f, rowY - 7.5f, 32.0f, 15.0f);
            graphics.setColour (colours::accentDark.withAlpha (0.65f));
            graphics.fillRoundedRectangle (tag, 3.0f);
            graphics.setColour (colours::binding.withAlpha (0.85f));
            graphics.drawRoundedRectangle (tag, 3.0f, 1.0f);
        }
        graphics.setColour (soloed ? colours::soloKeys
                                   : (selected ? colours::text : colours::dimText));
        graphics.setFont (juce::FontOptions (9.5f, juce::Font::bold));
        graphics.drawText (stringLabels[static_cast<std::size_t> (s)],
                           4, static_cast<int> (rowY - 7), 34, 14, juce::Justification::centred);

        const float thickness = 2.6f - 0.30f * static_cast<float> (s);
        const float startX = (row.state.sounding && row.state.note >= 0 && row.state.fret > 0)
            ? fretX (row.state.fret) : neckArea.getX();
        const float endX = bridgeArea.getRight() - 12.0f;

        // Dead nut segment when fretted.
        if (startX > neckArea.getX() + 1.0f)
        {
            graphics.setColour (colours::nickel.withAlpha (0.28f));
            graphics.drawLine (neckArea.getX(), rowY, startX, rowY, thickness * 0.7f);
        }

        const float vibAmp = row.level * (s == hoveredString ? 2.4f : 1.9f);
        const auto strCol = soloed ? colours::soloKeys
            : (row.state.note >= 0 ? colours::accentBright
                                   : (row.state.sounding ? colours::sympatheticRing : colours::nickel.withAlpha (0.62f)));
        if (vibAmp > 0.08f)
        {
            juce::Path wave;
            wave.startNewSubPath (startX, rowY);
            constexpr int segs = 24;
            for (int k = 1; k <= segs; ++k)
            {
                const float t = static_cast<float> (k) / segs;
                const float env = std::sin (t * 3.1415926f);
                const float dy = vibAmp * env * std::sin (row.phase + t * 9.42f);
                wave.lineTo (startX + t * (endX - startX), rowY + dy);
            }
            graphics.setColour (strCol.withAlpha (0.30f * row.level));
            graphics.strokePath (wave, juce::PathStrokeType (thickness + 2.5f));
            graphics.setColour (strCol);
            graphics.strokePath (wave, juce::PathStrokeType (thickness));
        }
        else
        {
            graphics.setColour (strCol);
            graphics.drawLine (startX, rowY, endX, rowY, thickness);
        }

        // Fretted finger marker & pitch badge.
        if (row.state.note >= 0)
        {
            const float markerX = row.state.fret > 0
                ? 0.5f * (fretX (row.state.fret - 1) + fretX (row.state.fret))
                : neckArea.getX() + 8.0f;
            const auto noteText = midiNoteName (row.state.note);
            const float pillW = noteText.length() > 2 ? 22.0f : 18.0f;
            const auto pill = juce::Rectangle<float> (markerX - pillW * 0.5f, rowY - 6.5f, pillW, 13.0f);
            graphics.setColour (colours::accentBright);
            graphics.fillRoundedRectangle (pill, 6.0f);
            graphics.setColour (colours::background);
            graphics.setFont (juce::FontOptions (8.0f, juce::Font::bold));
            graphics.drawText (noteText, pill.getSmallestIntegerContainer(), juce::Justification::centred);
        }
    }
}

// ---------------------------------------------------------------------------
// Keyboard
// ---------------------------------------------------------------------------

ElectryKeyboardComponent::ElectryKeyboardComponent (juce::MidiKeyboardState& state)
    : juce::MidiKeyboardComponent (state, juce::MidiKeyboardComponent::horizontalKeyboard)
{
    setAvailableRange (firstKeyboardNote, lastKeyboardNote);
    setScrollButtonsVisible (false);
    setWantsKeyboardFocus (true);
    setKeyWidth (25.0f);
    setBlackNoteLengthProportion (0.62f);
    setLowestVisibleKey (firstKeyboardNote);
}

void ElectryKeyboardComponent::setStateDisplay (int strokeIdx, int articulationIdx,
                                                bool dampDown, bool fingerPluck,
                                                std::uint8_t soloMask,
                                                std::uint64_t midiNotesLo,
                                                std::uint64_t midiNotesHi)
{
    if (selectedStroke == strokeIdx && selectedArticulation == articulationIdx
        && dampActive == dampDown && fingersActive == fingerPluck
        && activeSoloMask == soloMask
        && externalNotesLo == midiNotesLo
        && externalNotesHi == midiNotesHi)
        return;
    selectedStroke = strokeIdx;
    selectedArticulation = articulationIdx;
    dampActive = dampDown;
    fingersActive = fingerPluck;
    activeSoloMask = soloMask;
    externalNotesLo = midiNotesLo;
    externalNotesHi = midiNotesHi;
    repaint();
}

bool ElectryKeyboardComponent::isExternalNoteDown (int midiNoteNumber) const noexcept
{
    if (midiNoteNumber < 0 || midiNoteNumber > 127)
        return false;
    const auto word = midiNoteNumber < 64 ? externalNotesLo : externalNotesHi;
    return ((word >> (midiNoteNumber & 63)) & 1ull) != 0ull;
}

void ElectryKeyboardComponent::drawWhiteNote (int midiNoteNumber, juce::Graphics& graphics,
                                              juce::Rectangle<float> area,
                                              bool isDown, bool isOver,
                                              juce::Colour lineColour, juce::Colour textColour)
{
    const bool down = isDown || isExternalNoteDown (midiNoteNumber);
    KeyFunctionBadge badge;
    if (badgeForMidiNote (midiNoteNumber, selectedStroke, selectedArticulation,
                          dampActive, fingersActive, activeSoloMask, badge))
    {
        auto c = badge.selected ? badge.colour.interpolatedWith (colours::warmBone, 0.25f)
                                : colours::rosewood.interpolatedWith (badge.colour, 0.16f);
        if (down) c = badge.colour;
        else if (isOver) c = c.brighter (0.12f);
        graphics.setColour (c);
        graphics.fillRect (area);
        graphics.setColour (lineColour);
        graphics.drawRect (area, 0.7f);
        drawFunctionDecoration (graphics, area, badge.text, badge.selected, false, badge.colour);
        return;
    }

    if (midiNoteNumber < electry::StratPerformer::lowestNote)
    {
        graphics.setColour (colours::panel);
        graphics.fillRect (area);
        graphics.setColour (lineColour);
        graphics.drawRect (area, 0.7f);
        return;
    }

    juce::MidiKeyboardComponent::drawWhiteNote (midiNoteNumber, graphics, area,
                                                down, isOver, lineColour, textColour);
}

void ElectryKeyboardComponent::drawBlackNote (int midiNoteNumber, juce::Graphics& graphics,
                                              juce::Rectangle<float> area,
                                              bool isDown, bool isOver,
                                              juce::Colour noteFillColour)
{
    const bool down = isDown || isExternalNoteDown (midiNoteNumber);
    KeyFunctionBadge badge;
    if (badgeForMidiNote (midiNoteNumber, selectedStroke, selectedArticulation,
                          dampActive, fingersActive, activeSoloMask, badge))
    {
        auto c = badge.selected ? badge.colour.interpolatedWith (colours::ebony, 0.35f)
                                : colours::keyswitchBlack;
        if (down) c = badge.colour;
        else if (isOver) c = c.brighter (0.14f);
        graphics.setColour (c);
        graphics.fillRect (area);
        graphics.setColour (colours::ebony);
        graphics.drawRect (area, 0.8f);
        drawFunctionDecoration (graphics, area, badge.text, badge.selected, true, badge.colour);
        return;
    }

    if (midiNoteNumber < electry::StratPerformer::lowestNote)
    {
        graphics.setColour (colours::ebony.withAlpha (0.65f));
        graphics.fillRect (area);
        return;
    }

    juce::MidiKeyboardComponent::drawBlackNote (midiNoteNumber, graphics, area,
                                                down, isOver, noteFillColour);
}

juce::String ElectryKeyboardComponent::getWhiteNoteText (int midiNoteNumber)
{
    if (midiNoteNumber == 40) return "E2";
    if (midiNoteNumber == 60) return "C4";
    if (midiNoteNumber == 76) return "E5";
    return {};
}

// ---------------------------------------------------------------------------
// Editor
// ---------------------------------------------------------------------------

ElectryAudioProcessorEditor::ElectryAudioProcessorEditor (ElectryAudioProcessor& processor)
    : AudioProcessorEditor (&processor),
      electryProcessor (processor),
      keyboard (processor.keyboardState)
{
    uiParams.guitar           = processor.parameters.getRawParameterValue (electry::parameters::guitar);
    uiParams.pickupSelector   = processor.parameters.getRawParameterValue (electry::parameters::pickupSelector);
    uiParams.telePickup       = processor.parameters.getRawParameterValue (electry::parameters::telePickup);
    uiParams.toneMiddle       = processor.parameters.getRawParameterValue (electry::parameters::toneMiddle);
    uiParams.timingSync       = processor.parameters.getRawParameterValue (electry::parameters::timingSync);
    uiParams.ampEnabled       = processor.parameters.getRawParameterValue (electry::parameters::ampEnabled);
    uiParams.cabinetEnabled   = processor.parameters.getRawParameterValue (electry::parameters::cabinetEnabled);
    uiParams.ampModel         = processor.parameters.getRawParameterValue (electry::parameters::ampModel);
    uiParams.ampChannel       = processor.parameters.getRawParameterValue (electry::parameters::ampChannel);
    uiParams.cabinet          = processor.parameters.getRawParameterValue (electry::parameters::cabinet);
    uiParams.ampMix           = processor.parameters.getRawParameterValue (electry::parameters::ampMix);
    uiParams.cabinetMix       = processor.parameters.getRawParameterValue (electry::parameters::cabinetMix);
    uiParams.micLeftEnabled   = processor.parameters.getRawParameterValue (electry::parameters::micLeftEnabled);
    uiParams.micLeftPosition  = processor.parameters.getRawParameterValue (electry::parameters::micLeftPosition);
    uiParams.micLeftDistance  = processor.parameters.getRawParameterValue (electry::parameters::micLeftDistance);
    uiParams.micLeftAngle     = processor.parameters.getRawParameterValue (electry::parameters::micLeftAngle);
    uiParams.micRightEnabled  = processor.parameters.getRawParameterValue (electry::parameters::micRightEnabled);
    uiParams.micRightPosition = processor.parameters.getRawParameterValue (electry::parameters::micRightPosition);
    uiParams.micRightDistance = processor.parameters.getRawParameterValue (electry::parameters::micRightDistance);
    uiParams.micRightAngle    = processor.parameters.getRawParameterValue (electry::parameters::micRightAngle);
    uiParams.stringMicMix     = processor.parameters.getRawParameterValue (electry::parameters::stringMicMix);
    uiParams.doubleMode       = processor.parameters.getRawParameterValue (electry::parameters::doubleMode);

    setLookAndFeel (&lookAndFeel);

    logoLabel.setText ("ELECTRY", juce::dontSendNotification);
    logoLabel.setFont (juce::FontOptions (21.0f, juce::Font::bold));
    logoLabel.setColour (juce::Label::textColourId, colours::text);
    addAndMakeVisible (logoLabel);

    editionLabel.setText ("S & T", juce::dontSendNotification);
    editionLabel.setFont (juce::FontOptions (11.5f, juce::Font::bold));
    editionLabel.setColour (juce::Label::textColourId, colours::accentBright);
    addAndMakeVisible (editionLabel);

    for (int i = 0; i < processor.getNumPrograms(); ++i)
        factoryProgramSelector.addItem (processor.getProgramName (i), i + 1);
    factoryProgramSelector.setTitle ("Factory preset");
    factoryProgramSelector.setTooltip ("Load a factory electric guitar rig");
    factoryProgramSelector.setWantsKeyboardFocus (true);
    factoryProgramSelector.onChange = [this]
    {
        const int idx = factoryProgramSelector.getSelectedItemIndex();
        if (idx >= 0)
            electryProcessor.setCurrentProgram (idx);
    };
    addAndMakeVisible (factoryProgramSelector);

    addAndMakeVisible (statusDisplay);

    playTabButton.setComponentID ("playTab");
    playTabButton.setWantsKeyboardFocus (true);
    playTabButton.setTooltip ("Show fretboard, guitar controls, and performance articulations");
    playTabButton.onClick = [this] { setActiveTab (ActiveTab::play); };
    addAndMakeVisible (playTabButton);

    ampTabButton.setComponentID ("ampTab");
    ampTabButton.setWantsKeyboardFocus (true);
    ampTabButton.setTooltip ("Show amplifier models, speaker cabinets, and studio microphones");
    ampTabButton.onClick = [this] { setActiveTab (ActiveTab::amp); };
    addAndMakeVisible (ampTabButton);

    fingerBendButton.setClickingTogglesState (true);
    fingerBendButton.setWantsKeyboardFocus (true);
    fingerBendButton.setTooltip ("Route positive pitch wheel to finger-bend the last played string");
    addAndMakeVisible (fingerBendButton);
    fingerBendAttachment = std::make_unique<ButtonAttachment> (
        processor.parameters, electry::parameters::fingerBend, fingerBendButton);

    lookaheadButton.setClickingTogglesState (true);
    lookaheadButton.setWantsKeyboardFocus (true);
    lookaheadButton.setTooltip ("50 ms lookahead for natural pre-fretting and hand positioning");
    addAndMakeVisible (lookaheadButton);
    lookaheadAttachment = std::make_unique<ButtonAttachment> (
        processor.parameters, electry::parameters::lookahead, lookaheadButton);

    oversamplingSelector.addItemList ({ "1x", "2x", "4x" }, 1);
    oversamplingSelector.setTitle ("Oversampling");
    oversamplingSelector.setTooltip ("DSP Oversampling (1x / 2x / 4x) — lower CPU at 1x, higher anti-aliasing at 2x/4x");
    oversamplingSelector.setWantsKeyboardFocus (true);
    oversamplingSelector.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (oversamplingSelector);
    oversamplingAttachment = std::make_unique<ComboBoxAttachment> (
        processor.parameters, electry::parameters::oversampling, oversamplingSelector);

    panicButton.setComponentID ("panic");
    panicButton.setColour (juce::TextButton::buttonColourId, colours::oxblood);
    panicButton.setWantsKeyboardFocus (true);
    panicButton.setTooltip ("Immediately silence all strings");
    panicButton.onClick = [this] { electryProcessor.requestPanic(); };
    addAndMakeVisible (panicButton);

    aboutButton.setComponentID ("about");
    aboutButton.setWantsKeyboardFocus (true);
    aboutButton.setTooltip ("Show version and license details");
    aboutButton.onClick = [this]
    {
        juce::AlertWindow::showMessageBoxAsync (
            juce::MessageBoxIconType::InfoIcon,
            "Electry " ELECTRY_BUILD_IDENTITY,
            "Physically modeled S-Style & T-Style electric guitar with "
            "ProtocodusDSP tube amplifiers, speaker cabinets, dual microphones, and studio room.\n\n"
            "Protocodus (protocodus.com)",
            "OK", this);
    };
    addAndMakeVisible (aboutButton);

    fretboardDisplay.onStringTrigger = [this] (int s)
    {
        if (s < 0 || s >= ElectryAudioProcessor::stringCount)
            return;
        static constexpr std::array<int, 6> openNotes { 40, 45, 50, 55, 59, 64 };
        const int note = openNotes[static_cast<std::size_t> (s)];
        if (fretboardAutoReleaseTicks[static_cast<std::size_t> (s)] > 0)
            electryProcessor.triggerKeyswitch (note, false);
        electryProcessor.triggerKeyswitch (note, true);
        fretboardAutoReleaseTicks[static_cast<std::size_t> (s)] = 8;
    };
    addAndMakeVisible (fretboardDisplay);
    addAndMakeVisible (micView);

    // Articulation & stroke panel
    strokeStrip.setComponentID ("strokeStrip");
    strokeStrip.setTooltipText ("Pick direction (G1..A1) or Finger plucking (B1)");
    strokeStrip.onChoice = [this] (int idx)
    {
        const int note = idx < 3 ? electry::StratPerformer::firstStrokeKey + idx
                                 : electry::StratPerformer::fingerKey;
        electryProcessor.triggerKeyswitch (note, true);
        electryProcessor.triggerKeyswitch (note, false);
    };
    addAndMakeVisible (strokeStrip);

    dampButton.setComponentID ("damp");
    dampButton.setWantsKeyboardFocus (true);
    dampButton.setTooltip ("Hold fretting-hand damp across all six strings (A#1)");
    dampButton.onClick = [this]
    {
        const bool nextDown = ! electryProcessor.isDampingActive();
        electryProcessor.triggerKeyswitch (electry::StratPerformer::dampKey, nextDown);
    };
    addAndMakeVisible (dampButton);

    articulationStrip.setComponentID ("articulationStrip");
    articulationStrip.setTooltipText ("Latch left-hand playing style (C1..F#1, C2..D2)");
    articulationStrip.onChoice = [this] (int idx)
    {
        const int note = articulationMidiNoteForIndex (idx);
        electryProcessor.triggerKeyswitch (note, true);
        electryProcessor.triggerKeyswitch (note, false);
    };
    addAndMakeVisible (articulationStrip);

    soloLabel.setText ("STRING SOLO", juce::dontSendNotification);
    soloLabel.setFont (juce::FontOptions (9.5f, juce::Font::bold));
    soloLabel.setColour (juce::Label::textColourId, colours::dimText);
    soloLabel.setJustificationType (juce::Justification::centredLeft);
    soloLabel.setAccessible (false);
    addAndMakeVisible (soloLabel);

    static constexpr std::array<const char*, 6> soloNames { "E2", "A2", "D3", "G3", "B3", "E4" };
    for (int s = 0; s < ElectryAudioProcessor::stringCount; ++s)
    {
        auto b = std::make_unique<ElectryTextButton> (soloNames[static_cast<std::size_t> (s)]);
        b->setWantsKeyboardFocus (true);
        b->setTooltip (juce::String ("Solo string ") + soloNames[static_cast<std::size_t> (s)]
                       + " (hold C0..F0)");
        b->onClick = [this, s]
        {
            const bool active = ((electryProcessor.getSoloStringMask() >> s) & 1u) != 0;
            electryProcessor.triggerKeyswitch (electry::StratPerformer::firstSoloKey + s, ! active);
        };
        addAndMakeVisible (*b);
        soloButtons[static_cast<std::size_t> (s)] = std::move (b);
    }

    timingSyncButton.setComponentID (electry::parameters::timingSync);
    timingSyncButton.setClickingTogglesState (true);
    timingSyncButton.setWantsKeyboardFocus (true);
    timingSyncButton.setTooltip ("Toggle Free multiplier (0.5x-2.0x) vs Tempo Sync (1/32-1/4) articulation timing");
    addAndMakeVisible (timingSyncButton);
    timingSyncAttachment = std::make_unique<ButtonAttachment> (
        processor.parameters, electry::parameters::timingSync, timingSyncButton);
    attachSlider (articulationTimingKnob, electry::parameters::articulationTiming, 0.78f);

    // Guitar & pickup strips
    guitarStrip.setComponentID (electry::parameters::guitar);
    guitarStrip.setTooltipText ("Switch between S-Style and T-Style electric guitar models");
    addAndMakeVisible (guitarStrip);
    guitarAttachment = std::make_unique<juce::ParameterAttachment> (
        *processor.parameters.getParameter (electry::parameters::guitar),
        [this] (float v) { guitarStrip.setSelectedIndex (juce::roundToInt (v)); syncUiState(); });
    guitarStrip.onChoice = [this] (int idx)
    {
        guitarAttachment->setValueAsCompleteGesture (static_cast<float> (idx));
    };

    stratPickupStrip.setComponentID (electry::parameters::pickupSelector);
    stratPickupStrip.setTooltipText ("S-Style 5-way pickup selector switch");
    addAndMakeVisible (stratPickupStrip);
    stratPickupAttachment = std::make_unique<juce::ParameterAttachment> (
        *processor.parameters.getParameter (electry::parameters::pickupSelector),
        [this] (float v) { stratPickupStrip.setSelectedIndex (juce::roundToInt (v)); });
    stratPickupStrip.onChoice = [this] (int idx)
    {
        stratPickupAttachment->setValueAsCompleteGesture (static_cast<float> (idx));
    };

    telePickupStrip.setComponentID (electry::parameters::telePickup);
    telePickupStrip.setTooltipText ("T-Style 3-way pickup selector switch");
    addAndMakeVisible (telePickupStrip);
    telePickupAttachment = std::make_unique<juce::ParameterAttachment> (
        *processor.parameters.getParameter (electry::parameters::telePickup),
        [this] (float v) { telePickupStrip.setSelectedIndex (juce::roundToInt (v)); });
    telePickupStrip.onChoice = [this] (int idx)
    {
        telePickupAttachment->setValueAsCompleteGesture (static_cast<float> (idx));
    };

    attachSlider (volumeKnob, electry::parameters::volume, 0.88f);
    attachSlider (toneNeckKnob, electry::parameters::toneNeck, 0.80f);
    attachSlider (toneMiddleKnob, electry::parameters::toneMiddle, 0.72f);
    attachSlider (pickPositionKnob, electry::parameters::pickPosition, 0.85f);
    attachSlider (pickKnob, electry::parameters::pick, 0.78f);
    attachSlider (strumKnob, electry::parameters::strum, 0.72f);
    attachSlider (releaseNoiseKnob, electry::parameters::releaseNoise, 0.56f);
    attachSlider (playerNoiseKnob, electry::parameters::playerNoise, 0.56f);

    // Amplifier & cabinet
    ampEnableButton.setComponentID (electry::parameters::ampEnabled);
    ampEnableButton.setClickingTogglesState (true);
    ampEnableButton.setWantsKeyboardFocus (true);
    ampEnableButton.setTooltip ("Bypass or engage the tube amplifier");
    addAndMakeVisible (ampEnableButton);
    ampEnableAttachment = std::make_unique<ButtonAttachment> (
        processor.parameters, electry::parameters::ampEnabled, ampEnableButton);

    cabinetEnableButton.setComponentID (electry::parameters::cabinetEnabled);
    cabinetEnableButton.setClickingTogglesState (true);
    cabinetEnableButton.setWantsKeyboardFocus (true);
    cabinetEnableButton.setTooltip ("Bypass or engage the speaker cabinet, room, and microphones");
    addAndMakeVisible (cabinetEnableButton);
    cabinetEnableAttachment = std::make_unique<ButtonAttachment> (
        processor.parameters, electry::parameters::cabinetEnabled, cabinetEnableButton);

    ampModelStrip.setComponentID (electry::parameters::ampModel);
    ampModelStrip.setTooltipText ("Select American, British, or California tube amplifier circuit");
    addAndMakeVisible (ampModelStrip);
    ampModelAttachment = std::make_unique<juce::ParameterAttachment> (
        *processor.parameters.getParameter (electry::parameters::ampModel),
        [this] (float v) { ampModelStrip.setSelectedIndex (juce::roundToInt (v)); });
    ampModelStrip.onChoice = [this] (int idx)
    {
        ampModelAttachment->setValueAsCompleteGesture (static_cast<float> (idx));
    };

    ampChannelStrip.setComponentID (electry::parameters::ampChannel);
    ampChannelStrip.setTooltipText ("Select Clean, Overdrive, or Distortion preamp channel");
    addAndMakeVisible (ampChannelStrip);
    ampChannelAttachment = std::make_unique<juce::ParameterAttachment> (
        *processor.parameters.getParameter (electry::parameters::ampChannel),
        [this] (float v) { ampChannelStrip.setSelectedIndex (juce::roundToInt (v)); });
    ampChannelStrip.onChoice = [this] (int idx)
    {
        ampChannelAttachment->setValueAsCompleteGesture (static_cast<float> (idx));
    };

    cabinetStrip.setComponentID (electry::parameters::cabinet);
    cabinetStrip.setTooltipText ("Choose speaker cabinet: 1x12 Open, 4x12 T, or 4x12 V");
    addAndMakeVisible (cabinetStrip);
    cabinetAttachment = std::make_unique<juce::ParameterAttachment> (
        *processor.parameters.getParameter (electry::parameters::cabinet),
        [this] (float v) { cabinetStrip.setSelectedIndex (juce::roundToInt (v)); });
    cabinetStrip.onChoice = [this] (int idx)
    {
        cabinetAttachment->setValueAsCompleteGesture (static_cast<float> (idx));
    };

    // Each section's Ø turns over what its Mix blends past it, so the dry
    // can be lined up against the amp or cabinet by ear.
    ampDryPhaseButton.setComponentID (electry::parameters::ampDryPhase);
    ampDryPhaseButton.setClickingTogglesState (true);
    ampDryPhaseButton.setWantsKeyboardFocus (true);
    ampDryPhaseButton.setTitle ("Amp dry phase");
    ampDryPhaseButton.setTooltip ("Invert the dry guitar that Amp Mix blends past the amp (180 deg)");
    addAndMakeVisible (ampDryPhaseButton);
    ampDryPhaseAttachment = std::make_unique<ButtonAttachment> (
        processor.parameters, electry::parameters::ampDryPhase, ampDryPhaseButton);

    cabinetDryPhaseButton.setComponentID (electry::parameters::cabinetDryPhase);
    cabinetDryPhaseButton.setClickingTogglesState (true);
    cabinetDryPhaseButton.setWantsKeyboardFocus (true);
    cabinetDryPhaseButton.setTitle ("Cabinet dry phase");
    cabinetDryPhaseButton.setTooltip ("Invert the signal that Cab Mix blends past the cabinet (180 deg)");
    addAndMakeVisible (cabinetDryPhaseButton);
    cabinetDryPhaseAttachment = std::make_unique<ButtonAttachment> (
        processor.parameters, electry::parameters::cabinetDryPhase, cabinetDryPhaseButton);

    attachSlider (ampGainKnob, electry::parameters::ampGain, 0.94f);
    attachSlider (ampBassKnob, electry::parameters::ampBass, 0.78f);
    attachSlider (ampMiddleKnob, electry::parameters::ampMiddle, 0.78f);
    attachSlider (ampTrebleKnob, electry::parameters::ampTreble, 0.78f);
    attachSlider (ampPresenceKnob, electry::parameters::ampPresence, 0.78f);
    attachSlider (ampMasterKnob, electry::parameters::ampMaster, 0.94f);
    attachSlider (ampMixKnob, electry::parameters::ampMix, 0.78f);
    attachSlider (cabinetMixKnob, electry::parameters::cabinetMix, 0.78f);
    attachSlider (outputKnob, electry::parameters::output, 1.00f);

    // Mics & room
    const auto setupMicBox = [&] (juce::ComboBox& box, const char* paramId)
    {
        if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (
                processor.parameters.getParameter (paramId)))
        {
            for (int i = 0; i < choice->choices.size(); ++i)
                box.addItem (choice->choices[i], i + 1);
        }
        box.setWantsKeyboardFocus (true);
        addAndMakeVisible (box);
    };

    micLeftButton.setComponentID (electry::parameters::micLeftEnabled);
    micLeftButton.setClickingTogglesState (true);
    micLeftButton.setWantsKeyboardFocus (true);
    micLeftButton.setTooltip ("Enable left microphone channel");
    addAndMakeVisible (micLeftButton);
    micLeftEnableAttachment = std::make_unique<ButtonAttachment> (
        processor.parameters, electry::parameters::micLeftEnabled, micLeftButton);
    micLeftPhaseButton.setComponentID (electry::parameters::micLeftPhase);
    micLeftPhaseButton.setClickingTogglesState (true);
    micLeftPhaseButton.setWantsKeyboardFocus (true);
    micLeftPhaseButton.setTitle ("Mic L phase");
    micLeftPhaseButton.setTooltip ("Invert left microphone phase (180 deg)");
    addAndMakeVisible (micLeftPhaseButton);
    micLeftPhaseAttachment = std::make_unique<ButtonAttachment> (
        processor.parameters, electry::parameters::micLeftPhase, micLeftPhaseButton);
    setupMicBox (micLeftTypeBox, electry::parameters::micLeftType);
    micLeftTypeBox.setTitle ("Mic L type");
    micLeftTypeAttachment = std::make_unique<ComboBoxAttachment> (
        processor.parameters, electry::parameters::micLeftType, micLeftTypeBox);
    attachSlider (micLeftPosKnob, electry::parameters::micLeftPosition, 0.62f);
    attachSlider (micLeftDistKnob, electry::parameters::micLeftDistance, 0.62f);
    attachSlider (micLeftAngleKnob, electry::parameters::micLeftAngle, 0.62f);
    attachSlider (micLeftPanKnob, electry::parameters::micLeftPan, 0.62f);
    attachSlider (micLeftVolKnob, electry::parameters::micLeftVolume, 0.62f);

    micRightButton.setComponentID (electry::parameters::micRightEnabled);
    micRightButton.setClickingTogglesState (true);
    micRightButton.setWantsKeyboardFocus (true);
    micRightButton.setTooltip ("Enable right microphone channel");
    addAndMakeVisible (micRightButton);
    micRightEnableAttachment = std::make_unique<ButtonAttachment> (
        processor.parameters, electry::parameters::micRightEnabled, micRightButton);
    micRightPhaseButton.setComponentID (electry::parameters::micRightPhase);
    micRightPhaseButton.setClickingTogglesState (true);
    micRightPhaseButton.setWantsKeyboardFocus (true);
    micRightPhaseButton.setTitle ("Mic R phase");
    micRightPhaseButton.setTooltip ("Invert right microphone phase (180 deg)");
    addAndMakeVisible (micRightPhaseButton);
    micRightPhaseAttachment = std::make_unique<ButtonAttachment> (
        processor.parameters, electry::parameters::micRightPhase, micRightPhaseButton);
    setupMicBox (micRightTypeBox, electry::parameters::micRightType);
    micRightTypeBox.setTitle ("Mic R type");
    micRightTypeAttachment = std::make_unique<ComboBoxAttachment> (
        processor.parameters, electry::parameters::micRightType, micRightTypeBox);
    attachSlider (micRightPosKnob, electry::parameters::micRightPosition, 0.62f);
    attachSlider (micRightDistKnob, electry::parameters::micRightDistance, 0.62f);
    attachSlider (micRightAngleKnob, electry::parameters::micRightAngle, 0.62f);
    attachSlider (micRightPanKnob, electry::parameters::micRightPan, 0.62f);
    attachSlider (micRightVolKnob, electry::parameters::micRightVolume, 0.62f);

    attachSlider (roomKnob, electry::parameters::room, 0.88f);
    attachSlider (springKnob, electry::parameters::spring, 0.82f);

    // The microphone over the strings, blended against the rig; its Ø
    // turns it over to line it up with the rig by ear.
    attachSlider (stringMicKnob, electry::parameters::stringMicMix, 0.82f);
    stringMicPhaseButton.setComponentID (electry::parameters::stringMicPhase);
    stringMicPhaseButton.setClickingTogglesState (true);
    stringMicPhaseButton.setWantsKeyboardFocus (true);
    stringMicPhaseButton.setTitle ("String mic phase");
    stringMicPhaseButton.setTooltip ("Invert the string microphone (180 deg)");
    addAndMakeVisible (stringMicPhaseButton);
    stringMicPhaseAttachment = std::make_unique<ButtonAttachment> (
        processor.parameters, electry::parameters::stringMicPhase, stringMicPhaseButton);

    doubleModeButton.setComponentID (electry::parameters::doubleMode);
    doubleModeButton.setClickingTogglesState (true);
    doubleModeButton.setWantsKeyboardFocus (true);
    doubleModeButton.setTooltip ("Independent dual guitars feeding opposite cabinets and L/R mics");
    addAndMakeVisible (doubleModeButton);
    doubleModeAttachment = std::make_unique<ButtonAttachment> (
        processor.parameters, electry::parameters::doubleMode, doubleModeButton);

    addAndMakeVisible (keyboard);

    guitarAttachment->sendInitialUpdate();
    stratPickupAttachment->sendInitialUpdate();
    telePickupAttachment->sendInitialUpdate();
    ampModelAttachment->sendInitialUpdate();
    ampChannelAttachment->sendInitialUpdate();
    cabinetAttachment->sendInitialUpdate();

    setSize (editorWidth, editorHeight);
    updateTabVisibility();
    resized();
    syncUiState();
    startTimerHz (timerHz);
}

void ElectryAudioProcessorEditor::setActiveTab (ActiveTab tab)
{
    if (activeTab == tab)
        return;
    activeTab = tab;
    updateTabVisibility();
    resized();
    repaint();
}

void ElectryAudioProcessorEditor::updateTabVisibility()
{
    const bool playVisible = activeTab == ActiveTab::play;
    playTabButton.setToggleState (playVisible, juce::dontSendNotification);
    ampTabButton.setToggleState (! playVisible, juce::dontSendNotification);
    playTabButton.setColour (juce::TextButton::buttonColourId,
                             playVisible ? colours::accentDark : colours::panel);
    ampTabButton.setColour (juce::TextButton::buttonColourId,
                            playVisible ? colours::panel : colours::accentDark);
    playTabButton.setColour (juce::TextButton::textColourOffId,
                             playVisible ? colours::text : colours::dimText);
    ampTabButton.setColour (juce::TextButton::textColourOffId,
                            playVisible ? colours::dimText : colours::text);

    for (auto* c : std::initializer_list<juce::Component*> {
            &fretboardDisplay, &strokeStrip, &dampButton, &articulationStrip,
            &soloLabel, &timingSyncButton, &articulationTimingKnob,
            &guitarStrip, &stratPickupStrip, &telePickupStrip, &doubleModeButton,
            &volumeKnob, &toneNeckKnob, &toneMiddleKnob, &pickPositionKnob,
            &pickKnob, &strumKnob, &releaseNoiseKnob, &playerNoiseKnob })
        c->setVisible (playVisible);
    for (auto& b : soloButtons)
        b->setVisible (playVisible);

    for (auto* c : std::initializer_list<juce::Component*> {
            &micView, &ampEnableButton, &cabinetEnableButton, &ampModelStrip, &ampChannelStrip, &cabinetStrip,
            &ampDryPhaseButton, &cabinetDryPhaseButton,
            &ampGainKnob, &ampBassKnob, &ampMiddleKnob, &ampTrebleKnob,
            &ampPresenceKnob, &ampMasterKnob, &ampMixKnob, &cabinetMixKnob, &outputKnob,
            &micLeftButton, &micLeftPhaseButton, &micLeftTypeBox,
            &micLeftPosKnob, &micLeftDistKnob, &micLeftAngleKnob, &micLeftPanKnob, &micLeftVolKnob,
            &micRightButton, &micRightPhaseButton, &micRightTypeBox,
            &micRightPosKnob, &micRightDistKnob, &micRightAngleKnob, &micRightPanKnob, &micRightVolKnob,
            &roomKnob, &springKnob, &stringMicKnob, &stringMicPhaseButton })
        c->setVisible (! playVisible);
}

ElectryAudioProcessorEditor::~ElectryAudioProcessorEditor()
{
    stopTimer();
    static constexpr std::array<int, 6> openNotes { 40, 45, 50, 55, 59, 64 };
    for (int s = 0; s < ElectryAudioProcessor::stringCount; ++s)
        if (fretboardAutoReleaseTicks[static_cast<std::size_t> (s)] > 0)
        {
            fretboardAutoReleaseTicks[static_cast<std::size_t> (s)] = 0;
            electryProcessor.triggerKeyswitch (openNotes[static_cast<std::size_t> (s)], false);
        }
    setLookAndFeel (nullptr);
}

void ElectryAudioProcessorEditor::attachSlider (ElectryKnob& knob, const char* parameterId, float weight)
{
    knob.setComponentID (parameterId);
    knob.slider.getProperties().set (visualWeightProperty, weight);
    if (auto* p = electryProcessor.parameters.getParameter (parameterId))
    {
        const auto name = p->getName (100);
        knob.slider.setTitle (name);
        knob.slider.setName (name);
        const auto tip = name + ": adjust setting. Double-click to reset to its default.";
        knob.slider.setTooltip (tip);
        knob.slider.setHelpText (tip);
    }
    addAndMakeVisible (knob);
    sliderAttachments.push_back (
        std::make_unique<SliderAttachment> (electryProcessor.parameters, parameterId, knob.slider));
}

void ElectryAudioProcessorEditor::syncUiState()
{
    const auto loadParam = [] (const std::atomic<float>* ptr) noexcept
    {
        return ptr != nullptr ? ptr->load (std::memory_order_relaxed) : 0.0f;
    };

    const int prog = electryProcessor.getCurrentProgram();
    if (factoryProgramSelector.getSelectedItemIndex() != prog)
        factoryProgramSelector.setSelectedItemIndex (prog, juce::dontSendNotification);

    const bool isTele = loadParam (uiParams.guitar) >= 0.5f;
    stratPickupStrip.setEnabledState (! isTele);
    telePickupStrip.setEnabledState (isTele);
    toneMiddleKnob.setEnabled (! isTele);
    if (static_cast<int> (isTele) != lastTeleState)
    {
        lastTeleState = static_cast<int> (isTele);
        toneNeckKnob.setLabelText (isTele ? "TONE" : "TONE NECK");
        const juce::String tip = juce::String (isTele ? "Tone" : "Tone Neck")
            + ": adjust setting. Double-click to reset to its default.";
        toneNeckKnob.slider.setTooltip (tip);
        toneNeckKnob.slider.setHelpText (tip);
    }

    const bool ampOn = loadParam (uiParams.ampEnabled) >= 0.5f;
    const bool cabOn = loadParam (uiParams.cabinetEnabled) >= 0.5f;
    const bool syncOn = loadParam (uiParams.timingSync) >= 0.5f;
    if (static_cast<int> (syncOn) != lastSyncOn)
    {
        lastSyncOn = static_cast<int> (syncOn);
        timingSyncButton.setButtonText (syncOn ? "SYNC ON" : "FREE");
        articulationTimingKnob.slider.updateText();
    }

    ampEnableButton.setButtonText (ampOn ? "AMP ON" : "AMP OFF");
    cabinetEnableButton.setButtonText (cabOn ? "CAB ON" : "CAB OFF");
    ampModelStrip.setEnabledState (ampOn);
    ampChannelStrip.setEnabledState (ampOn);
    cabinetStrip.setEnabledState (cabOn);
    for (auto* k : { &ampGainKnob, &ampBassKnob, &ampMiddleKnob, &ampTrebleKnob,
                     &ampPresenceKnob, &ampMasterKnob, &ampMixKnob })
        k->setEnabled (ampOn);
    cabinetMixKnob.setEnabled (cabOn);
    // At 100 % mix nothing passes the section, so its Ø would do nothing.
    ampDryPhaseButton.setEnabled (ampOn && loadParam (uiParams.ampMix) < 1.0f);
    cabinetDryPhaseButton.setEnabled (cabOn && loadParam (uiParams.cabinetMix) < 1.0f);

    const bool leftOn = cabOn && (loadParam (uiParams.micLeftEnabled) >= 0.5f);
    const bool rightOn = cabOn && (loadParam (uiParams.micRightEnabled) >= 0.5f);

    micLeftButton.setEnabled (cabOn);
    micLeftPhaseButton.setEnabled (leftOn);
    micLeftTypeBox.setEnabled (leftOn);
    for (auto* k : { &micLeftPosKnob, &micLeftDistKnob, &micLeftAngleKnob,
                     &micLeftPanKnob, &micLeftVolKnob })
        k->setEnabled (leftOn);

    micRightButton.setEnabled (cabOn);
    micRightPhaseButton.setEnabled (rightOn);
    micRightTypeBox.setEnabled (rightOn);
    for (auto* k : { &micRightPosKnob, &micRightDistKnob, &micRightAngleKnob,
                     &micRightPanKnob, &micRightVolKnob })
        k->setEnabled (rightOn);

    roomKnob.setEnabled (cabOn);
    springKnob.setEnabled (ampOn || cabOn);
    // At 0 % the microphone is not heard, so its Ø would do nothing.
    stringMicPhaseButton.setEnabled (loadParam (uiParams.stringMicMix) > 0.0f);

    const int cabIdx = juce::roundToInt (loadParam (uiParams.cabinet));
    const bool isDouble = loadParam (uiParams.doubleMode) >= 0.5f;
    micView.updateState (
        cabIdx, cabOn, isDouble,
        { leftOn, rightOn },
        {
            loadParam (uiParams.micLeftPosition),
            loadParam (uiParams.micRightPosition)
        },
        {
            loadParam (uiParams.micLeftDistance),
            loadParam (uiParams.micRightDistance)
        },
        {
            loadParam (uiParams.micLeftAngle),
            loadParam (uiParams.micRightAngle)
        });

    const int strokeIdx = electryProcessor.getCurrentStrokeIndex();
    const int artIdx = electryProcessor.getCurrentArticulationIndex();
    const bool damp = electryProcessor.isDampingActive();
    const bool fingers = electryProcessor.isFingerPluckingActive();
    const auto solo = electryProcessor.getSoloStringMask();

    strokeStrip.setSelectedIndex (fingers ? 3 : strokeIdx);
    dampButton.setToggleState (damp, juce::dontSendNotification);
    articulationStrip.setSelectedIndex (artIdx);
    for (int s = 0; s < ElectryAudioProcessor::stringCount; ++s)
        soloButtons[static_cast<std::size_t> (s)]->setToggleState (
            ((solo >> s) & 1u) != 0, juce::dontSendNotification);

    const int pickupRaw = isTele
        ? juce::roundToInt (loadParam (uiParams.telePickup))
        : juce::roundToInt (loadParam (uiParams.pickupSelector));
    const int ampModelRaw = juce::roundToInt (loadParam (uiParams.ampModel));
    const int chanRaw = juce::roundToInt (loadParam (uiParams.ampChannel));

    fretboardDisplay.setGuitarModel (
        isTele,
        isTele ? (pickupRaw == 0 ? 0 : (pickupRaw == 1 ? 5 : 4)) : pickupRaw,
        true);

    statusDisplay.setStatus (isTele, pickupRaw, ampOn, ampModelRaw, chanRaw, cabOn, cabIdx,
                             electryProcessor.getActiveVoiceCount(),
                             electryProcessor.getSympatheticStringCount(),
                             electryProcessor.isEngineReady(),
                             electryProcessor.getCurrentSampleRateForDisplay(),
                             electryProcessor.getMidiMutePressureForDisplay());

    keyboard.setStateDisplay (strokeIdx, artIdx, damp, fingers, solo,
                              electryProcessor.getActiveMidiNotesLo(),
                              electryProcessor.getActiveMidiNotesHi());
}

void ElectryAudioProcessorEditor::timerCallback()
{
    static constexpr std::array<int, 6> openNotes { 40, 45, 50, 55, 59, 64 };
    for (int s = 0; s < ElectryAudioProcessor::stringCount; ++s)
        if (fretboardAutoReleaseTicks[static_cast<std::size_t> (s)] > 0
            && --fretboardAutoReleaseTicks[static_cast<std::size_t> (s)] == 0)
            electryProcessor.triggerKeyswitch (openNotes[static_cast<std::size_t> (s)], false);
    if (fretboardDisplay.refresh (electryProcessor, 1.0f / static_cast<float> (timerHz)))
        fretboardDisplay.repaint();
    syncUiState();
}

void ElectryAudioProcessorEditor::paint (juce::Graphics& graphics)
{
    graphics.fillAll (colours::background);

    if (activeTab == ActiveTab::play)
    {
        drawPanelBox (graphics, articulationBounds, "PERFORMANCE & SOLOS");
        drawPanelBox (graphics, guitarBounds, "GUITAR & HANDS");
    }
    else
    {
        drawPanelBox (graphics, ampBounds, "AMPLIFIER & CABINET");
        drawPanelBox (graphics, micViewBounds, "STAGE & MICROPHONES");
        drawPanelBox (graphics, roomBounds, "SPRING & ROOM");
        drawPanelBox (graphics, stringMicBounds, "STRING MIC");
        drawPanelBox (graphics, micLeftBounds, "LEFT MICROPHONE");
        drawPanelBox (graphics, micRightBounds, "RIGHT MICROPHONE");
    }

    const int legendY = juce::jmax (56, keyboard.getY() - 22);
    auto legend = juce::Rectangle<int> (16, legendY, getWidth() - 32, 20);
    const auto item = [&] (const char* label, const char* range, juce::Colour c)
    {
        graphics.setColour (c);
        graphics.fillRoundedRectangle (static_cast<float> (legend.getX()),
                                       static_cast<float> (legend.getCentreY() - 2), 8.0f, 4.0f, 1.0f);
        legend.removeFromLeft (12);
        graphics.setColour (c.interpolatedWith (colours::text, 0.3f));
        graphics.setFont (juce::FontOptions (9.5f, juce::Font::bold));
        graphics.drawText (juce::String (label) + " " + range, legend.removeFromLeft (165),
                           juce::Justification::centredLeft);
    };
    item ("SOLO", "C0-F0", colours::soloKeys);
    item ("ARTIC", "C1-F#1 / C2-D2", colours::styleKeys);
    item ("STROKE", "G1-A1 / B1 FNG", colours::pickKeys);
    item ("DAMP", "A#1", colours::gestureKeys);
    graphics.setColour (colours::dimText);
    graphics.setFont (juce::FontOptions (10.0f));
    graphics.drawText ("PLAYABLE  E2-C#6 (40-85, +86-87 BEND/HARM)", legend, juce::Justification::centredRight);
}

void ElectryAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (14, 10);

    // Header
    auto header = area.removeFromTop (38);
    logoLabel.setBounds (header.removeFromLeft (98));
    editionLabel.setBounds (header.removeFromLeft (56));
    header.removeFromLeft (6);
    factoryProgramSelector.setBounds (header.removeFromLeft (180).reduced (0, 5));
    header.removeFromLeft (8);
    aboutButton.setBounds (header.removeFromRight (58).reduced (0, 5));
    header.removeFromRight (5);
    panicButton.setBounds (header.removeFromRight (58).reduced (0, 5));
    header.removeFromRight (6);
    oversamplingSelector.setBounds (header.removeFromRight (60).reduced (0, 5));
    header.removeFromRight (5);
    lookaheadButton.setBounds (header.removeFromRight (88).reduced (0, 5));
    header.removeFromRight (5);
    fingerBendButton.setBounds (header.removeFromRight (96).reduced (0, 5));
    header.removeFromRight (8);
    ampTabButton.setBounds (header.removeFromRight (88).reduced (0, 5));
    header.removeFromRight (4);
    playTabButton.setBounds (header.removeFromRight (60).reduced (0, 5));
    header.removeFromRight (8);
    statusDisplay.setBounds (header.reduced (0, 5));

    area.removeFromTop (8);
    keyboard.setBounds (area.removeFromBottom (130));
    area.removeFromBottom (22); // Dynamic legend strip at keyboard.getY() - 22
    area.removeFromBottom (6);

    auto playArea = area;
    auto ampArea = area;

    // PLAY tab layout
    fretboardDisplay.setBounds (playArea.removeFromTop (164));
    playArea.removeFromTop (10);

    articulationBounds = playArea.removeFromTop (242);
    {
        auto inner = articulationBounds.reduced (10, 6);
        inner.removeFromTop (22);
        auto timingCol = inner.removeFromRight (168);
        inner.removeFromRight (16);
        timingSyncButton.setBounds (timingCol.removeFromTop (28));
        timingCol.removeFromTop (8);
        layoutKnobRow (timingCol, { &articulationTimingKnob }, 0, 88, 128);

        auto topRow = inner.removeFromTop (44);
        dampButton.setBounds (topRow.removeFromRight (84).withTrimmedTop (15));
        topRow.removeFromRight (8);
        strokeStrip.setBounds (topRow);
        inner.removeFromTop (8);
        articulationStrip.setBounds (inner.removeFromTop (96));
        inner.removeFromTop (6);
        soloLabel.setBounds (inner.removeFromTop (14));
        inner.removeFromTop (2);
        auto soloRow = inner.removeFromTop (30);
        const int soloW = (soloRow.getWidth() - 5 * 6) / 6;
        for (int s = 0; s < ElectryAudioProcessor::stringCount; ++s)
            soloButtons[static_cast<std::size_t> (s)]->setBounds (
                soloRow.getX() + s * (soloW + 6), soloRow.getY(), soloW, soloRow.getHeight());
    }

    playArea.removeFromTop (10);
    guitarBounds = playArea;
    {
        auto inner = guitarBounds.reduced (10, 6);
        inner.removeFromTop (22);
        auto stripRow = inner.removeFromTop (44);
        guitarStrip.setBounds (stripRow.removeFromLeft (144));
        stripRow.removeFromLeft (12);
        stratPickupStrip.setBounds (stripRow.removeFromLeft (340));
        stripRow.removeFromLeft (12);
        telePickupStrip.setBounds (stripRow.removeFromLeft (220));
        stripRow.removeFromLeft (12);
        doubleModeButton.setBounds (stripRow.removeFromLeft (112).withTrimmedTop (15));
        inner.removeFromTop (12);
        layoutKnobRow (inner, {
            &volumeKnob, &toneNeckKnob, &toneMiddleKnob, &pickPositionKnob,
            &pickKnob, &strumKnob, &releaseNoiseKnob, &playerNoiseKnob
        }, 12, 82, 114);
    }

    // AMP & MICS tab layout
    ampBounds = ampArea.removeFromTop (228);
    {
        auto inner = ampBounds.reduced (10, 6);
        inner.removeFromTop (22);
        auto leftCol = inner.removeFromLeft (440);
        auto modelRow = leftCol.removeFromTop (44);
        ampEnableButton.setBounds (modelRow.removeFromLeft (92).withTrimmedTop (15));
        modelRow.removeFromLeft (6);
        ampDryPhaseButton.setBounds (modelRow.removeFromLeft (40).withTrimmedTop (15));
        modelRow.removeFromLeft (8);
        ampModelStrip.setBounds (modelRow);
        leftCol.removeFromTop (8);
        ampChannelStrip.setBounds (leftCol.removeFromTop (44));
        leftCol.removeFromTop (8);
        auto cabRow = leftCol.removeFromTop (44);
        cabinetEnableButton.setBounds (cabRow.removeFromLeft (92).withTrimmedTop (15));
        cabRow.removeFromLeft (6);
        cabinetDryPhaseButton.setBounds (cabRow.removeFromLeft (40).withTrimmedTop (15));
        cabRow.removeFromLeft (8);
        cabinetStrip.setBounds (cabRow);

        inner.removeFromLeft (18);
        layoutKnobRow (inner, {
            &ampGainKnob, &ampBassKnob, &ampMiddleKnob, &ampTrebleKnob,
            &ampPresenceKnob, &ampMasterKnob, &ampMixKnob, &cabinetMixKnob, &outputKnob
        }, 8, 64, 98);
    }

    ampArea.removeFromTop (8);
    auto midRow = ampArea.removeFromTop (216);
    roomBounds = midRow.removeFromRight (224);
    midRow.removeFromRight (10);
    stringMicBounds = midRow.removeFromRight (112);
    midRow.removeFromRight (10);
    micViewBounds = midRow;
    {
        auto inner = stringMicBounds.reduced (10, 6);
        inner.removeFromTop (24);
        auto top = inner.removeFromTop (26);
        stringMicPhaseButton.setBounds (top.withSizeKeepingCentre (42, 26));
        inner.removeFromTop (8);
        layoutKnobRow (inner, { &stringMicKnob }, 0, 76, 92);
    }
    {
        auto inner = micViewBounds.reduced (10, 6);
        inner.removeFromTop (24);
        micView.setBounds (inner);
    }
    {
        auto inner = roomBounds.reduced (10, 6);
        inner.removeFromTop (24);
        layoutKnobRow (inner, { &springKnob, &roomKnob }, 10, 82, 100);
    }

    ampArea.removeFromTop (8);
    micLeftBounds = ampArea.removeFromLeft ((ampArea.getWidth() - 10) / 2);
    ampArea.removeFromLeft (10);
    micRightBounds = ampArea;

    const auto layoutMic = [] (juce::Rectangle<int> box, ElectryTextButton& onBtn,
                               ElectryTextButton& phaseBtn, juce::ComboBox& typeBox,
                               ElectryKnob& posK, ElectryKnob& distK, ElectryKnob& angleK,
                               ElectryKnob& panK, ElectryKnob& volK)
    {
        auto inner = box.reduced (10, 6);
        inner.removeFromTop (22);
        auto top = inner.removeFromTop (26);
        onBtn.setBounds (top.removeFromLeft (62));
        top.removeFromLeft (6);
        phaseBtn.setBounds (top.removeFromLeft (42));
        top.removeFromLeft (8);
        typeBox.setBounds (top);
        inner.removeFromTop (8);
        layoutKnobRow (inner, { &posK, &distK, &angleK, &panK, &volK }, 10, 76, 102);
    };
    layoutMic (micLeftBounds, micLeftButton, micLeftPhaseButton, micLeftTypeBox,
               micLeftPosKnob, micLeftDistKnob, micLeftAngleKnob, micLeftPanKnob, micLeftVolKnob);
    layoutMic (micRightBounds, micRightButton, micRightPhaseButton, micRightTypeBox,
               micRightPosKnob, micRightDistKnob, micRightAngleKnob, micRightPanKnob, micRightVolKnob);
}
