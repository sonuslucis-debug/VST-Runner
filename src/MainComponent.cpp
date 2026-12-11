#include "MainComponent.h"
#include "AppSettings.h"
#include "AudioEngine.h"
#include "PlayMode.h"
#include "PluginDatabase.h"
#include "ProcessMode.h"
#include "SettingsDialog.h"
#include "Theme.h"

#include <cmath>

namespace
{
    constexpr int headerHeight = 58;
    constexpr int footerHeight = 26;
    constexpr double messageLifetimeMs = 9000.0;
}

//==============================================================================
MainComponent::MainComponent (AppSettings& settingsIn)
    : settings (settingsIn)
{
    setOpaque (true);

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

    playButton.setButtonText ("PLAY");
    playButton.setClickingTogglesState (false);
    playButton.onClick = [this] { setMode (0); };
    Theme::setButtonStyle (playButton, Theme::ButtonStyle::headerTab);
    addAndMakeVisible (playButton);

    processButton.setButtonText ("PROCESS");
    processButton.setClickingTogglesState (false);
    processButton.onClick = [this] { setMode (1); };
    Theme::setButtonStyle (processButton, Theme::ButtonStyle::headerTab);
    addAndMakeVisible (processButton);

    settingsButton.setButtonText ("SETTINGS");
    settingsButton.onClick = [this] { showSettings(); };
    Theme::setButtonStyle (settingsButton, Theme::ButtonStyle::header);
    addAndMakeVisible (settingsButton);

    aboutButton.setButtonText ("ABOUT");
    aboutButton.onClick = [this] { showAbout(); };
    Theme::setButtonStyle (aboutButton, Theme::ButtonStyle::header);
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

    auto header = getLocalBounds().removeFromTop (headerHeight);

    g.setColour (Theme::headerBand);
    g.fillRect (header);

    g.setColour (Theme::border);
    g.fillRect (header.getX(), header.getBottom() - 1, header.getWidth(), 1);

    const auto nameArea = juce::Rectangle<int> (18, header.getY() + 7, 320, 26);
    const auto wordFont = Theme::font (20.0f, true);
    const juce::String word ("VST RUNNER");
    const juce::String suffix ("[VST3]");

    g.setFont (wordFont);
    g.setColour (juce::Colours::white);
    g.drawText (word, nameArea, juce::Justification::centredLeft, false);

    const auto wordWidth = juce::GlyphArrangement::getStringWidth (wordFont, word);

    g.setFont (Theme::font (13.0f, true));
    g.setColour (Theme::accentBright);
    g.drawText (suffix,
                nameArea.withX (nameArea.getX() + (int) std::ceil (wordWidth) + 3)
                        .withY (nameArea.getY() + 3)
                        .withHeight (24),
                juce::Justification::centredLeft,
                false);

    g.setFont (Theme::font (10.5f));
    g.setColour (Theme::headerInkDim);
    g.drawText ("by Sonus Lucis",
                juce::Rectangle<int> (19, header.getY() + 31, 240, 14),
                juce::Justification::centredLeft,
                false);

    auto footer = getLocalBounds().removeFromBottom (footerHeight);
    g.setColour (Theme::panel);
    g.fillRect (footer);
    g.setColour (Theme::border);
    g.fillRect (footer.getX(), footer.getY(), footer.getWidth(), 1);
}

void MainComponent::resized()
{
    auto bounds = getLocalBounds();

    auto header = bounds.removeFromTop (headerHeight);
    auto headerButtons = header.reduced (14, 15);

    aboutButton.setBounds (headerButtons.removeFromRight (72));
    headerButtons.removeFromRight (6);
    settingsButton.setBounds (headerButtons.removeFromRight (92));
    headerButtons.removeFromRight (18);
    processButton.setBounds (headerButtons.removeFromRight (102));
    headerButtons.removeFromRight (2);
    playButton.setBounds (headerButtons.removeFromRight (76));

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
    text << "VST Runner 0.1.1\n\n"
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
