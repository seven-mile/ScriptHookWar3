"""Extract offline War3 evidence. No descriptor or version selection."""
from collections import defaultdict
import hashlib
import json
from pathlib import Path
import re
import runpy
import sys

import capstone as cs

Image = runpy.run_path(str(Path(__file__).with_name("inspect-port.py")))["Image"]


def paths(image):
    data, w = image.data, image.w
    for m in re.finditer(rb"Units\\CampaignUnitStrings\.txt\0", data, re.I):
        for start in image.refs(image.base + m.start(), image.fmt):
            if start % w:
                continue
            for n in range(1, 513):
                at = start + (n - 1) * w
                if at + w > len(data):
                    break
                p = image.ptr(at)
                if not 0 <= p < len(data):
                    break
                name = data[p:p+128].split(b"\0")[0].lower()
                if not re.fullmatch(rb"units\\[\w-]+\.txt", name):
                    break
                if name == b"units\\itemfunc.txt":
                    yield start, n
                    break


def slk(image, md):
    # Distinguish opening five tables from registering their names in a factory.
    data = image.data
    order = [b"unitbalance", b"unitweapons", b"unitabilities", b"unitui", b"unitdata"]
    for m in re.finditer(rb"units\\unitbalance\0", data, re.I):
        for site in image.refs(image.base + m.start(), image.fmt):
            if not image.executable(site):
                continue
            names, calls = [], []
            for op in md.disasm(bytes(data[site-1:site+192]), site-1):
                if op.mnemonic in ("ret", "int3"):
                    break
                if not op.operands or op.operands[-1].type != cs.CS_OP_IMM:
                    continue
                value = op.operands[-1].imm
                if op.mnemonic == "call":
                    if len(names) != len(calls) + 1 or not image.executable(value):
                        break
                    calls.append(value)
                    if len(calls) == len(order):
                        if names == order and len(set(calls)) == 1:
                            yield calls[0]
                        break
                p = value - image.base
                if 0 <= p < len(data) and data[p:p+6].lower() == b"units\\":
                    names.append(data[p+6:p+40].lower().split(b"\0")[0])


def resets(image):
    # Instance 5, optional deleting virtual call, clear that same singleton, tail transfer.
    pattern = (rb"(?:\xb9\x05\0\0\0|\x6a\x05)\xe8(.{4})(?:\x83\xc4\x04)?"
               rb"\x85\xc0\x74(.)\x8b\x10(.{2,6})\xff(?:\x12|\xd0)"
               rb"(?:\x33\xd2(?:\x8d\x4a\x05|\xb9\x05\0\0\0)|\x6a\0\x6a\x05)"
               rb"\xe8(.{4})(?:\x83\xc4\x08)?\xe9(.{4})")
    for m in re.finditer(pattern, image.data, re.S):
        if m[2][0] != len(m[3]) + 4 or b"\x6a\x01" not in m[3]:
            continue
        targets = [m.end(k) + int.from_bytes(m[k], "little", signed=True) for k in (1, 4, 5)]
        if all(image.executable(a) for a in [m.start(), *targets]) and targets[0] != targets[1]:
            yield m.start(), targets[0]


def graph(image, md, root):
    # Follow direct edges only. Include forward branches around early returns.
    seen = {}
    todo = [root]
    for _ in range(5):
        pending = []
        for a in todo:
            if a in seen:
                continue
            seen[a] = []
            end = a
            for op in md.disasm(bytes(image.data[a:a+192]), a):
                if op.mnemonic == "int3" or (op.mnemonic.startswith("ret") and op.address >= end):
                    break
                seen[a].append(op)
                if not op.operands or op.operands[0].type != cs.CS_OP_IMM:
                    continue
                dest = op.operands[0].imm
                if op.mnemonic in ("call", "jmp"):
                    if image.executable(dest):
                        pending.append(dest)
                    if op.mnemonic == "jmp" and op.address >= end:
                        break
                elif op.mnemonic.startswith("j"):
                    end = max(end, dest)
        todo = pending
    return seen


def strings(image, md, natives):
    if not {"I2S", "GetPlayerName"} <= natives.keys():
        return
    left, right = [graph(image, md, int(natives[name][0], 16))
                   for name in ("I2S", "GetPlayerName")]
    for fn in sorted(left.keys() & right.keys()):
        fields = defaultdict(set)
        for op in left[fn]:
            if op.mnemonic == "mov" and len(op.operands) == 2 and op.operands[1].type == cs.CS_OP_MEM:
                mem = op.operands[1].mem
                if mem.base and not mem.index and 4096 <= mem.disp < 32768 and not mem.disp % image.w:
                    fields[mem.base].add(mem.disp)
        for offsets in fields.values():
            # Hypothesis: one symbols pointer precedes a compact three-word pool.
            if len(offsets) == 4:
                symbol, pool, second, third = sorted(offsets)
                if third - pool == 2 * image.w and pool - symbol <= 16 * image.w:
                    yield fn, symbol, pool


def extract(image):
    r = image.report()
    candidates = defaultdict(list)

    def add(key, value, evidence):
        candidates[key].append([value, evidence])

    for role, name in (("CCustomUnitData", "unit"), ("CCustomAbilityData", "ability")):
        if role in r["roles"]:
            add("objects." + name + "Vtable", int(r["roles"][role]["table"], 16), "base:role")
    for name, key in (("load", "load"), ("callback", "callback"), ("read_file", "readFile")):
        if name in r["object_loader"]:
            add("objects." + key, int(r["object_loader"][name], 16), "base:reader")
    for name, key in (("insert", "reverseInsert"), ("assign", "assignName")):
        if "code_names" in r["exe_roles"]:
            add(key, int(r["exe_roles"]["code_names"][name], 16), "base:writer")
    natives = r["registrations"].get("bindings", {})
    for name, key in (("GetUnitTypeId", "units.typeNative"), ("GetFoodUsed", "unitTypes.foodNative")):
        if name in natives:
            add(key, int(natives[name][0], 16), "base:" + name)
    for role, key in (("CAbilityAttack", "units.attackVtable"), ("CDataStore", "objects.streamVtable"),
                      ("CSLKDatabase", "source.slkVtable"), ("Jass2ScriptInstance_t", "jass.scriptVtable")):
        for table in sorted(image.rtti(role)):
            add(key, table, "RTTI:" + role)
    for table, n in paths(image):
        add("source.paths", table, f"path run:{n}")
    if image.w == 4:
        md = cs.Cs(cs.CS_ARCH_X86, cs.CS_MODE_32)
        md.detail = True
        for target in slk(image, md):
            add("source.slkOpen", target, "five SLK opens")
        for fn, target in resets(image):
            add("reset", fn, "release-clear-tail")
            add("getInstance", target, "release-clear-tail")
        for fn, symbol, pool in strings(image, md, natives):
            add("internString", fn, "string convergence")
            add("vmSymbols", symbol, "string convergence")
            add("jass.pool", pool, "string convergence")
        if "GetUnitTypeId" in natives:
            fn = int(natives["GetUnitTypeId"][0], 16)
            ops = list(md.disasm(bytes(image.data[fn:fn+64]), fn))
            for a, b in zip(ops, ops[1:]):
                if a.mnemonic == "ret":
                    break
                if (a.mnemonic == "call" and a.operands[0].type == cs.CS_OP_IMM
                        and b.mnemonic == "test" and b.op_str == "eax, eax"
                        and image.executable(a.operands[0].imm)):
                    add("units.resolveUnit", a.operands[0].imm, "GetUnitTypeId nullable result")
    slots = r["roles"].get("CWorldFrameWar3", {}).get("code_pointer_run", [])
    return dict(sha=hashlib.sha256(image.data).hexdigest(), width=image.w,
                frame=[int(s, 16) for s in slots], candidates=candidates)


if __name__ == "__main__":
    json.dump([extract(Image(path)) for path in sys.argv[1:]], sys.stdout, indent=2)
