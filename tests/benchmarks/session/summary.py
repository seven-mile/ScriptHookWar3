"""Show microsecond medians for one fresh Session per log."""
import argparse
from pathlib import Path
from statistics import median

parser = argparse.ArgumentParser()
parser.add_argument("logs", type=Path, nargs="+")
for path in parser.parse_args().logs:
    lines = path.read_text(encoding="utf8", errors="replace").splitlines()
    rows = []
    for line in lines:
        if line.startswith("audit ") and line not in ("audit complete", "audit verified"):
            values = line.split()[1:]
            if len(values) != 5 or not all(value.isdigit() for value in values):
                parser.error(f"{path}: invalid timing row")
            rows.append(list(map(int, values)))
    if len(rows) != 180 or lines.count("audit complete") != 1:
        parser.error(f"{path}: incomplete or repeated session")
    print(path.parent.name, "us: dispatch  access  model  outer  next_flush")

    def report(label, start, stop, calls):
        data = []
        for i in range(start - 1, stop):
            count, flush, frame, access, model = rows[i]
            if count != calls:
                parser.error(f"{path}: unexpected transaction count in frame {i + 1}")
            data.append([frame, access, model, access - model, rows[i+1][1]])
        print(label, *(round(median(col)/1000, 2) for col in zip(*data)))

    if "audit verified" not in lines:
        if any(line.startswith("package ") for line in lines):
            parser.error(f"{path}: Lua verification missing")
        report("empty", 11, 179, 0)
        continue
    report("gameplay", 11, 50, 0)
    report("empty-read", 52, 65, 1)
    report("proxy", 66, 80, 1)
    report("cold-field", 81, 81, 1)
    report("field", 82, 100, 1)
    report("edit", 101, 115, 1)
    report("batch", 116, 130, 1)
    report("six", 131, 145, 6)
    report("fusion", 150, 150, 1)
    report("timer", 155, 169, 0)
