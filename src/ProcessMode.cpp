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
    fileTitle.setText ("No audio file loaded", juce::dontSendNotification);
    fileTitle.setFont (Theme::font (20.0f, true));
    fileTitle.setColour (juce::Label::textColourId, Theme::text);
    fileTitle.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (fileTitle);

    fileDetail.setText ("Drop a WAV, AIFF, MP3 or FLAC file here, or load one below.",
                        juce::dontSendNotification);
    fileDetail.setFont (Theme::font (11.5f));
    fileDetail.setColour (juce::Label::textColourId, Theme::textMuted);
    fileDetail.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (fileDetail);

    loadFileButton.onClick = [this] { chooseFile(); };
    addAndMakeVisible (loadFileButton);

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

    previewButton.onClick = [this] { startPreview(); };
    previewButton.setEnabled (false);
    addAndMakeVisible (previewButton);

    stopPreviewButton.onClick = [this] { stopPreview(); };
    stopPreviewButton.setEnabled (false);
    addAndMakeVisible (stopPreviewButton);

    renderButton.onClick = [this] { startRender(); };
    renderButton.setEnabled (false);
    addAndMakeVisible (renderButton);

    cancelButton.onClick = [this] { cancelJob(); };
    cancelButton.setEnabled (false);
    addAndMakeVisible (cancelButton);

    positionSlider.setRange (0.0, 1.0, 0.001);
    positionSlider.setEnabled (false);
    positionSlider.onValueChange = [this]
    {
        if (! updatingSlider && previewBuffer != nullptr)
            engine.setPreviewPositionSeconds (positionSlider.getValue());
    };
    addAndMakeVisible (positionSlider);

    timeLabel.setFont (Theme::font (11.0f));
    timeLabel.setColour (juce::Label::textColourId, Theme::textMuted);
    timeLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (timeLabel);

    progressBar.setColour (juce::ProgressBar::backgroundColourId, Theme::panelRaised);
    progressBar.setColour (juce::ProgressBar::foregroundColourId, Theme::accentBright);
    addAndMakeVisible (progressBar);

    statusLabel.setFont (Theme::font (11.0f));
    statusLabel.setColour (juce::Label::textColourId, Theme::textMuted);
    addAndMakeVisible (statusLabel);

    updateAudioConfig();
    updateFileDisplay();
    updatePreviewButtons();
    refreshOutputDefaults();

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

    auto panel = dropBounds.toFloat();

    g.setColour (dragActive ? Theme::accent.withAlpha (0.22f) : Theme::panelAlt);
    g.fillRoundedRectangle (panel, 6.0f);
    g.setColour (dragActive ? Theme::accentBright : Theme::border);
    g.drawRoundedRectangle (panel, 6.0f, dragActive ? 2.0f : 1.0f);
}

void ProcessMode::resized()
{
    auto bounds = getLocalBounds().reduced (12);

    dropBounds = bounds.removeFromTop (96);
    auto dropRow = dropBounds.reduced (14, 10);

    auto loadArea = dropRow.removeFromRight (150);
    loadFileButton.setBounds (loadArea.withSizeKeepingCentre (140, 28));

    fileTitle.setBounds (dropRow.removeFromTop (30));
    fileDetail.setBounds (dropRow.removeFromTop (20));

    bounds.removeFromTop (10);

    auto bottom = bounds.removeFromBottom (132);
    bounds.removeFromBottom (8);
    chainPanel->setBounds (bounds);

    bottom.removeFromTop (6);

    auto settingsRow = bottom.removeFromTop (28);
    sampleRateLabel.setBounds (settingsRow.removeFromLeft (78));
    sampleRateBox.setBounds (settingsRow.removeFromLeft (104));
    settingsRow.removeFromLeft (12);
    bitDepthLabel.setBounds (settingsRow.removeFromLeft (62));
    bitDepthBox.setBounds (settingsRow.removeFromLeft (120));
    settingsRow.removeFromLeft (16);

    cancelButton.setBounds (settingsRow.removeFromRight (88));
    settingsRow.removeFromRight (6);
    renderButton.setBounds (settingsRow.removeFromRight (116));

    bottom.removeFromTop (8);

    auto previewRow = bottom.removeFromTop (28);
    previewButton.setBounds (previewRow.removeFromLeft (96));
    previewRow.removeFromLeft (6);
    stopPreviewButton.setBounds (previewRow.removeFromLeft (70));
    previewRow.removeFromLeft (10);
    timeLabel.setBounds (previewRow.removeFromRight (74));
    positionSlider.setBounds (previewRow);

    bottom.removeFromTop (8);

    auto statusRow = bottom.removeFromTop (20);
    statusLabel.setBounds (statusRow);

    bottom.removeFromTop (6);
    progressBar.setBounds (bottom.removeFromTop (12));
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

void ProcessMode::updateFileDisplay()
{
    if (sourceBuffer != nullptr)
    {
        const auto seconds = (double) sourceBuffer->getNumSamples() / sourceSampleRate;

        fileTitle.setText (sourceFile.getFileName(), juce::dontSendNotification);
        fileDetail.setText (timecode (seconds)
                                + "   \xc2\xb7   " + juce::String (sourceSampleRate / 1000.0, 1) + " kHz"
                                + "   \xc2\xb7   " + juce::String (sourceBuffer->getNumChannels()) + " ch"
                                + (sourceFormat.isNotEmpty() ? "   \xc2\xb7   " + sourceFormat : juce::String()),
                            juce::dontSendNotification);
    }
    else
    {
        fileTitle.setText ("No audio file loaded", juce::dontSendNotification);
        fileDetail.setText ("Drop a WAV, AIFF, MP3 or FLAC file here, or load one below.",
                            juce::dontSendNotification);
    }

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

//==============================================================================
void ProcessMode::startPreview()
{
    if (sourceBuffer == nullptr || busy)
        return;

    if (previewPlaying)
    {
        stopPreview();
        return;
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
    engine.stopPreview();
    previewPlaying = false;
    updatePreviewButtons();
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

    auto defaultFile = FileRenderer::makeOutputFile (sourceFile, sourceFile.getParentDirectory());

    auto chooser = std::make_shared<juce::FileChooser> ("Render WAV", defaultFile, "*.wav");
    juce::Component::SafePointer<ProcessMode> safe (this);

    chooser->launchAsync (juce::FileBrowserComponent::saveMode
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [safe, chooser] (const juce::FileChooser& fc)
                          {
                              auto* self = safe.getComponent();

                              if (self == nullptr)
                                  return;

                              auto file = fc.getResult();

                              if (file == juce::File())
                                  return;

                              if (file.getFileExtension().isEmpty())
                                  file = file.withFileExtension ("wav");

                              if (file == self->sourceFile)
                              {
                                  juce::AlertWindow::showMessageBoxAsync (
                                      juce::MessageBoxIconType::WarningIcon,
                                      "Choose another file",
                                      "The rendered file cannot replace the source audio file.");
                                  return;
                              }

                              self->stopPreview();

                              self->job = std::make_unique<RenderJob> (
                                  *self,
                                  RenderJob::Kind::exportFile,
                                  std::make_shared<juce::AudioBuffer<float>> (*self->sourceBuffer),
                                  self->sourceSampleRate,
                                  self->getSelectedSampleRate(),
                                  file,
                                  self->getSelectedBitDepth());

                              self->setBusy (true, "Rendering " + file.getFileName() + "...");
                              self->progressValue = 0.0;
                              self->job->startThread();
                          });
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
    sampleRateBox.setEnabled (! shouldBeBusy);
    bitDepthBox.setEnabled (! shouldBeBusy);
    cancelButton.setEnabled (shouldBeBusy && job != nullptr);
    renderButton.setEnabled (! shouldBeBusy && sourceBuffer != nullptr);
    previewButton.setEnabled (! shouldBeBusy && sourceBuffer != nullptr);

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
