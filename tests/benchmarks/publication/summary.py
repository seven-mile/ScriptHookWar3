"""Print comparable timings from one fresh SHW3_SESSION_LOG per process."""
import argparse
from pathlib import Path
from statistics import median

parser = argparse.ArgumentParser()
parser.add_argument("logs", nargs="+", type=Path)
columns = ("encode", "reserve", "commit", "records", "assign", "total")
details = ("view", "files", "rebuild", "sheets")
print("milliseconds: first_total | subsequent medians:", *columns, "| optional:", *details)
for path in parser.parse_args().logs:
    lines = path.read_text(encoding="utf8", errors="replace").splitlines()
    if lines.count("forge verified") != 1 or lines.count("forge complete") != 1:
        parser.error(f"{path}: expected one verified and completed run")
    rows = [dict(part.split("=") for part in line.split()[1:])
            for line in lines if line.startswith("flush ")]
    if not rows and any(line in ("initial 1", "initial 512", "initial 4096") for line in lines):
        print(path, "initial OK")
        continue
    if len(rows) != 4 or "initial 0" not in lines:
        parser.error(f"{path}: expected initial 0 and four timed publications")
    try:
        values = [int(rows[0]["total"])]
        fields = columns + details if "view" in rows[0] else columns
        values.extend(median(int(row[key]) for row in rows[1:]) for key in fields)
    except (KeyError, ValueError) as error:
        parser.error(f"{path}: invalid timing field {error}")
    print(path, *(f"{value / 1000:.3f}" for value in values))
