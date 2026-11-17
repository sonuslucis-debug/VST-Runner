#pragma once

#include <JuceHeader.h>
#include <functional>

class PluginChain;

class FileRenderer
{
public:
    struct LoadedFile
    {
        juce::AudioBuffer<float> buffer;
        double sampleRate = 44100.0;
        juce::String error;
        juce::String formatName;

        bool isValid() const { return error.isEmpty() && buffer.getNumSamples() > 0; }
        double getLengthSeconds() const { return sampleRate > 0.0 ? (double) buffer.getNumSamples() / sampleRate : 0.0; }
    };

    static LoadedFile load (const juce::File& file);

    static bool renderThroughChain (const juce::AudioBuffer<float>& input,
                                    double inputSampleRate,
                                    double targetSampleRate,
                                    PluginChain& chain,
                                    juce::AudioBuffer<float>& output,
                                    juce::String& error,
                                    const std::function<bool()>& shouldCancel = {},
                                    const std::function<void (float)>& progress = {});

    static bool writeWav (const juce::AudioBuffer<float>& buffer,
                          double sampleRate,
                          int bitDepth,
                          const juce::File& file,
                          juce::String& error);

    static juce::File makeOutputFile (const juce::File& input, const juce::File& folder);
    static juce::String getSupportedExtensions();

private:
    static bool resample (const juce::AudioBuffer<float>& input,
                          double inputSampleRate,
                          double outputSampleRate,
                          juce::AudioBuffer<float>& output);
};
