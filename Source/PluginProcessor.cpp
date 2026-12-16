#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <cmath>

namespace
{
    struct Preset { const char* name; float v[6]; };   // speed, space, echo, chop, stab, noise
    const Preset kPresets[] = {
        { "Init",          { 1.00f, 0.00f, 0.00f, 0.00f, 0.00f, 0.00f } },
        { "Classic Screw", { 0.75f, 0.25f, 0.20f, 0.00f, 0.00f, 0.10f } },
        { "Deep Slow",     { 0.50f, 0.50f, 0.35f, 0.15f, 0.00f, 0.20f } },
        { "Chopped",       { 0.60f, 0.30f, 0.25f, 0.60f, 0.20f, 0.10f } },
        { "Lo-Fi Haze",    { 0.50f, 0.40f, 0.45f, 0.10f, 0.00f, 0.50f } }
    };
    const char* kIds[6] = { "speed", "space", "echo", "chop", "stab", "noise" };

    // lettura con interpolazione lineare, d = ritardo in campioni
    inline float readLin (const std::vector<float>& b, int w, double d, int mask)
    {
        double pos = (double) w - d;
        if (pos < 0.0) pos += (double) (mask + 1);
        const int i0 = (int) pos;
        const float f = (float) (pos - (double) i0);
        return b[(size_t) (i0 & mask)] * (1.f - f) + b[(size_t) ((i0 + 1) & mask)] * f;
    }

    inline float readStutter (const std::vector<float>& buffer, int start, int position,
                              int length, int mask)
    {
        const auto crossfadeLength = juce::jmin (length / 2, 128);
        const auto crossfadeStart = length - crossfadeLength;
        const auto first = buffer[static_cast<size_t> ((start + position) & mask)];

        if (crossfadeLength <= 0 || position < crossfadeStart)
            return first;

        const auto blend = static_cast<float> (position - crossfadeStart)
                         / static_cast<float> (crossfadeLength);
        const auto second = buffer[static_cast<size_t> ((start + position - crossfadeStart) & mask)];
        return first * (1.0f - blend) + second * blend;
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout SlowdownProcessor::createLayout()
{
    using AF = juce::AudioParameterFloat;
    using AB = juce::AudioParameterBool;
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;

    juce::NormalisableRange<float> sp (0.25f, 4.0f, 0.001f);
    sp.setSkewForCentre (1.0f);
    p.push_back (std::make_unique<AF> (juce::ParameterID { "speed", 1 }, "Speed", sp, 1.0f));

    const char* names[5] = { "Space", "Echo", "Chop", "Stab", "Noise" };
    for (int i = 0; i < 5; ++i)
        p.push_back (std::make_unique<AF> (juce::ParameterID { kIds[i + 1], 1 }, names[i],
                                           juce::NormalisableRange<float> (0.f, 1.f, 0.001f), 0.0f));

    p.push_back (std::make_unique<AB> (juce::ParameterID { "vfx", 1 }, "VFX", true));
    p.push_back (std::make_unique<AB> (juce::ParameterID { "bypass", 1 }, "Bypass", false));
    return { p.begin(), p.end() };
}

SlowdownProcessor::SlowdownProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    for (auto& p : peaks) p.store (0.f);
}

bool SlowdownProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo()
        && l.getMainInputChannelSet()  == juce::AudioChannelSet::stereo();
}

void SlowdownProcessor::prepareToPlay (double sr, int)
{
    sampleRate = sr;
    for (int c = 0; c < 2; ++c)
    {
        rateBuf[(size_t) c].assign ((size_t) kBuf, 0.f);
        chopBuf[(size_t) c].assign ((size_t) kBuf, 0.f);
        echoBuf[(size_t) c].assign ((size_t) kBuf, 0.f);
    }
    rateW = chopW = echoW = 0;
    phase = 0.0; beatPos = 0.0; lastStep = -1;
    chopping = stabOn = false; stutPos = 0;

    speedSm.reset (sr, 0.08);
    speedSm.setCurrentAndTargetValue (apvts.getRawParameterValue ("speed")->load());
    blendSm.reset (sr, 0.03);   blendSm.setCurrentAndTargetValue (0.f);
    chopMixSm.reset (sr, 0.004); chopMixSm.setCurrentAndTargetValue (0.f);
    stabSm.reset (sr, 0.003);   stabSm.setCurrentAndTargetValue (1.f);
    echoTimeSm.reset (sr, 0.15); echoTimeSm.setCurrentAndTargetValue ((float) (sr * 0.375));
    echoPrev = apvts.getRawParameterValue ("echo")->load();

    reverb.setSampleRate (sr);
    reverb.reset();
    peakInterval = juce::jmax (1, (int) (sr * 10.0 / numPeaks));
    peakAcc = 0.f; peakCount = 0;
}

void SlowdownProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numCh = juce::jmin (buffer.getNumChannels(), 2);
    const int n = buffer.getNumSamples();
    auto P = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };

    if (numCh == 0) return;

    const bool vfx = P ("vfx") > 0.5f;
    const float chopAmt = P ("chop"), stabAmt = P ("stab"), noiseAmt = P ("noise");
    const float spaceAmt = P ("space"), echoNow = P ("echo");

    // ---- info dall'host (BPM / posizione) ----
    double bpm = 120.0, ppq = 0.0;
    bool synced = false, playing = false, havePpq = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm())         { bpm = *b; synced = true; }
            if (auto q = pos->getPpqPosition()) { ppq = *q; havePpq = true; }
            playing = pos->getIsPlaying();
        }
    bpm = juce::jlimit (30.0, 300.0, bpm);
    if (havePpq && playing) beatPos = ppq;
    hostBpm.store (bpm);
    hostSynced.store (synced);

    const double beatSamples = sampleRate * 60.0 / bpm;
    const double beatInc = 1.0 / beatSamples;
    const double W = juce::jlimit (0.15 * sampleRate, 1.5 * sampleRate, beatSamples);

    float* data[2] = { buffer.getWritePointer (0), numCh > 1 ? buffer.getWritePointer (1) : nullptr };

    if (P ("bypass") > 0.5f)
    {
        for (int i = 0; i < n; ++i)
        {
            float peak = std::abs (data[0][i]);
            if (numCh > 1)
                peak = juce::jmax (peak, std::abs (data[1][i]));
            peakAcc = juce::jmax (peakAcc, peak);

            if (++peakCount >= peakInterval)
            {
                const int h = peakHead.load();
                peaks[(size_t) h].store (juce::jmin (1.f, peakAcc));
                peakHead.store ((h + 1) % numPeaks);
                peakAcc = 0.f;
                peakCount = 0;
            }

            if (! playing)
                beatPos += beatInc;
        }
        return;
    }

    speedSm.setTargetValue (P ("speed"));
    echoTimeSm.setTargetValue ((float) juce::jlimit (2.0, (double) kBuf - 4.0, 0.75 * beatSamples));

    for (int i = 0; i < n; ++i)
    {
        const float rate = speedSm.getNextValue();
        float in[2] = { 0.f, 0.f };
        for (int c = 0; c < numCh; ++c) in[c] = data[c][i];

        // waveform per la GUI
        float inputPeak = std::abs (in[0]);
        if (numCh > 1)
            inputPeak = juce::jmax (inputPeak, std::abs (in[1]));
        peakAcc = juce::jmax (peakAcc, inputPeak);
        if (++peakCount >= peakInterval)
        {
            const int h = peakHead.load();
            peaks[(size_t) h].store (juce::jmin (1.f, peakAcc));
            peakHead.store ((h + 1) % numPeaks);
            peakAcc = 0.f; peakCount = 0;
        }

        // ---- RATE: due letture incrociate (Hann) su linea di ritardo ----
        phase += (1.0 - (double) rate) / W;
        phase -= std::floor (phase);
        const double p1 = phase, p2 = phase + 0.5 - std::floor (phase + 0.5);
        const float w1 = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) p1);
        const float w2 = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) p2);
        const double d1 = 2.0 + p1 * W, d2 = 2.0 + p2 * W;
        blendSm.setTargetValue (std::abs (rate - 1.f) < 0.003f ? 0.f : 1.f);
        const float blend = blendSm.getNextValue();

        for (int c = 0; c < numCh; ++c) rateBuf[(size_t) c][(size_t) rateW] = in[c];

        // ---- griglia a 1/16: decide chop e stab ----
        const double stepF = beatPos * 4.0;
        const long long step = (long long) std::floor (stepF);
        if (step != lastStep)
        {
            lastStep = step;
            chopping = vfx && rng.nextFloat() < chopAmt * 0.85f;
            if (chopping)
            {
                stutLen = juce::jlimit (8, kBuf / 2, (int) (beatSamples / 8.0));
                stutStart = (chopW - stutLen) & kMask;
                stutPos = 0;
            }
            chopMixSm.setTargetValue (chopping ? 1.f : 0.f);
            stabOn = vfx && rng.nextFloat() < stabAmt * 0.6f;
        }
        stabSm.setTargetValue ((stabOn && (stepF - std::floor (stepF)) < 0.5) ? 0.f : 1.f);
        const float cm = chopMixSm.getNextValue();
        const float gate = stabSm.getNextValue();
        const float dt = echoTimeSm.getNextValue();
        const float eAmt = echoPrev + (echoNow - echoPrev) * (float) i / (float) n;

        for (int c = 0; c < numCh; ++c)
        {
            const auto cs = (size_t) c;
            const float sh = w1 * readLin (rateBuf[cs], rateW, d1, kMask)
                           + w2 * readLin (rateBuf[cs], rateW, d2, kMask);
            float sig = in[c] * (1.f - blend) + sh * blend;

            chopBuf[cs][(size_t) chopW] = sig;
            if (vfx)
            {
                if (cm > 0.0001f)
                    sig = sig * (1.f - cm)
                        + readStutter (chopBuf[cs], stutStart, stutPos, stutLen, kMask) * cm;

                sig *= gate;

                const float del = readLin (echoBuf[cs], echoW, (double) dt, kMask);   // ECHO sincronizzato (1/8 puntato)
                echoLp[c] += 0.35f * (del - echoLp[c]);
                echoBuf[cs][(size_t) echoW] = sig + echoLp[c] * 0.5f;
                sig += del * eAmt;
            }
            else
                echoBuf[cs][(size_t) echoW] = 0.f;

            data[c][i] = sig;
        }

        if (++stutPos >= stutLen) stutPos = 0;
        rateW = (rateW + 1) & kMask;
        chopW = (chopW + 1) & kMask;
        echoW = (echoW + 1) & kMask;
        beatPos += beatInc;
    }
    echoPrev = echoNow;

    // ---- SPACE: riverbero ----
    if (vfx)
    {
        juce::Reverb::Parameters rp;
        rp.roomSize = 0.8f; rp.damping = 0.45f; rp.width = 1.0f;
        rp.wetLevel = spaceAmt * 0.45f; rp.dryLevel = 1.0f; rp.freezeMode = 0.f;
        reverb.setParameters (rp);
        if (numCh == 2) reverb.processStereo (data[0], data[1], n);
        else            reverb.processMono (data[0], n);
    }

    // ---- NOISE: fruscio + crepitio ----
    if (vfx && noiseAmt > 0.0005f)
        for (int i = 0; i < n; ++i)
            for (int c = 0; c < numCh; ++c)
            {
                hissLp[c] += 0.2f * ((rng.nextFloat() * 2.f - 1.f) - hissLp[c]);
                if (rng.nextFloat() < 0.0006f * noiseAmt)
                    crackle[c] = (rng.nextFloat() * 2.f - 1.f) * 0.5f * noiseAmt;
                crackle[c] *= 0.6f;
                data[c][i] += hissLp[c] * 0.02f * noiseAmt + crackle[c];
            }
}

// ---- preset / stato ----
int SlowdownProcessor::getNumPrograms() { return (int) (sizeof (kPresets) / sizeof (kPresets[0])); }

const juce::String SlowdownProcessor::getProgramName (int i)
{
    return (i >= 0 && i < getNumPrograms()) ? kPresets[i].name : juce::String();
}

void SlowdownProcessor::setCurrentProgram (int index)
{
    if (index < 0 || index >= getNumPrograms()) return;
    currentProgram = index;
    for (int k = 0; k < 6; ++k)
        if (auto* p = apvts.getParameter (kIds[k]))
            p->setValueNotifyingHost (p->convertTo0to1 (kPresets[index].v[k]));
    apvts.state.setProperty ("currentProgram", currentProgram, nullptr);
}

void SlowdownProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("currentProgram", currentProgram, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, dest);
}

void SlowdownProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto state = juce::ValueTree::fromXml (*xml);
            currentProgram = juce::jlimit (0, getNumPrograms() - 1,
                                           (int) state.getProperty ("currentProgram", 0));
            apvts.replaceState (state);
        }
}

juce::AudioProcessorEditor* SlowdownProcessor::createEditor() { return new SlowdownEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SlowdownProcessor(); }
