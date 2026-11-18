#include "ProcessMode.h"
#include "AudioEngine.h"
#include "ChainPanel.h"
#include "FileRenderer.h"
#include "PluginDatabase.h"
#include "Theme.h"

#include <cmath>

namespace
{
    juce::String timecode (double seconds)
    {
        if (seconds < 0.0 || ! std::isfinite (seconds))
            seconds = 0.0;

        const auto total = (int) std::floor (seconds);
        const auto minutes = total / 60;
        const auto remaining = total % 60;
        const auto hundredths = (int) std::floor ((seconds - (double) total) * 100.0);

        return juce::String (minutes) + ":" + juce::String (remaining).paddedLeft ('0', 2)
                 + "." + juce::String (hundredths).paddedLeft ('0', 2);
    }

    struct FileColumns
    {
        juce::Rectangle<int> name, type, size, status;
    };

    FileColumns getFileColumns (juce::Rectangle<int> bounds)
    {
        auto area = bounds.reduced (12, 0);

        FileColumns columns;
        columns.status = area.removeFromRight (120);
        columns.size = area.removeFromRight (110);
        columns.type = area.removeFromRight (100);
        columns.name = area;

        return columns;
    }
}

//==============================================================================
class ProcessMode::RenderJob final : public juce::Thread
{
public:
    enum class Kind { preview, exportFile };

    RenderJob (ProcessMode& ownerIn,
               Kind kindIn,
               std::shared_ptr<juce::AudioBuffer<float>> source,
               double sourceRate,
               double targetRate,
               juce::File outputIn,
               int bitDepthIn)
        : juce::Thread ("VST Runner render"),
          owner (ownerIn),
          kind (kindIn),
          sourceBuffer (std::move (source)),
          sourceSampleRate (sourceRate),
          targetSampleRate (targetRate),
          output (std::move (outputIn)),
          outputBitDepth (bitDepthIn)
    {
    }

    ~RenderJob() override
    {
        stopThread (5000);
    }

    void run() override
    {
        auto result = std::make_shared<juce::AudioBuffer<float>>();
        juce::String error;

        auto ok = sourceBuffer != nullptr
                    && FileRenderer::renderThroughChain (*sourceBuffer,
                                                         sourceSampleRate,
                                                         targetSampleRate,
                                                         owner.effectsChain,
                                                         *result,
                                                         error,
                                                         [this] { return threadShouldExit(); },
                                                         [this] (float value) { progress = value; });

        if (sourceBuffer == nullptr)
            error = "There is no audio to render.";

        if (ok && kind == Kind::exportFile)
            ok = FileRenderer::writeWav (*result, targetSampleRate, outputBitDepth, output, error);

        const bool cancelled = threadShouldExit();
        juce::Component::SafePointer<ProcessMode> safe (&owner);
        const auto capturedKind = kind;
        const auto capturedOutput = output;

        juce::MessageManager::callAsync ([safe, capturedKind, ok, error, cancelled, result, capturedOutput]() mutable
        {
            if (auto* self = safe.getComponent())
                self->handleJobFinished ((int) capturedKind, ok, error, cancelled, std::move (result), capturedOutput);
        });
    }

    std::atomic<float> progress { 0.0f };

private:
    ProcessMode& owner;
    Kind kind;
    std::shared_ptr<juce::AudioBuffer<float>> sourceBuffer;
    double sourceSampleRate = 44100.0;
    double targetSampleRate = 48000.0;
    juce::File output;
    int outputBitDepth = 24;
};

//==============================================================================
ProcessMode::ProcessMode (PluginDatabase& databaseIn, AudioEngine& engineIn)
    : database (databaseIn),
      engine (engineIn)
{
    loadFileButton.onClick = [this] { chooseFile(); };
    addAndMakeVisible (loadFileButton);

    clearButton.onClick = [this] { clearFile(); };
    clearButton.setEnabled (false);
    addAndMakeVisible (clearButton);

    chainPanel = std::make_unique<ChainPanel> ("Effect Chain", database, effectsChain);
    chainPanel->onChainChanged = [this]
    {
        ++chainRevision;
        invalidatePreview();
    };
    chainPanel->onStatusMessage = [this] (const juce::String& message)
    {
        if (onStatusMessage)
            onStatusMessage (message);
    };
    addAndMakeVisible (*chainPanel);

    sampleRateLabel.setText ("Sample rate", juce::dontSendNotification);
    sampleRateLabel.setFont (Theme::font (11.0f));
    sampleRateLabel.setColour (juce::Label::textColourId, Theme::textMuted);
    addAndMakeVisible (sampleRateLabel);

    for (auto rate : { 44100, 48000, 88200, 96000, 176400, 192000 })
        sampleRateBox.addItem (juce::String (rate / 1000.0, 1) + " kHz", rate);

    sampleRateBox.setSelectedId (48000, juce::dontSendNotification);
    sampleRateBox.onChange = [this] { invalidatePreview(); };
    addAndMakeVisible (sampleRateBox);

    bitDepthLabel.setText ("Bit depth", juce::dontSendNotification);
    bitDepthLabel.setFont (Theme::font (11.0f));
    bitDepthLabel.setColour (juce::Label::textColourId, Theme::textMuted);
    addAndMakeVisible (bitDepthLabel);

    bitDepthBox.addItem ("16-bit PCM", 16);
    bitDepthBox.addItem ("24-bit PCM", 24);
    bitDepthBox.addItem ("32-bit float", 32);
    bitDepthBox.setSelectedId (24, juce::dontSendNotification);
    addAndMakeVisible (bitDepthBox);

    saveLabel.setText ("Save to:", juce::dontSendNotification);
    saveLabel.setFont (Theme::font (11.0f));
    saveLabel.setColour (juce::Label::textColourId, Theme::textMuted);
    addAndMakeVisible (saveLabel);

    Theme::setRadioStyle (nextToRadio);
    Theme::setRadioStyle (chooseRadio);

    nextToRadio.setRadioGroupId (4001);
    chooseRadio.setRadioGroupId (4001);
    nextToRadio.setToggleState (true, juce::dontSendNotification);

    nextToRadio.onClick = [this]
    {
        saveTarget = SaveTarget::nextToOriginal;
        updateOutputControls();
    };

    chooseRadio.onClick = [this]
    {
        saveTarget = SaveTarget::chosenFolder;
        updateOutputControls();
    };

    addAndMakeVisible (nextToRadio);
    addAndMakeVisible (chooseRadio);

    outputFolderEditor.setText (juce::File::getSpecialLocation (juce::File::userMusicDirectory)
                                    .getChildFile ("VST Runner Output").getFullPathName(),
                                false);
    outputFolderEditor.setFont (Theme::font (12.0f));
    outputFolderEditor.setIndents (8, 0);
    outputFolderEditor.setColour (juce::TextEditor::backgroundColourId, Theme::panelRaised);
    outputFolderEditor.setColour (juce::TextEditor::outlineColourId, Theme::border.brighter (0.20f));
    outputFolderEditor.onTextChange = [this]
    {
        saveTarget = SaveTarget::chosenFolder;
        chooseRadio.setToggleState (true, juce::dontSendNotification);
        updateOutputControls();
    };
    addAndMakeVisible (outputFolderEditor);

    browseButton.onClick = [this] { chooseOutputFolder(); };
    addAndMakeVisible (browseButton);

    previewButton.onClick = [this] { startPreview(); };
    previewButton.setEnabled (false);
    addAndMakeVisible (previewButton);

    stopPreviewButton.onClick = [this] { stopPreview(); };
    stopPreviewButton.setEnabled (false);
    addAndMakeVisible (stopPreviewButton);

    renderButton.onClick = [this] { startRender(); };
    renderButton.setEnabled (false);
    Theme::setButtonStyle (renderButton, Theme::ButtonStyle::primary);
    addAndMakeVisible (renderButton);

    cancelButton.onClick = [this] { cancelJob(); };
    cancelButton.setEnabled (false);
    addAndMakeVisible (cancelButton);

    openOutputButton.onClick = [this] { revealToUser(); };
    addAndMakeVisible (openOutputButton);

    positionSlider.setRange (0.0, 1.0, 0.001);
    positionSlider.setEnabled (false);
    positionSlider.onValueChange = [this]
    {
        if (! updatingSlider && previewBuffer != nullptr)
            engine.setPreviewPositionSeconds (positionSlider.getValue());
    };
    addAndMakeVisible (positionSlider);

    timeLabel.setFont (Theme::font (10.5f));
    timeLabel.setColour (juce::Label::textColourId, Theme::textMuted);
    timeLabel.setJustificationType (juce::Justification::centredRight);
    timeLabel.setText ("0:00.00", juce::dontSendNotification);
    addAndMakeVisible (timeLabel);

    progressBar.setColour (juce::ProgressBar::backgroundColourId, Theme::panelRaised);
    progressBar.setColour (juce::ProgressBar::foregroundColourId, Theme::accent);
    progressBar.setPercentageDisplay (false);
    addAndMakeVisible (progressBar);

    statusLabel.setFont (Theme::font (10.5f));
    statusLabel.setColour (juce::Label::textColourId, Theme::textMuted);
    statusLabel.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (statusLabel);

    updateAudioConfig();
    updateFileDisplay();
    updatePreviewButtons();
    refreshOutputDefaults();
    updateOutputControls();

    startTimerHz (20);
}

ProcessMode::~ProcessMode()
{
    stopTimer();

    if (job != nullptr)
    {
        job->signalThreadShouldExit();
        job->stopThread (5000);
        job.reset();
    }

    engine.stopPreview();
    effectsChain.clear();
}

void ProcessMode::updateAudioConfig()
{
    if (chainPanel != nullptr)
        chainPanel->setAudioConfig (engine.getSampleRate(), engine.getBlockSize());
}

void ProcessMode::paint (juce::Graphics& g)
{
    g.fillAll (Theme::background);

    Theme::drawDashedZone (g, dropBounds.toFloat(), dragActive);

    g.setFont (Theme::font (14.5f, true));
    g.setColour (Theme::text);
    g.drawText ("DROP AN AUDIO FILE",
                juce::Rectangle<int> (dropBounds.getX(), dropBounds.getY() + 12,
                                      dropBounds.getWidth(), 18),
                juce::Justification::centred,
                false);

    g.setFont (Theme::font (10.5f));
    g.setColour (Theme::textMuted);
    g.drawText (juce::String ("Reads: WAV ") + Theme::middot() + " AIFF " + Theme::middot()
                    + " MP3 " + Theme::middot() + " FLAC",
                juce::Rectangle<int> (dropBounds.getX(), dropBounds.getBottom() - 22,
                                      dropBounds.getWidth(), 14),
                juce::Justification::centred,
                false);

    Theme::drawTableHeader (g, tableHeaderBounds);

    auto headerColumns = getFileColumns (tableHeaderBounds);

    g.setFont (Theme::font (10.5f, true));
    g.setColour (Theme::headerInk);

    g.drawText ("FILE", headerColumns.name, juce::Justification::centredLeft, false);
    g.drawText ("TYPE", headerColumns.type, juce::Justification::centredLeft, false);
    g.drawText ("SIZE", headerColumns.size, juce::Justification::centredLeft, false);
    g.drawText ("STATUS", headerColumns.status, juce::Justification::centredRight, false);

    g.setColour (Theme::panel);
    g.fillRect (tableRowBounds);

    g.setColour (Theme::border.withAlpha (0.8f));
    g.fillRect (tableRowBounds.getX(), tableRowBounds.getBottom() - 1,
                tableRowBounds.getWidth(), 1);

    auto columns = getFileColumns (tableRowBounds);

    if (sourceBuffer != nullptr)
    {
        const auto seconds = (double) sourceBuffer->getNumSamples() / sourceSampleRate;

        auto nameArea = columns.name.withTrimmedTop (4).withTrimmedBottom (3);

        g.setFont (Theme::font (12.5f, false, true));
        g.setColour (Theme::text);
        g.drawFittedText (sourceFile.getFileName(),
                          nameArea.removeFromTop (18),
                          juce::Justification::centredLeft,
                          1);

        g.setFont (Theme::font (10.0f));
        g.setColour (Theme::textMuted);
        g.drawFittedText (timecode (seconds)
                              + "   " + Theme::middot() + "   "
                              + juce::String (sourceSampleRate / 1000.0, 1) + " kHz"
                              + "   " + Theme::middot() + "   "
                              + juce::String (sourceBuffer->getNumChannels()) + " ch",
                          nameArea,
                          juce::Justification::centredLeft,
                          1);

        g.setFont (Theme::font (11.0f));
        g.setColour (Theme::textMuted);
        g.drawText (sourceFormat.isNotEmpty() ? sourceFormat : Theme::emDash(),
                    columns.type, juce::Justification::centredLeft, false);
        g.drawText (juce::File::descriptionOfSizeInBytes (sourceFile.getSize()),
                    columns.size, juce::Justification::centredLeft, false);

        g.setFont (Theme::font (9.5f, true));
        g.setColour (Theme::success);
        g.drawText ("LOADED", columns.status, juce::Justification::centredRight, false);
    }
    else
    {
        auto nameArea = columns.name.withTrimmedTop (4).withTrimmedBottom (3);

        g.setFont (Theme::font (12.0f, false, true));
        g.setColour (Theme::textMuted);
        g.drawFittedText ("No audio file yet",
                          nameArea.removeFromTop (18),
                          juce::Justification::centredLeft,
                          1);

        g.setFont (Theme::font (10.0f));
        g.setColour (Theme::textDim);
        g.drawFittedText ("Drop one above, or click Load audio file...",
                          nameArea,
                          juce::Justification::centredLeft,
                          1);

        g.setFont (Theme::font (11.0f));
        g.setColour (Theme::textDim);
        g.drawText (Theme::emDash(), columns.type, juce::Justification::centredLeft, false);
        g.drawText (Theme::emDash(), columns.size, juce::Justification::centredLeft, false);

        g.setFont (Theme::font (9.5f, true));
        g.drawText ("EMPTY", columns.status, juce::Justification::centredRight, false);
    }

    Theme::drawPanel (g, outputBounds.toFloat());
    Theme::drawTableHeader (g, outputHeaderBounds);

    auto outputStrip = outputHeaderBounds.reduced (12, 0);

    g.setFont (Theme::font (10.5f, true));
    g.setColour (Theme::headerInk);
    g.drawText ("OUTPUT", outputStrip, juce::Justification::centredLeft, false);

    g.setFont (Theme::font (10.5f));
    g.setColour (Theme::headerInkDim);
    g.drawText ("Render the processed audio to a WAV file",
                outputStrip,
                juce::Justification::centredRight,
                false);
}

void ProcessMode::resized()
{
    auto bounds = getLocalBounds().reduced (12);

    dropBounds = bounds.removeFromTop (96);

    auto buttonRow = juce::Rectangle<int> (dropBounds.getX(), dropBounds.getY() + 38,
                                           dropBounds.getWidth(), 26);
    auto buttons = buttonRow.withSizeKeepingCentre (248, 26);

    loadFileButton.setBounds (buttons.removeFromLeft (154));
    buttons.removeFromLeft (8);
    clearButton.setBounds (buttons.removeFromLeft (86));

    bounds.removeFromTop (10);

    tableHeaderBounds = bounds.removeFromTop (22);
    tableRowBounds = bounds.removeFromTop (38);

    bounds.removeFromTop (10);

    outputBounds = bounds.removeFromBottom (170);
    outputHeaderBounds = outputBounds.withHeight (22);

    auto body = outputBounds.withTrimmedTop (22).reduced (12, 10);

    auto formatRow = body.removeFromTop (24);
    sampleRateLabel.setBounds (formatRow.removeFromLeft (80));
    sampleRateBox.setBounds (formatRow.removeFromLeft (116));
    formatRow.removeFromLeft (28);
    bitDepthLabel.setBounds (formatRow.removeFromLeft (66));
    bitDepthBox.setBounds (formatRow.removeFromLeft (132));

    body.removeFromTop (6);

    auto saveRow = body.removeFromTop (24);
    saveLabel.setBounds (saveRow.removeFromLeft (80));
    nextToRadio.setBounds (saveRow.removeFromLeft (150));
    chooseRadio.setBounds (saveRow.removeFromLeft (124));
    saveRow.removeFromLeft (8);
    browseButton.setBounds (saveRow.removeFromRight (82));
    saveRow.removeFromRight (6);
    outputFolderEditor.setBounds (saveRow);

    body.removeFromTop (8);

    auto actionRow = body.removeFromTop (28);
    renderButton.setBounds (actionRow.removeFromLeft (122));
    actionRow.removeFromLeft (6);
    previewButton.setBounds (actionRow.removeFromLeft (88));
    actionRow.removeFromLeft (6);
    stopPreviewButton.setBounds (actionRow.removeFromLeft (70));
    actionRow.removeFromLeft (6);
    cancelButton.setBounds (actionRow.removeFromLeft (76));
    openOutputButton.setBounds (actionRow.removeFromRight (156));
    actionRow.removeFromLeft (10);
    timeLabel.setBounds (actionRow.removeFromRight (64));
    positionSlider.setBounds (actionRow);

    body.removeFromTop (8);
    progressBar.setBounds (body.removeFromTop (6));
    body.removeFromTop (4);
    statusLabel.setBounds (body.removeFromTop (16));

    bounds.removeFromBottom (10);
    chainPanel->setBounds (bounds);
}

//==============================================================================
bool ProcessMode::isInterestedInFileDrag (const juce::StringArray& files)
{
    if (busy)
        return false;

    for (const auto& path : files)
    {
        const auto extension = juce::File (path).getFileExtension().toLowerCase();

        if (extension == ".wav" || extension == ".aif" || extension == ".aiff"
            || extension == ".mp3" || extension == ".flac")
            return true;
    }

    return false;
}

void ProcessMode::fileDragEnter (const juce::StringArray&, int, int)
{
    dragActive = true;
    repaint();
}

void ProcessMode::fileDragExit (const juce::StringArray&)
{
    dragActive = false;
    repaint();
}

void ProcessMode::filesDropped (const juce::StringArray& files, int, int)
{
    dragActive = false;
    repaint();

    if (busy)
        return;

    for (const auto& path : files)
    {
        juce::File file (path);

        if (isInterestedInFileDrag ({ path }))
        {
            loadFile (file);
            return;
        }
    }
}

//==============================================================================
void ProcessMode::chooseFile()
{
    auto chooser = std::make_shared<juce::FileChooser> (
        "Load audio file",
        juce::File::getSpecialLocation (juce::File::userMusicDirectory),
        FileRenderer::getSupportedExtensions());

    juce::Component::SafePointer<ProcessMode> safe (this);

    chooser->launchAsync (juce::FileBrowserComponent::openMode
                              | juce::FileBrowserComponent::canSelectFiles,
                          [safe, chooser] (const juce::FileChooser& fc)
                          {
                              if (auto* self = safe.getComponent())
                              {
                                  const auto file = fc.getResult();

                                  if (file != juce::File())
                                      self->loadFile (file);
                              }
                          });
}

void ProcessMode::chooseOutputFolder()
{
    auto chooser = std::make_shared<juce::FileChooser> ("Choose output folder",
                                                       getOutputFolder(),
                                                       juce::String());

    juce::Component::SafePointer<ProcessMode> safe (this);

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

                              self->outputFolderEditor.setText (folder.getFullPathName(), false);
                              self->saveTarget = SaveTarget::chosenFolder;
                              self->updateOutputControls();

                              if (self->onStatusMessage)
                                  self->onStatusMessage ("Output folder: " + folder.getFullPathName());
                          });
}

void ProcessMode::revealToUser()
{
    auto folder = getOutputFolder();

    if (! folder.isDirectory())
        folder.createDirectory();

    if (folder.isDirectory())
    {
        folder.revealToUser();
    }
    else if (onStatusMessage)
    {
        onStatusMessage ("Output folder is not available yet.");
    }
}

void ProcessMode::loadFile (const juce::File& file)
{
    stopPreview();

    if (job != nullptr)
    {
        job->signalThreadShouldExit();
        job->stopThread (5000);
        job.reset();
    }

    auto loaded = FileRenderer::load (file);

    if (! loaded.isValid())
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon,
                                                "Could not load audio file",
                                                loaded.error);
        return;
    }

    sourceBuffer = std::make_shared<juce::AudioBuffer<float>> (std::move (loaded.buffer));
    sourceSampleRate = loaded.sampleRate;
    sourceFormat = loaded.formatName;
    sourceFile = file;

    ++chainRevision;
    invalidatePreview();
    updateFileDisplay();
    refreshOutputDefaults();

    if (onStatusMessage)
        onStatusMessage ("Loaded " + file.getFileName() + " (" + juce::String (sourceSampleRate / 1000.0, 1) + " kHz)");
}

void ProcessMode::clearFile()
{
    if (busy)
        return;

    invalidatePreview();

    sourceBuffer.reset();
    sourceFile = juce::File();
    sourceSampleRate = 44100.0;
    sourceFormat.clear();

    updateFileDisplay();
    updatePreviewButtons();
    updateOutputControls();
    repaint();

    if (onStatusMessage)
        onStatusMessage ("Cleared audio file.");
}

void ProcessMode::updateFileDisplay()
{
    clearButton.setEnabled (sourceBuffer != nullptr && ! busy);
    previewButton.setEnabled (sourceBuffer != nullptr && ! busy);
    renderButton.setEnabled (sourceBuffer != nullptr && ! busy);
    repaint();
}

void ProcessMode::refreshOutputDefaults()
{
    if (sourceBuffer != nullptr)
    {
        const auto rate = juce::roundToInt (sourceSampleRate);

        if (sampleRateBox.indexOfItemId (rate) >= 0)
            sampleRateBox.setSelectedId (rate, juce::dontSendNotification);
    }
}

void ProcessMode::updateOutputControls()
{
    const bool editable = ! busy && saveTarget == SaveTarget::chosenFolder;

    outputFolderEditor.setEnabled (editable);
    browseButton.setEnabled (editable);
    nextToRadio.setEnabled (! busy);
    chooseRadio.setEnabled (! busy);

    const bool nextToOriginal = saveTarget == SaveTarget::nextToOriginal;

    nextToRadio.setToggleState (nextToOriginal, juce::dontSendNotification);
    chooseRadio.setToggleState (! nextToOriginal, juce::dontSendNotification);
}

juce::File ProcessMode::getOutputFolder() const
{
    if (saveTarget == SaveTarget::chosenFolder)
    {
        const auto path = outputFolderEditor.getText().trim();

        if (path.isNotEmpty())
            return juce::File (path);
    }

    if (sourceFile != juce::File())
        return sourceFile.getParentDirectory();

    return juce::File::getSpecialLocation (juce::File::userMusicDirectory);
}

//==============================================================================
void ProcessMode::startPreview()
{
    if (sourceBuffer == nullptr || busy)
        return;

    // The button reads "Restart" while previewing, so restart from the beginning.
    if (previewPlaying)
    {
        engine.stopPreview();
        previewPlaying = false;
        updatePreviewButtons();
    }

    const auto targetRate = getSelectedSampleRate();

    if (previewBuffer != nullptr && previewRevision == chainRevision
        && std::abs (previewRate - targetRate) < 0.01)
    {
        engine.startPreview (previewBuffer, previewRate);
        previewPlaying = true;

        positionSlider.setRange (0.0, juce::jmax (0.01, engine.getPreviewLengthSeconds()), 0.001);
        positionSlider.setValue (0.0, juce::dontSendNotification);
        updatePreviewButtons();

        if (onStatusMessage)
            onStatusMessage ("Previewing processed audio.");

        return;
    }

    job = std::make_unique<RenderJob> (*this,
                                       RenderJob::Kind::preview,
                                       std::make_shared<juce::AudioBuffer<float>> (*sourceBuffer),
                                       sourceSampleRate,
                                       targetRate,
                                       juce::File(),
                                       0);

    setBusy (true, "Preparing preview...");
    progressValue = 0.0;
    job->startThread();
}

void ProcessMode::stopPreview()
{
    const bool wasPlaying = previewPlaying;

    engine.stopPreview();
    previewPlaying = false;
    updatePreviewButtons();

    if (wasPlaying)
    {
        positionSlider.setValue (0.0, juce::dontSendNotification);
        timeLabel.setText ("0:00.00", juce::dontSendNotification);
        statusLabel.setText ("Preview stopped.", juce::dontSendNotification);

        if (onStatusMessage)
            onStatusMessage ("Preview stopped.");
    }
}

void ProcessMode::updatePreviewButtons()
{
    previewButton.setButtonText (previewPlaying ? "Restart" : "Preview");
    previewButton.setEnabled (sourceBuffer != nullptr && ! busy);
    stopPreviewButton.setEnabled (previewPlaying && ! busy);
    positionSlider.setEnabled (previewPlaying);
}

void ProcessMode::invalidatePreview()
{
    stopPreview();
    previewBuffer.reset();
    previewRevision = 0;
    previewRate = 0.0;
    positionSlider.setValue (0.0, juce::dontSendNotification);
    timeLabel.setText ("0:00.00", juce::dontSendNotification);
}

void ProcessMode::startRender()
{
    if (sourceBuffer == nullptr || busy)
        return;

    auto folder = getOutputFolder();

    if (saveTarget == SaveTarget::chosenFolder)
    {
        if (folder.getFullPathName().isEmpty())
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon,
                                                    "Choose an output folder",
                                                    "Select a folder for the rendered file.");
            return;
        }

        const auto result = folder.createDirectory();

        if (! folder.isDirectory())
        {
            juce::AlertWindow::showMessageBoxAsync (
                juce::MessageBoxIconType::WarningIcon,
                "Could not create output folder",
                result.getErrorMessage().isNotEmpty() ? result.getErrorMessage()
                                                      : folder.getFullPathName());
            return;
        }
    }

    const auto file = FileRenderer::makeOutputFile (sourceFile, folder);

    if (file == sourceFile)
    {
        juce::AlertWindow::showMessageBoxAsync (
            juce::MessageBoxIconType::WarningIcon,
            "Choose another file",
            "The rendered file cannot replace the source audio file.");
        return;
    }

    stopPreview();

    job = std::make_unique<RenderJob> (*this,
                                       RenderJob::Kind::exportFile,
                                       std::make_shared<juce::AudioBuffer<float>> (*sourceBuffer),
                                       sourceSampleRate,
                                       getSelectedSampleRate(),
                                       file,
                                       getSelectedBitDepth());

    setBusy (true, "Rendering " + file.getFileName() + "...");
    progressValue = 0.0;
    job->startThread();
}

void ProcessMode::cancelJob()
{
    if (job != nullptr)
    {
        job->signalThreadShouldExit();
        statusLabel.setText ("Cancelling...", juce::dontSendNotification);
    }
}

void ProcessMode::setBusy (bool shouldBeBusy, const juce::String& message)
{
    busy = shouldBeBusy;

    chainPanel->setEnabled (! shouldBeBusy);
    loadFileButton.setEnabled (! shouldBeBusy);
    clearButton.setEnabled (! shouldBeBusy && sourceBuffer != nullptr);
    sampleRateBox.setEnabled (! shouldBeBusy);
    bitDepthBox.setEnabled (! shouldBeBusy);
    cancelButton.setEnabled (shouldBeBusy && job != nullptr);
    renderButton.setEnabled (! shouldBeBusy && sourceBuffer != nullptr);
    previewButton.setEnabled (! shouldBeBusy && sourceBuffer != nullptr);
    stopPreviewButton.setEnabled (! shouldBeBusy && previewPlaying);

    updateOutputControls();

    statusLabel.setText (message, juce::dontSendNotification);
}

//==============================================================================
void ProcessMode::timerCallback()
{
    if (job != nullptr)
    {
        progressValue = (double) job->progress.load();
        progressBar.repaint();
    }

    if (previewPlaying)
    {
        if (! engine.isPreviewPlaying())
        {
            previewPlaying = false;
            updatePreviewButtons();
            positionSlider.setValue (0.0, juce::dontSendNotification);
            timeLabel.setText ("0:00.00", juce::dontSendNotification);
            statusLabel.setText ("Preview finished.", juce::dontSendNotification);

            if (onStatusMessage)
                onStatusMessage ("Preview finished.");
        }
        else
        {
            updatingSlider = true;
            positionSlider.setValue (engine.getPreviewPositionSeconds(), juce::dontSendNotification);
            updatingSlider = false;
            timeLabel.setText (timecode (engine.getPreviewPositionSeconds()), juce::dontSendNotification);
        }
    }
}

void ProcessMode::handleJobFinished (int kind,
                                     bool ok,
                                     const juce::String& error,
                                     bool cancelled,
                                     std::shared_ptr<juce::AudioBuffer<float>> result,
                                     const juce::File& output)
{
    job.reset();

    progressValue = ok ? 1.0 : 0.0;
    setBusy (false, {});

    if (cancelled)
    {
        statusLabel.setText ("Cancelled.", juce::dontSendNotification);

        if (onStatusMessage)
            onStatusMessage ("Rendering cancelled.");

        return;
    }

    if (! ok)
    {
        statusLabel.setText (error, juce::dontSendNotification);

        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon,
                                                "Render failed",
                                                error);

        if (onStatusMessage)
            onStatusMessage ("Render failed: " + error);

        return;
    }

    if (kind == (int) RenderJob::Kind::preview)
    {
        previewBuffer = result;
        previewRate = getSelectedSampleRate();
        previewRevision = chainRevision;

        engine.startPreview (previewBuffer, previewRate);
        previewPlaying = true;

        positionSlider.setRange (0.0, juce::jmax (0.01, engine.getPreviewLengthSeconds()), 0.001);
        positionSlider.setValue (0.0, juce::dontSendNotification);
        updatePreviewButtons();

        statusLabel.setText ("Previewing processed audio.", juce::dontSendNotification);

        if (onStatusMessage)
            onStatusMessage ("Previewing processed audio.");
    }
    else
    {
        statusLabel.setText ("Rendered " + output.getFileName(), juce::dontSendNotification);

        if (onStatusMessage)
            onStatusMessage ("Rendered to " + output.getFullPathName());
    }
}

double ProcessMode::getSelectedSampleRate() const
{
    const auto id = sampleRateBox.getSelectedId();
    return id > 0 ? (double) id : 48000.0;
}

int ProcessMode::getSelectedBitDepth() const
{
    const auto id = bitDepthBox.getSelectedId();
    return id > 0 ? id : 24;
}
