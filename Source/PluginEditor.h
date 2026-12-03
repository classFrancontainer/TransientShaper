#pragma once

#include "PluginProcessor.h"
#include "Theme.h"
#include "ScopeDisplay.h"
#include "DrawPage.h"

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
        int page = 0, row = 0, col = 0;
        juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
        juce::Label  label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    juce::Rectangle<int> panelRect (int row) const;
    juce::Colour rowAccent (int row) const;
    void setPage (int newPage);
    void selectPage (int newPage);

    JimmyLookAndFeel laf;
    ScopeDisplay scope;
    DrawPage drawPage;

    juce::TextButton globalTab, bandsTab, drawTab;
    IconButton specBtn { IconButton::Icon::spectrum };
    IconButton waveBtn { IconButton::Icon::waveform };

    std::vector<std::unique_ptr<Knob>> knobs;
    juce::Label versionLabel;
    int page = 0;   // 0 = Global, 1 = Bands, 2 = Draw

    // dichiarato per ultimo: viene distrutto per primo
    std::unique_ptr<juce::ParameterAttachment> modeAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TransientShaperEditor)
};
