# do we stay mute — development roadmap

*or raise our voice?*  
**Version:** v0.2 · **Updated:** 2026-11-23 · **Scope:** solo, hardware-first development

This roadmap turns [`DESIGNE.md`](./DESIGNE.md) into ordered, testable milestones. It is not a deadline schedule. The project is a personal music tool: **working audio + safe presets + daily usability** are more important than paper-grade optimization or speculative DSP features.

## Roadmap at a glance

| Milestone | Main deliverable | Dependency | Gate |
|---|---|---|---|
| **M0 — prove the cable works** | Validated Ampero One control + reamp spike | Hardware + drivers | One controlled parameter and recorded output verified |
| **M1 — a home for the sound** | Local preset store, basic editor, safe device sync | M0 write/read capabilities | Persistent rehearsal preset survives USB unplug |
| **M2 — almost the same sound** | Aligned-reference closed-loop matching MVP | M0 audio/control + M1 preset model | Objective improves and listening agrees on several cases |
| **M3 — nothing sounds right** | General reference matching, iterative UX, locked parameters | M2 | Useful results with unrelated target vs DI in selected examples |
| **M4 — our sound is still here** | Polished zine UI, A/B, history, setlists, usability | M1–M3 | Comfortable day-to-day dorm → rehearsal workflow |
| **Later — raise our voice** | LLM guidance, software renderer, VST3 | Proven usage need | No regression to Ampero workflow |

> **Gate policy:** If a key Ampero One protocol function is not available, write down the limitation and take the fallback path (manual device editing + offline analysis) instead of claiming it works. Each milestone may be split into smaller releases.

The unchecked boxes below remain milestone acceptance gates; many individual offline building blocks are already implemented. See [tested implementation status](docs/IMPLEMENTATION_STATUS.md) and the [offline scope audit](docs/OFFLINE_SCOPE.md) before interpreting a box as missing code or as verified device support.

---

## M0 — prove the cable works

**Goal:** establish empirical capabilities before committing to the UI or auto-optimization architecture.

### Build & tooling

- [ ] Create repository, `.gitignore`, C++20 CMake build, `core` static library, CLI tests.
- [ ] Set up formatting (`clang-format`), warnings, debug symbols, unit tests, logging.
- [ ] Record development OS, Ampero One model, firmware, editor version, USB/ASIO driver, cable/audio devices.
- [ ] Create `docs/AMPERO_PROTOCOL.md` with `verified / inferred / unknown` evidence for each command.

### MIDI and state verification

- [ ] List input/output MIDI ports and identify candidate Ampero One endpoints.
- [ ] Capture/inspect harmless read operations and official-editor messages when technically possible.
- [ ] Map at least one known parameter and its legal range for the exact firmware.
- [ ] Take backup/snapshot; modify **one non-destructive parameter** in an expendable working preset.
- [ ] Verify on hardware or read-back; revert to the original value.
- [ ] Classify failures: disconnected, timeout, invalid model/parameter, partial write, firmware mismatch.
- [ ] Determine whether full preset read/write to a persistent slot is possible; do not attempt unsupported destructive operations.

### Audio and reamp spike

- [ ] List audio interfaces and supported rates/channels; decide on PortAudio or RtAudio.
- [ ] Route a known clean DI WAV to Ampero One and capture a WAV from hardware output.
- [ ] Test gain staging, clipping, latency offset, sample rate conversion, and noise floor.
- [ ] Repeat at least 5 times with same preset/DI; inspect stability.
- [ ] Test tail handling: delay/reverb settling and clip duration.
- [ ] Ensure asynchronous/nonblocking GUI future integration is feasible.
- [ ] Give time-sensitive recording tests a local arm/start cue and visible stop; do not coordinate exact audio timing through agent chat messages.

**Deliverables:** `tools/cli/device_probe`, `tools/cli/reamp_probe`, protocol evidence notes, sample WAV outputs (private/untracked if copyrighted), error catalog.

**Acceptance:** a documented legal parameter can be changed and restored reliably, and the same DI can be automatically reamped and recorded with consistent conditions.

**Fallback if blocked:** retain an offline analysis + local preset planning path; require manual editing through official software until automation is verified. Do not fake a supported device API.

---

## M1 — a home for the sound

**Goal:** daily-use manual tone editor and reliable device-backed library.

### Domain and data

- [ ] Define `TonePreset`, `EffectModuleState`, typed `ParameterValue`, and `EngineCapabilities`.
- [ ] Keep raw device values, units, parameter bounds and firmware-scoped model IDs.
- [ ] Model **local / edit-buffer / device-stored** states separately.
- [ ] Implement JSON import/export with schema version and validation.
- [ ] Implement SQLite library: create, edit, duplicate, tags, favorites, notes, search.
- [ ] Implement revision snapshots and recovery after unexpected shutdown.

### Device service

- [ ] Implement supported parameter read/apply through a serialized worker.
- [ ] Implement read-only view of hardware slots where protocol allows.
- [ ] Back up affected slots before writes and verify backup restore viability.
- [ ] Show overwrite preview with exact destination slot names/IDs.
- [ ] Require confirmation before save and verify persisted state by read-back.
- [ ] Expose clear `connected / editing / unsaved / synced / failed` statuses.

### Qt first usable interface

- [ ] Window shell with five poetic page names **and** plain sublabels.
- [ ] `please don't normalize me`: chain list and model-aware sliders with numeric inputs.
- [ ] `i left the amp on`: connection, device info, audio route and sync tab.
- [ ] `our sound is still here`: local library list and version details.
- [ ] Apply basic charcoal/zine tokens; no heavy texture or animation yet.

**Acceptance:** create a tone locally, edit it, restart app, load it, write it to a supported slot with backup/verification, then physically disconnect the computer and play the saved device preset.

**If persistent device write remains unsupported:** complete local library/editor features, make the device save step a documented manual operation, and mark the automation feature unavailable.

---

## M2 — almost the same sound

**Goal:** first genuinely automatic optimization loop, using *the same DI performance* for target and candidate.

### Signal path

- [ ] Import reference WAV and test DI; validate channels/rate/duration.
- [ ] Create reference target by reamping the same DI through a known preset.
- [ ] Deterministic run orchestrator: apply → settle → reamp → capture → align → score.
- [ ] Cache reference features and save candidate WAV + exact preset snapshot.
- [ ] Add clipping/silence/router failure detection to reject invalid scores.

### Evaluation

- [ ] Implement aligned STFT spectral loss and RMS/envelope checks.
- [ ] Level-match playback for audition while keeping original level measurements.
- [ ] Test score repeatability on fixed parameters (same output should yield close scores).
- [ ] Test that clearly changed Gain/EQ alters relevant component scores sensibly.
- [ ] Test on held-out DI riffs to avoid optimizing only one chord/phrase.

### Search

- [ ] Fix AMP/CAB/Drive model and legal chain, start with 4–8 continuous parameters.
- [ ] Implement random search baseline and bounded coordinate/local search.
- [ ] Add search budget, early stop, cancel, retry, resume, best-so-far checkpoint.
- [ ] Protect device from unbounded control-message loops; rate-limit and wait for acknowledgment where appropriate.
- [ ] Preserve all tested candidates or configurable top-N candidates.

### UX

- [ ] `almost the same sound`: reference/DI selection, candidate preview.
- [ ] `nothing sounds right`: progress, loss breakdown, best-so-far, A/B player.
- [ ] Manual `keep this` and `try again` even if numeric score disagrees.

**Acceptance:** for multiple known achievable target presets and DI riffs, automated search beats a fixed/random initial configuration by the chosen objective and is judged perceptually closer in at least basic blind A/B checks. Record failures honestly rather than assigning an arbitrary target match percentage.

---

## M3 — nothing sounds right

**Goal:** make auto matching useful with a reference guitar recording that is not derived from the supplied DI.

### Analysis upgrades

- [ ] Implement cross-performance timbral summary: spectral envelope, band energy, transient/dynamic statistics.
- [ ] Add distortion/harmonic and ambience descriptors where reliable.
- [ ] Add quality guidance for target stems: overdubs, vocals/drums, pitch/riff mismatch, stereo effects.
- [ ] Separate **aligned** vs **reference** metric profiles and explain uncertainty in UI.

### Smarter optimization

- [ ] Stage optimization: core distortion/tone first, then EQ/CAB, then ambience.
- [ ] Lock module/model/parameter groups during search.
- [ ] Allow several candidate effect chains, each validated against device capability registry.
- [ ] Evaluate CMA-ES or TPE if random/local baselines plateau; prefer measurable improvement over library complexity.
- [ ] Support user preference A/B and continue from a manually chosen version.
- [ ] Add safeguards against choosing a very quiet, overcompressed or over-reverberated candidate merely to minimize a metric.

**Acceptance:** on a small personal selection of clean guitar reference stems, the tool produces a few worthwhile, genuinely different hardware presets; the user can choose and improve one with minimal manual adjustment. This is a **practical listening gate**, not a demand for exact original-chain recovery.

---

## M4 — our sound is still here

**Goal:** a cohesive, personal music tool that works smoothly before recording or rehearsal.

### Library & rehearsal workflow

- [ ] Setlists with song/section order and target hardware slot mapping.
- [ ] Explicit preview, backup, sync, read-back, and recovery for selected slots.
- [ ] Reference source attachment and notes for each preset.
- [ ] Diff two preset versions and A/B them.
- [ ] Export portable backups and archive an entire ToneProject.
- [ ] Add simple preset loudness measurement/calibration assistance.

### Full visual identity

- [ ] Implement design tokens from `DESIGNE.md` (charcoal, bone white, restrained cool accent).
- [ ] Lowercase title lockup in the exact two-line form:

  ```text
  do we stay mute
  or raise our voice?
  ```

- [ ] DIY zine/old-web rules: fine outlines, underlined links, modest typewriter details.
- [ ] Optional low-contrast grain on non-data surfaces; disable switch and reduced-motion support.
- [ ] Responsive layout, resizable panels, clean spectra, legible values and keyboard navigation.
- [ ] Check accessibility/contrast and destructive-device-write dialogs.
- [ ] Add functional sublabels under each poetic page name.

### Robustness

- [ ] Recover gracefully from USB unplug/replug and audio-driver restart.
- [ ] Check saved state after app restart, device restart, and power cycle.
- [ ] Check no A/B loudness bias; detect clipping and mismatched channels.
- [ ] Run practical rehearsal check: program setlist, unplug laptop, switch through required patches.

**Acceptance:** the app is comfortable to use weekly, visually cohesive without impairing function, and a rehearsal-ready pedal contains verified presets without needing a computer.

---

## Later / optional — raise our voice

These are **not MVP dependencies**. Only pursue after the hardware-centric workflow is enjoyable to use.

- [ ] Optional LLM recommendations for effect chains/parameter intentions; always validate legal device values.
- [ ] Optional stem separation or smarter source conditioning.
- [ ] Software offline renderer (e.g. existing amp models + cabinet IR + licensed DSP) behind `IToneRenderer`.
- [ ] Surrogate model predicting tone features to prioritize physical hardware tests.
- [ ] JUCE VST3 for REAPER/Cubase analysis or eventual audio effects; share pure C++ core.
- [ ] Local IPC between VST3 and desktop device controller; never block DAW real-time callback on hardware/network.
- [ ] Additional effect hardware backends if useful.

---

## Recommended initial development order (first concrete work sessions)

1. Create minimal CMake/CLI project and log MIDI/audio device enumeration.
2. Photograph/write down firmware and current editor version; document verified USB endpoints.
3. Record a **read-only** protocol trace; then test one reversible parameter change on a disposable preset.
4. Produce a WAV from a known DI through the actual hardware; test reproducibility.
5. Build core preset schema and a CLI-driven candidate loop *before* investing in a full Qt UI.
6. Ship the first three-page functional shell (editor, device, library), then matching UI.

## Definition of Done for every feature

A feature is complete only when:

- It works on the target OS and actual device/firmware or is explicitly marked mock-only.
- Legal parameter values and failure cases are validated.
- Errors are visible and non-destructive; device writes are safe, confirmed and verifiable.
- Automated tests cover parsing/logic where possible; manual repro steps are recorded for physical operations.
- User-visible naming and labels remain consistent with the zine design language.
- A restart/disconnect does not silently lose confirmed local state.
- Documentation reflects **tested reality** rather than assumed capabilities.

## Current unknowns / decisions to record

| Decision | Current stance | Verification owner/action |
|---|---|---|
| Exact Ampero One firmware and MIDI protocol | Unknown; must verify | M0 protocol probe |
| USB reamp playback/record routing in user's setup | Unknown; must verify | M0 audio probe |
| PortAudio vs RtAudio | Choose after spike | M0 audio probe |
| Native preset file encoding & slot saving | Unverified | M0/M1 safe read-back |
| Device model/parameter registry | Firmware-scoped, incremental | M0/M1 |
| Search algorithm beyond random/local | Defer until repeatable metric | M2/M3 |
| LLM provider and API | Optional, offline-first | Later |
| JUCE/VST3 and software amp simulation | Architectural extension only | Later |
| Public release/licensing/brand availability | No commitment | If distributing |

**Guiding principle:** find a sound, keep the version you love, and make sure it still exists when you take the pedal to rehearsal.
