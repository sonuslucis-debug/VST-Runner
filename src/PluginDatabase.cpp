#include "PluginDatabase.h"
#include "AppSettings.h"
#include "PluginScanner.h"

#include <algorithm>
#include <set>

namespace
{
    constexpr const char* pluginsTag = "PLUGINS";
    constexpr const char* favouritesTag = "FAVOURITES";
}

class PluginDatabase::ScanThread final : public juce::Thread
{
public:
    explicit ScanThread (PluginDatabase& ownerIn)
        : juce::Thread ("VST Runner plugin scan"), owner (ownerIn)
    {
    }

    void run() override
    {
        owner.scanning = true;
        owner.scanProgress = 0.0f;
        owner.setScanStatus ("Finding VST3 plugins...");

        const auto files = owner.findPluginFiles();

        if (files.empty())
        {
            owner.setScanStatus ("No VST3 plugins found.");
            owner.finishScan();
            return;
        }

        PluginScanner scanner;
        int scanned = 0;

        for (const auto& file : files)
        {
            if (threadShouldExit())
                break;

            owner.setScanStatus ("Scanning " + file.getFileName() + "...");
            owner.scanProgress = (float) scanned / (float) files.size();

            std::vector<juce::PluginDescription> found;
            scanner.scanPlugin ("VST3", file.getFullPathName(), found, 25000);

            if (! found.empty())
                owner.addDescriptions (found);

            ++scanned;
            owner.scanProgress = (float) scanned / (float) files.size();
        }

        owner.scanProgress = 1.0f;
        owner.setScanStatus (threadShouldExit() ? "Scan cancelled."
                                                : "Scan complete: " + juce::String (scanned) + " plugin files checked.");
        owner.finishScan();
    }

private:
    PluginDatabase& owner;
};

class PluginDatabase::FileScanThread final : public juce::Thread
{
public:
    FileScanThread (PluginDatabase& ownerIn,
                    juce::File fileIn,
                    std::function<void (std::vector<juce::PluginDescription>)> callbackIn)
        : juce::Thread ("VST Runner single plugin scan"),
          owner (ownerIn),
          file (std::move (fileIn)),
          callback (std::move (callbackIn))
    {
    }

    void run() override
    {
        std::vector<juce::PluginDescription> found;
        PluginScanner scanner;
        scanner.scanPlugin ("VST3", file.getFullPathName(), found, 25000);

        if (! found.empty())
            owner.addDescriptions (found);

        auto callbackCopy = callback;
        auto foundCopy = found;

        juce::MessageManager::callAsync ([callbackCopy, foundCopy]
        {
            if (callbackCopy)
                callbackCopy (foundCopy);
        });
    }

private:
    PluginDatabase& owner;
    juce::File file;
    std::function<void (std::vector<juce::PluginDescription>)> callback;
};

//==============================================================================
PluginDatabase::PluginDatabase (AppSettings& settingsIn)
    : settings (settingsIn)
{
   #if JUCE_PLUGINHOST_VST3
    juce::addDefaultFormatsToManager (formats);
   #endif

    load();
}

PluginDatabase::~PluginDatabase()
{
    if (scanThread != nullptr)
    {
        scanThread->signalThreadShouldExit();
        scanThread->stopThread (5000);
        scanThread.reset();
    }

    if (fileScanThread != nullptr)
    {
        fileScanThread->signalThreadShouldExit();
        fileScanThread->stopThread (5000);
        fileScanThread.reset();
    }
}

juce::String PluginDatabase::keyFor (const juce::PluginDescription& description)
{
    return description.createIdentifierString();
}

void PluginDatabase::load()
{
    plugins.clear();
    favourites.clear();

    if (auto* root = settings.getRoot())
    {
        if (auto* list = root->getChildByName (pluginsTag))
        {
            for (auto* item : list->getChildIterator())
            {
                juce::PluginDescription description;

                if (description.loadFromXml (*item))
                    plugins.push_back (std::move (description));
            }
        }

        if (auto* fav = root->getChildByName (favouritesTag))
            for (auto* item : fav->getChildIterator())
                if (item->hasTagName ("ID"))
                    favourites.addIfNotAlreadyThere (item->getStringAttribute ("key"));
    }

    sortPlugins();
}

void PluginDatabase::save()
{
    auto* root = settings.getRoot();

    if (root == nullptr)
        return;

    if (auto* existing = root->getChildByName (pluginsTag))
        root->removeChildElement (existing, true);

    auto* list = root->createNewChildElement (pluginsTag);

    {
        const juce::ScopedLock scopedLock { this->lock };

        for (const auto& plugin : plugins)
            if (auto xml = plugin.createXml())
                list->addChildElement (xml.release());
    }

    if (auto* existing = root->getChildByName (favouritesTag))
        root->removeChildElement (existing, true);

    auto* fav = root->createNewChildElement (favouritesTag);

    {
        const juce::ScopedLock scopedLock { this->lock };

        for (const auto& key : favourites)
            fav->createNewChildElement ("ID")->setAttribute ("key", key);
    }

    settings.save();
}

std::vector<juce::PluginDescription> PluginDatabase::getPlugins() const
{
    const juce::ScopedLock scopedLock { this->lock };
    return plugins;
}

std::vector<juce::PluginDescription> PluginDatabase::getInstruments() const
{
    std::vector<juce::PluginDescription> result;

    {
        const juce::ScopedLock scopedLock { this->lock };

        for (const auto& plugin : plugins)
            if (plugin.isInstrument)
                result.push_back (plugin);
    }

    return result;
}

std::vector<juce::PluginDescription> PluginDatabase::getEffects() const
{
    std::vector<juce::PluginDescription> result;

    {
        const juce::ScopedLock scopedLock { this->lock };

        for (const auto& plugin : plugins)
            if (! plugin.isInstrument)
                result.push_back (plugin);
    }

    return result;
}

std::vector<juce::PluginDescription> PluginDatabase::getFavourites() const
{
    std::vector<juce::PluginDescription> result;

    {
        const juce::ScopedLock scopedLock { this->lock };

        for (const auto& plugin : plugins)
            if (favourites.contains (keyFor (plugin)))
                result.push_back (plugin);
    }

    return result;
}

bool PluginDatabase::isFavourite (const juce::PluginDescription& description) const
{
    const juce::ScopedLock scopedLock { this->lock };
    return favourites.contains (keyFor (description));
}

void PluginDatabase::toggleFavourite (const juce::PluginDescription& description)
{
    const auto key = keyFor (description);

    {
        const juce::ScopedLock scopedLock { this->lock };

        if (favourites.contains (key))
            favourites.removeString (key);
        else
            favourites.addIfNotAlreadyThere (key);
    }

    save();
    sendChangeMessage();
}

void PluginDatabase::addOrUpdate (const juce::PluginDescription& description)
{
    addDescriptions ({ description });
}

void PluginDatabase::addDescriptions (const std::vector<juce::PluginDescription>& descriptions)
{
    bool changed = false;

    {
        const juce::ScopedLock scopedLock { this->lock };

        for (const auto& description : descriptions)
        {
            const auto key = keyFor (description);
            auto existing = std::find_if (plugins.begin(), plugins.end(),
                                          [&key] (const juce::PluginDescription& p)
                                          {
                                              return keyFor (p) == key;
                                          });

            if (existing == plugins.end())
            {
                plugins.push_back (description);
                changed = true;
            }
            else
            {
                *existing = description;
                changed = true;
            }
        }

        sortPlugins();
    }

    if (changed)
        sendChangeMessage();
}

void PluginDatabase::clear()
{
    {
        const juce::ScopedLock scopedLock { this->lock };
        plugins.clear();
    }

    save();
    sendChangeMessage();
}

void PluginDatabase::sortPlugins()
{
    std::sort (plugins.begin(), plugins.end(),
               [] (const juce::PluginDescription& a, const juce::PluginDescription& b)
               {
                   if (a.isInstrument != b.isInstrument)
                       return a.isInstrument > b.isInstrument;

                   return a.name.compareIgnoreCase (b.name) < 0;
               });
}

std::vector<juce::File> PluginDatabase::findPluginFiles() const
{
    std::vector<juce::File> result;
    std::set<juce::String> seen;

    juce::FileSearchPath paths = getSearchPaths();

    for (int i = 0; i < paths.getNumPaths(); ++i)
    {
        juce::File folder (paths[i]);

        if (! folder.isDirectory())
            continue;

        juce::Array<juce::File> files;
        folder.findChildFiles (files, juce::File::findFilesAndDirectories, true, "*.vst3");

        for (const auto& file : files)
        {
            // Skip binaries that live inside a .vst3 bundle: the bundle itself is the plugin.
            bool insideBundle = false;

            for (auto parent = file.getParentDirectory();
                 parent != juce::File();
                 parent = parent.getParentDirectory())
            {
                if (parent.getFileExtension().equalsIgnoreCase (".vst3"))
                {
                    insideBundle = true;
                    break;
                }

                if (parent.getFullPathName().length() <= 3)
                    break;
            }

            if (insideBundle)
                continue;

            const auto path = file.getFullPathName();

            if (seen.insert (path).second)
                result.push_back (file);
        }
    }

    std::sort (result.begin(), result.end(),
               [] (const juce::File& a, const juce::File& b)
               {
                   return a.getFileName().compareIgnoreCase (b.getFileName()) < 0;
               });

    return result;
}

juce::FileSearchPath PluginDatabase::getSearchPaths() const
{
    juce::FileSearchPath result;

    for (auto* format : formats.getFormats())
    {
        auto defaults = format->getDefaultLocationsToSearch();

        for (int i = 0; i < defaults.getNumPaths(); ++i)
            result.addIfNotAlreadyThere (juce::File (defaults[i]));
    }

    result.addIfNotAlreadyThere (juce::File ("C:\\Program Files\\Common Files\\VST3"));
    result.addIfNotAlreadyThere (juce::File ("C:\\Program Files\\VSTPlugins"));
    result.addIfNotAlreadyThere (juce::File ("C:\\Program Files\\VSTPlugins\\x64"));
    result.addIfNotAlreadyThere (juce::File ("C:\\Program Files (x86)\\VSTPlugins"));

    for (const auto& folder : settings.getPluginFolders())
        result.addIfNotAlreadyThere (juce::File (folder));

    return result;
}

void PluginDatabase::scanAsync()
{
    if (scanning.exchange (true))
        return;

    if (scanThread != nullptr)
    {
        scanThread->stopThread (3000);
        scanThread.reset();
    }

    scanThread = std::make_unique<ScanThread> (*this);
    scanThread->startThread();
}

void PluginDatabase::cancelScan()
{
    if (scanThread != nullptr)
        scanThread->signalThreadShouldExit();
}

void PluginDatabase::finishScan()
{
    scanning = false;
    save();
    sendChangeMessage();
}

void PluginDatabase::setScanStatus (const juce::String& status)
{
    {
        const juce::ScopedLock scopedLock { statusLock };
        scanStatus = status;
    }

    sendChangeMessage();
}

juce::String PluginDatabase::getScanStatus() const
{
    const juce::ScopedLock scopedLock { statusLock };
    return scanStatus;
}

void PluginDatabase::scanFileAsync (const juce::File& file,
                                    std::function<void (std::vector<juce::PluginDescription>)> callback)
{
    if (fileScanThread != nullptr)
    {
        fileScanThread->stopThread (3000);
        fileScanThread.reset();
    }

    fileScanThread = std::make_unique<FileScanThread> (*this, file, std::move (callback));
    fileScanThread->startThread();
}

std::unique_ptr<juce::AudioPluginInstance> PluginDatabase::createInstance (const juce::PluginDescription& description,
                                                                           double sampleRate,
                                                                           int blockSize,
                                                                           juce::String& error) const
{
    return formats.createPluginInstance (description, sampleRate, blockSize, error);
}
