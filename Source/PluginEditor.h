#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"

class ModuleStrip : public juce::Component
{
public:
    using Attachment = juce::SliderParameterAttachment;

    ModuleStrip (HarmonicFxProcessor& p, const juce::String& param, const juce::String& label,
                 int id, bool hasLimit, const juce::String& limitParam)
        : proc(p), moduleId(id)
    {
        title.setText (label, juce::dontSendNotification);
        title.setJustificationType (juce::Justification::centred);
        addAndMakeVisible (title);

        leftBtn.setButtonText ("<"); rightBtn.setButtonText (">");
        leftBtn.onClick  = [this]{ if (onMove) onMove(-1); };
        rightBtn.onClick = [this]{ if (onMove) onMove(+1); };
        addAndMakeVisible (leftBtn); addAndMakeVisible (rightBtn);

        slider.setSliderStyle (juce::Slider::LinearVertical);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        addAndMakeVisible (slider);
        attach = std::make_unique<Attachment> (*p.vts.getParameter(param), slider, nullptr);

        if (hasLimit)
        {
            limitKnob.setSliderStyle (juce::Slider::RotaryVerticalDrag);
            limitKnob.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
            addAndMakeVisible (limitKnob);
            limitAttach = std::make_unique<Attachment> (*p.vts.getParameter(limitParam), limitKnob, nullptr);
        }
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (3);
        title.setBounds (r.removeFromTop (18));
        auto row = r.removeFromTop (20);
        int bw = row.getWidth()/2;
        leftBtn.setBounds  (row.removeFromLeft(bw).reduced(1));
        rightBtn.setBounds (row.reduced(1));
        if (limitKnob.isVisible()) limitKnob.setBounds (r.removeFromBottom(56).reduced(2));
        slider.setBounds (r);
    }

    std::function<void(int)> onMove;

private:
    HarmonicFxProcessor& proc;
    int moduleId;
    juce::Label title;
    juce::TextButton leftBtn, rightBtn;
    juce::Slider slider, limitKnob;
    std::unique_ptr<Attachment> attach, limitAttach;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ModuleStrip)
};

class LevelMeter : public juce::Component, private juce::Timer
{
public:
    LevelMeter (HarmonicFxProcessor& p) : proc(p) { startTimerHz(30); }
    ~LevelMeter() override { stopTimer(); }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (juce::Colour(0xff202020)); g.fillRect (r);
        auto yOf = [&](float v){ float db = 20.f*std::log10(std::max(v,1e-6f));
                                 db = juce::jlimit(-60.f,0.f,db);
                                 return r.getHeight()*(1.f-(db+60.f)/60.f); };
        auto bar = [&](float x,float w,float rms,float pk){
            float yr=yOf(rms), yp=yOf(pk);
            g.setColour (juce::Colour(0xff3fa34d)); g.fillRect(x,yr,w,r.getHeight()-yr);
            g.setColour (juce::Colours::white);     g.fillRect(x,yp,w,2.f);
        };
        float bw = r.getWidth()/2.f - 3.f;
        bar (r.getX()+1.f,      bw, proc.inputRms(),  proc.inputPeak());
        bar (r.getX()+bw+4.f,   bw, proc.outputRms(), proc.outputPeak());
        g.setColour (juce::Colours::lightgrey);
        g.drawText ("MK "+juce::String(proc.makeupDb(),1)+"dB",
                    r.removeFromBottom(14).toNearestInt(), juce::Justification::centred);
    }
    void timerCallback() override { repaint(); }
private:
    HarmonicFxProcessor& proc;
};

class HarmonicFxEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    HarmonicFxEditor(HarmonicFxProcessor& p) : AudioProcessorEditor(p), proc(p)
    {
        order = p.order;
        struct Def { int id; const char* param; const char* name; bool limit; const char* limitParam; };
        const Def defs[5] = {
            {0, "oddEven",  "ODD/EVEN", false, nullptr},
            {1, "rate",     "RATE",     false, nullptr},
            {2, "bit",      "BIT",      false, nullptr},
            {3, "wrapGain", "WRAP",     true,  "wrapLimit"},
            {4, "out",      "OUT",      false, nullptr},
        };
        for (auto& d : defs)
        {
            auto s = std::make_unique<ModuleStrip> (p, d.param, d.name, d.id, d.limit,
                                                    d.limitParam ? juce::String(d.limitParam) : juce::String());
            int id = d.id;
            s->onMove = [this,id](int dir){ moveModule (id, dir); };
            strips[id] = std::move (s);
            addAndMakeVisible (strips[id].get());
        }

        auto setupKnob = [&](juce::Slider& s, juce::Label& l, const juce::String& txt, const juce::String& param){
            s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 56, 16);
            addAndMakeVisible (s);
            l.setText (txt, juce::dontSendNotification);
            l.setJustificationType (juce::Justification::centred);
            addAndMakeVisible (l);
            knobAtt.push_back (std::make_unique<juce::SliderParameterAttachment>(*p.vts.getParameter(param), s, nullptr));
        };
        setupKnob (inGain,  inLbl,   "IN dB",   "inputGain");
        setupKnob (outGain, outLbl,  "OUT dB",  "outputGain");
        setupKnob (ceiling, ceilLbl, "CEIL dB", "ceiling");
        setupKnob (mix,     mixLbl,  "MIX",     "mix");
        autoBtn.setButtonText ("Auto MK");
        addAndMakeVisible (autoBtn);
        autoAtt = std::make_unique<juce::ButtonParameterAttachment>(*p.vts.getParameter("autoMakeup"), autoBtn, nullptr);
        meter = std::make_unique<LevelMeter> (p);
        addAndMakeVisible (meter.get());
        setSize(560, 470);
        startTimerHz(20);
    }

    ~HarmonicFxEditor() override { stopTimer(); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (8);
        auto top = r.removeFromTop (100);
        int kw = top.getWidth()/6;
        auto place = [&](juce::Slider& s, juce::Label& l){
            auto c = top.removeFromLeft(kw).reduced(3);
            l.setBounds (c.removeFromTop(14)); s.setBounds (c);
        };
        place (inGain,inLbl); place (outGain,outLbl); place (ceiling,ceilLbl); place (mix,mixLbl);
        autoBtn.setBounds (top.removeFromLeft(kw).reduced(3));
        meter->setBounds (top.reduced(3));
        layoutStrips();
    }

private:
    void timerCallback() override
    {
        if (order != proc.order) { order = proc.order; layoutStrips(); }
    }
    void moveModule(int id, int dir)
    {
        auto it = std::find (order.begin(), order.end(), id);
        if (it == order.end()) return;
        int i = (int)(it - order.begin()), ni = i + dir;
        if (ni < 0 || ni >= 5) return;
        std::swap (order[i], order[ni]);
        proc.order = order; proc.applyOrder();
        layoutStrips();
    }
    void layoutStrips()
    {
        int top = 112;
        int w = (getWidth() - 16) / 5;
        for (int i=0;i<5;++i)
        {
            auto* s = strips[order[i]].get();
            s->setBounds (8 + i*w, top, w - 4, getHeight() - top - 8);
            s->toFront (false);
        }
    }

    HarmonicFxProcessor& proc;
    std::array<int,5> order{0,1,2,3,4};
    std::array<std::unique_ptr<ModuleStrip>,5> strips;
    juce::Slider inGain, outGain, ceiling, mix;
    juce::Label  inLbl, outLbl, ceilLbl, mixLbl;
    juce::ToggleButton autoBtn;
    std::vector<std::unique_ptr<juce::SliderParameterAttachment>> knobAtt;
    std::unique_ptr<juce::ButtonParameterAttachment> autoAtt;
    std::unique_ptr<LevelMeter> meter;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HarmonicFxEditor)
};