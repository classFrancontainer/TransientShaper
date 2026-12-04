#pragma once

#include <juce_audio_utils/juce_audio_utils.h>

// Stile del plugin: intestazione color crema, pannelli grafite, accenti pastello.

namespace ui
{
    inline juce::Colour cream()     { return juce::Colour (0xffefe6dc); }
    inline juce::Colour creamDeep() { return juce::Colour (0xffe1d4c6); }
    inline juce::Colour ink()       { return juce::Colour (0xff2c2f34); }
    inline juce::Colour inkSoft()   { return juce::Colour (0xff6d7178); }

    inline juce::Colour body()      { return juce::Colour (0xff22252a); }
    inline juce::Colour bodyDeep()  { return juce::Colour (0xff181a1d); }
    inline juce::Colour panel()     { return juce::Colour (0xff2a2d33); }
    inline juce::Colour well()      { return juce::Colour (0xff17191c); }
    inline juce::Colour line()      { return juce::Colour (0xff3b3f46); }
    inline juce::Colour grid()      { return juce::Colour (0xff2a2e33); }
    inline juce::Colour text()      { return juce::Colour (0xffe2e5e9); }
    inline juce::Colour textDim()   { return juce::Colour (0xff9097a0); }
    inline juce::Colour pill()      { return juce::Colour (0xff6f93a3); }

    inline juce::Colour accentGlobal() { return juce::Colour (0xff86bab4); }
    inline juce::Colour accentLow()    { return juce::Colour (0xffe9967a); }
    inline juce::Colour accentMid()    { return juce::Colour (0xffe8cf8f); }
    inline juce::Colour accentHigh()   { return juce::Colour (0xff8fb8d8); }

    inline juce::Colour attack()  { return juce::Colour (0xffeaa383); }
    inline juce::Colour release() { return juce::Colour (0xff8fc0e6); }

    // 0 = low, 1 = mid, 2 = high
    inline juce::Colour band (int i)
    {
        switch (i)
        {
            case 0:  return accentLow();
            case 1:  return accentMid();
            default: return accentHigh();
        }
    }

    inline juce::Font font (float height, bool bold = false)
    {
        return juce::Font (juce::FontOptions (height, bold ? juce::Font::bold : juce::Font::plain));
    }

    inline const char* versionText() { return "alpha 2.1"; }

    void drawPanel (juce::Graphics&, juce::Rectangle<float> r, juce::Colour accent);
    void drawWaveIcon (juce::Graphics&, float cx, float cy, juce::Colour);
    void drawPill (juce::Graphics&, juce::Rectangle<float> r, bool on, bool hot);
}

//==============================================================================
class JimmyLookAndFeel : public juce::LookAndFeel_V4
{
public:
    JimmyLookAndFeel();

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
// Pulsante a icona (senza testo) per la scelta spettro / forma d'onda
class IconButton : public juce::Button
{
public:
    enum class Icon { spectrum, waveform };

    explicit IconButton (Icon i) : juce::Button (""), icon (i) {}

    void paintButton (juce::Graphics&, bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;

private:
    Icon icon;
};
