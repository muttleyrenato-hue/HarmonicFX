#include "PluginEditor.h"

#include "ba 55/Art.h"
#include "ba 55/Toggle.h"
#include "BinaryData.h"

#include <algorithm>
#include <cmath>
#include <functional>

namespace
{
const juce::Colour panelBlack (0xff141619);
const juce::Colour panelRaised (0xff202327);
const juce::Colour silk (0xffe9e6df);
const juce::Colour accent (0xff40d9df);
constexpr float knobSweep = juce::MathConstants<float>::pi * 0.8f;

const juce::Typeface::Ptr& michromaTypeface()
{
    static const auto typeface = juce::Typeface::createSystemTypefaceFor (
        BinaryData::MichromaRegular_ttf, BinaryData::MichromaRegular_ttfSize);
    return typeface;
}

const juce::Typeface::Ptr& firaTypeface()
{
    static const auto typeface = juce::Typeface::createSystemTypefaceFor (
        BinaryData::FiraSansSemiBold_ttf, BinaryData::FiraSansSemiBold_ttfSize);
    return typeface;
}

const juce::Typeface::Ptr& monotonTypeface()
{
    static const auto typeface = juce::Typeface::createSystemTypefaceFor (
        BinaryData::MonotonRegular_ttf, BinaryData::MonotonRegular_ttfSize);
    return typeface;
}

juce::Font printFont (float height)
{
    return juce::Font (juce::FontOptions (michromaTypeface()).withHeight (height));
}

juce::Font smallFont (float height)
{
    return juce::Font (juce::FontOptions (firaTypeface()).withHeight (height));
}

juce::Font displayFont (float height)
{
    return juce::Font (juce::FontOptions (monotonTypeface()).withHeight (height));
}

void configureRotarySlider (juce::Slider& slider, juce::LookAndFeel& lookAndFeel,
                            const juce::String& componentId)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 58, 16);
    slider.setComponentID (componentId);
    slider.setLookAndFeel (&lookAndFeel);
    slider.setColour (juce::Slider::textBoxTextColourId, silk);
    slider.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colour (0xff101113));
    slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colour (0xff414449));
}
}

class HarmonicFXAudioProcessorEditor::HardwareLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    HardwareLookAndFeel()
    {
        setColour (juce::TextButton::buttonColourId, juce::Colour (0xff292c30));
        setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff34383d));
        setColour (juce::TextButton::textColourOffId, silk);
        setColour (juce::TextButton::textColourOnId, accent);
        setColour (juce::Slider::textBoxTextColourId, silk);
        setColour (juce::Slider::textBoxBackgroundColourId, juce::Colour (0xff101113));
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colour (0xff414449));
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                           float sliderPos, float, float, juce::Slider& slider) override
    {
        auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height);
        const float d = juce::jlimit (28.0f, 50.0f, juce::jmin (bounds.getWidth(), bounds.getHeight()) - 31.0f);
        const auto centre = bounds.getCentre();
        const auto variant = (juce::uint32) slider.getComponentID().hashCode();
        const auto images = fb_art::knob (d, centre, variant, 1.5f);
        const float imageSize = images.size;
        const juce::Rectangle<float> imageBounds (centre.x - imageSize * 0.5f,
                                                   centre.y - imageSize * 0.5f,
                                                   imageSize, imageSize);

        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.drawImage (images.body, imageBounds);

        const float angle = -knobSweep + sliderPos * knobSweep * 2.0f;
        const float radius = d * 0.31f;
        juce::Path pointer;
        pointer.startNewSubPath (centre.x, centre.y);
        pointer.lineTo (centre.x + std::sin (angle) * radius,
                        centre.y - std::cos (angle) * radius);
        g.setColour (juce::Colour (0x90000000));
        g.strokePath (pointer, juce::PathStrokeType (3.2f,
            juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (silk);
        g.strokePath (pointer, juce::PathStrokeType (1.7f,
            juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.drawImage (images.gloss, imageBounds);
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& button,
                               const juce::Colour& backgroundColour, bool isMouseOverButton,
                               bool isButtonDown) override
    {
        auto bounds = button.getLocalBounds().toFloat().reduced (1.0f);
        auto colour = backgroundColour;
        if (isMouseOverButton)
            colour = colour.brighter (0.12f);
        if (isButtonDown)
            colour = colour.darker (0.16f);

        g.setColour (juce::Colour (0x90000000));
        g.fillRoundedRectangle (bounds.translated (0.0f, 1.0f), 4.0f);
        g.setColour (colour);
        g.fillRoundedRectangle (bounds, 4.0f);
        g.setColour (isMouseOverButton ? accent.withAlpha (0.65f) : juce::Colour (0xff50545a));
        g.drawRoundedRectangle (bounds, 4.0f, 0.8f);
    }
};

class HarmonicFXAudioProcessorEditor::HardwareToggleButton final : public juce::ToggleButton
{
public:
    HardwareToggleButton()
    {
        setClickingTogglesState (true);
        setTooltip ("Enable automatic output makeup gain");
        images[0] = tg::renderToggle (1.5f, 0, 2, 0x55, panelBlack);
        images[1] = tg::renderToggle (1.5f, 1, 2, 0x55, panelBlack);
    }

    void paintButton (juce::Graphics& g, bool isMouseOverButton, bool isButtonDown) override
    {
        const auto bounds = getLocalBounds();
        const auto& image = images[getToggleState() ? 1 : 0];
        g.drawImageWithin (image, bounds.getX() + 2, bounds.getY() + 1,
                           juce::jmin (58, bounds.getWidth() / 2), bounds.getHeight() - 24,
                           juce::RectanglePlacement::centred);
        g.setColour (isMouseOverButton ? juce::Colours::white : silk);
        g.setFont (smallFont (10.0f));
        g.drawFittedText ("AUTO\nMAKEUP", bounds.withTrimmedLeft (bounds.getWidth() / 2 - 3)
                                             .withTrimmedBottom (18),
                          juce::Justification::centred, 2);
        fb_art::led (g, { (float) bounds.getCentreX(), (float) bounds.getBottom() - 8.0f },
                     3.2f, getToggleState() ? 1.0f : 0.0f, accent);
        if (isButtonDown)
        {
            g.setColour (juce::Colour (0x20ffffff));
            g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (1.0f), 5.0f);
        }
    }

private:
    std::array<juce::Image, 2> images;
};

class HarmonicFXAudioProcessorEditor::LevelMeter final : public juce::Component,
                                                          private juce::Timer
{
public:
    explicit LevelMeter (HarmonicFXAudioProcessor& owner) : processor (owner)
    {
        startTimerHz (30);
    }

    ~LevelMeter() override
    {
        stopTimer();
    }

    void paint (juce::Graphics& g) override
    {
        auto bounds = getLocalBounds().toFloat();
        g.setColour (juce::Colour (0xff101113));
        g.fillRoundedRectangle (bounds, 5.0f);
        g.setColour (juce::Colour (0xff414449));
        g.drawRoundedRectangle (bounds, 5.0f, 0.8f);

        const float labelWidth = 28.0f;
        const float barHeight = juce::jmax (8.0f, (bounds.getHeight() - 12.0f) * 0.34f);
        auto drawBar = [&] (float y, const juce::String& label, float rms, float peak)
        {
            g.setFont (smallFont (9.0f));
            g.setColour (silk.withAlpha (0.78f));
            g.drawText (label, (int) bounds.getX() + 5, (int) y, (int) labelWidth, (int) barHeight,
                        juce::Justification::centredLeft);

            auto track = juce::Rectangle<float> (bounds.getX() + labelWidth + 6.0f, y + 2.0f,
                bounds.getWidth() - labelWidth - 14.0f, barHeight - 4.0f);
            g.setColour (juce::Colour (0xff292c30));
            g.fillRoundedRectangle (track, 2.0f);
            const float rmsWidth = track.getWidth() * juce::jlimit (0.0f, 1.0f, rms);
            g.setColour (accent.withAlpha (0.88f));
            g.fillRoundedRectangle (track.withWidth (rmsWidth), 2.0f);
            const float peakX = track.getX() + track.getWidth() * juce::jlimit (0.0f, 1.0f, peak);
            g.setColour (juce::Colours::white.withAlpha (0.85f));
            g.drawLine (peakX, track.getY() - 1.0f, peakX, track.getBottom() + 1.0f, 1.0f);
        };

        const float top = bounds.getY() + 5.0f;
        drawBar (top, "IN", processor.inputRms(), processor.inputPeak());
        drawBar (top + barHeight + 2.0f, "OUT", processor.outputRms(), processor.outputPeak());
        g.setFont (smallFont (9.0f));
        g.setColour (silk.withAlpha (0.72f));
        g.drawText ("MAKEUP " + juce::String (processor.makeupDb(), 1) + " dB",
                    bounds.removeFromBottom (12.0f).toNearestInt(), juce::Justification::centred);
    }

private:
    void timerCallback() override
    {
        repaint();
    }

    HarmonicFXAudioProcessor& processor;
};

HarmonicFXModuleStrip::HarmonicFXModuleStrip (HarmonicFXAudioProcessor& processor,
                                               juce::LookAndFeel& lookAndFeel,
                                               const juce::String& parameter,
                                               const juce::String& title,
                                               int moduleId,
                                               const juce::String& secondaryParameter)
{
    titleLabel.setText (title, juce::dontSendNotification);
    titleLabel.setJustificationType (juce::Justification::centred);
    titleLabel.setFont (printFont (10.0f));
    titleLabel.setColour (juce::Label::textColourId, silk);
    addAndMakeVisible (titleLabel);

    leftButton.setTooltip ("Move this stage earlier in the chain");
    rightButton.setTooltip ("Move this stage later in the chain");
    leftButton.setLookAndFeel (&lookAndFeel);
    rightButton.setLookAndFeel (&lookAndFeel);
    leftButton.onClick = [this] { if (onMove) onMove (-1); };
    rightButton.onClick = [this] { if (onMove) onMove (1); };
    addAndMakeVisible (leftButton);
    addAndMakeVisible (rightButton);

    configureRotarySlider (mainSlider, lookAndFeel, "module-" + juce::String (moduleId));
    addAndMakeVisible (mainSlider);
    mainAttachment = std::make_unique<juce::SliderParameterAttachment> (
        *processor.vts.getParameter (parameter), mainSlider, nullptr);

    if (secondaryParameter.isNotEmpty())
    {
        configureRotarySlider (secondarySlider, lookAndFeel, "module-limit-" + juce::String (moduleId));
        addAndMakeVisible (secondarySlider);
        secondaryAttachment = std::make_unique<juce::SliderParameterAttachment> (
            *processor.vts.getParameter (secondaryParameter), secondarySlider, nullptr);
    }
}

void HarmonicFXModuleStrip::resized()
{
    auto bounds = getLocalBounds().reduced (7);
    titleLabel.setBounds (bounds.removeFromTop (22));
    auto arrows = bounds.removeFromTop (22);
    const int buttonWidth = juce::jmin (42, arrows.getWidth() / 2);
    leftButton.setBounds (arrows.getX() + 4, arrows.getY() + 1, buttonWidth, 20);
    rightButton.setBounds (arrows.getRight() - buttonWidth - 4, arrows.getY() + 1,
                           buttonWidth, 20);

    if (secondaryAttachment != nullptr)
    {
        auto row = bounds.reduced (0, 8);
        const int half = row.getWidth() / 2;
        mainSlider.setBounds (row.removeFromLeft (half).reduced (1, 0));
        secondarySlider.setBounds (row.reduced (1, 0));
    }
    else
    {
        mainSlider.setBounds (bounds.reduced (0, 7));
    }
}

HarmonicFXAudioProcessorEditor::HarmonicFXAudioProcessorEditor (HarmonicFXAudioProcessor& p)
    : AudioProcessorEditor (p), processor (p), lookAndFeel (std::make_unique<HardwareLookAndFeel>())
{
    setLookAndFeel (lookAndFeel.get());
    order = processor.order;

    struct ModuleDefinition
    {
        const char* parameter;
        const char* title;
        const char* secondaryParameter;
    };

    const std::array<ModuleDefinition, 5> definitions {{
        { "oddEven",  "ODD / EVEN", nullptr },
        { "rate",     "RATE REDUCE", nullptr },
        { "bit",      "BIT CRUSH", nullptr },
        { "wrapGain", "WRAP", "wrapLimit" },
        { "out",      "OUT SHAPE", nullptr }
    }};

    for (int i = 0; i < (int) definitions.size(); ++i)
    {
        auto strip = std::make_unique<HarmonicFXModuleStrip> (
            processor, *lookAndFeel, definitions[(size_t) i].parameter,
            definitions[(size_t) i].title, i,
            definitions[(size_t) i].secondaryParameter != nullptr
                ? definitions[(size_t) i].secondaryParameter : juce::String());
        strip->onMove = [this, i] (int direction) { moveModule (i, direction); };
        modules[(size_t) i] = std::move (strip);
        addAndMakeVisible (*modules[(size_t) i]);
    }

    const std::array<const char*, 4> globalParameters {{
        "inputGain", "outputGain", "ceiling", "mix"
    }};
    const std::array<const char*, 4> globalTitles {{
        "INPUT", "OUTPUT", "CEILING", "MIX"
    }};

    for (int i = 0; i < (int) globalSliders.size(); ++i)
    {
        auto& slider = globalSliders[(size_t) i];
        auto& label = globalLabels[(size_t) i];
        configureRotarySlider (slider, *lookAndFeel, "global-" + juce::String (globalParameters[(size_t) i]));
        addAndMakeVisible (slider);

        label.setText (globalTitles[(size_t) i], juce::dontSendNotification);
        label.setJustificationType (juce::Justification::centred);
        label.setFont (printFont (9.0f));
        label.setColour (juce::Label::textColourId, silk);
        addAndMakeVisible (label);

        globalAttachments.push_back (std::make_unique<juce::SliderParameterAttachment> (
            *processor.vts.getParameter (globalParameters[(size_t) i]), slider, nullptr));
    }

    autoMakeupButton = std::make_unique<HardwareToggleButton>();
    addAndMakeVisible (*autoMakeupButton);
    autoMakeupAttachment = std::make_unique<juce::ButtonParameterAttachment> (
        *processor.vts.getParameter ("autoMakeup"), *autoMakeupButton, nullptr);

    meter = std::make_unique<LevelMeter> (processor);
    addAndMakeVisible (*meter);

    panelTexture = fb_art::brushedFace (860, 520, 1.0f, panelBlack, 0x5A17u, 0.28f, 0.12f);
    moduleTexture = fb_art::powderFace (180, 320, 1.0f, panelRaised, 0.72f, 0.14f);

    setSize (860, 520);
    setResizable (false, false);
    startTimerHz (20);
}

HarmonicFXAudioProcessorEditor::~HarmonicFXAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void HarmonicFXAudioProcessorEditor::paint (juce::Graphics& g)
{
    const auto frame = getLocalBounds().toFloat().reduced (10.0f);
    juce::Path framePath;
    framePath.addRoundedRectangle (frame, 12.0f);

    g.setColour (juce::Colour (0xff050506));
    g.fillAll();
    g.saveState();
    g.reduceClipRegion (framePath);
    if (panelTexture.isValid())
        g.drawImage (panelTexture, frame, juce::RectanglePlacement::stretchToFit);
    else
        g.fillAll (panelBlack);

    auto drawPlate = [&] (juce::Rectangle<float> area, float radius)
    {
        juce::Path plate;
        plate.addRoundedRectangle (area, radius);
        g.saveState();
        g.reduceClipRegion (plate);
        if (moduleTexture.isValid())
            g.drawImage (moduleTexture, area, juce::RectanglePlacement::stretchToFit);
        else
        {
            g.setColour (panelRaised);
            g.fillRoundedRectangle (area, radius);
        }
        g.restoreState();
        g.setColour (juce::Colour (0x806b7076));
        g.drawRoundedRectangle (area, radius, 0.8f);
    };

    drawPlate ({ 20.0f, 61.0f, (float) getWidth() - 40.0f, 112.0f }, 9.0f);
    for (const auto& module : modules)
        if (module != nullptr)
            drawPlate (module->getBounds().toFloat(), 9.0f);
    g.restoreState();

    g.setColour (juce::Colour (0x50ffffff));
    g.drawRoundedRectangle (frame, 12.0f, 1.0f);
    g.setColour (accent);
    g.fillRect (juce::Rectangle<float> (22.0f, 44.0f, 34.0f, 2.0f));

    g.setFont (displayFont (18.0f));
    g.setColour (silk);
    g.drawText ("HARMONIC FX", 22, 16, 260, 25, juce::Justification::centredLeft);
    g.setFont (smallFont (10.0f));
    g.setColour (accent);
    g.drawText ("HARMONIC DISTORTION  /  2X OVERSAMPLED", 286, 21, 360, 20,
                juce::Justification::centredLeft);
    g.setFont (smallFont (9.0f));
    g.setColour (silk.withAlpha (0.72f));
    g.drawText ("ODD/EVEN  -  RATE  -  BITS  -  WRAP  -  SHAPE",
                getWidth() - 310, 22, 286, 18, juce::Justification::centredRight);

    fb_art::screw (g, { 17.0f, 17.0f }, 3.2f, 0x1101u, true);
    fb_art::screw (g, { (float) getWidth() - 17.0f, 17.0f }, 3.2f, 0x1102u, true);
    fb_art::screw (g, { 17.0f, (float) getHeight() - 17.0f }, 3.2f, 0x1103u, true);
    fb_art::screw (g, { (float) getWidth() - 17.0f, (float) getHeight() - 17.0f },
                   3.2f, 0x1104u, true);

    g.setFont (smallFont (8.0f));
    g.setColour (silk.withAlpha (0.5f));
    g.drawText ("HFX  /  ANALOG CHARACTER, DIGITAL CONTROL",
                24, getHeight() - 23, getWidth() - 48, 12, juce::Justification::centred);
}

void HarmonicFXAudioProcessorEditor::resized()
{
    constexpr int globalX = 25;
    constexpr int columnWidth = 96;
    for (int i = 0; i < (int) globalSliders.size(); ++i)
    {
        const int x = globalX + i * columnWidth;
        globalLabels[(size_t) i].setBounds (x, 68, 88, 16);
        globalSliders[(size_t) i].setBounds (x, 84, 88, 82);
    }

    autoMakeupButton->setBounds (420, 72, 124, 92);
    meter->setBounds (564, 78, 270, 78);
    layoutModules();
}

void HarmonicFXAudioProcessorEditor::timerCallback()
{
    if (order != processor.order)
    {
        order = processor.order;
        layoutModules();
    }
}

void HarmonicFXAudioProcessorEditor::moveModule (int moduleId, int direction)
{
    auto position = std::find (order.begin(), order.end(), moduleId);
    if (position == order.end())
        return;

    const int index = (int) (position - order.begin());
    const int nextIndex = index + direction;
    if (nextIndex < 0 || nextIndex >= (int) order.size())
        return;

    std::swap (order[(size_t) index], order[(size_t) nextIndex]);
    processor.order = order;
    processor.applyOrder();
    layoutModules();
}

void HarmonicFXAudioProcessorEditor::layoutModules()
{
    constexpr int left = 20;
    constexpr int top = 184;
    constexpr int width = 164;
    constexpr int height = 306;
    for (int i = 0; i < (int) order.size(); ++i)
    {
        auto* module = modules[(size_t) order[(size_t) i]].get();
        if (module != nullptr)
            module->setBounds (left + i * width, top, width - 6, height);
    }
}
