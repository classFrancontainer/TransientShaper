#pragma once

#include "PluginProcessor.h"
#include "DrawPage.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <functional>

namespace ts
{
    // Colore di accento: 0 = globale, 1 = low, 2 = mid, 3 = high
    inline juce::Colour accent (int row)
    {
        switch (row)
        {
            case 1:  return juce::Colour (0xffff6b4a);
            case 2:  return juce::Colour (0xffffc83d);
            case 3:  return juce::Colour (0xff3da5ff);
            default: return juce::Colour (0xff2de2d0);
        }
    }

    inline juce::Font font (float height, bool bold = false)
    {
        return juce::Font (juce::FontOptions (height, bold ? juce::Font::bold : juce::Font::plain));
    }
}

//==============================================================================
class ShaperLookAndFeel : public juce::LookAndFeel_V4
{
public:
    ShaperLookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height,
                           float sliderPos, float startAngle, float endAngle,
                           juce::Slider&) override;

    void drawLabel (juce::Graphics&, juce::Label&) override;

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&,
                               bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;

    void drawButtonText (juce::Graphics&, juce::TextButton&,
                         bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;
};

//==============================================================================
// Display principale: spettro pre/post con le 3 bande, oppure forma d'onda pre/post
class ScopeDisplay : public juce::Component, private juce::Timer
{
public:
    explicit ScopeDisplay (TransientShaperProcessor&);
    ~ScopeDisplay() override { stopTimer(); }

    void setSpectrumMode (bool on) { spectrumMode = on; repaint(); }

    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    static constexpr int fftOrder = 11;
    static constexpr int fftSize  = 1 << fftOrder;
    static constexpr int numBins  = fftSize / 2;
    using Ring = std::array<float, TransientShaperProcessor::ScopeData::sampleRing>;

    void timerCallback() override;
    void updateSpectrum (const Ring& src, std::array<float, numBins>& outDb);
    float dbAtRange (const std::array<float, numBins>& db, float f0, float f1) const;

    void paintSpectrum (juce::Graphics&, juce::Rectangle<float> frame, juce::Rectangle<float> area);
    void paintWaveform (juce::Graphics&, juce::Rectangle<float> area);
    void paintLegend (juce::Graphics&, juce::Rectangle<float> area, bool bandColoured);

    juce::Rectangle<float> plotArea() const;
    float freqToX (float f) const;
    float xToFreq (float x) const;
    int   crossoverNear (float x) const;
    void  getCrossovers (float& f1, float& f2) const;

    TransientShaperProcessor& proc;
    juce::RangedAudioParameter* xover[2] = { nullptr, nullptr };

    juce::dsp::FFT fft { fftOrder };
    juce::dsp::WindowingFunction<float> window { (size_t) fftSize, juce::dsp::WindowingFunction<float>::hann, false };
    std::array<float, fftSize * 2> fftBuf {};
    std::array<float, numBins> preDb {}, postDb {};

    std::array<float, TransientShaperProcessor::numBands> shownGain {};
    bool spectrumMode = true;
    int dragging = -1;
};

//==============================================================================
// Barra cliccabile che apre/chiude le manopole delle bande
class ExpandBar : public juce::Component
{
public:
    ExpandBar() { setMouseCursor (juce::MouseCursor::PointingHandCursor); }

    std::function<void()> onClick;
    void setExpanded (bool e) { expanded = e; repaint(); }

    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override { hover = true;  repaint(); }
    void mouseExit  (const juce::MouseEvent&) override { hover = false; repaint(); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (e.mouseWasClicked() && getLocalBounds().contains (e.getPosition()) && onClick)
            onClick();
    }

private:
    bool expanded = false, hover = false;
};

//==============================================================================
class TransientShaperEditor : public juce::AudioProcessorEditor
{
public:
    explicit TransientShaperEditor (TransientShaperProcessor&);
    ~TransientShaperEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Knob
    {
        int row = 0, col = 0;
        juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
        juce::Label  label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    juce::Rectangle<int> panelRect (int row) const;
    void setExpanded (bool shouldExpand);
    void setPage (int newPage);
    void refreshPage();

    ShaperLookAndFeel laf;
    ScopeDisplay display;
    DrawPage drawPage;
    ExpandBar bar;
    juce::TextButton specBtn, waveBtn, bandsTab, drawTab;
    std::vector<std::unique_ptr<Knob>> knobs;
    bool expanded = false;
    int page = 0;   // 0 = Bands, 1 = Draw

    // dichiarato per ultimo: viene distrutto per primo
    std::unique_ptr<juce::ParameterAttachment> modeAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TransientShaperEditor)
};
