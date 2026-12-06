# do we stay mute

*or raise our voice?*

A personal guitar tone workstation for the Hotone Ampero One. The project is in the M0 hardware-verification stage described in [ROADMAP.md](ROADMAP.md), with product and architecture details in [DESIGNE.md](DESIGNE.md).

See [implementation status](docs/IMPLEMENTATION_STATUS.md) for which milestone pieces are working locally and which still need real-device verification.
The [offline scope audit](docs/OFFLINE_SCOPE.md) maps the remaining roadmap gates to the hardware, listening, or live UI evidence they require.

## Build (Windows)

Requires CMake 3.20+, a C++20 compiler, and Qt 6.7+ Core, Sql (with the QSQLITE driver), Widgets, and Concurrent. Set `CMAKE_PREFIX_PATH` to the installed Qt 6 prefix if CMake cannot find it. On this development PC, the tested prefix is `D:/ziqian/LibPack-1.0.0-v3.0.0-Release`. From a developer shell:

```powershell
cmake -S . -B build -DCMAKE_PREFIX_PATH="path/to/Qt6/prefix"
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
```

The `dwsm_core` library is portable C++ and does not depend on Qt or hardware libraries. The V2.0 USB reamp audio path has been verified with a manually selected preset; automated preset control and preset-driven matching still require validated device commands and read-back.

The core now includes a typed `TonePreset` model and firmware-scoped `EngineCapabilities` validation. Local presets, a live edit buffer, and verified device-stored slots have separate location types. Device-write validation rejects an unverified engine/firmware registry, unknown slots/models/parameters, illegal values, incomplete snapshots, and write operations whose capability has not been verified. No Ampero One firmware registry has validated write mappings; the passing validation fixture is a synthetic test engine, not a device command mapping.

`build/Debug/preset_json.exe validate path/to/preset.json` checks a local schema v1 preset. `preset_json format path/to/preset.json path/to/new.json` writes a canonical copy without overwriting an existing file. See [preset format](docs/PRESET_FORMAT.md). This JSON service uses Qt Core; `dwsm_core` remains Qt-free.

The Qt Sql `ToneLibrary` service persists local presets in SQLite with WAL journaling and a revision snapshot on every successful save. It validates presets before writing, updates a preset and its tags in one transaction, can load a previous revision, and rejects databases with a newer schema version. A test closes and reopens the file to verify persistence.

The library service also supports editing by saving a revised preset, duplication under a new ID, notes and tags from the preset, a separate favorite flag, case-insensitive search across names/notes/tags, and restoration of an older snapshot as a **new** revision. These are local-only operations; they never imply a hardware slot was saved.

The tone editor's **Revert unsaved edits** action reloads the latest saved local revision after an explicit discard confirmation. It restores name, tags, notes, module order and bypass states, and existing raw parameter values; it does not create a new revision or touch a device slot.

SQLite schema v2 adds local rehearsal setlists. A setlist stores ordered song/section entries, their local preset IDs, notes, and optional planned hardware slot labels. Saves are transactional, reject missing presets and conflicting mappings of one slot to different presets, and migrate existing v1 libraries. The slot labels are local planning data until actual device slot IDs and writes are verified.

The desktop library's **Setlists** dialog creates a rehearsal list, adds song sections linked to local presets, reorders or removes entries, and saves the plan. Unsaved changes prompt before switching lists or closing. The planned slot labels do not imply that the pedal contains those presets.

`library_cli <db.sqlite> backup <new-backup.sqlite>` and the desktop library's **Export library backup** action create a consistent SQLite snapshot without overwriting an existing file. The desktop export runs on a worker connection. The backup includes local presets, revisions, favorites, tags, setlists, and WAVs explicitly attached to a preset; the automated test reopens the exported file. Unattached audio WAVs in `build/` are external files and are not included.

SQLite schema v3 and the library's **Audio sources** dialog store reference, DI, or candidate WAV attachments with notes inside the local database. Import validates the WAV and a 64 MiB limit; export verifies its SHA-256 and refuses to overwrite an existing file. Removing an attachment requires confirmation. The actual audio bytes survive closing and reopening the library and a portable backup.

SQLite schema v5 adds `ToneProject` records and append-only candidate history in the library service. A project can link reference and DI attachments; each candidate points to an exact saved preset revision, an optional candidate WAV, metric profile, component distances (including reference attack density), original level difference, and a `keep` / `retry` / `undecided` decision. Role checks, foreign keys, and finite-score validation reject inconsistent records. A reopen and portable-backup test verifies the complete history. The desktop library opens a local project dialog for project metadata, attached reference/DI selection, candidate history, and keep/retry decisions. Given attached reference and candidate wet WAVs, it scores them offline on a worker and records the result against a user-confirmed exact preset revision. The attached WAV's actual hardware provenance cannot be verified by this software; this does not imply the hardware generated any candidate.

**Archive this project** creates a new standalone folder with `project.json`, every linked and integrity-checked WAV, each exact preset revision referenced by the candidate history, and the current revisions needed by linked audio sources. It refuses to overwrite a destination and writes through a temporary sibling folder before finalizing. **Import project archive** validates paths, WAV hashes, preset snapshots, and references before restoring the records into a local library in one transaction. Existing record IDs and archives above 256 MiB are rejected; use a fresh library for restoration of an archive exported from the same library.

**Continue from here** on a candidate creates a new editable local preset from that candidate's saved revision, even when the source preset has newer revisions. The original history and device state remain untouched.

For an attached PCM16 WAV, **Measure levels** reports each channel's RMS and peak in dBFS plus full-scale sample counts. The numeric analysis runs on a worker after the attachment's size and SHA-256 are checked. Compare preset levels only when the recordings used the same DI, routing, and gain settings; digital RMS alone does not establish equal perceived loudness or a safe hardware output level.

The desktop library's **Compare revisions** action shows changed JSON paths and exact before/after values for two local snapshots, including raw integer parameter strings. This is a content diff; audio A/B still requires two rendered WAVs and is not inferred from preset values.

`build/Debug/library_cli.exe` exposes this local library without a GUI. For example:

```powershell
build/Debug/library_cli.exe build/tones.sqlite import build/my-tone.json
build/Debug/library_cli.exe build/tones.sqlite list --query clean --tag draft
build/Debug/library_cli.exe build/tones.sqlite favorite local-1 on
build/Debug/library_cli.exe build/tones.sqlite duplicate local-1 local-2 "copy of quiet"
build/Debug/library_cli.exe build/tones.sqlite show local-1 --revision 1
build/Debug/library_cli.exe build/tones.sqlite restore local-1 1
```

Edit a preset's name, modules, tags, or notes by exporting its JSON with `show`, editing that file, and importing it again with the same ID. Each import creates a new revision. The database and test fixture paths above are examples under the ignored `build/` directory; keep a backup of any library you care about.

`build/Debug/dwsm_desktop.exe` opens the Qt desktop shell with the five design-document page names, functional sublabels, keyboard navigation, and charcoal theme. The **library** page uses a SQLite file in the user's application-data directory by default; `--library build/tones.sqlite` selects a different file for testing. It can create a local preset, import JSON, search and filter by tag/favorite, inspect a snapshot, edit JSON into a new revision, duplicate, toggle favorite, and restore an older revision. The **tone editor** page edits local metadata and an effect-chain plan, and now lets you change an existing integer, floating-point, or boolean raw value without losing its type or integer precision. It saves a new local revision. Slot/model IDs and legal raw ranges in this plan are not hardware-verified, so model-aware controls and device writes remain unavailable. On this development PC, Windows-rendered screenshots of the populated library and editor pages were inspected after launch. The offscreen platform did not render installed fonts correctly, so visual checks use the normal Windows platform.

The **device** page refreshes MIDI and audio endpoint names on a background worker using read-only WinMM capability queries. It opens no port and sends no command. The current Ampero One endpoints appeared in the Windows-rendered page; this confirms endpoint visibility only, not preset control or REAMP support.

The **tone match** page can choose a reference WAV and clean DI WAV and checks both on background workers. It reports encoding, sample rate, channels, duration, RMS, peak, and full-scale samples for PCM16; it flags rate/duration mismatches, clipping, and near-silence. For a reproducible local check, launch with `--reference build/ampero-wet-local-01.wav --di build/ampero-di-local-01.wav`. The page does not yet render candidates, align different takes, or score tone similarity.

`build/Debug/aligned_score.exe target-wet.wav candidate-wet.wav` compares **two rendered outputs from the same DI performance** offline. The pure C++ core decodes bounded mono PCM16 WAVs, resamples the candidate to the target rate when needed, aligns their short-term RMS envelopes within about 250 ms, and reports energy-weighted multiresolution STFT spectral distance, envelope distance, and the original aligned RMS level difference. Spectral weighting prevents near-silent frequency bins from hiding changes in quiet guitar captures; values from older builds are not directly comparable. Resampling uses a band-limited offline filter and leaves the source WAV unchanged. It rejects unsupported rates, large duration differences, silence, full-scale samples, and unreliable alignment. These component distances are not a calibrated similarity percentage. Comparing an unrelated performance, a clean DI against a wet tone, or stereo files is outside this metric's intended use. The actual wet recording compared against itself produced zero loss and zero lag on this PC; synthetic delayed, quieter, and quiet-but-spectrally-altered signals, including a 48 kHz to 44.1 kHz conversion, are covered by tests.

`build/Debug/reference_score.exe reference-guitar.wav candidate-wet.wav` is an **approximate cross-performance** profile for isolated guitar WAVs. It compares level-normalized spectral-band energy, active-window dynamics, and attack density without time alignment; it also reports the unmodified RMS level difference. It accepts clips of different durations and sample rates, while rejecting silence, clipping, and insufficient active audio. Pitch, riffs, pickups, overdubs, drums, vocals, and recording conditions can change these values independently of the tone. Use the component distances to guide listening, not as a calibrated match percentage. Synthetic tests check that changing phrase rhythm does not strongly change the band profile, removing a high partial does, and a gain change remains visible as a level difference. The local wet recording compared with itself returned zero for every component; the dry-vs-wet result was nonzero. This mode never sends a pedal command.

Pass up to 32 candidate WAV paths to `reference_score` to compare several captures in one run. The CLI prepares the reference profile once per candidate sample rate and reuses it, while keeping each candidate's own quality checks. The core also exposes `prepare_reference` and an overload that scores a candidate against that prepared profile; a candidate with the wrong rate is rejected. The optional `--di` late-tail check remains a single-candidate command.

Candidate quality screening flags a wet recording over 12 dB quieter than its reference or with over 6 dB less active-window dynamics. These are review prompts in the CLI, comparison page, and project scoring status; the user may still keep the candidate. `reference_score reference-guitar.wav candidate-wet.wav --di same-take-di.wav` also checks late wet energy after the DI stops, but only when the DI and wet files are time-aligned recordings of the same take at the same rate. A strong late tail prompts an ambience review. Missing or incompatible DI simply omits that check. The thresholds are uncalibrated heuristics and do not establish whether compression or reverb is musically excessive.

The **optimize / compare** desktop page exposes both metrics on a background worker. In aligned mode, choose two wet mono PCM16 renders and confirm that they are from the same DI performance; it reports lag, overlap, spectral and envelope distances. It converts a different-rate candidate for scoring and level-matched A/B playback, leaving the WAV files unchanged. In reference mode, choose an isolated guitar reference and a candidate wet render from a different performance; it reports broad spectral, dynamics, and attack-density differences with a visible uncertainty warning. Both modes retain the original RMS level difference. After comparison, an absolute-scale overview shows both WAV waveforms and their durations, including when the metric rejects a decoded clip. Automated parameter search and hardware rendering are not connected yet. For a visual fixture, launch with `--page 2 --reference build/ampero-wet-local-01.wav --candidate build/ampero-wet-local-01.wav`.

The Qt-free `core/optimizer` now has a bounded search baseline for a **verified, fixed engine chain**: seeded random sampling followed by one-step coordinate search from the best candidate. It validates every proposed preset against capability ranges, keeps a candidate history and best-so-far index, honors selected parameter locks, caps evaluations, accepts a stop token, and calls a checkpoint hook after each evaluation. A synthetic test engine checks range safety, improvement, locking, cancellation, and rejection of an empty capability registry. It is not wired to the Ampero: the V1.2 model and parameter registry is still unverified, and no automatic hardware writes occur.

That page also prepares temporary A/B audition WAVs on a worker. It attenuates both clips to the quieter RMS level, capped at -20 dBFS RMS, without changing the original files or hiding the measured level difference. **Play target A**, **Play candidate B**, and **Stop** use the Windows default audio output through WinMM; the output route may be your Ampero if Windows selects it. The preparation and WAV round-trip are tested, while audible playback needs a manual check on this machine.

On Windows, `build/Debug/device_probe.exe --json` lists MIDI inputs and outputs without opening them or sending messages. See [protocol evidence](docs/AMPERO_PROTOCOL.md) before treating a listed port as Ampero control support.

With an Ampero One connected, `build/Debug/device_probe.exe --check-open-ampero` checks that the uniquely named MIDI input and output can each be opened and closed. It does not start receiving or send any MIDI data.

`build/Debug/midi_capture.exe --seconds 10` passively listens on the uniquely named Ampero MIDI input for a bounded interval. It prints event counts, short messages and only a 16-byte SysEx prefix; it sends nothing. Keep any more detailed device traces private.

For editor-interaction probes, run `build/Debug/midi_capture.exe --seconds 20 --arm` in a local terminal. Press Enter there when ready, switch to the editor during the five-second countdown, and use its `LISTENING NOW` / `Listening stopped` lines as local timing cues. The tool sees device-to-host MIDI only; an empty result does not rule out host-to-device editor traffic.

`build/Debug/audio_probe.exe --json` lists Windows legacy audio inputs and outputs. It does not play or record audio, and its format mask is not proof of ASIO support or a working USB reamp route.

`build/Debug/audio_capture.exe --seconds 10 --out build/ampero-input-test.wav` records the uniquely named Ampero One USB audio input as stereo PCM16, preferring 48 kHz and falling back to 44.1 kHz. It reports duration, peak, RMS and clipped samples per channel, and refuses to overwrite a file. This checks input capture only; it does not play a DI through the pedal or establish a reamp route.

For a time-sensitive playing test, run the command **yourself in a local terminal** with `--arm` appended. The program waits for Enter, shows a local three-second countdown, then starts capture. Use the terminal's `RECORDING NOW` and `Recording stopped` messages as the timing cues; chat messages from the agent are not synchronized to audio capture.

`build/msvc/Debug/reamp_probe.exe --di build/ampero-di-local-01.wav --out build/ampero-usb-route-local-01.wav --check` validates a short 48 kHz mono PCM16 DI, unique Ampero One audio endpoints, and their Windows mute/level state without opening a stream. It stops with a clear error if either Windows endpoint is muted or set to zero level. Replace `--check` with `--arm` to wait for Enter and a local countdown, play the DI to the Ampero USB output, and record its stereo USB input with one second before playback and two seconds after. Add `--tail-seconds 2..10` to leave a longer recording tail for delay/reverb checks. Playback is attenuated, never amplified, to at most -18 dBFS peak. The tool does not send MIDI, change device settings, or overwrite an existing WAV.

On Windows, `.\tools\check_ampero_playback.ps1` reads the Ampero One playback endpoint's mute and master volume; add `-Capture` to inspect its recording endpoint. Both forms are read-only by default. The explicit `-Capture -UnmuteCapture` and `-Capture -MuteCapture` options change only the Windows recording mute state. `reamp_probe` now performs the same read-only mute preflight automatically before opening its audio streams.

`python tools/audio_route_report.py --di build/ampero-di-local-01.wav --capture build/ampero-usb-route-local-01.wav` reports peak, RMS, and clipping separately before, during, and after DI playback on both recorded channels. It covers the entire recorded tail and reports each following second, so longer `--tail-seconds` captures show delay/reverb decay. A level rise during playback is evidence of a USB audio route; it does not by itself show that the signal passed through Ampero effects.

On the user's V1.2 pedal with both USB recording channels set to Effect, two locally armed DI probes and a 440 Hz test-tone probe returned only -1/0/+1 PCM16 samples on both USB input channels, with no playback-period level rise. Windows playback was muted during these runs. After unmuting the Ampero One playback endpoint, the user heard an eight-second 440 Hz test tone through the pedal's headphones. The simultaneous USB input capture still contained only -1/0/+1 samples. This verifies USB playback to the headphones, but not a USB route into the effect chain. See [protocol evidence](docs/AMPERO_PROTOCOL.md#usb-output-to-input-route-probe-2026-12-06).

The [reamp route plan](docs/REAMP_ROUTE_PLAN.md) records the V1.2 limitation, Hotone's V2.0/Editor V1.4.0 pairing, the user's decision to skip a preset backup, and the post-update route check. The user reports V2.0 installed and Editor V1.4.0 connected. After unmuting the Ampero One Windows recording endpoint, a 440 Hz tone played with REAMP ON returned to both USB recording channels at about -33.9 dBFS RMS; with REAMP OFF and other settings unchanged, it did not return. Five repeat plays of one clean DI had 0.08 dB left-channel RMS spread, zero clipped samples, and strong envelope agreement. `python tools/reamp_repeatability_report.py --di path/to/di.wav --captures path/to/run1.wav path/to/run2.wav` reports the per-run levels, clipping, and envelope consistency. Its 10 ms envelope offset includes host buffering and cannot be read as calibrated hardware latency. The pedal's REAMP switch and Windows capture mute were restored after testing. Automatic preset application still needs validated device read-back and safe writes.

The [tone-matching research note](docs/TONE_MATCH_RESEARCH.md) connects the project's two scoring modes and bounded search to primary papers and existing software, with a concrete fixed-setting/change/hold-out evaluation sequence.

`build/Debug/wav_probe.exe path/to/clean-di.wav` checks a RIFF/WAVE file's encoding, channels, sample rate, frame count, and duration without loading its audio into memory. The current inspector accepts integer PCM (8/16/24/32-bit) and 32-bit IEEE float; other encodings need separate support.

`build/Debug/wav_levels.exe path/to/recording.wav [--baseline path/to/quiet.wav]` streams a 16-bit PCM WAV and reports peak/RMS in dBFS, DC offset, full-scale samples, and stereo correlation. A quiet baseline also shows its RMS and the recording-to-baseline level difference. Record the baseline with the **same input routing and gain** as the recording; this difference is not a calibrated signal-to-noise ratio. The tool does not play audio or access the pedal.

`build/Debug/wav_split.exe path/to/stereo.wav path/to/new-left.wav path/to/new-right.wav` extracts the exact left and right samples into separate mono PCM16 WAVs. It is useful after a manual `Dry`/`Effect` recording, where the left output is the selected dry channel and the right output is the selected effected channel. It does not infer channel roles from audio, change the source, access hardware, or overwrite output files.

`build/Debug/relative_latency.exe dry.wav wet.wav` estimates the effected channel's **relative envelope lag** from synchronized mono PCM16 recordings of the same take, searching within ±100 ms at roughly 1 ms resolution. It rejects silent, clipped, too-short, mismatched-rate, or ambiguous pairs and reports correlation strength and two-second window agreement alongside the lag. The existing split `Dry`/`Effect` recording yielded an aggregate 96 frames (about 2 ms) at 48 kHz, with three of four windows agreeing within 3 ms. This is an approximate envelope result from one capture, not a fixed device delay, a USB playback-to-capture round-trip, or a verified reamp latency. Different effects and settings can change it.

Audio recordings and device dumps are ignored by Git by default. Keep your own backup of any expendable test preset before hardware experiments.

The desktop sidebar shows Alt+1 through Alt+5 shortcuts for switching among its five pages; each page item also lists its shortcut in a tooltip.

`build/Debug/audio_probe.exe --query-ampero-formats` makes read-only WinMM format queries for a uniquely named Ampero One input/output. On the connected development PC, mono and stereo PCM16 at 44.1, 48, and 96 kHz were accepted by the driver. This does not establish that a stream can play through the pedal effects or that USB REAMP exists on V1.2.

The desktop device page refreshes the Windows MIDI/audio endpoint list every three seconds without opening a port. It reports disappearance, partial enumeration, and reappearance while keeping the local library available; a physical unplug/replug still needs manual verification.

The desktop keeps a best-effort rolling diagnostic log at `<selected-library>.diagnostics.jsonl` (plus one rotated file). Each line contains a UTC timestamp and a fixed application or endpoint-state code. It intentionally excludes preset data, WAV paths, device names, and MIDI payloads. See the [device-control error catalog](docs/AMPERO_PROTOCOL.md#device-control-error-catalog-design-gate) for the unverified command failures that future hardware operations must distinguish.

An engine-neutral search can save its full run after every candidate with `save_search_checkpoint` and resume the same seeded sequence after loading that JSON file. The checkpoint is replaced atomically and its seed is stored as an exact decimal string. A synthetic test verifies interruption, reload, resume, and rejection of malformed files. No desktop search job or Ampero control is connected to this service yet.

`run_checkpointed_search` connects those two pieces for an offline evaluator: it loads an existing matching checkpoint or starts a new bounded run, writes every new candidate before continuing, and reports corrupt, mismatched, or unwritable checkpoint paths without replacing an existing valid run. A synthetic interruption/restart test verifies that previously scored candidates are not evaluated twice. The desktop still needs a verified renderer and capability table before it can run this against the pedal.

`search_staged` composes up to four validated fixed-chain stages with a total budget of 1000 evaluations. Each stage starts from the previous stage's best preset and changes only its selected unlocked parameters; a synthetic test checks the parameter boundary and improvement. This is an offline engine-neutral building block, not a verified Ampero optimization run.

`search_chains` compares up to eight staged candidate effect chains under one total evaluation budget. It rejects chains absent from the supplied engine capability registry and reports the best candidate across chains. Tests use synthetic model IDs; the Ampero V1.2 registry is still unknown, so this does not select or apply real pedal models.

The desktop accepts `--size WIDTHxHEIGHT` (680x480 to 3840x2160) for window-layout checks. Narrow windows scroll vertically; the WAV reports and library details stack instead of squeezing side by side, and long action rows use a grid. Windows screenshots at 720x600 were inspected for all five pages. A manual keyboard and screen-reader pass remains useful before calling accessibility complete.

The **View → Text size** menu offers 100%, 125%, and 150% text for the current session; `--text-scale 100|125|150` selects the starting size. The editor and library reflow their actions and filters between wide and narrow windows, while WAV file selectors stack vertically so increased text remains readable. Normal Windows screenshots at 720x600 and 150% were inspected on all five pages, with additional 1100x720 default-size checks for editor and library. Text size is not persisted between launches.

The [desktop accessibility review](docs/ACCESSIBILITY_REVIEW.md) records measured palette contrast and the remaining live keyboard and screen-reader checks. Quiet/disabled text was raised to `#929097` after its initial shade fell below 4.5:1 on raised panels.
