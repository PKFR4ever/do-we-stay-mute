"""Resolve an Ampero Editor MIDI output handle using a read-only WinMM query."""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "build" / "frida-py"))

try:
    import frida
except ImportError as exc:
    raise SystemExit("Install frida into build/frida-py before using this tool.") from exc


AGENT = r"""
const winmm = Process.getModuleByName('winmm.dll');
const getCaps = new NativeFunction(winmm.getExportByName('midiOutGetDevCapsW'),
    'uint', ['pointer', 'pointer', 'uint'], 'stdcall');
rpc.exports = {
  identify(handleText) {
    const caps = Memory.alloc(84);
    const result = getCaps(ptr(handleText), caps, 84);
    if (result !== 0) return {result: result};
    return {result: result, name: caps.add(8).readUtf16String(),
      manufacturer: caps.readU16(), product: caps.add(2).readU16()};
  }
};
"""


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("handle", help="Process-local handle from a private MIDI API trace")
    args = parser.parse_args()
    int(args.handle, 16)  # Fail before attaching if the handle is malformed.

    processes = [
        process for process in frida.get_local_device().enumerate_processes()
        if process.name.casefold() == "ampero editor.exe"
    ]
    if len(processes) != 1:
        raise SystemExit(f"Expected exactly one Ampero Editor process; found {len(processes)}.")
    session = frida.attach(processes[0].pid)
    try:
        script = session.create_script(AGENT)
        script.load()
        result = script.exports_sync.identify(args.handle)
        if result["result"] != 0:
            raise SystemExit(f"midiOutGetDevCapsW failed with code {result['result']}; handle may be stale.")
        print(f"MIDI output handle: {result['name']} (manufacturer {result['manufacturer']}, product {result['product']})")
    finally:
        session.detach()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
