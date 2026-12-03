#include "ScopeDisplay.h"

namespace
{
    juce::String formatHz (float f)
    {
        return f >= 1000.0f ? juce::String (f / 1000.0f, 1) + " kHz"
                            : juce::String ((int) std::round (f)) + " Hz";
    }

    juce::String formatDb (float v)
    {
        return (v >= 0.0f ? "+" : "") + juce::String (v, 1) + " dB";
    }
}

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
    if (! isShowing())
        return;

    for (size_t b = 0; b < shownGain.size(); ++b)
    {
        const float target = proc.bandGainDb[b].load (std::memory_order_relaxed);
        shownGain[b] += (target - shownGain[b]) * 0.35f;
    }
    shownGlobalGain += (proc.globalGainDb.load (std::memory_order_relaxed) - shownGlobalGain) * 0.35f;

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
    const double sampleRate = proc.getSampleRate() > 0.0 ? proc.getSampleRate() : 44100.0;
    const float binHz = (float) (sampleRate / (double) fftSize);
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

    g.setColour (juce::Colours::white.withAlpha (0.5f));
    g.fillEllipse (x, y + 1.0f, 7.0f, 7.0f);
    g.setFont (ui::font (10.0f, true));
    g.setColour (ui::textDim());
    g.drawText ("IN", juce::Rectangle<float> (x + 11.0f, y - 1.0f, 20.0f, 12.0f), juce::Justification::centredLeft);

    const float x2 = x + 40.0f;
    if (bandColoured)
    {
        juce::ColourGradient gr (ui::accentLow(), x2, 0.0f, ui::accentHigh(), x2 + 7.0f, 0.0f, false);
        gr.addColour (0.5, ui::accentMid());
        g.setGradientFill (gr);
    }
    else
        g.setColour (ui::accentGlobal());

    g.fillEllipse (x2, y + 1.0f, 7.0f, 7.0f);
    g.setColour (ui::textDim());
    g.drawText ("OUT", juce::Rectangle<float> (x2 + 11.0f, y - 1.0f, 26.0f, 12.0f), juce::Justification::centredLeft);
}

void ScopeDisplay::paint (juce::Graphics& g)
{
    const auto frame = getLocalBounds().toFloat().reduced (5.0f);

    g.setGradientFill (juce::ColourGradient (ui::well(), 0.0f, frame.getY(),
                                             ui::well().brighter (0.08f), 0.0f, frame.getBottom(), false));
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

    g.setColour (ui::line());
    g.drawRoundedRectangle (frame.reduced (0.5f), 12.0f, 1.0f);
}

void ScopeDisplay::paintSpectrum (juce::Graphics& g, juce::Rectangle<float> frame, juce::Rectangle<float> area)
{
    float f1 = 0.0f, f2 = 0.0f;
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

    juce::Rectangle<float> regions[3];

    if (showBands)
    {
        // Fasce colorate delle bande
        for (int i = 0; i < 3; ++i)
        {
            const auto c = ui::band (i);
            regions[i] = { edges[i], frame.getY(), edges[i + 1] - edges[i], frame.getHeight() };

            g.setGradientFill (juce::ColourGradient (c.withAlpha (0.30f), 0.0f, frame.getY(),
                                                     c.withAlpha (0.05f), 0.0f, frame.getBottom(), false));
            g.fillRect (regions[i]);

            g.setColour (c.withAlpha (0.22f));
            g.drawHorizontalLine ((int) midY, regions[i].getX(), regions[i].getRight());

            auto text = regions[i].reduced (10.0f, 7.0f).removeFromTop (16.0f);
            g.setColour (c);
            g.setFont (ui::font (13.0f, true));
            g.drawText (names[i], text, juce::Justification::topLeft);

            g.setColour (c.withAlpha (0.9f));
            g.setFont (ui::font (12.0f));
            g.drawText (formatDb (shownGain[(size_t) i]), text, juce::Justification::topRight);
        }
    }
    else
    {
        // Nessuna fascia: solo il guadagno applicato in questo momento
        auto text = frame.reduced (10.0f, 7.0f).removeFromTop (16.0f);
        g.setColour (ui::accentGlobal());
        g.setFont (ui::font (12.0f));
        g.drawText (formatDb (shownGlobalGain), text, juce::Justification::topRight);
    }

    // Griglia
    g.setFont (ui::font (10.0f));
    for (float f : { 100.0f, 1000.0f, 10000.0f })
    {
        const float x = freqToX (f);
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.drawVerticalLine ((int) x, curveArea.getY(), curveArea.getBottom());
        g.setColour (ui::textDim());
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
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.12f), 0.0f, curveArea.getY(),
                                             juce::Colours::white.withAlpha (0.0f), 0.0f, curveArea.getBottom(), false));
    g.fillPath (preFill);
    g.setColour (juce::Colours::white.withAlpha (0.42f));
    g.strokePath (prePath, juce::PathStrokeType (1.2f));

    const juce::PathStrokeType glow (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    const juce::PathStrokeType line (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);

    if (showBands)
    {
        for (int i = 0; i < 3; ++i)
        {
            juce::Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion (regions[i].toNearestInt());
            const auto c = ui::band (i);
            g.setColour (c.withAlpha (0.20f));
            g.strokePath (postPath, glow);
            g.setColour (c.brighter (0.25f));
            g.strokePath (postPath, line);
        }

        // Indicatori del gain live (su = boost, giu = cut)
        for (int i = 0; i < 3; ++i)
        {
            const auto c = ui::band (i);
            const float h = juce::jlimit (-1.0f, 1.0f, shownGain[(size_t) i] / 18.0f) * maxH;
            juce::Rectangle<float> pill (regions[i].getCentreX() - 11.0f, midY - h - 4.0f, 22.0f, 8.0f);
            g.setColour (c.withAlpha (0.28f));
            g.fillRoundedRectangle (pill.expanded (3.0f), 7.0f);
            g.setColour (c.brighter (0.2f));
            g.fillRoundedRectangle (pill, 4.0f);
        }

        // Crossover trascinabili
        const float xs[2] = { x1, x2 };
        const float fs[2] = { f1, f2 };
        for (int i = 0; i < 2; ++i)
        {
            const bool active = (dragging == i);
            g.setColour (ui::cream().withAlpha (active ? 1.0f : 0.8f));
            g.fillRect (xs[i] - 0.75f, frame.getY(), 1.5f, frame.getHeight());

            const float lw = 58.0f;
            juce::Rectangle<float> pill (xs[i] - lw * 0.5f, area.getBottom() - 32.0f, lw, 16.0f);
            g.setColour (ui::well().withAlpha (0.92f));
            g.fillRoundedRectangle (pill, 8.0f);
            g.setColour (ui::cream().withAlpha (0.45f));
            g.drawRoundedRectangle (pill, 8.0f, 1.0f);
            g.setColour (ui::cream().withAlpha (active ? 1.0f : 0.9f));
            g.setFont (ui::font (10.5f, true));
            g.drawText (formatHz (fs[i]), pill, juce::Justification::centred);
        }
    }
    else
    {
        g.setColour (ui::accentGlobal().withAlpha (0.20f));
        g.strokePath (postPath, glow);
        g.setColour (ui::accentGlobal().brighter (0.2f));
        g.strokePath (postPath, line);
    }

    paintLegend (g, area, showBands);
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
    const auto c = ui::accentGlobal();

    g.setColour (juce::Colours::white.withAlpha (0.14f));
    g.fillPath (prePath);
    g.setColour (juce::Colours::white.withAlpha (0.42f));
    g.strokePath (prePath, juce::PathStrokeType (1.0f));

    g.setGradientFill (juce::ColourGradient (c.withAlpha (0.45f), 0.0f, cy - halfH,
                                             c.withAlpha (0.12f), 0.0f, cy, false));
    g.fillPath (postPath);
    g.setColour (c.withAlpha (0.22f));
    g.strokePath (postPath, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (c.brighter (0.3f));
    g.strokePath (postPath, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    paintLegend (g, area, false);
}

void ScopeDisplay::mouseMove (const juce::MouseEvent& e)
{
    setMouseCursor (crossoversActive() && crossoverNear (e.position.x) >= 0 ? juce::MouseCursor::LeftRightResizeCursor
                                                                             : juce::MouseCursor::NormalCursor);
}

void ScopeDisplay::mouseDown (const juce::MouseEvent& e)
{
    dragging = crossoversActive() ? crossoverNear (e.position.x) : -1;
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
