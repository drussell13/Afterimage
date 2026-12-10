#pragma once

#include "PluginProcessor.h"

class AfterimageAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit AfterimageAudioProcessorEditor (AfterimageAudioProcessor&);
    ~AfterimageAudioProcessorEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class PedalLookAndFeel final : public juce::LookAndFeel_V4
    {
    public:
        PedalLookAndFeel();
        void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    };

    void timerCallback() override;

    static constexpr int controlCount = static_cast<int> (AfterimageAudioProcessor::controlIds.size());
    PedalLookAndFeel pedalLook;
    juce::Image faceplate;
    AfterimageAudioProcessor& afterimageProcessor;
    int displayedPreset = -2;
    juce::ComboBox presets;
    juce::Label echoTempo;
    juce::Label labels[controlCount];
    juce::Slider knobs[controlCount];
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachments[controlCount];

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AfterimageAudioProcessorEditor)
};
