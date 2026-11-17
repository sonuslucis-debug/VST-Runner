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
    }

    juce::Font font (float height, bool bold, bool semibold)
    {
        auto typeface = bold ? boldTypeface : (semibold ? semiboldTypeface : regularTypeface);

        auto options = typeface != nullptr ? juce::FontOptions (typeface)
                                           : juce::FontOptions();

        return juce::Font (options.withHeight (height));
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
        setColour (juce::ListBox::outlineColourId, border);
        setColour (juce::ListBox::textColourId, text);

        setColour (juce::Slider::backgroundColourId, panelRaised);
        setColour (juce::Slider::trackColourId, accent);
        setColour (juce::Slider::thumbColourId, accentBright);
        setColour (juce::Slider::textBoxTextColourId, text);
        setColour (juce::Slider::textBoxBackgroundColourId, panelAlt);
        setColour (juce::Slider::textBoxOutlineColourId, border);

        setColour (juce::ProgressBar::backgroundColourId, panelRaised);
        setColour (juce::ProgressBar::foregroundColourId, accentBright);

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
        return font (juce::jlimit (11.0f, 15.0f, (float) buttonHeight * 0.38f), true);
    }

    juce::Font VSTLookAndFeel::getComboBoxFont (juce::ComboBox&)
    {
        return font (13.0f);
    }

    juce::Font VSTLookAndFeel::getLabelFont (juce::Label& label)
    {
        return font (juce::jlimit (11.0f, 16.0f, (float) label.getHeight() * 0.62f));
    }

    juce::Font VSTLookAndFeel::getPopupMenuFont()
    {
        return font (14.0f);
    }

    juce::Font VSTLookAndFeel::getSliderPopupFont (juce::Slider&)
    {
        return font (13.0f, true);
    }

    void VSTLookAndFeel::drawButtonBackground (juce::Graphics& g,
                                               juce::Button& button,
                                               const juce::Colour&,
                                               bool highlighted,
                                               bool down)
    {
        auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);
        auto base = button.findColour (button.getToggleState() ? juce::TextButton::buttonOnColourId
                                                               : juce::TextButton::buttonColourId);

        if (down)
            base = base.brighter (0.10f);
        else if (highlighted)
            base = base.brighter (0.06f);

        g.setColour (base);
        g.fillRoundedRectangle (bounds, 5.0f);

        g.setColour (button.getToggleState() ? accentBright.withAlpha (0.9f) : border);
        g.drawRoundedRectangle (bounds, 5.0f, 1.0f);
    }

    void VSTLookAndFeel::drawButtonText (juce::Graphics& g,
                                         juce::TextButton& button,
                                         bool,
                                         bool)
    {
        g.setFont (getTextButtonFont (button, button.getHeight()));
        g.setColour (button.findColour (button.getToggleState() ? juce::TextButton::textColourOnId
                                                                : juce::TextButton::textColourOffId)
                         .withMultipliedAlpha (button.isEnabled() ? 1.0f : 0.5f));

        g.drawFittedText (button.getButtonText(),
                          button.getLocalBounds().reduced (5, 0),
                          juce::Justification::centred,
                          1,
                          0.9f);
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

        if (style == juce::Slider::LinearHorizontal)
        {
            const auto trackY = (float) y + (float) height * 0.5f;
            const auto startX = (float) x + 6.0f;
            const auto endX = (float) x + (float) width - 6.0f;

            g.setColour (slider.findColour (juce::Slider::backgroundColourId));
            g.fillRoundedRectangle (startX, trackY - 2.0f, endX - startX, 4.0f, 2.0f);

            g.setColour (slider.findColour (juce::Slider::trackColourId));
            g.fillRoundedRectangle (startX, trackY - 2.0f, juce::jmax (0.0f, sliderPos - startX), 4.0f, 2.0f);

            g.setColour (slider.findColour (juce::Slider::thumbColourId));
            g.fillEllipse (sliderPos - 6.0f, trackY - 6.0f, 12.0f, 12.0f);
        }
        else
        {
            const auto trackX = (float) x + (float) width * 0.5f;
            const auto startY = (float) y + 6.0f;
            const auto endY = (float) y + (float) height - 6.0f;

            g.setColour (slider.findColour (juce::Slider::backgroundColourId));
            g.fillRoundedRectangle (trackX - 2.0f, startY, 4.0f, endY - startY, 2.0f);

            g.setColour (slider.findColour (juce::Slider::trackColourId));
            g.fillRoundedRectangle (trackX - 2.0f, sliderPos, 4.0f, juce::jmax (0.0f, endY - sliderPos), 2.0f);

            g.setColour (slider.findColour (juce::Slider::thumbColourId));
            g.fillEllipse (trackX - 6.0f, sliderPos - 6.0f, 12.0f, 12.0f);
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
        auto bounds = juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height).reduced (0.5f);

        g.setColour (panelRaised);
        g.fillRoundedRectangle (bounds, 4.0f);

        if (progress > 0.0)
        {
            g.setColour (accentBright);
            g.fillRoundedRectangle (bounds.withWidth (bounds.getWidth() * (float) juce::jlimit (0.0, 1.0, progress)),
                                    4.0f);
        }

        if (textToShow.isNotEmpty())
        {
            g.setColour (text);
            g.setFont (font (12.0f, true));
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
        auto box = bounds.removeFromLeft (juce::jmin (bounds.getHeight(), 22.0f)).reduced (2.0f);

        g.setColour (button.getToggleState() ? accent : panelAlt);
        g.fillRoundedRectangle (box, 4.0f);
        g.setColour (button.getToggleState() ? accentBright : border);
        g.drawRoundedRectangle (box, 4.0f, 1.0f);

        if (button.getToggleState())
        {
            juce::Path tick;
            tick.startNewSubPath (box.getX() + box.getWidth() * 0.25f, box.getCentreY());
            tick.lineTo (box.getX() + box.getWidth() * 0.44f, box.getBottom() - box.getHeight() * 0.30f);
            tick.lineTo (box.getX() + box.getWidth() * 0.76f, box.getY() + box.getHeight() * 0.28f);
            g.setColour (juce::Colours::white);
            g.strokePath (tick, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved,
                                                      juce::PathStrokeType::rounded));
        }

        g.setColour (button.findColour (juce::ToggleButton::textColourId)
                         .withMultipliedAlpha (button.isEnabled() ? 1.0f : 0.5f)
                         .withMultipliedAlpha (highlighted ? 1.0f : 0.9f));
        g.setFont (font (13.0f));
        g.drawFittedText (button.getButtonText(),
                          bounds.reduced (6.0f, 0.0f).toNearestInt(),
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
