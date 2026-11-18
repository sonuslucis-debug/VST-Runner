#pragma once

#include <JuceHeader.h>
#include "PluginSlot.h"

#include <functional>
#include <memory>

class PluginDatabase;
class AudioEngine;
class ChainPanel;

class ProcessMode final : public juce::Component,
                          public juce::FileDragAndDropTarget,
                          private juce::Timer
{
public:
    ProcessMode (PluginDatabase& database, AudioEngine& engine);
    ~ProcessMode() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    void updateAudioConfig();

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray&, int, int) override;
    void fileDragExit (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray& files, int, int) override;

    std::function<void (const juce::String&)> onStatusMessage;

private:
    class RenderJob;

    enum class SaveTarget { nextToOriginal, chosenFolder };

    void loadFile (const juce::File& file);
    void clearFile();
    void updateFileDisplay();
    void chooseFile();
    void chooseOutputFolder();
    void revealToUser();
    void startPreview();
    void stopPreview();
    void updatePreviewButtons();
    void startRender();
    void cancelJob();
    void refreshOutputDefaults();
    void updateOutputControls();
    juce::File getOutputFolder() const;
    void timerCallback() override;
    void setBusy (bool busy, const juce::String& message);

    void handleJobFinished (int kind,
                            bool ok,
                            const juce::String& error,
                            bool cancelled,
                            std::shared_ptr<juce::AudioBuffer<float>> result,
                            const juce::File& output);

    double getSelectedSampleRate() const;
    int getSelectedBitDepth() const;
    void invalidatePreview();

    PluginDatabase& database;
    AudioEngine& engine;

    PluginChain effectsChain;
    std::unique_ptr<ChainPanel> chainPanel;
    std::unique_ptr<RenderJob> job;

    std::shared_ptr<juce::AudioBuffer<float>> sourceBuffer;
    juce::File sourceFile;
    double sourceSampleRate = 44100.0;
    juce::String sourceFormat;

    std::shared_ptr<const juce::AudioBuffer<float>> previewBuffer;
    double previewRate = 0.0;
    juce::uint64 chainRevision = 0;
    juce::uint64 previewRevision = 0;

    bool busy = false;
    bool previewPlaying = false;
    bool updatingSlider = false;
    bool dragActive = false;

    SaveTarget saveTarget = SaveTarget::nextToOriginal;

    juce::Rectangle<int> dropBounds;
    juce::Rectangle<int> tableHeaderBounds;
    juce::Rectangle<int> tableRowBounds;
    juce::Rectangle<int> outputBounds;
    juce::Rectangle<int> outputHeaderBounds;

    juce::TextButton loadFileButton { "Load audio file..." };
    juce::TextButton clearButton { "Clear" };
    juce::TextButton previewButton { "Preview" };
    juce::TextButton stopPreviewButton { "Stop" };
    juce::TextButton renderButton { "Render WAV" };
    juce::TextButton cancelButton { "Cancel" };
    juce::TextButton browseButton { "Browse" };
    juce::TextButton openOutputButton { "Open output folder" };

    juce::Slider positionSlider { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    juce::Label timeLabel;

    juce::ComboBox sampleRateBox;
    juce::ComboBox bitDepthBox;
    juce::Label sampleRateLabel;
    juce::Label bitDepthLabel;

    juce::Label saveLabel;
    juce::ToggleButton nextToRadio { "Next to the original" };
    juce::ToggleButton chooseRadio { "This folder:" };
    juce::TextEditor outputFolderEditor;

    double progressValue = 0.0;
    juce::ProgressBar progressBar { progressValue };
    juce::Label statusLabel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ProcessMode)
};
