#pragma once

#include <JuceHeader.h>
#include "PluginSlot.h"

#include <functional>
#include <memory>

class PluginDatabase;
class AudioEngine;
class ChainPanel;

class PlayMode final : public juce::Component
{
public:
    PlayMode (PluginDatabase& database, AudioEngine& engine);
    ~PlayMode() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    void updateAudioConfig();

    void activate();
    void deactivate();

    std::function<void (const juce::String&)> onStatusMessage;

private:
    void loadInstrument();
    void showInstrumentEditor();
    void removeInstrument();
    void updateInstrumentDisplay();

    void saveSession();
    void loadSession();

    PluginDatabase& database;
    AudioEngine& engine;

    PluginChain instrumentChain;
    PluginChain effectsChain;
    std::unique_ptr<ChainPanel> chainPanel;

    juce::Rectangle<int> instrumentBounds;
    juce::Rectangle<int> instrumentHeaderBounds;
    juce::Rectangle<int> masterBounds;
    juce::Rectangle<int> keyboardHeaderBounds;

    juce::Label instrumentName;
    juce::Label instrumentDetail;
    juce::TextButton loadInstrumentButton { "Load Instrument" };
    juce::TextButton instrumentEditorButton { "Open Editor" };
    juce::TextButton instrumentRemoveButton { "Remove" };

    juce::Slider masterSlider { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
    juce::Label masterLabel;
    juce::ToggleButton muteButton { "Mute" };
    juce::TextButton panicButton { "Panic" };
    juce::TextButton saveSessionButton { "Save Session" };
    juce::TextButton loadSessionButton { "Load Session" };

    std::unique_ptr<juce::MidiKeyboardComponent> keyboard;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PlayMode)
};
