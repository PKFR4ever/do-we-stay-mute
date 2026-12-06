"""Observe Ampero Editor's outgoing WinMM calls for a bounded local interval.

The Frida package is installed only in ignored build/frida-py. This tool does not
call a MIDI output API, but attaching an interceptor temporarily changes the
running editor process. Keep the JSONL trace private under build/.
"""

from __future__ import annotations

import argparse
import json
import sys
import time
from datetime import datetime, timezone
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "build" / "frida-py"))

try:
    import frida
except ImportError as exc:
    raise SystemExit("Install frida into build/frida-py before using this tool.") from exc


AGENT = r"""
const winmm = Process.getModuleByName('winmm.dll');

Interceptor.attach(winmm.getExportByName('midiOutShortMsg'), {
  onEnter(args) {
    const word = args[1].toUInt32();
    this.event = {api: 'midiOutShortMsg', handle: args[0].toString(),
      bytes: [word & 255, (word >>> 8) & 255, (word >>> 16) & 255]};
  },
  onLeave(retval) {
    send({...this.event, result: retval.toUInt32()});
  }
});

Interceptor.attach(winmm.getExportByName('midiOutMessage'), {
  onEnter(args) {
    this.event = {api: 'midiOutMessage', handle: args[0].toString(),
      message: args[1].toUInt32(), parameter1: args[2].toString(),
      parameter2: args[3].toString()};
  },
  onLeave(retval) {
    send({...this.event, result: retval.toUInt32()});
  }
});

Interceptor.attach(winmm.getExportByName('midiOutLongMsg'), {
  onEnter(args) {
    const header = args[1];
    try {
      const buffer = header.readPointer();
      const length = header.add(Process.pointerSize).readU32();
      const bytes = length <= 4096 ? Array.from(new Uint8Array(buffer.readByteArray(length))) : null;
      this.event = {api: 'midiOutLongMsg', handle: args[0].toString(),
        length: length, bytes: bytes};
    } catch (error) {
      this.event = {api: 'midiOutLongMsg', error: String(error)};
    }
  },
  onLeave(retval) {
    send({...this.event, result: retval.toUInt32()});
  }
});

Interceptor.attach(winmm.getExportByName('midiStreamOut'), {
  onEnter(args) {
    const header = args[1];
    try {
      const buffer = header.readPointer();
      const length = header.add(Process.pointerSize).readU32();
      const bytes = length <= 4096 ? Array.from(new Uint8Array(buffer.readByteArray(length))) : null;
      this.event = {api: 'midiStreamOut', handle: args[0].toString(),
        length: length, bytes: bytes};
    } catch (error) {
      this.event = {api: 'midiStreamOut', error: String(error)};
    }
  },
  onLeave(retval) {
    send({...this.event, result: retval.toUInt32()});
  }
});
"""


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--seconds", type=int, default=30)
    parser.add_argument("--arm", action="store_true", help="Wait for Enter and count down locally")
    args = parser.parse_args()
    if not 1 <= args.seconds <= 120:
        parser.error("--seconds must be between 1 and 120")

    matches = [
        process for process in frida.get_local_device().enumerate_processes()
        if process.name.casefold() == "ampero editor.exe"
    ]
    if len(matches) != 1:
        raise SystemExit(f"Expected exactly one Ampero Editor process; found {len(matches)}.")

    build = ROOT / "build"
    build.mkdir(exist_ok=True)
    trace = build / f"ampero-midi-api-{datetime.now():%Y%m%d-%H%M%S}.jsonl"
    session = frida.attach(matches[0].pid)
    active = False
    detached = False
    premature_detach = False
    count = 0
    errors = 0

    def on_detached(*_args: object) -> None:
        nonlocal detached
        detached = True

    session.on("detached", on_detached)
    try:
        with trace.open("x", encoding="utf-8") as output:
            def on_message(message: dict, _data: bytes | None) -> None:
                nonlocal count, errors
                if not active:
                    return
                if message.get("type") == "send":
                    output.write(json.dumps({"time_utc": datetime.now(timezone.utc).isoformat(),
                                             **message["payload"]}) + "\n")
                    output.flush()
                    count += 1
                elif message.get("type") == "error":
                    errors += 1
                    output.write(json.dumps({"time_utc": datetime.now(timezone.utc).isoformat(),
                                             "hook_error": message.get("description")}) + "\n")
                    output.flush()

            script = session.create_script(AGENT)
            script.on("message", on_message)
            script.load()
            print(f"Attached to Ampero Editor PID {matches[0].pid}; observing WinMM output calls only.", flush=True)
            if args.arm:
                input("Press Enter here when ready; a local five-second countdown will begin.\n")
                for remaining in range(5, 0, -1):
                    print(f"Capturing in {remaining}...", flush=True)
                    time.sleep(1)
            active = True
            print(f"CAPTURING NOW for {args.seconds} second(s): perform the planned Editor action; do not save.", flush=True)
            deadline = time.monotonic() + args.seconds
            while time.monotonic() < deadline and not detached:
                time.sleep(0.1)
            active = False
            premature_detach = detached
            print(f"Capture stopped: {count} observed WinMM API call(s), {errors} hook error(s).", flush=True)
    finally:
        try:
            session.detach()
        except frida.InvalidOperationError:
            pass

    if premature_detach:
        raise SystemExit("Ampero Editor exited or detached during capture; inspect the private trace.")
    print(f"Private trace: {trace}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
