#include "PluginEditor.h"

namespace
{
    constexpr int kWidth     = 900;
    constexpr int kHeader    = 72;
    constexpr int kMargin    = 14;
    constexpr int kGap       = 8;
    constexpr int kRowH      = 104;
    constexpr int kLeftStrip = 100;
    constexpr int kCols      = 6;
    constexpr int kFooter    = 26;

    constexpr int kGlobalDisplayH = 230;
    constexpr int kBandsDisplayH  = 190;

    constexpr int yDisplay   = kHeader + kGap;
    constexpr int yGlobalRow = yDisplay + kGlobalDisplayH + kGap;
    constexpr int yBandsRow0 = yDisplay + kBandsDisplayH + kGap;

    constexpr int globalPageH = yGlobalRow + kRowH + kFooter;
    constexpr int bandsPageH  = yBandsRow0 + 4 * kRowH + 3 * kGap + kFooter;
    constexpr int drawPageH   = kHeader + DrawPage::preferredHeight();

    struct KnobDef { const char* id; const char* name; int page; int row; int col; };

    const KnobDef defs[] =
    {
        // Pagina Global
        { "attack",      "Attack",       0, 0, 0 },
        { "sustain",     "Sustain",      0, 0, 1 },
        { "attackTime",  "Attack Time",  0, 0, 2 },
        { "releaseTime", "Release Time", 0, 0, 3 },
        { "threshold",   "Threshold",    0, 0, 4 },
        { "output",      "Output",       0, 0, 5 },

        // Pagina Bands: riga comune
        { "bands_attackTime",  "Attack Time",  1, 0, 0 },
        { "bands_releaseTime", "Release Time", 1, 0, 1 },
        { "bands_threshold",   "Threshold",    1, 0, 2 },
        { "bands_output",      "Output",       1, 0, 3 },
        { "xover1",            "Xover L/M",    1, 0, 4 },
        { "xover2",            "Xover M/H",    1, 0, 5 },

        // Pagina Bands: Low
        { "b0_attack",   "Attack",    1, 1, 0 },
        { "b0_sustain",  "Sustain",   1, 1, 1 },
        { "b0_atkSpeed", "Atk Speed", 1, 1, 2 },
        { "b0_relSpeed", "Rel Speed", 1, 1, 3 },
        // Mid
        { "b1_attack",   "Attack",    1, 2, 0 },
        { "b1_sustain",  "Sustain",   1, 2, 1 },
        { "b1_atkSpeed", "Atk Speed", 1, 2, 2 },
        { "b1_relSpeed", "Rel Speed", 1, 2, 3 },
        // High
        { "b2_attack",   "Attack",    1, 3, 0 },
        { "b2_sustain",  "Sustain",   1, 3, 1 },
        { "b2_atkSpeed", "Atk Speed", 1, 3, 2 },
        { "b2_relSpeed", "Rel Speed", 1, 3, 3 },
    };

    int heightForPage (int page)
    {
        return page == 0 ? globalPageH : (page == 1 ? bandsPageH : drawPageH);
    }
}

//==============================================================================
TransientShaperEditor::TransientShaperEditor (TransientShaperProcessor& p)
    : AudioProcessorEditor (&p), scope (p), drawPage (p)
{
    setLookAndFeel (&laf);

    addAndMakeVisible (scope);
    addChildComponent (drawPage);

    // Manopole delle pagine Global e Bands
    for (const auto& d : defs)
    {
        auto k = std::make_unique<Knob>();
        k->page = d.page;
        k->row  = d.row;
        k->col  = d.col;

        k->label.setText (d.name, juce::dontSendNotification);
        k->label.setJustificationType (juce::Justification::centred);
        k->label.setFont (ui::font (12.5f));
        k->slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 74, 20);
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

    // Schede delle pagine
    globalTab.setButtonText ("GLOBAL");
    bandsTab.setButtonText ("BANDS");
    drawTab.setButtonText ("DRAW");

    juce::TextButton* tabs[] = { &globalTab, &bandsTab, &drawTab };
    for (int i = 0; i < 3; ++i)
    {
        tabs[i]->setClickingTogglesState (true);
        tabs[i]->setRadioGroupId (102);
        tabs[i]->onClick = [this, i] { selectPage (i); };
        addAndMakeVisible (*tabs[i]);
    }

    // Scelta spettro / forma d'onda (solo icone)
    for (auto* b : { &specBtn, &waveBtn })
    {
        b->setClickingTogglesState (true);
        b->setRadioGroupId (103);
        addAndMakeVisible (*b);
    }
    specBtn.setToggleState (true, juce::dontSendNotification);
    specBtn.onClick = [this] { scope.setSpectrumMode (true); };
    waveBtn.onClick = [this] { scope.setSpectrumMode (false); };

    // Versione
    versionLabel.setText (ui::versionText(), juce::dontSendNotification);
    versionLabel.setFont (ui::font (10.5f));
    versionLabel.setColour (juce::Label::textColourId, ui::textDim().withAlpha (0.75f));
    versionLabel.setJustificationType (juce::Justification::centredLeft);
    versionLabel.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (versionLabel);

    // La pagina attiva e' il parametro "mode": e' salvata nel progetto e automatizzabile
    modeAttachment = std::make_unique<juce::ParameterAttachment> (
        *p.apvts.getParameter ("mode"),
        [this] (float v) { setPage (juce::jlimit (0, 2, (int) std::round (v))); });
    modeAttachment->sendInitialUpdate();
}

TransientShaperEditor::~TransientShaperEditor()
{
    setLookAndFeel (nullptr);
}

void TransientShaperEditor::selectPage (int newPage)
{
    if (modeAttachment)
        modeAttachment->setValueAsCompleteGesture ((float) newPage);
    setPage (newPage);
}

void TransientShaperEditor::setPage (int newPage)
{
    page = newPage;

    globalTab.setToggleState (page == 0, juce::dontSendNotification);
    bandsTab.setToggleState (page == 1, juce::dontSendNotification);
    drawTab.setToggleState (page == 2, juce::dontSendNotification);

    const bool draw = (page == 2);

    scope.setVisible (! draw);
    scope.setShowBands (page == 1);
    specBtn.setVisible (! draw);
    waveBtn.setVisible (! draw);
    drawPage.setVisible (draw);

    for (auto& k : knobs)
    {
        const bool visible = (k->page == page);
        k->slider.setVisible (visible);
        k->label.setVisible (visible);
    }

    setSize (kWidth, heightForPage (page));
    resized();
    repaint();
}

juce::Colour TransientShaperEditor::rowAccent (int row) const
{
    if (page == 1 && row >= 1)
        return ui::band (row - 1);
    return ui::accentGlobal();
}

juce::Rectangle<int> TransientShaperEditor::panelRect (int row) const
{
    const int y = (page == 0) ? yGlobalRow : yBandsRow0 + row * (kRowH + kGap);
    return { kMargin, y, getWidth() - 2 * kMargin, kRowH };
}

void TransientShaperEditor::paint (juce::Graphics& g)
{
    // Corpo scuro
    g.setGradientFill (juce::ColourGradient (ui::body(), 0.0f, (float) kHeader,
                                             ui::bodyDeep(), 0.0f, (float) getHeight(), false));
    g.fillAll();

    // Intestazione color crema
    g.setGradientFill (juce::ColourGradient (ui::cream(), 0.0f, 0.0f,
                                             ui::creamDeep(), 0.0f, (float) kHeader, false));
    g.fillRect (0, 0, getWidth(), kHeader);
    g.setColour (juce::Colours::black.withAlpha (0.30f));
    g.fillRect (0, kHeader - 1, getWidth(), 1);

    // Logo: tre barre pastello (le tre bande)
    const juce::Colour barCols[3] = { ui::accentHigh(), ui::accentLow(), ui::accentMid() };
    const int barH[3] = { 22, 36, 28 };
    for (int i = 0; i < 3; ++i)
    {
        const juce::Rectangle<float> r (24.0f + (float) i * 12.0f, 54.0f - (float) barH[i], 8.0f, (float) barH[i]);
        g.setGradientFill (juce::ColourGradient (barCols[i].brighter (0.15f), 0.0f, r.getY(),
                                                 barCols[i], 0.0f, r.getBottom(), false));
        g.fillRoundedRectangle (r, 3.5f);
    }

    // Titolo
    juce::AttributedString title;
    title.append ("JIMMY ", juce::Font (juce::FontOptions (25.0f, juce::Font::bold).withKerningFactor (0.06f)), ui::ink());
    title.append ("TRANSIENT", juce::Font (juce::FontOptions (25.0f, juce::Font::plain).withKerningFactor (0.10f)), ui::inkSoft());
    title.setJustification (juce::Justification::centredLeft);
    title.draw (g, juce::Rectangle<float> (68.0f, 10.0f, 420.0f, 34.0f));

    g.setColour (ui::inkSoft());
    g.setFont (ui::font (11.5f));
    g.drawText ("by Jimmy", juce::Rectangle<int> (70, 44, 200, 16), juce::Justification::centredLeft);

    // Pannelli (pagine Global e Bands)
    if (page != 2)
    {
        const int rows = (page == 0) ? 1 : 4;
        const char* globalNames[] = { "GLOBAL" };
        const char* bandsNames[]  = { "COMMON", "LOW", "MID", "HIGH" };

        for (int r = 0; r < rows; ++r)
        {
            const auto pr = panelRect (r).toFloat();
            const auto c = rowAccent (r);

            ui::drawPanel (g, pr, c);

            const float cx = pr.getX() + 58.0f;
            ui::drawWaveIcon (g, cx, pr.getCentreY() - 12.0f, c);

            g.setColour (c.brighter (0.1f));
            g.setFont (ui::font (13.0f, true));
            g.drawText (page == 0 ? globalNames[r] : bandsNames[r],
                        juce::Rectangle<float> (cx - 40.0f, pr.getCentreY() + 2.0f, 80.0f, 20.0f),
                        juce::Justification::centred);
        }
    }
}

void TransientShaperEditor::resized()
{
    // Schede e icone nell'intestazione
    const int tabW = 88;
    const int right = getWidth() - kMargin;

    waveBtn.setBounds (right - 38, 22, 38, 30);
    specBtn.setBounds (right - 38 - 6 - 38, 22, 38, 30);

    const int tabsRight = right - 38 - 6 - 38 - 22;
    drawTab.setBounds   (tabsRight - tabW, 22, tabW, 30);
    bandsTab.setBounds  (tabsRight - tabW * 2 - 6, 22, tabW, 30);
    globalTab.setBounds (tabsRight - tabW * 3 - 12, 22, tabW, 30);

    // Display
    const int displayH = (page == 1) ? kBandsDisplayH : kGlobalDisplayH;
    scope.setBounds (kMargin - 5, yDisplay - 5, getWidth() - 2 * kMargin + 10, displayH + 10);

    drawPage.setBounds (0, kHeader, getWidth(), DrawPage::preferredHeight());

    // Manopole
    for (auto& k : knobs)
    {
        if (k->page != page)
            continue;

        auto pr = panelRect (k->row).reduced (0, 4);
        pr.removeFromLeft (kLeftStrip);
        pr.removeFromRight (8);
        const int cellW = pr.getWidth() / kCols;
        auto cell = juce::Rectangle<int> (pr.getX() + k->col * cellW, pr.getY(), cellW, pr.getHeight()).reduced (4, 0);

        const auto accent = rowAccent (k->row);
        k->slider.setColour (juce::Slider::rotarySliderFillColourId, accent);

        k->label.setBounds (cell.removeFromTop (16));
        k->slider.setBounds (cell);
    }

    versionLabel.setBounds (kMargin + 6, getHeight() - 20, 140, 14);
}
