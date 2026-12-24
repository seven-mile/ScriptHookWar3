"""Validate the offline fusion fixture on the six documented maps."""
from pathlib import Path
import sys

if len(sys.argv) != 7:
    raise SystemExit("check-fusion.py 120 124 127 129 131-x86 131-x64")

for path, hp in zip(sys.argv[1:], (1851, 1851, 1911, 1911, 1911, 1911)):
    lines = Path(path).read_text(encoding="utf8").splitlines()
    for line in lines:
        if any(s in line for s in ("failed", "mismatch", ".lua:", "fault", "rejected")):
            if line != "publication rejected":
                raise SystemExit(f"{path}: {line}")
    events = [line for line in lines if line.startswith(("fusion ", "publication ", "initial "))]
    expected = [
        "initial 0", "fusion queued", f"fusion applied z000 {hp}",
        "publication rejected", "fusion rollback", "fusion trained 27", "fusion complete",
    ]
    if events != expected:
        raise SystemExit(f"{path}: unexpected events {events}")
    print(f"{path}: OK")
