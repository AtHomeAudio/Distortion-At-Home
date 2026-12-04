#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

namespace
{
    String dbText (float v) { return (v > 0.0f ? "+" : "") + String (v, 1) + " dB"; }
    String hzText (float v) { return v >= 1000.0f ? String (v / 1000.0f, 1) + " kHz" : String (roundToInt (v)) + " Hz"; }

    // CRUSH: how many samples each held value lasts (1 = off)
    float crushHold (float c) { return 1.0f + 63.0f * c * c; }
}

//==============================================================================
AudioProcessorValueTreeState::ParameterLayout DistProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout layout;
    using F = AudioParameterFloat;
    using A = AudioParameterFloatAttributes;

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "mode", 1 }, "Mode", dist::modeNames(), dist::Overdrive));

    layout.add (std::make_unique<F> (ParameterID { "drive", 1 }, "Drive", NormalisableRange<float> (0.0f, 48.0f, 0.01f, 0.7f), 12.0f,
                                     A().withStringFromValueFunction ([] (float v, int) { return "+" + String (v, 1) + " dB"; })));

    layout.add (std::make_unique<F> (ParameterID { "shape", 1 }, "Shape", NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.5f,
                                     A().withStringFromValueFunction ([this] (float v, int)
                                     {
                                         if (pMode != nullptr && (int) pMode->load() == dist::Quantize)
                                             return String (dist::quantizeBits (v), 1) + " bit";
                                         return String (roundToInt (v * 100.0f)) + "%";
                                     })));

    layout.add (std::make_unique<F> (ParameterID { "bias", 1 }, "Bias", NormalisableRange<float> (-1.0f, 1.0f, 0.001f), 0.0f,
                                     A().withStringFromValueFunction ([] (float v, int) { return (v > 0.0005f ? "+" : "") + String (v, 2); })));

    layout.add (std::make_unique<F> (ParameterID { "crush", 1 }, "Crush", NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f,
                                     A().withStringFromValueFunction ([] (float v, int)
                                     { return v < 0.001f ? String ("off") : "1/" + String (crushHold (v), 1); })));

    layout.add (std::make_unique<F> (ParameterID { "low_cut", 1 }, "Low Cut", NormalisableRange<float> (10.0f, 1000.0f, 0.1f, 0.35f), 10.0f,
                                     A().withStringFromValueFunction ([] (float v, int) { return v <= 10.5f ? String ("off") : hzText (v); })));

    layout.add (std::make_unique<F> (ParameterID { "high_cut", 1 }, "High Cut", NormalisableRange<float> (1000.0f, 20000.0f, 1.0f, 0.4f), 20000.0f,
                                     A().withStringFromValueFunction ([] (float v, int) { return v >= 19900.0f ? String ("off") : hzText (v); })));

    layout.add (std::make_unique<F> (ParameterID { "mix", 1 }, "Mix", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f,
                                     A().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + "%"; })));

    layout.add (std::make_unique<F> (ParameterID { "out", 1 }, "Output", NormalisableRange<float> (-24.0f, 12.0f, 0.01f), 0.0f,
                                     A().withStringFromValueFunction ([] (float v, int) { return dbText (v); })));

    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "auto_gain", 1 }, "Auto Gain", true));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "horse_mode", 1 }, "Horse Mode", false));

    layout.add (std::make_unique<F> (ParameterID { "horse", 1 }, "Horse", NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.5f,
                                     A().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 100.0f)) + "% horse"; })));
    return layout;
}

//==============================================================================
DistProcessor::DistProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, &undoManager, "DISTORTION", createLayout())
{
    pMode = apvts.getRawParameterValue ("mode");
    pDrive = apvts.getRawParameterValue ("drive");
    pShape = apvts.getRawParameterValue ("shape");
    pBias = apvts.getRawParameterValue ("bias");
    pCrush = apvts.getRawParameterValue ("crush");
    pLowCut = apvts.getRawParameterValue ("low_cut");
    pHighCut = apvts.getRawParameterValue ("high_cut");
    pMix = apvts.getRawParameterValue ("mix");
    pOut = apvts.getRawParameterValue ("out");
    pAuto = apvts.getRawParameterValue ("auto_gain");
    pHorseMode = apvts.getRawParameterValue ("horse_mode");
    pHorse = apvts.getRawParameterValue ("horse");

    apvts.state.getOrCreateChildWithName ("DRAW", nullptr).setProperty ("curve", curveToString (dist::defaultCurve()), nullptr);
    apvts.state.addListener (this);

    presets = std::make_unique<aha::PresetManager> (apvts, "Distortion At Home", factoryPresets());
    undoManager.clearUndoHistory();
}

DistProcessor::~DistProcessor()
{
    apvts.state.removeListener (this);
}

bool DistProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != AudioChannelSet::mono() && out != AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

void DistProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    const int channels = jmax (1, jmin (2, getTotalNumOutputChannels()));

    os = std::make_unique<dsp::Oversampling<float>> ((size_t) channels, (size_t) osLog2,
                                                     dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true);
    maxBlock = jmax (16, samplesPerBlock);
    os->initProcessing ((size_t) maxBlock);
    dryCopy.setSize (2, maxBlock);
    latency = roundToInt (os->getLatencyInSamples());
    setLatencySamples (latency);

    const int lineSize = nextPowerOfTwo (latency + 1);
    dryLine.setSize (2, lineSize);
    dryLine.clear();
    dryMask = lineSize - 1;
    dryWrite = 0;

    dsp::ProcessSpec spec { sampleRate, (uint32) samplesPerBlock, (uint32) channels };
    lowCut.prepare (spec);
    lowCut.setType (dsp::StateVariableTPTFilterType::highpass);
    highCut.prepare (spec);
    highCut.setType (dsp::StateVariableTPTFilterType::lowpass);

    dcR = std::exp (-MathConstants<float>::twoPi * 8.0f / (float) sampleRate);
    for (int ch = 0; ch < 2; ++ch)
        dcX1[ch] = dcY1[ch] = crushPhase[ch] = crushHeld[ch] = 0.0f;

    const double osRate = sampleRate * osFactor;
    smDrive.reset (osRate, 0.03);
    smShape.reset (osRate, 0.03);
    smBias.reset (osRate, 0.03);
    smMix.reset (sampleRate, 0.03);
    smGain.reset (sampleRate, 0.05);
    smDrive.setCurrentAndTargetValue (Decibels::decibelsToGain (pDrive->load()));
    smShape.setCurrentAndTargetValue (pShape->load());
    smBias.setCurrentAndTargetValue (pBias->load());
    smMix.setCurrentAndTargetValue (pMix->load() * 0.01f);
    smGain.setCurrentAndTargetValue (1.0f);
}

void DistProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int nch = jmin (2, buffer.getNumChannels(), getTotalNumInputChannels());

    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, n);
    if (n == 0 || nch == 0 || os == nullptr)
        return;

    BlockParams bp;
    bp.horse = pHorseMode->load() > 0.5f;
    bp.mode = (int) pMode->load();
    bp.horseAmount = pHorse->load();
    bp.crush = bp.horse ? 0.0f : pCrush->load();
    bp.lowCut = bp.horse ? 0.0f : pLowCut->load();
    bp.highCut = bp.horse ? 20000.0f : pHighCut->load();
    const float shapeV = pShape->load(), biasV = pBias->load();
    const float driveG = Decibels::decibelsToGain (pDrive->load());

    // pick up a newly drawn curve / SHAPE smoothing change
    if (bp.mode == dist::Draw && ! bp.horse)
    {
        const int v = curveVersion.load();
        if (v != audioCurveVersion || std::abs (shapeV - audioCurveSmooth) > 1.0e-4f)
        {
            dist::Curve raw;
            bool got = false;
            {
                const SpinLock::ScopedTryLockType lock (curveLock);
                if (lock.isLocked())
                {
                    raw = rawCurve;
                    got = true;
                }
            }
            if (got)
            {
                audioCurve = dist::smoothCurve (raw, shapeV);
                audioCurveVersion = v;
                audioCurveSmooth = shapeV;
            }
        }
    }

    // gain after the curve: AUTO GAIN level-matches a -12 dBFS sine
    float gain;
    if (bp.horse)
    {
        const float h = bp.horseAmount;
        gain = dist::levelMatch ([h] (float x) { return dist::horse (x, h); }, 1.0f) * Decibels::decibelsToGain (3.0f);
    }
    else
    {
        gain = Decibels::decibelsToGain (pOut->load());
        if (pAuto->load() > 0.5f)
        {
            const float* curve = audioCurve.data();
            const int mode = bp.mode;
            gain *= dist::levelMatch ([&] (float x) { return dist::shape (x + biasV, mode, shapeV, curve); }, driveG);
        }
    }

    smDrive.setTargetValue (driveG);
    smShape.setTargetValue (shapeV);
    smBias.setTargetValue (biasV);
    smMix.setTargetValue (bp.horse ? 1.0f : pMix->load() * 0.01f);
    smGain.setTargetValue (gain);

    if (bp.lowCut > 10.5f)
        lowCut.setCutoffFrequency (bp.lowCut);
    if (bp.highCut < 19900.0f)
        highCut.setCutoffFrequency (jmin (bp.highCut, (float) sr * 0.45f));

    peakInBlock = peakOutBlock = 0.0f;
    for (int pos = 0; pos < n; pos += maxBlock)
        processChunk (buffer, pos, jmin (maxBlock, n - pos), nch, bp);

    inPeak.store (peakInBlock);
    outPeak.store (peakOutBlock);
}

void DistProcessor::processChunk (AudioBuffer<float>& buffer, int start, int n, int nch, const BlockParams& bp)
{
    float* io[2] = { buffer.getWritePointer (0, start), nch > 1 ? buffer.getWritePointer (1, start) : nullptr };

    // keep the untouched input for the dry side of MIX
    for (int ch = 0; ch < nch; ++ch)
        dryCopy.copyFrom (ch, 0, io[ch], n);

    // LOW CUT (before the distortion)
    if (bp.lowCut > 10.5f)
        for (int ch = 0; ch < nch; ++ch)
            for (int i = 0; i < n; ++i)
                io[ch][i] = lowCut.processSample (ch, io[ch][i]);

    for (int ch = 0; ch < nch; ++ch)
        peakInBlock = jmax (peakInBlock, FloatVectorOperations::findMaximum (io[ch], n),
                            -FloatVectorOperations::findMinimum (io[ch], n));

    // the curve, 8x oversampled
    dsp::AudioBlock<float> block (io, (size_t) nch, (size_t) n);
    auto up = os->processSamplesUp (block);
    const int upN = (int) up.getNumSamples();
    float* u[2] = { up.getChannelPointer (0), nch > 1 ? up.getChannelPointer (1) : nullptr };

    const float hold = crushHold (bp.crush) * (float) osFactor;
    const bool crushing = bp.crush >= 0.001f;
    const float* curve = audioCurve.data();

    for (int i = 0; i < upN; ++i)
    {
        const float dg = smDrive.getNextValue(), sh = smShape.getNextValue(), bi = smBias.getNextValue();

        for (int ch = 0; ch < nch; ++ch)
        {
            const float x = u[ch][i];
            float y = bp.horse ? dist::horse (x, bp.horseAmount) : dist::shape (dg * x + bi, bp.mode, sh, curve);

            if (crushing)
            {
                crushPhase[ch] += 1.0f;
                if (crushPhase[ch] >= hold)
                {
                    crushPhase[ch] -= hold;
                    crushHeld[ch] = y;
                }
                y = crushHeld[ch];
            }

            u[ch][i] = y;
        }
    }

    os->processSamplesDown (block);

    // DC blocker, HIGH CUT, gain, MIX
    const bool highCutOn = bp.highCut < 19900.0f;
    const int sw = scopeWrite.load (std::memory_order_relaxed);
    const float norm = nch > 1 ? 0.5f : 1.0f;

    for (int i = 0; i < n; ++i)
    {
        const float g = smGain.getNextValue(), mix = smMix.getNextValue();
        float monoIn = 0.0f, monoOut = 0.0f;

        for (int ch = 0; ch < nch; ++ch)
        {
            float y = io[ch][i];
            const float dc = y - dcX1[ch] + dcR * dcY1[ch];
            dcX1[ch] = y;
            dcY1[ch] = dc;
            y = dc;

            if (highCutOn)
                y = highCut.processSample (ch, y);

            auto* line = dryLine.getWritePointer (ch);
            line[dryWrite] = dryCopy.getSample (ch, i);
            const float dry = line[(dryWrite - latency) & dryMask];

            const float out = dry + mix * (y * g - dry);
            io[ch][i] = out;
            monoIn += dry;
            monoOut += out;
            peakOutBlock = jmax (peakOutBlock, std::abs (out));
        }

        dryWrite = (dryWrite + 1) & dryMask;
        scopeIn[(size_t) ((sw + i) & (scopeSize - 1))] = monoIn * norm;
        scopeOut[(size_t) ((sw + i) & (scopeSize - 1))] = monoOut * norm;
    }

    scopeWrite.store ((sw + n) & (scopeSize - 1), std::memory_order_release);
}

//==============================================================================
String DistProcessor::curveToString (const dist::Curve& c)
{
    StringArray s;
    for (auto v : c)
        s.add (String (v, 4));
    return s.joinIntoString (",");
}

bool DistProcessor::curveFromString (const String& str, dist::Curve& c)
{
    const auto s = StringArray::fromTokens (str, ",", "");
    if (s.size() != dist::curveSize)
        return false;
    for (int i = 0; i < dist::curveSize; ++i)
        c[(size_t) i] = jlimit (-1.0f, 1.0f, s[i].getFloatValue());
    return true;
}

dist::Curve DistProcessor::getCurve() const
{
    const SpinLock::ScopedLockType lock (curveLock);
    return rawCurve;
}

dist::Curve DistProcessor::getSmoothedCurve() const
{
    return dist::smoothCurve (getCurve(), pShape->load());
}

void DistProcessor::setCurve (const dist::Curve& c)
{
    {
        const SpinLock::ScopedLockType lock (curveLock);
        rawCurve = c;
    }
    ++curveVersion;
}

void DistProcessor::commitCurve()
{
    undoManager.beginNewTransaction ("Draw curve");
    apvts.state.getOrCreateChildWithName ("DRAW", &undoManager).setProperty ("curve", curveToString (getCurve()), &undoManager);
    undoManager.beginNewTransaction();
}

void DistProcessor::curveFromState()
{
    dist::Curve c = dist::defaultCurve();
    const auto draw = apvts.state.getChildWithName ("DRAW");
    if (draw.isValid())
        curveFromString (draw.getProperty ("curve").toString(), c);
    setCurve (c);
}

void DistProcessor::valueTreePropertyChanged (ValueTree& tree, const Identifier& property)
{
    if (tree.hasType ("DRAW") && property == Identifier ("curve"))
        curveFromState();
}

//==============================================================================
void DistProcessor::getStateInformation (MemoryBlock& destData)
{
    auto state = apvts.copyState();
    if (auto xml = state.createXml())
    {
        xml->setAttribute ("uiScale", uiScale);
        xml->setAttribute ("view", view);
        copyXmlToBinary (*xml, destData);
    }
}

void DistProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;

    uiScale = jlimit (0.5f, 2.0f, (float) xml->getDoubleAttribute ("uiScale", 1.0));
    view = jlimit (0, 1, xml->getIntAttribute ("view", 0));
    xml->removeAttribute ("uiScale");
    xml->removeAttribute ("view");

    auto tree = ValueTree::fromXml (*xml);
    if (! tree.getChildWithName ("DRAW").isValid())
        tree.appendChild (presets->getDefaultState().getChildWithName ("DRAW").createCopy(), nullptr);

    apvts.replaceState (tree);
    curveFromState();
}

AudioProcessorEditor* DistProcessor::createEditor()
{
    return new DistEditor (*this);
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new DistProcessor();
}
