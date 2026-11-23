# do we stay mute

*or raise our voice?*

A personal guitar tone workstation for the Hotone Ampero One. The project is in the M0 hardware-verification stage described in [ROADMAP.md](ROADMAP.md), with product and architecture details in [DESIGNE.md](DESIGNE.md).

## Build (Windows)

Requires CMake 3.20+ and a C++20 compiler. From a developer shell:

```powershell
cmake -S . -B build
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
```

The `dwsm_core` library is portable C++ and does not depend on Qt or hardware libraries. Hardware protocol commands, preset writes, and automated reamping remain unavailable until verified on the actual device and firmware.

The core now includes a typed `TonePreset` model and firmware-scoped `EngineCapabilities` validation. Local presets, a live edit buffer, and verified device-stored slots have separate location types. Device-write validation rejects an unverified engine/firmware registry, unknown slots/models/parameters, illegal values, incomplete snapshots, and write operations whose capability has not been verified. The current Ampero One V1.2 registry is deliberately empty; the passing validation fixture is a synthetic test engine, not a device command mapping.

On Windows, `build/Debug/device_probe.exe --json` lists MIDI inputs and outputs without opening them or sending messages. See [protocol evidence](docs/AMPERO_PROTOCOL.md) before treating a listed port as Ampero control support.

With an Ampero One connected, `build/Debug/device_probe.exe --check-open-ampero` checks that the uniquely named MIDI input and output can each be opened and closed. It does not start receiving or send any MIDI data.

`build/Debug/midi_capture.exe --seconds 10` passively listens on the uniquely named Ampero MIDI input for a bounded interval. It prints event counts, short messages and only a 16-byte SysEx prefix; it sends nothing. Keep any more detailed device traces private.

`build/Debug/audio_probe.exe --json` lists Windows legacy audio inputs and outputs. It does not play or record audio, and its format mask is not proof of ASIO support or a working USB reamp route.

`build/Debug/audio_capture.exe --seconds 10 --out build/ampero-input-test.wav` records the uniquely named Ampero One USB audio input as stereo PCM16, preferring 48 kHz and falling back to 44.1 kHz. It reports duration, peak, RMS and clipped samples per channel, and refuses to overwrite a file. This checks input capture only; it does not play a DI through the pedal or establish a reamp route.

For a time-sensitive playing test, run the command **yourself in a local terminal** with `--arm` appended. The program waits for Enter, shows a local three-second countdown, then starts capture. Use the terminal's `RECORDING NOW` and `Recording stopped` messages as the timing cues; chat messages from the agent are not synchronized to audio capture.

`build/Debug/wav_probe.exe path/to/clean-di.wav` checks a RIFF/WAVE file's encoding, channels, sample rate, frame count, and duration without loading its audio into memory. The current inspector accepts integer PCM (8/16/24/32-bit) and 32-bit IEEE float; other encodings need separate support.

`build/Debug/wav_levels.exe path/to/recording.wav [--baseline path/to/quiet.wav]` streams a 16-bit PCM WAV and reports peak/RMS in dBFS, DC offset, full-scale samples, and stereo correlation. A quiet baseline also shows its RMS and the recording-to-baseline level difference. Record the baseline with the **same input routing and gain** as the recording; this difference is not a calibrated signal-to-noise ratio. The tool does not play audio or access the pedal.

`build/Debug/wav_split.exe path/to/stereo.wav path/to/new-left.wav path/to/new-right.wav` extracts the exact left and right samples into separate mono PCM16 WAVs. It is useful after a manual `Dry`/`Effect` recording, where the left output is the selected dry channel and the right output is the selected effected channel. It does not infer channel roles from audio, change the source, access hardware, or overwrite output files.

Audio recordings and device dumps are ignored by Git by default. Keep your own backup of any expendable test preset before hardware experiments.
