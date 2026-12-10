#pragma once

#include <JuceHeader.h>
#include <array>

class DelayAudioProcessor : public juce::AudioProcessor
{
public:
    DelayAudioProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override;

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    static constexpr auto delayId = "delayMs";
    static constexpr auto feedbackId = "feedback";
    static constexpr auto mixId = "mix";
    static constexpr auto toneId = "tone";
    static constexpr auto driftId = "drift";
    static constexpr auto spaceId = "space";
    static constexpr auto bloomId = "bloom";
    static constexpr auto holdId = "hold";
    static constexpr std::array controlIds { delayId, feedbackId, mixId, toneId, driftId, spaceId, bloomId };

    juce::StringArray getFactoryPresetNames() const;
    void applyFactoryPreset (int index);
    int findMatchingFactoryPreset() const;

    juce::AudioProcessorValueTreeState parameters;

private:
    struct SmoothedParameter
    {
        const std::atomic<float>* value;
        juce::SmoothedValue<float> ramp;

        float get() const noexcept { return value->load (std::memory_order_relaxed); }
    };

    float getDelayInSamples() const noexcept;
    float readDelay (const float* history, int length, float delay) const noexcept;
    void updateTargets();

    const juce::ValueTree defaultState = parameters.copyState();
    SmoothedParameter delay { parameters.getRawParameterValue (delayId), {} };
    SmoothedParameter feedback { parameters.getRawParameterValue (feedbackId), {} };
    SmoothedParameter mix { parameters.getRawParameterValue (mixId), {} };
    SmoothedParameter tone { parameters.getRawParameterValue (toneId), {} };
    SmoothedParameter drift { parameters.getRawParameterValue (driftId), {} };
    SmoothedParameter space { parameters.getRawParameterValue (spaceId), {} };
    SmoothedParameter bloom { parameters.getRawParameterValue (bloomId), {} };
    SmoothedParameter hold { parameters.getRawParameterValue (holdId), {} };

    struct ChannelState
    {
        float lowPass = 0.0f;
        float fastEnvelope = 0.0f;
        float slowEnvelope = 0.0f;
    };

    juce::AudioBuffer<float> delayBuffer;
    juce::Reverb reverb;
    std::array<ChannelState, 2> channelStates {};
    int writePosition = 0;
    double samplesPerMillisecond = 0.0;
    float phase = 0.0f;
    float phaseIncrement = 0.0f;
    float toneCoefficient = 0.0f;
    float fastAttack = 0.0f;
    float slowAttack = 0.0f;
    float envelopeRelease = 0.0f;
    float heldDelay = 1.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DelayAudioProcessor)
};
