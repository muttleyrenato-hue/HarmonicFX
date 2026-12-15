#include "PluginProcessor.h"
#include "PluginEditor.h"

HarmonicFXAudioProcessor::HarmonicFXAudioProcessor()
    : AudioProcessor (BusesProperties()
          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      vts (*this, nullptr, "PARAMS", createLayout())
{
}

juce::AudioProcessorValueTreeState::ParameterLayout HarmonicFXAudioProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add (std::make_unique<juce::AudioParameterFloat>("oddEven",  "Odd/Even", juce::NormalisableRange<float>(-1.f, 1.f, 0.001f), 0.f));
    layout.add (std::make_unique<juce::AudioParameterFloat>("rate",     "Rate",     juce::NormalisableRange<float>( 0.f, 1.f, 0.001f), 0.f));
    layout.add (std::make_unique<juce::AudioParameterFloat>("bit",      "Bit",      juce::NormalisableRange<float>( 0.f, 11.f, 1.f),   0.f));
    layout.add (std::make_unique<juce::AudioParameterFloat>("wrapGain", "Wrap Gain",juce::NormalisableRange<float>( 0.f, 1.f, 0.001f), 0.f));
    layout.add (std::make_unique<juce::AudioParameterFloat>("wrapLimit","Wrap Limit",juce::NormalisableRange<float>(0.f, 1.f, 0.001f), 0.f));
    layout.add (std::make_unique<juce::AudioParameterFloat>("out",      "Out",      juce::NormalisableRange<float>( 0.f, 1.f, 0.001f), 0.f));
    layout.add (std::make_unique<juce::AudioParameterFloat>("inputGain", "Input Gain",  juce::NormalisableRange<float>(-24.f, 24.f, 0.1f),  0.f));
    layout.add (std::make_unique<juce::AudioParameterFloat>("outputGain","Output Gain", juce::NormalisableRange<float>(-60.f, 12.f, 0.1f), -6.f));
    layout.add (std::make_unique<juce::AudioParameterFloat>("ceiling",   "Ceiling",     juce::NormalisableRange<float>( -6.f,  0.f, 0.1f), -1.f));
    layout.add (std::make_unique<juce::AudioParameterFloat>("mix",       "Mix",         juce::NormalisableRange<float>(  0.f,  1.f, 0.001f), 1.f));
    layout.add (std::make_unique<juce::AudioParameterBool> ("autoMakeup","Auto Makeup", false));
    return layout;
}

void HarmonicFXAudioProcessor::prepareToPlay (double sampleRate, int)
{
    chain.prepare (sampleRate);
    setLatencySamples (chain.latency());
}

bool HarmonicFXAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainOutputChannelSet() != layouts.getMainInputChannelSet()) return false;
    auto set = layouts.getMainOutputChannelSet();
    return set == juce::AudioChannelSet::mono() || set == juce::AudioChannelSet::stereo();
}

void HarmonicFXAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    chain.setOddEven        (*vts.getRawParameterValue("oddEven"));
    chain.setRateReduction  (*vts.getRawParameterValue("rate"));
    chain.setBitStep ((int)std::round (*vts.getRawParameterValue("bit")));
    chain.setWrapGain       (*vts.getRawParameterValue("wrapGain"));
    chain.setWrapLimit      (*vts.getRawParameterValue("wrapLimit"));
    chain.setOutAmount      (*vts.getRawParameterValue("out"));
    chain.setInputGainDb    (*vts.getRawParameterValue("inputGain"));
    chain.setOutputGainDb   (*vts.getRawParameterValue("outputGain"));
    chain.setCeilingDb      (*vts.getRawParameterValue("ceiling"));
    chain.setMix            (*vts.getRawParameterValue("mix"));
    chain.setAutoMakeup     (*vts.getRawParameterValue("autoMakeup") > 0.5f);

    int n = buffer.getNumSamples();
    if (buffer.getNumChannels() >= 2)
        chain.processStereo (buffer.getWritePointer(0), buffer.getWritePointer(1), n);
    else if (buffer.getNumChannels() == 1)
        chain.processMono (buffer.getWritePointer(0), n);
}

juce::AudioProcessorEditor* HarmonicFXAudioProcessor::createEditor() { return new HarmonicFXAudioProcessorEditor (*this); }

void HarmonicFXAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto tree = vts.copyState();
    juce::String os; for (int i=0;i<5;++i) os << order[i] << ",";
    tree.setProperty ("order", os, nullptr);
    juce::MemoryOutputStream stream (destData, false);
    tree.writeToStream (stream);
}

void HarmonicFXAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto tree = juce::ValueTree::readFromData (data, sizeInBytes);
    if (tree.isValid())
    {
        vts.replaceState (tree);
        juce::StringArray toks; toks.addTokens (tree.getProperty("order","0,1,2,3,4").toString(), ",", "");
        for (int i=0;i<5 && i<toks.size();++i) order[i] = toks[i].getIntValue();
        applyOrder();
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new HarmonicFXAudioProcessor(); }