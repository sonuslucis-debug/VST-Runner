#include "PlayMode.h"
#include "AudioEngine.h"
#include "ChainPanel.h"
#include "PluginChooser.h"
#include "PluginDatabase.h"
#include "Theme.h"

PlayMode::PlayMode (PluginDatabase& databaseIn, AudioEngine& engineIn)
    : database (databaseIn),
      engine (engineIn)
{
    engine.setPlayChain (&instrumentChain);
    engine.setEffectChain (&effectsChain);

    instrumentName.setText ("No instrument loaded", juce::dontSendNotification);
    instrumentName.setFont (Theme::font (18.0f, true));
    instrumentName.setColour (juce::Label::textColourId, Theme::text);
    instrumentName.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (instrumentName);

    instrumentDetail.setText ("Load a VST3 instrument to start playing.", juce::dontSendNotification);
    instrumentDetail.setFont (Theme::font (11.5f));
    instrumentDetail.setColour (juce::Label::textColourId, Theme::textMuted);
    instrumentDetail.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (instrumentDetail);

    loadInstrumentButton.onClick = [this] { loadInstrument(); };
    Theme::setButtonStyle (loadInstrumentButton, Theme::ButtonStyle::primary);
    addAndMakeVisible (loadInstrumentButton);

    instrumentEditorButton.onClick = [this] { showInstrumentEditor(); };
    addAndMakeVisible (instrumentEditorButton);

    instrumentRemoveButton.onClick = [this] { removeInstrument(); };
    addAndMakeVisible (instrumentRemoveButton);

    chainPanel = std::make_unique<ChainPanel> ("Effect Chain", database, effectsChain);
    chainPanel->onStatusMessage = [this] (const juce::String& message)
    {
        if (onStatusMessage)
            onStatusMessage (message);
    };
    addAndMakeVisible (*chainPanel);

    masterSlider.setRange (0.0, 1.5, 0.001);
    masterSlider.setValue (1.0, juce::dontSendNotification);
    masterSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 58, 22);
    masterSlider.setTextValueSuffix (" x");
    masterSlider.onValueChange = [this]
    {
        engine.setMasterGain ((float) masterSlider.getValue());
    };
    addAndMakeVisible (masterSlider);

    masterLabel.setText ("MASTER", juce::dontSendNotification);
    masterLabel.setFont (Theme::font (10.5f, true));
    masterLabel.setColour (juce::Label::textColourId, Theme::textMuted);
    masterLabel.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (masterLabel);

    muteButton.setToggleState (false, juce::dontSendNotification);
    muteButton.onClick = [this]
    {
        engine.setMuted (muteButton.getToggleState());
    };
    addAndMakeVisible (muteButton);

    Theme::setButtonStyle (panicButton, Theme::ButtonStyle::danger);
    panicButton.onClick = [this]
    {
        engine.panic();

        if (onStatusMessage)
            onStatusMessage ("MIDI panic sent.");
    };
    addAndMakeVisible (panicButton);

    saveSessionButton.onClick = [this] { saveSession(); };
    addAndMakeVisible (saveSessionButton);

    loadSessionButton.onClick = [this] { loadSession(); };
    addAndMakeVisible (loadSessionButton);

    keyboard = std::make_unique<juce::MidiKeyboardComponent> (engine.getKeyboardState(),
                                                              juce::MidiKeyboardComponent::horizontalKeyboard);
    keyboard->setKeyWidth (22.0f);
    keyboard->setOctaveForMiddleC (4);
    keyboard->setLowestVisibleKey (36);
    keyboard->setColour (juce::MidiKeyboardComponent::whiteNoteColourId, juce::Colour (0xffdfe7ee));
    keyboard->setColour (juce::MidiKeyboardComponent::blackNoteColourId, juce::Colour (0xff101a24));
    keyboard->setColour (juce::MidiKeyboardComponent::keySeparatorLineColourId, juce::Colour (0xff1d3346));
    keyboard->setColour (juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, Theme::accent.withAlpha (0.25f));
    keyboard->setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, Theme::accent.withAlpha (0.65f));
    keyboard->setColour (juce::MidiKeyboardComponent::textLabelColourId, Theme::textDim);
    addAndMakeVisible (*keyboard);

    updateAudioConfig();
    updateInstrumentDisplay();
}

PlayMode::~PlayMode()
{
    engine.panic();
    engine.setPlayChain (nullptr);
    engine.setEffectChain (nullptr);
    instrumentChain.clear();
    effectsChain.clear();
}

void PlayMode::updateAudioConfig()
{
    if (chainPanel != nullptr)
        chainPanel->setAudioConfig (engine.getSampleRate(), engine.getBlockSize());
}

void PlayMode::activate()
{
    engine.panic();
    engine.setPlayChain (&instrumentChain);
    engine.setEffectChain (&effectsChain);
    engine.setPlayMode();
}

void PlayMode::deactivate()
{
    engine.panic();
    engine.setPlayChain (nullptr);
    engine.setEffectChain (nullptr);
}

void PlayMode::paint (juce::Graphics& g)
{
    g.fillAll (Theme::background);

    Theme::drawPanel (g, instrumentBounds.toFloat());
    Theme::drawTableHeader (g, instrumentHeaderBounds);

    auto instrumentStrip = instrumentHeaderBounds.reduced (12, 0);

    g.setFont (Theme::font (10.5f, true));
    g.setColour (Theme::headerInk);
    g.drawText ("INSTRUMENT", instrumentStrip, juce::Justification::centredLeft, false);

    g.setFont (Theme::font (10.5f));
    g.setColour (Theme::headerInkDim);
    g.drawText (juce::String ("VST3 ") + Theme::middot()
                    + (instrumentChain.size() > 0 ? " READY" : " NO INSTRUMENT"),
                instrumentStrip,
                juce::Justification::centredRight,
                false);

    Theme::drawPanel (g, masterBounds.toFloat());

    Theme::drawTableHeader (g, keyboardHeaderBounds);

    auto keyboardStrip = keyboardHeaderBounds.reduced (12, 0);

    g.setFont (Theme::font (10.5f, true));
    g.setColour (Theme::headerInk);
    g.drawText ("KEYBOARD", keyboardStrip, juce::Justification::centredLeft, false);

    g.setFont (Theme::font (10.5f));
    g.setColour (Theme::headerInkDim);
    g.drawText (juce::String ("Middle C = C4   ") + Theme::middot() + "   Computer keys and mouse",
                keyboardStrip,
                juce::Justification::centredRight,
                false);
}

void PlayMode::resized()
{
    auto bounds = getLocalBounds().reduced (12);

    instrumentBounds = bounds.removeFromTop (94);
    instrumentHeaderBounds = instrumentBounds.withHeight (22);

    auto body = instrumentBounds.reduced (14, 0);
    body.removeFromTop (22);
    body.reduce (0, 8);

    auto textArea = body.removeFromLeft (juce::jmax (240, body.getWidth() - 366));
    auto textBlock = textArea.withSizeKeepingCentre (textArea.getWidth(), 44);

    instrumentName.setBounds (textBlock.removeFromTop (26));
    instrumentDetail.setBounds (textBlock.removeFromTop (18));

    body.removeFromRight (14);
    auto buttonRow = body.withSizeKeepingCentre (body.getWidth(), 28);

    loadInstrumentButton.setBounds (buttonRow.removeFromLeft (150));
    buttonRow.removeFromLeft (6);
    instrumentEditorButton.setBounds (buttonRow.removeFromLeft (112));
    buttonRow.removeFromLeft (6);
    instrumentRemoveButton.setBounds (buttonRow.removeFromLeft (78));

    bounds.removeFromTop (10);

    auto keyboardArea = bounds.removeFromBottom (116);
    keyboardHeaderBounds = keyboardArea.removeFromTop (20);

    if (keyboard != nullptr)
        keyboard->setBounds (keyboardArea);

    bounds.removeFromBottom (8);

    masterBounds = bounds.removeFromBottom (44);
    bounds.removeFromBottom (10);

    chainPanel->setBounds (bounds);

    auto controls = masterBounds.reduced (14, 8);

    masterLabel.setBounds (controls.removeFromLeft (58));
    masterSlider.setBounds (controls.removeFromLeft (260));
    controls.removeFromLeft (14);
    muteButton.setBounds (controls.removeFromLeft (78));
    controls.removeFromLeft (8);
    panicButton.setBounds (controls.removeFromLeft (76));

    loadSessionButton.setBounds (controls.removeFromRight (110));
    controls.removeFromRight (6);
    saveSessionButton.setBounds (controls.removeFromRight (110));
}

void PlayMode::loadInstrument()
{
    PluginChooser::show (this, database, true, false, "Load Instrument",
                         [this] (const juce::PluginDescription& description)
                         {
                             auto slot = std::make_unique<PluginSlot> (database, description, true);
                             juce::String error;

                             if (! slot->load (engine.getSampleRate(), engine.getBlockSize(), error))
                             {
                                 juce::AlertWindow::showMessageBoxAsync (
                                     juce::MessageBoxIconType::WarningIcon,
                                     "Could not load instrument",
                                     description.name + "\n\n" + error);
                                 return;
                             }

                             engine.panic();
                             instrumentChain.clear();

                             if (instrumentChain.add (std::move (slot)))
                             {
                                 updateInstrumentDisplay();

                                 if (onStatusMessage)
                                     onStatusMessage ("Loaded instrument: " + description.name);
                             }
                         });
}

void PlayMode::showInstrumentEditor()
{
    if (auto* slot = instrumentChain.get (0))
        slot->showEditor();
}

void PlayMode::removeInstrument()
{
    engine.panic();
    instrumentChain.clear();
    updateInstrumentDisplay();

    if (onStatusMessage)
        onStatusMessage ("Instrument removed.");
}

void PlayMode::updateInstrumentDisplay()
{
    if (auto* slot = instrumentChain.get (0))
    {
        instrumentName.setText (slot->getName(), juce::dontSendNotification);
        instrumentDetail.setText (slot->getVendor() + "  " + Theme::middot() + "  "
                                      + slot->getFormatName() + "  " + Theme::middot() + "  "
                                      + (slot->isBypassed() ? "Bypassed" : "Ready"),
                                  juce::dontSendNotification);
        loadInstrumentButton.setButtonText ("Change Instrument");
        instrumentEditorButton.setEnabled (true);
        instrumentRemoveButton.setEnabled (true);
    }
    else
    {
        instrumentName.setText ("No instrument loaded", juce::dontSendNotification);
        instrumentDetail.setText ("Load a VST3 instrument to start playing.", juce::dontSendNotification);
        loadInstrumentButton.setButtonText ("Load Instrument");
        instrumentEditorButton.setEnabled (false);
        instrumentRemoveButton.setEnabled (false);
    }

    repaint();
}

void PlayMode::saveSession()
{
    auto chooser = std::make_shared<juce::FileChooser> (
        "Save session",
        juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("VST Runner Session.vstrunner"),
        "*.vstrunner");

    juce::Component::SafePointer<PlayMode> safe (this);

    chooser->launchAsync (juce::FileBrowserComponent::saveMode
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [safe, chooser] (const juce::FileChooser& fc)
                          {
                              if (safe.getComponent() == nullptr)
                                  return;

                              auto file = fc.getResult();

                              if (file == juce::File())
                                  return;

                              if (file.getFileExtension().isEmpty())
                                  file = file.withFileExtension ("vstrunner");

                              auto* self = safe.getComponent();
                              juce::XmlElement session ("VST_RUNNER_SESSION");
                              session.setAttribute ("version", 1);
                              session.setAttribute ("masterGain", self->masterSlider.getValue());
                              session.setAttribute ("muted", self->muteButton.getToggleState());

                              self->instrumentChain.saveToXml (*session.createNewChildElement ("INSTRUMENT"));
                              self->effectsChain.saveToXml (*session.createNewChildElement ("EFFECTS"));

                              if (session.writeTo (file))
                              {
                                  if (self->onStatusMessage)
                                      self->onStatusMessage ("Session saved to " + file.getFileName());
                              }
                              else
                              {
                                  juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon,
                                                                          "Could not save session",
                                                                          "The file could not be written.");
                              }
                          });
}

void PlayMode::loadSession()
{
    auto chooser = std::make_shared<juce::FileChooser> (
        "Load session",
        juce::File::getSpecialLocation (juce::File::userDocumentsDirectory),
        "*.vstrunner");

    juce::Component::SafePointer<PlayMode> safe (this);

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

                              auto xml = juce::parseXML (file);

                              if (xml == nullptr || ! xml->hasTagName ("VST_RUNNER_SESSION"))
                              {
                                  juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon,
                                                                          "Could not load session",
                                                                          "That file is not a VST Runner session.");
                                  return;
                              }

                              self->engine.panic();
                              self->instrumentChain.clear();
                              self->effectsChain.clear();

                              juce::String error;
                              const auto sampleRate = self->engine.getSampleRate();
                              const auto blockSize = self->engine.getBlockSize();

                              if (auto* instrument = xml->getChildByName ("INSTRUMENT"))
                                  self->instrumentChain.loadFromXml (*instrument, self->database,
                                                                     sampleRate, blockSize, error);

                              if (auto* effects = xml->getChildByName ("EFFECTS"))
                                  self->effectsChain.loadFromXml (*effects, self->database,
                                                                  sampleRate, blockSize, error);

                              self->masterSlider.setValue (xml->getDoubleAttribute ("masterGain", 1.0),
                                                           juce::sendNotificationSync);
                              self->muteButton.setToggleState (xml->getBoolAttribute ("muted", false),
                                                               juce::sendNotificationSync);

                              self->chainPanel->refresh();
                              self->updateInstrumentDisplay();

                              if (self->onStatusMessage)
                                  self->onStatusMessage (error.isEmpty()
                                                             ? "Session loaded: " + file.getFileName()
                                                             : "Session loaded with warnings: " + error);
                          });
}
