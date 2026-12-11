# VST Runner

A lightweight Windows standalone VST3 host with two modes:

- **Play** — load one VST3 instrument, play it from MIDI or the on-screen keyboard,
  and run it through a serial VST3 effect chain.
- **Process** — load a WAV, AIFF, MP3 or FLAC file, run it through a serial VST3
  effect chain, preview the result and render a new WAV file.

Built with JUCE 8 and C++20 for Windows 10/11 x64. 64-bit VST3 only.

## Download

Ready-to-run Windows x64 builds are published on the
[Releases](https://github.com/sonuslucis-debug/VST-Runner/releases) page.
Unzip the archive and run `VST Runner.exe`; no installer is required.

## Building

Requirements:

- Windows 10/11 x64
- Visual Studio 2022/2026 with the Desktop C++ workload (MSVC x64)
- CMake 3.22 or newer

JUCE 8.0.15 is expected at `third_party/JUCE`. If it is missing:

```
git clone --branch 8.0.15 https://github.com/juce-framework/JUCE.git third_party/JUCE
```

Configure and build:

```
cmake -S . -B build -G "Visual Studio 18 2026" -A x64
cmake --build build --config Release --parallel
```

The executable is written to:

```
build/VSTRunner_artefacts/Release/VST Runner.exe
```

## Running

The app is portable. Settings are stored in `VST Runner.settings.xml` next to the
executable. If that folder is not writable, settings fall back to
`%APPDATA%\VST Runner`.

### Play mode

1. Click **Load Instrument** and pick a VST3 instrument.
2. Use **Open Editor** for the plugin's own interface.
3. Play with a connected MIDI keyboard or the on-screen keyboard.
4. Click **Add Effect** to build the serial effect chain (top to bottom).
5. Adjust **Master** gain, use **Mute** or **Panic** when needed.
6. **Save Session** / **Load Session** store the instrument, its state, the effect
   chain and the master settings in a `.vstrunner` file.

### Process mode

1. Drop a WAV, AIFF, MP3 or FLAC file onto the window (or use **Load audio file...**).
2. Add effects with **Add Effect**.
3. Choose the output sample rate and bit depth (16-bit PCM, 24-bit PCM or
   32-bit float).
4. **Preview** renders the file through the chain and plays it. **Stop** ends
   playback.
5. **Render WAV** writes a new file. **Save to:** writes next to the source file
   or into the chosen folder (default `Music\VST Runner Output`). The source file
   is never overwritten; an existing output name gets a numeric suffix.
   **Open output folder** reveals the target folder.

Rendering runs on a background thread with progress and **Cancel**. Plugin
latency is trimmed from the rendered file.

### Settings

- **Audio and MIDI** — choose ASIO or WASAPI, output device, sample rate, buffer
  size and MIDI inputs. The initial default buffer size is 256 samples.
- **Plugin folders** — add extra VST3 folders, remove them, and rescan. Scanning
  always covers the standard VST3 locations plus the folders listed here.

Scanning runs in a separate process, so a misbehaving plugin cannot take down the
main window. Playback and rendering happen in-process.

## Notes and limits

- 64-bit VST3 only; VST2 and 32-bit plugins are not supported.
- MP3 is supported as input only.
- Process mode accepts files up to 20 minutes.
- Scanning checks each top-level `.vst3` bundle in the configured folders.
- If a plugin crashes during playback, the app cannot recover; the scanner
  process only isolates scanning.

## Diagnostics

A hidden self-test checks instantiation, processing, state save/restore, offline
rendering and session serialization for the plugins used during development:

```
"VST Runner.exe" --selftest
```

The report is written to `%TEMP%\vst-runner-selftest.txt`.

## License

Released under the [MIT License](LICENSE). VST Runner is not affiliated with
Steinberg or the VST3 SDK; VST is a trademark of Steinberg Media Technologies
GmbH.
