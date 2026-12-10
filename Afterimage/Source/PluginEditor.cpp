#include "PluginEditor.h"
#include <BinaryData.h>

namespace
{
const auto chassis = juce::Colour (0xff211e27);
const auto panel = juce::Colour (0xff322935);
const auto text = juce::Colour (0xfffff3e9);
const auto accent = juce::Colour (0xffdeaecb);
const auto ink = juce::Colour (0xff241b25);

juce::Point<float> radialPoint (juce::Point<float> centre, float radius, float angle)
{
    return centre + juce::Point<float> (std::sin (angle), -std::cos (angle)) * radius;
}

void shadedDisc (juce::Graphics& g, juce::Rectangle<float> bounds, juce::Colour top, juce::Colour bottom)
{
    g.setGradientFill (juce::ColourGradient (top, bounds.getTopLeft(), bottom, bounds.getBottomLeft(), false));
    g.fillEllipse (bounds);
}
}

AfterimageAudioProcessorEditor::PedalLookAndFeel::PedalLookAndFeel()
{
    setColour (juce::PopupMenu::backgroundColourId, panel);
    setColour (juce::PopupMenu::textColourId, text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, accent);
    setColour (juce::PopupMenu::highlightedTextColourId, ink);
}

void AfterimageAudioProcessorEditor::PedalLookAndFeel::drawRotarySlider (
    juce::Graphics& g, int x, int y, int width, int height, float position,
    float startAngle, float endAngle, juce::Slider& slider)
{
    const auto centre = juce::Rectangle<float> (static_cast<float> (x), static_cast<float> (y),
                                               static_cast<float> (width), static_cast<float> (height)).getCentre();
    const auto radius = 0.44f * static_cast<float> (juce::jmin (width, height));
    const auto ring = juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (centre);
    const auto angle = juce::jmap (position, startAngle, endAngle);

    g.setColour (juce::Colours::black.withAlpha (0.46f));
    g.fillEllipse (ring.expanded (3.0f).translated (0.0f, 4.0f));
    shadedDisc (g, ring, juce::Colour (0xff4b3a49), ink);

    juce::Path arc;
    arc.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, startAngle, endAngle, true);
    g.setColour (slider.hasKeyboardFocus (true) ? text : accent);
    g.strokePath (arc, juce::PathStrokeType (1.5f));
    for (int tick = 0; tick <= 10; ++tick)
    {
        const auto tickAngle = juce::jmap (static_cast<float> (tick) / 10.0f, startAngle, endAngle);
        g.drawLine ({ radialPoint (centre, radius, tickAngle),
                      radialPoint (centre, radius + (tick % 5 == 0 ? 7.0f : 4.0f), tickAngle) },
                    1.4f);
    }

    const auto cap = ring.reduced (7.0f);
    shadedDisc (g, cap.translated (0.0f, 2.0f), juce::Colour (0xff9e8e80), ink);
    shadedDisc (g, cap, juce::Colour (0xfffff7e8), juce::Colour (0xffb8a99a));

    juce::Path grip;
    for (int point = 0; point < 96; ++point)
    {
        const auto phase = juce::MathConstants<float>::twoPi * static_cast<float> (point) / 96.0f;
        const auto gripRadius = cap.getWidth() * 0.5f - 3.5f + 1.6f * std::cos (8.0f * phase);
        const auto edge = radialPoint (centre, gripRadius, phase + angle);
        if (point == 0)
            grip.startNewSubPath (edge);
        else
            grip.lineTo (edge);
    }
    grip.closeSubPath();

    g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff9f0e0), cap.getTopLeft(),
                                             juce::Colour (0xffd1c1b0), cap.getBottomLeft(), false));
    g.fillPath (grip);
    g.setColour (juce::Colour (0xff8a786c));
    g.strokePath (grip, juce::PathStrokeType (0.8f));

    const auto markerStart = radialPoint (centre, radius * 0.27f, angle);
    const auto markerEnd = radialPoint (centre, radius * 0.61f, angle);
    g.setColour (ink);
    g.drawLine ({ markerStart, markerEnd }, 3.6f);
    g.fillEllipse (juce::Rectangle<float> (3.6f, 3.6f).withCentre (markerEnd));
    g.fillEllipse (juce::Rectangle<float> (3.6f, 3.6f).withCentre (markerStart));
}

AfterimageAudioProcessorEditor::AfterimageAudioProcessorEditor (AfterimageAudioProcessor& processor)
    : AudioProcessorEditor (&processor),
      faceplate (juce::ImageCache::getFromMemory (BinaryData::faceplate_jpeg, BinaryData::faceplate_jpegSize)),
      afterimageProcessor (processor)
{
    setOpaque (true);
    setLookAndFeel (&pedalLook);

    presets.setTitle ("Factory presets");
    presets.setTextWhenNothingSelected ("Custom");
    presets.setColour (juce::ComboBox::backgroundColourId, panel.withAlpha (0.35f));
    presets.setColour (juce::ComboBox::outlineColourId, juce::Colours::transparentBlack);
    presets.setColour (juce::ComboBox::textColourId, text);
    presets.setColour (juce::ComboBox::arrowColourId, accent);
    const auto factoryPresets = AfterimageAudioProcessor::getFactoryPresets();
    juce::StringArray folders;
    for (const auto& preset : factoryPresets)
        folders.addIfNotAlreadyThere (preset.folder);

    for (const auto& folder : folders)
    {
        juce::PopupMenu submenu;
        for (size_t index = 0; index < factoryPresets.size(); ++index)
            if (folder == factoryPresets[index].folder)
                submenu.addItem (static_cast<int> (index) + 1, factoryPresets[index].name);

        presets.getRootMenu()->addSubMenu (folder, submenu);
    }
    presets.onChange = [this] { afterimageProcessor.applyFactoryPreset (presets.getSelectedId() - 1); };
    addAndMakeVisible (presets);

    for (int index = 0; index < controlCount; ++index)
    {
        auto& knob = knobs[index];
        auto& label = labels[index];
        const auto* id = AfterimageAudioProcessor::controlIds[static_cast<size_t> (index)];
        auto* parameter = processor.parameters.getParameter (id);
        const auto name = parameter->getName (32);

        label.setText (name, juce::dontSendNotification);
        label.setJustificationType (juce::Justification::centred);
        label.setFont (juce::FontOptions (18.0f, juce::Font::bold));
        label.setColour (juce::Label::textColourId, text);
        addAndMakeVisible (label);

        knob.setTitle (name);
        knob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        knob.setRotaryParameters (juce::MathConstants<float>::pi * 1.23f,
                                  juce::MathConstants<float>::pi * 2.77f, true);
        knob.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 100, 25);
        knob.setColour (juce::Slider::textBoxTextColourId, text);
        knob.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        knob.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        addAndMakeVisible (knob);

        attachments[index] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
            processor.parameters, id, knob);

        // SliderAttachment formats through the parameter's getText method.
        knob.setTextValueSuffix (" " + parameter->getLabel());
    }

    echoTempo.setTitle ("Echo time and tempo");
    echoTempo.setColour (juce::Label::textColourId, accent);
    echoTempo.setFont (juce::FontOptions (15.0f));
    echoTempo.setJustificationType (juce::Justification::centredLeft);
    echoTempo.setBorderSize ({ 0, 0, 0, 0 });
    addAndMakeVisible (echoTempo);

    auto& delayKnob = knobs[0];
    delayKnob.onValueChange = [this, &delayKnob]
    {
        const auto milliseconds = delayKnob.getValue();
        const auto bpm = 60000.0 / milliseconds;
        echoTempo.setText ("Echo  " + juce::String (milliseconds, 0) + " ms  /  "
                              + juce::String (bpm, 1) + " BPM",
                          juce::dontSendNotification);
    };
    delayKnob.onValueChange();

    timerCallback();
    startTimerHz (12);
    setSize (650, 556);
}

AfterimageAudioProcessorEditor::~AfterimageAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void AfterimageAudioProcessorEditor::timerCallback()
{
    if (presets.isPopupActive())
        return;

    const auto matchingPreset = afterimageProcessor.findMatchingFactoryPreset();
    if (matchingPreset != displayedPreset)
    {
        displayedPreset = matchingPreset;
        presets.setSelectedId (matchingPreset + 1, juce::dontSendNotification);
    }
}

void AfterimageAudioProcessorEditor::paint (juce::Graphics& graphics)
{
    graphics.fillAll (chassis);
    if (faceplate.isValid())
        graphics.drawImage (faceplate, getLocalBounds().toFloat(), juce::RectanglePlacement::stretchToFit);

    graphics.setColour (ink.withAlpha (0.80f));
    for (int index = 0; index < controlCount; ++index)
    {
        graphics.fillRoundedRectangle (labels[index].getBounds().toFloat(), 8.0f);
        const auto knobBounds = knobs[index].getBounds().toFloat();
        const auto readout = knobBounds.withTrimmedTop (knobBounds.getHeight() - 25.0f);
        graphics.fillRoundedRectangle (readout.withSizeKeepingCentre (100.0f, 25.0f), 8.0f);
    }

    graphics.setColour (text);
    graphics.setFont (juce::FontOptions ("Segoe UI", 30.0f, juce::Font::bold).withKerningFactor (0.12f));
    graphics.drawText (juce::String (JucePlugin_Name).toUpperCase(), 38, 20, 288, 42,
                       juce::Justification::centredLeft);
}

void AfterimageAudioProcessorEditor::resized()
{
    presets.setBounds (352, 30, 255, 42);
    echoTempo.setBounds (38, 60, 288, 21);

    for (int index = 0; index < controlCount; ++index)
    {
        const auto centreX = 110 + (index % 4) * 143;
        const auto y = 125 + (index / 4) * 187;
        labels[index].setBounds (centreX - 59, y, 118, 27);
        knobs[index].setBounds (centreX - 60, y + 31, 120, 139);
    }
}
