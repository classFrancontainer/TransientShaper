#pragma once

#include "PluginProcessor.h"
#include "Theme.h"
#include <juce_dsp/juce_dsp.h>
#include <functional>

// Pagina DRAW: due EQ (attacco e release) con 5 campane ciascuno.

//==============================================================================
// Analizzatore di spettro (ingresso / uscita), condiviso dai due EQ
class SpectrumAnalyser
{
public:
    static constexpr int fftOrder = 11;
    static constexpr int fftSize  = 1 << fftOrder;
    static constexpr int numBins  = fftSize / 2;

    SpectrumAnalyser();

    void update (TransientShaperProcessor& p);

    // Livello in dB (con compensazione 4.5 dB/ottava) nel range di frequenze [f0, f1]
    float levelDb (bool post, float f0, float f1) const;

private:
    using Ring = std::array<float, TransientShaperProcessor::ScopeData::sampleRing>;
    void run (const Ring& src, int writePos, std::array<float, numBins>& out);

    juce::dsp::FFT fft { fftOrder };
    juce::dsp::WindowingFunction<float> window { (size_t) fftSize, juce::dsp::WindowingFunction<float>::hann, false };
    std::array<float, fftSize * 2> fftBuf {};
    std::array<float, numBins> preDb {}, postDb {};
    double sampleRate = 44100.0;
};

//==============================================================================
// Display di un EQ: 5 nodi trascinabili
class EqDisplay : public juce::Component
{
public:
    static constexpr int numNodes = TransientShaperProcessor::numEqNodes;

    EqDisplay (TransientShaperProcessor&, int which, const SpectrumAnalyser&, juce::Colour accent);

    std::function<void (int)> onSelect;

    void setSelected (int node) { selected = node; repaint(); }
    int  getSelected() const    { return selected; }

    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    struct Node
    {
        juce::RangedAudioParameter* freq = nullptr;
        juce::RangedAudioParameter* gain = nullptr;
        juce::RangedAudioParameter* q    = nullptr;
        std::atomic<float>* rFreq = nullptr;
        std::atomic<float>* rGain = nullptr;
        std::atomic<float>* rQ    = nullptr;
    };

    juce::Rectangle<float> plot() const;
    float freqToX (float f) const;
    float xToFreq (float x) const;
    float valueToY (float v) const;
    float yToValue (float y) const;
    juce::Point<float> nodePos (int i) const;
    int  nodeAt (juce::Point<float> p) const;
    void beginGesture (int n);
    void endGesture (int n);
    static void setParam (juce::RangedAudioParameter* p, float value);
    static void setParamDefault (juce::RangedAudioParameter* p);

    TransientShaperProcessor& proc;
    int which;
    const SpectrumAnalyser& analyser;
    juce::Colour accent;

    std::array<Node, numNodes> nodes;
    int selected = 2, hover = -1, dragging = -1;
};

//==============================================================================
// Pannello di un EQ: display + manopola del tempo + dettagli del nodo selezionato
class EqPanel : public juce::Component
{
public:
    EqPanel (TransientShaperProcessor&, int which, const SpectrumAnalyser&);

    void paint (juce::Graphics&) override;
    void resized() override;
    void repaintDisplay() { display.repaint(); }

private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;

    void selectionChanged (int node);
    void setupKnob (juce::Slider&, juce::Label&, const juce::String& caption, int textWidth);

    TransientShaperProcessor& proc;
    int which;
    juce::Colour accent;

    EqDisplay display;
    juce::Slider timeKnob, freqKnob, gainKnob, qKnob;
    juce::Label timeLabel, freqLabel, gainLabel, qLabel, nodeTitle;

    std::unique_ptr<SliderAttachment> timeAtt, freqAtt, gainAtt, qAtt;
};

//==============================================================================
class DrawPage : public juce::Component, private juce::Timer
{
public:
    explicit DrawPage (TransientShaperProcessor&);
    ~DrawPage() override;

    static constexpr int preferredHeight() { return 566; }

    void resized() override;

private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;

    void timerCallback() override;

    TransientShaperProcessor& proc;
    SpectrumAnalyser analyser;
    EqPanel attackPanel, releasePanel;

    juce::Slider thrKnob, outKnob;
    juce::Label thrLabel, outLabel;
    std::unique_ptr<SliderAttachment> thrAtt, outAtt;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DrawPage)
};
