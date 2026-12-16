#include "PluginEditor.h"

namespace
{
    const double kRates[5] = { 0.25, 0.5, 1.0, 2.0, 4.0 };
    const char* kRateText[5] = { "x0.25", "x0.5", "x1", "x2", "x4" };
    const char* kKnobIds[5] = { "space", "echo", "chop", "stab", "noise" };
    const char* kKnobNames[5] = { "SPACE", "ECHO", "CHOP", "STAB", "NOISE" };
}

SlowdownEditor::SlowdownEditor (SlowdownProcessor& p)
    : juce::AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&lnf);
    setSize (620, 400);

    // slider velocita'
    addAndMakeVisible (speedSlider);
    speedSlider.setDoubleClickReturnValue (true, 1.0);
    speedAtt = std::make_unique<SliderAtt> (proc.apvts, "speed", speedSlider);
    speedSlider.onValueChange = [this] { refreshRateButtons(); };

    // bottoni rate
    for (size_t i = 0; i < 5; ++i)
    {
        auto& b = rateBtns[i];
        b.setButtonText (kRateText[i]);
        b.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff1b1b1f));
        b.setColour (juce::TextButton::buttonOnColourId, slow::cream);
        b.setColour (juce::TextButton::textColourOffId, slow::grey);
        b.setColour (juce::TextButton::textColourOnId, slow::bg);
        b.onClick = [this, i] { speedSlider.setValue (kRates[i], juce::sendNotificationSync); };
        addAndMakeVisible (b);
    }

    // manopole
    for (size_t i = 0; i < 5; ++i)
    {
        auto& k = knobs[i];
        k.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        k.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        k.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f,
                               juce::MathConstants<float>::pi * 2.75f, true);
        k.setDoubleClickReturnValue (true, 0.0);
        addAndMakeVisible (k);
        knobAtt[i] = std::make_unique<SliderAtt> (proc.apvts, kKnobIds[i], k);
    }

    // toggle
    addAndMakeVisible (vfxBtn);
    addAndMakeVisible (bypassBtn);
    vfxAtt = std::make_unique<ButtonAtt> (proc.apvts, "vfx", vfxBtn);
    bypassAtt = std::make_unique<ButtonAtt> (proc.apvts, "bypass", bypassBtn);

    // preset
    for (auto* b : { &prevBtn, &nextBtn })
    {
        b->setColour (juce::TextButton::buttonColourId, juce::Colour (0xff1b1b1f));
        b->setColour (juce::TextButton::textColourOffId, slow::grey);
        addAndMakeVisible (*b);
    }
    prevBtn.onClick = [this] {
        const int n = proc.getNumPrograms();
        proc.setCurrentProgram ((proc.getCurrentProgram() + n - 1) % n);
    };
    nextBtn.onClick = [this] {
        proc.setCurrentProgram ((proc.getCurrentProgram() + 1) % proc.getNumPrograms());
    };
    presetLabel.setJustificationType (juce::Justification::centred);
    presetLabel.setColour (juce::Label::textColourId, slow::cream);
    presetLabel.setFont (juce::Font (juce::FontOptions (13.f)));
    addAndMakeVisible (presetLabel);

    refreshRateButtons();
    startTimerHz (30);
}

SlowdownEditor::~SlowdownEditor()
{
    setLookAndFeel (nullptr);
}

void SlowdownEditor::refreshRateButtons()
{
    for (size_t i = 0; i < 5; ++i)
        rateBtns[i].setToggleState (std::abs (speedSlider.getValue() - kRates[i]) < 0.01,
                                    juce::dontSendNotification);
}

void SlowdownEditor::timerCallback()
{
    presetLabel.setText (proc.getProgramName (proc.getCurrentProgram()), juce::dontSendNotification);
    repaint();
}

void SlowdownEditor::paint (juce::Graphics& g)
{
    g.fillAll (slow::bg);

    g.setColour (slow::cream);
    g.setFont (juce::FontOptions (22.f).withStyle ("Bold"));
    g.drawText ("SLOWDOWN", 20, 12, 200, 28, juce::Justification::centredLeft);

    g.setColour (slow::grey);
    g.setFont (juce::FontOptions (11.f));
    const juce::String bpm (proc.hostBpm.load(), 1);
    const juce::String syncLabel = proc.hostSynced.load() ? "HOST  " : "INTERNAL  ";
    g.drawText (syncLabel + bpm + " BPM", getWidth() - 180, 12, 160, 28,
                juce::Justification::centredRight);

    // waveform
    g.setColour (slow::panel);
    g.fillRoundedRectangle (waveArea.toFloat(), 6.f);
    auto a = waveArea.reduced (8, 10).toFloat();
    const int N = SlowdownProcessor::numPeaks;
    const float bw = a.getWidth() / (float) N;
    const int head = proc.peakHead.load();
    g.setColour (slow::cream.withAlpha (0.85f));
    for (int i = 0; i < N; ++i)
    {
        const float v = proc.peaks[(size_t) ((head + i) % N)].load();
        const float h = juce::jmax (1.f, v * a.getHeight() * 0.5f);
        const float x = a.getX() + (float) i * bw;
        g.fillRect (x, a.getCentreY() - h, juce::jmax (1.f, bw - 0.5f), h);
        g.fillRect (x, a.getCentreY(), juce::jmax (1.f, bw - 0.5f), h);
    }

    g.setColour (slow::grey);
    g.setFont (juce::FontOptions (10.f));
    for (size_t i = 0; i < 5; ++i)
    {
        g.drawText (kKnobNames[i], knobs[i].getX(), knobs[i].getBottom(), knobs[i].getWidth(), 16,
                    juce::Justification::centred);
        g.drawText (knobs[i].getTextFromValue (knobs[i].getValue()), knobs[i].getX(),
                    knobs[i].getBottom() + 14, knobs[i].getWidth(), 14,
                    juce::Justification::centred);
    }

    g.setColour (slow::grey);
    g.setFont (juce::FontOptions (10.f));
    g.drawText ("SPEED", 20, 163, 80, 14, juce::Justification::centredLeft);
    g.drawText (speedSlider.getTextFromValue (speedSlider.getValue()), 520, 163, 80, 14,
                juce::Justification::centredRight);
}

void SlowdownEditor::resized()
{
    prevBtn.setBounds (230, 12, 28, 26);
    presetLabel.setBounds (262, 12, 130, 26);
    nextBtn.setBounds (396, 12, 28, 26);

    waveArea = { 20, 56, 580, 98 };
    speedSlider.setBounds (20, 176, 580, 30);

    for (int i = 0; i < 5; ++i)
        rateBtns[(size_t) i].setBounds (20 + i * 60, 216, 54, 26);
    vfxBtn.setBounds (450, 216, 70, 26);
    bypassBtn.setBounds (526, 216, 74, 26);

    for (int i = 0; i < 5; ++i)
        knobs[(size_t) i].setBounds (20 + i * 116 + 16, 260, 84, 84);
}
