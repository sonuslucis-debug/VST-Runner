#include "ChainPanel.h"
#include "PluginChooser.h"
#include "PluginDatabase.h"
#include "PluginSlot.h"
#include "Theme.h"

namespace
{
    struct ChainColumns
    {
        juce::Rectangle<int> number, name, vendor, latency, status;
    };

    ChainColumns getChainColumns (juce::Rectangle<int> bounds)
    {
        auto area = bounds.reduced (12, 0);

        ChainColumns columns;
        columns.number = area.removeFromLeft (32);
        columns.status = area.removeFromRight (96);
        columns.latency = area.removeFromRight (92);
        columns.vendor = area.removeFromRight (200);
        columns.name = area;

        return columns;
    }
}

ChainPanel::ChainPanel (const juce::String& title, PluginDatabase& databaseIn, PluginChain& chainIn)
    : database (databaseIn),
      chain (chainIn),
      titleText (title)
{
    heading.setText (titleText.toUpperCase(), juce::dontSendNotification);
    heading.setFont (Theme::font (10.5f, true));
    heading.setColour (juce::Label::textColourId, Theme::headerInk);
    addAndMakeVisible (heading);

    hint.setText ("SIGNAL FLOWS TOP TO BOTTOM", juce::dontSendNotification);
    hint.setFont (Theme::font (10.5f));
    hint.setColour (juce::Label::textColourId, Theme::headerInkDim);
    hint.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (hint);

    listBox.setRowHeight (32);
    listBox.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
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
    Theme::drawPanel (g, getLocalBounds().toFloat());
    Theme::drawTableHeader (g, titleBounds);

    g.setColour (Theme::panelRaised);
    g.fillRect (columnHeaderBounds);

    g.setColour (Theme::border.withAlpha (0.8f));
    g.fillRect (columnHeaderBounds.getX(), columnHeaderBounds.getBottom() - 1,
                columnHeaderBounds.getWidth(), 1);

    auto columns = getChainColumns (columnHeaderBounds);

    g.setFont (Theme::font (10.5f, true));
    g.setColour (Theme::headerInk);

    g.drawText ("#", columns.number, juce::Justification::centredLeft, false);
    g.drawText ("EFFECT", columns.name, juce::Justification::centredLeft, false);
    g.drawText ("VENDOR", columns.vendor, juce::Justification::centredLeft, false);
    g.drawText ("LATENCY", columns.latency, juce::Justification::centredRight, false);
    g.drawText ("STATUS", columns.status, juce::Justification::centredRight, false);

    g.setColour (Theme::border.withAlpha (0.7f));
    g.fillRect (actionBounds.getX() + 10, actionBounds.getY(),
                juce::jmax (0, actionBounds.getWidth() - 20), 1);
}

void ChainPanel::resized()
{
    auto bounds = getLocalBounds();
    bounds.reduce (1, 1);

    titleBounds = bounds.removeFromTop (24);

    auto titleRow = titleBounds.reduced (12, 0);
    heading.setBounds (titleRow.removeFromLeft (260));
    hint.setBounds (titleRow.removeFromRight (280));

    columnHeaderBounds = bounds.removeFromTop (20);

    actionBounds = bounds.removeFromBottom (34);

    auto buttons = actionBounds.reduced (10, 3);
    addButton.setBounds (buttons.removeFromLeft (104));
    buttons.removeFromLeft (6);
    editButton.setBounds (buttons.removeFromLeft (108));
    buttons.removeFromLeft (6);
    bypassButton.setBounds (buttons.removeFromLeft (84));
    buttons.removeFromLeft (14);
    upButton.setBounds (buttons.removeFromLeft (52));
    buttons.removeFromLeft (4);
    downButton.setBounds (buttons.removeFromLeft (58));
    buttons.removeFromLeft (4);
    removeButton.setBounds (buttons.removeFromLeft (76));
    latencyLabel.setBounds (buttons.removeFromRight (210));

    listBox.setBounds (bounds);
    emptyHint.setBounds (bounds.reduced (0, 10));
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

    auto rowBounds = juce::Rectangle<int> (0, 0, width, height);

    if (rowIsSelected)
    {
        g.setColour (Theme::accent.withAlpha (0.28f));
        g.fillRect (rowBounds);
    }
    else if (rowNumber % 2 == 1)
    {
        g.setColour (Theme::rowAlt);
        g.fillRect (rowBounds);
    }

    g.setColour (Theme::border.withAlpha (0.30f));
    g.fillRect (rowBounds.getX(), rowBounds.getBottom() - 1, rowBounds.getWidth(), 1);

    auto columns = getChainColumns (rowBounds);

    g.setColour (Theme::textDim);
    g.setFont (Theme::font (10.5f, true));
    g.drawText (juce::String (rowNumber + 1),
                columns.number,
                juce::Justification::centredLeft,
                false);

    g.setColour (slot->isBypassed() ? Theme::textDim : Theme::text);
    g.setFont (Theme::font (13.0f, false, true));
    g.drawFittedText (slot->getName(), columns.name, juce::Justification::centredLeft, 1);

    g.setColour (Theme::textMuted);
    g.setFont (Theme::font (11.0f));
    g.drawFittedText (slot->getVendor(), columns.vendor, juce::Justification::centredLeft, 1);

    g.setColour (Theme::textMuted);
    g.setFont (Theme::font (10.5f));
    g.drawText (juce::String (slot->getLatencySamples()),
                columns.latency,
                juce::Justification::centredRight,
                false);

    const auto statusColour = slot->isBypassed() ? Theme::warning : Theme::success;

    g.setColour (statusColour);
    g.fillEllipse ((float) columns.status.getX(), (float) (columns.status.getCentreY() - 2),
                   4.0f, 4.0f);

    g.setFont (Theme::font (9.5f, true));
    g.drawText (slot->isBypassed() ? "BYPASSED" : "ACTIVE",
                columns.status.withTrimmedLeft (10),
                juce::Justification::centredRight,
                false);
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
