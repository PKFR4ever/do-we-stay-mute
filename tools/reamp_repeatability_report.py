"""Compare repeated Ampero USB reamp captures of one unchanged mono DI.

The alignment is based on 10 ms RMS envelopes. Its offset includes host audio
buffering and scheduling, so it is not a calibrated hardware latency reading.
"""

from __future__ import annotations

import argparse
import math
import wave
from array import array
from dataclasses import dataclass
from pathlib import Path

from audio_route_report import dbfs, levels, read_pcm16

RATE = 48000
BLOCK = 480


@dataclass
class Run:
    name: str
    left_peak: float
    left_rms: float
    right_peak: float
    right_rms: float
    clipped: int
    offset_ms: float
    fit: float
    aligned: list[float]


def envelope(samples: array) -> list[float]:
    return [math.sqrt(sum(value * value for value in samples[start:start + BLOCK]) / BLOCK)
            for start in range(0, len(samples) - BLOCK + 1, BLOCK)]


def correlation(left: list[float], right: list[float]) -> float:
    count = len(left)
    sum_left = sum(left)
    sum_right = sum(right)
    left_power = count * sum(value * value for value in left) - sum_left * sum_left
    right_power = count * sum(value * value for value in right) - sum_right * sum_right
    if left_power <= 0 or right_power <= 0:
        return 0.0
    dot = sum(a * b for a, b in zip(left, right))
    return (count * dot - sum_left * sum_right) / math.sqrt(left_power * right_power)


def align(source: list[float], recorded: list[float]) -> tuple[int, float]:
    first = round(0.5 * RATE / BLOCK)
    last = min(round(1.7 * RATE / BLOCK), len(recorded) - len(source))
    if last < first:
        raise ValueError("capture is too short to align with the source DI")
    return max(((offset, correlation(source, recorded[offset:offset + len(source)]))
                for offset in range(first, last + 1)), key=lambda result: result[1])


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--di", type=Path, required=True)
    parser.add_argument("--captures", type=Path, nargs="+", required=True)
    args = parser.parse_args()
    try:
        source_rate, (source,) = read_pcm16(args.di, 1)
        if source_rate != RATE or not source:
            raise ValueError("source must be a nonempty 48 kHz mono PCM16 WAV")
        source_envelope = envelope(source)
        if len(source_envelope) < 100:
            raise ValueError("source must be at least one second long")
        rows: list[Run] = []
        for path in args.captures:
            rate, channels = read_pcm16(path, 2)
            if rate != RATE or len(channels[0]) != len(channels[1]):
                raise ValueError(f"{path}: expected synchronized stereo 48 kHz PCM16")
            left, right = channels
            start = round(1.2 * RATE)
            end = min(round((1.0 + len(source) / RATE - 0.2) * RATE), len(left))
            if end <= start:
                raise ValueError(f"{path}: capture is too short for playback window")
            peak, rms, clipped = levels(left, start, end)
            right_peak, right_rms, right_clipped = levels(right, start, end)
            recorded_envelope = envelope(left)
            offset, fit = align(source_envelope, recorded_envelope)
            if fit < 0.5:
                raise ValueError(f"{path}: weak DI/capture envelope match ({fit:.3f})")
            aligned = recorded_envelope[offset:offset + len(source_envelope)]
            rows.append(Run(path.name, peak, rms, right_peak, right_rms,
                            clipped + right_clipped, offset * 10.0, fit, aligned))
        reference = rows[0].aligned
        print("Capture | L peak/RMS | R peak/RMS | clipped L+R | envelope offset | DI fit | vs first")
        for row in rows:
            print(f"{row.name} | {dbfs(row.left_peak)}/{dbfs(row.left_rms)} dBFS | "
                  f"{dbfs(row.right_peak)}/{dbfs(row.right_rms)} dBFS | "
                  f"{row.clipped} | {row.offset_ms:.0f} ms | {row.fit:.3f} | "
                  f"{correlation(reference, row.aligned):.3f}")
        rms_values = [row.left_rms for row in rows]
        rms_spread = 20 * math.log10(max(rms_values) / min(rms_values)) if min(rms_values) else math.inf
        print(f"Runs: {len(rows)}; L playback RMS spread: {rms_spread:.2f} dB; "
              f"envelope offset range: {min(row.offset_ms for row in rows):.0f}-"
              f"{max(row.offset_ms for row in rows):.0f} ms")
        print("Envelope offsets include host buffering and scheduling; they are not calibrated "
              "hardware round-trip latency.")
    except (OSError, EOFError, ValueError, wave.Error) as error:
        parser.exit(1, f"Cannot compare reamp captures: {error}\n")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
