#pragma once

#include <JuceHeader.h>
#include <memory>

class AudioEngine;
class AppSettings;
class PluginDatabase;

class SettingsDialog final : public juce::Component,
                             private juce::ListBoxModel,
                             private juce::Timer
{
public:
    SettingsDialog (AudioEngine& engine, AppSettings& settings, PluginDatabase& database);
    ~SettingsDialog() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    static void show (juce::Component* parent,
                      AudioEngine& engine,
                      AppSettings& settings,
                      PluginDatabase& database);

private:
    void refreshFolders();
    void addFolder();
    void removeSelectedFolder();
    void rescan();
    void closeDialog();

    int getNumRows() override;
    void paintListBoxItem (int rowNumber, juce::Graphics&, int width, int height, bool rowIsSelected) override;

    void timerCallback() override;

    AudioEngine& engine;
    AppSettings& settings;
    PluginDatabase& database;

    juce::Label titleLabel;
    juce::Label audioHeading;
    std::unique_ptr<juce::AudioDeviceSelectorComponent> audioSelector;
    juce::Label foldersHeading;
    juce::Label foldersHint;
    juce::ListBox folderList { "folders", this };
    juce::TextButton addFolderButton { "Add Folder..." };
    juce::TextButton removeFolderButton { "Remove" };
    juce::TextButton rescanButton { "Rescan Plugins" };
    juce::Label scanStatus;
    juce::TextButton closeButton { "Close" };

    juce::StringArray folders;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SettingsDialog)
};
