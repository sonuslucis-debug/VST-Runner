#include "MainComponent.h"
#include "AppSettings.h"
#include "AudioEngine.h"
#include "PlayMode.h"
#include "PluginDatabase.h"
#include "ProcessMode.h"
#include "SettingsDialog.h"
#include "Theme.h"

#include <BinaryData.h>

namespace
{
    constexpr int headerHeight = 66;
    constexpr int footerHeight = 28;
    constexpr double messageLifetimeMs = 9000.0;
}

//==============================================================================
MainComponent::MainComponent (AppSettings& settingsIn)
    : settings (settingsIn)
{
    setOpaque (true);

    logo = juce::ImageCache::getFromMemory (BinaryData::VST_Runner_Icon_png,
                                           BinaryData::VST_Runner_Icon_pngSize);

    engine = std::make_unique<AudioEngine> (settings);
    database = std::make_unique<PluginDatabase> (settings);

    engine->initialise();

    playMode = std::make_unique<PlayMode> (*database, *engine);
    processMode = std::make_unique<ProcessMode> (*database, *engine);

    addAndMakeVisible (*playMode);
    addAndMakeVisible (*processMode);

    playMode->onStatusMessage = [this] (const juce::String& message) { updateStatus (message); };
    processMode->onStatusMessage = [this] (const juce::String& message) { updateStatus (message); };

    processMode->setVisible (false);

    appTitle.setText ("VST Runner", juce::dontSendNotification);
    appTitle.setFont (Theme::font (22.0f, true));
    appTitle.setColour (juce::Label::textColourId, Theme::text);
    appTitle.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (appTitle);

    appSubtitle.setText ("VST3 standalone host", juce::dontSendNotification);
    appSubtitle.setFont (Theme::font (11.0f));
    appSubtitle.setColour (juce::Label::textColourId, Theme::textMuted);
    appSubtitle.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (appSubtitle);

    playButton.setClickingTogglesState (false);
    playButton.onClick = [this] { setMode (0); };
    addAndMakeVisible (playButton);

    processButton.setClickingTogglesState (false);
    processButton.onClick = [this] { setMode (1); };
    addAndMakeVisible (processButton);

    settingsButton.onClick = [this] { showSettings(); };
    addAndMakeVisible (settingsButton);

    aboutButton.onClick = [this] { showAbout(); };
    addAndMakeVisible (aboutButton);

    statusLabel.setFont (Theme::font (11.0f));
    statusLabel.setColour (juce::Label::textColourId, Theme::textMuted);
    statusLabel.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (statusLabel);

    deviceLabel.setFont (Theme::font (11.0f));
    deviceLabel.setColour (juce::Label::textColourId, Theme::textDim);
    deviceLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (deviceLabel);

    engine->addChangeListener (this);
    database->addChangeListener (this);

    setMode (settings.getInt ("lastMode", 0) == 1 ? 1 : 0);
    updateStatus ("Ready.");
    startTimerHz (4);

    if (database->getPlugins().empty() && ! database->isScanning())
    {
        database->scanAsync();
        updateStatus ("Scanning for VST3 plugins...");
    }
}

MainComponent::~MainComponent()
{
    stopTimer();

    settings.setInt ("lastMode", currentMode);

    engine->removeChangeListener (this);
    database->removeChangeListener (this);

    playMode.reset();
    processMode.reset();
    database.reset();
    engine.reset();

    // Save last so device state written by AudioEngine::shutdown() is included.
    settings.save();
}

//==============================================================================
void MainComponent::paint (juce::Graphics& g)
{
    g.fillAll (Theme::background);

    auto bounds = getLocalBounds();

    auto header = bounds.removeFromTop (headerHeight).toFloat();
    juce::ColourGradient headerGradient (Theme::panelRaised, 0.0f, 0.0f,
                                         Theme::navy, (float) getWidth(), 0.0f, false);
    g.setGradientFill (headerGradient);
    g.fillRect (header);

    g.setColour (Theme::border);
    g.fillRect (0.0f, header.getBottom() - 1.0f, (float) getWidth(), 1.0f);

    auto footer = bounds.removeFromBottom (footerHeight).toFloat();
    g.setColour (Theme::panel.withAlpha (0.75f));
    g.fillRect (footer);

    g.setColour (Theme::border.withAlpha (0.7f));
    g.fillRect (footer.getX(), footer.getY(), footer.getWidth(), 1.0f);

    if (logo.isValid())
    {
        g.drawImageWithin (logo,
                           logoBounds.getX(), logoBounds.getY(),
                           logoBounds.getWidth(), logoBounds.getHeight(),
                           juce::RectanglePlacement::centred);
    }
    else
    {
        g.setColour (Theme::accent);
        g.fillRoundedRectangle (logoBounds.toFloat().reduced (4.0f), 6.0f);
    }
}

void MainComponent::resized()
{
    auto bounds = getLocalBounds();

    auto header = bounds.removeFromTop (headerHeight);
    logoBounds = header.removeFromLeft (headerHeight).reduced (9, 8);

    auto titleArea = header.removeFromLeft (180).reduced (0, 10);
    appTitle.setBounds (titleArea.removeFromTop (26));
    appSubtitle.setBounds (titleArea.removeFromTop (16));

    auto buttonArea = header.reduced (0, 18);
    playButton.setBounds (buttonArea.removeFromLeft (76));
    buttonArea.removeFromLeft (6);
    processButton.setBounds (buttonArea.removeFromLeft (86));

    auto rightArea = header.reduced (10, 18);
    aboutButton.setBounds (rightArea.removeFromRight (66));
    rightArea.removeFromRight (6);
    settingsButton.setBounds (rightArea.removeFromRight (88));

    auto footer = bounds.removeFromBottom (footerHeight).reduced (10, 0);
    deviceLabel.setBounds (footer.removeFromRight (juce::jmin (460, footer.getWidth() / 2)));

    if (playMode != nullptr)
        playMode->setBounds (bounds);

    if (processMode != nullptr)
        processMode->setBounds (bounds);

    statusLabel.setBounds (footer);
}

//==============================================================================
void MainComponent::setMode (int mode)
{
    mode = mode == 1 ? 1 : 0;

    if (mode == currentMode && playMode != nullptr && processMode != nullptr)
    {
        playButton.setToggleState (currentMode == 0, juce::dontSendNotification);
        processButton.setToggleState (currentMode == 1, juce::dontSendNotification);
        return;
    }

    currentMode = mode;

    if (currentMode == 0)
    {
        engine->stopPreview();
        processMode->setVisible (false);
        playMode->setVisible (true);
        playMode->activate();
        updateStatus ("Play mode: load an instrument and play.");
    }
    else
    {
        playMode->deactivate();
        playMode->setVisible (false);
        processMode->setVisible (true);
        processMode->updateAudioConfig();
        engine->stopPreview();
        engine->setPreviewMode();
        updateStatus ("Process mode: drop an audio file or load one.");
    }

    playButton.setToggleState (currentMode == 0, juce::dontSendNotification);
    processButton.setToggleState (currentMode == 1, juce::dontSendNotification);

    resized();
    repaint();
}

//==============================================================================
void MainComponent::showSettings()
{
    SettingsDialog::show (this, *engine, settings, *database);
}

void MainComponent::showAbout()
{
    juce::String text;
    text << "VST Runner 0.1.0\n\n"
         << "A lightweight standalone VST3 host for Windows.\n\n"
         << "Play mode loads a single instrument with a serial effect chain and "
         << "on-screen keyboard. Process mode runs audio files through the effect "
         << "chain and renders WAV files.\n\n"
         << "Audio: ASIO and WASAPI. Plugins: 64-bit VST3 only.\n\n"
         << "Built with JUCE.";

    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon,
                                            "About VST Runner",
                                            text,
                                            "Close");
}

//==============================================================================
void MainComponent::updateStatus (const juce::String& message)
{
    statusMessage = message;
    statusMessageTime = juce::Time::getMillisecondCounterHiRes();

    if (statusLabel.getText() != message)
        statusLabel.setText (message, juce::dontSendNotification);
}

void MainComponent::changeListenerCallback (juce::ChangeBroadcaster*)
{
    deviceLabel.setText (engine->getDeviceDescription(), juce::dontSendNotification);

    if (database->isScanning())
    {
        updateStatus (database->getScanStatus());
    }
    else if (database->getPlugins().empty())
    {
        updateStatus ("No VST3 plugins found. Add folders in Settings and rescan.");
    }
}

void MainComponent::timerCallback()
{
    deviceLabel.setText (engine->getDeviceDescription(), juce::dontSendNotification);

    if (database->isScanning())
    {
        updateStatus (database->getScanStatus());
        return;
    }

    if (statusMessage.isNotEmpty()
        && juce::Time::getMillisecondCounterHiRes() - statusMessageTime > messageLifetimeMs)
    {
        statusMessage.clear();
        statusLabel.setText ("Ready.", juce::dontSendNotification);
    }
}
