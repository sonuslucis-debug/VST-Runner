#pragma once

#include <JuceHeader.h>

namespace Theme
{
    inline const juce::Colour background   { 0xff08131d };
    inline const juce::Colour panel        { 0xff0e2233 };
    inline const juce::Colour panelAlt     { 0xff102a3e };
    inline const juce::Colour panelRaised  { 0xff14364f };
    inline const juce::Colour border       { 0xff244d68 };
    inline const juce::Colour navy         { 0xff0e3a5b };
    inline const juce::Colour accent       { 0xff2e6da4 };
    inline const juce::Colour accentBright { 0xff4a9ad4 };
    inline const juce::Colour text         { 0xffe8eef4 };
    inline const juce::Colour textMuted    { 0xff8fa6b8 };
    inline const juce::Colour textDim      { 0xff5f7b91 };
    inline const juce::Colour danger       { 0xffd06a6a };
    inline const juce::Colour success      { 0xff66b38a };
    inline const juce::Colour warning      { 0xffd7a45a };

    // Header band and table chrome shared by both modes.
    inline const juce::Colour headerBand   { 0xff0e3a5b };
    inline const juce::Colour headerInk    { 0xffcfe2f2 };
    inline const juce::Colour headerInkDim { 0xff9fc2dc };
    inline const juce::Colour lightFill    { 0xffdfe7ee };
    inline const juce::Colour rowAlt       { 0xff0c1e2d };

    juce::Font font (float height, bool bold = false, bool semibold = false);

    /** UTF-8 punctuation helpers (JUCE treats raw char* as ASCII). */
    inline juce::String middot() { return juce::String::fromUTF8 ("\xc2\xb7"); }
    inline juce::String emDash() { return juce::String::fromUTF8 ("\xe2\x80\x94"); }

    /** Flat button variants modelled on the desktop app style. */
    enum class ButtonStyle
    {
        secondary = 0,
        primary,
        header,
        headerTab,
        danger
    };

    void setButtonStyle (juce::Button&, ButtonStyle);
    ButtonStyle getButtonStyle (const juce::Button&);

    /** Draws a toggle button as a radio circle instead of a checkbox. */
    void setRadioStyle (juce::ToggleButton&, bool shouldBeRadio = true);

    /** Flat filled panel with a thin border. */
    void drawPanel (juce::Graphics&, juce::Rectangle<float> bounds);

    /** Navy table-header strip. Text is drawn by the caller. */
    void drawTableHeader (juce::Graphics&, juce::Rectangle<int> bounds);

    /** Dashed drop-target frame. */
    void drawDashedZone (juce::Graphics&, juce::Rectangle<float> bounds, bool highlighted);

    void initialise();
    void shutdown();

    class VSTLookAndFeel final : public juce::LookAndFeel_V4
    {
    public:
        VSTLookAndFeel();

        juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
        juce::Font getComboBoxFont (juce::ComboBox&) override;
        juce::Font getLabelFont (juce::Label&) override;
        juce::Font getPopupMenuFont() override;
        juce::Font getSliderPopupFont (juce::Slider&) override;

        void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&,
                                   bool highlighted, bool down) override;
        void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
        void drawComboBox (juce::Graphics&, int width, int height, bool isButtonDown,
                           int buttonX, int buttonY, int buttonW, int buttonH,
                           juce::ComboBox&) override;
        void drawLinearSlider (juce::Graphics&, int x, int y, int width, int height,
                               float sliderPos, float minSliderPos, float maxSliderPos,
                               juce::Slider::SliderStyle, juce::Slider&) override;
        void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height,
                               float sliderPosProportional, float rotaryStartAngle,
                               float rotaryEndAngle, juce::Slider&) override;
        void drawProgressBar (juce::Graphics&, juce::ProgressBar&, int width, int height,
                              double progress, const juce::String& textToShow) override;
        void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    };
}
