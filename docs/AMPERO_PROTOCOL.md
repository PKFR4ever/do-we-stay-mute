# Ampero One protocol evidence

This is an evidence log, not a claim that a compatible control protocol exists. All state-changing commands are disabled until validated against the exact hardware model and firmware.

| Capability or command | Status | Evidence / next check |
|---|---|---|
| Windows MIDI endpoint enumeration | verified for the development PC | `device_probe` uses WinMM capability queries only; record output with pedal connected and disconnected. |
| Ampero One endpoint identity | unknown | Compare enumerations and check Windows Device Manager and the official editor. Endpoint name alone is not protocol evidence. |
| Firmware and editor versions | unknown | Record from hardware screen and official editor. |
| Harmless state read | unknown | Capture official editor traffic or documented read command for this firmware. |
| Parameter ID, bounds, and raw encoding | unknown | Verify against a disposable preset before adding any write implementation. |
| Live edit-buffer write and read-back | unknown | Back up first, test one reversible parameter change, and restore original value. |
| Persistent slot read/write and read-back | unknown | Do not implement a slot write from an inferred packet format. |
| USB audio reamp route and latency | unknown | Probe interfaces, then capture a known DI through physical hardware. |

## Development PC observation (2026-11-23)

`device_probe --json` completed successfully on Windows NT 10.0.26300.0. It reported **0 MIDI inputs** and **1 MIDI output** (`Microsoft GS Wavetable Synth`, manufacturer 1, product 27). The JSON parsed successfully with PowerShell `ConvertFrom-Json`. No Ampero One endpoint was visible in this run; device connectivity and firmware remain unverified. This observation says nothing about whether the pedal can expose MIDI when connected.

`audio_probe --json` reported **1 legacy audio input** (`麦克风阵列 (Realtek(R) Audio)`) and **1 legacy audio output** (`扬声器 (Realtek(R) Audio)`), both with 2 channels and WinMM format mask `1048575`. These are PC endpoints, not verified pedal routes. The mask is an API capability field; it does not confirm a particular sample rate, ASIO driver, routing, latency, or successful recording.

## Safe probe

Build the project, connect the device, then run `build/Debug/device_probe.exe --json` and save the output outside the repository if it contains machine-specific device details. Repeat after disconnecting. The tool opens no MIDI port and sends no data.

Run `build/Debug/audio_probe.exe --json` with the pedal connected and disconnected, and compare the lists. A real reamp test must separately play a known DI through the selected hardware route, capture its output, and measure clipping, silence, latency, and repeatability.

No MIDI write or persistent slot-save command has been verified. Manual editing through the official software remains the fallback.
