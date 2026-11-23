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

On Windows, `build/Debug/device_probe.exe --json` lists MIDI inputs and outputs without opening them or sending messages. See [protocol evidence](docs/AMPERO_PROTOCOL.md) before treating a listed port as Ampero control support.

`build/Debug/audio_probe.exe --json` lists Windows legacy audio inputs and outputs. It does not play or record audio, and its format mask is not proof of ASIO support or a working USB reamp route.

Audio recordings and device dumps are ignored by Git by default. Keep your own backup of any expendable test preset before hardware experiments.
