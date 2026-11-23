# Ampero One protocol evidence

This is an evidence log, not a claim that a compatible control protocol exists. All state-changing commands are disabled until validated against the exact hardware model and firmware.

| Capability or command | Status | Evidence / next check |
|---|---|---|
| Windows MIDI endpoint enumeration | verified for the development PC | `device_probe` uses WinMM capability queries only; record output with pedal connected and disconnected. |
| Ampero One Windows endpoint identity | verified for connected PC | Connected/disconnected inventory delta and present PnP entries show `USB\VID_84EF&PID_001F` with status `OK`. This identifies the device, not its MIDI protocol. |
| WinMM MIDI port open/close | verified for connected PC | `device_probe --check-open-ampero` opened and closed the uniquely named input and output without starting receive or sending data. |
| Firmware version | verified by user reading device | Ampero One firmware `V1.2` reported on 2026-11-24; not queried over USB. |
| Official editor package | downloaded, not installed | Hotone lists Ampero Editor V1.3.0 for Windows as compatible with Ampero One firmware V1.2. Runtime behavior is still unverified. |
| Harmless state read | unknown | Capture official editor traffic or documented read command for this firmware. |
| Parameter ID, bounds, and raw encoding | unknown | Verify against a disposable preset before adding any write implementation. |
| Live edit-buffer write and read-back | unknown | Back up first, test one reversible parameter change, and restore original value. |
| Persistent slot read/write and read-back | unknown | Do not implement a slot write from an inferred packet format. |
| USB audio reamp route and latency | unknown | Probe interfaces, then capture a known DI through physical hardware. |

## Development PC observation (2026-11-23)

`device_probe --json` completed successfully on Windows NT 10.0.26300.0. It reported **0 MIDI inputs** and **1 MIDI output** (`Microsoft GS Wavetable Synth`, manufacturer 1, product 27). The JSON parsed successfully with PowerShell `ConvertFrom-Json`. No Ampero One endpoint was visible in this run; device connectivity and firmware remain unverified. This observation says nothing about whether the pedal can expose MIDI when connected.

`audio_probe --json` reported **1 legacy audio input** (`麦克风阵列 (Realtek(R) Audio)`) and **1 legacy audio output** (`扬声器 (Realtek(R) Audio)`), both with 2 channels and WinMM format mask `1048575`. These are PC endpoints, not verified pedal routes. The mask is an API capability field; it does not confirm a particular sample rate, ASIO driver, routing, latency, or successful recording.

## Connected Ampero One observation (2026-11-24)

The user connected and powered on an Ampero One and reported firmware **V1.2** from its display. The read-only probes then reported:

| Interface | Added endpoint | Reported capability |
|---|---|---|
| MIDI input | `Ampero One Subdevice` | WinMM manufacturer 1, product 25, driver version 256 |
| MIDI output | `Ampero One Subdevice` | WinMM manufacturer 1, product 26, driver version 256 |
| Audio input | `线路 (Ampero One)` | 2 channels; legacy format mask 1048575 |
| Audio output | `扬声器 (Ampero One)` | 2 channels; legacy format mask 1048575 |

Windows PnP also reports present USB entries with `VID_84EF&PID_001F`, all status `OK`. The probe's numeric port IDs are enumeration positions, not stable device identifiers; they may change after reconnecting or when other devices appear. The inventory probes opened no port and performed no MIDI message, audio playback, or capture. The control protocol, usable sample rates, audio routing, and persistent preset storage remain **unknown**.

Windows lists `HOTONE AUDIO USB Audio Device Driver v5.41.2` as installed, and its control-panel process was running during this check. This confirms driver installation, not an operational ASIO reamp path. The Ampero preset editor and its version were not found in the installed-programs list.

`device_probe --check-open-ampero` also completed successfully: the MIDI input and output each opened and closed. The test matches the exact Windows name `Ampero One Subdevice` and refuses missing or ambiguous matches. Port access is verified, while any command response and actual parameter control remain unknown.

## Matching official editor package (2026-11-24)

Hotone's [software support page](https://www.hotone.com/support/3) lists **Ampero Editor V1.3.0 for Windows** as compatible with Ampero One firmware V1.2. The [official ZIP](https://res.hotoneaudio.com/prod/support/Ampero%20Editor%20Setup%201.3.0%20for%20Windows.1623122082082.zip) was saved at `D:\musiccccc\Hotone\Ampero Editor Setup 1.3.0 for Windows.zip` (104,537,323 bytes). Its MD5 `4013937e27abc8f2bbe7da09f94ef8d8` matches the server's `Content-MD5` header; the ZIP integrity check passed and contains `Ampero Editor Setup 1.3.0 for Windows.exe` and release notes. Local SHA-256: `4df82900826ef4a2ddbfa20a0dadf248df70ba774cdc550f45d5e578599cf9e4`. The package has **not** been installed or executed.

## Safe probe

Build the project, connect the device, then run `build/Debug/device_probe.exe --json` and save the output outside the repository if it contains machine-specific device details. Repeat after disconnecting. The tool opens no MIDI port and sends no data.

Run `build/Debug/audio_probe.exe --json` with the pedal connected and disconnected, and compare the lists. A real reamp test must separately play a known DI through the selected hardware route, capture its output, and measure clipping, silence, latency, and repeatability.

No MIDI write or persistent slot-save command has been verified. Manual editing through the official software remains the fallback.
