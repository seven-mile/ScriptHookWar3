"""Check the opt-in World Source experiments, including the two full-load controls."""
from pathlib import Path
import argparse


def check(path, mode):
    lines = path.read_text(encoding="utf-8").splitlines()
    for line in lines:
        if any(token in line for token in ("failed", "rejected", "mismatch", ".lua:", "view missing")):
            raise SystemExit(f"{path}: {line}")
    events = [s for s in lines if s.startswith(("view ", "source attack ", "gold mined ", "source complete"))]
    expected = []
    if mode in ("attack", "gold"):
        rebuild = ["view bound"]
        if mode == "gold" or "message loop" in lines:
            rebuild.append("view Argl true")
        rebuild.append("view rebuild 685a3731 true")
        if mode == "gold" or "message loop" in lines:
            rebuild.append("view rebuild 68746f77 true")
        expected = ["view applied 2 9", *rebuild, "view applied 1 1", "view applied 1 1", *rebuild]
    if mode == "attack":
        expected += ["source attack 6 600", "source attack 6 6"]
        if events == expected + ["source complete"]:
            segment = lines[lines.index(expected[-2]):lines.index(expected[-1])]
            for marker in ("end", "war3map.w3a", "war3map.w3u"):
                if marker not in segment:
                    raise SystemExit(f"{path}: missing {marker} during load")
    elif mode == "baseline":
        expected.append("gold mined 20 delivered 20")
    else:
        expected.append("gold mined 10 delivered 0")
    expected.append("source complete")
    if events != expected:
        raise SystemExit(f"{path}: expected {expected}, got {events}")
    print(path, mode, "OK")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=("attack", "gold", "baseline", "full"))
    parser.add_argument("logs", type=Path, nargs="+")
    args = parser.parse_args()
    for log in args.logs:
        check(log, args.mode)
