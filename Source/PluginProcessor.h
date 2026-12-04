#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "dsp/Shapers.h"
#include "shared/Presets.h"

// Distortion At Home: LOW CUT -> DRIVE + BIAS -> curve (8x oversampled) -> CRUSH -> DC blocker
// -> HIGH CUT -> AUTO GAIN / OUT -> MIX with the (latency-matched) dry signal.
class DistProcessor : public juce::AudioProcessor, private juce::ValueTree::Listener
{
public:
    DistProcessor();
    ~DistProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    static std::vector<aha::PresetManager::Factory> factoryPresets();

    juce::UndoManager undoManager { 30000, 30 };
    juce::AudioProcessorValueTreeState apvts;
    std::unique_ptr<aha::PresetManager> presets;

    float param (const char* id) const { return apvts.getRawParameterValue (id)->load(); }
    int currentMode() const { return (int) pMode->load(); }
    bool horseMode() const { return pHorseMode->load() > 0.5f; }

    // --- drawn curve (Draw mode) ---
    dist::Curve getCurve() const;                 // as drawn
    dist::Curve getSmoothedCurve() const;         // what the audio uses (SHAPE smoothing applied)
    void setCurve (const dist::Curve& c);         // live while drawing (no undo step)
    void commitCurve();                           // stores the curve in the state: one undo step
    static juce::String curveToString (const dist::Curve&);
    static bool curveFromString (const juce::String&, dist::Curve&);
    std::atomic<int> curveVersion { 0 };

    // --- for the editor ---
    static constexpr int scopeSize = 4096;        // mono, base rate, in and out time-aligned
    std::array<float, scopeSize> scopeIn {}, scopeOut {};
    std::atomic<int> scopeWrite { 0 };
    std::atomic<float> inPeak { 0.0f }, outPeak { 0.0f };

    float uiScale = 1.0f;
    int view = 0;   // 0 = CRANK, 1 = SHAPE (UI only: saved with the session, not in presets)

private:
    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;
    void valueTreeChildAdded (juce::ValueTree&, juce::ValueTree&) override { curveFromState(); }
    void valueTreeChildRemoved (juce::ValueTree&, juce::ValueTree&, int) override { curveFromState(); }
    void valueTreeRedirected (juce::ValueTree&) override { curveFromState(); }
    void curveFromState();

    struct BlockParams
    {
        bool horse = false;
        int mode = 0;
        float horseAmount = 0.5f, crush = 0.0f, lowCut = 10.0f, highCut = 20000.0f;
    };
    void processChunk (juce::AudioBuffer<float>&, int start, int n, int nch, const BlockParams&);

    std::atomic<float>* pMode = nullptr, *pDrive = nullptr, *pShape = nullptr, *pBias = nullptr, *pCrush = nullptr,
        *pLowCut = nullptr, *pHighCut = nullptr, *pMix = nullptr, *pOut = nullptr, *pAuto = nullptr,
        *pHorseMode = nullptr, *pHorse = nullptr;

    static constexpr int osLog2 = 3, osFactor = 1 << osLog2;   // 8x
    std::unique_ptr<juce::dsp::Oversampling<float>> os;
    int latency = 0;
    double sr = 44100.0;

    juce::dsp::StateVariableTPTFilter<float> lowCut, highCut;
    int maxBlock = 512;
    float peakInBlock = 0.0f, peakOutBlock = 0.0f;
    juce::AudioBuffer<float> dryLine, dryCopy;
    int dryMask = 0, dryWrite = 0;
    float dcX1[2] {}, dcY1[2] {}, dcR = 0.999f;
    float crushPhase[2] {}, crushHeld[2] {};
    juce::SmoothedValue<float> smDrive, smShape, smBias, smMix, smGain;

    mutable juce::SpinLock curveLock;
    dist::Curve rawCurve = dist::defaultCurve();
    dist::Curve audioCurve = dist::defaultCurve();   // audio thread only
    int audioCurveVersion = -1;
    float audioCurveSmooth = -1.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DistProcessor)
};
