#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include <vector>

class SlowdownProcessor : public juce::AudioProcessor
{
public:
    SlowdownProcessor();
    ~SlowdownProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Slowdown"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    juce::AudioProcessorValueTreeState apvts;

    // Letti dall'editor per disegnare waveform e BPM
    static constexpr int numPeaks = 256;
    std::array<std::atomic<float>, numPeaks> peaks;
    std::atomic<int> peakHead { 0 };
    std::atomic<double> hostBpm { 120.0 };
    std::atomic<bool> hostSynced { false };

private:
    static constexpr int kBuf = 1 << 19;
    static constexpr int kMask = kBuf - 1;

    std::array<std::vector<float>, 2> rateBuf, chopBuf, echoBuf;
    int rateW = 0, chopW = 0, echoW = 0;
    double phase = 0.0;
    double sampleRate = 44100.0;
    double beatPos = 0.0;
    long long lastStep = -1;

    bool chopping = false, stabOn = false;
    int stutStart = 0, stutPos = 0, stutLen = 64;

    juce::SmoothedValue<float> speedSm, blendSm, chopMixSm, stabSm, echoTimeSm;
    float echoPrev = 0.f;
    float echoLp[2] = { 0.f, 0.f }, crackle[2] = { 0.f, 0.f }, hissLp[2] = { 0.f, 0.f };

    float peakAcc = 0.f;
    int peakCount = 0, peakInterval = 1764;

    juce::Reverb reverb;
    juce::Random rng;
    int currentProgram = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SlowdownProcessor)
};
