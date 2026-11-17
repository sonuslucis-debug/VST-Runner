#include "SelfTest.h"
#include "AppSettings.h"
#include "FileRenderer.h"
#include "PluginDatabase.h"
#include "PluginSlot.h"

#include <algorithm>
#include <cmath>

namespace
{
    constexpr double testSampleRate = 48000.0;
    constexpr int testBlockSize = 512;

    juce::String testOnePlugin (PluginDatabase& database, const juce::PluginDescription& description)
    {
        juce::String report;
        report << description.name << " [" << description.pluginFormatName << "]\n";

        PluginSlot slot (database, description, description.isInstrument);
        juce::String error;

        if (! slot.load (testSampleRate, testBlockSize, error))
            return report + "  LOAD FAILED: " + error + "\n";

        juce::AudioBuffer<float> buffer (2, testBlockSize);
        juce::MidiBuffer midi;
        float peak = 0.0f;

        for (int block = 0; block < 8; ++block)
        {
            buffer.clear();

            for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
                for (int sample = 0; sample < buffer.getNumSamples(); ++sample)
                    buffer.setSample (channel, sample, juce::Random::getSystemRandom().nextFloat() * 0.2f - 0.1f);

            midi.clear();

            if (description.isInstrument)
            {
                if (block == 0)
                {
                    midi.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 0);
                    midi.addEvent (juce::MidiMessage::noteOn (1, 64, (juce::uint8) 100), 0);
                    midi.addEvent (juce::MidiMessage::noteOn (1, 67, (juce::uint8) 100), 0);
                }
            }

            slot.process (buffer, midi);
            peak = juce::jmax (peak, buffer.getMagnitude (0, buffer.getNumSamples()));
        }

        const auto state = slot.getState();

        juce::String stateReport = "n/a";

        if (state.getSize() > 0)
            stateReport = slot.setState (state) ? "ok" : "rejected";

        report << "  LOAD OK"
               << "  peak=" << juce::String (peak, 4)
               << "  latency=" << slot.getLatencySamples()
               << "  state=" << stateReport << "\n";

        if (description.isInstrument)
        {
            midi.clear();
            midi.addEvent (juce::MidiMessage::allNotesOff (1), 0);
            buffer.clear();
            slot.process (buffer, midi);
        }

        slot.unload();
        return report;
    }

    juce::String testOfflineRender (PluginDatabase& database)
    {
        juce::String report;
        report << "Offline render test (ValhallaSupermassive, 44.1k -> 48k)\n";

        juce::AudioFormatManager formats;
        formats.registerBasicFormats();

        report << "  Decoders:";

        for (int i = 0; i < formats.getNumKnownFormats(); ++i)
            report << " " << formats.getKnownFormat (i)->getFormatName();

        report << "\n";

        const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory);
        const auto inputFile = folder.getChildFile ("vst-runner-selftest-input.wav");
        const auto outputFile = folder.getChildFile ("vst-runner-selftest-output.wav");

        juce::AudioBuffer<float> tone (2, (int) (44100 * 2));

        for (int channel = 0; channel < 2; ++channel)
        {
            auto* data = tone.getWritePointer (channel);

            for (int sample = 0; sample < tone.getNumSamples(); ++sample)
                data[sample] = 0.3f * std::sin (juce::MathConstants<float>::twoPi
                                                * (channel == 0 ? 440.0f : 550.0f)
                                                * (float) sample / 44100.0f);
        }

        juce::String error;

        if (! FileRenderer::writeWav (tone, 44100.0, 24, inputFile, error))
            return report + "  FAILED writing source WAV: " + error + "\n";

        const auto loaded = FileRenderer::load (inputFile);

        if (! loaded.isValid())
            return report + "  FAILED loading source WAV: " + loaded.error + "\n";

        report << "  Loaded: " << juce::String (loaded.getLengthSeconds(), 3) << " s, "
               << (int) loaded.buffer.getNumSamples() << " samples, "
               << loaded.sampleRate << " Hz\n";

        const juce::PluginDescription* valhalla = nullptr;

        for (const auto& description : database.getPlugins())
        {
            if (description.name.equalsIgnoreCase ("ValhallaSupermassive"))
            {
                valhalla = &description;
                break;
            }
        }

        if (valhalla == nullptr)
            return report + "  FAILED: ValhallaSupermassive not in cache\n";

        PluginChain chain;
        auto slot = std::make_unique<PluginSlot> (database, *valhalla, false);

        if (! slot->load (48000.0, testBlockSize, error))
            return report + "  FAILED loading Valhalla: " + error + "\n";

        chain.add (std::move (slot));

        juce::AudioBuffer<float> rendered;

        if (! FileRenderer::renderThroughChain (loaded.buffer, loaded.sampleRate, 48000.0,
                                                chain, rendered, error))
            return report + "  FAILED render: " + error + "\n";

        const auto expected = (int) std::llround ((double) loaded.buffer.getNumSamples() * 48000.0 / 44100.0);
        const auto peak = rendered.getMagnitude (0, rendered.getNumSamples());

        report << "  Rendered: " << (int) rendered.getNumSamples() << " samples (expected ~"
               << expected << "), peak=" << juce::String (peak, 4) << "\n";

        if (std::abs (rendered.getNumSamples() - expected) > 2)
            report << "  FAILED: unexpected rendered length\n";

        if (peak <= 0.0001f)
            report << "  FAILED: rendered audio is silent\n";

        if (! FileRenderer::writeWav (rendered, 48000.0, 32, outputFile, error))
            return report + "  FAILED writing rendered WAV: " + error + "\n";

        const auto reloaded = FileRenderer::load (outputFile);

        report << "  Re-loaded rendered WAV: "
               << (reloaded.isValid() ? "ok" : ("FAILED: " + reloaded.error))
               << " (" << (int) reloaded.buffer.getNumSamples() << " samples, "
               << reloaded.sampleRate << " Hz)\n";

        chain.clear();
        return report;
    }

    juce::File findSmallestFileWithExtension (const juce::String& extension)
    {
        juce::StringArray roots;
        roots.add (juce::File::getSpecialLocation (juce::File::userMusicDirectory).getFullPathName());
        roots.add (juce::File::getSpecialLocation (juce::File::userDesktopDirectory).getFullPathName());

        juce::Array<juce::File> found;

        for (const auto& root : roots)
        {
            const juce::File folder { root };

            if (folder.isDirectory())
                folder.findChildFiles (found, juce::File::findFiles, true, "*." + extension);
        }

        if (found.isEmpty())
            return {};

        std::sort (found.begin(), found.end(),
                   [] (const juce::File& a, const juce::File& b)
                   {
                       return a.getSize() < b.getSize();
                   });

        return found.getFirst();
    }

    juce::String testCompressedDecode()
    {
        juce::String report;
        report << "Compressed input decode test\n";

        bool foundAny = false;

        for (const auto& extension : juce::StringArray { "mp3", "flac" })
        {
            const auto file = findSmallestFileWithExtension (extension);

            if (file == juce::File())
            {
                report << "  " << extension.toUpperCase() << ": no sample file found, skipped\n";
                continue;
            }

            foundAny = true;

            const auto loaded = FileRenderer::load (file);

            report << "  " << extension.toUpperCase() << ": " << file.getFileName() << "\n";

            if (! loaded.isValid())
            {
                report << "    FAILED: " << loaded.error << "\n";
                continue;
            }

            auto peak = 0.0f;

            for (int channel = 0; channel < loaded.buffer.getNumChannels(); ++channel)
                peak = juce::jmax (peak, loaded.buffer.getMagnitude (channel, 0,
                                                                    loaded.buffer.getNumSamples()));

            report << "    " << loaded.formatName
                   << ", " << loaded.buffer.getNumChannels() << " ch"
                   << ", " << juce::String (loaded.sampleRate, 0) << " Hz"
                   << ", " << juce::String (loaded.getLengthSeconds(), 2) << " s"
                   << ", peak=" << juce::String (peak, 4) << "\n";

            if (peak <= 0.0001f)
                report << "    FAILED: decoded audio is silent\n";

            // An empty chain must pass the decoded audio straight through.
            juce::AudioBuffer<float> rendered;
            juce::String error;
            PluginChain emptyChain;

            if (! FileRenderer::renderThroughChain (loaded.buffer, loaded.sampleRate, 48000.0,
                                                    emptyChain, rendered, error))
            {
                report << "    FAILED passthrough render: " << error << "\n";
                continue;
            }

            const auto expected = (int) std::llround ((double) loaded.buffer.getNumSamples()
                                                      * 48000.0 / loaded.sampleRate);
            const auto outPeak = rendered.getMagnitude (0, rendered.getNumSamples());

            report << "    Passthrough render: " << (int) rendered.getNumSamples()
                   << " samples (expected ~" << expected << ")"
                   << ", peak=" << juce::String (outPeak, 4) << "\n";

            if (std::abs (rendered.getNumSamples() - expected) > 2)
                report << "    FAILED: passthrough length mismatch\n";

            if (outPeak <= 0.0001f)
                report << "    FAILED: passthrough render is silent\n";
        }

        if (! foundAny)
            report << "  No compressed samples available on this machine\n";

        return report;
    }

    juce::String testSessionRoundTrip (PluginDatabase& database)
    {
        juce::String report;
        report << "Session round-trip test (Vital)\n";

        const juce::PluginDescription* vital = nullptr;

        for (const auto& description : database.getPlugins())
        {
            if (description.name.equalsIgnoreCase ("Vital"))
            {
                vital = &description;
                break;
            }
        }

        if (vital == nullptr)
            return report + "  FAILED: Vital not in cache\n";

        juce::String error;
        PluginChain source;
        auto slot = std::make_unique<PluginSlot> (database, *vital, true);

        if (! slot->load (testSampleRate, testBlockSize, error))
            return report + "  FAILED loading Vital: " + error + "\n";

        source.add (std::move (slot));

        juce::XmlElement session ("SESSION");
        source.saveToXml (session);

        PluginChain restored;
        const auto loadOk = restored.loadFromXml (session, database, testSampleRate, testBlockSize, error);

        report << "  Saved " << source.size() << " slot(s), restored " << restored.size()
               << " slot(s), loadOk=" << (loadOk ? "yes" : "no");

        if (error.isNotEmpty())
            report << ", error: " << error;

        report << "\n";

        auto* loadedSlot = restored.get (0);

        if (loadedSlot == nullptr)
            return report + "  FAILED: no slot restored\n";

        juce::AudioBuffer<float> buffer (2, testBlockSize);
        juce::MidiBuffer midi;
        float peak = 0.0f;

        for (int block = 0; block < 6; ++block)
        {
            buffer.clear();
            midi.clear();

            if (block == 0)
                midi.addEvent (juce::MidiMessage::noteOn (1, 57, (juce::uint8) 100), 0);

            restored.processOffline (buffer, midi);
            peak = juce::jmax (peak, buffer.getMagnitude (0, buffer.getNumSamples()));
        }

        report << "  Restored chain peak=" << juce::String (peak, 4) << "\n";

        if (peak <= 0.0001f)
            report << "  FAILED: restored chain produced no audio\n";

        source.clear();
        restored.clear();
        return report;
    }
}

juce::String runPluginSelfTest()
{
    juce::String report;
    report << "VST Runner plugin self-test\n"
           << "==========================\n\n";

    AppSettings settings;
    PluginDatabase database (settings);
    const auto plugins = database.getPlugins();

    report << "Cached plugins: " << (int) plugins.size() << "\n\n";

    const juce::StringArray required { "ValhallaSupermassive", "Pigments", "Vital" };

    for (const auto& wanted : required)
    {
        const juce::PluginDescription* found = nullptr;

        for (const auto& description : plugins)
        {
            if (description.name.equalsIgnoreCase (wanted))
            {
                found = &description;
                break;
            }
        }

        if (found == nullptr)
        {
            report << wanted << ": NOT FOUND in the plugin cache\n\n";
            continue;
        }

        report << testOnePlugin (database, *found) << "\n";
    }

    report << testCompressedDecode() << "\n";
    report << testOfflineRender (database) << "\n";
    report << testSessionRoundTrip (database) << "\n";
    return report;
}
