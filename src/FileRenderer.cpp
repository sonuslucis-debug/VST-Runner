#include "FileRenderer.h"
#include "PluginSlot.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace
{
    constexpr int renderBlockSize = 512;

    juce::AudioFormatManager& getFormatManager()
    {
        static juce::AudioFormatManager manager;
        static bool registered = false;

        if (! registered)
        {
            manager.registerBasicFormats();
            registered = true;
        }

        return manager;
    }
}

//==============================================================================
FileRenderer::LoadedFile FileRenderer::load (const juce::File& file)
{
    LoadedFile result;

    if (! file.existsAsFile())
    {
        result.error = "The file does not exist.";
        return result;
    }

    std::unique_ptr<juce::AudioFormatReader> reader (getFormatManager().createReaderFor (file));

    if (reader == nullptr)
    {
        result.error = "Unsupported or unreadable audio file.";
        return result;
    }

    if (reader->lengthInSamples <= 0 || reader->numChannels == 0)
    {
        result.error = "The file contains no audio.";
        return result;
    }

    // Keep memory in check for very long files (roughly 20 minutes of stereo float audio).
    constexpr juce::int64 maxSamples = 48000LL * 60 * 20;

    if (reader->lengthInSamples > maxSamples)
    {
        result.error = "The file is too long for Process mode (20 minute limit).";
        return result;
    }

    const auto numChannels = juce::jlimit (1, 2, (int) reader->numChannels);

    result.sampleRate = reader->sampleRate;
    result.formatName = reader->getFormatName();
    result.buffer.setSize (numChannels, (int) reader->lengthInSamples);

    if (! reader->read (&result.buffer, 0, (int) reader->lengthInSamples, 0, true, true))
    {
        result.error = "The file could not be decoded.";
        result.buffer.setSize (0, 0);
    }

    return result;
}

bool FileRenderer::resample (const juce::AudioBuffer<float>& input,
                             double inputSampleRate,
                             double outputSampleRate,
                             juce::AudioBuffer<float>& output)
{
    if (inputSampleRate <= 0.0 || outputSampleRate <= 0.0 || input.getNumSamples() <= 0)
        return false;

    const auto outLength = (int) std::llround ((double) input.getNumSamples()
                                                * outputSampleRate / inputSampleRate);

    if (outLength <= 0)
        return false;

    output.setSize (input.getNumChannels(), outLength);
    output.clear();

    if (std::abs (inputSampleRate - outputSampleRate) < 0.01)
    {
        for (int channel = 0; channel < input.getNumChannels(); ++channel)
            output.copyFrom (channel, 0, input, channel, 0, juce::jmin (outLength, input.getNumSamples()));

        return true;
    }

    const auto ratio = inputSampleRate / outputSampleRate;

    // Pad the source so the interpolation kernel never reads out of bounds.
    const int padding = 64;
    juce::AudioBuffer<float> padded (input.getNumChannels(), input.getNumSamples() + padding);
    padded.clear();

    for (int channel = 0; channel < input.getNumChannels(); ++channel)
        padded.copyFrom (channel, 0, input, channel, 0, input.getNumSamples());

    for (int channel = 0; channel < input.getNumChannels(); ++channel)
    {
        juce::LagrangeInterpolator interpolator;
        interpolator.reset();

        int consumed = 0;
        int produced = 0;
        const auto* source = padded.getReadPointer (channel);
        auto* destination = output.getWritePointer (channel);

        while (produced < outLength)
        {
            const auto chunk = juce::jmin (512, outLength - produced);

            if (consumed >= padded.getNumSamples() - 1)
                break;

            const auto used = interpolator.process (ratio, source + consumed, destination + produced, chunk);
            consumed += juce::jmax (1, used);
            produced += chunk;
        }
    }

    return true;
}

bool FileRenderer::renderThroughChain (const juce::AudioBuffer<float>& input,
                                       double inputSampleRate,
                                       double targetSampleRate,
                                       PluginChain& chain,
                                       juce::AudioBuffer<float>& output,
                                       juce::String& error,
                                       const std::function<bool()>& shouldCancel,
                                       const std::function<void (float)>& progress)
{
    output.setSize (0, 0);

    if (input.getNumSamples() <= 0)
    {
        error = "There is no audio to render.";
        return false;
    }

    juce::AudioBuffer<float> resampled;

    if (! resample (input, inputSampleRate, targetSampleRate, resampled))
    {
        error = "The audio could not be resampled.";
        return false;
    }

    const auto totalSamples = resampled.getNumSamples();
    const auto numChannels = juce::jmax (1, resampled.getNumChannels());

    output.setSize (numChannels, totalSamples);
    output.clear();

    chain.prepare (targetSampleRate, renderBlockSize);

    int latency = 0;

    for (auto* slot : chain.getSlots())
        latency += slot->getLatencySamples();

    juce::AudioBuffer<float> working (numChannels, renderBlockSize);
    juce::MidiBuffer midi;
    int position = 0;

    while (position < totalSamples)
    {
        if (shouldCancel != nullptr && shouldCancel())
        {
            chain.releaseResources();
            output.setSize (0, 0);
            error = "Rendering cancelled.";
            return false;
        }

        const auto block = juce::jmin (renderBlockSize, totalSamples - position);
        working.clear();

        for (int channel = 0; channel < numChannels; ++channel)
            working.copyFrom (channel, 0, resampled, channel, position, block);

        chain.processOffline (working, midi);

        for (int channel = 0; channel < numChannels; ++channel)
            output.copyFrom (channel, position, working, channel, 0, block);

        position += block;

        if (progress != nullptr)
            progress ((float) position / (float) totalSamples);
    }

    chain.releaseResources();

    if (latency > 0 && latency < totalSamples)
    {
        for (int channel = 0; channel < numChannels; ++channel)
        {
            auto* data = output.getWritePointer (channel);
            std::memmove (data,
                          data + latency,
                          (size_t) (totalSamples - latency) * sizeof (float));
            std::memset (data + totalSamples - latency, 0, (size_t) latency * sizeof (float));
        }
    }

    return true;
}

bool FileRenderer::writeWav (const juce::AudioBuffer<float>& buffer,
                             double sampleRate,
                             int bitDepth,
                             const juce::File& file,
                             juce::String& error)
{
    if (buffer.getNumSamples() <= 0 || buffer.getNumChannels() <= 0)
    {
        error = "There is nothing to write.";
        return false;
    }

    if (file.existsAsFile() && ! file.deleteFile())
    {
        error = "The output file could not be replaced.";
        return false;
    }

    std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();

    if (stream == nullptr)
    {
        error = "The output file could not be created. Check the folder permissions.";
        return false;
    }

    juce::WavAudioFormat format;
    auto options = juce::AudioFormatWriterOptions{}
                       .withSampleRate (sampleRate)
                       .withNumChannels (buffer.getNumChannels())
                       .withBitsPerSample (bitDepth == 32 ? 32 : bitDepth)
                       .withQualityOptionIndex (0);

    if (bitDepth == 32)
        options = options.withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);

    auto writer = format.createWriterFor (stream, options);

    if (writer == nullptr)
    {
        error = "A WAV writer could not be created for the selected bit depth.";
        return false;
    }

    const auto ok = writer->writeFromAudioSampleBuffer (buffer, 0, buffer.getNumSamples());
    writer.reset();

    if (! ok)
    {
        error = "Writing the WAV file failed.";
        return false;
    }

    return true;
}

juce::File FileRenderer::makeOutputFile (const juce::File& input, const juce::File& folder)
{
    const auto baseName = input.getFileNameWithoutExtension() + " - processed";

    auto candidate = folder.getChildFile (baseName + ".wav");
    int counter = 2;

    while (candidate.existsAsFile() || candidate == input)
    {
        candidate = folder.getChildFile (baseName + " " + juce::String (counter) + ".wav");
        ++counter;
    }

    return candidate;
}

juce::String FileRenderer::getSupportedExtensions()
{
    return "*.wav;*.aif;*.aiff;*.mp3;*.flac";
}
