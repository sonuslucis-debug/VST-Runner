#include "AppSettings.h"

namespace
{
    constexpr const char* rootTag = "VST_RUNNER";
    constexpr const char* folderTag = "PLUGIN_FOLDERS";
}

AppSettings::AppSettings()
{
    portableFolder = juce::File::getSpecialLocation (juce::File::currentExecutableFile)
                         .getParentDirectory();

    settingsFile = portableFolder.getChildFile ("VST Runner.settings.xml");

    if (! settingsFile.hasWriteAccess())
    {
        portableFolder = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                             .getChildFile ("VST Runner");
        settingsFile = portableFolder.getChildFile ("VST Runner.settings.xml");
    }

    load();
}

void AppSettings::ensureRoot()
{
    if (root == nullptr)
        root = std::make_unique<juce::XmlElement> (rootTag);
}

void AppSettings::load()
{
    root.reset();

    if (settingsFile.existsAsFile())
        root = juce::XmlDocument::parse (settingsFile);

    ensureRoot();
}

void AppSettings::save()
{
    ensureRoot();

    if (portableFolder.createDirectory().failed())
        return;

    root->writeTo (settingsFile);
}

juce::String AppSettings::getString (const juce::String& key, const juce::String& defaultValue) const
{
    if (root == nullptr)
        return defaultValue;

    return root->getStringAttribute (key, defaultValue);
}

int AppSettings::getInt (const juce::String& key, int defaultValue) const
{
    if (root == nullptr)
        return defaultValue;

    return root->getIntAttribute (key, defaultValue);
}

bool AppSettings::getBool (const juce::String& key, bool defaultValue) const
{
    if (root == nullptr)
        return defaultValue;

    return root->getBoolAttribute (key, defaultValue);
}

double AppSettings::getDouble (const juce::String& key, double defaultValue) const
{
    if (root == nullptr)
        return defaultValue;

    return root->getDoubleAttribute (key, defaultValue);
}

void AppSettings::setString (const juce::String& key, const juce::String& value)
{
    ensureRoot();
    root->setAttribute (key, value);
}

void AppSettings::setInt (const juce::String& key, int value)
{
    ensureRoot();
    root->setAttribute (key, value);
}

void AppSettings::setBool (const juce::String& key, bool value)
{
    ensureRoot();
    root->setAttribute (key, value);
}

void AppSettings::setDouble (const juce::String& key, double value)
{
    ensureRoot();
    root->setAttribute (key, value);
}

juce::StringArray AppSettings::getPluginFolders() const
{
    juce::StringArray result;

    if (root == nullptr)
        return result;

    if (auto* folders = root->getChildByName (folderTag))
        for (auto* item : folders->getChildIterator())
            if (item->hasTagName ("FOLDER"))
                result.addIfNotAlreadyThere (item->getStringAttribute ("path"));

    return result;
}

void AppSettings::setPluginFolders (const juce::StringArray& folders)
{
    ensureRoot();

    if (auto* existing = root->getChildByName (folderTag))
        root->removeChildElement (existing, true);

    auto* element = root->createNewChildElement (folderTag);

    for (const auto& folder : folders)
        if (folder.isNotEmpty())
            element->createNewChildElement ("FOLDER")->setAttribute ("path", folder);
}

juce::String AppSettings::getWindowState() const
{
    return getString ("windowState");
}

void AppSettings::setWindowState (const juce::String& state)
{
    setString ("windowState", state);
}
