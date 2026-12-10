#include "PluginEditor.h"

namespace
{
const auto chassis = juce::Colour (0xff211e27);
const auto panel = juce::Colour (0xff302b38);
const auto text = juce::Colour (0xfff1e9f1);
const auto accent = juce::Colour (0xffdeb7e3);
}

DelayAudioProcessorEditor::DelayAudioProcessorEditor (DelayAudioProcessor& processor)
    : AudioProcessorEditor (&processor), delayProcessor (processor)
{
    setOpaque (true);

    presets.setTitle ("Factory presets");
    presets.setTextWhenNothingSelected ("Custom");
    presets.setColour (juce::ComboBox::backgroundColourId, panel);
    presets.setColour (juce::ComboBox::textColourId, text);
    presets.addItemList (processor.getFactoryPresetNames(), 1);
    presets.onChange = [this] { delayProcessor.applyFactoryPreset (presets.getSelectedId() - 1); };
    addAndMakeVisible (presets);

    for (int index = 0; index < controlCount; ++index)
    {
        auto& knob = knobs[index];
        auto& label = labels[index];
        const auto* id = DelayAudioProcessor::controlIds[static_cast<size_t> (index)];
        auto* parameter = processor.parameters.getParameter (id);
        const auto name = parameter->getName (32);

        label.setText (name, juce::dontSendNotification);
        label.setJustificationType (juce::Justification::centred);
        label.setColour (juce::Label::textColourId, text);
        addAndMakeVisible (label);

        knob.setTitle (name);
        knob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        knob.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 76, 22);
        knob.setColour (juce::Slider::rotarySliderFillColourId, accent);
        knob.setColour (juce::Slider::rotarySliderOutlineColourId, chassis);
        knob.setColour (juce::Slider::textBoxTextColourId, text);
        knob.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        addAndMakeVisible (knob);

        attachments[index] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
            processor.parameters, id, knob);

        // SliderAttachment formats through the parameter's getText method.
        knob.setTextValueSuffix (" " + parameter->getLabel());
    }

    holdButton.setClickingTogglesState (true);
    holdButton.setColour (juce::TextButton::buttonColourId, chassis);
    holdButton.setColour (juce::TextButton::buttonOnColourId, accent);
    holdButton.setColour (juce::TextButton::textColourOffId, text);
    holdButton.setColour (juce::TextButton::textColourOnId, chassis);
    addAndMakeVisible (holdButton);
    holdAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        processor.parameters, DelayAudioProcessor::holdId, holdButton);

    timerCallback();
    startTimerHz (12);
    setSize (440, 344);
}

DelayAudioProcessorEditor::~DelayAudioProcessorEditor()
{
    stopTimer();
}

void DelayAudioProcessorEditor::timerCallback()
{
    if (presets.isPopupActive())
        return;

    const auto matchingPreset = delayProcessor.findMatchingFactoryPreset();
    if (matchingPreset != displayedPreset)
    {
        displayedPreset = matchingPreset;
        presets.setSelectedId (matchingPreset + 1, juce::dontSendNotification);
    }
}

void DelayAudioProcessorEditor::paint (juce::Graphics& graphics)
{
    graphics.fillAll (chassis);
    graphics.setColour (panel);
    graphics.fillRoundedRectangle (getLocalBounds().toFloat().reduced (12.0f).withTrimmedTop (50.0f), 12.0f);

    graphics.setColour (text);
    graphics.setFont (juce::FontOptions (24.0f, juce::Font::bold));
    graphics.drawText (JucePlugin_Name, 24, 12, 170, 40, juce::Justification::centredLeft);
}

void DelayAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (24, 16);
    auto header = area.removeFromTop (32);
    presets.setBounds (header.removeFromRight (180));
    area.removeFromTop (24);
    const auto columnWidth = area.getWidth() / 4;
    const auto rowHeight = area.getHeight() / 2;

    for (int index = 0; index < controlCount; ++index)
    {
        auto cell = juce::Rectangle<int> (columnWidth, rowHeight)
                        .withPosition (area.getX() + columnWidth * (index % 4),
                                       area.getY() + rowHeight * (index / 4))
                        .reduced (8, 6);
        labels[index].setBounds (cell.removeFromTop (22));
        knobs[index].setBounds (cell);
    }

    holdButton.setBounds (juce::Rectangle<int> (columnWidth, rowHeight)
                              .withPosition (area.getX() + columnWidth * 3, area.getY() + rowHeight)
                              .withSizeKeepingCentre (74, 40));
}
