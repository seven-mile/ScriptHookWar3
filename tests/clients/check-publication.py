"""Compare a runtime promotion and undo with a fresh boosted map load."""
from difflib import unified_diff
from pathlib import Path
import sys

BASE = [
    "mountain king true", "train true", "panel 200 60 20 51 47 60",
    "names Golden Archimonde / Dominion", "charm far false", "charm complete",
]
BOOST = [
    "mountain king false", "train true", "panel 2000 600 20 321 317 420",
    "names Radiant Archimonde / Golden Dominion", "charm far true", "charm complete",
]
DONE = "golden complete"


def check(path, expected):
    events = []
    for line in Path(path).read_text(encoding="utf-8", errors="replace").splitlines():
        if any(error in line.lower() for error in ("failed", "rejected", ".lua:", "mismatch")):
            raise SystemExit(f"{path}: {line}")
        if line.startswith(("mountain king ", "train ", "panel ", "names ", "charm ",
                            "published", "end", "golden ")):
            events.append(line)
        if line == DONE:
            break
    if events != expected:
        raise SystemExit("\n".join(unified_diff(expected, events, "expected", path, lineterm="")))
    return events


if __name__ == "__main__":
    if len(sys.argv) != 4:
        raise SystemExit("usage: check-publication.py LIVE BASE_FULL BOOST_FULL")
    base = check(sys.argv[2], BASE + [DONE])[:-1]
    boost = check(sys.argv[3], BOOST + [DONE])[:-1]
    check(sys.argv[1], ["golden cached", "published"] + base + ["published"] + boost
          + ["published"] + base + ["end", "golden cold", "published", "golden restored", DONE])
    print(f"{sys.argv[1]}: cached registration, promotion, undo and cold registration OK")
