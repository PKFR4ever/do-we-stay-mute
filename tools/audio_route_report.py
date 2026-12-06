"""Report pre-playback, playback, and tail levels from a local USB route probe."""

from __future__ import annotations

import argparse
import math
import sys
import wave
from array import array
from pathlib import Path


def read_pcm16(path: Path, channels: int) -> tuple[int, list[array]]:
    with wave.open(str(path), "rb") as wav:
        if (wav.getcomptype() != "NONE" or wav.getsampwidth() != 2
                or wav.getnchannels() != channels):
            raise ValueError(f"{path}: expected {channels}-channel PCM16 WAV")
        rate = wav.getframerate()
        samples = array("h")
        samples.frombytes(wav.readframes(wav.getnframes()))
    if sys.byteorder != "little":
        samples.byteswap()
    return rate, [samples[index::channels] for index in range(channels)]


def levels(samples: array, start: int, end: int) -> tuple[float, float, int]:
    section = samples[start:end]
    if not section:
        raise ValueError("audio segment is empty")
    peak = max(abs(sample) for sample in section)
    rms = math.sqrt(sum(sample * sample for sample in section) / len(section))
    clipped = sum(abs(sample) >= 32767 for sample in section)
    return peak / 32768, rms / 32768, clipped


def dbfs(linear: float) -> str:
    return "-inf" if linear == 0 else f"{20 * math.log10(linear):.1f}"


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--di", type=Path, required=True, help="source mono WAV (DI or test tone)")
    parser.add_argument("--capture", type=Path, required=True, help="stereo WAV from reamp_probe")
    args = parser.parse_args()
    try:
        rate, (di,) = read_pcm16(args.di, 1)
        capture_rate, channels = read_pcm16(args.capture, 2)
        if rate != 48000 or capture_rate != rate:
            raise ValueError("DI and capture must both be 48 kHz")
        duration = len(di) / rate
        capture_duration = len(channels[0]) / rate
        if capture_duration < duration + 2.0:
            raise ValueError("capture is too short for one-second lead and playback")
        tail_start = 1.0 + duration
        windows = {
            "before": (0.1, 0.8),
            "playback": (1.2, 1.0 + duration - 0.2),
            "tail": (tail_start + 0.1, capture_duration - 0.2),
        }
        for second in range(min(10, math.ceil(capture_duration - tail_start - 0.3))):
            start = tail_start + 0.1 + second
            end = min(start + 1.0, capture_duration - 0.2)
            if end > start:
                windows[f"tail second {second + 1}"] = (start, end)
        print(f"Source duration {duration:.3f} s; capture duration {capture_duration:.3f} s")
        for name, (start, end) in windows.items():
            print(f"{name} ({start:.2f}-{end:.2f} s):")
            for index, channel in enumerate(channels, 1):
                peak, rms, clipped = levels(channel, int(start * rate), int(end * rate))
                print(f"  channel {index}: peak {dbfs(peak)} dBFS, "
                      f"RMS {dbfs(rms)} dBFS, clipped samples {clipped}")
        maximum_sample = max(abs(sample) for channel in channels for sample in channel)
        print(f"Maximum absolute input sample across the capture: {maximum_sample} / 32768")
        if maximum_sample <= 1 and max(abs(sample) for sample in di) > 1:
            print("No measurable playback return at the USB input: every captured sample "
                  "is within one PCM16 step of zero.")
        print("A playback-level rise is route evidence only; it does not prove effects-chain "
              "processing or a device acknowledgment.")
    except (OSError, EOFError, ValueError, wave.Error) as error:
        parser.exit(1, f"Cannot analyze route capture: {error}\n")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
