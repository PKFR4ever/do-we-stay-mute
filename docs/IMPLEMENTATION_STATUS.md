# Implementation status (2026-11-24)

This is a tested-status companion to [ROADMAP.md](../ROADMAP.md). A local/offline feature does not imply control over Ampero One V1.2. The roadmap's acceptance gates remain open until the real-device checks pass.

| Area | Working now | Still required |
|---|---|---|
| M0 device and audio probes | Read-only MIDI/audio endpoint inventory, MIDI open/close, passive input capture, USB input recording with local arm cue, Dry/Effect split and WAV inspection. | Observe an actual read command, map a parameter and legal bounds, test reversible write/read-back, establish supported reamp playback, repeatability and latency. V1.2 exposes no REAMP switch in the user's observed USB menu. |
| M1 local presets | Typed preset and firmware-scoped capability model, JSON validation, SQLite revisions/search/tags/favorites, local editor plan, setlists, portable backup. | Verified Ampero model/parameter registry, device buffer and stored-slot read/write, backup and sync transaction, actual numeric controls. The current registry intentionally permits no Ampero writes. |
| M2 aligned matching | Mono PCM16 import, same-performance alignment and component distances, level-matched A/B preparation, bounded engine-neutral random/local search tested with a synthetic engine, and SQLite candidate records tied to exact preset revisions. | Real hardware renderer/orchestrator and automatic checkpoint wiring, measured repeatability, held-out riffs and listening assessment. The search baseline is not connected to the pedal. |
| M3 unrelated reference | Approximate cross-performance spectral-band, dynamics and attack-density profile in CLI and desktop, with an uncertainty warning. | Harmonic/ambience descriptors, staged and locked real-device optimization, several validated chains, practical listening evaluation. |
| M4 library and UI | Five-page charcoal shell, local revisions and diff, WAV source attachments with integrity checks, setlist planning, library backup, archived WAV levels, ToneProject history persisted in schema v4, and desktop project metadata/source/decision dialog. | Candidate scoring and insertion in desktop project workflow, full waveform and responsive/keyboard review, verified rehearsal slot sync and unplugged rehearsal check. |

## Hardware gate

The firmware is user-reported **V1.2**, and Editor **1.3.0** has connected in an earlier session. The latest `device_probe --json` inventory found the Ampero MIDI input/output and audio endpoints, and a MIDI input open/close check passed. A one-second idle receive-only capture saw zero events. The next useful observation is an active editor interaction during a bounded receive-only capture. The user currently cannot plug in a guitar, so guitar-dependent recordings are deferred. The capture only sees device-to-host MIDI, so zero events would not prove that the editor sends no commands. No MIDI write, firmware update, or persistent slot overwrite is authorized or implemented by these probes.

After a verified protocol and audio route exist, implement write safeguards in the order specified by [DESIGNE.md](../DESIGNE.md): affected-slot backup, exact overwrite preview, explicit confirmation, serialized write, persisted read-back, and failure recovery. Until then, manual editing in the official editor plus the local analysis/library workflow is the supported path.
