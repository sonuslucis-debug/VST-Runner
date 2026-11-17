#pragma once

#include <JuceHeader.h>
#include <atomic>
#include <memory>

class AppSettings;
class PluginChain;

class AudioEngine final : public juce::ChangeBroadcaster,
                          private juce::ChangeListener
{
public:
    explicit AudioEngine (AppSettings& settings);
    ~AudioEngine() override;

    bool initialise();
    void shutdown();

    juce::AudioDeviceManager& getDeviceManager() { return deviceManager; }
    juce::MidiKeyboardState& getKeyboardState() { return keyboardState; }

    void setPlayChain (PluginChain* chain);
    PluginChain* getPlayChain() const { return playChain.load(); }

    void setEffectChain (PluginChain* chain);

    void setMasterGain (float gain);
    float getMasterGain() const { return masterGain.load(); }

    void setMuted (bool shouldMute);
    bool isMuted() const { return muted.load(); }

    void panic();

    void setPlayMode();
    void setPreviewMode();

    // Preview playback (used by Process mode).
    void startPreview (std::shared_ptr<const juce::AudioBuffer<float>> buffer, double sourceSampleRate);
    void stopPreview();
    bool isPreviewPlaying() const;
    double getPreviewPositionSeconds() const;
    double getPreviewLengthSeconds() const;
    void setPreviewPositionSeconds (double seconds);

    double getSampleRate() const;
    int getBlockSize() const;
    juce::String getDeviceDescription() const;

    void enableAllMidiInputs();
    void saveState (juce::XmlElement& parent) const;

    void changeListenerCallback (juce::ChangeBroadcaster*) override;

private:
    class HostProcessor;

    AppSettings& settings;
    juce::AudioDeviceManager deviceManager;
    juce::AudioProcessorPlayer player;
    juce::MidiKeyboardState keyboardState;
    std::unique_ptr<HostProcessor> hostProcessor;

    std::atomic<PluginChain*> playChain { nullptr };
    std::atomic<PluginChain*> effectChain { nullptr };
    std::atomic<float> masterGain { 1.0f };
    std::atomic<bool> muted { false };

    juce::StringArray enabledMidiInputs;

    bool initialised = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AudioEngine)
};
