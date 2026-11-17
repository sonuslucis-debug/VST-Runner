#include "ChainPanel.h"
#include "PluginChooser.h"
#include "PluginDatabase.h"
#include "PluginSlot.h"
#include "Theme.h"

ChainPanel::ChainPanel (const juce::String& title, PluginDatabase& databaseIn, PluginChain& chainIn)
    : database (databaseIn),
      chain (chainIn),
      titleText (title)
{
    heading.setText (titleText, juce::dontSendNotification);
    heading.setFont (Theme::font (15.0f, true));
    heading.setColour (juce::Label::textColourId, Theme::text);
    addAndMakeVisible (heading);

    hint.setText ("Signal flows from top to bottom", juce::dontSendNotification);
    hint.setFont (Theme::font (11.0f));
    hint.setColour (juce::Label::textColourId, Theme::textDim);
    hint.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (hint);

    listBox.setRowHeight (34);
    listBox.setColour (juce::ListBox::backgroundColourId, Theme::panel);
    addAndMakeVisible (listBox);

    emptyHint.setText ("No effects yet. Click Add Effect to build the chain.", juce::dontSendNotification);
    emptyHint.setFont (Theme::font (12.0f));
    emptyHint.setColour (juce::Label::textColourId, Theme::textDim);
    emptyHint.setJustificationType (juce::Justification::centred);
    emptyHint.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (emptyHint);

    addButton.onClick = [this] { addEffect(); };
    editButton.onClick = [this] { openEditor(); };
    bypassButton.onClick = [this] { toggleBypass(); };
    upButton.onClick = [this] { moveUp(); };
    downButton.onClick = [this] { moveDown(); };
    removeButton.onClick = [this] { removeSelected(); };

    for (auto* button : { &addButton, &editButton, &bypassButton, &upButton, &downButton, &removeButton })
        addAndMakeVisible (*button);

    latencyLabel.setFont (Theme::font (11.0f));
    latencyLabel.setColour (juce::Label::textColourId, Theme::textDim);
    latencyLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (latencyLabel);

    database.addChangeListener (this);
    refresh();
}

ChainPanel::~ChainPanel()
{
    database.removeChangeListener (this);
}

void ChainPanel::setAudioConfig (double newSampleRate, int newBlockSize)
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 44100.0;
    blockSize = newBlockSize > 0 ? newBlockSize : 512;
}

void ChainPanel::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat().reduced (0.5f);

    g.setColour (Theme::panel);
    g.fillRoundedRectangle (bounds, 6.0f);
    g.setColour (Theme::border);
    g.drawRoundedRectangle (bounds, 6.0f, 1.0f);
}

void ChainPanel::resized()
{
    auto bounds = getLocalBounds().reduced (10);

    auto header = bounds.removeFromTop (20);
    heading.setBounds (header.removeFromLeft (180));
    hint.setBounds (header.removeFromLeft (200));

    bounds.removeFromTop (8);

    auto buttons = bounds.removeFromBottom (28);
    addButton.setBounds (buttons.removeFromLeft (100));
    buttons.removeFromLeft (6);
    editButton.setBounds (buttons.removeFromLeft (105));
    buttons.removeFromLeft (6);
    bypassButton.setBounds (buttons.removeFromLeft (80));
    buttons.removeFromLeft (12);
    upButton.setBounds (buttons.removeFromLeft (56));
    buttons.removeFromLeft (4);
    downButton.setBounds (buttons.removeFromLeft (64));
    buttons.removeFromLeft (4);
    removeButton.setBounds (buttons.removeFromLeft (78));
    latencyLabel.setBounds (buttons.removeFromRight (170));

    bounds.removeFromBottom (8);
    listBox.setBounds (bounds);
    emptyHint.setBounds (bounds);
}

int ChainPanel::getNumRows()
{
    return chain.size();
}

void ChainPanel::paintListBoxItem (int rowNumber,
                                   juce::Graphics& g,
                                   int width,
                                   int height,
                                   bool rowIsSelected)
{
    auto* slot = chain.get (rowNumber);

    if (slot == nullptr)
        return;

    if (rowIsSelected)
        g.fillAll (Theme::accent.withAlpha (0.30f));
    else if (rowNumber % 2 == 1)
        g.fillAll (Theme::panelAlt.withAlpha (0.35f));

    auto bounds = juce::Rectangle<int> (0, 0, width, height).reduced (10, 2);

    g.setColour (Theme::textDim);
    g.setFont (Theme::font (11.0f, true));
    g.drawText (juce::String (rowNumber + 1),
                bounds.removeFromLeft (20),
                juce::Justification::centredLeft);

    auto nameArea = bounds.removeFromLeft (juce::jmax (80, bounds.getWidth() - 170));

    g.setColour (slot->isBypassed() ? Theme::textDim : Theme::text);
    g.setFont (Theme::font (13.5f, false, true));
    g.drawFittedText (slot->getName(), nameArea.removeFromTop (18), juce::Justification::centredLeft, 1);

    g.setColour (Theme::textMuted);
    g.setFont (Theme::font (10.5f));
    g.drawFittedText (slot->getVendor(), nameArea, juce::Justification::centredLeft, 1);

    g.setFont (Theme::font (10.5f, false, true));
    g.setColour (slot->isBypassed() ? Theme::warning : Theme::success);
    g.drawFittedText (slot->isBypassed() ? "BYPASSED" : "ACTIVE",
                      bounds.removeFromRight (90),
                      juce::Justification::centredRight,
                      1);
}

void ChainPanel::listBoxItemDoubleClicked (int row, const juce::MouseEvent&)
{
    listBox.selectRow (row);
    openEditor();
}

void ChainPanel::selectedRowsChanged (int)
{
    const bool hasSelection = getSelectedSlot() >= 0;
    editButton.setEnabled (hasSelection);
    bypassButton.setEnabled (hasSelection);
    removeButton.setEnabled (hasSelection);
    upButton.setEnabled (hasSelection);
    downButton.setEnabled (hasSelection);

    if (auto* slot = chain.get (listBox.getSelectedRow()))
        bypassButton.setButtonText (slot->isBypassed() ? "Enable" : "Bypass");
}

int ChainPanel::getSelectedSlot()
{
    const auto row = listBox.getSelectedRow();
    return juce::isPositiveAndBelow (row, chain.size()) ? row : -1;
}

void ChainPanel::addEffect()
{
    PluginChooser::show (this, database, false, true, "Add Effect",
                         [this] (const juce::PluginDescription& description)
                         {
                             auto slot = std::make_unique<PluginSlot> (database, description, false);
                             juce::String error;

                             if (! slot->load (sampleRate, blockSize, error))
                             {
                                 juce::AlertWindow::showMessageBoxAsync (
                                     juce::MessageBoxIconType::WarningIcon,
                                     "Could not load plugin",
                                     description.name + "\n\n" + error);
                                 return;
                             }

                             chain.add (std::move (slot));
                             refresh();

                             if (onStatusMessage)
                                 onStatusMessage ("Added " + description.name);

                             if (onChainChanged)
                                 onChainChanged();
                         });
}

void ChainPanel::openEditor()
{
    if (auto* slot = chain.get (getSelectedSlot()))
        slot->showEditor();
}

void ChainPanel::toggleBypass()
{
    if (auto* slot = chain.get (getSelectedSlot()))
    {
        slot->setBypassed (! slot->isBypassed());
        refresh();

        if (onChainChanged)
            onChainChanged();
    }
}

void ChainPanel::moveUp()
{
    const auto index = getSelectedSlot();

    if (index > 0)
    {
        chain.move (index, index - 1);
        refresh();
        listBox.selectRow (index - 1);

        if (onChainChanged)
            onChainChanged();
    }
}

void ChainPanel::moveDown()
{
    const auto index = getSelectedSlot();

    if (index >= 0 && index < chain.size() - 1)
    {
        chain.move (index, index + 1);
        refresh();
        listBox.selectRow (index + 1);

        if (onChainChanged)
            onChainChanged();
    }
}

void ChainPanel::removeSelected()
{
    const auto index = getSelectedSlot();

    if (index >= 0)
    {
        chain.remove (index);
        refresh();

        if (onChainChanged)
            onChainChanged();
    }
}

void ChainPanel::refresh()
{
    listBox.updateContent();
    selectedRowsChanged (listBox.getSelectedRow());

    emptyHint.setVisible (chain.size() == 0);

    int latency = 0;

    for (auto* slot : chain.getSlots())
        latency += slot->getLatencySamples();

    latencyLabel.setText (latency > 0 ? "Chain latency: " + juce::String (latency) + " samples"
                                      : "Chain latency: 0 samples",
                          juce::dontSendNotification);

    repaint();
}

void ChainPanel::changeListenerCallback (juce::ChangeBroadcaster*)
{
    refresh();
}
