#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"

#include <array>
#include <functional>
#include <memory>
#include <vector>

class HarmonicFXModuleStrip : public juce::Component
{
public:
    HarmonicFXModuleStrip (HarmonicFXAudioProcessor& processor, juce::LookAndFeel& lookAndFeel,
                           const juce::String& parameter, const juce::String& title,
                           int moduleId, const juce::String& secondaryParameter = {});
    void resized() override;

    std::function<void(int)> onMove;

private:
    juce::Label titleLabel;
    juce::TextButton leftButton { "<" }, rightButton { ">" };
    juce::Slider mainSlider, secondarySlider;
    std::unique_ptr<juce::SliderParameterAttachment> mainAttachment, secondaryAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HarmonicFXModuleStrip)
};

class HarmonicFXAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                              private juce::Timer
{
public:
    explicit HarmonicFXAudioProcessorEditor (HarmonicFXAudioProcessor&);
    ~HarmonicFXAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class HardwareLookAndFeel;
    class HardwareToggleButton;
    class LevelMeter;

    void timerCallback() override;
    void moveModule (int moduleId, int direction);
    void layoutModules();

    HarmonicFXAudioProcessor& processor;
    std::unique_ptr<HardwareLookAndFeel> lookAndFeel;

    std::array<int, 5> order { 0, 1, 2, 3, 4 };
    std::array<std::unique_ptr<HarmonicFXModuleStrip>, 5> modules;
    std::array<juce::Slider, 4> globalSliders;
    std::array<juce::Label, 4> globalLabels;
    std::vector<std::unique_ptr<juce::SliderParameterAttachment>> globalAttachments;
    std::unique_ptr<HardwareToggleButton> autoMakeupButton;
    std::unique_ptr<juce::ButtonParameterAttachment> autoMakeupAttachment;
    std::unique_ptr<LevelMeter> meter;
    juce::Image panelTexture, moduleTexture;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HarmonicFXAudioProcessorEditor)
};
