"""Compare binding candidates in a client PE and a matching runtime code observation."""
from pathlib import Path
import hashlib
import json
import re
import runpy
import struct
import sys

import capstone as cs

graphs = runpy.run_path(str(Path(__file__).with_name("abi-graphs.py")))
Image = graphs["base"]["Image"]


class Observation(Image):
    """Code operands use the observed base. PE tables retain their preferred base."""
    def __init__(self, path, observation):
        super().__init__(path)
        self.disk = self.base
        source = Path(observation)
        if source.suffix == ".json":
            info = json.loads(source.read_text(encoding="utf-8-sig"))
            if info["snapshot"] != "observer_main_code.bin" or int(info["start_rva"], 16):
                raise ValueError("expected RVA-indexed code view")
            raw = source.with_name(info["snapshot"]).read_bytes()
            if hashlib.sha256(raw).hexdigest() != info["sha256"].lower():
                raise ValueError("snapshot digest mismatch")
            base, stamp = int(info["runtime_base"], 16), int(info["image_timestamp"], 16)
            start, end = self.code[0]
            length = end-start
            code = raw[start:end]
        else:
            with source.open("rb") as stream:
                base, stamp, start, length = [int(x, 16) for x in stream.readline(128).split()]
                code = stream.read()
        if (stamp != self.timestamp or len(code) != length or
                self.code != [(start, start+length)] or not base or base % 65536):
            raise ValueError("expected matching War3 executable section")
        self.data[start:start+length] = code
        self.base = base

    def ptr(self, off):
        p = struct.unpack_from(self.fmt, self.data, off)[0]
        return p - (self.base if self.executable(off) else self.disk)

    def refs(self, value, fmt):
        if fmt != self.fmt or not self.base <= value < self.base + len(self.data):
            yield from super().refs(value, fmt)
            return
        # RTTI in x64 also contains 32-bit RVAs, unaffected by rebasing.
        for addr, code in ((value, True), (value-self.base+self.disk, False)):
            for off in super().refs(addr, fmt):
                if self.executable(off) == code:
                    yield off


def observed(image):
    """Collect additional candidates from instructions visible in this image."""
    data, w = image.data, image.w
    out = {}

    def add(key, value, reason):
        out.setdefault(key, []).append([value, reason])

    def function(key, value, reason):
        if image.executable(value):
            add(key, value, reason)

    def matches(pattern):
        for m in re.finditer(pattern, data, re.S):
            if image.executable(m.start()):
                yield m

    def edge(m, group):
        return graphs["target"](data, m.start(group)-1)

    def disp(m, group):
        return int.from_bytes(m[group], "little")

    # Paired object reader and its caller. Check the caller tests AL.
    reader = (rb"\x55\x8b\xec\x8b\x01\x6a\0\x51\x68(....)\xff\x50\x10\x50\xff\x75\x08\xe8(....)\x83\xc4\x14"
              if w == 4 else
              rb"\x48\x89\x5c\x24\x08\x57\x48\x83\xec\x30\x48\x8b\x01\x48\x8b\xfa\x48\x8b\xd9"
              rb"\xff\x50\x20\x4c\x8b\xcb\xc6\x44\x24\x20\0\x48\x8b\xd0\x4c\x8d\x05(....)\x48\x8b\xcf\xe8(....)")
    callers = {edge(m, 1) for m in matches(rb"\xe8(....)\x84\xc0\x75")}
    for m in matches(reader):
        cb = image.ptr(m.start(1)) if w == 4 else m.end(1) + int.from_bytes(m[1], "little", signed=True)
        if m.start() in callers and image.executable(cb) and image.executable(edge(m, 2)):
            for key, value in (("load", m.start()), ("callback", cb), ("readFile", edge(m, 2))):
                add("objects."+key, value, "reader + AL caller")

    # Same three null tests, same base, same subsequent symbol dereference.
    # The guards cover the last, first and middle words, in that order.
    guard = rb"\x83\xbf" if w == 4 else rb"\x48\x83\xb9"
    sym = rb"\x8b\x87" if w == 4 else rb"\x48\x8b\x81"
    prologue = rb"\x55\x8b\xec\x6a\xff\x68" if w == 4 else (
        rb"(?:\x40\x57\x41\x56\x41\x57|\x48\x89\x5c\x24.\x48\x89\x6c\x24.\x48\x89\x74\x24.\x57\x41\x56\x41\x57)")
    for m in matches(prologue + rb".{10,65}?" + (guard + rb"(....)\0\x0f\x84....")*3 + sym + rb"(....)"):
        last, first, middle, symbols = (disp(m, j) for j in range(1, 5))
        if (last == first+2*w and middle == first+w and
                4096 <= symbols < first < 32768 and first-symbols <= 16*w):
            add("internString", m.start(), "pool guards")
            add("jass.pool", first, "pool guards")
            add("vmSymbols", symbols, "pool guards")

    if w == 4:
        for fn, count, code in graphs["interners"](image):
            add("vmCode", code, "manager writer")
        for m in matches(rb"\x8b[\x89\x8b](....)\x56(?:\x89\x45.)?\xe8(....)[\x53\x57]"
                         rb"\x89\x30\x8d\x48(.)\x89\x70(.)\xe8(....)"):
            if disp(m, 3) == disp(m, 4)+w and any(disp(m, 1) == code+3*w for code, _ in out.get("vmCode", [])):
                function("reverseInsert", edge(m, 2), "reverse store")
                function("assignName", edge(m, 5), "reverse store")
                add("jass.reverseKey", disp(m, 4), "reverse store")
    else:
        reset = (rb"\x48\x83\xec\x28\xb9\x05\0\0\0\xe8(....)\x48\x85\xc0\x74\x0e\x4c\x8b\0"
                 rb"\xba\x01\0\0\0\x48\x8b\xc8\x41\xff\x10\x33\xd2\x8d\x4a\x05\xe8(....)\x48\x83\xc4\x28\xe9(....)")
        # MS x64 passes each literal in RCX via RIP-relative LEA.
        order = [b"unitbalance", b"unitweapons", b"unitabilities", b"unitui", b"unitdata"]
        md = cs.Cs(cs.CS_ARCH_X86, cs.CS_MODE_64)
        run = []
        for m in matches(rb"\x48\x8d\x0d(....)"):
            text = m.end(1) + int.from_bytes(m[1], "little", signed=True)
            name = data[text:text+40].split(b"\0")[0].lower() if 0 < text < len(data) else b""
            if name == b"units\\" + order[0]:
                run = []
            if name != b"units\\" + order[len(run)]:
                continue
            for op in md.disasm(bytes(data[m.end():m.end()+32]), m.end()):
                if op.mnemonic in ("call", "ret", "jmp", "int3"):
                    if op.bytes[0] == 0xe8:
                        dest = graphs["target"](data, op.address)
                        if not run or (dest == run[-1][1] and m.start()-run[-1][0] <= 40):
                            run.append((m.start(), dest))
                    break
            if len(run) == len(order):
                function("source.slkOpen", run[0][1], "five RIP-relative SLK names")
                run = []
        owners = image.rtti("CWar3SlkDatabase")
        for m in matches(rb"\x48\x8d\x05(....)\x48\x89\x01\x48\x8b\x49\x08\x48\x85\xc9\x74\x06"
                         rb"\xe8(....)\x90\x48\xc7\x43\x08\0\0\0\0"):
            if m.end(1) + int.from_bytes(m[1], "little", signed=True) in owners:
                function("source.slkClose", edge(m, 2), "SLK owner destructor")
        managers = set()
        for m in matches(reset):
            if all(image.executable(edge(m, n)) for n in (1, 2, 3)):
                managers.add(edge(m, 1))
                add("reset", m.start(), "release-clear-tail")
                add("getInstance", edge(m, 1), "release-clear-tail")
        for m in matches(rb"\x40\x53\x48\x83\xec\x20\x48\x8b\xd9\xb9\x05\0\0\0\xe8(....)"
                         rb"\x48\x85\xc0\x74.\x48\x8d\x48.\x48\x8b\xd3\xe8....\x48\x85\xc0\x75.\xb9\x57"):
            if edge(m, 1) in managers:
                add("lookupNative", m.start(), "manager dictionary")
        # Running script stack, independent of the VM slot array. Require
        # lookup of the same manager and indexing by (depth - 1).
        for m in matches(rb"\xb9\x05\0\0\0\xe8(....)\x48\x85\xc0\x74.\x4c\x63\x40(.)"
                         rb"\x48\x8b\x40\x10\x4e\x8b\x4c\xc0\xf8"):
            if edge(m, 1) in managers:
                add("jass.stackDepth", disp(m, 2), "executing VM stack top")
        counts = {}
        for m in matches(rb"\xb9\x05\0\0\0\xe8(....).{0,36}?\x3b\x98(....)\x72.\xb9\x57\0\0\0"
                         rb".{4,40}?\x48\x8b\x80(....).{0,4}?\x48\x8b[\x04\x0c]\xd8"):
            if edge(m, 1) in managers and disp(m, 3) == disp(m, 2)+w:
                counts.setdefault(disp(m, 2), set()).add(m.start())
        for count, hits in counts.items():
            if len(hits) >= 2:
                add("vmCount", count, f"{len(hits)} manager bounds + scaled array")
        for m in matches(rb"\x48\x89\x74\x24.\x57\x48\x83\xec.\x4c\x8b\x89(....).{6,16}?\x0f\x84...."
                         rb"\x48\x8b\x91(....)\x48\x85\xd2\x0f\x84....\x48\x83\xb9(....)\0\x0f\x84...."):
            if (disp(m, 1) == disp(m, 3)+w and disp(m, 2) == disp(m, 3)+2*w
                    and 4096 < disp(m, 3) < 32768):
                add("internCode", m.start(), "three guarded code fields")
                add("vmCode", disp(m, 3), "three guarded code fields")
        for fn in image.rtti("CWorldFrameWar3"):
            for slot in range(32):
                start = image.ptr(fn+slot*w)
                if not image.executable(start):
                    break
                for m in re.compile(rb"\xe8(....)\x8b\xc8\xe8(....)", re.S).finditer(data, start, start+192):
                    producer, setter = edge(m, 1), edge(m, 2)
                    if (image.executable(producer) and image.executable(setter) and
                            data[producer:producer+10] == b"\x48\x83\xec\x28\xb9\x0d\0\0\0\xe8"
                            and graphs["target"](data, producer+9) in managers
                            and re.match(rb"\x89\x0d....\xc3", data[setter:setter+7], re.S)):
                        add("update", start, f"frame slot {slot} + instance 13")
                        add("clockSetter", setter, "clock store")

    # Look for adjacent code dictionaries at offsets measured in pointer widths.
    forward = (rb"\x55\x8b\xec\xff\x75\x08\x8b\x89(....)\xe8....\x85\xc0\x74.\x8b\x40\x18" if w == 4 else
               rb"\x48\x83\xec\x28\x48\x8b\x89(....)\xe8....\x48\x85\xc0\x74.\x48\x8b\x40\x30")
    reverse = (rb"\x55\x8b\xec\x8b\x45\x08\x8d\x55\x08\x8b\x89(....)\x52\x50" if w == 4 else
               rb"\x4c\x8b\x89(....)\x41\x8b\x41[\x40\x48]\x83\xf8\xff")
    for code, _ in out.get("vmCode", []):
        for pattern, delta, key in ((forward, -w, "resolveCode"), (reverse, 3*w, "codeName")):
            for m in matches(pattern):
                if disp(m, 1) == code + delta:
                    add(key, m.start(), "adjacent dictionary consumer")
    txt = runpy.run_path(str(Path(__file__).with_name("abi-txt.py")))
    roles = "create release load sections keys count value".split()
    for chain, copy in txt["recover"](image, graphs["base"]["paths"](image)):
        evidence = f"shared TXT copy {copy:x}" if copy else "shared TXT inline retain"
        for key, fn in zip(roles, chain, strict=True):
            add("source."+key, fn, evidence)
    return out


if __name__ == "__main__":
    path, observation = sys.argv[1:]
    image = Observation(path, observation)
    disk = Image(path)
    json.dump(dict(disk=graphs["calibrate"](disk), disk_extra=observed(disk),
                   runtime=graphs["calibrate"](image), extra=observed(image)), sys.stdout, indent=2)
