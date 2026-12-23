"""Generate two sets of MPQ members for a disposable map or custom campaign."""
import argparse
from pathlib import Path
from struct import pack


def word(value):
    return pack("<I", value)


def objects(stock, custom=(), *, ability=False):
    out = bytearray(word(2))
    for rows in (stock, custom):
        out += word(len(rows))
        for base, new, changes in rows:
            end = new.encode() if new else word(0)
            out += base.encode() + end + word(len(changes))
            for field, value, *index in changes:
                tag = {int: 0, float: 2, str: 3}[type(value)]
                out += field.encode() + word(tag)
                if ability:
                    out += word(index[0]) + word(0)
                out += value.encode() + b"\0" if tag == 3 else pack("<f" if tag else "<I", value)
                out += end
    return out


def strings(first, second):
    return "".join(f"STRING {i}\r\n{{\r\n{name}\r\n}}\r\n"
                   for i, name in enumerate((first, second), 900)).encode()


parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("dest", type=Path)
parser.add_argument("--literal", action="store_true", help="leave existing campaign strings alone")
parser.add_argument("--disjoint", action="store_true", help="avoid the mana field collision")
parser.add_argument("--second", action="store_true", help="use the second chapter attack")
args = parser.parse_args()
args.dest.mkdir()
campaign = args.dest / "war3campaign"
chapter = args.dest / "war3map"
foo, child = "CampaignFoo", "CampaignChild"
if not args.literal:
    foo, child = "TRIGSTR_900", "TRIGSTR_901"
    campaign.with_suffix(".wts").write_bytes(strings("FromCampaign", "FromParent"))
    chapter.with_suffix(".wts").write_bytes(strings("FromMap", "OtherParent"))

campaign.with_suffix(".w3u").write_bytes(objects([
    ("hfoo", "", [("uhpm", 611), ("ua1b", 31), ("unam", foo)]),
    ("hrif", "", [("uhpm", 733)]),
], [
    ("hfoo", "hC01", [("uhpm", 844), ("unam", child)]),
    ("hfoo", "hB01", [("uhpm", 855), ("ua1b", 48)]),
]))
chapter.with_suffix(".w3u").write_bytes(objects([
    ("hfoo", "", [("ua1b", 72 if args.second else 71), ("ua1d", 3)]),
], [
    ("hfoo", "hM01", [("uhpm", 966)]),
    ("hfoo", "hB01", [("ua1b", 96)]),
]))
campaign.with_suffix(".w3a").write_bytes(objects([
    ("AHhb", "", [("amcs", 81, 1), ("amcs", 82, 2), ("amcs", 83, 3), ("aran", 1313., 1)]),
], ability=True))
chapter.with_suffix(".w3a").write_bytes(objects([
    ("AHhb", "", [("aran", 999., 1) if args.disjoint else ("amcs", 52, 2)]),
], ability=True))
