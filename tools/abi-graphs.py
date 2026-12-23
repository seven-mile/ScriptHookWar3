"""Post-score calibration on disk images. Keep separate from the frozen benchmark."""
import json
from pathlib import Path
import re
import runpy
import struct
import sys

import capstone as cs

base = runpy.run_path(str(Path(__file__).with_name("abi-evidence.py")))


def target(data, at):
    return at + 5 + struct.unpack_from("<i", data, at+1)[0]


def calls(image, md, start, size):
    for x in md.disasm(bytes(image.data[start:start+size]), start):
        if x.mnemonic in ("int3", "ret"):
            break
        if x.mnemonic == "call" and x.bytes[0] == 0xe8 and image.executable(x.operands[0].imm):
            yield x.address, x.operands[0].imm


def clock(image, getter):
    # Consumer of instance 13 followed by a leaf writing the clock global.
    data = image.data
    producers = set()
    for m in re.finditer(rb"(?:\xb9\x0d\0\0\0|\x6a\x0d)\xe8....", data, re.S):
        if image.executable(m.start()) and target(data, m.end()-5) == getter:
            producers.add(m.start())
    for m in re.finditer(rb"\xe8....(?:\x8b\xc8|\x51\xd9\x1c\x24)\xe8....", data, re.S):
        if not image.executable(m.start()) or target(data, m.start()) not in producers:
            continue
        setter = target(data, m.end()-5)
        if not image.executable(setter):
            continue
        body = data[setter:setter+32]
        write = re.match(rb"(?:\x89\x0d(....)\xc3|\x55\x8b\xec\xf3\x0f\x10\x45\x08\xf3\x0f\x11\x05(....)\x5d\xc3)", body, re.S)
        if not write:
            continue
        addr = int.from_bytes(write[1] or write[2], "little") - image.base
        if not 0 < addr < len(data) or image.executable(addr):
            continue
        # Trace back only to aligned entries actually referenced by a table.
        for p in range((m.start()-192+15) & ~15, m.start(), 16):
            if not re.match(rb"(?:\x55\x8b\xec|\x6a\xff\x68|\x53\x8b\xdc)", data[p:p+3]):
                continue
            for ref in image.refs(image.base + p, image.fmt):
                if (ref % 4 == 0 and ref >= 8 and ref+12 <= len(data)
                        and all(image.executable(image.ptr(ref+j)) for j in (-8, -4, 4, 8))):
                    yield p, setter


def profile(image, path, length):
    data = image.data
    sites = sorted(p for p in image.refs(image.base + path, image.fmt) if image.executable(p))
    for a, b in zip(sites, sites[1:]):
        if b-a > 32 or data[a+4] != 0xe8:
            continue
        # Index increments by a pointer. Bound must agree with the data run.
        limit = b"\x81\xfe" + struct.pack("<I", length * image.w) + b"\x72"
        end = data.find(limit, b+4, b+40)
        if end < 0 or b"\x83\xc6\x04" not in data[b+4:end]:
            continue
        call = data.find(b"\xe8", b+4, end)
        if call < 0:
            continue
        load = target(data, call)
        if not image.executable(load):
            continue
        wrapper = data[load:load+18].find(b"\x8b\x49\x04\x6a\0\xe8")
        if wrapper >= 0:
            load = target(data, load+wrapper+5)
        for m in re.compile(rb"\xc7\x06....\xe8....", re.S).finditer(data, a-112, a):
            create = target(data, m.end()-5)
            if not image.executable(create):
                continue
            if data[create:create+4] == b"\x56\x8b\xf1\xe8" and data[create+8:create+11] == b"\x89\x46\x04":
                create = target(data, create+3)
            elif data[m.end():m.end()+3] != b"\x89\x46\x04":
                continue
            if image.executable(create) and image.executable(load):
                yield create, load


def callbacks(image, start, end):
    for m in re.compile(rb"[\xba\x68]....", re.S).finditer(image.data, start, end):
        cb = image.ptr(m.start()+1)
        if image.executable(cb):
            yield cb


def value_entries(image, getter):
    data = image.data
    # Some copy routines bypass the public argument shuffle or validation.
    # Require a two-stack-argument return or the cdecl validation tail.
    if b"\xc2\x08\0" in data[getter:getter+56] and b"\x8b\x40\x18" in data[getter:getter+56]:
        yield getter
    for m in re.finditer(rb"\x8b\x44\x24\x04\x56\x8b\x74\x24\x0c\x52\xe8....\x5e\xc2\x08\0", data, re.S):
        if image.executable(m.start()) and target(data, m.start()+10) == getter:
            yield m.start()
    for m in re.finditer(rb"\x55\x8b\xec\x8b\x55\x0c.{8,40}?\x89\x55\x0c\x5d\xe9....", data, re.S):
        if image.executable(m.start()) and target(data, m.end()-5) == getter:
            yield m.start()


def enumeration(image, md, create, load):
    data = image.data
    for m in re.finditer(rb"\xe8", data):
        site = m.start()
        if not image.executable(site) or target(data, site) != create:
            continue
        edges = list(calls(image, md, site+5, 100))
        if len(edges) < 3 or edges[0][1] != load or edges[2][0] - edges[1][0] > 10:
            continue
        for section in callbacks(image, edges[0][0]+5, edges[1][0]):
            inner = list(calls(image, md, section, 64))
            if len(inner) != 2:
                continue
            for key in callbacks(image, inner[0][0]+5, inner[1][0]):
                ops = list(calls(image, md, key, 240))
                if len(ops) < 5 or ops[0][1] != ops[2][1]:
                    continue
                # After the second count comes a destructive operation. Only
                # follow the subsequent bounded copy with an empty-buffer store.
                copy = ops[4][1]
                if not re.search(rb"\xc6[\x06\x07]\0", data[copy:copy+40]):
                    continue
                getters = [target(data, x.start()) for x in
                           re.compile(rb"\xe8....(?:\x83\xc4\x10)?\x85\xc0", re.S).finditer(data, copy, copy+88)]
                if len(getters) == 1 and image.executable(getters[0]):
                    for entry in value_entries(image, getters[0]):
                        yield edges[1][1], edges[2][1], inner[1][1], ops[0][1], entry


def food(image, md, fn):
    data = image.data
    for op in md.disasm(bytes(data[fn:fn+20]), fn):
        if op.mnemonic == "ret":
            return
        if op.bytes[0] not in (0xe8, 0xe9):
            continue
        helper = target(data, op.address)
        edges = list(calls(image, md, helper, 48))
        if not edges:
            return
        at, hash_fn = edges[0]
        tail = data[at+5:at+32]
        for pattern, offset in ((rb"\x50\xb9(....)\xe8....\x85\xc0", 0),
                                (rb"(?:\x8b\x35|\x8b\xf0\xa1)(....)\x83[\xf8\xfe]\xff\x74.\x8b[\x0d\x3d](....)", 28)):
            match = re.match(pattern, tail, re.S)
            if match:
                operand = int.from_bytes(match[match.lastindex], "little")
                if offset and int.from_bytes(match[1], "little") != operand + 8:
                    continue
                table = operand - image.base - offset
                if 0 < table < len(data) and not image.executable(table):
                    yield hash_fn, table, offset
        return


def slk_close(image):
    pattern = (rb"\x8b\xf1\x8b[\x46\x4e]\x04(?:\x85\xc9)?\xc7\x06(....)"
               rb"(?:\x85[\xc0\xc9])?\x74(?:\x05|\x09\x50)\xe8(....)"
               rb"(?:\x83\xc4\x04)?\xc7\x46\x04\0\0\0\0")
    tables = image.rtti("CWar3SlkDatabase")
    for m in re.finditer(pattern, image.data, re.S):
        table = image.ptr(m.start(1))
        close = target(image.data, m.start(2)-1)
        if (image.executable(m.start()) and image.executable(close)
                and table in tables):
            yield (close,)


def lookup(image, getter):
    # Both conventions enter the manager through instance five. A number of
    # sibling wrappers use other subobjects. Require an actual dictionary lookup.
    pattern = (rb"(?:\x56\x8b\xf1\xb9\x05\0\0\0|\x55\x8b\xec\x6a\x05)"
               rb"\xe8(....)(?:\x56|\x83\xc4\x04\x85\xc0\x74.\xff\x75\x08)"
               rb"\x8d\x48.\xe8....(?:\x5e\xc3|\x85\xc0\x75.\x6a\x57)")
    for m in re.finditer(pattern, image.data, re.S):
        if image.executable(m.start()) and target(image.data, m.start(1)-1) == getter:
            yield (m.start(),)


def interners(image):
    # Two-argument manager wrapper: select VM by index then delegate the
    # second argument. Some compilers inline both the check and array load.
    data = image.data
    wrapper = (rb"\xe8(....)(?:\x8b\x4d\x0c\x51|\x8b\x4c\x24\x08\x51|\xff\x75\x0c)"
               rb"\x8b\xc8\xe8(....)\x5d?\xc2\x08\0")
    accessor = (rb"(?:\x55\x8b\xec)?\x8b[\x81\x89](....)"
                rb"\x8b[\x45\x4d\x4c](?:\x08|\x24\x04)\x8b\x04[\x81\x88]\x5d?\xc2\x04\0")
    inline = (rb"\x3b\x91(....)\x72.\x6a\x57.{8,24}?\x8b\x81(....)"
              rb"\xff\x75\x0c\x8b\x0c\x90\xe8(....)\x5d\xc2\x08\0")
    for pattern in (wrapper, inline):
        for m in re.finditer(pattern, data, re.S):
            if not image.executable(m.start()):
                continue
            if m.lastindex == 2:
                helper = target(data, m.start(1)-1)
                match = re.match(accessor, data[helper:helper+24], re.S)
                if not match or not image.executable(helper):
                    continue
                count = int.from_bytes(match[1], "little") - image.w
            else:
                count = int.from_bytes(m[1], "little")
                if count + image.w != int.from_bytes(m[2], "little"):
                    continue
            fn = target(data, m.start(m.lastindex)-1)
            if not image.executable(fn):
                continue
            # The writer reads three adjacent VM fields through one base
            # register. Sibling manager wrappers share the index accessor.
            fields = {}
            for op in re.finditer(rb"\x8b([\x80-\xbf])(.{4})", data[fn:fn+120], re.S):
                d = int.from_bytes(op[2], "little")
                if 4096 <= d < 32768 and not d % image.w:
                    fields.setdefault(op[1][0] & 7, set()).add(d)
            for values in fields.values():
                if len(values) == 3 and max(values)-min(values) == 2*image.w:
                    yield fn, count, min(values)


def code_tables(image, pool):
    # Explicit ABI prior, not learned: forward dictionary one pointer before
    # vmCode, reverse dictionary three pointers after. Require both consumers.
    data = image.data
    for d in range(pool+12, pool+64, 4):
        forward, reverse = set(), set()
        for delta, hits in ((0, forward), (16, reverse)):
            for ref in image.refs(d+delta, "<I"):
                fn = ref & ~15
                if not image.executable(ref) or not 5 <= ref-fn <= 10:
                    continue
                body = data[fn:fn+96]
                if data[ref-2] != 0x8b or data[ref-1] & 0xc7 != 0x81:
                    continue
                if delta:
                    if (b"\xb8" in body and b"\xc2\x04\0" in body and
                            re.search(rb"(?:\x8d\x48\x18|\x83\xc1\x18|\x83\xf8\xff)", body)):
                        hits.add(fn)
                elif re.search(rb"\xe8....\x85\xc0\x74.\x8b\x40\x18\x5d?\xc2\x04\0\x33\xc0", body, re.S):
                    hits.add(fn)
        if len(forward) == len(reverse) == 1:
            yield forward.pop(), reverse.pop(), d + image.w


def calibrate(image):
    row = base["extract"](image)
    results = row["candidates"]

    def record(keys, tuples, why):
        for values in sorted(set(tuples)):
            for name, value in zip(keys.split(), values, strict=True):
                results.setdefault(name, []).append([value, why])

    if image.w == 4:
        md = cs.Cs(cs.CS_ARCH_X86, cs.CS_MODE_32)
        md.detail = True
        record("source.slkClose", slk_close(image), "SLK owner destructor")
        record("internCode vmCount vmCode", interners(image), "indexed VM writer")
        for pool, _ in results.get("jass.pool", []):
            record("resolveCode codeName vmCode", code_tables(image, pool), "paired dictionaries")
        for getter, _ in results.get("getInstance", []):
            record("lookupNative", lookup(image, getter), "manager lookup")
            record("update clockSetter", clock(image, getter), "clock producer/store")
        for fn, _ in results.get("unitTypes.foodNative", []):
            record("unitTypes.hash unitTypes.table unitTypes.operandOffset", food(image, md, fn), "food operand family")
        for path, length in base["paths"](image):
            for create, load in profile(image, path, length):
                record("source.create source.load", [(create, load)], "profile bound")
                record("source.sections source.release source.keys source.count source.value",
                       enumeration(image, md, create, load), "profile enumeration")
    return row


if __name__ == "__main__":
    json.dump([calibrate(base["Image"](f)) for f in sys.argv[1:]], sys.stdout, indent=2)
