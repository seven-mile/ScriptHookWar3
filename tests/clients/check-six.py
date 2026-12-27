"""Inputs: one SHW3_SESSION_LOG per client, in the documented order."""
from pathlib import Path
import sys

# (Profile count, effective edits) for the documented maps and balance pass.
counts = [(2307, 11), (2307, 11), (2307, 11), (2308, 11), (2321, 12), (2321, 12)]
gameplay = sys.argv[1:2] == ["--gameplay-only"]
paths = sys.argv[2:] if gameplay else sys.argv[1:]
if len(paths) != 6:
    raise SystemExit("check-six.py [--gameplay-only] 120 124 127 129 131-x86 131-x64")

for i, name in enumerate(paths):
    lines = Path(name).read_text(encoding="utf-8").splitlines()
    for line in lines:
        if any(key in line for key in (".lua:", "failed", "rejected", "mismatch")):
            raise SystemExit(f"{name}: {line}")
    # Compare order AND multiplicity. Ignore intermediate manager resets.
    startup = ["module", "attached", "message loop"] if i >= 4 else ["module"]
    packages = ["package frontier 1.0.0", r"asset verified SHW3\frontier\crest.tga",
                "package armory 1.1.0", "package balance 1.0.0", "package audit 1.0.0"]
    # All three Files are assembled before the first handoff to the game.
    profiles, edits = counts[i]
    load = [f"SHW3 profiles {profiles} true", *packages, f"initial {edits}",
            "war3map.w3q", "war3map.w3a", "war3map.w3u", "war3map.w3t"]
    sample = ["six advanced 77", "sample 685a3731 1400 25", "sample 685a3732 1600 25"]
    expected = [
        *startup, "installed", *load, "VM probe", "start", r"ready SHW3\frontier\crest.tga",
        "ready 1.0.0", "six save", *sample, "six load", "end",
        *load, "six restored 42", "six early 42", "VM probe", "start",
        r"restored SHW3\frontier\crest.tga", "restored 1.0.0", *sample, "six complete", "end",
    ]
    events = [s for s in lines if s in expected or s in ("attached", "message loop") or s.startswith(
        ("package ", "asset verified ", "initial ", "war3map.", "sample ", "six ", "SHW3 profiles "))]
    if gameplay and events == expected[:-1]:
        print(name, "OK (through six complete)")
        continue
    if events != expected:
        raise SystemExit(f"{name}: unexpected events {events}")
    print(name, "OK")
