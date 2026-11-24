"""Summarize a private, passive Ampero Editor WinMM API trace."""

from __future__ import annotations

import argparse
import json
from collections import Counter
from datetime import datetime
from pathlib import Path


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("trace", type=Path, help="JSONL file produced by midi_api_capture.py")
    parser.add_argument("--labels", nargs="+", metavar="SLOT",
                        help="Actual Editor slot clicked for each observed Bank Select/Program Change pair")
    parser.add_argument("--values", nargs="+", type=int, metavar="VALUE",
                        help="Displayed value for each observed long MIDI message, in click order")
    args = parser.parse_args()

    records = [json.loads(line) for line in args.trace.read_text(encoding="utf-8").splitlines() if line]
    calls = Counter(record.get("api", "hook_error") for record in records)
    shorts = [record for record in records if record.get("api") == "midiOutShortMsg"]
    longs = [record for record in records if record.get("api") == "midiOutLongMsg"]
    handles = {record["handle"] for record in shorts}

    pairs: list[tuple[int, int]] = []
    paired_indexes: set[int] = set()
    for index in range(len(shorts) - 1):
        first, second = shorts[index], shorts[index + 1]
        bank, program = first["bytes"], second["bytes"]
        if not (len(bank) == len(program) == 3 and bank[0] & 0xF0 == 0xB0
                and bank[1] == 0 and program[0] == 0xC0 + (bank[0] & 0x0F)
                and first["handle"] == second["handle"]):
            continue
        gap = (datetime.fromisoformat(second["time_utc"])
               - datetime.fromisoformat(first["time_utc"])).total_seconds()
        if 0 <= gap <= 0.1:
            pairs.append((bank[2], program[1]))
            paired_indexes.update((index, index + 1))

    if args.labels is not None and len(args.labels) != len(pairs):
        parser.error(f"--labels has {len(args.labels)} slots, but the trace has {len(pairs)} pairs")

    labeled: dict[str, tuple[int, int]] = {}
    reverse: dict[tuple[int, int], str] = {}
    for slot, pair in zip(args.labels or [], pairs):
        if slot in labeled and labeled[slot] != pair:
            parser.error(f"slot {slot} produced conflicting values {labeled[slot]} and {pair}")
        if pair in reverse and reverse[pair] != slot:
            parser.error(f"value {pair} was labeled as both {reverse[pair]} and {slot}")
        labeled[slot] = pair
        reverse[pair] = slot

    value_offsets: list[int] = []
    changed_offsets: list[int] = []
    if args.values is not None:
        if len(args.values) != len(longs):
            parser.error(f"--values has {len(args.values)} values, but the trace has {len(longs)} long messages")
        if len(set(args.values)) < 2:
            parser.error("--values needs at least two distinct displayed values")
        payloads = [record.get("bytes") for record in longs]
        if (not payloads or any(not isinstance(data, list) for data in payloads)
                or len({len(data) for data in payloads}) != 1
                or len({record.get("handle") for record in longs}) != 1):
            parser.error("long messages need captured payloads of equal length on one output handle")
        if any("result" in record and record["result"] != 0 for record in longs):
            parser.error("at least one long MIDI call returned an error")
        for offset, column in enumerate(zip(*payloads)):
            if len(set(column)) > 1:
                changed_offsets.append(offset)
            if list(column) == args.values:
                value_offsets.append(offset)

    print(f"Observed API calls: {len(records)}; by function: {dict(sorted(calls.items()))}")
    print(f"Short-message handles: {len(handles)}; Bank Select MSB -> Program Change pairs: {len(pairs)}")
    print(f"Other short messages: {len(shorts) - len(paired_indexes)}")
    if pairs:
        banks = sorted({bank for bank, _program in pairs})
        print(f"Observed bank MSB values: {banks}")
        print("Program numbers in order: " + ", ".join(str(program) for _bank, program in pairs))
        print("Program Change has two MIDI bytes; the third captured DWORD byte is unused.")
    if labeled:
        print("Observed slot mapping (no inference beyond these labels):")
        for slot, (bank, program) in labeled.items():
            print(f"  {slot}: Bank Select MSB {bank}, Program Change {program}")
    if args.values is not None:
        print(f"Long-message payload length: {len(payloads[0])} bytes; "
              f"changed offsets: {changed_offsets}; displayed-value offsets: {value_offsets}")
        if any("result" not in record for record in longs):
            print("WinMM return codes were not recorded in this trace; device acknowledgment is unknown.")
        print("A matching byte offset is correlation only, not a verified parameter ID or legal range.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
