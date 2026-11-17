#pragma once

#include <JuceHeader.h>

class AppSettings
{
public:
    AppSettings();

    void load();
    void save();

    juce::String getString (const juce::String& key, const juce::String& defaultValue = {}) const;
    int getInt (const juce::String& key, int defaultValue = 0) const;
    bool getBool (const juce::String& key, bool defaultValue = false) const;
    double getDouble (const juce::String& key, double defaultValue = 0.0) const;

    void setString (const juce::String& key, const juce::String& value);
    void setInt (const juce::String& key, int value);
    void setBool (const juce::String& key, bool value);
    void setDouble (const juce::String& key, double value);

    juce::StringArray getPluginFolders() const;
    void setPluginFolders (const juce::StringArray& folders);

    juce::File getSettingsFile() const { return settingsFile; }
    juce::File getPortableFolder() const { return portableFolder; }

    juce::XmlElement* getRoot() const { return root.get(); }

    juce::String getWindowState() const;
    void setWindowState (const juce::String& state);

private:
    void ensureRoot();

    juce::File settingsFile;
    juce::File portableFolder;
    std::unique_ptr<juce::XmlElement> root;
};
