#pragma once

#include <JuceHeader.h>
#include <memory>

class AppSettings;
class AudioEngine;
class PluginDatabase;
class PlayMode;
class ProcessMode;

class MainComponent final : public juce::Component,
                            private juce::ChangeListener,
                            private juce::Timer
{
public:
    explicit MainComponent (AppSettings& settings);
    ~MainComponent() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    void setMode (int mode);
    int getMode() const { return currentMode; }

    std::function<void (const juce::String&)> onStatusMessage;

private:
    void showSettings();
    void showAbout();
    void updateStatus (const juce::String& message);
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;

    AppSettings& settings;
    std::unique_ptr<AudioEngine> engine;
    std::unique_ptr<PluginDatabase> database;
    std::unique_ptr<PlayMode> playMode;
    std::unique_ptr<ProcessMode> processMode;

    juce::Image logo;

    juce::Rectangle<int> logoBounds;
    juce::Label appTitle;
    juce::Label appSubtitle;
    juce::TextButton playButton { "Play" };
    juce::TextButton processButton { "Process" };
    juce::TextButton settingsButton { "Settings" };
    juce::TextButton aboutButton { "About" };
    juce::Label statusLabel;
    juce::Label deviceLabel;

    juce::String statusMessage;
    double statusMessageTime = 0.0;

    int currentMode = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
