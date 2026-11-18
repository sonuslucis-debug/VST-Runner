#include "AudioEngine.h"
#include "AppSettings.h"
#include "PluginSlot.h"

#include <cmath>

namespace
{
    constexpr const char* audioStateKey = "audioDeviceState";
    constexpr int defaultBufferSize = 256;
}

//==============================================================================
class AudioEngine::HostProcessor final : public juce::AudioProcessor
{
public:
    explicit HostProcessor (AudioEngine& ownerIn)
        : juce::AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
          owner (ownerIn)
    {
    }

    //==============================================================================
    void prepareToPlay (double newSampleRate, int newBlockSize) override
    {
        currentSampleRate = newSampleRate;
        currentBlockSize = newBlockSize;

        gain.reset (newSampleRate, 0.02);
        gain.setCurrentAndTargetValue (owner.masterGain.load());

        if (auto* chain = owner.playChain.load())
            chain->prepare (newSampleRate, newBlockSize);

        if (auto* chain = owner.effectChain.load())
            chain->prepare (newSampleRate, newBlockSize);
    }

    void releaseResources() override
    {
        if (auto* chain = owner.playChain.load())
            chain->releaseResources();

        if (auto* chain = owner.effectChain.load())
            chain->releaseResources();
    }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override
    {
        juce::ScopedNoDenormals noDenormals;

        const auto numSamples = buffer.getNumSamples();
        buffer.clear();

        if (panicRequested.exchange (false))
            addPanicMessages (midi);

        if (currentMode.load() == Mode::play)
        {
            if (auto* chain = owner.playChain.load())
            {
                owner.keyboardState.processNextMidiBuffer (midi, 0, numSamples, true);
                chain->process (buffer, midi);
            }

            if (auto* chain = owner.effectChain.load())
                chain->process (buffer, midi);
        }
        else
        {
            const auto previewState = readPreviewState();

            if (previewState.buffer != nullptr && previewState.playing)
                fillFromPreview (buffer, *previewState.buffer, previewState.sourceRate);
        }

        applyMasterGain (buffer);
    }

    //==============================================================================
    const juce::String getName() const override          { return "VST Runner Host"; }
    bool acceptsMidi() const override                    { return true; }
    bool producesMidi() const override                   { return false; }
    double getTailLengthSeconds() const override         { return 0.0; }
    int getNumPrograms() override                        { return 1; }
    int getCurrentProgram() override                     { return 0; }
    void setCurrentProgram (int) override                {}
    const juce::String getProgramName (int) override     { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}

    juce::AudioProcessorEditor* createEditor() override  { return nullptr; }
    bool hasEditor() const override                      { return false; }

    //==============================================================================
    enum class Mode { play, preview };

    void setMode (Mode newMode)
    {
        currentMode = newMode;

        if (newMode == Mode::play)
            stopPreview();
    }

    void requestPanic() { panicRequested = true; }

    struct PreviewState
    {
        std::shared_ptr<const juce::AudioBuffer<float>> buffer;
        double sourceRate = 0.0;
        bool playing = false;
    };

    PreviewState readPreviewState()
    {
        const juce::SpinLock::ScopedTryLockType lock (previewLock);

        if (! lock.isLocked())
            return {};

        return { previewBuffer, previewSourceRate, previewPlaying };
    }

    void setPreview (std::shared_ptr<const juce::AudioBuffer<float>> buffer, double sourceRate)
    {
        const juce::SpinLock::ScopedLockType lock (previewLock);
        previewBuffer = std::move (buffer);
        previewSourceRate = sourceRate > 0.0 ? sourceRate : 44100.0;
        previewPosition = 0.0;
        previewPlaying = false;
        publishPosition();
    }

    void startPreview()
    {
        const juce::SpinLock::ScopedLockType lock (previewLock);

        if (previewBuffer != nullptr && previewBuffer->getNumSamples() > 0)
        {
            if (previewPosition >= (double) previewBuffer->getNumSamples() - 1.0)
                previewPosition = 0.0;

            previewPlaying = true;
        }
    }

    void stopPreview()
    {
        const juce::SpinLock::ScopedLockType lock (previewLock);
        previewPlaying = false;
        publishPosition();
    }

    bool isPreviewPlaying() const { return previewPlaying.load(); }

    double getPreviewPositionSeconds() const
    {
        return publishedPositionSeconds.load();
    }

    double getPreviewLengthSeconds() const
    {
        const juce::SpinLock::ScopedLockType lock (previewLock);

        if (previewBuffer == nullptr || previewSourceRate <= 0.0)
            return 0.0;

        return (double) previewBuffer->getNumSamples() / previewSourceRate;
    }

    void setPreviewPositionSeconds (double seconds)
    {
        const juce::SpinLock::ScopedLockType lock (previewLock);

        if (previewBuffer == nullptr)
            return;

        const auto maxSamples = (double) juce::jmax (0, previewBuffer->getNumSamples() - 1);
        previewPosition = juce::jlimit (0.0, maxSamples, seconds * previewSourceRate);
        publishPosition();
    }

    void setGainTarget (float newGain, bool shouldMute)
    {
        gain.setTargetValue (shouldMute ? 0.0f : newGain);
    }

private:
    //==============================================================================
    void fillFromPreview (juce::AudioBuffer<float>& output,
                          const juce::AudioBuffer<float>& source,
                          double sourceRate)
    {
        const juce::SpinLock::ScopedLockType lock (previewLock);

        if (! previewPlaying || source.getNumSamples() < 2)
            return;

        const auto& buffer = source;
        const auto totalSamples = buffer.getNumSamples();
        const auto numOutputChannels = output.getNumChannels();
        const auto numSourceChannels = buffer.getNumChannels();
        const auto ratio = (sourceRate > 0.0 ? sourceRate : previewSourceRate)
                             / juce::jmax (1.0, currentSampleRate);

        auto position = previewPosition;

        for (int sample = 0; sample < output.getNumSamples(); ++sample)
        {
            const auto index = (int) std::floor (position);
            const auto frac = (float) (position - (double) index);

            if (index >= totalSamples - 1)
            {
                previewPosition = 0.0;
                previewPlaying = false;
                publishPosition();
                break;
            }

            for (int channel = 0; channel < numOutputChannels; ++channel)
            {
                const auto sourceChannel = juce::jmin (channel, numSourceChannels - 1);
                const auto* data = buffer.getReadPointer (sourceChannel);
                const auto value = data[index] + frac * (data[index + 1] - data[index]);
                output.setSample (channel, sample, value);
            }

            position += ratio;
        }

        previewPosition = position;
        publishPosition();

        if (previewPosition >= (double) totalSamples - 1.0)
        {
            previewPosition = 0.0;
            previewPlaying = false;
            publishPosition();
        }
    }

    void addPanicMessages (juce::MidiBuffer& midi)
    {
        for (int channel = 1; channel <= 16; ++channel)
        {
            midi.addEvent (juce::MidiMessage::allNotesOff (channel), 0);
            midi.addEvent (juce::MidiMessage::allSoundOff (channel), 0);
            midi.addEvent (juce::MidiMessage::controllerEvent (channel, 64, 0), 0);
        }
    }

    void applyMasterGain (juce::AudioBuffer<float>& buffer)
    {
        gain.setTargetValue (owner.muted.load() ? 0.0f : owner.masterGain.load());

        if (! gain.isSmoothing() && gain.getCurrentValue() == gain.getTargetValue())
        {
            buffer.applyGain (gain.getCurrentValue());
            return;
        }

        for (int sample = 0; sample < buffer.getNumSamples(); ++sample)
        {
            const auto value = gain.getNextValue();

            for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
                buffer.setSample (channel, sample, buffer.getSample (channel, sample) * value);
        }
    }

    void publishPosition()
    {
        publishedPositionSeconds = previewSourceRate > 0.0
                                     ? previewPosition / previewSourceRate
                                     : 0.0;
    }

    AudioEngine& owner;

    double currentSampleRate = 48000.0;
    int currentBlockSize = 512;
    juce::SmoothedValue<float> gain { 1.0f };

    std::atomic<bool> panicRequested { false };
    std::atomic<Mode> currentMode { Mode::play };

    juce::SpinLock previewLock;
    std::shared_ptr<const juce::AudioBuffer<float>> previewBuffer;
    double previewSourceRate = 44100.0;
    double previewPosition = 0.0;
    std::atomic<bool> previewPlaying { false };
    std::atomic<double> publishedPositionSeconds { 0.0 };
};

//==============================================================================
AudioEngine::AudioEngine (AppSettings& settingsIn)
    : settings (settingsIn)
{
    hostProcessor = std::make_unique<HostProcessor> (*this);
    deviceManager.addChangeListener (this);
}

AudioEngine::~AudioEngine()
{
    shutdown();
    deviceManager.removeChangeListener (this);
}

bool AudioEngine::initialise()
{
    if (initialised)
        return true;

    std::unique_ptr<juce::XmlElement> savedState;
    const auto savedXml = settings.getString (audioStateKey);

    if (savedXml.isNotEmpty())
        savedState = juce::parseXML (savedXml);

    juce::AudioDeviceManager::AudioDeviceSetup preferred;
    preferred.bufferSize = defaultBufferSize;

    const auto error = deviceManager.initialise (0, 2,
                                                 savedState.get(),
                                                 true,
                                                 {},
                                                 savedState == nullptr ? &preferred : nullptr);

    if (error.isNotEmpty())
        juce::Logger::writeToLog ("Audio device error: " + error);

    player.setProcessor (hostProcessor.get());
    deviceManager.addAudioCallback (&player);

    enableAllMidiInputs();

    initialised = true;
    return error.isEmpty();
}

void AudioEngine::shutdown()
{
    if (! initialised)
        return;

    hostProcessor->stopPreview();
    deviceManager.removeAudioCallback (&player);
    player.setProcessor (nullptr);

    if (auto* root = settings.getRoot())
    {
        if (auto xml = deviceManager.createStateXml())
        {
            root->setAttribute (audioStateKey, xml->toString());
        }
    }

    enabledMidiInputs.clear();
    deviceManager.closeAudioDevice();

    initialised = false;
}

void AudioEngine::setPlayChain (PluginChain* chain)
{
    playChain = chain;

    if (chain != nullptr && initialised)
        chain->prepare (getSampleRate(), getBlockSize());
}

void AudioEngine::setEffectChain (PluginChain* chain)
{
    effectChain = chain;

    if (chain != nullptr && initialised)
        chain->prepare (getSampleRate(), getBlockSize());
}

void AudioEngine::setMasterGain (float gain)
{
    masterGain = juce::jlimit (0.0f, 2.0f, gain);
}

void AudioEngine::setMuted (bool shouldMute)
{
    muted = shouldMute;
}

void AudioEngine::panic()
{
    keyboardState.allNotesOff (0);
    hostProcessor->requestPanic();
}

void AudioEngine::setPlayMode()
{
    hostProcessor->setMode (HostProcessor::Mode::play);
}

void AudioEngine::setPreviewMode()
{
    hostProcessor->setMode (HostProcessor::Mode::preview);
}

void AudioEngine::startPreview (std::shared_ptr<const juce::AudioBuffer<float>> buffer,
                                double sourceSampleRate)
{
    hostProcessor->setMode (HostProcessor::Mode::preview);
    hostProcessor->setPreview (std::move (buffer), sourceSampleRate);
    hostProcessor->startPreview();
}

void AudioEngine::stopPreview()
{
    hostProcessor->stopPreview();
}

bool AudioEngine::isPreviewPlaying() const
{
    return hostProcessor->isPreviewPlaying();
}

double AudioEngine::getPreviewPositionSeconds() const
{
    return hostProcessor->getPreviewPositionSeconds();
}

double AudioEngine::getPreviewLengthSeconds() const
{
    return hostProcessor->getPreviewLengthSeconds();
}

void AudioEngine::setPreviewPositionSeconds (double seconds)
{
    hostProcessor->setPreviewPositionSeconds (seconds);
}

double AudioEngine::getSampleRate() const
{
    if (auto* device = deviceManager.getCurrentAudioDevice())
        return device->getCurrentSampleRate();

    return 48000.0;
}

int AudioEngine::getBlockSize() const
{
    if (auto* device = deviceManager.getCurrentAudioDevice())
        return device->getCurrentBufferSizeSamples();

    return defaultBufferSize;
}

juce::String AudioEngine::getDeviceDescription() const
{
    if (auto* device = deviceManager.getCurrentAudioDevice())
    {
        juce::String description;
        const auto typeName = deviceManager.getCurrentAudioDeviceType();

        const auto separator = juce::String::fromUTF8 ("  \xc2\xb7  ");

        if (typeName.isNotEmpty())
            description << typeName << separator;

        description << device->getName()
                    << separator << juce::String (device->getCurrentSampleRate() / 1000.0, 1) << " kHz"
                    << separator << juce::String (device->getCurrentBufferSizeSamples()) << " samples";

        return description;
    }

    return "No audio device";
}

void AudioEngine::enableAllMidiInputs()
{
    for (const auto& device : juce::MidiInput::getAvailableDevices())
    {
        if (! deviceManager.isMidiInputDeviceEnabled (device.identifier))
            deviceManager.setMidiInputDeviceEnabled (device.identifier, true);

        deviceManager.addMidiInputDeviceCallback (device.identifier, &player);
        enabledMidiInputs.addIfNotAlreadyThere (device.identifier);
    }
}

void AudioEngine::saveState (juce::XmlElement& parent) const
{
    if (auto xml = deviceManager.createStateXml())
        parent.setAttribute (audioStateKey, xml->toString());
}

void AudioEngine::changeListenerCallback (juce::ChangeBroadcaster*)
{
    sendChangeMessage();
}
