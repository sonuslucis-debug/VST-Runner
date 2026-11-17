#include "PluginWindow.h"
#include "Theme.h"

PluginWindow::PluginWindow (juce::AudioProcessor& processorIn, const juce::String& title)
    : juce::DocumentWindow (title,
                            Theme::panel,
                            juce::DocumentWindow::closeButton | juce::DocumentWindow::minimiseButton),
      processor (processorIn)
{
    setUsingNativeTitleBar (true);
    setResizable (false, false);

    if (processor.hasEditor())
        editor = processor.createEditorAndMakeActive();

    if (editor == nullptr)
    {
        auto* generic = new juce::GenericAudioProcessorEditor (processor);
        generic->setResizeLimits (220, 260, 1200, 1200);
        editor = generic;
    }

    setContentOwned (editor, true);
    setResizable (editor->isResizable(), false);

    if (editor->isResizable())
    {
        constrainer.setMinimumSize (120, 120);
        constrainer.setMaximumSize (4096, 4096);
        setConstrainer (&constrainer);
    }

    // Keep oversized editors on screen.
    auto area = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->userBounds;

    if (getWidth() > area.getWidth() || getHeight() > area.getHeight())
    {
        auto scale = juce::jmin ((float) area.getWidth() / (float) getWidth(),
                                 (float) area.getHeight() / (float) getHeight());
        scale = juce::jlimit (0.4f, 1.0f, scale);

        if (editor->isResizable())
            setSize (juce::roundToInt ((float) getWidth() * scale),
                     juce::roundToInt ((float) getHeight() * scale));
    }

    centreWithSize (getWidth(), getHeight());
    setVisible (true);
    toFront (true);
}

PluginWindow::~PluginWindow()
{
    clearContentComponent();
    editor = nullptr;
}

void PluginWindow::closeButtonPressed()
{
    juce::Component::SafePointer<PluginWindow> safe (this);

    juce::MessageManager::callAsync ([safe]() mutable
    {
        if (auto* window = safe.getComponent())
            if (window->onClose)
                window->onClose();
    });
}
