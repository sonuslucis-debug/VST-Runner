#include "Theme.h"
#include <BinaryData.h>

namespace Theme
{
    namespace
    {
        juce::Typeface::Ptr regularTypeface;
        juce::Typeface::Ptr semiboldTypeface;
        juce::Typeface::Ptr boldTypeface;
        std::unique_ptr<VSTLookAndFeel> lookAndFeel;

        juce::Typeface::Ptr makeTypeface (const void* data, size_t size)
        {
            return juce::Typeface::createSystemTypefaceFor (data, size);
        }

        constexpr float cornerSize = 3.0f;
    }

    juce::Font font (float height, bool bold, bool semibold)
    {
        auto typeface = bold ? boldTypeface : (semibold ? semiboldTypeface : regularTypeface);

        auto options = typeface != nullptr ? juce::FontOptions (typeface)
                                           : juce::FontOptions();

        return juce::Font (options.withHeight (height));
    }

    void setButtonStyle (juce::Button& button, ButtonStyle style)
    {
        button.getProperties().set ("vstButtonStyle", (int) style);
    }

    void setRadioStyle (juce::ToggleButton& button, bool shouldBeRadio)
    {
        button.getProperties().set ("vstRadioToggle", shouldBeRadio);
    }

    ButtonStyle getButtonStyle (const juce::Button& button)
    {
        const auto value = button.getProperties()["vstButtonStyle"];

        if (value.isVoid())
            return ButtonStyle::secondary;

        return (ButtonStyle) juce::jlimit (0, 4, (int) value);
    }

    void drawPanel (juce::Graphics& g, juce::Rectangle<float> bounds)
    {
        bounds = bounds.reduced (0.5f);

        g.setColour (panel);
        g.fillRoundedRectangle (bounds, cornerSize);
        g.setColour (border);
        g.drawRoundedRectangle (bounds, cornerSize, 1.0f);
    }

    void drawTableHeader (juce::Graphics& g, juce::Rectangle<int> bounds)
    {
        g.setColour (headerBand);
        g.fillRect (bounds);

        g.setColour (juce::Colours::white.withAlpha (0.05f));
        g.fillRect (bounds.getX(), bounds.getY(), bounds.getWidth(), 1);

        g.setColour (border);
        g.fillRect (bounds.getX(), bounds.getBottom() - 1, bounds.getWidth(), 1);
    }

    void drawDashedZone (juce::Graphics& g, juce::Rectangle<float> bounds, bool highlighted)
    {
        auto area = bounds.reduced (0.5f);

        g.setColour (highlighted ? accent.withAlpha (0.22f)
                                 : panelAlt.interpolatedWith (accent, 0.10f));
        g.fillRoundedRectangle (area, cornerSize);

        juce::Path outline;
        outline.addRoundedRectangle (area, cornerSize);

        juce::Path dashed;
        const float dashes[] = { 6.0f, 4.0f };
        juce::PathStrokeType (1.0f).createDashedStroke (dashed, outline, dashes, 2);

        g.setColour (highlighted ? accentBright : border.brighter (0.10f));
        g.fillPath (dashed);
    }

    VSTLookAndFeel::VSTLookAndFeel()
    {
        setColour (juce::ResizableWindow::backgroundColourId, background);
        setColour (juce::DocumentWindow::backgroundColourId, background);

        setColour (juce::TextButton::buttonColourId, panelAlt);
        setColour (juce::TextButton::buttonOnColourId, accent);
        setColour (juce::TextButton::textColourOffId, text);
        setColour (juce::TextButton::textColourOnId, juce::Colours::white);

        setColour (juce::ToggleButton::textColourId, text);
        setColour (juce::ToggleButton::tickColourId, accentBright);
        setColour (juce::ToggleButton::tickDisabledColourId, textDim);

        setColour (juce::Label::textColourId, text);
        setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
        setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);

        setColour (juce::TextEditor::backgroundColourId, panelAlt);
        setColour (juce::TextEditor::textColourId, text);
        setColour (juce::TextEditor::outlineColourId, border);
        setColour (juce::TextEditor::focusedOutlineColourId, accentBright);
        setColour (juce::TextEditor::highlightColourId, accent.withAlpha (0.45f));
        setColour (juce::CaretComponent::caretColourId, accentBright);

        setColour (juce::ComboBox::backgroundColourId, panelAlt);
        setColour (juce::ComboBox::textColourId, text);
        setColour (juce::ComboBox::outlineColourId, border);
        setColour (juce::ComboBox::arrowColourId, textMuted);
        setColour (juce::ComboBox::buttonColourId, panelAlt);

        setColour (juce::ListBox::backgroundColourId, panel);
        setColour (juce::ListBox::outlineColourId, juce::Colours::transparentBlack);
        setColour (juce::ListBox::textColourId, text);

        setColour (juce::Slider::backgroundColourId, panelRaised);
        setColour (juce::Slider::trackColourId, accent);
        setColour (juce::Slider::thumbColourId, accentBright);
        setColour (juce::Slider::textBoxTextColourId, text);
        setColour (juce::Slider::textBoxBackgroundColourId, panelAlt);
        setColour (juce::Slider::textBoxOutlineColourId, border);

        setColour (juce::ProgressBar::backgroundColourId, panelRaised);
        setColour (juce::ProgressBar::foregroundColourId, accent);

        setColour (juce::ScrollBar::backgroundColourId, juce::Colours::transparentBlack);
        setColour (juce::ScrollBar::thumbColourId, border);

        setColour (juce::PopupMenu::backgroundColourId, panelAlt);
        setColour (juce::PopupMenu::textColourId, text);
        setColour (juce::PopupMenu::headerTextColourId, textMuted);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, accent);
        setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);

        setDefaultSansSerifTypeface (regularTypeface);
    }

    juce::Font VSTLookAndFeel::getTextButtonFont (juce::TextButton&, int buttonHeight)
    {
        return font (juce::jlimit (10.5f, 13.0f, (float) buttonHeight * 0.42f), true);
    }

    juce::Font VSTLookAndFeel::getComboBoxFont (juce::ComboBox&)
    {
        return font (12.5f);
    }

    juce::Font VSTLookAndFeel::getLabelFont (juce::Label& label)
    {
        return font (juce::jlimit (10.5f, 16.0f, (float) label.getHeight() * 0.62f));
    }

    juce::Font VSTLookAndFeel::getPopupMenuFont()
    {
        return font (14.0f);
    }

    juce::Font VSTLookAndFeel::getSliderPopupFont (juce::Slider&)
    {
        return font (12.5f, true);
    }

    void VSTLookAndFeel::drawButtonBackground (juce::Graphics& g,
                                               juce::Button& button,
                                               const juce::Colour&,
                                               bool highlighted,
                                               bool down)
    {
        auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);
        const auto style = getButtonStyle (button);
        const bool toggled = button.getToggleState();
        const bool enabled = button.isEnabled();

        juce::Colour fill = juce::Colours::transparentBlack;
        juce::Colour outline = juce::Colours::transparentBlack;

        switch (style)
        {
            case ButtonStyle::primary:
                fill = down ? accent.darker (0.12f)
                            : (highlighted ? accent.brighter (0.10f) : accent);
                outline = accentBright.withAlpha (0.55f);
                break;

            case ButtonStyle::header:
                fill = (highlighted || down) ? headerInk.withAlpha (0.10f)
                                             : juce::Colours::transparentBlack;
                outline = headerInk.withAlpha (0.30f);
                break;

            case ButtonStyle::headerTab:
                fill = toggled ? headerInk.withAlpha (0.15f)
                               : (highlighted ? headerInk.withAlpha (0.07f)
                                              : juce::Colours::transparentBlack);
                break;

            case ButtonStyle::danger:
                fill = (highlighted || down) ? danger.withAlpha (0.22f)
                                             : juce::Colours::transparentBlack;
                outline = danger.withAlpha (0.55f);
                break;

            case ButtonStyle::secondary:
            default:
                fill = (highlighted || down) ? panelRaised : panelAlt;
                outline = highlighted ? accent.withAlpha (0.70f) : border;
                break;
        }

        if (! enabled)
        {
            fill = fill.withMultipliedAlpha (0.55f);
            outline = outline.withMultipliedAlpha (0.45f);
        }

        if (! fill.isTransparent())
        {
            g.setColour (fill);
            g.fillRoundedRectangle (bounds, cornerSize);
        }

        if (! outline.isTransparent())
        {
            g.setColour (outline);
            g.drawRoundedRectangle (bounds, cornerSize, 1.0f);
        }

        if (style == ButtonStyle::headerTab && toggled)
        {
            g.setColour (accentBright);
            g.fillRect (bounds.getX() + 8.0f, bounds.getBottom() - 2.0f,
                        juce::jmax (0.0f, bounds.getWidth() - 16.0f), 2.0f);
        }
    }

    void VSTLookAndFeel::drawButtonText (juce::Graphics& g,
                                         juce::TextButton& button,
                                         bool highlighted,
                                         bool)
    {
        const auto style = getButtonStyle (button);
        const bool toggled = button.getToggleState();

        juce::Colour colour = text;

        switch (style)
        {
            case ButtonStyle::primary:    colour = juce::Colours::white; break;
            case ButtonStyle::header:     colour = headerInk; break;
            case ButtonStyle::headerTab:  colour = toggled ? juce::Colours::white
                                                           : (highlighted ? headerInk : headerInkDim);
                                          break;
            case ButtonStyle::danger:     colour = danger; break;
            case ButtonStyle::secondary:
            default:                      colour = text; break;
        }

        if (! button.isEnabled())
            colour = colour.withMultipliedAlpha (0.45f);

        g.setFont (getTextButtonFont (button, button.getHeight()));
        g.setColour (colour);
        g.drawFittedText (button.getButtonText(),
                          button.getLocalBounds().reduced (8, 0),
                          juce::Justification::centred,
                          1,
                          0.9f);
    }

    void VSTLookAndFeel::drawComboBox (juce::Graphics& g,
                                       int width, int height,
                                       bool,
                                       int buttonX, int buttonY, int buttonW, int buttonH,
                                       juce::ComboBox& box)
    {
        auto bounds = juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height).reduced (0.5f);
        const bool focused = box.hasKeyboardFocus (true);

        g.setColour (focused ? panelRaised : box.findColour (juce::ComboBox::backgroundColourId));
        g.fillRoundedRectangle (bounds, cornerSize);

        g.setColour (focused ? accentBright.withAlpha (0.85f)
                             : box.findColour (juce::ComboBox::outlineColourId));
        g.drawRoundedRectangle (bounds, cornerSize, 1.0f);

        const auto centreX = (float) buttonX + (float) buttonW * 0.5f;
        const auto centreY = (float) buttonY + (float) buttonH * 0.5f;

        juce::Path chevron;
        chevron.startNewSubPath (centreX - 4.0f, centreY - 2.0f);
        chevron.lineTo (centreX, centreY + 2.0f);
        chevron.lineTo (centreX + 4.0f, centreY - 2.0f);

        g.setColour (box.isEnabled() ? textMuted : textDim);
        g.strokePath (chevron, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved,
                                                      juce::PathStrokeType::rounded));
    }

    void VSTLookAndFeel::drawLinearSlider (juce::Graphics& g,
                                           int x, int y, int width, int height,
                                           float sliderPos,
                                           float minSliderPos,
                                           float maxSliderPos,
                                           juce::Slider::SliderStyle style,
                                           juce::Slider& slider)
    {
        if (style != juce::Slider::LinearHorizontal && style != juce::Slider::LinearVertical)
        {
            LookAndFeel_V4::drawLinearSlider (g, x, y, width, height, sliderPos,
                                              minSliderPos, maxSliderPos, style, slider);
            return;
        }

        const bool horizontal = style == juce::Slider::LinearHorizontal;
        const bool enabled = slider.isEnabled();

        auto trackBackground = slider.findColour (juce::Slider::backgroundColourId)
                                      .withMultipliedAlpha (enabled ? 1.0f : 0.5f);
        auto track = slider.findColour (juce::Slider::trackColourId)
                           .withMultipliedAlpha (enabled ? 1.0f : 0.5f);
        auto thumb = slider.findColour (juce::Slider::thumbColourId)
                           .withMultipliedAlpha (enabled ? 1.0f : 0.5f);

        if (horizontal)
        {
            const auto trackY = (float) y + (float) height * 0.5f;
            const auto startX = (float) x + 6.0f;
            const auto endX = (float) x + (float) width - 6.0f;

            g.setColour (trackBackground);
            g.fillRoundedRectangle (startX, trackY - 1.5f, endX - startX, 3.0f, 1.5f);

            g.setColour (track);
            g.fillRoundedRectangle (startX, trackY - 1.5f,
                                    juce::jmax (0.0f, sliderPos - startX), 3.0f, 1.5f);

            g.setColour (thumb);
            g.fillEllipse (sliderPos - 5.5f, trackY - 5.5f, 11.0f, 11.0f);
        }
        else
        {
            const auto trackX = (float) x + (float) width * 0.5f;
            const auto startY = (float) y + 6.0f;
            const auto endY = (float) y + (float) height - 6.0f;

            g.setColour (trackBackground);
            g.fillRoundedRectangle (trackX - 1.5f, startY, 3.0f, endY - startY, 1.5f);

            g.setColour (track);
            g.fillRoundedRectangle (trackX - 1.5f, sliderPos, 3.0f,
                                    juce::jmax (0.0f, endY - sliderPos), 1.5f);

            g.setColour (thumb);
            g.fillEllipse (trackX - 5.5f, sliderPos - 5.5f, 11.0f, 11.0f);
        }
    }

    void VSTLookAndFeel::drawRotarySlider (juce::Graphics& g,
                                           int x, int y, int width, int height,
                                           float sliderPosProportional,
                                           float rotaryStartAngle,
                                           float rotaryEndAngle,
                                           juce::Slider& slider)
    {
        const auto radius = (float) juce::jmin (width, height) * 0.5f - 6.0f;
        const auto centreX = (float) x + (float) width * 0.5f;
        const auto centreY = (float) y + (float) height * 0.5f;
        const auto angle = rotaryStartAngle + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);

        juce::Path backgroundArc;
        backgroundArc.addCentredArc (centreX, centreY, radius, radius, 0.0f,
                                     rotaryStartAngle, rotaryEndAngle, true);
        g.setColour (panelRaised);
        g.strokePath (backgroundArc, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved,
                                                           juce::PathStrokeType::rounded));

        juce::Path valueArc;
        valueArc.addCentredArc (centreX, centreY, radius, radius, 0.0f,
                                rotaryStartAngle, angle, true);
        g.setColour (slider.findColour (juce::Slider::thumbColourId));
        g.strokePath (valueArc, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved,
                                                      juce::PathStrokeType::rounded));

        juce::Path pointer;
        pointer.addRoundedRectangle (-1.5f, -radius + 3.0f, 3.0f, radius * 0.42f, 1.0f);
        g.setColour (text);
        g.fillPath (pointer, juce::AffineTransform::rotation (angle).translated (centreX, centreY));
    }

    void VSTLookAndFeel::drawProgressBar (juce::Graphics& g,
                                          juce::ProgressBar&,
                                          int width, int height,
                                          double progress,
                                          const juce::String& textToShow)
    {
        auto bounds = juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height);

        g.setColour (panelRaised);
        g.fillRect (bounds);

        if (progress > 0.0)
        {
            g.setColour (accent);
            g.fillRect (bounds.withWidth (bounds.getWidth()
                                          * (float) juce::jlimit (0.0, 1.0, progress)));
        }

        g.setColour (border);
        g.drawRect (bounds, 1.0f);

        if (textToShow.isNotEmpty())
        {
            g.setColour (text);
            g.setFont (font (10.5f, true));
            g.drawFittedText (textToShow,
                              juce::Rectangle<int> (width, height),
                              juce::Justification::centred,
                              1);
        }
    }

    void VSTLookAndFeel::drawToggleButton (juce::Graphics& g,
                                           juce::ToggleButton& button,
                                           bool highlighted,
                                           bool)
    {
        auto bounds = button.getLocalBounds().toFloat();
        const bool asRadio = (bool) button.getProperties()["vstRadioToggle"];
        const bool toggled = button.getToggleState();

        const auto size = asRadio ? 14.0f : 15.0f;
        const auto left = bounds.getX() + (asRadio ? 1.0f : 0.0f);

        if (asRadio)
        {
            auto circle = juce::Rectangle<float> (left,
                                                  bounds.getCentreY() - size * 0.5f,
                                                  size, size);

            g.setColour (toggled ? accent : panelAlt);
            g.fillEllipse (circle);

            g.setColour (toggled ? accentBright
                                 : (highlighted ? border.brighter (0.2f) : border));
            g.drawEllipse (circle, 1.0f);

            if (toggled)
            {
                g.setColour (juce::Colours::white);
                g.fillEllipse (circle.reduced (4.0f));
            }
        }
        else
        {
            auto box = juce::Rectangle<float> (left,
                                               bounds.getCentreY() - size * 0.5f,
                                               size, size);

            g.setColour (toggled ? accent : panelAlt);
            g.fillRoundedRectangle (box, 2.0f);

            g.setColour (toggled ? accentBright.withAlpha (0.9f)
                                 : (highlighted ? border.brighter (0.2f) : border));
            g.drawRoundedRectangle (box, 2.0f, 1.0f);

            if (toggled)
            {
                juce::Path tick;
                tick.startNewSubPath (box.getX() + 3.5f, box.getCentreY());
                tick.lineTo (box.getX() + 6.5f, box.getBottom() - 4.0f);
                tick.lineTo (box.getRight() - 3.0f, box.getY() + 4.0f);

                g.setColour (juce::Colours::white);
                g.strokePath (tick, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved,
                                                           juce::PathStrokeType::rounded));
            }
        }

        g.setColour (button.findColour (juce::ToggleButton::textColourId)
                          .withMultipliedAlpha (button.isEnabled() ? 1.0f : 0.5f)
                          .withMultipliedAlpha (highlighted ? 1.0f : 0.9f));
        g.setFont (font (12.0f));
        g.drawFittedText (button.getButtonText(),
                          bounds.withTrimmedLeft (size + 8.0f).toNearestInt(),
                          juce::Justification::centredLeft,
                          1);
    }

    void initialise()
    {
        regularTypeface  = makeTypeface (BinaryData::MontserratRegular_ttf,
                                         BinaryData::MontserratRegular_ttfSize);
        semiboldTypeface = makeTypeface (BinaryData::MontserratSemiBold_ttf,
                                         BinaryData::MontserratSemiBold_ttfSize);
        boldTypeface     = makeTypeface (BinaryData::MontserratBold_ttf,
                                         BinaryData::MontserratBold_ttfSize);

        lookAndFeel = std::make_unique<VSTLookAndFeel>();
        juce::LookAndFeel::setDefaultLookAndFeel (lookAndFeel.get());
    }

    void shutdown()
    {
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        lookAndFeel.reset();
        regularTypeface = nullptr;
        semiboldTypeface = nullptr;
        boldTypeface = nullptr;
    }
}
