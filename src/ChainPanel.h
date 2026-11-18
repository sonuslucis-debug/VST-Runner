#pragma once

#include <JuceHeader.h>
#include <functional>

class PluginDatabase;
class PluginChain;

/** A reusable, serial VST3 effect-chain editor. */
class ChainPanel final : public juce::Component,
                         private juce::ListBoxModel,
                         private juce::ChangeListener
{
public:
    ChainPanel (const juce::String& title, PluginDatabase& database, PluginChain& chain);
    ~ChainPanel() override;

    void setAudioConfig (double sampleRate, int blockSize);
    void refresh();

    void paint (juce::Graphics&) override;
    void resized() override;

    std::function<void()> onChainChanged;
    std::function<void (const juce::String&)> onStatusMessage;

private:
    void addEffect();
    void openEditor();
    void toggleBypass();
    void moveUp();
    void moveDown();
    void removeSelected();
    int getSelectedSlot();

    int getNumRows() override;
    void paintListBoxItem (int rowNumber, juce::Graphics&, int width, int height, bool rowIsSelected) override;
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
    void selectedRowsChanged (int lastRowSelected) override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;

    PluginDatabase& database;
    PluginChain& chain;
    juce::String titleText;
    double sampleRate = 44100.0;
    int blockSize = 512;

    juce::Rectangle<int> titleBounds;
    juce::Rectangle<int> columnHeaderBounds;
    juce::Rectangle<int> actionBounds;

    juce::Label heading;
    juce::Label hint;
    juce::ListBox listBox { "chain", this };
    juce::Label emptyHint;
    juce::TextButton addButton { "Add Effect" };
    juce::TextButton editButton { "Open Editor" };
    juce::TextButton bypassButton { "Bypass" };
    juce::TextButton upButton { "Up" };
    juce::TextButton downButton { "Down" };
    juce::TextButton removeButton { "Remove" };
    juce::Label latencyLabel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChainPanel)
};
