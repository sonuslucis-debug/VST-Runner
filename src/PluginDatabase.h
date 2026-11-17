#pragma once

#include <JuceHeader.h>
#include <atomic>
#include <vector>

class AppSettings;

class PluginDatabase final : public juce::ChangeBroadcaster
{
public:
    explicit PluginDatabase (AppSettings&);
    ~PluginDatabase() override;

    juce::AudioPluginFormatManager& getFormatManager() { return formats; }

    std::vector<juce::PluginDescription> getPlugins() const;
    std::vector<juce::PluginDescription> getInstruments() const;
    std::vector<juce::PluginDescription> getEffects() const;
    std::vector<juce::PluginDescription> getFavourites() const;

    bool isFavourite (const juce::PluginDescription&) const;
    void toggleFavourite (const juce::PluginDescription&);

    void load();
    void save();
    void addOrUpdate (const juce::PluginDescription&);
    void clear();

    void scanAsync();
    void cancelScan();
    bool isScanning() const { return scanning.load(); }
    float getScanProgress() const { return scanProgress.load(); }
    juce::String getScanStatus() const;
    void scanFileAsync (const juce::File&, std::function<void (std::vector<juce::PluginDescription>)>);

    std::unique_ptr<juce::AudioPluginInstance> createInstance (const juce::PluginDescription&,
                                                               double sampleRate,
                                                               int blockSize,
                                                               juce::String& error) const;

    juce::FileSearchPath getSearchPaths() const;
    static juce::String keyFor (const juce::PluginDescription&);

private:
    class ScanThread;
    class FileScanThread;

    void setScanStatus (const juce::String&);
    void finishScan();
    std::vector<juce::File> findPluginFiles() const;
    void addDescriptions (const std::vector<juce::PluginDescription>&);
    void sortPlugins();

    AppSettings& settings;
    juce::AudioPluginFormatManager formats;
    mutable juce::CriticalSection lock;
    std::vector<juce::PluginDescription> plugins;
    juce::StringArray favourites;

    std::unique_ptr<ScanThread> scanThread;
    std::unique_ptr<FileScanThread> fileScanThread;
    std::atomic<bool> scanning { false };
    std::atomic<float> scanProgress { 0.0f };
    juce::CriticalSection statusLock;
    juce::String scanStatus;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginDatabase)
};
