#include "PluginSlot.h"
#include "PluginDatabase.h"
#include "PluginWindow.h"

#include <algorithm>

namespace
{
    bool trySetLayout (juce::AudioPluginInstance& plugin,
                       bool instrument,
                       juce::AudioChannelSet mainInput,
                       juce::AudioChannelSet mainOutput)
    {
        auto layout = plugin.getBusesLayout();

        for (int i = 0; i < layout.inputBuses.size(); ++i)
            layout.inputBuses.setUnchecked (i, juce::AudioChannelSet::disabled());

        for (int i = 0; i < layout.outputBuses.size(); ++i)
            layout.outputBuses.setUnchecked (i, juce::AudioChannelSet::disabled());

        if (! layout.inputBuses.isEmpty())
            layout.inputBuses.setUnchecked (0, instrument ? juce::AudioChannelSet::disabled() : mainInput);

        if (! layout.outputBuses.isEmpty())
            layout.outputBuses.setUnchecked (0, mainOutput);

        return plugin.setBusesLayout (layout);
    }

    void configureBuses (juce::AudioPluginInstance& plugin, bool instrument)
    {
        if (instrument)
        {
            if (trySetLayout (plugin, true, {}, juce::AudioChannelSet::stereo()))
                return;

            if (trySetLayout (plugin, true, {}, juce::AudioChannelSet::mono()))
                return;
        }
        else
        {
            if (trySetLayout (plugin, false, juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo()))
                return;

            if (trySetLayout (plugin, false, juce::AudioChannelSet::mono(), juce::AudioChannelSet::mono()))
                return;
        }

        plugin.enableAllBuses();
    }
}

//==============================================================================
PluginSlot::PluginSlot (PluginDatabase& databaseIn,
                        const juce::PluginDescription& descriptionIn,
                        bool isInstrument)
    : database (databaseIn),
      description (descriptionIn),
      instrument (isInstrument)
{
}

PluginSlot::~PluginSlot()
{
    window.reset();
    plugin.reset();
}

bool PluginSlot::load (double sampleRate, int blockSize, juce::String& error)
{
    unload();

    auto instance = database.createInstance (description, sampleRate, blockSize, error);

    if (instance == nullptr)
    {
        if (error.isEmpty())
            error = "The plugin could not be created.";

        return false;
    }

    plugin = std::move (instance);

    try
    {
        configureBuses (*plugin, instrument);
        prepare (sampleRate, blockSize);
    }
    catch (...)
    {
        plugin.reset();
        error = "The plugin threw an exception while being prepared.";
        return false;
    }

    return true;
}

void PluginSlot::unload()
{
    window.reset();

    if (plugin != nullptr)
    {
        plugin->releaseResources();
        plugin.reset();
    }
}

void PluginSlot::prepare (double sampleRate, int blockSize)
{
    if (plugin == nullptr)
        return;

    currentSampleRate = sampleRate;
    currentBlockSize = blockSize;

    plugin->setRateAndBufferSizeDetails (sampleRate, blockSize);
    plugin->prepareToPlay (sampleRate, blockSize);
}

void PluginSlot::releaseResources()
{
    if (plugin != nullptr)
        plugin->releaseResources();
}

void PluginSlot::process (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    if (plugin == nullptr)
        return;

    if (bypassed.load())
    {
        if (auto* bypassParameter = plugin->getBypassParameter())
            bypassParameter->setValue (1.0f);
        else
            return;
    }
    else if (auto* bypassParameter = plugin->getBypassParameter())
    {
        bypassParameter->setValue (0.0f);
    }

    const auto numChannels = juce::jmin (buffer.getNumChannels(),
                                         juce::jmax (1, plugin->getTotalNumOutputChannels()));

    if (numChannels <= 0 || buffer.getNumSamples() <= 0)
        return;

    juce::AudioBuffer<float> view (buffer.getArrayOfWritePointers(),
                                   numChannels,
                                   buffer.getNumSamples());

    juce::ScopedNoDenormals noDenormals;
    plugin->processBlock (view, midi);
}

void PluginSlot::reset()
{
    if (plugin != nullptr)
        plugin->reset();
}

void PluginSlot::setBypassed (bool shouldBypass)
{
    bypassed = shouldBypass;
}

juce::String PluginSlot::getName() const
{
    if (plugin != nullptr)
        return plugin->getName();

    return description.name;
}

juce::String PluginSlot::getVendor() const
{
    if (plugin != nullptr && plugin->getPluginDescription().manufacturerName.isNotEmpty())
        return plugin->getPluginDescription().manufacturerName;

    return description.manufacturerName;
}

juce::String PluginSlot::getFormatName() const
{
    return description.pluginFormatName;
}

int PluginSlot::getLatencySamples() const
{
    return plugin != nullptr ? juce::jmax (0, plugin->getLatencySamples()) : 0;
}

juce::MemoryBlock PluginSlot::getState() const
{
    juce::MemoryBlock block;

    if (plugin != nullptr)
        plugin->getStateInformation (block);

    return block;
}

bool PluginSlot::setState (const juce::MemoryBlock& state)
{
    if (plugin == nullptr || state.getSize() == 0)
        return false;

    plugin->setStateInformation (state.getData(), (int) state.getSize());
    return true;
}

void PluginSlot::showEditor()
{
    if (plugin == nullptr)
        return;

    if (window == nullptr)
    {
        window = std::make_unique<PluginWindow> (*plugin, getName());
        window->onClose = [this]
        {
            if (window != nullptr)
                window->setVisible (false);
        };
    }
    else
    {
        window->setVisible (true);
        window->toFront (true);
    }
}

void PluginSlot::closeEditor()
{
    if (window != nullptr)
        window->setVisible (false);
}

bool PluginSlot::isEditorOpen() const
{
    return window != nullptr && window->isVisible();
}

//==============================================================================
bool PluginChain::add (std::unique_ptr<PluginSlot> slot)
{
    if (slot == nullptr)
        return false;

    const juce::ScopedLock scopedLock { lock };
    slots.push_back (std::move (slot));
    return true;
}

void PluginChain::remove (int index)
{
    const juce::ScopedLock scopedLock { lock };

    if (juce::isPositiveAndBelow (index, (int) slots.size()))
        slots.erase (slots.begin() + index);
}

void PluginChain::move (int fromIndex, int toIndex)
{
    const juce::ScopedLock scopedLock { lock };

    if (! juce::isPositiveAndBelow (fromIndex, (int) slots.size())
        || ! juce::isPositiveAndBelow (toIndex, (int) slots.size())
        || fromIndex == toIndex)
        return;

    auto moved = std::move (slots[(size_t) fromIndex]);
    slots.erase (slots.begin() + fromIndex);
    slots.insert (slots.begin() + toIndex, std::move (moved));
}

void PluginChain::clear()
{
    const juce::ScopedLock scopedLock { lock };
    slots.clear();
}

int PluginChain::size() const
{
    const juce::ScopedLock scopedLock { lock };
    return (int) slots.size();
}

PluginSlot* PluginChain::get (int index) const
{
    const juce::ScopedLock scopedLock { lock };

    if (juce::isPositiveAndBelow (index, (int) slots.size()))
        return slots[(size_t) index].get();

    return nullptr;
}

std::vector<PluginSlot*> PluginChain::getSlots() const
{
    const juce::ScopedLock scopedLock { lock };
    std::vector<PluginSlot*> result;
    result.reserve (slots.size());

    for (const auto& slot : slots)
        result.push_back (slot.get());

    return result;
}

void PluginChain::prepare (double sampleRate, int blockSize)
{
    const juce::ScopedLock scopedLock { lock };

    for (auto& slot : slots)
        slot->prepare (sampleRate, blockSize);
}

void PluginChain::releaseResources()
{
    const juce::ScopedLock scopedLock { lock };

    for (auto& slot : slots)
        slot->releaseResources();
}

void PluginChain::process (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    const juce::ScopedTryLock scopedLock { lock };

    if (! scopedLock.isLocked())
        return;

    for (auto& slot : slots)
        slot->process (buffer, midi);
}

void PluginChain::processOffline (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    const juce::ScopedLock scopedLock { lock };

    for (auto& slot : slots)
        slot->process (buffer, midi);
}

void PluginChain::saveToXml (juce::XmlElement& parent) const
{
    const juce::ScopedLock scopedLock { lock };

    for (const auto& slot : slots)
    {
        auto* element = parent.createNewChildElement ("SLOT");
        element->setAttribute ("bypassed", slot->isBypassed());

        if (auto xml = slot->getDescription().createXml())
            element->addChildElement (xml.release());

        const auto state = slot->getState();

        if (state.getSize() > 0)
            element->createNewChildElement ("STATE")->addTextElement (state.toBase64Encoding());
    }
}

bool PluginChain::loadFromXml (const juce::XmlElement& parent,
                               PluginDatabase& database,
                               double sampleRate,
                               int blockSize,
                               juce::String& error)
{
    clear();

    for (auto* element : parent.getChildIterator())
    {
        if (! element->hasTagName ("SLOT"))
            continue;

        auto* pluginXml = element->getChildByName ("PLUGIN");

        if (pluginXml == nullptr && element->getFirstChildElement() != nullptr)
            pluginXml = element->getFirstChildElement();

        if (pluginXml == nullptr)
            continue;

        juce::PluginDescription description;

        if (! description.loadFromXml (*pluginXml))
            continue;

        auto slot = std::make_unique<PluginSlot> (database, description, description.isInstrument);

        if (! slot->load (sampleRate, blockSize, error))
        {
            error = "Could not load '" + description.name + "': " + error;
            continue;
        }

        if (auto* stateElement = element->getChildByName ("STATE"))
        {
            juce::MemoryBlock state;

            if (state.fromBase64Encoding (stateElement->getAllSubText()))
                slot->setState (state);
        }

        slot->setBypassed (element->getBoolAttribute ("bypassed", false));
        add (std::move (slot));
    }

    return true;
}
