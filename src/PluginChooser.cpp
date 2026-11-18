#include "PluginChooser.h"
#include "PluginDatabase.h"
#include "Theme.h"

#include <algorithm>

PluginChooser::PluginChooser (PluginDatabase& databaseIn,
                              bool showInstruments,
                              bool showEffects,
                              const juce::String& headingIn)
    : database (databaseIn),
      allowInstruments (showInstruments),
      allowEffects (showEffects),
      headingText (headingIn.isNotEmpty() ? headingIn : "Plugins")
{
    setSize (760, 540);

    heading.setText (headingText, juce::dontSendNotification);
    heading.setFont (Theme::font (20.0f, true));
    heading.setColour (juce::Label::textColourId, Theme::text);
    addAndMakeVisible (heading);

    searchBox.setTextToShowWhenEmpty ("Search by name or vendor...", Theme::textDim);
    searchBox.onTextChange = [this] { refresh(); };
    addAndMakeVisible (searchBox);

    filterBox.addItem ("All plugins", 1);

    if (allowInstruments)
        filterBox.addItem ("Instruments", 2);

    if (allowEffects)
        filterBox.addItem ("Effects", 3);

    filterBox.addItem ("Favourites", 4);

    filterBox.setSelectedId (1, juce::dontSendNotification);
    filterBox.onChange = [this] { refresh(); };
    addAndMakeVisible (filterBox);

    listBox.setRowHeight (36);
    listBox.setColour (juce::ListBox::backgroundColourId, Theme::panel);
    listBox.setMultipleSelectionEnabled (false);
    addAndMakeVisible (listBox);

    statusLabel.setColour (juce::Label::textColourId, Theme::textMuted);
    statusLabel.setFont (Theme::font (12.0f));
    addAndMakeVisible (statusLabel);

    progressBar.setColour (juce::ProgressBar::backgroundColourId, Theme::panelRaised);
    progressBar.setColour (juce::ProgressBar::foregroundColourId, Theme::accentBright);
    addAndMakeVisible (progressBar);

    favouriteButton.onClick = [this]
    {
        const auto row = listBox.getSelectedRow();

        if (juce::isPositiveAndBelow (row, (int) filtered.size()))
        {
            database.toggleFavourite (filtered[(size_t) row]);
            refresh();
        }
    };
    addAndMakeVisible (favouriteButton);

    rescanButton.onClick = [this]
    {
        database.scanAsync();
        startTimerHz (8);
    };
    addAndMakeVisible (rescanButton);

    loadFileButton.onClick = [this]
    {
        juce::Component::SafePointer<PluginChooser> safe (this);

        auto chooser = std::make_shared<juce::FileChooser> ("Select a VST3 plugin",
                                                            juce::File::getSpecialLocation (juce::File::userHomeDirectory),
                                                            "*.vst3");

        chooser->launchAsync (juce::FileBrowserComponent::openMode
                                  | juce::FileBrowserComponent::canSelectFiles,
                              [safe, chooser] (const juce::FileChooser& fc)
                              {
                                  auto* self = safe.getComponent();

                                  if (self == nullptr)
                                      return;

                                  const auto file = fc.getResult();

                                  if (file == juce::File())
                                      return;

                                  self->statusLabel.setText ("Scanning " + file.getFileName() + "...",
                                                             juce::dontSendNotification);

                                  auto* owner = self;
                                  self->database.scanFileAsync (file, [owner] (std::vector<juce::PluginDescription> found)
                                  {
                                      owner->refresh();

                                      if (found.empty())
                                          owner->statusLabel.setText ("No VST3 plugin was found in that file.",
                                                                      juce::dontSendNotification);
                                  });
                              });
    };
    addAndMakeVisible (loadFileButton);

    cancelButton.onClick = [this] { closeDialog(); };
    addAndMakeVisible (cancelButton);

    okButton.onClick = [this] { chooseSelected(); };
    addAndMakeVisible (okButton);

    database.addChangeListener (this);
    refresh();

    if (database.isScanning())
        startTimerHz (8);
}

PluginChooser::~PluginChooser()
{
    stopTimer();
    database.removeChangeListener (this);
}

void PluginChooser::paint (juce::Graphics& g)
{
    g.fillAll (Theme::background);
}

void PluginChooser::resized()
{
    auto bounds = getLocalBounds().reduced (16);

    auto header = bounds.removeFromTop (30);
    heading.setBounds (header.removeFromLeft (220));
    favouriteButton.setBounds (header.removeFromRight (100).reduced (0, 2));

    bounds.removeFromTop (10);

    auto searchRow = bounds.removeFromTop (30);
    searchBox.setBounds (searchRow.removeFromLeft (searchRow.getWidth() - 190));
    searchRow.removeFromLeft (10);
    filterBox.setBounds (searchRow);

    bounds.removeFromTop (10);
    listBox.setBounds (bounds.removeFromTop (bounds.getHeight() - 100));

    bounds.removeFromTop (8);
    auto statusRow = bounds.removeFromTop (20);
    statusLabel.setBounds (statusRow.removeFromLeft (420));
    progressBar.setBounds (statusRow.reduced (6, 3));

    bounds.removeFromTop (10);
    auto buttonRow = bounds.removeFromTop (30);
    rescanButton.setBounds (buttonRow.removeFromLeft (100));
    buttonRow.removeFromLeft (8);
    loadFileButton.setBounds (buttonRow.removeFromLeft (120));
    okButton.setBounds (buttonRow.removeFromRight (100));
    buttonRow.removeFromRight (8);
    cancelButton.setBounds (buttonRow.removeFromRight (100));
}

int PluginChooser::getNumRows()
{
    return (int) filtered.size();
}

void PluginChooser::paintListBoxItem (int rowNumber,
                                      juce::Graphics& g,
                                      int width,
                                      int height,
                                      bool rowIsSelected)
{
    if (! juce::isPositiveAndBelow (rowNumber, (int) filtered.size()))
        return;

    const auto& plugin = filtered[(size_t) rowNumber];

    if (rowIsSelected)
        g.fillAll (Theme::accent.withAlpha (0.35f));
    else if (rowNumber % 2 == 1)
        g.fillAll (Theme::panelAlt.withAlpha (0.4f));

    auto bounds = juce::Rectangle<int> (0, 0, width, height).reduced (10, 3);

    g.setColour (Theme::text);
    g.setFont (Theme::font (14.0f, false, true));
    g.drawFittedText (plugin.name, bounds.removeFromTop (18), juce::Justification::centredLeft, 1);

    g.setColour (Theme::textMuted);
    g.setFont (Theme::font (11.0f));

    juce::String detail = plugin.manufacturerName.isNotEmpty() ? plugin.manufacturerName : "Unknown vendor";
    detail << "  " << Theme::middot() << "  " << plugin.pluginFormatName;

    if (plugin.isInstrument)
        detail << "  " << Theme::middot() << "  Instrument";

    g.drawFittedText (detail, bounds, juce::Justification::centredLeft, 1);

    if (database.isFavourite (plugin))
    {
        g.setColour (Theme::warning);
        g.setFont (Theme::font (16.0f, true));
        g.drawText (juce::String::fromUTF8 ("\xe2\x98\x85"),
                    juce::Rectangle<int> (width - 30, 0, 24, height),
                    juce::Justification::centred);
    }
}

void PluginChooser::listBoxItemClicked (int row, const juce::MouseEvent&)
{
    selectRow (row);
}

void PluginChooser::listBoxItemDoubleClicked (int row, const juce::MouseEvent&)
{
    selectRow (row);
    chooseSelected();
}

void PluginChooser::selectedRowsChanged (int)
{
    const auto row = listBox.getSelectedRow();
    const bool hasSelection = juce::isPositiveAndBelow (row, (int) filtered.size());
    okButton.setEnabled (hasSelection);

    if (hasSelection)
        favouriteButton.setButtonText (database.isFavourite (filtered[(size_t) row]) ? "Unfavourite"
                                                                                        : "Favourite");
}

void PluginChooser::selectRow (int row)
{
    if (juce::isPositiveAndBelow (row, (int) filtered.size()))
        listBox.selectRow (row);
}

void PluginChooser::chooseSelected()
{
    const auto row = listBox.getSelectedRow();

    if (! juce::isPositiveAndBelow (row, (int) filtered.size()))
        return;

    const auto plugin = filtered[(size_t) row];
    closeDialog();

    if (onChoose)
        onChoose (plugin);
}

void PluginChooser::closeDialog()
{
    if (auto* dialog = findParentComponentOfClass<juce::DialogWindow>())
        dialog->exitModalState (0);
}

void PluginChooser::refresh()
{
    const auto search = searchBox.getText().trim();
    const auto selectedId = filterBox.getSelectedId();

    std::vector<juce::PluginDescription> all;

    if (selectedId == 4)
        all = database.getFavourites();
    else
        all = database.getPlugins();

    filtered.clear();

    for (const auto& plugin : all)
    {
        if (selectedId == 2 && ! plugin.isInstrument)
            continue;

        if (selectedId == 3 && plugin.isInstrument)
            continue;

        if (! plugin.isInstrument && ! allowEffects)
            continue;

        if (plugin.isInstrument && ! allowInstruments)
            continue;

        if (search.isNotEmpty()
            && ! plugin.name.containsIgnoreCase (search)
            && ! plugin.manufacturerName.containsIgnoreCase (search))
            continue;

        filtered.push_back (plugin);
    }

    std::sort (filtered.begin(), filtered.end(),
               [] (const juce::PluginDescription& a, const juce::PluginDescription& b)
               {
                   return a.name.compareIgnoreCase (b.name) < 0;
               });

    listBox.updateContent();
    okButton.setEnabled (false);

    if (filtered.empty())
    {
        if (database.isScanning())
            statusLabel.setText ("Scanning...", juce::dontSendNotification);
        else if (database.getPlugins().empty())
            statusLabel.setText ("No plugins found yet. Click Rescan to scan the standard VST3 folders.",
                                 juce::dontSendNotification);
        else
            statusLabel.setText ("No plugins match the current filter.", juce::dontSendNotification);
    }
    else
    {
        statusLabel.setText (juce::String ((int) filtered.size()) + " plugin"
                                 + (filtered.size() == 1 ? "" : "s"),
                             juce::dontSendNotification);
    }
}

void PluginChooser::changeListenerCallback (juce::ChangeBroadcaster*)
{
    refresh();

    if (! database.isScanning())
    {
        stopTimer();
        scanProgress = 1.0;
        progressBar.repaint();
    }
}

void PluginChooser::timerCallback()
{
    scanProgress = database.getScanProgress();

    if (! database.isScanning())
    {
        stopTimer();
        refresh();
    }
    else
    {
        statusLabel.setText (database.getScanStatus(), juce::dontSendNotification);
    }
}

void PluginChooser::show (juce::Component* parent,
                          PluginDatabase& database,
                          bool showInstruments,
                          bool showEffects,
                          const juce::String& title,
                          std::function<void (const juce::PluginDescription&)> onChoose)
{
    auto* chooser = new PluginChooser (database, showInstruments, showEffects, title);
    chooser->onChoose = std::move (onChoose);

    juce::DialogWindow::LaunchOptions options;
    options.content.setOwned (chooser);
    options.dialogTitle = title;
    options.dialogBackgroundColour = Theme::background;
    options.componentToCentreAround = parent;
    options.escapeKeyTriggersCloseButton = true;
    options.useNativeTitleBar = true;
    options.resizable = true;
    options.useBottomRightCornerResizer = true;
    options.launchAsync();
}
