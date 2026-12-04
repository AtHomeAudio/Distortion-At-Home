#include "PluginEditor.h"

using namespace juce;
using namespace aha::ui;

namespace
{
    constexpr float yRange = 1.08f;   // the curve box shows -1.08 .. 1.08 vertically

    void setParam (DistProcessor& p, const char* id, float realValue)
    {
        if (auto* prm = p.apvts.getParameter (id))
        {
            prm->beginChangeGesture();
            prm->setValueNotifyingHost (prm->convertTo0to1 (realValue));
            prm->endChangeGesture();
        }
    }
}

//==============================================================================
Rectangle<float> CurveView::plot() const
{
    auto r = getLocalBounds().toFloat().reduced (8.0f);
    const float s = jmin (r.getWidth(), r.getHeight());
    return r.withSizeKeepingCentre (s, s);
}

Point<float> CurveView::toScreen (float x, float y) const
{
    const auto p = plot();
    return { p.getX() + (x + 1.0f) * 0.5f * p.getWidth(), p.getCentreY() - y / yRange * 0.5f * p.getHeight() };
}

void CurveView::paint (Graphics& g)
{
    const auto p = plot();
    g.setColour (col::bg.withAlpha (0.75f));
    g.fillRoundedRectangle (p.expanded (5.0f), 6.0f);

    g.setColour (col::grid);
    for (float v : { -1.0f, -0.5f, 0.5f, 1.0f })
    {
        g.drawLine (Line<float> (toScreen (v, -yRange), toScreen (v, yRange)), 1.0f);
        g.drawLine (Line<float> (toScreen (-1.0f, v), toScreen (1.0f, v)), 1.0f);
    }
    g.setColour (col::edge.brighter (0.2f));
    g.drawLine (Line<float> (toScreen (0.0f, -yRange), toScreen (0.0f, yRange)), 1.0f);
    g.drawLine (Line<float> (toScreen (-1.0f, 0.0f), toScreen (1.0f, 0.0f)), 1.0f);

    const float dash[] = { 4.0f, 4.0f };
    g.setColour (col::dim.withAlpha (0.4f));
    g.drawDashedLine (Line<float> (toScreen (-1.0f, -1.0f), toScreen (1.0f, 1.0f)), dash, 2, 1.0f);

    const bool horse = proc.horseMode();
    const int mode = proc.currentMode();
    const bool drawDomain = mode == dist::Draw && ! horse;
    const float drive = Decibels::decibelsToGain (proc.param ("drive"));
    const float shapeV = proc.param ("shape"), bias = proc.param ("bias"), h = proc.param ("horse");
    const auto smooth = proc.getSmoothedCurve();

    auto f = [&] (float x)
    {
        if (horse) return dist::horse (x, h);
        if (drawDomain) return dist::shape (x, dist::Draw, 0.0f, smooth.data());
        return dist::shape (drive * x + bias, mode, shapeV, smooth.data());
    };

    // the part of the curve the signal is using right now
    peakHold = jmax (proc.inPeak.load(), peakHold * 0.93f);
    float lo = -jmin (1.0f, peakHold), hi = jmin (1.0f, peakHold);
    if (drawDomain)
    {
        lo = jlimit (-1.0f, 1.0f, bias - drive * peakHold);
        hi = jlimit (-1.0f, 1.0f, bias + drive * peakHold);
    }
    if (hi - lo > 0.004f)
    {
        g.setColour (col::cyan.withAlpha (0.08f));
        g.fillRect (Rectangle<float>::leftTopRightBottom (toScreen (lo, 0).x, p.getY(), toScreen (hi, 0).x, p.getBottom()));
    }

    if (drawDomain)
    {
        const auto raw = proc.getCurve();
        Path rp;
        for (int i = 0; i < dist::curveSize; ++i)
        {
            const auto pt = toScreen (-1.0f + 2.0f * (float) i / (float) (dist::curveSize - 1), raw[(size_t) i]);
            if (i == 0) rp.startNewSubPath (pt); else rp.lineTo (pt);
        }
        g.setColour (col::dim.withAlpha (0.5f));
        g.strokePath (rp, PathStrokeType (1.0f));
    }

    Path path;
    const int steps = jmax (64, (int) p.getWidth() * 3);
    for (int i = 0; i <= steps; ++i)
    {
        const float x = -1.0f + 2.0f * (float) i / (float) steps;
        const auto pt = toScreen (x, jlimit (-yRange, yRange, f (x)));
        if (i == 0) path.startNewSubPath (pt); else path.lineTo (pt);
    }

    g.setColour (col::pink.withAlpha (0.22f));
    g.strokePath (path, PathStrokeType (5.0f, PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour (col::pink);
    g.strokePath (path, PathStrokeType (1.8f, PathStrokeType::curved, PathStrokeType::rounded));

    // the live signal, as dots riding the curve
    if (look().motion && peakHold > 1.0e-4f)
    {
        const int w = proc.scopeWrite.load (std::memory_order_acquire);
        constexpr int dots = 160;
        for (int k = 0; k < dots; ++k)
        {
            const float in = proc.scopeIn[(size_t) ((w - 1 - k * 3) & (DistProcessor::scopeSize - 1))];
            const float x = drawDomain ? jlimit (-1.0f, 1.0f, drive * in + bias) : jlimit (-1.0f, 1.0f, in);
            const auto pt = toScreen (x, jlimit (-yRange, yRange, f (x)));
            g.setColour (col::yellow.withAlpha (0.55f * (1.0f - (float) k / (float) dots)));
            g.fillEllipse (Rectangle<float> (4.0f, 4.0f).withCentre (pt));
        }
    }

    g.setFont (uiFont (9.5f, true));
    g.setColour (col::dim);
    g.drawText (drawDomain ? "IN (after drive)" : "IN", p.reduced (4.0f).removeFromBottom (12.0f), Justification::bottomRight);
    g.drawText ("OUT", p.reduced (4.0f).removeFromTop (12.0f), Justification::topLeft);

    if (drawingEnabled() && ! drawing)
    {
        g.setColour (col::text.withAlpha (0.55f));
        g.drawText ("click and drag to draw", p.reduced (6.0f).removeFromBottom (30.0f), Justification::centredBottom);
    }
}

void CurveView::mouseDown (const MouseEvent& e)
{
    if (! drawingEnabled())
        return;

    edit = proc.getCurve();
    drawing = true;
    const auto p = plot();
    lastX = jlimit (-1.0f, 1.0f, (e.position.x - p.getX()) / p.getWidth() * 2.0f - 1.0f);
    lastY = jlimit (-1.0f, 1.0f, (p.getCentreY() - e.position.y) / (0.5f * p.getHeight()) * yRange);
    drawTo (e.position);
}

void CurveView::mouseDrag (const MouseEvent& e)
{
    if (drawing)
        drawTo (e.position);
}

void CurveView::mouseUp (const MouseEvent&)
{
    if (drawing)
    {
        drawing = false;
        proc.commitCurve();
        repaint();
    }
}

void CurveView::drawTo (Point<float> s)
{
    const auto p = plot();
    const float x = jlimit (-1.0f, 1.0f, (s.x - p.getX()) / p.getWidth() * 2.0f - 1.0f);
    const float y = jlimit (-1.0f, 1.0f, (p.getCentreY() - s.y) / (0.5f * p.getHeight()) * yRange);

    auto index = [] (float v) { return roundToInt ((v + 1.0f) * 0.5f * (float) (dist::curveSize - 1)); };
    const int mid = (dist::curveSize - 1) / 2;
    auto set = [&] (int i, float v)
    {
        if (symmetric)
        {
            if (i == mid)
                v = 0.0f;
            edit[(size_t) (dist::curveSize - 1 - i)] = -v;
        }
        edit[(size_t) i] = v;
    };

    const int i0 = index (lastX), i1 = index (x);
    if (i0 == i1)
        set (i1, y);
    else
    {
        const int dir = i1 > i0 ? 1 : -1;
        for (int i = i0; i != i1 + dir; i += dir)
            set (i, lastY + (y - lastY) * (float) (i - i0) / (float) (i1 - i0));
    }

    lastX = x;
    lastY = y;
    proc.setCurve (edit);
    repaint();
}

//==============================================================================
void Scope::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (col::bg.withAlpha (0.75f));
    g.fillRoundedRectangle (r, 6.0f);
    r = r.reduced (8.0f, 6.0f);

    g.setColour (col::grid);
    g.drawHorizontalLine (roundToInt (r.getCentreY()), r.getX(), r.getRight());

    constexpr int window = 3072;   // ~64 ms at 48 kHz
    const int w = proc.scopeWrite.load (std::memory_order_acquire);
    const int start = w - window;
    const int cols = jmax (1, (int) r.getWidth());
    const float cy = r.getCentreY();

    // zoom in on quiet signals (never more than 4x)
    float peak = 0.25f;
    for (int i = start; i < w; ++i)
        peak = jmax (peak, std::abs (proc.scopeIn[(size_t) (i & (DistProcessor::scopeSize - 1))]),
                     std::abs (proc.scopeOut[(size_t) (i & (DistProcessor::scopeSize - 1))]));
    const float half = r.getHeight() * 0.5f / jmin (peak, 1.0f);

    for (int pass = 0; pass < 2; ++pass)
    {
        const auto& data = pass == 0 ? proc.scopeIn : proc.scopeOut;
        g.setColour (pass == 0 ? col::dim.withAlpha (0.45f) : col::pink);

        for (int c = 0; c < cols; ++c)
        {
            const int a = start + c * window / cols, b = start + (c + 1) * window / cols;
            float lo = 1.0f, hi = -1.0f;
            for (int i = a; i < jmax (a + 1, b); ++i)
            {
                const float v = jlimit (-1.0f, 1.0f, data[(size_t) (i & (DistProcessor::scopeSize - 1))]);  // (clipped at full scale)
                lo = jmin (lo, v);
                hi = jmax (hi, v);
            }
            g.fillRect (r.getX() + (float) c, cy - hi * half, 1.0f, jmax (1.0f, (hi - lo) * half));
        }
    }

    auto lab = r.removeFromTop (12.0f);
    g.setFont (uiFont (9.5f, true));
    g.setColour (col::dim);
    g.drawText ("IN", lab.removeFromLeft (18.0f), Justification::topLeft);
    g.setColour (col::pink);
    g.drawText ("OUT", lab.removeFromLeft (30.0f), Justification::topLeft);
}

//==============================================================================
void HorseArt::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();

    g.setColour (col::panel.withMultipliedAlpha (col::panelAlpha));
    g.fillRoundedRectangle (r.reduced (2.0f), 7.0f);
    g.setColour (col::pink.withAlpha (0.35f + 0.4f * level));
    g.drawRoundedRectangle (r.reduced (2.0f), 7.0f, 1.5f + 2.0f * level);

    auto titleArea = r.removeFromTop (64.0f);
    g.setFont (uiFont (40.0f, true));
    g.setColour (col::pink);
    g.drawText ("DISTHORSETION", titleArea.translated (0.0f, 6.0f), Justification::centred);
    g.setFont (uiFont (12.0f, true));
    g.setColour (col::dim);
    g.drawText ("extreme foldback. one knob. it says horse on it.", r.removeFromTop (18.0f), Justification::centred);

    // two horses (the chess knight glyph), facing the knob
    if (! triedGlyph)
    {
        triedGlyph = true;
        GlyphArrangement ga;
        ga.addLineOfText (Font (FontOptions (200.0f)), String::charToString ((juce_wchar) 0x265E), 0.0f, 0.0f);
        ga.createPath (horse);
    }
    if (horse.isEmpty())
        return;

    const float side = jmin (180.0f, (knobArea.getX() - r.getX()) - 50.0f, r.getHeight() - 40.0f);
    const float cyH = r.getCentreY() + 6.0f;
    const auto leftBox = Rectangle<float> (side, side).withCentre ({ (r.getX() + knobArea.getX()) * 0.5f, cyH });
    const auto rightBox = Rectangle<float> (side, side).withCentre ({ (knobArea.getRight() + r.getRight()) * 0.5f, cyH });

    for (int i = 0; i < 2; ++i)
    {
        auto p = horse;
        if (i == 0)   // the glyph faces left, so the left horse is mirrored to face the knob
            p.applyTransform (AffineTransform::scale (-1.0f, 1.0f));
        const auto box = i == 0 ? leftBox : rightBox;
        p.applyTransform (p.getTransformToScaleToFit (box, true));

        const float rock = std::sin (wobble + (float) i * 1.7f) * level * 0.25f;
        const auto c = box.getCentre();
        p.applyTransform (AffineTransform::rotation (i == 0 ? -rock : rock, c.x, c.y)
                              .translated (0.0f, -std::abs (std::sin (wobble * 0.5f + (float) i)) * level * 10.0f));

        g.setColour (col::pink.withAlpha (0.25f));
        g.fillPath (p, AffineTransform::translation (4.0f, 5.0f));
        g.setColour (col::text);
        g.fillPath (p);
    }
}

//==============================================================================
DistEditor::DistEditor (DistProcessor& p)
    : AudioProcessorEditor (p), proc (p), curve (p), scope (p)
{
    look().load();
    applyTheme (look().theme);
    lnf.refresh();
    setLookAndFeel (&lnf);

    top = std::make_unique<TopBar> (*proc.presets, proc.undoManager, "DISTORTION",
                                    "Distortion At Home v" JucePlugin_VersionString " - At Home Audio");
    top->addExtra (crankBtn, 64, 3);
    top->addExtra (shapeBtn, 64);
    crankBtn.onClick = [this] { setView (0); };
    shapeBtn.onClick = [this] { setView (1); };
    crankBtn.setTooltip ("Just the big knob");
    shapeBtn.setTooltip ("Every control, plus the curve (and drawing your own)");

    top->onTitleTripleClick = [this] { setParam (proc, "horse_mode", proc.horseMode() ? 0.0f : 1.0f); };
    top->onScale = [this] (float s) { setScale (s); };
    top->getScale = [this] { return scale; };
    top->onLookChanged = [this]
    {
        applyTheme (look().theme);
        lnf.refresh();
        applyColours();
        lookDirty = true;
        lookChangedAt = Time::getMillisecondCounterHiRes();
    };

    addAndMakeVisible (content);
    content.addAndMakeVisible (*top);
    content.addMouseListener (this, true);

    for (auto* c : { &panelA, &panelB, &panelC })
        content.addChildComponent (c);

    auto& s = proc.apvts;
    modes = std::make_unique<ChoiceButtons> (s, "mode", StringArray(), 1);
    bigDrive = std::make_unique<Knob> (s, "drive", "Drive");
    bigDrive->setLabelHeight (24, 17.0f);
    bigDrive->setTextBoxHeight (22);
    bigDrive->setValueFontSize (15.0f);
    driveK = std::make_unique<Knob> (s, "drive", "Drive");
    shapeK = std::make_unique<Knob> (s, "shape", "Shape");
    biasK = std::make_unique<Knob> (s, "bias", "Bias");
    crushK = std::make_unique<Knob> (s, "crush", "Crush", col::cyan);
    lowK = std::make_unique<Knob> (s, "low_cut", "Low Cut", col::cyan);
    highK = std::make_unique<Knob> (s, "high_cut", "High Cut", col::cyan);
    mixK = std::make_unique<Knob> (s, "mix", "Mix", col::yellow);
    outK = std::make_unique<Knob> (s, "out", "Output", col::yellow);
    horseK = std::make_unique<Knob> (s, "horse", "Horse");
    horseK->setLabelHeight (26, 20.0f);
    horseK->setTextBoxHeight (22);
    horseK->setValueFontSize (15.0f);
    autoBtn = std::make_unique<ParamToggle> (s, "auto_gain", "AUTO GAIN");

    bigDrive->setTooltip ("How hard the signal hits the curve. Turn it up.");
    driveK->setTooltip ("How hard the signal hits the curve");
    biasK->setTooltip ("Shifts the signal before the curve: lopsided distortion, more even harmonics");
    crushK->setTooltip ("Sample-rate reduction after the curve (holds each value for longer)");
    lowK->setTooltip ("Cuts lows before the distortion (keeps it tight)");
    highK->setTooltip ("Cuts highs after the distortion (tames fizz)");
    mixK->setTooltip ("Dry / distorted blend (the dry signal is delay-matched, so no phasing)");
    outK->setTooltip ("Output level");
    autoBtn->setTooltip ("Keeps the level roughly the same however hard you drive it");
    horseK->setTooltip ("horse");

    modeTip.setFont (uiFont (11.5f));
    modeTip.setJustificationType (Justification::topLeft);
    modeTip.setMinimumHorizontalScale (1.0f);

    symBtn.setClickingTogglesState (true);
    symBtn.setToggleState (true, dontSendNotification);
    symBtn.onClick = [this] { curve.symmetric = symBtn.getToggleState(); };
    symBtn.setTooltip ("Mirror what you draw onto the other half (odd harmonics only)");
    linBtn.onClick = [this]
    {
        dist::Curve c {};
        for (int i = 0; i < dist::curveSize; ++i)
            c[(size_t) i] = -1.0f + 2.0f * (float) i / (float) (dist::curveSize - 1);
        setCurveAndCommit (c);
    };
    sBtn.onClick = [this] { setCurveAndCommit (dist::defaultCurve()); };
    flipBtn.onClick = [this]
    {
        auto c = proc.getCurve();
        for (auto& v : c)
            v = -v;
        setCurveAndCommit (c);
    };
    flipBtn.setTooltip ("Turn the curve upside down");

    leaveBtn.onClick = [this] { setParam (proc, "horse_mode", 0.0f); };

    for (auto* c : std::initializer_list<Component*> { modes.get(), bigDrive.get(), driveK.get(), shapeK.get(), biasK.get(),
                                                      crushK.get(), lowK.get(), highK.get(), mixK.get(), outK.get(), autoBtn.get(),
                                                      &modeTip, &symBtn, &linBtn, &sBtn, &flipBtn, &curve, &scope, &horseArt,
                                                      horseK.get(), &leaveBtn })
        content.addChildComponent (c);

    horseK->toFront (false);
    leaveBtn.toFront (false);

    applyColours();
    setScale (proc.uiScale);
    refreshMode();
    lastMode = proc.currentMode();
    lastHorse = proc.horseMode();
    layout();
    startTimerHz (30);
}

DistEditor::~DistEditor()
{
    stopTimer();
    content.removeMouseListener (this);
    if (lookDirty)
        look().save();
    setLookAndFeel (nullptr);
}

void DistEditor::paint (Graphics& g)
{
    g.fillAll (col::bg);
}

void DistEditor::resized() {}

void DistEditor::mouseDown (const MouseEvent&)
{
    proc.undoManager.beginNewTransaction();   // each click / drag is its own undo step
}

void DistEditor::setScale (float s)
{
    scale = jlimit (0.5f, 2.0f, s);
    proc.uiScale = scale;
    content.setBounds (0, 0, baseW, baseH);
    content.setTransform (AffineTransform::scale (scale));
    setSize (roundToInt ((float) baseW * scale), roundToInt ((float) baseH * scale));
}

void DistEditor::setView (int v)
{
    proc.view = jlimit (0, 1, v);
    layout();
}

void DistEditor::setCurveAndCommit (const dist::Curve& c)
{
    proc.setCurve (c);
    proc.commitCurve();
    curve.repaint();
}

void DistEditor::applyColours()
{
    for (auto* k : { bigDrive.get(), driveK.get(), shapeK.get(), biasK.get(), horseK.get() })
        k->slider.setColour (Slider::rotarySliderFillColourId, col::pink);
    for (auto* k : { crushK.get(), lowK.get(), highK.get() })
        k->slider.setColour (Slider::rotarySliderFillColourId, col::cyan);
    for (auto* k : { mixK.get(), outK.get() })
        k->slider.setColour (Slider::rotarySliderFillColourId, col::yellow);
    for (auto* k : { bigDrive.get(), driveK.get(), shapeK.get(), biasK.get(), crushK.get(), lowK.get(), highK.get(), mixK.get(), outK.get(), horseK.get() })
        k->label.setColour (Label::textColourId, col::dim);

    for (int i = 0; i < modes->size(); ++i)
        modes->getButton (i)->setColour (TextButton::buttonOnColourId, col::pink);
    for (auto* b : { (Button*) autoBtn.get(), (Button*) &crankBtn, (Button*) &shapeBtn, (Button*) &symBtn })
        b->setColour (TextButton::buttonOnColourId, col::pink);

    modeTip.setColour (Label::textColourId, col::dim);
    sendLookAndFeelChange();
    repaint();
}

void DistEditor::refreshMode()
{
    const int m = proc.currentMode();
    shapeK->setLabelText (dist::shapeName (m));
    shapeK->slider.updateText();
    shapeK->setTooltip (dist::modeTip (m));
    modeTip.setText (dist::modeTip (m), dontSendNotification);
    for (int i = 0; i < modes->size(); ++i)
        modes->getButton (i)->setTooltip (dist::modeTip (i));
}

void DistEditor::layout()
{
    content.setBounds (0, 0, baseW, baseH);
    auto r = Rectangle<int> (0, 0, baseW, baseH);
    top->setBounds (r.removeFromTop (56));
    auto body = r.reduced (12, 10);

    const bool horse = proc.horseMode();
    const int view = proc.view;

    for (auto* c : content.getChildren())
        if (c != top.get())
            c->setVisible (false);

    auto show = [] (Component& c, Rectangle<int> b) { c.setBounds (b); c.setVisible (true); };
    auto inside = [] (Panel& pn) { return pn.content().translated (pn.getX(), pn.getY()); };

    crankBtn.setToggleState (view == 0, dontSendNotification);
    shapeBtn.setToggleState (view == 1, dontSendNotification);
    crankBtn.setEnabled (! horse);
    shapeBtn.setEnabled (! horse);

    auto scopeArea = body.removeFromBottom (84);
    body.removeFromBottom (10);
    show (scope, scopeArea);

    if (horse)
    {
        show (horseArt, body);
        auto k = body.withSizeKeepingCentre (220, 240).translated (0, 34);
        horseArt.knobArea = k.toFloat();
        show (*horseK, k);
        show (leaveBtn, body.reduced (12).removeFromTop (26).removeFromRight (140));
        return;
    }

    if (view == 0)
    {
        auto left = body.removeFromLeft (170);
        body.removeFromLeft (10);
        panelA.title = "MODE";
        show (panelA, left);
        modes->setColumns (1);
        show (*modes, inside (panelA).reduced (2, 2));

        auto right = body.removeFromRight (290);
        body.removeFromRight (10);
        panelC.title = "CURVE";
        show (panelC, right);
        auto rc = inside (panelC);
        curve.editable = false;
        show (curve, rc.removeFromTop (180));
        rc.removeFromTop (6);
        auto krow = rc.removeFromTop (96);
        show (*mixK, krow.removeFromLeft (krow.getWidth() / 2).reduced (12, 0));
        show (*outK, krow.reduced (12, 0));
        rc.removeFromTop (8);
        show (*autoBtn, rc.removeFromTop (26).reduced (50, 0));

        panelB.title = {};
        show (panelB, body);
        show (*bigDrive, body.withSizeKeepingCentre (270, 310));
        return;
    }

    // SHAPE
    auto left = body.removeFromLeft (body.getHeight() - 26);
    body.removeFromLeft (10);
    panelA.title = "CURVE";
    show (panelA, left);
    auto lc = inside (panelA);
    curve.editable = true;

    if (proc.currentMode() == dist::Draw)
    {
        auto tools = lc.removeFromBottom (24);
        lc.removeFromBottom (4);
        const int w = tools.getWidth() / 4;
        show (symBtn, tools.removeFromLeft (w + 16).reduced (2, 0));
        show (linBtn, tools.removeFromLeft (w - 6).reduced (2, 0));
        show (sBtn, tools.removeFromLeft (w - 2).reduced (2, 0));
        show (flipBtn, tools.reduced (2, 0));
    }
    show (curve, lc);

    panelB.title = "SHAPE";
    show (panelB, body);
    auto rc = inside (panelB);
    modes->setColumns (4);
    show (*modes, rc.removeFromTop (58));
    rc.removeFromTop (4);
    auto tipRow = rc.removeFromTop (38);
    show (*autoBtn, tipRow.removeFromRight (96).withSizeKeepingCentre (96, 26));
    tipRow.removeFromRight (8);
    show (modeTip, tipRow.withTrimmedLeft (4));
    rc.removeFromTop (6);

    auto row1 = rc.removeFromTop (rc.getHeight() / 2);
    auto row2 = rc;
    auto place = [&] (Rectangle<int> row, std::initializer_list<Knob*> knobs)
    {
        const int w = row.getWidth() / (int) knobs.size();
        for (auto* k : knobs)
            show (*k, row.removeFromLeft (w).reduced (6, 2));
    };
    place (row1, { driveK.get(), shapeK.get(), biasK.get(), crushK.get() });
    place (row2, { lowK.get(), highK.get(), mixK.get(), outK.get() });
}

void DistEditor::timerCallback()
{
    const double now = Time::getMillisecondCounterHiRes();
    const float dt = lastTick > 0.0 ? (float) jlimit (0.001, 0.1, (now - lastTick) * 0.001) : 1.0f / 30.0f;
    lastTick = now;

    if (lookDirty && now - lookChangedAt > 400.0)
    {
        lookDirty = false;
        look().save();
    }

    const int m = proc.currentMode();
    const bool h = proc.horseMode();
    if (m != lastMode || h != lastHorse)
    {
        const bool relayout = h != lastHorse || (m == dist::Draw) != (lastMode == dist::Draw);
        lastMode = m;
        lastHorse = h;
        refreshMode();
        if (relayout)
            layout();
    }

    level = jmax (jmin (1.0f, proc.outPeak.load()), level * 0.86f);
    top->animate (dt, look().motion ? level : 0.0f);

    if (curve.isVisible())
        curve.repaint();
    scope.repaint();

    if (h)
    {
        horseArt.level = look().motion ? level : 0.0f;
        horseArt.wobble += dt * 14.0f;
        horseArt.repaint();
    }
}
