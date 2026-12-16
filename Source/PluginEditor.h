#pragma once
#include "PluginProcessor.h"

namespace slow
{
    const juce::Colour bg    { 0xff111113 };
    const juce::Colour panel { 0xff1a1a1e };
    const juce::Colour line  { 0xff34343a };
    const juce::Colour grey  { 0xff9a9a9f };
    const juce::Colour cream { 0xffe8e0cf };
}

// Grafica minimal: linee sottili, un solo colore d'accento
class MinimalLNF : public juce::LookAndFeel_V4
{
public:
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float a0, float a1, juce::Slider&) override
    {
        auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (6.f);
        const float r = juce::jmin (b.getWidth(), b.getHeight()) * 0.5f;
        const auto c = b.getCentre();
        const float ang = a0 + pos * (a1 - a0);

        g.setColour (slow::panel);
        g.fillEllipse (c.x - r, c.y - r, 2 * r, 2 * r);

        juce::Path track, val;
        track.addCentredArc (c.x, c.y, r, r, 0.f, a0, a1, true);
        val.addCentredArc (c.x, c.y, r, r, 0.f, a0, ang, true);
        g.setColour (slow::line);
        g.strokePath (track, juce::PathStrokeType (2.f));
        g.setColour (slow::cream);
        g.strokePath (val, juce::PathStrokeType (2.5f));

        juce::Path ptr;
        ptr.addLineSegment ({ 0.f, -r * 0.35f, 0.f, -r * 0.8f }, 2.f);
        g.fillPath (ptr, juce::AffineTransform::rotation (ang).translated (c.x, c.y));
    }

    void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                           juce::Slider::SliderStyle, juce::Slider& slider) override
    {
        const float cy = (float) y + (float) h * 0.5f - 3.0f;
        g.setColour (slow::line);
        for (int i = 0; i <= 40; ++i)
        {
            const float tx = (float) x + (float) w * (float) i / 40.f;
            const float th = (i % 10 == 0) ? 5.f : 2.f;
            g.drawLine (tx, cy - th, tx, cy + th, 1.f);
        }
        const double tickValues[] = { 0.25, 0.5, 1.0, 2.0, 4.0 };
        const char* tickLabels[] = { "0.25", "0.5", "1", "2", "4" };
        g.setFont (juce::FontOptions (9.f));
        g.setColour (slow::grey);
        for (int i = 0; i < 5; ++i)
        {
            const float tickX = (float) x + (float) w
                              * (float) slider.valueToProportionOfLength (tickValues[i]);
            g.drawLine (tickX, cy - 6.f, tickX, cy + 6.f, 1.f);
            g.drawText (tickLabels[i], juce::Rectangle<int> ((int) tickX - 18, y + h - 9, 36, 12),
                        juce::Justification::centred);
        }
        g.fillRect ((float) x, cy - 1.f, (float) w, 2.f);
        g.setColour (slow::cream);
        g.fillRoundedRectangle (pos - 4.f, cy - 11.f, 8.f, 22.f, 2.f);
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& bgc,
                               bool hl, bool) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (hl ? bgc.brighter (0.1f) : bgc);
        g.fillRoundedRectangle (r, 3.f);
        g.setColour (slow::line);
        g.drawRoundedRectangle (r, 3.f, 1.f);
    }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool, bool) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        const bool on = b.getToggleState();
        g.setColour (on ? slow::cream : juce::Colour (0xff1b1b1f));
        g.fillRoundedRectangle (r, 3.f);
        g.setColour (slow::line);
        g.drawRoundedRectangle (r, 3.f, 1.f);
        g.setColour (on ? slow::bg : slow::grey);
        g.setFont (juce::FontOptions (11.f));
        g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred);
    }
};

class SlowdownEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit SlowdownEditor (SlowdownProcessor&);
    ~SlowdownEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;

    void timerCallback() override;
    void refreshRateButtons();

    SlowdownProcessor& proc;
    MinimalLNF lnf;

    juce::Slider speedSlider { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    std::array<juce::Slider, 5> knobs;
    std::array<juce::TextButton, 5> rateBtns;
    juce::ToggleButton vfxBtn { "VFX" }, bypassBtn { "BYPASS" };
    juce::TextButton prevBtn { "<" }, nextBtn { ">" };
    juce::Label presetLabel;

    std::unique_ptr<SliderAtt> speedAtt;
    std::array<std::unique_ptr<SliderAtt>, 5> knobAtt;
    std::unique_ptr<ButtonAtt> vfxAtt, bypassAtt;

    juce::Rectangle<int> waveArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SlowdownEditor)
};
