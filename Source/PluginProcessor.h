#pragma once
#include <JuceHeader.h>
#include "HarmonicChain.h"

class HarmonicFXAudioProcessor : public juce::AudioProcessor
{
public:
    HarmonicFXAudioProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "HarmonicFX"; }
    bool acceptsMidi()  const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState vts;
    std::array<int,5> order{0,1,2,3,4};
    void applyOrder(){ chain.setOrder(order); }
    float inputPeak()  const { return chain.inputPeak(); }
    float outputPeak() const { return chain.outputPeak(); }
    float inputRms()   const { return chain.inputRms(); }
    float outputRms()  const { return chain.outputRms(); }
    float makeupDb()   const { return chain.makeupDb(); }

private:
    juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    hfx::HarmonicChain chain;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HarmonicFXAudioProcessor)
};