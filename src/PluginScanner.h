#pragma once

#include <JuceHeader.h>
#include <vector>

class PluginScanServer final : public juce::ChildProcessWorker
{
public:
    PluginScanServer();
    ~PluginScanServer() override = default;

    using ChildProcessWorker::initialiseFromCommandLine;

    static constexpr const char* processUID = "vstrunner-plugin-scanner";

private:
    void handleMessageFromCoordinator (const juce::MemoryBlock&) override;
    void handleConnectionLost() override;

    juce::AudioPluginFormatManager formatManager;
};

class PluginScanner
{
public:
    PluginScanner();
    ~PluginScanner();

    bool scanPlugin (const juce::String& formatName,
                     const juce::String& fileOrIdentifier,
                     std::vector<juce::PluginDescription>& results,
                     int timeoutMilliseconds = 30000);

    void cancel() { cancelled = true; }

private:
    class Coordinator;

    bool ensureCoordinator();
    void resetCoordinator();

    std::unique_ptr<Coordinator> coordinator;
    std::atomic<bool> cancelled { false };
};
