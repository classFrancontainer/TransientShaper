#pragma once

#include "PluginProcessor.h"
#include "Theme.h"
#include <juce_dsp/juce_dsp.h>

// Display principale: spettro pre/post oppure forma d'onda pre/post.
// Con showBands = true mostra le 3 fasce di frequenza (pagina Bands), altrimenti nessuna fascia (pagina Global).
class ScopeDisplay : public juce::Component, private juce::Timer
{
public:
    explicit ScopeDisplay (TransientShaperProcessor&);
    ~ScopeDisplay() override { stopTimer(); }

    void setSpectrumMode (bool on) { spectrumMode = on; repaint(); }
    void setShowBands (bool on)    { showBands = on; repaint(); }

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
    bool  crossoversActive() const { return spectrumMode && showBands; }

    TransientShaperProcessor& proc;
    juce::RangedAudioParameter* xover[2] = { nullptr, nullptr };

    juce::dsp::FFT fft { fftOrder };
    juce::dsp::WindowingFunction<float> window { (size_t) fftSize, juce::dsp::WindowingFunction<float>::hann, false };
    std::array<float, fftSize * 2> fftBuf {};
    std::array<float, numBins> preDb {}, postDb {};

    std::array<float, TransientShaperProcessor::numBands> shownGain {};
    float shownGlobalGain = 0.0f;
    bool spectrumMode = true;
    bool showBands = false;
    int dragging = -1;
};
