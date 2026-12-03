#include "DrawPage.h"

namespace
{
    constexpr int kMargin = 14;
    constexpr int kPanelH = 226;
    constexpr int kGap    = 8;
    constexpr int kStripH = 64;
    constexpr int kTopPad = 8;

    juce::String formatHz (float f)
    {
        return f >= 1000.0f ? juce::String (f / 1000.0f, 2) + " kHz"
                            : juce::String ((int) std::round (f)) + " Hz";
    }

    juce::String formatPercent (float v)
    {
        const int i = (int) std::round (v);
        return (i > 0 ? "+" : "") + juce::String (i) + " %";
    }
}

//==============================================================================
// SpectrumAnalyser
//==============================================================================
SpectrumAnalyser::SpectrumAnalyser()
{
    preDb.fill (-120.0f);
    postDb.fill (-120.0f);
}

void SpectrumAnalyser::update (TransientShaperProcessor& p)
{
    if (p.getSampleRate() > 0.0)
        sampleRate = p.getSampleRate();

    const int w = p.scope.sampleWrite.load (std::memory_order_acquire);
    run (p.scope.pre,  w, preDb);
    run (p.scope.post, w, postDb);
}

void SpectrumAnalyser::run (const Ring& src, int writePos, std::array<float, numBins>& out)
{
    const int mask = TransientShaperProcessor::ScopeData::sampleRing - 1;

    for (int i = 0; i < fftSize; ++i)
        fftBuf[(size_t) i] = src[(size_t) ((writePos - fftSize + i) & mask)];

    std::fill (fftBuf.begin() + fftSize, fftBuf.end(), 0.0f);
    window.multiplyWithWindowingTable (fftBuf.data(), (size_t) fftSize);
    fft.performFrequencyOnlyForwardTransform (fftBuf.data());

    for (int k = 0; k < numBins; ++k)
    {
        // Hann non normalizzata: una sinusoide piena da' fftSize/4
        const float db = juce::Decibels::gainToDecibels (fftBuf[(size_t) k] * 4.0f / (float) fftSize, -120.0f);
        float& o = out[(size_t) k];
        o += (db - o) * (db > o ? 0.6f : 0.12f);   // attacco rapido, rilascio lento
    }
}

float SpectrumAnalyser::levelDb (bool post, float f0, float f1) const
{
    const auto& db = post ? postDb : preDb;
    const float binHz = (float) (sampleRate / (double) fftSize);
    const float b0 = f0 / binHz, b1 = f1 / binHz;
    const int last = numBins - 1;
    float v;

    if (b1 - b0 < 1.0f)
    {
        const float pos = 0.5f * (b0 + b1);
        const int i = juce::jlimit (0, last, (int) pos);
        const int j = juce::jmin (last, i + 1);
        const float fr = juce::jlimit (0.0f, 1.0f, pos - (float) i);
        v = db[(size_t) i] + (db[(size_t) j] - db[(size_t) i]) * fr;
    }
    else
    {
        v = -120.0f;
        const int i0 = juce::jlimit (0, last, (int) std::ceil (b0));
        const int i1 = juce::jmin (last, (int) std::floor (b1));
        for (int i = i0; i <= i1; ++i)
            v = juce::jmax (v, db[(size_t) i]);
    }

    return v + 4.5f * std::log2 (std::sqrt (f0 * f1) / 1000.0f);
}

//==============================================================================
// EqDisplay
//==============================================================================
EqDisplay::EqDisplay (TransientShaperProcessor& p, int w, const SpectrumAnalyser& a, juce::Colour c)
    : proc (p), which (w), analyser (a), accent (c)
{
    for (int i = 0; i < numNodes; ++i)
    {
        auto& n = nodes[(size_t) i];
        const auto pre = TransientShaperProcessor::eqId (which, "b" + juce::String (i + 1) + "_");

        n.freq  = p.apvts.getParameter (pre + "freq");
        n.gain  = p.apvts.getParameter (pre + "gain");
        n.q     = p.apvts.getParameter (pre + "q");
        n.rFreq = p.apvts.getRawParameterValue (pre + "freq");
        n.rGain = p.apvts.getRawParameterValue (pre + "gain");
        n.rQ    = p.apvts.getRawParameterValue (pre + "q");
    }
}

juce::Rectangle<float> EqDisplay::plot() const
{
    return getLocalBounds().toFloat().withTrimmedLeft (38.0f).withTrimmedRight (12.0f)
                                     .withTrimmedTop (10.0f).withTrimmedBottom (22.0f);
}

float EqDisplay::freqToX (float f) const
{
    const auto a = plot();
    const float t = std::log (juce::jlimit (20.0f, 20000.0f, f) / 20.0f) / std::log (1000.0f);
    return a.getX() + a.getWidth() * t;
}

float EqDisplay::xToFreq (float x) const
{
    const auto a = plot();
    const float t = juce::jlimit (0.0f, 1.0f, (x - a.getX()) / a.getWidth());
    return 20.0f * std::pow (1000.0f, t);
}

float EqDisplay::valueToY (float v) const
{
    const auto a = plot();
    return a.getCentreY() - juce::jlimit (-1.0f, 1.0f, v) * a.getHeight() * 0.5f;
}

float EqDisplay::yToValue (float y) const
{
    const auto a = plot();
    return juce::jlimit (-1.0f, 1.0f, (a.getCentreY() - y) / (a.getHeight() * 0.5f));
}

juce::Point<float> EqDisplay::nodePos (int i) const
{
    const auto& n = nodes[(size_t) i];
    return { freqToX (n.rFreq->load()), valueToY (n.rGain->load() * 0.01f) };
}

int EqDisplay::nodeAt (juce::Point<float> p) const
{
    int best = -1;
    float bestD = 14.0f;

    for (int i = 0; i < numNodes; ++i)
    {
        const float d = nodePos (i).getDistanceFrom (p);
        if (d < bestD)
        {
            bestD = d;
            best = i;
        }
    }
    return best;
}

void EqDisplay::setParam (juce::RangedAudioParameter* p, float value)
{
    if (p != nullptr)
        p->setValueNotifyingHost (p->convertTo0to1 (value));
}

void EqDisplay::setParamDefault (juce::RangedAudioParameter* p)
{
    if (p != nullptr)
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->getDefaultValue());
        p->endChangeGesture();
    }
}

void EqDisplay::beginGesture (int n)
{
    auto& nd = nodes[(size_t) n];
    nd.freq->beginChangeGesture();
    nd.gain->beginChangeGesture();
}

void EqDisplay::endGesture (int n)
{
    auto& nd = nodes[(size_t) n];
    nd.freq->endChangeGesture();
    nd.gain->endChangeGesture();
}

void EqDisplay::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setColour (ui::well());
    g.fillRoundedRectangle (b, 6.0f);

    const auto area = plot();
    const float zeroY = valueToY (0.0f);

    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (area.expanded (1.0f).toNearestInt());

        // Griglia delle frequenze
        for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
        {
            g.setColour (ui::grid());
            g.drawVerticalLine ((int) freqToX (f), area.getY(), area.getBottom());
        }

        // Spettro di sfondo: ingresso (pieno) e uscita (linea)
        constexpr float minDb = -100.0f, maxDb = -20.0f;
        auto dbToY = [&] (float db)
        {
            return juce::jmap (juce::jlimit (minDb, maxDb, db), minDb, maxDb, area.getBottom(), area.getY());
        };
        auto buildSpectrum = [&] (bool post)
        {
            juce::Path p;
            bool first = true;
            for (float x = area.getX(); x <= area.getRight(); x += 3.0f)
            {
                const float y = dbToY (analyser.levelDb (post, xToFreq (x - 1.5f), xToFreq (x + 1.5f)));
                if (first) { p.startNewSubPath (x, y); first = false; }
                else       { p.lineTo (x, y); }
            }
            return p.createPathWithRoundedCorners (3.0f);
        };

        const auto pre = buildSpectrum (false);
        juce::Path preFill (pre);
        preFill.lineTo (area.getRight(), area.getBottom());
        preFill.lineTo (area.getX(), area.getBottom());
        preFill.closeSubPath();
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        g.fillPath (preFill);
        g.setColour (juce::Colours::white.withAlpha (0.16f));
        g.strokePath (pre, juce::PathStrokeType (1.0f));

        g.setColour (accent.withAlpha (0.55f));
        g.strokePath (buildSpectrum (true), juce::PathStrokeType (1.0f));

        // Griglia dei valori
        for (float v : { -1.0f, -0.5f, 0.0f, 0.5f, 1.0f })
        {
            g.setColour (v == 0.0f ? ui::line() : ui::grid());
            g.drawHorizontalLine ((int) valueToY (v), area.getX(), area.getRight());
        }

        // Curva dell'EQ
        juce::Path curve;
        bool first = true;
        for (float x = area.getX(); x <= area.getRight(); x += 2.0f)
        {
            const float y = valueToY (proc.evalEq (which, xToFreq (x)));
            if (first) { curve.startNewSubPath (x, y); first = false; }
            else       { curve.lineTo (x, y); }
        }

        juce::Path fill (curve);
        fill.lineTo (area.getRight(), zeroY);
        fill.lineTo (area.getX(), zeroY);
        fill.closeSubPath();
        g.setColour (accent.withAlpha (0.14f));
        g.fillPath (fill);
        g.setColour (accent);
        g.strokePath (curve, juce::PathStrokeType (1.8f));
    }

    // Etichette dei valori (%)
    g.setFont (ui::font (10.0f));
    g.setColour (ui::textDim());
    for (float v : { -1.0f, -0.5f, 0.0f, 0.5f, 1.0f })
    {
        const juce::String label = (v == 0.0f) ? juce::String ("0")
                                               : juce::String (v > 0.0f ? "+" : "") + juce::String ((int) std::round (v * 100.0f));
        g.drawText (label, juce::Rectangle<float> (0.0f, valueToY (v) - 6.0f, 34.0f, 12.0f), juce::Justification::centredRight);
    }

    // Etichette delle frequenze
    struct FreqLabel { float f; const char* text; };
    const FreqLabel labels[] = { { 20.f, "20" }, { 50.f, "50" }, { 100.f, "100" }, { 200.f, "200" }, { 500.f, "500" },
                                 { 1000.f, "1k" }, { 2000.f, "2k" }, { 5000.f, "5k" }, { 10000.f, "10k" }, { 20000.f, "20k" } };
    for (const auto& l : labels)
        g.drawText (l.text, juce::Rectangle<float> (freqToX (l.f) - 18.0f, area.getBottom() + 4.0f, 36.0f, 12.0f),
                    juce::Justification::centred);

    // Nodi
    for (int i = 0; i < numNodes; ++i)
    {
        const auto p = nodePos (i);
        const bool sel = (i == selected);
        const bool hot = (i == hover) || (i == dragging);

        const float rad = hot ? 8.5f : 7.5f;
        g.setColour (sel ? accent : ui::panel());
        g.fillEllipse (p.x - rad, p.y - rad, rad * 2.0f, rad * 2.0f);
        g.setColour (accent);
        g.drawEllipse (p.x - rad, p.y - rad, rad * 2.0f, rad * 2.0f, 1.6f);
        g.setColour (sel ? ui::well() : ui::text());
        g.setFont (ui::font (10.0f, true));
        g.drawText (juce::String (i + 1), juce::Rectangle<float> (p.x - rad, p.y - rad, rad * 2.0f, rad * 2.0f),
                    juce::Justification::centred);
    }

    // Valori del nodo sotto il mouse
    const int tip = dragging >= 0 ? dragging : hover;
    if (tip >= 0)
    {
        const auto& n = nodes[(size_t) tip];
        const auto p = nodePos (tip);

        const juce::String text = formatHz (n.rFreq->load()) + "    " + formatPercent (n.rGain->load())
                                  + "    Q " + juce::String (n.rQ->load(), 2);

        const float tw = 200.0f, th = 20.0f;
        juce::Rectangle<float> r (juce::jlimit (area.getX(), area.getRight() - tw, p.x - tw * 0.5f),
                                  p.y - 34.0f < area.getY() ? p.y + 14.0f : p.y - 34.0f, tw, th);
        g.setColour (ui::bodyDeep().withAlpha (0.94f));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (ui::line());
        g.drawRoundedRectangle (r, 4.0f, 1.0f);
        g.setColour (ui::text());
        g.setFont (ui::font (11.0f));
        g.drawText (text, r, juce::Justification::centred);
    }

    g.setColour (ui::line());
    g.drawRoundedRectangle (b.reduced (0.5f), 6.0f, 1.0f);
}

void EqDisplay::mouseMove (const juce::MouseEvent& e)
{
    const int h = nodeAt (e.position);
    if (h != hover)
    {
        hover = h;
        setMouseCursor (h >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void EqDisplay::mouseExit (const juce::MouseEvent&)
{
    hover = -1;
    repaint();
}

void EqDisplay::mouseDown (const juce::MouseEvent& e)
{
    dragging = nodeAt (e.position);
    if (dragging >= 0)
    {
        selected = dragging;
        if (onSelect)
            onSelect (dragging);
        beginGesture (dragging);
    }
    repaint();
}

void EqDisplay::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging < 0)
        return;

    auto& n = nodes[(size_t) dragging];

    // Shift = solo quantita' (gain), Alt = solo frequenza
    if (! e.mods.isShiftDown())
        setParam (n.freq, xToFreq (e.position.x));
    if (! e.mods.isAltDown())
        setParam (n.gain, yToValue (e.position.y) * 100.0f);

    repaint();
}

void EqDisplay::mouseUp (const juce::MouseEvent&)
{
    if (dragging >= 0)
        endGesture (dragging);
    dragging = -1;
    repaint();
}

void EqDisplay::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int h = nodeAt (e.position);
    if (h < 0)
        return;

    auto& n = nodes[(size_t) h];
    setParamDefault (n.gain);
    setParamDefault (n.q);
    repaint();
}

void EqDisplay::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    const int n = hover >= 0 ? hover : selected;

    if (n != selected)
    {
        selected = n;
        if (onSelect)
            onSelect (n);
    }

    auto& nd = nodes[(size_t) n];
    const float q = juce::jlimit (0.3f, 8.0f, nd.rQ->load() * std::exp (wheel.deltaY * 1.5f));
    nd.q->beginChangeGesture();
    setParam (nd.q, q);
    nd.q->endChangeGesture();
    repaint();
}

//==============================================================================
// EqPanel
//==============================================================================
EqPanel::EqPanel (TransientShaperProcessor& p, int w, const SpectrumAnalyser& a)
    : proc (p), which (w),
      accent (w == 0 ? ui::attack() : ui::release()),
      display (p, w, a, accent)
{
    addAndMakeVisible (display);

    setupKnob (timeKnob, timeLabel, which == 0 ? "ATTACK TIME" : "RELEASE TIME", 66);
    timeAtt = std::make_unique<SliderAttachment> (
        p.apvts, TransientShaperProcessor::modeParamId (TransientShaperProcessor::modeDraw,
                                                        which == 0 ? "attackTime" : "releaseTime"), timeKnob);

    setupKnob (freqKnob, freqLabel, "FREQ", 58);
    setupKnob (gainKnob, gainLabel, "GAIN", 58);
    setupKnob (qKnob,    qLabel,    "Q",    58);

    gainKnob.setDoubleClickReturnValue (true, 0.0);

    nodeTitle.setFont (ui::font (11.0f, true));
    nodeTitle.setColour (juce::Label::textColourId, accent);
    nodeTitle.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (nodeTitle);

    display.onSelect = [this] (int n) { selectionChanged (n); };
    selectionChanged (display.getSelected());
}

void EqPanel::setupKnob (juce::Slider& s, juce::Label& l, const juce::String& caption, int textWidth)
{
    s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, textWidth, 16);
    s.setColour (juce::Slider::rotarySliderFillColourId, accent);
    s.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f,
                           juce::MathConstants<float>::pi * 2.75f, true);
    addAndMakeVisible (s);

    l.setText (caption, juce::dontSendNotification);
    l.setJustificationType (juce::Justification::centred);
    l.setFont (ui::font (10.5f));
    addAndMakeVisible (l);
}

void EqPanel::selectionChanged (int node)
{
    freqAtt.reset();
    gainAtt.reset();
    qAtt.reset();

    const auto pre = TransientShaperProcessor::eqId (which, "b" + juce::String (node + 1) + "_");
    nodeTitle.setText ("BAND " + juce::String (node + 1), juce::dontSendNotification);

    freqAtt = std::make_unique<SliderAttachment> (proc.apvts, pre + "freq", freqKnob);
    gainAtt = std::make_unique<SliderAttachment> (proc.apvts, pre + "gain", gainKnob);
    qAtt    = std::make_unique<SliderAttachment> (proc.apvts, pre + "q", qKnob);
}

void EqPanel::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setGradientFill (juce::ColourGradient (ui::panel().brighter (0.04f), 0.0f, 0.0f,
                                             ui::panel().darker (0.1f), 0.0f, b.getBottom(), false));
    g.fillRoundedRectangle (b, 12.0f);
    g.setColour (ui::line());
    g.drawRoundedRectangle (b.reduced (0.5f), 12.0f, 1.0f);

    g.setColour (accent);
    g.fillRoundedRectangle (12.0f, 12.0f, 4.0f, 14.0f, 2.0f);
    g.setColour (ui::text());
    g.setFont (ui::font (13.0f, true));
    g.drawText (which == 0 ? "ATTACK EQ" : "RELEASE EQ", juce::Rectangle<float> (24.0f, 9.0f, 200.0f, 20.0f),
                juce::Justification::centredLeft);
}

void EqPanel::resized()
{
    const int colW = 192;
    const int colX = getWidth() - 12 - colW;

    display.setBounds (12, 32, colX - 24, getHeight() - 32 - 12);

    timeLabel.setBounds (colX, 32, colW, 14);
    timeKnob.setBounds (colX + (colW - 100) / 2, 46, 100, 78);

    nodeTitle.setBounds (colX, 132, colW, 14);

    const int cw = colW / 3;
    freqLabel.setBounds (colX,          148, cw, 12);
    freqKnob.setBounds  (colX,          160, cw, 54);
    gainLabel.setBounds (colX + cw,     148, cw, 12);
    gainKnob.setBounds  (colX + cw,     160, cw, 54);
    qLabel.setBounds    (colX + cw * 2, 148, cw, 12);
    qKnob.setBounds     (colX + cw * 2, 160, cw, 54);
}

//==============================================================================
// DrawPage
//==============================================================================
DrawPage::DrawPage (TransientShaperProcessor& p)
    : proc (p), attackPanel (p, 0, analyser), releasePanel (p, 1, analyser)
{
    addAndMakeVisible (attackPanel);
    addAndMakeVisible (releasePanel);

    auto setup = [this] (juce::Slider& s, juce::Label& l, const juce::String& caption)
    {
        s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 16);
        s.setColour (juce::Slider::rotarySliderFillColourId, ui::accentGlobal());
        s.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f,
                               juce::MathConstants<float>::pi * 2.75f, true);
        addAndMakeVisible (s);

        l.setText (caption, juce::dontSendNotification);
        l.setJustificationType (juce::Justification::centred);
        l.setFont (ui::font (10.5f));
        addAndMakeVisible (l);
    };

    setup (thrKnob, thrLabel, "THRESHOLD");
    setup (outKnob, outLabel, "OUTPUT");

    thrAtt = std::make_unique<SliderAttachment> (
        p.apvts, TransientShaperProcessor::modeParamId (TransientShaperProcessor::modeDraw, "threshold"), thrKnob);
    outAtt = std::make_unique<SliderAttachment> (
        p.apvts, TransientShaperProcessor::modeParamId (TransientShaperProcessor::modeDraw, "output"), outKnob);

    startTimerHz (30);
}

DrawPage::~DrawPage()
{
    stopTimer();
}

void DrawPage::timerCallback()
{
    if (! isShowing())
        return;

    analyser.update (proc);
    attackPanel.repaintDisplay();
    releasePanel.repaintDisplay();
}

void DrawPage::resized()
{
    auto r = getLocalBounds();
    r.removeFromTop (kTopPad);
    attackPanel.setBounds (r.removeFromTop (kPanelH).reduced (kMargin, 0));
    r.removeFromTop (kGap);
    releasePanel.setBounds (r.removeFromTop (kPanelH).reduced (kMargin, 0));
    r.removeFromTop (kGap);

    auto strip = r.removeFromTop (kStripH).reduced (kMargin, 0);
    auto outBox = strip.removeFromRight (92);
    auto thrBox = strip.removeFromRight (92);

    outLabel.setBounds (outBox.removeFromTop (12));
    outKnob.setBounds (outBox);
    thrLabel.setBounds (thrBox.removeFromTop (12));
    thrKnob.setBounds (thrBox);
}
