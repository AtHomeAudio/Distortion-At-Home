#pragma once

#include "PluginProcessor.h"
#include "shared/TopBar.h"

// The transfer curve. Shows what the current mode does to the signal (input on the x axis, output
// on y) with the live signal as dots on it. In Draw mode (SHAPE view) you draw on it.
class CurveView : public juce::Component
{
public:
    explicit CurveView (DistProcessor& p) : proc (p) {}

    bool editable = false;
    bool symmetric = true;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    juce::Rectangle<float> plot() const;
    juce::Point<float> toScreen (float x, float y) const;
    void drawTo (juce::Point<float> screen);
    bool drawingEnabled() const { return editable && proc.currentMode() == dist::Draw && ! proc.horseMode(); }

    DistProcessor& proc;
    dist::Curve edit {};
    bool drawing = false;
    float lastX = 0.0f, lastY = 0.0f, peakHold = 0.0f;
};

// Input (dim) and output (accent) waveforms, time-aligned.
class Scope : public juce::Component
{
public:
    explicit Scope (DistProcessor& p) : proc (p) { setInterceptsMouseClicks (false, false); }
    void paint (juce::Graphics&) override;

private:
    DistProcessor& proc;
};

// The secret stable.
class HorseArt : public juce::Component
{
public:
    HorseArt() { setInterceptsMouseClicks (false, false); }
    void paint (juce::Graphics&) override;
    float level = 0.0f, wobble = 0.0f;
    juce::Rectangle<float> knobArea;

private:
    juce::Path horse;
    bool triedGlyph = false;
};

//==============================================================================
class DistEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit DistEditor (DistProcessor&);
    ~DistEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;

    void setView (int v);
    void setScale (float s);
    void tickForTest() { top->refresh(); timerCallback(); }

    static constexpr int baseW = 900, baseH = 520;

private:
    void timerCallback() override;
    void layout();
    void applyColours();
    void refreshMode();
    void setCurveAndCommit (const dist::Curve&);

    DistProcessor& proc;
    aha::ui::AhaLnF lnf;
    juce::Component content;
    std::unique_ptr<aha::ui::TopBar> top;

    juce::TextButton crankBtn { "CRANK" }, shapeBtn { "SHAPE" };

    aha::ui::Panel panelA, panelB, panelC;
    std::unique_ptr<aha::ui::ChoiceButtons> modes;
    std::unique_ptr<aha::ui::Knob> bigDrive, driveK, shapeK, biasK, crushK, lowK, highK, mixK, outK, horseK;
    std::unique_ptr<aha::ui::ParamToggle> autoBtn;
    juce::Label modeTip;
    juce::TextButton symBtn { "SYMMETRIC" }, linBtn { "LINEAR" }, sBtn { "S-CURVE" }, flipBtn { "FLIP" };
    juce::TextButton leaveBtn { "leave the stable" };

    CurveView curve;
    Scope scope;
    HorseArt horseArt;

    float scale = 1.0f;
    int lastMode = -1;
    bool lastHorse = false;
    double lastTick = 0.0, lookChangedAt = 0.0;
    bool lookDirty = false;
    float level = 0.0f;
    juce::TooltipWindow tooltips { this, 700 };
};
