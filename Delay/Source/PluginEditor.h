#pragma once

#include "PluginProcessor.h"

class DelayAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit DelayAudioProcessorEditor (DelayAudioProcessor&);
    ~DelayAudioProcessorEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    static constexpr int controlCount = static_cast<int> (DelayAudioProcessor::controlIds.size());
    DelayAudioProcessor& delayProcessor;
    int displayedPreset = -2;
    juce::ComboBox presets;
    juce::TextButton holdButton { "Hold" };
    juce::Label labels[controlCount];
    juce::Slider knobs[controlCount];
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachments[controlCount];
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> holdAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DelayAudioProcessorEditor)
};
