# Ampero One protocol evidence

This is an evidence log, not a claim that a compatible control protocol exists. All state-changing commands are disabled until validated against the exact hardware model and firmware.

| Capability or command | Status | Evidence / next check |
|---|---|---|
| Windows MIDI endpoint enumeration | verified for the development PC | `device_probe` uses WinMM capability queries only; record output with pedal connected and disconnected. |
| Ampero One Windows endpoint identity | verified for connected PC | Connected/disconnected inventory delta and present PnP entries show `USB\VID_84EF&PID_001F` with status `OK`. This identifies the device, not its MIDI protocol. |
| WinMM MIDI port open/close | verified for connected PC | `device_probe --check-open-ampero` opened and closed the uniquely named input and output without starting receive or sending data. |
| Passive WinMM MIDI input capture | verified for connected PC | `midi_capture --seconds 5` opened and started the Ampero input while Editor 1.3.0 was running, then stopped and closed it cleanly. The idle interval produced zero events. |
| Editor-to-Ampero USB transfer metadata | verified for connected PC | A device-scoped Windows USB ETW trace during user-confirmed preset switching recorded 30 successful 4-byte bulk OUT transfers on endpoint `0x03`; decoded events did not contain packet bytes. |
| Editor preset-switch MIDI API calls | observed and device-matched | A bounded hook in Editor 1.3.0 recorded 25 pairs of Bank Select MSB (`B0 00 01`) and Program Change (`C0 pp`) calls. A read-only capability query matched their output handle to `Ampero One Subdevice`. |
| Editor P01 slot-to-MIDI mapping | observed for P01-1 through P01-3 | A user-labeled five-click trace mapped P01-1/2/3 to Bank Select MSB 1 and Program Change 0/1/2. Other slots, device read-back, and direct project-controlled switching remain unverified. |
| Editor FX1 Comprosso Sustain message | observed for one P01-2 working-buffer interaction | Three user-labeled value changes matched the final data byte of a 19-byte outgoing SysEx message. The official V1.2 manual lists a 0–100 UI range. Other command fields, device acknowledgment and raw parameter identity remain unverified. |
| Second FX1 Comprosso knob capture | observed, knob identity uncertain | A capture intended for Output produced 15 return-code-zero WinMM calls with 19-byte payloads whose only varying byte followed values 49–52. The user later said they may have adjusted left Sustain instead. The trace is not Output evidence. |
| Editor FX1 Comprosso Output message | observed for one right-knob working-buffer interaction | With left Sustain held at 25, a right-Output-only capture produced three 19-byte messages. Byte 15 was `01` versus `00` in the Sustain-labeled trace; byte 17 followed 51, 49, 50. The output handle resolved to Ampero One. Device acknowledgment, read-back and safe write remain unverified. |
| USB audio input capture via WinMM | verified for connected PC | `audio_capture --seconds 2` recorded a valid stereo PCM16 WAV from the uniquely named Ampero One input at 48 kHz. The first run's signal source and reamp routing remain unexplained. |
| WinMM PCM16 format query | verified for connected PC | `audio_probe --query-ampero-formats` returned driver acceptance for mono/stereo 44.1, 48, and 96 kHz on both the unique Ampero One input and output. `WAVE_FORMAT_QUERY` opens no stream; acceptance is not an ASIO, playback, or REAMP result. |
| Guitar input to USB recording path | verified for connected PC | User-confirmed playing and quiet runs with the same guitar connection and volume differed by about 230 times in RMS; reamp playback remains unverified. |
| Firmware version | verified by user reading device | Ampero One firmware `V1.2` reported on 2026-11-24; not queried over USB. |
| Official editor package | downloaded; editor running | Hotone lists Ampero Editor V1.3.0 for Windows as compatible with Ampero One firmware V1.2. The user installed and connected the editor; its process reports ProductVersion 1.3.0. |
| Harmless state read | unknown | Capture official editor traffic or documented read command for this firmware. |
| Parameter ID, bounds, and raw encoding | unknown | Verify against a disposable preset before adding any write implementation. |
| Typed local preset/capability model | implemented offline; Ampero mapping unknown | `dwsm_core` validates structural fields and values against firmware-scoped capability fixtures. No V1.2 model or parameter ID has been verified, and device-write validation remains disabled. |
| Live edit-buffer write and read-back | unknown | Back up first, test one reversible parameter change, and restore original value. |
| Persistent slot read/write and read-back | unknown | Do not implement a slot write from an inferred packet format. |
| USB audio reamp route and latency | headphone playback verified; no USB input return observed on V1.2 | The official V1.2 manual documents Dry/Effect recording modes but no REAMP switch; the user confirmed the hardware screen has no REAMP option. A route probe after Windows was unmuted made an eight-second test tone audible through the pedal's headphones, while the simultaneous USB input capture remained within ±1 PCM16 step with both recording channels set to Effect. No effects-chain playback or round-trip latency is established. |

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

Windows lists `HOTONE AUDIO USB Audio Device Driver v5.41.2` as installed, and its control-panel process was running during this check. This confirms driver installation, not an operational ASIO reamp path. The Ampero preset editor was not found in the installed-programs list at that time; the user installed it later.

`device_probe --check-open-ampero` also completed successfully: the MIDI input and output each opened and closed. The test matches the exact Windows name `Ampero One Subdevice` and refuses missing or ambiguous matches. Port access is verified, while any command response and actual parameter control remain unknown.

## Matching official editor package (2026-11-24)

Hotone's [software support page](https://www.hotone.com/support/3) lists **Ampero Editor V1.3.0 for Windows** as compatible with Ampero One firmware V1.2. The [official ZIP](https://res.hotoneaudio.com/prod/support/Ampero%20Editor%20Setup%201.3.0%20for%20Windows.1623122082082.zip) was saved at `D:\musiccccc\Hotone\Ampero Editor Setup 1.3.0 for Windows.zip` (104,537,323 bytes). Its MD5 `4013937e27abc8f2bbe7da09f94ef8d8` matches the server's `Content-MD5` header; the ZIP integrity check passed and contains `Ampero Editor Setup 1.3.0 for Windows.exe` and release notes. Local SHA-256: `4df82900826ef4a2ddbfa20a0dadf248df70ba774cdc550f45d5e578599cf9e4`. The user later installed and launched the editor.

## Editor connected and passive input capture (2026-11-24)

The user reported that Ampero Editor is connected and provided a screenshot showing **Ampero Editor 1.3.0** with a populated Ampero One preset and effect chain. The running executable at `D:\musiccccc\Hotone\Ampero Editor\Ampero Editor.exe` reports ProductVersion `1.3.0`. This is evidence of the editor session, not of a documented control protocol.

With that session open, `device_probe --check-open-ampero` still opened and closed both WinMM ports successfully. A 5-second `midi_capture --seconds 5` run opened and started the Ampero MIDI input, received **0 MIDI events** while the editor screen was idle, and stopped and closed the input successfully. The tool sent no MIDI data, did not change a preset, and did not save preset contents. An idle input trace cannot reveal host-to-device traffic, prove which transport the editor uses, or establish a read command. An active interaction or bidirectional transport trace is needed for the next protocol step.

The user then ran `midi_capture --seconds 20 --arm` in the local terminal. After the five-second countdown and `LISTENING NOW` prompt, they switched among several presets in Ampero Editor without saving. The bounded capture ended normally with **0 MIDI input events**. A subsequent `device_probe --check-open-ampero` opened and closed both Ampero WinMM ports successfully, so this is an observed empty device-to-host trace during the stated interaction, not a missing endpoint. It does not observe editor-to-device messages or other USB transports. A bidirectional USB trace is still required to identify a command or conclude how the editor communicates.

## Windows USB ETW attempt (2026-11-25)

Windows' built-in USB ETW providers (`USBXHCI`, `UCX`, `USBHUB3`) were present. An elevated one-second smoke trace started and stopped successfully. A subsequent 55-second trace using `Default`, `FullDataBusTrace`, and `Rundown` keywords produced an ETL file that `tracerpt` decoded into 1,382 events. It is kept privately under ignored `build/`, since USB tracing may include traffic from other devices.

This trace cannot be attributed to Ampero One. Its four USBHUB3 device rundown entries listed other USB device identities, not `VID_84EF&PID_001F`; after the trace, `device_probe --check-open-ampero` found zero Ampero MIDI input/output endpoints, and Windows PnP did not list the Ampero USB identity. The initial endpoint inventory had shown Ampero, so its presence changed during this session. Do not infer a protocol or a negative traffic result from this ETL file. Reconnect the pedal and repeat with endpoint checks both before and after capture.

`tools/usb_etw_capture.ps1` performs those checks, waits for a local Enter key and five-second countdown, runs a bounded USB trace while the user changes existing presets, and stops the ETW session in a `finally` block. It stores raw output only under ignored `build/`; starting ETW may require an elevated PowerShell terminal. Its syntax and disconnected-device refusal were checked.

## Device-scoped USB ETW capture (2026-11-25)

After reconnecting, `device_probe --check-open-ampero` opened and closed both Ampero MIDI ports successfully. The user confirmed switching several existing presets in Ampero Editor during a 55-second trace. The capture script again opened and closed both ports after tracing. The ETL and decoded XML remain private under ignored `build/` (`ampero-usb-20261125-013648`).

The USBHUB3 rundown identifies `Ampero One` with `VID_84EF&PID_001F` and device handle `0x62F08FEFA3A8`. UCX endpoint rundown maps bulk OUT endpoint `0x03` and bulk IN endpoint `0x83` to that same device. Filtering UCX transfer events by its device handle and pipe found **30 dispatches** to `0x03`, each with a requested transfer length of **4 bytes**, and **30 successful completions**. They occurred as 15 close pairs over about 11 seconds during the user's interaction. No UCX bulk/interrupt dispatch was recorded on `0x83` in this trace, consistent with the earlier zero-event WinMM input observation. The timing and user report support an association with preset switching, but no individual transfer has been matched to a specific preset action.

The UCX events decoded by `tracerpt` contain URB headers, buffer *pointers*, and lengths; they do **not** contain the four packet bytes. Although the trace enabled `FullDataBusTrace`, this result cannot reveal the MIDI command, parameter encoding, or whether the editor uses an additional transport. The current evidence supports host-to-device USB traffic and no observed MIDI input response during the window, not a verified device-control protocol. No project tool sent a MIDI command or changed a preset.

Run `powershell -NoProfile -File tools/analyze_usb_etw.ps1 -TracePath build/ampero-usb-20261125-013648.etl` to reproduce the device-filtered transfer summary. The analyzer requires an Ampero VID/PID rundown and endpoint mapping before reporting counts; it rejects the earlier disconnected-device trace. It reads transfer metadata only and keeps decoded XML beside the private ETL under `build/`.

## Editor WinMM call observation (2026-11-25)

The installed `Ampero Editor.exe` imports Windows' `midiOutShortMsg`, `midiOutLongMsg`, and `midiOutMessage`. A local Frida 17.26.3 wheel was installed only into ignored `build/frida-py`; no system USB capture driver was installed. `tools/midi_api_capture.py` temporarily attaches read-only interceptors to the running editor for a bounded interval, records arguments to a private JSONL file under ignored `build/`, then detaches. It makes no MIDI send call and does not save a preset. Attaching changes the editor's in-memory code temporarily, so use it only when the editor has no unsaved work. A two-second idle check detached cleanly and left the editor responsive.

An initial 55-second capture recorded zero calls to `midiOutShortMsg` or `midiOutLongMsg`; the user confirmed they had missed that interaction window. It is **not** negative protocol evidence. A subsequent 120-second capture with the user prepared recorded 2,410 WinMM API calls: 2,360 `midiOutMessage` calls and 50 `midiOutShortMsg` calls, with no hook errors. The `midiOutMessage` calls used only message IDs 2060 and 2061, including in an idle one-second control run; this is consistent with background interface queries rather than the observed preset-switch short-message sequence. The 50 short-message calls occurred in 25 close pairs over about 13.5 seconds, all on one output handle. The read-only `tools/identify_midi_handle.py` capability query in the editor process resolved that handle to **`Ampero One Subdevice`**, manufacturer 1, product 26.

Every pair was `B0 00 01` followed within a millisecond by `C0 pp` on MIDI channel 1, with `pp` varying from 53 to 85 across the clicks. By the [MIDI Association's message definitions](https://midi.org/midi-1-0-control-change-messages) and [message summary](https://midi.org/summary-of-midi-1-0-messages), these are Bank Select MSB 1 and Program Change. The third byte captured from the Windows DWORD for `C0` is not part of the two-byte Program Change message; [Microsoft's `midiOutShortMsg` documentation](https://learn.microsoft.com/en-us/previous-versions/ms711640%28v%3Dvs.85%29) explains that data-byte count depends on the status byte. This establishes the editor's outgoing preset-switch message form for this session, but not which UI slot maps to each `pp`, a device response, or a safe write/read-back workflow. The earlier USB ETW trace independently showed pairs of 4-byte bulk OUT transfers while presets were switched, but the two traces were taken in separate interaction windows and are not packet-by-packet correlated.

For a repeat capture, install the official Frida wheel locally with `python -m pip install --target build/frida-py --only-binary=:all: --index-url https://pypi.org/simple frida==17.26.3`, then run `python tools/midi_api_capture.py --seconds 30 --arm` in a terminal with permission to attach to the editor process. Start switching only when that terminal prints `CAPTURING NOW`; no chat timing is needed. Use `python tools/analyze_midi_api.py build/ampero-midi-api-<timestamp>.jsonl` to summarize short messages and ignore the background API-call count. While that editor process remains open, pass a handle from the private trace to `python tools/identify_midi_handle.py <handle>` to check its endpoint name. Keep raw traces private. No project device-write command has been added.

### User-labeled preset clicks (2026-11-25)

The user ran a local 20-second armed capture and reported clicking **P01-1, P01-3, P01-1, P01-2, P01-3** in that order. Its private trace (`build/ampero-midi-api-20261125-022410.jsonl`) contains exactly five Bank Select/Program Change pairs, with Bank Select MSB **1** on every pair and Program Change values **0, 2, 0, 1, 2**. The repeated P01-1 and P01-3 observations agree. A fresh read-only `midiOutGetDevCapsW` query resolved the output handle to `Ampero One Subdevice` (manufacturer 1, product 26). Thus the observed Editor mapping for these three user preset slots is:

| Editor slot | Bank Select MSB | Program Change |
|---|---:|---:|
| P01-1 | 1 | 0 |
| P01-2 | 1 | 1 |
| P01-3 | 1 | 2 |

Reproduce the labeled summary with `python tools/analyze_midi_api.py build/ampero-midi-api-20261125-022410.jsonl --labels P01-1 P01-3 P01-1 P01-2 P01-3`. The analyzer rejects a label count mismatch or conflicting repeated labels. This is a correlation between user-reported Editor clicks and observed outgoing API calls, not proof of the full bank formula, a device acknowledgment, or a safe persistent write. No project tool sent a MIDI command.

### FX1 Sustain working-buffer observation (2026-11-25)

In preset **P01-2 (Sparkling OD)**, the user changed the FX1 **Comprosso** compressor's visible Sustain value from 50 to 52, then to 39 (reported as "thirty-something"), then to 51 during a locally armed 30-second capture. The private trace (`build/ampero-midi-api-20261125-023042.jsonl`) has exactly three `midiOutLongMsg` calls on the handle subsequently resolved by a read-only capability query to `Ampero One Subdevice`. All three payloads are 19 bytes. Their only differing byte is zero-based offset **17**, with values **52, 39, 51**, matching the reported UI sequence. The common byte pattern is `F0 21 25 7F 4D 50 2D 50 12 10 01 00 02 00 00 00 00 vv F7`, where `vv` is the observed value. Run `python tools/analyze_midi_api.py build/ampero-midi-api-20261125-023042.jsonl --values 52 39 51` to reproduce the offset comparison. The user subsequently restored the display to its original value **50** without pressing Store and supplied a screenshot showing P01-2, FX1 Comprosso, Sustain 50, and the Editor's unsaved-change asterisk.

The [official Ampero One V1.2 manual](https://res.hotoneaudio.com/prod/support/Ampero%20One_Online%C2%A0Manual_EN_Firmware%20V1.2_211207.1639020771035.pdf) lists Comprosso Sustain as `0~100` and Output as `0~100`. This verifies the displayed range for that effect, not the meaning or legal values of every field in the captured message. The trace did not record WinMM return codes, device acknowledgment, a read-back, or a save operation. The value correlation does **not** authorize a project device-write command. Later captures record WinMM return codes; a one-second idle check of that revised observer returned 20 background calls with code 0 and detached cleanly.

### Second FX1 knob capture with uncertain control (2026-12-06)

After the user reconnected the pedal, `device_probe --check-open-ampero` opened and closed both Ampero One MIDI endpoints without sending a message. Ampero Editor was running. The user was asked to change P01-2 FX1 Comprosso **Output** from 50 to 51 and back during a locally armed 20-second capture, without storing the preset. They reported that the actual movements were less precise, approximately 50→52→49→51→50, and subsequently said they **may have adjusted the left Sustain knob**. This capture cannot identify Output.

The private trace `build/ampero-midi-api-20261206-180408.jsonl` contains 15 `midiOutLongMsg` calls, each with WinMM return code **0** and a 19-byte payload. There were no `midiOutShortMsg` calls. The only byte varying within the long messages is offset 17, with values **49, 50, 51, 52, 51, 50, 49, 50, 51, 50, 49, 51, 52, 51, 50**. This is compatible with the user's approximate value report and ends at 50. Every other byte is identical to the earlier Sustain-labeled trace; the long payload contains no distinguishable parameter selector. Reproduce the comparison with `python tools/analyze_midi_api.py build/ampero-midi-api-20261206-180408.jsonl --compare-long-trace build/ampero-midi-api-20261125-023042.jsonl`.

The identical payloads do not establish that both UI controls address the same device parameter. The user may have adjusted Sustain in both sessions. A WinMM return code of 0 reports API acceptance, **not** device acknowledgment or a read-back. The raw parameter identity remains unknown; do not replay these bytes as a project write command.

### FX1 Output right-knob observation (2026-12-06)

The user then performed a separate locally armed capture while adjusting **only the right Output knob** in P01-2 FX1 Comprosso. They confirmed that the left Sustain display remained **25** throughout and had already been 25 before this test, correcting our earlier assumption that it was 50. They also confirmed that right Output ended at **50**. The trace `build/ampero-midi-api-20261206-181935.jsonl` contains exactly three `midiOutLongMsg` calls, with values **51, 49, 50** at offset 17; the 49 appears to be an overshoot during the intended 50→51→50 adjustment. Each call returned WinMM code 0. A read-only `midiOutGetDevCapsW` query, while the same Editor process was still running, resolved the captured output handle to **Ampero One Subdevice** (manufacturer 1, product 26).

All three new payloads have byte **01** at zero-based offset **15**, whereas the earlier Sustain-labeled capture and the uncertain second knob capture have byte **00** there. The remaining fixed bytes agree. Thus, in this observed Editor 1.3.0 / firmware V1.2 working-buffer context, byte 15 distinguishes the two user-labeled controls and byte 17 tracks the displayed value. Run `python tools/analyze_midi_api.py build/ampero-midi-api-20261206-181935.jsonl --compare-long-trace build/ampero-midi-api-20261125-023042.jsonl` to reproduce the constant-byte difference. This is an observed Editor output mapping, **not** proof that replaying the packet safely edits the device, nor that the device accepted it, nor a full model/parameter registry. No project MIDI message was sent and no preset was stored.

## USB audio input capture (2026-11-24)

With the editor session open, `audio_capture --seconds 2 --out build/ampero-idle-20261124.wav` opened the uniquely named Ampero One WinMM audio input and saved 93,086 frames (1.939 seconds) of 48 kHz, stereo, 16-bit PCM. `wav_probe` independently read the file as a valid WAV with the same metadata. Channel 1 peak/RMS were 0.1309/0.0279; channel 2 were 0.1311/0.0279; neither channel had full-scale samples. No playing was requested during this run, so the signal source is unknown.

The user then connected a guitar and reported playing throughout a 10-second recording. `audio_capture` saved 477,566 frames (9.949 seconds) at the same format; channel 1 peak/RMS were 0.1572/0.0320, channel 2 were 0.1569/0.0320, with no full-scale samples. A later 12-second recording captured channel RMS about 0.00014 and peak below 0.0008 throughout; the user reported that no playing occurred during its capture or the intended timing was missed. The user confirmed that the guitar remained connected and the guitar and pedal volume settings were unchanged. The played and quiet runs differ by about 230 times in channel-1 RMS, supporting a working guitar-to-USB-input signal path. The initial two-second high-level run remains unexplained. None of these checks establishes ASIO or DI playback/reamp routing. All sample WAV files are ignored by Git.

## Firmware-scoped USB audio routing (2026-11-24)

Hotone's [Ampero One manual for firmware V1.2](https://res.hotoneaudio.com/prod/support/Ampero%20One_Online%C2%A0Manual_EN_Firmware%20V1.2_211207.1639020771035.pdf) describes USB recording `REC MODE` on each channel (`Dry` or `Effect`), `REC LEVEL` (-20 to +20 dB), and `MONITOR LEVEL` (-20 to +6 dB). Its USB Audio section does not list a REAMP control. Hotone's [manual for firmware V2.0](https://res.hotoneaudio.com/prod/support/Ampero%20One%20Online%C2%A0Manual%20EN%20for%20Firmware%20V2.0.1691562616596.pdf) adds a REAMP switch and says that, when enabled, USB audio output 1/2 enters the effects chain. This manual comparison does not prove the V1.2 device lacks every possible input path, but it provides no basis to use USB playback as a reamp route on the current firmware. Hotone's [firmware support list](https://www.hotone.com/support/2) pairs Ampero One V2.0 with Editor V1.4.0; the user's current editor is V1.3.0. No firmware update was performed.

The user then inspected `GLOBAL → USB Audio` on the V1.2 pedal and reported **no REAMP option**. At the start of this check, `REC MODE (L)` and `(R)` were both `Effect`. For a DI/wet capture test, the user changed only the left recording mode to `Dry`, leaving the right at `Effect`. These global settings save automatically according to the V1.2 manual. After recording, the user confirmed the left mode was restored to `Effect`, so both recording modes are again `Effect`. No firmware update was performed.

The user ran `audio_capture --seconds 10 --out build/ampero-di-wet-local-01.wav --arm` in a local terminal. The `--arm` option waited for the user's Enter key and displayed a three-second countdown next to the recorder, avoiding chat/tool scheduling uncertainty. `wav_probe` read 476,606 frames (9.929 seconds) of stereo, 48 kHz, PCM16. Channel 1 peak/RMS were 0.1424/0.0113; channel 2 were 0.1358/0.0237; neither clipped. The channels had substantially different levels and a sample correlation of about -0.255. This is consistent with the user-selected `Dry`/`Effect` routing; the raw DI interpretation comes from the manual and the user's device setting, not from reverse-engineering the samples alone. The private recording remains ignored by Git.

### USB output-to-input route probe (2026-12-06)

The user confirmed that both `REC MODE (L)` and `(R)` displayed **Effect**. They used the locally armed `reamp_probe` to play the previously recorded **9.929-second mono DI** to the uniquely named Ampero One USB audio output, while keeping the guitar quiet. The probe attenuated the DI from peak 0.142 to at most -18 dBFS peak, started USB input recording one second before playback, and waited two seconds after playback. The output stream reported completion. The resulting private `build/ampero-usb-route-local-01.wav` is valid stereo PCM16 at 48 kHz, 618,686 frames / **12.889 seconds**.

`audio_route_report` measured both input channels at approximately **-96.7 dBFS RMS** before, during, and after playback, with no clipping. Every recorded sample in either channel was exactly **-1, 0, or +1** in PCM16 units; the maximum peak was -90.3 dBFS throughout. Thus this run did **not** return a measurable DI signal through the USB input. Earlier guitar-playing captures showed that the same USB input can record a real guitar signal.

The user repeated the same DI playback to `build/ampero-usb-route-local-02.wav`. It recorded **618,686 frames / 12.889 seconds** with the same ±1 PCM16-step maximum and about -96.7 dBFS RMS throughout. The user did not hear the DI from the pedal's headphone output. Because the DI is relatively quiet (about -39 dBFS RMS), a separate **3.000-second 440 Hz sine** at about -18 dBFS peak was played to the same Ampero USB output. Its private capture `build/ampero-usb-tone-route-local-01.wav` contains **286,046 frames / 5.959 seconds**. Again, both USB input channels were about -96.7 dBFS RMS before, during, and after playback, with every sample within ±1 PCM16 step. The user confirmed that guitar was audible through headphones connected directly to the Ampero One, but the test tone was not audible during playback. The output stream reported completion in all runs.

The user checked `GLOBAL → USB Audio → MONITOR LEVEL` and reported **0 dB**. They then noticed Windows playback was muted and unmuted it. A read-only Windows endpoint query found **扬声器 (Ampero One)** unmuted at master-volume scalar **0.490**; the older WinMM volume query read 65535 on both channels but did not reveal the mute state. With Windows unmuted, the user heard a new **eight-second 440 Hz** tone at -18 dBFS peak through headphones connected directly to the pedal. The simultaneous private `build/ampero-usb-tone-route-local-02.wav` contains **527,006 stereo frames / 10.979 seconds**. Both USB recording channels were still about **-96.7 dBFS RMS** before, during, and after the tone, and every sample remained within ±1 PCM16 step. There was no clipping.

This verifies USB playback **to the pedal's headphone monitor** once Windows was unmuted. It does **not** establish that USB playback enters the effects chain or returns to the USB recording channels on V1.2. The lack of a REAMP control is consistent with the missing effects-chain return, but the capture alone does not prove that no alternate routing exists. Neither a device round-trip latency nor automated reamping can be claimed. `tools/check_ampero_playback.ps1` now reports the Ampero playback endpoint's mute and master level without changing them, so future probes can check this prerequisite. No preset, MIDI command, or global setting was changed by the probe. All audio files remain private and ignored by Git.

### V2.0 reamp probe and Windows capture mute (2026-12-06)

The user installed Ampero Editor V1.4.0 and reported the pedal had updated to V2.0 after restarting from a transient black-screen/disconnected state. Windows again enumerated the Ampero One audio and MIDI endpoints. The user reported `REC MODE (L/R) = Effect/Effect` and `REAMP = ON`. The read-only playback endpoint check found `muted=False`, master scalar `0.490`.

An eight-second 440 Hz test tone played through the Ampero One USB output while the tool recorded both USB input channels. The user heard the tone in headphones plugged into the pedal. The private capture `build/ampero-usb-tone-route-v2-local-01.wav` contains 526,526 stereo PCM16 frames at 48 kHz. Both channels were about -96.7 dBFS RMS before, during, and after playback; every sample was within one PCM16 step of zero. A new capture-endpoint check then found **`线路 (Ampero One): muted=True, volume=1.000`** in Windows. This muted input invalidates the run as evidence against the V2.0 reamp route.

Windows capture mute was temporarily cleared and read back as `False`. Before a second test could begin, the user needed to disconnect the pedal. The armed probe was canceled before its countdown and wrote no second WAV. The device disappeared before Windows' original capture mute (`True`) could be restored; the mute state must be checked and restored when the pedal reconnects. The pedal's `REAMP` switch should also be turned off before ordinary use. No reamp return, round-trip latency, or repeatability has yet been verified on V2.0.

## Offline WAV level analysis (2026-11-24)

The new `wav_levels` tool independently streams saved PCM16 audio. On the user-confirmed guitar recording with both USB recording channels set to `Effect`, it measured channel RMS of -29.886 dBFS, peaks around -16.08 dBFS, no full-scale samples, and stereo correlation 0.983. On the quiet recording made with the same connection, volume, and `Effect` routing, channel RMS was about -77.06 dBFS and peak about -62 dBFS. The recording-to-baseline RMS difference was about 47.18 dB. This is a relative level comparison, not a calibrated signal-to-noise ratio. The separate `Dry`/`Effect` recording measured RMS -38.940/-32.491 dBFS, with zero full-scale samples and correlation -0.255. Its routing differs from the quiet baseline, so that baseline should not be interpreted as a noise-floor measurement for the dry channel. These recordings are private and ignored by Git.

The `wav_split` tool extracted the user-selected left `Dry` and right `Effect` channels from that 476,606-frame recording into two mono PCM16 WAVs at 48 kHz. Python's WAV reader confirmed each output was an exact sample-for-sample copy of its corresponding interleaved input channel. `wav_probe` confirmed each output's frame count and duration (9.929 seconds), and `wav_levels` reproduced the original per-channel levels. A repeated split refused to overwrite the existing left output, whose SHA-256 stayed unchanged. These two private WAVs remain ignored by Git.

`relative_latency` compared those two synchronized mono recordings by 1 ms RMS envelopes within a ±100 ms lag range. The aggregate peak placed the `Effect` envelope **96 frames / 2.00 ms** after the `Dry` envelope at 48 kHz (peak Pearson correlation 0.54, zero-lag correlation 0.47, off-peak margin 0.07). Three of four non-overlapping two-second windows agreed within 3 ms; the other window peaked near 16 ms. The tool rejects weak or broad aggregate peaks, reports window disagreement, and never operates on the pedal. This is one same-capture envelope observation, not a fixed processing latency, USB playback-to-capture latency, a verified reamp route, or a repeatability measurement. Effects and settings may alter the result. Reproduce with `build/Debug/relative_latency.exe build/ampero-di-local-01.wav build/ampero-wet-local-01.wav` while the private files remain available.

## Safe probe

Build the project, connect the device, then run `build/Debug/device_probe.exe --json` and save the output outside the repository if it contains machine-specific device details. Repeat after disconnecting. The tool opens no MIDI port and sends no data.

Run `build/Debug/audio_probe.exe --json` with the pedal connected and disconnected, and compare the lists. A real reamp test must separately play a known DI through the selected hardware route, capture its output, and measure clipping, silence, latency, and repeatability.

Run `build/Debug/midi_capture.exe --seconds 10` to listen to the exact Ampero MIDI input name for a bounded period. It reports event counts, short MIDI messages, and up to 16 bytes of each SysEx message. Keep any device-specific trace private. This is receive-only and cannot observe the editor's outgoing messages. Add `--arm` for an editor-interaction test: it opens the input, waits for Enter in the local terminal, counts down five seconds, prints `LISTENING NOW`, then listens for the requested interval and prints `Listening stopped`. An idle one-second armed run on 2026-11-24 returned zero events and closed normally. Chat messages are not used as timing cues.

No MIDI write or persistent slot-save command has been verified. Manual editing through the official software remains the fallback.

## Device-control error catalog (design gate)

The current read-only probes can establish endpoint visibility and report capability-query errors. They cannot classify a command timeout or write result because no V1.2 control command is verified. Future device operations must use these distinct failure classes and leave the local library intact:

| Class | Evidence required | Required response |
|---|---|---|
| Disconnected | Endpoint disappears or a verified transport reports removal | Stop the job; retain the last confirmed local preset and checkpoint. |
| Timeout | A documented command has no response within its defined deadline | Stop sending commands; report the command and uncertain device state. |
| Invalid model/parameter | Requested ID or value fails the firmware-scoped capability registry | Reject before sending any device data. |
| Partial write | A write starts but acknowledgment or read-back does not match | Never label the slot synced; show backup and recovery steps. |
| Firmware mismatch | Device identity/version differs from the verified registry | Disable all state-changing commands. |

The desktop writes a small rolling JSON-lines diagnostic log beside its selected SQLite library (`<library>.diagnostics.jsonl`, with one previous file). It records only UTC time and fixed lifecycle/endpoint-state codes such as `app_started`, `endpoints_complete`, and `endpoints_absent`; it does not record endpoint names, preset contents, audio paths, or MIDI payloads. Logging is best effort and does not prove a hardware command succeeded.
