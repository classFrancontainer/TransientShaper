#include "Theme.h"

namespace ui
{
    void drawPanel (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour accent)
    {
        const float corner = 12.0f;

        const auto top    = panel().interpolatedWith (accent, 0.17f);
        const auto bottom = panel().interpolatedWith (accent, 0.07f).darker (0.15f);
        g.setGradientFill (juce::ColourGradient (top, r.getX(), r.getY(), bottom, r.getX(), r.getBottom(), false));
        g.fillRoundedRectangle (r, corner);

        g.setColour (accent.withAlpha (0.30f));
        g.drawRoundedRectangle (r.reduced (0.5f), corner, 1.0f);

        g.setColour (accent);
        g.fillRoundedRectangle (r.getX() + 9.0f, r.getY() + 14.0f, 4.0f, r.getHeight() - 28.0f, 2.0f);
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
                                   * 8.0f * std::sin (t * juce::MathConstants<float>::pi);
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        g.setColour (c);
        g.strokePath (p, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    void drawPill (juce::Graphics& g, juce::Rectangle<float> r, bool on, bool hot)
    {
        const float rad = r.getHeight() * 0.5f;

        if (on)
        {
            g.setColour (juce::Colours::black.withAlpha (0.20f));
            g.fillRoundedRectangle (r.translated (0.0f, 1.5f), rad);
            g.setGradientFill (juce::ColourGradient (pill().brighter (0.15f), r.getX(), r.getY(),
                                                     pill().darker (0.1f), r.getX(), r.getBottom(), false));
            g.fillRoundedRectangle (r, rad);
        }
        else
        {
            g.setColour (hot ? creamDeep() : cream().brighter (0.04f));
            g.fillRoundedRectangle (r, rad);
            g.setColour (inkSoft().withAlpha (0.35f));
            g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.0f);
        }
    }
}

//==============================================================================
JimmyLookAndFeel::JimmyLookAndFeel()
{
    setColour (juce::Slider::textBoxTextColourId,       ui::text());
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxOutlineColourId,    juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxHighlightColourId,  ui::pill().withAlpha (0.4f));
    setColour (juce::Label::textColourId,               ui::textDim());
}

void JimmyLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h,
                                         float pos, float startAngle, float endAngle,
                                         juce::Slider& s)
{
    auto bounds = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (4.0f);
    const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto c = bounds.getCentre();
    const auto accent = s.findColour (juce::Slider::rotarySliderFillColourId);
    const float lw = 3.0f;
    const float angle = startAngle + pos * (endAngle - startAngle);

    const juce::PathStrokeType stroke (lw, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);

    juce::Path track;
    track.addCentredArc (c.x, c.y, radius, radius, 0.0f, startAngle, endAngle, true);
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.strokePath (track, stroke);

    float fromAngle = startAngle;
    if (s.getMinimum() < 0.0 && s.getMaximum() > 0.0)
        fromAngle = startAngle + (float) s.valueToProportionOfLength (0.0) * (endAngle - startAngle);

    const float a0 = juce::jmin (fromAngle, angle), a1 = juce::jmax (fromAngle, angle);
    if (a1 - a0 > 0.01f)
    {
        juce::Path val;
        val.addCentredArc (c.x, c.y, radius, radius, 0.0f, a0, a1, true);
        g.setColour (accent);
        g.strokePath (val, stroke);
    }

    const float bodyR = radius - lw - 3.5f;

    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillEllipse (c.x - bodyR - 1.0f, c.y - bodyR + 1.0f, bodyR * 2.0f + 2.0f, bodyR * 2.0f + 2.0f);

    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff484d55), c.x, c.y - bodyR,
                                             juce::Colour (0xff1d2024), c.x, c.y + bodyR, false));
    g.fillEllipse (c.x - bodyR, c.y - bodyR, bodyR * 2.0f, bodyR * 2.0f);

    g.setColour (juce::Colours::white.withAlpha (0.10f));
    g.drawEllipse (c.x - bodyR + 1.0f, c.y - bodyR + 1.0f, bodyR * 2.0f - 2.0f, bodyR * 2.0f - 2.0f, 1.0f);

    const float dx = std::sin (angle), dy = -std::cos (angle);
    g.setColour (ui::text());
    g.drawLine (c.x + dx * bodyR * 0.30f, c.y + dy * bodyR * 0.30f,
                c.x + dx * bodyR * 0.90f, c.y + dy * bodyR * 0.90f, 2.2f);
}

void JimmyLookAndFeel::drawLabel (juce::Graphics& g, juce::Label& label)
{
    // casella del valore sotto le manopole
    if (label.findParentComponentOfClass<juce::Slider>() != nullptr)
    {
        auto r = label.getLocalBounds().toFloat().reduced (1.0f);

        g.setColour (ui::well().withAlpha (0.85f));
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (ui::line());
        g.drawRoundedRectangle (r, 5.0f, 1.0f);

        if (! label.isBeingEdited())
        {
            g.setColour (ui::text());
            g.setFont (ui::font (12.5f, true));
            g.drawText (label.getText(), label.getLocalBounds(), juce::Justification::centred, false);
        }
        return;
    }

    LookAndFeel_V4::drawLabel (g, label);
}

void JimmyLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&,
                                             bool highlighted, bool)
{
    ui::drawPill (g, b.getLocalBounds().toFloat().reduced (2.0f), b.getToggleState(), highlighted);
}

void JimmyLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    g.setFont (ui::font (12.0f, true));
    g.setColour (b.getToggleState() ? juce::Colours::white : ui::ink());
    g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred);
}

//==============================================================================
void IconButton::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    auto r = getLocalBounds().toFloat().reduced (2.0f);
    const bool on = getToggleState();
    ui::drawPill (g, r, on, highlighted);

    g.setColour (on ? juce::Colours::white : ui::ink());
    const auto ic = r.withSizeKeepingCentre (18.0f, 12.0f);

    if (icon == Icon::spectrum)
    {
        // curva con picchi, come un analizzatore
        const float px[] = { 0.00f, 0.18f, 0.34f, 0.50f, 0.66f, 0.82f, 1.00f };
        const float py[] = { 0.85f, 0.70f, 0.18f, 0.58f, 0.08f, 0.62f, 0.82f };

        juce::Path p;
        for (int i = 0; i < 7; ++i)
        {
            const float x = ic.getX() + px[i] * ic.getWidth();
            const float y = ic.getY() + py[i] * ic.getHeight();
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        g.strokePath (p.createPathWithRoundedCorners (3.0f),
                      juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    else
    {
        // barre verticali simmetriche, come una forma d'onda
        const float hs[] = { 0.25f, 0.55f, 0.95f, 0.50f, 0.80f, 0.40f, 0.20f };
        for (int i = 0; i < 7; ++i)
        {
            const float x = ic.getX() + 1.5f + (float) i * (ic.getWidth() - 3.0f) / 6.0f;
            const float h = hs[i] * ic.getHeight();
            g.drawLine (x, ic.getCentreY() - h * 0.5f, x, ic.getCentreY() + h * 0.5f, 2.0f);
        }
    }
}
