#include "PluginScanner.h"

#include <chrono>
#include <condition_variable>
#include <mutex>

namespace
{
    constexpr const char* listTag = "VST_RUNNER_PLUGIN_LIST";
    constexpr const char* itemTag = "PLUGIN";
}

PluginScanServer::PluginScanServer()
{
   #if JUCE_PLUGINHOST_VST3
    juce::addHeadlessDefaultFormatsToManager (formatManager);
   #else
    jassertfalse;
   #endif
}

void PluginScanServer::handleMessageFromCoordinator (const juce::MemoryBlock& block)
{
    juce::MemoryInputStream stream { block, false };
    const auto formatName = stream.readString();
    const auto identifier = stream.readString();

    juce::OwnedArray<juce::PluginDescription> descriptions;

    juce::AudioPluginFormat* format = nullptr;

    for (auto* candidate : formatManager.getFormats())
        if (candidate->getName() == formatName)
            format = candidate;

    if (format != nullptr && identifier.isNotEmpty())
        format->findAllTypesForFile (descriptions, identifier);

    juce::XmlElement xml (listTag);

    for (auto* description : descriptions)
        if (auto child = description->createXml())
            xml.addChildElement (child.release());

    const auto text = xml.toString();
    sendMessageToCoordinator ({ text.toRawUTF8(), text.getNumBytesAsUTF8() });
}

void PluginScanServer::handleConnectionLost()
{
    juce::JUCEApplicationBase::quit();
}

//==============================================================================
class PluginScanner::Coordinator final : private juce::ChildProcessCoordinator
{
public:
    Coordinator()
    {
        connected = launchWorkerProcess (juce::File::getSpecialLocation (juce::File::currentExecutableFile),
                                         PluginScanServer::processUID,
                                         0,
                                         0);
    }

    ~Coordinator() override
    {
        killWorkerProcess();
    }

    bool isConnected() const { return connected; }

    enum class State
    {
        timeout,
        gotResult,
        connectionLost
    };

    struct Response
    {
        State state = State::timeout;
        std::unique_ptr<juce::XmlElement> xml;
    };

    bool request (const juce::String& formatName,
                  const juce::String& identifier,
                  juce::XmlElement*& result,
                  int timeoutMilliseconds)
    {
        juce::MemoryBlock block;
        juce::MemoryOutputStream stream { block, true };
        stream.writeString (formatName);
        stream.writeString (identifier);

        if (! sendMessageToWorker (block))
            return false;

        const auto deadline = juce::Time::getMillisecondCounterHiRes()
                                + (double) timeoutMilliseconds;

        std::unique_lock<std::mutex> lock { mutex };

        for (;;)
        {
            if (gotResult)
            {
                gotResult = false;
                result = responseXml.release();
                return true;
            }

            if (connectionLost)
            {
                connectionLost = false;
                return false;
            }

            if (juce::Time::getMillisecondCounterHiRes() >= deadline)
                return false;

            condvar.wait_for (lock, std::chrono::milliseconds (50));
        }
    }

    using ChildProcessCoordinator::sendMessageToWorker;

private:
    void handleMessageFromWorker (const juce::MemoryBlock& block) override
    {
        const std::lock_guard<std::mutex> lock { mutex };
        responseXml = juce::parseXML (block.toString());
        gotResult = true;
        condvar.notify_one();
    }

    void handleConnectionLost() override
    {
        const std::lock_guard<std::mutex> lock { mutex };
        connectionLost = true;
        condvar.notify_one();
    }

    std::mutex mutex;
    std::condition_variable condvar;
    std::unique_ptr<juce::XmlElement> responseXml;
    bool gotResult = false;
    bool connectionLost = false;
    bool connected = false;
};

//==============================================================================
PluginScanner::PluginScanner() = default;
PluginScanner::~PluginScanner() = default;

bool PluginScanner::ensureCoordinator()
{
    if (coordinator != nullptr)
        return true;

    auto candidate = std::make_unique<Coordinator>();

    if (! candidate->isConnected())
        return false;

    coordinator = std::move (candidate);
    return true;
}

void PluginScanner::resetCoordinator()
{
    coordinator.reset();
}

bool PluginScanner::scanPlugin (const juce::String& formatName,
                                const juce::String& fileOrIdentifier,
                                std::vector<juce::PluginDescription>& results,
                                int timeoutMilliseconds)
{
    if (cancelled)
        return false;

    if (! ensureCoordinator())
        return false;

    juce::XmlElement* xml = nullptr;

    if (! coordinator->request (formatName, fileOrIdentifier, xml, timeoutMilliseconds))
    {
        resetCoordinator();
        return false;
    }

    std::unique_ptr<juce::XmlElement> ownedXml { xml };

    if (ownedXml == nullptr)
        return true;

    for (auto* item : ownedXml->getChildIterator())
    {
        juce::PluginDescription description;

        if (description.loadFromXml (*item))
            results.push_back (description);
    }

    return true;
}
