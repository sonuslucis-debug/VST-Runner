#pragma once

#include <JuceHeader.h>
#include <functional>
#include <vector>

class PluginDatabase;

class PluginChooser final : public juce::Component,
                            private juce::ListBoxModel,
                            private juce::ChangeListener,
                            private juce::Timer
{
public:
    PluginChooser (PluginDatabase& database,
                   bool showInstruments,
                   bool showEffects,
                   const juce::String& heading);
    ~PluginChooser() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    std::function<void (const juce::PluginDescription&)> onChoose;

    static void show (juce::Component* parent,
                      PluginDatabase& database,
                      bool showInstruments,
                      bool showEffects,
                      const juce::String& title,
                      std::function<void (const juce::PluginDescription&)> onChoose);

private:
    enum class Filter { all, instruments, effects, favourites };

    void refresh();
    void selectRow (int row);
    void chooseSelected();
    void closeDialog();

    int getNumRows() override;
    void paintListBoxItem (int rowNumber, juce::Graphics&, int width, int height, bool rowIsSelected) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
    void selectedRowsChanged (int lastRowSelected) override;

    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;

    PluginDatabase& database;
    bool allowInstruments = true;
    bool allowEffects = true;
    juce::String headingText;

    std::vector<juce::PluginDescription> filtered;

    juce::Label heading;
    juce::TextEditor searchBox;
    juce::ComboBox filterBox;
    juce::ListBox listBox { "plugins", this };
    juce::Label statusLabel;
    double scanProgress = 0.0;
    juce::ProgressBar progressBar { scanProgress };

    juce::TextButton favouriteButton { "Favourite" };
    juce::TextButton rescanButton { "Rescan" };
    juce::TextButton loadFileButton { "Load .vst3..." };
    juce::TextButton cancelButton { "Cancel" };
    juce::TextButton okButton { "Load" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginChooser)
};
