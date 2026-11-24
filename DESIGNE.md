# do we stay mute

*or raise our voice?*

**Software Design Document · v0.2 · 2026-11-23**  
**Status:** Design draft · **Platform:** Windows first · **Stack:** C++20 / Qt 6 / CMake  
**Internal project name:** `dwsm` · **Repository suggestion:** `do-we-stay-mute`

> a little tool for making noise.

## 1. Vision & boundaries

**do we stay mute** is a personal guitar-tone workstation centered on **Hotone Ampero One**. In the dorm, connect the pedal to a computer to discover, edit, audition, compare, and archive tones. Before rehearsals, safely copy selected presets to the pedal, then use it without a computer.

The main value is not perfect reconstruction of an original recording chain. It is finding an **Ampero One-native preset that sounds useful and reasonably close to a reference**, while allowing subjective preference to override a similarity score.

### In scope

- Connect to Ampero One, inspect supported device information, edit validated parameters, and synchronize presets safely.
- Import reference guitar audio and DI test clips; reamp through real hardware; compare resulting audio.
- Search candidate effect chains and parameter values, with user audition, locks, undo, and candidate history.
- Maintain a local tone library, version snapshots, references, notes, favorites, and rehearsal setlists.
- Preserve engine-independent analysis and optimization code for future software-audio and VST3 backends.

### Explicitly out of scope for the first releases

- Building a professional amp/distortion/reverb DSP suite from scratch.
- Reproducing Ampero One's proprietary DSP exactly.
- Guaranteed perfect matching of commercial full mixes or multilayered shoegaze recordings.
- Training a large audio generation model, implementing a VST3 host, or supporting arbitrary pedal models.
- Requiring any LLM API, cloud service, or internet connection for core functions.

## 2. Naming & information architecture

| Visible lowercase title | Functional label | Purpose | Code identifier |
|---|---|---|---|
| **almost the same sound** | tone match | Reference import and initial tone discovery | `ToneMatchPage` |
| **please don't normalize me** | tone editor | Effect chain and parameter editing | `ToneEditorPage` |
| **nothing sounds right** | optimize / compare | Iteration, A/B audition, search history | `OptimizerPage` |
| **i left the amp on** | device | Connection, reamp routing, backups and sync | `DeviceManagerPage` |
| **our sound is still here** | library | Presets, versions, references and setlists | `ToneLibraryPage` |

The brand lockup is two lines, with the question mark **only on the second line**:

```text
do we stay mute
or raise our voice?
```

Lowercase display text is an aesthetic choice, **not** a constraint on file names, model identifiers, accessibility labels, log messages, or code style. The sidebar must show both expressive title and plain functional label. In formal dialogs (e.g., destructive overwrite), clarity overrides poetic copy.

## 3. Target workflows

### 3.1 Dorm → rehearsal (primary workflow)

1. Connect Ampero One over available USB/MIDI and audio paths.
2. Open a reference clip or an existing preset; choose an applicable DI test clip.
3. Edit manually or run tone matching, compare actual hardware output, and select a candidate.
4. Save a **local version** with tags, source/reference, optional song and notes.
5. Assemble a rehearsal setlist and map the required presets to explicit device slots.
6. Preview overwrites, create verified backups, write with explicit consent, and read back to confirm.
7. Disconnect the computer and play from **device-stored** presets.

### 3.2 Tone matching

- Import reference guitar stem/clip (WAV first; later additional formats).
- Import or choose a clean DI clip; keep input pickup/playing style in mind.
- Generate several valid candidate chains and parameter configurations.
- Apply candidate to Ampero One; perform automated reamp and record output.
- Score using an appropriate analysis mode, audition, and continue/refine/lock/revert.
- Save one or more results without overwriting device slots until explicitly requested.

### 3.3 Editing and archival

- Manual parameter editing with legal ranges and typed units where available.
- Lock modules or parameter groups when optimizing.
- A/B audition and level-matched playback; transparent indication when matching is approximate.
- Immutable or revisioned snapshots, local search, tags, provenance, and setlists.

## 4. Visual design system — old web / DIY zine

### 4.1 Art direction

The UI should feel like an intimate old personal website, a photocopied gig zine, or an indie band's download page—not like a polished corporate DAW or a novelty horror interface. Characteristics: **lowercase headings, restrained editorial rhythm, charcoal grayscale, thin borders, slight photocopy grain, tiny annotations, sparse accent color**.

**Mood words:** `old web`, `diy zine`, `emo`, `post-rock`, `punk`, `quiet/noisy`, `handmade`, `unfinished`, `archival`.

### 4.2 Token palette (initial; adjust after real UI testing)

| Token | Color | Usage |
|---|---|---|
| `bg.base` | `#141416` | Overall background |
| `bg.panel` | `#202023` | Panels, cards |
| `bg.raised` | `#28282C` | Hovered/selected areas |
| `fg.primary` | `#E3E0DD` | Primary text |
| `fg.muted` | `#A3A0A0` | Labels and metadata |
| `fg.quiet` | `#929097` | Nonessential annotations; revised after contrast audit |
| `border.default` | `#4A484D` | Thin rules and outlines |
| `accent.cool` | `#AAB7C7` | Sparse focus and active states |
| `accent.rust` | `#A36E6A` | Rare warning/overdrive cues |
| `feedback.error` | `#D39B98` | Genuine errors only |

Do not rely solely on color for statuses. Keep sufficient contrast for body text, disabled controls, selected states and keyboard focus. Avoid large colored gradients and glows.

### 4.3 Typography & layout

- Brand/title: lightweight serif or restrained monospace/typewriter style, mostly lowercase.
- Functional content: highly legible sans or monospace; distinguish parameter labels, values and units.
- Do not ship third-party fonts without checking redistribution rights; system-font fallbacks are acceptable.
- Narrow rhythm, 1px borders, occasional dotted rules, intentionally generous whitespace around major headings.
- Use one consistent spacing scale (e.g. 4/8/12/16/24/32 px); avoid arbitrary misalignment that hurts scanning.
- Left navigation + central working area + optional right inspector; responsive desktop widths and resizable panes.
- Real controls must meet practical hit-target sizes; tiny zine typography is for metadata, not essential actions.

### 4.4 Grain, noise & motion

- Optional subtle, low-opacity grain overlay on **static backgrounds only**; never distort text, waveforms, parameter values, or focus outlines.
- Decorative textures should be cached and inexpensive to render; provide **reduced motion / disable texture** options.
- No flickering or constant glitch animation. State changes should be immediate and clearly readable.
- Audio waveforms and spectra remain clean, accurate measurement displays.

### 4.5 Component conventions

- **Buttons:** thin outline, small radius or square corners; clear hover, focus, disabled, and progress states.
- **Links:** old-web underline permitted; visually distinguish from actions.
- **Sliders:** exact numeric input alongside track; editable values, units and reset control.
- **Module cards:** clear enabled/bypassed status, legal model selection, lock state.
- **Dialogs:** plain-language warnings; show slot ID, overwritten preset name and backup status.
- **Charts:** functional scales, legends and units; never fabricate a percentage of “match” without a calibrated metric.
- **Status:** always show whether the device is disconnected, connected, editing buffer, or successfully saved to slot.

### 4.6 Page-specific direction

- **almost the same sound:** reference waveform and candidate snapshots, stark comparison-focused view; subtitle `find the sound you almost remember.`
- **please don't normalize me:** dominant effect chain, accessible parameter controls; subtitle `make it louder. make it worse. make it yours.`
- **nothing sounds right:** experiment timeline, historical best, playback A/B; subtitle `one more try.`
- **i left the amp on:** factual USB/MIDI/audio status, route test and sync preview; playful subtitle `connected. probably.` must never replace a factual status.
- **our sound is still here:** archival grid/list, tags, sources, revisions, rehearsal setlists; subtitle `a place for everything we didn't want to lose.`

### 4.7 Accessibility and usability acceptance

- Keyboard navigation, visible focus, readable contrast, scalable UI text, unambiguous tooltips.
- Clear functional labels for poetic navigation titles.
- High-stakes operations use explicit confirmations, not ironic UI wording.
- A/B comparisons use matched loudness and show when clipping occurs.

## 5. Architecture

```text
Qt Desktop UI
    │
Application services / workflows
    ├── ToneMatchingSession ── Optimizer ── ToneEvaluator
    ├── Editor / Undo / Versioning
    ├── Library / Setlist
    └── DeviceSync / Backup / Verification
                  │
          Engine capabilities
                  │
       ┌──────────┴───────────┐
       │                      │
 Ampero One backend     Future software backend
 MIDI + reamp I/O       offline DSP / VST3 integration
```

**Dependency rule:** `core` must not depend on Qt, JUCE, MIDI devices or filesystem UI classes. Interfaces expose audio data, preset structure and evaluation requests in portable C++ types. Device-specific protocol translation belongs in backends.

### 5.1 Modules

- `core/audio`: buffers, resampling and analysis feature types.
- `core/matching`: same-performance vs cross-performance scoring, metrics and evaluation configuration.
- `core/optimizer`: candidate generation, constraints, budgets, best-so-far and cancellation protocol.
- `core/preset`: model schema, parameter values, validation, and revision types.
- `core/engine`: capability queries and tone-rendering abstractions.
- `backends/ampero_one`: MIDI transport, command mappings, firmware capability registry, hardware reamp orchestration, native preset support **only after validation**.
- `services/library`: SQLite records, references, archives, migration and exported JSON.
- `services/device_sync`: backups, slot mapping, write verification and rollback behavior.
- `services/session`: jobs, checkpoints, errors, saved candidate outputs.
- `app/desktop`: Qt widgets/view models/theme and interaction.
- `services/llm` (later): optional validated recommendation adapter.

### 5.2 Separate capabilities from rendering

`IToneEngine` should validate and apply a parameter configuration. `IToneRenderer` should produce audio from DI, potentially asynchronously for hardware. Device preset-slot storage is a separate capability (`IDevicePresetStore`) that future pure software engines do not have.

```cpp
struct TonePreset;
struct EngineCapabilities;
struct AudioBuffer;
struct ToneScore;

class IToneEngine {
public:
    virtual ~IToneEngine() = default;
    virtual EngineCapabilities capabilities() const = 0;
    virtual bool validate(const TonePreset&) const = 0;
    virtual void applyPreset(const TonePreset&) = 0;
};

class IToneRenderer {
public:
    virtual ~IToneRenderer() = default;
    // Conceptual blocking interface: production hardware jobs are asynchronous.
    virtual AudioBuffer render(const AudioBuffer& di) = 0;
};

class IToneEvaluator {
public:
    virtual ~IToneEvaluator() = default;
    virtual ToneScore evaluate(const AudioBuffer& actual,
                               const AudioBuffer& reference) = 0;
};
```

These are **conceptual**, not final API contracts. Production interfaces need typed errors, cancellation, timeouts, sample-rate/channel specifications, device state checks, thread ownership, and persistence boundaries.

### 5.3 Threading constraints

- Qt GUI thread: never block on USB, analysis, network or recording.
- MIDI/device control worker: serialize device operations; manage timeouts and firmware-specific messaging.
- Audio I/O callback: no blocking I/O, mutex waits, network or unbounded allocation.
- Analysis/optimizer worker: CPU-intensive features and candidate selection.
- Persistent tasks: checkpoint after each validated candidate; release hardware safely on cancel/failure.
- Future VST3 callback must be real-time safe and cannot directly invoke hardware optimizer workflows.

## 6. Data & preset semantics

### 6.1 Three distinct versions of a preset

1. **Local preset**: saved in SQLite/JSON, with history and metadata.
2. **Device edit buffer**: currently active, potentially unsaved working state.
3. **Device stored preset**: confirmed persisted in a named hardware slot.

The application must never treat these as interchangeable. UI shows dirty/saved/synced status with actual device read-back verification when available.

### 6.2 Suggested entities

- `TonePreset`: UUID, name, `engine_id`, engine/firmware version, ordered module states, typed raw parameter values, tags and notes.
- `EffectModuleState`: module/slot identity, enabled flag, model ID, validated parameters, order constraints.
- `EngineCapabilities`: supported model IDs, parameter ranges/steps/units, legal chain and routing constraints, export/storage capabilities.
- `ToneProject`: reference audio, DI variants, objective configuration, search history, user decisions.
- `CandidateResult`: preset snapshot, waveform reference, objective breakdown, timestamp, evaluation conditions.
- `Setlist`: ordered song/section items and target device slot mapping.
- `DeviceBackup`: device identity, firmware, slot list, capture time, verification hash/status.

Store exact device raw values and their mapping metadata; normalized `[0,1]` values may be derived for search but must not replace raw precision. A song/tonal goal may have **separate engine-specific presets**; do not assume numerical equivalence between hardware and future VST modules.

## 7. Hardware integration & safety

### 7.1 Unknowns that must be confirmed empirically

- Actual MIDI/SysEx port and command behavior for the user's precise Ampero One hardware/firmware.
- Parameter and effect model IDs, ranges, offsets and effect-order constraints.
- Ability to read/write live edit buffer, list slots, save persistently, and read back.
- USB reamp routing, available sample rates, latency, driver ownership, and round-trip stability.

Existing reverse engineering projects are **research leads**, not automatically compatible implementations. Keep a `docs/AMPERO_PROTOCOL.md` evidence log with `verified / inferred / unknown` status and firmware identifier for every command. Read-only capture and backups should precede writes.

### 7.2 Safe sync transaction

1. Detect device and capabilities; ensure hardware identity and firmware match mappings.
2. Show source local preset and exact destination slot.
3. Back up affected slots, verify recoverability and preview overwrite.
4. Require explicit user confirmation.
5. Serialize write operation; avoid power/cable interruptions where possible.
6. Read back the persisted slot and compare against expected supported fields.
7. Mark **synced** only after confirmation. If verification fails, show partial failure and recovery options.

Do not overwrite without a verified backup where supported. For unverified protocol paths, disable destructive actions.

### 7.3 Reamp pipeline

`candidate -> validated parameter write -> state settles -> DI playback -> hardware output capture -> latency alignment -> quality checks -> feature extraction -> score -> checkpoint`

Capture/compare must account for clipping, signal level, stale reverb tails, routing changes, device gain, driver/sample rates and time alignment. Use a deterministic suite of DI clips to test single-note attack, sustained notes and chords. Preserve raw captures for audit/debugging.

## 8. Tone matching & human feedback

### 8.1 Two evaluation modes

**Aligned matching:** same DI performance processed into target and candidate. Use aligned multiresolution STFT, envelope and relevant dynamics losses. This is the first benchmark and reliable early MVP.

**Reference matching:** unrelated target guitar stem and DI recording. Compare more performance-tolerant timbral statistics, spectral envelopes and perceptual features. Different notes, pickups, playing style, overdubs and production effects create inherent uncertainty; do not promise exact reconstruction.

### 8.2 Objective design

Conceptual weighted loss:

```text
L = w_spectral * L_spectral
  + w_dynamic  * L_dynamic
  + w_harmonic * L_harmonic
  + w_spatial  * L_spatial
  [+ optional perceptual term]
```

Display component scores and normalized comparisons rather than an unvalidated “97% identical” number. Loudness-match for fair A/B, but keep level measurements for physical output calibration.

### 8.3 Search strategy

- MVP: fixed Drive/AMP/CAB chain, 4–8 legal parameters, random search + coordinate/local search baseline.
- Intermediate: CMA-ES or TPE, multiple starts, parameter locks, staged EQ/space adjustment.
- Advanced: candidates for different effect models; structure-aware search only after stable continuous optimization.
- Optional: short clips / cheaper metrics first, full clips and perceptual checks for finalists.
- Always store best-so-far, allow user to select a non-best candidate, and stop/cancel safely.

### 8.4 Human-in-the-loop

- Explicit A/B and candidate history.
- `keep this`, `try again`, `continue from here`, `lock module`, `restore previous`.
- User preference outranks numerical score.
- Future natural-language requests must be translated to **validated** parameter changes; never permit LLM output to directly control raw MIDI.

## 9. Optional future software engine and DAW integration

- Shared C++ core contains no Qt/JUCE dependencies.
- Future software renderer may use external amp-model technology, cabinet IR and DSP; that is a separate project, **not** needed for hardware tone matching.
- JUCE may be introduced to build REAPER/Cubase VST3 analysis or audio-processing plugins.
- DAW plugin shares analysis/preset-domain code, but device control remains in the desktop service/process, communicating via local IPC when necessary.
- A software tone engine and an Ampero native preset are distinct targets; matching one does not automatically export equivalent parameters to the other.

## 10. Proposed repository layout

```text
do-we-stay-mute/
├── CMakeLists.txt
├── README.md
├── docs/
│   ├── DESIGNE.md
│   ├── ROADMAP.md
│   ├── AMPERO_PROTOCOL.md           # created during M0
│   └── UI_STYLE.md                  # optional detailed spec later
├── core/
│   ├── audio/
│   ├── matching/
│   ├── optimizer/
│   ├── preset/
│   └── engine/
├── backends/
│   └── ampero_one/
│       ├── midi/
│       ├── models/
│       ├── presets/
│       └── reamp/
├── services/
│   ├── library/
│   ├── device_sync/
│   ├── session/
│   └── llm/                      # later
├── app/
│   └── desktop/
│       ├── pages/
│       ├── components/
│       ├── theme/
│       └── viewmodels/
├── assets/
│   ├── textures/
│   └── icons/
├── tests/
└── tools/
    └── cli/
```

Only create directories needed in the current milestone. Treat UI text, theme tokens and feature flags as resources rather than hardwired in domain code.

## 11. Quality, verification and limitations

### Quality gates

- No unconfirmed MIDI write without safeguards.
- Every state-changing device command logged with outcome, but never log secrets.
- Local preset integrity tested across restarts; schema version and migrations.
- On disconnect, fail gracefully and preserve last known local snapshot.
- Evaluation results repeatable enough on a fixed known DI/preset to guide optimization.
- A/B playback level matched, with clipping warnings and waveform visibility.
- UI keyboard/focus/contrast review for all five screens.
- On-device preset remains usable after physically disconnecting the computer.

### Main risks

| Risk | Mitigation |
|---|---|
| Device protocol mismatch | Firmware-scoped capability registry, safe command tests and read-back |
| Write damages or overwrites preset | Backup, explicit slot preview, transactional verification |
| Reamp instability / round-trip timing | Dedicated audio routing test harness and alignment |
| Metric optimizes the wrong thing | Component scores, held-out DI, listening tests and manual override |
| Huge mixed discrete/continuous space | Progressive search, locking and small valid candidate pools |
| Zine styling harms usability | Functional labels, high contrast, accessible focus and minimal grain |
| Premature VST3 complexity | Engine-neutral core only; defer actual software DSP/plugin |

## 12. Definition of success

The project succeeds when the author can: find a guitar tone from a reference in a convenient dorm workflow; adjust or iterate with real Ampero One audio feedback; collect and revisit good presets; safely sync a rehearsal setlist; and perform with the pedal unplugged from the computer. Visual identity should feel personal and distinctly DIY without obstructing basic operations.

**Near-term execution:** follow [`ROADMAP.md`](./ROADMAP.md); start with device compatibility and a small end-to-end loop, not a full visual polish or VST3 engine.
