# Development environment

Observed on 2026-11-23 and updated after the device was connected on 2026-11-24:

| Item | Observed value |
|---|---|
| OS | Microsoft Windows NT 10.0.26300.0 |
| CMake | 3.31.0 |
| C++ compiler | MSVC 19.41.34123.0, Visual Studio 17 2022 generator |
| Ampero One model/firmware | Ampero One, firmware V1.2 reported by the user from the device display |
| Official editor | Hotone V1.3.0 Windows ZIP downloaded for firmware V1.2; not installed or executed |
| USB/ASIO driver | HOTONE AUDIO USB Audio Device Driver v5.41.2 installed |
| Cable/audio interface | USB device present as `VID_84EF&PID_001F`; other audio connections not observed |
| Visible audio endpoints | Realtek microphone array/speakers and Ampero One line input/speaker output via WinMM |
| Visible MIDI endpoints | `Ampero One Subdevice` input and output via WinMM |

The M0 CLI tools can inspect the PC without changing device state. Protocol behavior and audio routing still require separate validation; endpoint visibility alone does not establish them.
