#include "PluginEditor.h"

namespace
{
    constexpr int kWidth     = 900;
    constexpr int kHeader    = 64;
    constexpr int kDisplayH  = 190;
    constexpr int kRowH      = 104;
    constexpr int kBarH      = 34;
    constexpr int kMargin    = 14;
    constexpr int kGap       = 8;
    constexpr int kLeftStrip = 100;
    constexpr int kCols      = 6;

    constexpr int yGlobal   = kHeader + kDisplayH + kGap;
    constexpr int yBar      = yGlobal + kRowH + kGap;
    constexpr int yBands    = yBar + kBarH + kGap;
    constexpr int collapsedH = yBar + kBarH + kMargin;
    constexpr int expandedH  = yBands + 3 * kRowH + 2 * kGap + kMargin;
    constexpr int drawPageH  = kHeader + DrawPage::preferredHeight();

    struct KnobDef { const char* id; const char* name; int row; int col; };

    const KnobDef defs[] =
    {
        // Riga 0: globali
        { "attack",      "Attack",       0, 0 },
        { "sustain",     "Sustain",      0, 1 },
        { "attackTime",  "Attack Time",  0, 2 },
        { "releaseTime", "Release Time", 0, 3 },
        { "threshold",   "Threshold",    0, 4 },
        { "output",      "Output",       0, 5 },
        // Riga 1: Low
        { "b0_attack",   "Attack",       1, 0 },
        { "b0_sustain",  "Sustain",      1, 1 },
        { "b0_atkSpeed", "Atk Speed",    1, 2 },
        { "b0_relSpeed", "Rel Speed",    1, 3 },
        { "xover1",      "Xover L/M",    1, 4 },
        // Riga 2: Mid
        { "b1_attack",   "Attack",       2, 0 },
        { "b1_sustain",  "Sustain",      2, 1 },
        { "b1_atkSpeed", "Atk Speed",    2, 2 },
        { "b1_relSpeed", "Rel Speed",    2, 3 },
        { "xover2",      "Xover M/H",    2, 4 },
        // Riga 3: High
        { "b2_attack",   "Attack",       3, 0 },
        { "b2_sustain",  "Sustain",      3, 1 },
        { "b2_atkSpeed", "Atk Speed",    3, 2 },
        { "b2_relSpeed", "Rel Speed",    3, 3 },
    };

    juce::String formatHz (float f)
    {
        return f >= 1000.0f ? juce::String (f / 1000.0f, 1) + " kHz"
                            : juce::String ((int) std::round (f)) + " Hz";
    }

    void drawNeonPanel (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c)
    {
        const float corner = 14.0f;

        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff181d25), r.getX(), r.getY(),
                                                 juce::Colour (0xff0c0f13), r.getRight(), r.getBottom(), false));
        g.fillRoundedRectangle (r, corner);

        // alone di colore a sinistra
        g.setGradientFill (juce::ColourGradient (c.withAlpha (0.14f), r.getX(), r.getCentreY(),
                                                 c.withAlpha (0.0f), r.getX() + r.getWidth() * 0.45f, r.getCentreY(), false));
        g.fillRoundedRectangle (r, corner);

        // riflesso in basso a destra
        g.setGradientFill (juce::ColourGradient (c.withAlpha (0.16f), r.getRight(), r.getBottom(),
                                                 c.withAlpha (0.0f), r.getRight() - r.getWidth() * 0.35f, r.getY(), false));
        g.fillRoundedRectangle (r, corner);

        // bagliore del bordo
        for (int i = 3; i >= 1; --i)
        {
            g.setColour (c.withAlpha (0.07f));
            g.drawRoundedRectangle (r.expanded ((float) i), corner + (float) i, 1.6f);
        }
        g.setColour (c.withAlpha (0.85f));
        g.drawRoundedRectangle (r, corner, 1.4f);
        g.setColour (juce::Colours::white.withAlpha (0.05f));
        g.drawRoundedRectangle (r.reduced (1.5f), corner - 1.5f, 1.0f);
    }

    void drawWaveIcon (juce::Graphics& g, float cx, float cy, juce::Colour c)
    {
        juce::Path p;
        const float w = 34.0f;
        for (int i = 0; i <= 40; ++i)
        {
            const float t = (float) i / 40.0f;
            const float x = cx - w * 0.5f + t * w;
            const float y = cy - std::sin (t * juce::MathConstants<float>::twoPi * 2.0f)
                                   * 9.0f * std::sin (t * juce::MathConstants<float>::pi);
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        g.setColour (c.withAlpha (0.3f));
        g.strokePath (p, juce::PathStrokeType (5.0f));
        g.setColour (c);
        g.strokePath (p, juce::PathStrokeType (2.0f));
    }

    // Disegna una parola inclinata (italic) con gradiente e bagliore; ritorna il bordo destro
    float drawSlantedWord (juce::Graphics& g, const juce::String& text, float x, float baseline,
                           juce::Colour top, juce::Colour bottom, juce::Colour glow)
    {
        juce::GlyphArrangement ga;
        ga.addLineOfText (ts::font (34.0f, true), text, 0.0f, 0.0f);

        juce::Path p;
        ga.createPath (p);
        p.applyTransform (juce::AffineTransform::shear (-0.22f, 0.0f).followedBy (juce::AffineTransform::translation (x, baseline)));

        juce::DropShadow (glow, 12, { 0, 0 }).drawForPath (g, p);
        g.setGradientFill (juce::ColourGradient (top, 0.0f, baseline - 26.0f, bottom, 0.0f, baseline, false));
        g.fillPath (p);

        return p.getBounds().getRight();
    }
}

//==============================================================================
// LookAndFeel
//==============================================================================
ShaperLookAndFeel::ShaperLookAndFeel()
{
    setColour (juce::Slider::textBoxTextColourId,       juce::Colours::white.withAlpha (0.92f));
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxOutlineColourId,    juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxHighlightColourId,  ts::accent (0).withAlpha (0.4f));
    setColour (juce::Label::textColourId,               juce::Colours::white.withAlpha (0.82f));
}

void ShaperLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h,
                                          float pos, float startAngle, float endAngle,
                                          juce::Slider& s)
{
    auto bounds = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (6.0f);
    const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto centre  = bounds.getCentre();
    const auto accent  = s.findColour (juce::Slider::rotarySliderFillColourId);
    const float lineW  = 4.5f;
    const float angle  = startAngle + pos * (endAngle - startAngle);

    const juce::PathStrokeType stroke (lineW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    const juce::PathStrokeType glow   (lineW + 7.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);

    // Traccia di fondo
    juce::Path track;
    track.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, startAngle, endAngle, true);
    g.setColour (juce::Colour (0xff222831));
    g.strokePath (track, stroke);

    // Arco del valore (bipolare: parte dallo zero)
    float fromAngle = startAngle;
    if (s.getMinimum() < 0.0 && s.getMaximum() > 0.0)
        fromAngle = startAngle + (float) s.valueToProportionOfLength (0.0) * (endAngle - startAngle);

    const float a0 = juce::jmin (fromAngle, angle);
    const float a1 = juce::jmax (fromAngle, angle);

    if (a1 - a0 > 0.01f)
    {
        juce::Path val;
        val.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, a0, a1, true);
        g.setColour (accent.withAlpha (0.20f));
        g.strokePath (val, glow);
        g.setColour (accent.withAlpha (0.35f));
        g.strokePath (val, juce::PathStrokeType (lineW + 3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (accent.brighter (0.15f));
        g.strokePath (val, stroke);
    }

    // Corpo della manopola
    const float bodyR = radius - lineW - 5.0f;
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillEllipse (centre.x - bodyR - 2.0f, centre.y - bodyR - 1.0f, bodyR * 2.0f + 4.0f, bodyR * 2.0f + 4.0f);

    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3f4752), centre.x, centre.y - bodyR,
                                             juce::Colour (0xff15181d), centre.x, centre.y + bodyR, false));
    g.fillEllipse (centre.x - bodyR, centre.y - bodyR, bodyR * 2.0f, bodyR * 2.0f);

    g.setColour (juce::Colours::white.withAlpha (0.09f));
    g.drawEllipse (centre.x - bodyR + 1.5f, centre.y - bodyR + 1.5f, bodyR * 2.0f - 3.0f, bodyR * 2.0f - 3.0f, 1.0f);
    g.setColour (juce::Colours::black.withAlpha (0.7f));
    g.drawEllipse (centre.x - bodyR, centre.y - bodyR, bodyR * 2.0f, bodyR * 2.0f, 1.2f);

    // Indicatore luminoso
    juce::Path pointer;
    pointer.addRoundedRectangle (-1.8f, -bodyR + 3.0f, 3.6f, bodyR * 0.46f, 1.8f);
    const auto xf = juce::AffineTransform::rotation (angle).translated (centre);
    g.setColour (accent.withAlpha (0.35f));
    g.strokePath (pointer, juce::PathStrokeType (4.0f), xf);
    g.setColour (accent.brighter (0.4f));
    g.fillPath (pointer, xf);
}

void ShaperLookAndFeel::drawLabel (juce::Graphics& g, juce::Label& label)
{
    if (auto* s = label.findParentComponentOfClass<juce::Slider>())
    {
        const auto c = s->findColour (juce::Slider::rotarySliderFillColourId);
        auto r = label.getLocalBounds().toFloat().reduced (1.0f);

        g.setColour (juce::Colour (0xff0a0d11));
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (c.withAlpha (0.85f));
        g.drawRoundedRectangle (r, 5.0f, 1.2f);

        if (! label.isBeingEdited())
        {
            g.setColour (juce::Colours::white.withAlpha (0.95f));
            g.setFont (ts::font (13.0f, true));
            g.drawText (label.getText(), label.getLocalBounds(), juce::Justification::centred, false);
        }
        return;
    }

    LookAndFeel_V4::drawLabel (g, label);
}

void ShaperLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&,
                                              bool highlighted, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (2.0f);
    const float rad = r.getHeight() * 0.5f;
    const bool on = b.getToggleState();
    const auto c = ts::accent (0);

    if (on)
    {
        g.setColour (c.withAlpha (0.18f));
        g.fillRoundedRectangle (r, rad);
        g.setColour (c.withAlpha (0.18f));
        g.drawRoundedRectangle (r.expanded (1.5f), rad + 1.5f, 2.5f);
    }
    else if (highlighted || down)
    {
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        g.fillRoundedRectangle (r, rad);
    }

    g.setColour (on ? c : juce::Colours::white.withAlpha (0.25f));
    g.drawRoundedRectangle (r, rad, 1.3f);
}

void ShaperLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    g.setFont (ts::font (11.5f, true));
    g.setColour (b.getToggleState() ? ts::accent (0).brighter (0.4f) : juce::Colours::white.withAlpha (0.55f));
    g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred);
}

//==============================================================================
// ScopeDisplay
//==============================================================================
ScopeDisplay::ScopeDisplay (TransientShaperProcessor& p) : proc (p)
{
    xover[0] = p.apvts.getParameter ("xover1");
    xover[1] = p.apvts.getParameter ("xover2");
    preDb.fill (-120.0f);
    postDb.fill (-120.0f);
    startTimerHz (30);
}

void ScopeDisplay::timerCallback()
{
    for (size_t b = 0; b < shownGain.size(); ++b)
    {
        const float target = proc.bandGainDb[b].load (std::memory_order_relaxed);
        shownGain[b] += (target - shownGain[b]) * 0.35f;
    }

    if (spectrumMode)
    {
        updateSpectrum (proc.scope.pre,  preDb);
        updateSpectrum (proc.scope.post, postDb);
    }

    repaint();
}

void ScopeDisplay::updateSpectrum (const Ring& src, std::array<float, numBins>& out)
{
    const int mask = TransientShaperProcessor::ScopeData::sampleRing - 1;
    const int w = proc.scope.sampleWrite.load (std::memory_order_acquire);

    for (int i = 0; i < fftSize; ++i)
        fftBuf[(size_t) i] = src[(size_t) ((w - fftSize + i) & mask)];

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

float ScopeDisplay::dbAtRange (const std::array<float, numBins>& db, float f0, float f1) const
{
    const double sr = proc.getSampleRate() > 0.0 ? proc.getSampleRate() : 44100.0;
    const float binHz = (float) (sr / (double) fftSize);
    const float b0 = f0 / binHz, b1 = f1 / binHz;
    const int last = numBins - 1;

    if (b1 - b0 < 1.0f)
    {
        const float pos = 0.5f * (b0 + b1);
        const int i = juce::jlimit (0, last, (int) pos);
        const int j = juce::jmin (last, i + 1);
        const float fr = juce::jlimit (0.0f, 1.0f, pos - (float) i);
        return db[(size_t) i] + (db[(size_t) j] - db[(size_t) i]) * fr;
    }

    float m = -120.0f;
    const int i0 = juce::jlimit (0, last, (int) std::ceil (b0));
    const int i1 = juce::jmin (last, (int) std::floor (b1));
    for (int i = i0; i <= i1; ++i)
        m = juce::jmax (m, db[(size_t) i]);
    return m;
}

juce::Rectangle<float> ScopeDisplay::plotArea() const
{
    return getLocalBounds().toFloat().reduced (5.0f).reduced (10.0f, 8.0f);
}

float ScopeDisplay::freqToX (float f) const
{
    const auto a = plotArea();
    const float t = std::log (juce::jlimit (20.0f, 20000.0f, f) / 20.0f) / std::log (1000.0f);
    return a.getX() + a.getWidth() * t;
}

float ScopeDisplay::xToFreq (float x) const
{
    const auto a = plotArea();
    const float t = juce::jlimit (0.0f, 1.0f, (x - a.getX()) / a.getWidth());
    return 20.0f * std::pow (1000.0f, t);
}

void ScopeDisplay::getCrossovers (float& f1, float& f2) const
{
    f1 = proc.apvts.getRawParameterValue ("xover1")->load();
    f2 = juce::jmax (proc.apvts.getRawParameterValue ("xover2")->load(), f1 * 1.5f);
}

int ScopeDisplay::crossoverNear (float x) const
{
    float f1, f2;
    getCrossovers (f1, f2);
    const float d1 = std::abs (x - freqToX (f1));
    const float d2 = std::abs (x - freqToX (f2));
    if (juce::jmin (d1, d2) > 22.0f)
        return -1;
    return d1 <= d2 ? 0 : 1;
}

void ScopeDisplay::paintLegend (juce::Graphics& g, juce::Rectangle<float> area, bool bandColoured)
{
    const float y = area.getBottom() - 12.0f;
    const float x = area.getX() + 4.0f;

    g.setColour (juce::Colours::white.withAlpha (0.55f));
    g.fillEllipse (x, y + 1.0f, 7.0f, 7.0f);
    g.setFont (ts::font (10.0f, true));
    g.drawText ("IN", juce::Rectangle<float> (x + 11.0f, y - 1.0f, 20.0f, 12.0f), juce::Justification::centredLeft);

    const float x2 = x + 40.0f;
    if (bandColoured)
    {
        juce::ColourGradient gr (ts::accent (1), x2, 0.0f, ts::accent (3), x2 + 7.0f, 0.0f, false);
        gr.addColour (0.5, ts::accent (2));
        g.setGradientFill (gr);
    }
    else
        g.setColour (ts::accent (0));

    g.fillEllipse (x2, y + 1.0f, 7.0f, 7.0f);
    g.setColour (juce::Colours::white.withAlpha (0.8f));
    g.drawText ("OUT", juce::Rectangle<float> (x2 + 11.0f, y - 1.0f, 26.0f, 12.0f), juce::Justification::centredLeft);
}

void ScopeDisplay::paint (juce::Graphics& g)
{
    const auto frame = getLocalBounds().toFloat().reduced (5.0f);

    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff0b0e13), 0.0f, frame.getY(),
                                             juce::Colour (0xff12161d), 0.0f, frame.getBottom(), false));
    g.fillRoundedRectangle (frame, 12.0f);

    {
        juce::Graphics::ScopedSaveState ss (g);
        juce::Path clip;
        clip.addRoundedRectangle (frame, 12.0f);
        g.reduceClipRegion (clip);

        if (spectrumMode)
            paintSpectrum (g, frame, plotArea());
        else
            paintWaveform (g, plotArea());
    }

    // Bordo neon con gradiente delle 3 bande
    juce::ColourGradient border (ts::accent (1), frame.getX(), 0.0f, ts::accent (3), frame.getRight(), 0.0f, false);
    border.addColour (0.5, ts::accent (2));

    for (int i = 3; i >= 1; --i)
    {
        auto gl = border;
        gl.multiplyOpacity (0.10f);
        g.setGradientFill (gl);
        g.drawRoundedRectangle (frame.expanded ((float) i), 12.0f + (float) i, 1.6f);
    }

    auto crisp = border;
    crisp.multiplyOpacity (0.95f);
    g.setGradientFill (crisp);
    g.drawRoundedRectangle (frame, 12.0f, 1.6f);
}

void ScopeDisplay::paintSpectrum (juce::Graphics& g, juce::Rectangle<float> frame, juce::Rectangle<float> area)
{
    float f1, f2;
    getCrossovers (f1, f2);
    const float x1 = freqToX (f1), x2 = freqToX (f2);
    const float edges[4] = { frame.getX(), x1, x2, frame.getRight() };
    const char* names[3] = { "LOW", "MID", "HIGH" };

    const auto curveArea = area.withTrimmedTop (22.0f).withTrimmedBottom (18.0f);
    const float midY = curveArea.getCentreY();
    const float maxH = curveArea.getHeight() * 0.42f;

    constexpr float minDb = -100.0f, maxDb = -20.0f;
    auto dbToY = [&] (float db)
    {
        return juce::jmap (juce::jlimit (minDb, maxDb, db), minDb, maxDb, curveArea.getBottom(), curveArea.getY());
    };

    // Regioni colorate delle bande
    juce::Rectangle<float> regions[3];
    for (int i = 0; i < 3; ++i)
    {
        const auto c = ts::accent (i + 1);
        regions[i] = { edges[i], frame.getY(), edges[i + 1] - edges[i], frame.getHeight() };

        g.setGradientFill (juce::ColourGradient (c.withAlpha (0.34f), 0.0f, frame.getY(),
                                                 c.withAlpha (0.05f), 0.0f, frame.getBottom(), false));
        g.fillRect (regions[i]);

        g.setColour (c.withAlpha (0.22f));
        g.drawHorizontalLine ((int) midY, regions[i].getX(), regions[i].getRight());

        auto text = regions[i].reduced (10.0f, 7.0f).removeFromTop (16.0f);
        g.setColour (c);
        g.setFont (ts::font (13.0f, true));
        g.drawText (names[i], text, juce::Justification::topLeft);

        const float gdb = shownGain[(size_t) i];
        g.setColour (c.withAlpha (0.9f));
        g.setFont (ts::font (12.0f));
        g.drawText ((gdb >= 0.0f ? "+" : "") + juce::String (gdb, 1) + " dB", text, juce::Justification::topRight);
    }

    // Griglia
    g.setFont (ts::font (10.0f));
    for (float f : { 100.0f, 1000.0f, 10000.0f })
    {
        const float x = freqToX (f);
        g.setColour (juce::Colours::white.withAlpha (0.08f));
        g.drawVerticalLine ((int) x, curveArea.getY(), curveArea.getBottom());
        g.setColour (juce::Colours::white.withAlpha (0.38f));
        g.drawText (f >= 1000.0f ? juce::String ((int) (f / 1000.0f)) + "k" : juce::String ((int) f),
                    juce::Rectangle<float> (x - 20.0f, area.getBottom() - 13.0f, 40.0f, 12.0f),
                    juce::Justification::centred);
    }

    // Curve spettrali
    auto buildCurve = [&] (const std::array<float, numBins>& db)
    {
        juce::Path p;
        bool first = true;
        for (float x = curveArea.getX(); x <= curveArea.getRight(); x += 3.0f)
        {
            const float fa = xToFreq (x - 1.5f), fb = xToFreq (x + 1.5f);
            const float fc = std::sqrt (fa * fb);
            const float tilt = 4.5f * std::log2 (fc / 1000.0f);   // compensazione 4.5 dB/ottava
            const float y = dbToY (dbAtRange (db, fa, fb) + tilt);
            if (first) { p.startNewSubPath (x, y); first = false; }
            else       { p.lineTo (x, y); }
        }
        return p.createPathWithRoundedCorners (4.0f);
    };

    const auto prePath  = buildCurve (preDb);
    const auto postPath = buildCurve (postDb);

    juce::Path preFill (prePath);
    preFill.lineTo (curveArea.getRight(), curveArea.getBottom());
    preFill.lineTo (curveArea.getX(), curveArea.getBottom());
    preFill.closeSubPath();
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.13f), 0.0f, curveArea.getY(),
                                             juce::Colours::white.withAlpha (0.0f), 0.0f, curveArea.getBottom(), false));
    g.fillPath (preFill);
    g.setColour (juce::Colours::white.withAlpha (0.5f));
    g.strokePath (prePath, juce::PathStrokeType (1.2f));

    for (int i = 0; i < 3; ++i)
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (regions[i].toNearestInt());
        const auto c = ts::accent (i + 1);
        g.setColour (c.withAlpha (0.22f));
        g.strokePath (postPath, juce::PathStrokeType (6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (c.brighter (0.3f));
        g.strokePath (postPath, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // Indicatori del gain live (su = boost, giu = cut)
    for (int i = 0; i < 3; ++i)
    {
        const auto c = ts::accent (i + 1);
        const float h = juce::jlimit (-1.0f, 1.0f, shownGain[(size_t) i] / 18.0f) * maxH;
        juce::Rectangle<float> pill (regions[i].getCentreX() - 11.0f, midY - h - 4.0f, 22.0f, 8.0f);
        g.setColour (c.withAlpha (0.30f));
        g.fillRoundedRectangle (pill.expanded (3.0f), 7.0f);
        g.setColour (c.brighter (0.3f));
        g.fillRoundedRectangle (pill, 4.0f);
    }

    // Crossover trascinabili
    const float xs[2] = { x1, x2 };
    const float fs[2] = { f1, f2 };
    for (int i = 0; i < 2; ++i)
    {
        const bool active = (dragging == i);
        g.setColour (juce::Colours::white.withAlpha (active ? 1.0f : 0.8f));
        g.fillRect (xs[i] - 0.75f, frame.getY(), 1.5f, frame.getHeight());

        const float lw = 58.0f;
        juce::Rectangle<float> pill (xs[i] - lw * 0.5f, area.getBottom() - 32.0f, lw, 16.0f);
        g.setColour (juce::Colour (0xff0b0e13).withAlpha (0.92f));
        g.fillRoundedRectangle (pill, 8.0f);
        g.setColour (juce::Colours::white.withAlpha (0.35f));
        g.drawRoundedRectangle (pill, 8.0f, 1.0f);
        g.setColour (juce::Colours::white.withAlpha (active ? 1.0f : 0.88f));
        g.setFont (ts::font (10.5f, true));
        g.drawText (formatHz (fs[i]), pill, juce::Justification::centred);
    }

    paintLegend (g, area, true);
}

void ScopeDisplay::paintWaveform (juce::Graphics& g, juce::Rectangle<float> area)
{
    const float cy = area.getCentreY();
    const float halfH = area.getHeight() * 0.46f;

    // Griglia
    g.setColour (juce::Colours::white.withAlpha (0.05f));
    for (int i = -2; i <= 2; ++i)
        g.drawHorizontalLine ((int) (cy + (float) i * halfH * 0.5f), area.getX(), area.getRight());
    g.setColour (juce::Colours::white.withAlpha (0.12f));
    g.drawHorizontalLine ((int) cy, area.getX(), area.getRight());

    const int cols = juce::jmax (2, (int) (area.getWidth() / 2.0f));
    const int mask = TransientShaperProcessor::ScopeData::peakRing - 1;
    const int pw   = proc.scope.peakWrite.load (std::memory_order_acquire);

    auto shape = [halfH] (float v)
    {
        return std::pow (juce::jlimit (0.0f, 1.0f, v), 0.7f) * halfH;
    };

    auto build = [&] (const std::array<float, TransientShaperProcessor::ScopeData::peakRing>& arr)
    {
        juce::Path p;
        for (int c = 0; c < cols; ++c)
        {
            const float x = area.getX() + area.getWidth() * (float) c / (float) (cols - 1);
            const float y = cy - shape (arr[(size_t) ((pw - cols + c) & mask)]);
            if (c == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        for (int c = cols - 1; c >= 0; --c)
        {
            const float x = area.getX() + area.getWidth() * (float) c / (float) (cols - 1);
            p.lineTo (x, cy + shape (arr[(size_t) ((pw - cols + c) & mask)]));
        }
        p.closeSubPath();
        return p;
    };

    const auto prePath  = build (proc.scope.prePeak);
    const auto postPath = build (proc.scope.postPeak);
    const auto c = ts::accent (0);

    g.setColour (juce::Colours::white.withAlpha (0.15f));
    g.fillPath (prePath);
    g.setColour (juce::Colours::white.withAlpha (0.45f));
    g.strokePath (prePath, juce::PathStrokeType (1.0f));

    g.setGradientFill (juce::ColourGradient (c.withAlpha (0.45f), 0.0f, cy - halfH,
                                             c.withAlpha (0.12f), 0.0f, cy, false));
    g.fillPath (postPath);
    g.setColour (c.withAlpha (0.25f));
    g.strokePath (postPath, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (c.brighter (0.4f));
    g.strokePath (postPath, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    paintLegend (g, area, false);
}

void ScopeDisplay::mouseMove (const juce::MouseEvent& e)
{
    setMouseCursor (spectrumMode && crossoverNear (e.position.x) >= 0 ? juce::MouseCursor::LeftRightResizeCursor
                                                                       : juce::MouseCursor::NormalCursor);
}

void ScopeDisplay::mouseDown (const juce::MouseEvent& e)
{
    dragging = spectrumMode ? crossoverNear (e.position.x) : -1;
    if (dragging >= 0 && xover[dragging] != nullptr)
        xover[dragging]->beginChangeGesture();
}

void ScopeDisplay::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging >= 0 && xover[dragging] != nullptr)
        xover[dragging]->setValueNotifyingHost (xover[dragging]->convertTo0to1 (xToFreq (e.position.x)));
}

void ScopeDisplay::mouseUp (const juce::MouseEvent&)
{
    if (dragging >= 0 && xover[dragging] != nullptr)
        xover[dragging]->endChangeGesture();
    dragging = -1;
}

//==============================================================================
// ExpandBar
//==============================================================================
void ExpandBar::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat().reduced (3.0f);
    const float rad = b.getHeight() * 0.5f;

    g.setColour (juce::Colour (hover ? 0xff1d232c : 0xff131820));
    g.fillRoundedRectangle (b, rad);

    juce::ColourGradient grad (ts::accent (1), b.getX(), 0.0f, ts::accent (3), b.getRight(), 0.0f, false);
    grad.addColour (0.5, ts::accent (2));

    auto glow = grad;
    glow.multiplyOpacity (hover ? 0.25f : 0.12f);
    g.setGradientFill (glow);
    g.drawRoundedRectangle (b.expanded (2.0f), rad + 2.0f, 3.0f);

    grad.multiplyOpacity (0.9f);
    g.setGradientFill (grad);
    g.drawRoundedRectangle (b, rad, 1.4f);

    for (int i = 0; i < 3; ++i)
    {
        g.setColour (ts::accent (i + 1));
        g.fillEllipse (b.getX() + 22.0f + (float) i * 14.0f, b.getCentreY() - 3.5f, 7.0f, 7.0f);
    }

    g.setColour (juce::Colours::white.withAlpha (0.88f));
    g.setFont (ts::font (12.5f, true));
    g.drawText (expanded ? "HIDE BAND CONTROLS" : "BAND CONTROLS", b, juce::Justification::centred);

    const float cx = b.getRight() - 28.0f, cy = b.getCentreY();
    juce::Path tri;
    if (expanded) tri.addTriangle (cx - 6.0f, cy + 3.0f, cx + 6.0f, cy + 3.0f, cx, cy - 4.0f);
    else          tri.addTriangle (cx - 6.0f, cy - 3.0f, cx + 6.0f, cy - 3.0f, cx, cy + 4.0f);
    g.fillPath (tri);
}

//==============================================================================
// Editor
//==============================================================================
TransientShaperEditor::TransientShaperEditor (TransientShaperProcessor& p)
    : AudioProcessorEditor (&p), display (p), drawPage (p)
{
    setLookAndFeel (&laf);

    addAndMakeVisible (display);
    addAndMakeVisible (bar);
    bar.onClick = [this] { setExpanded (! expanded); };

    specBtn.setButtonText ("SPECTRUM");
    waveBtn.setButtonText ("WAVEFORM");
    for (auto* b : { &specBtn, &waveBtn })
    {
        b->setClickingTogglesState (true);
        b->setRadioGroupId (101);
        addAndMakeVisible (*b);
    }
    specBtn.setToggleState (true, juce::dontSendNotification);
    specBtn.onClick = [this] { display.setSpectrumMode (true); };
    waveBtn.onClick = [this] { display.setSpectrumMode (false); };

    // Schede pagina: BANDS / DRAW
    addChildComponent (drawPage);
    bandsTab.setButtonText ("BANDS");
    drawTab.setButtonText ("DRAW");
    for (auto* b : { &bandsTab, &drawTab })
    {
        b->setClickingTogglesState (true);
        b->setRadioGroupId (102);
        addAndMakeVisible (*b);
    }
    bandsTab.setToggleState (true, juce::dontSendNotification);
    bandsTab.onClick = [this]
    {
        if (modeAttachment) modeAttachment->setValueAsCompleteGesture (0.0f);
        setPage (0);
    };
    drawTab.onClick = [this]
    {
        if (modeAttachment) modeAttachment->setValueAsCompleteGesture (1.0f);
        setPage (1);
    };

    for (const auto& d : defs)
    {
        auto k = std::make_unique<Knob>();
        k->row = d.row;
        k->col = d.col;

        k->label.setText (d.name, juce::dontSendNotification);
        k->label.setJustificationType (juce::Justification::centred);
        k->label.setFont (ts::font (12.5f));
        k->slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 74, 20);
        k->slider.setColour (juce::Slider::rotarySliderFillColourId, ts::accent (d.row));
        k->slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f,
                                       juce::MathConstants<float>::pi * 2.75f, true);

        addAndMakeVisible (k->slider);
        addAndMakeVisible (k->label);

        k->attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
            p.apvts, d.id, k->slider);

        const juce::String id (d.id);
        if (id.endsWith ("attack") || id.endsWith ("sustain"))
            k->slider.setDoubleClickReturnValue (true, 0.0);

        knobs.push_back (std::move (k));
    }

    modeAttachment = std::make_unique<juce::ParameterAttachment> (
        *p.apvts.getParameter ("mode"),
        [this] (float v) { setPage (v > 0.5f ? 1 : 0); });
    modeAttachment->sendInitialUpdate();
}

TransientShaperEditor::~TransientShaperEditor()
{
    setLookAndFeel (nullptr);
}

void TransientShaperEditor::setExpanded (bool shouldExpand)
{
    expanded = shouldExpand;
    bar.setExpanded (expanded);
    refreshPage();
}

void TransientShaperEditor::setPage (int newPage)
{
    page = newPage;
    bandsTab.setToggleState (page == 0, juce::dontSendNotification);
    drawTab.setToggleState (page == 1, juce::dontSendNotification);
    refreshPage();
}

void TransientShaperEditor::refreshPage()
{
    const bool draw = (page == 1);

    display.setVisible (! draw);
    bar.setVisible (! draw);
    specBtn.setVisible (! draw);
    waveBtn.setVisible (! draw);
    drawPage.setVisible (draw);

    for (auto& k : knobs)
    {
        const bool visible = ! draw && ((k->row == 0) || expanded);
        k->slider.setVisible (visible);
        k->label.setVisible (visible);
    }

    setSize (kWidth, draw ? drawPageH : (expanded ? expandedH : collapsedH));
    repaint();
}

juce::Rectangle<int> TransientShaperEditor::panelRect (int row) const
{
    const int y = (row == 0) ? yGlobal : yBands + (row - 1) * (kRowH + kGap);
    return { kMargin, y, getWidth() - 2 * kMargin, kRowH };
}

void TransientShaperEditor::paint (juce::Graphics& g)
{
    // Sfondo
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1a2230), (float) getWidth() * 0.5f, 0.0f,
                                             juce::Colour (0xff090b0f), (float) getWidth() * 0.5f, (float) getHeight(), true));
    g.fillAll();

    // Pagina DRAW: fondo piatto e sobrio sotto l'intestazione
    if (page == 1)
    {
        g.setColour (pro::bg());
        g.fillRect (getLocalBounds().withTrimmedTop (kHeader));
    }

    // Logo: tre barre luminose (le tre bande)
    const juce::Colour barCols[3] = { ts::accent (3), ts::accent (1), ts::accent (2) };
    const int barH[3] = { 22, 36, 28 };
    for (int i = 0; i < 3; ++i)
    {
        juce::Rectangle<int> r (24 + i * 13, 50 - barH[i], 8, barH[i]);
        juce::DropShadow (barCols[i].withAlpha (0.8f), 10, { 0, 0 }).drawForRectangle (g, r);
        g.setGradientFill (juce::ColourGradient (barCols[i].brighter (0.3f), 0.0f, (float) r.getY(),
                                                 barCols[i], 0.0f, (float) r.getBottom(), false));
        g.fillRoundedRectangle (r.toFloat(), 3.0f);
    }

    // Titolo
    const float end = drawSlantedWord (g, "JIMMY", 72.0f, 46.0f,
                                       juce::Colours::white, juce::Colour (0xffaab4c4),
                                       juce::Colours::white.withAlpha (0.35f));
    drawSlantedWord (g, "TRANSIENT", end + 14.0f, 46.0f,
                     juce::Colour (0xffffb347), juce::Colour (0xffff5a1f),
                     juce::Colour (0xffff7a2a).withAlpha (0.8f));

    // Pannelli
    const char* names[] = { "GLOBAL", "LOW", "MID", "HIGH" };
    const int rowsToDraw = (page == 1) ? 0 : (expanded ? 4 : 1);

    for (int r = 0; r < rowsToDraw; ++r)
    {
        const auto pr = panelRect (r).toFloat();
        const auto c = ts::accent (r);

        drawNeonPanel (g, pr, c);

        // barra di accento
        g.setColour (c.withAlpha (0.3f));
        g.fillRoundedRectangle (pr.getX() + 8.0f, pr.getY() + 13.0f, 8.0f, pr.getHeight() - 26.0f, 4.0f);
        g.setColour (c);
        g.fillRoundedRectangle (pr.getX() + 10.0f, pr.getY() + 14.0f, 4.0f, pr.getHeight() - 28.0f, 2.0f);

        const float cx = pr.getX() + 58.0f;
        drawWaveIcon (g, cx, pr.getCentreY() - 12.0f, c);

        g.setColour (c.brighter (0.15f));
        g.setFont (ts::font (14.0f, true));
        g.drawText (names[r], juce::Rectangle<float> (cx - 40.0f, pr.getCentreY() + 2.0f, 80.0f, 20.0f),
                    juce::Justification::centred);
    }
}

void TransientShaperEditor::resized()
{
    bandsTab.setBounds (470, 20, 90, 28);
    drawTab.setBounds (566, 20, 90, 28);
    drawPage.setBounds (0, kHeader, getWidth(), DrawPage::preferredHeight());

    specBtn.setBounds (getWidth() - kMargin - 80 - 6 - 100, 20, 100, 28);
    waveBtn.setBounds (getWidth() - kMargin - 80, 20, 80, 28);

    display.setBounds (kMargin - 5, kHeader - 5, getWidth() - 2 * kMargin + 10, kDisplayH + 10);
    bar.setBounds (kMargin, yBar, getWidth() - 2 * kMargin, kBarH);

    for (auto& k : knobs)
    {
        auto pr = panelRect (k->row).reduced (0, 4);
        pr.removeFromLeft (kLeftStrip);
        pr.removeFromRight (8);
        const int cellW = pr.getWidth() / kCols;
        auto cell = juce::Rectangle<int> (pr.getX() + k->col * cellW, pr.getY(), cellW, pr.getHeight()).reduced (4, 0);

        k->label.setBounds (cell.removeFromTop (16));
        k->slider.setBounds (cell);
    }
}
