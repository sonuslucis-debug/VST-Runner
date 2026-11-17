#pragma once

#include <JuceHeader.h>
#include <atomic>
#include <memory>
#include <vector>

class PluginDatabase;
class PluginWindow;

class PluginSlot
{
public:
    PluginSlot (PluginDatabase& database,
                const juce::PluginDescription& description,
                bool isInstrument);
    ~PluginSlot();

    bool load (double sampleRate, int blockSize, juce::String& error);
    void unload();

    void prepare (double sampleRate, int blockSize);
    void releaseResources();

    void process (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi);
    void reset();

    void setBypassed (bool shouldBypass);
    bool isBypassed() const { return bypassed.load(); }

    bool hasPlugin() const { return plugin != nullptr; }
    bool isInstrument() const { return instrument; }

    juce::String getName() const;
    juce::String getVendor() const;
    juce::String getFormatName() const;
    juce::PluginDescription getDescription() const { return description; }
    juce::AudioPluginInstance* getPlugin() const { return plugin.get(); }
    int getLatencySamples() const;

    juce::MemoryBlock getState() const;
    bool setState (const juce::MemoryBlock& state);

    void showEditor();
    void closeEditor();
    bool isEditorOpen() const;

private:
    PluginDatabase& database;
    juce::PluginDescription description;
    std::unique_ptr<juce::AudioPluginInstance> plugin;
    std::unique_ptr<PluginWindow> window;
    bool instrument = false;
    std::atomic<bool> bypassed { false };
    double currentSampleRate = 0.0;
    int currentBlockSize = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginSlot)
};

//==============================================================================
class PluginChain
{
public:
    PluginChain() = default;
    ~PluginChain() = default;

    bool add (std::unique_ptr<PluginSlot> slot);
    void remove (int index);
    void move (int fromIndex, int toIndex);
    void clear();

    int size() const;
    PluginSlot* get (int index) const;
    std::vector<PluginSlot*> getSlots() const;

    void prepare (double sampleRate, int blockSize);
    void releaseResources();
    void process (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi);

    /** Processes with a blocking lock. Only use from a non-realtime render thread. */
    void processOffline (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi);

    void saveToXml (juce::XmlElement& parent) const;
    bool loadFromXml (const juce::XmlElement& parent,
                      PluginDatabase& database,
                      double sampleRate,
                      int blockSize,
                      juce::String& error);

private:
    mutable juce::CriticalSection lock;
    std::vector<std::unique_ptr<PluginSlot>> slots;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginChain)
};
