#include "SettingsDialog.h"
#include "AppSettings.h"
#include "AudioEngine.h"
#include "PluginDatabase.h"
#include "Theme.h"

SettingsDialog::SettingsDialog (AudioEngine& engineIn,
                                AppSettings& settingsIn,
                                PluginDatabase& databaseIn)
    : engine (engineIn),
      settings (settingsIn),
      database (databaseIn)
{
    setSize (820, 720);

    titleLabel.setText ("Settings", juce::dontSendNotification);
    titleLabel.setFont (Theme::font (24.0f, true));
    titleLabel.setColour (juce::Label::textColourId, Theme::text);
    addAndMakeVisible (titleLabel);

    audioHeading.setText ("Audio and MIDI", juce::dontSendNotification);
    audioHeading.setFont (Theme::font (15.0f, true));
    audioHeading.setColour (juce::Label::textColourId, Theme::accentBright);
    addAndMakeVisible (audioHeading);

    audioSelector = std::make_unique<juce::AudioDeviceSelectorComponent> (engine.getDeviceManager(),
                                                                         0, 0,
                                                                         1, 2,
                                                                         true,
                                                                         false,
                                                                         true,
                                                                         false);
    addAndMakeVisible (*audioSelector);

    foldersHeading.setText ("Plugin folders", juce::dontSendNotification);
    foldersHeading.setFont (Theme::font (15.0f, true));
    foldersHeading.setColour (juce::Label::textColourId, Theme::accentBright);
    addAndMakeVisible (foldersHeading);

    foldersHint.setText ("Scans standard VST3 locations plus these folders. Scanning runs in a separate process.",
                         juce::dontSendNotification);
    foldersHint.setFont (Theme::font (11.0f));
    foldersHint.setColour (juce::Label::textColourId, Theme::textMuted);
    addAndMakeVisible (foldersHint);

    folderList.setRowHeight (26);
    folderList.setColour (juce::ListBox::backgroundColourId, Theme::panel);
    addAndMakeVisible (folderList);

    addFolderButton.onClick = [this] { addFolder(); };
    addAndMakeVisible (addFolderButton);

    removeFolderButton.onClick = [this] { removeSelectedFolder(); };
    addAndMakeVisible (removeFolderButton);

    rescanButton.onClick = [this] { rescan(); };
    addAndMakeVisible (rescanButton);

    scanStatus.setFont (Theme::font (11.0f));
    scanStatus.setColour (juce::Label::textColourId, Theme::textMuted);
    addAndMakeVisible (scanStatus);

    closeButton.onClick = [this] { closeDialog(); };
    addAndMakeVisible (closeButton);

    refreshFolders();
    startTimerHz (4);
}

SettingsDialog::~SettingsDialog()
{
    stopTimer();
    settings.save();
}

void SettingsDialog::paint (juce::Graphics& g)
{
    g.fillAll (Theme::background);
}

void SettingsDialog::resized()
{
    auto bounds = getLocalBounds().reduced (16);

    titleLabel.setBounds (bounds.removeFromTop (34));
    bounds.removeFromTop (6);

    audioHeading.setBounds (bounds.removeFromTop (22));
    bounds.removeFromTop (4);

    if (audioSelector != nullptr)
        audioSelector->setBounds (bounds.removeFromTop (330));

    bounds.removeFromTop (10);

    foldersHeading.setBounds (bounds.removeFromTop (22));
    foldersHint.setBounds (bounds.removeFromTop (18));
    bounds.removeFromTop (4);

    auto bottomRow = bounds.removeFromBottom (28);
    closeButton.setBounds (bottomRow.removeFromRight (100));
    rescanButton.setBounds (bottomRow.removeFromRight (130));
    bottomRow.removeFromRight (10);
    scanStatus.setBounds (bottomRow.removeFromLeft (bottomRow.getWidth() - 10));

    bounds.removeFromBottom (6);

    auto folderButtons = bounds.removeFromBottom (28);
    addFolderButton.setBounds (folderButtons.removeFromLeft (110));
    folderButtons.removeFromLeft (6);
    removeFolderButton.setBounds (folderButtons.removeFromLeft (90));

    bounds.removeFromBottom (6);

    folderList.setBounds (bounds);
}

int SettingsDialog::getNumRows()
{
    return folders.size();
}

void SettingsDialog::paintListBoxItem (int rowNumber,
                                       juce::Graphics& g,
                                       int width,
                                       int height,
                                       bool rowIsSelected)
{
    if (! juce::isPositiveAndBelow (rowNumber, folders.size()))
        return;

    if (rowIsSelected)
        g.fillAll (Theme::accent.withAlpha (0.30f));

    g.setColour (Theme::text);
    g.setFont (Theme::font (12.5f));
    g.drawFittedText (folders[rowNumber],
                      juce::Rectangle<int> (0, 0, width, height).reduced (8, 0),
                      juce::Justification::centredLeft,
                      1);
}

void SettingsDialog::refreshFolders()
{
    folders = settings.getPluginFolders();
    folderList.updateContent();
    removeFolderButton.setEnabled (folders.size() > 0);
}

void SettingsDialog::addFolder()
{
    auto chooser = std::make_shared<juce::FileChooser> (
        "Add plugin folder",
        juce::File::getSpecialLocation (juce::File::userHomeDirectory),
        "*");

    juce::Component::SafePointer<SettingsDialog> safe (this);

    chooser->launchAsync (juce::FileBrowserComponent::openMode
                              | juce::FileBrowserComponent::canSelectDirectories,
                          [safe, chooser] (const juce::FileChooser& fc)
                          {
                              auto* self = safe.getComponent();

                              if (self == nullptr)
                                  return;

                              const auto folder = fc.getResult();

                              if (! folder.isDirectory())
                                  return;

                              if (! self->folders.contains (folder.getFullPathName()))
                                  self->folders.add (folder.getFullPathName());

                              self->settings.setPluginFolders (self->folders);
                              self->settings.save();
                              self->refreshFolders();
                          });
}

void SettingsDialog::removeSelectedFolder()
{
    const auto row = folderList.getSelectedRow();

    if (juce::isPositiveAndBelow (row, folders.size()))
    {
        folders.remove (row);
        settings.setPluginFolders (folders);
        settings.save();
        refreshFolders();
    }
}

void SettingsDialog::rescan()
{
    database.scanAsync();
    scanStatus.setText ("Scanning...", juce::dontSendNotification);
}

void SettingsDialog::timerCallback()
{
    if (database.isScanning())
        scanStatus.setText (database.getScanStatus(), juce::dontSendNotification);
    else if (scanStatus.getText() == "Scanning...")
        scanStatus.setText ("Scan finished.", juce::dontSendNotification);
}

void SettingsDialog::closeDialog()
{
    if (auto* dialog = findParentComponentOfClass<juce::DialogWindow>())
        dialog->exitModalState (0);
}

void SettingsDialog::show (juce::Component* parent,
                           AudioEngine& engine,
                           AppSettings& settings,
                           PluginDatabase& database)
{
    juce::DialogWindow::LaunchOptions options;
    options.content.setOwned (new SettingsDialog (engine, settings, database));
    options.dialogTitle = "VST Runner Settings";
    options.dialogBackgroundColour = Theme::background;
    options.componentToCentreAround = parent;
    options.escapeKeyTriggersCloseButton = true;
    options.useNativeTitleBar = true;
    options.resizable = true;
    options.useBottomRightCornerResizer = true;
    options.launchAsync();
}
