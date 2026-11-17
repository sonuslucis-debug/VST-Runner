#pragma once

#include <JuceHeader.h>
#include <functional>

/** A separate top-level window hosting a plugin's native editor. */
class PluginWindow final : public juce::DocumentWindow
{
public:
    PluginWindow (juce::AudioProcessor& processor, const juce::String& title);
    ~PluginWindow() override;

    void closeButtonPressed() override;

    juce::AudioProcessorEditor* getEditor() const { return editor; }
    std::function<void()> onClose;

private:
    juce::AudioProcessor& processor;
    juce::AudioProcessorEditor* editor = nullptr;
    juce::ComponentBoundsConstrainer constrainer;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginWindow)
};
