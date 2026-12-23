"""Check one receipt from the campaign File experiment."""
import argparse
import re
from pathlib import Path

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("receipt", type=Path)
parser.add_argument("--literal", action="store_true")
parser.add_argument("--disjoint", action="store_true")
parser.add_argument("--chapters", choices=["both", "cold"])
args = parser.parse_args()
lines = args.receipt.read_text(errors="replace").splitlines()


def check(ok, message):
    if not ok:
        raise SystemExit(f"{args.receipt}: {message}")


for line in lines:
    check(not re.search("mismatch|failed|^absent ", line), line)
if args.chapters:
    sessions = [("new", 71), ("new", 72), ("restore", 72)]
    if args.chapters == "cold":
        sessions = sessions[-1:]
    expected = []
    for mode, base in sessions:
        expected.append("start")
        for step, attack in enumerate((base, 99, base), 1):
            expected.append(f"chapter {mode} {step} 611 {attack} 611 65 844 66")
            if step < 3:
                expected.extend(["native check 7 7", "published", "native check 7 7"])
    expected.append("chapter complete")
    events = [s for s in lines if s.startswith(("native check", "chapter ", "published", "start"))]
    check(events == expected, f"unexpected chapter events {events}")
    for suffix in ("w3a", "w3u"):
        check(lines.count(f"war3map.{suffix}") == len(sessions), suffix)
    print(args.receipt, "OK")
    raise SystemExit(0)

for marker, count in [("native check 7 7", 4), ("published", 2), ("campaign complete", 1),
                      ("war3map.w3u", 1), ("war3map.w3a", 1)]:
    check(lines.count(marker) == count, f"expected {count} occurrences of {marker}")

probes = [line for line in lines if line.startswith("probe ")]
check(len(probes) == 18, "incomplete unit samples")
foo, child = ("CampaignFoo", "CampaignChild") if args.literal else ("FromCampaign", "FromParent")
for step, damage in enumerate((71, 99, 71), 1):
    for unit, name, stats in [
        ("hfoo", foo, f"611 {damage} 3"),
        ("hrif", ".+", "733 16 2"),
        ("hpea", ".+", "611 81 82" if args.disjoint else "611 65 52"),
        ("hC01", child, "844 66 1"),
        ("hB01", ".+", "855 96 1"),
        ("hM01", ".+", "966 11 1"),
    ]:
        pattern = f"probe {step} {unit} {name} {stats}"
        check(any(re.fullmatch(pattern, line) for line in probes), pattern)
if any(line.startswith("find ") for line in lines):
    mana = (81, 82, 83) if args.disjoint else (-1, 52, -1)
    for level, value in enumerate(mana, 1):
        check(lines.count(f"find AHhb amcs {level} {value}") == 4, f"amcs level {level}")
print(args.receipt, "OK")
