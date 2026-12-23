"""Shared TXT consumer graph on Classic 1.31. Read-only, no build labels."""
from collections import Counter
import re
import struct

import capstone as cs


def rel(data, operand):
    return operand + 4 + struct.unpack_from("<i", data, operand)[0]


def loops(image, table, count):
    """Find the owner constructor and per-file method through the profile run."""
    d = image.data
    if image.w == 4:
        for p in image.refs(image.base+table, "<I"):
            if not image.executable(p):
                continue
            m = re.match(rb"\xff\xb6(....)\xe8....\x8b\x0d(....)\x83\xc4\x04\xff\xb6\1"
                         rb"\xe8(....)\x83\xc6\x04\x81\xfe(....)\x72(.)", d[p-2:p+50], re.S)
            if not m or int.from_bytes(m[4], "little") != count*4 or m[5][0]+m.end() != 256:
                continue
            for ctor in re.finditer(rb"\xe8(....)\x89\x35" + re.escape(m[2]), d[p-64:p], re.S):
                yield rel(d, p-64+ctor.start(1)), rel(d, p-2+m.start(3))
    else:
        pattern = (rb"\x48\x8b\xcb\xe8(....)\x90\x48\x89\x1d(....)\x48\x8d\x1d(....)\xbf(....)"
                   rb"\x66\x90\x48\x8b\x0b\xe8....\x48\x8b\x13\x48\x8b\x0d(....)\xe8(....)"
                   rb"\x48\x8d\x5b\x08\x48\x83\xef\x01\x75\xdf")
        for m in re.finditer(pattern, d, re.S):
            if (rel(d, m.start(3)) == table and int.from_bytes(m[4], "little") == count
                    and rel(d, m.start(2)) == rel(d, m.start(5))):
                yield rel(d, m.start(1)), rel(d, m.start(6))


def recover(image, runs):
    d, w = image.data, image.w
    md = cs.Cs(cs.CS_ARCH_X86, cs.CS_MODE_32 if w == 4 else cs.CS_MODE_64)

    def calls(start, limit):
        if not image.executable(start):
            return
        for op in md.disasm(bytes(d[start:start+limit]), start):
            if op.mnemonic in ("ret", "int3"):
                break
            if op.bytes[0] == 0xe8:
                fn = rel(d, op.address+1)
                if image.executable(fn):
                    yield op.address, fn

    def releases(fn):
        # Strong then weak decrement. The two virtual calls use slots 2 and 3.
        if not image.executable(fn):
            return False
        for op in md.disasm(bytes(d[fn:fn+1440]), fn):
            if op.mnemonic in ("int3", "ret"):
                break
        else:
            return False
        body = d[fn:op.address]
        return bool(re.search(rb"\xf0\x44?\x0f\xc1.{1,24}\xff[\x50\x52]" + bytes([2*w]) +
                              rb".{0,12}\xf0\x44?\x0f\xc1.{1,24}\xff[\x50\x52]" + bytes([3*w]), body, re.S))

    def visitor(site, kind):
        body = d[site-60:site]
        if w == 4:
            pattern = rb"\x68(....).{0,12}\x8b\xcc\x50\xe8....$"
            for m in re.finditer(pattern, body, re.S):
                yield image.ptr(site-60+m.start(1))
        else:
            op = rb"\x48\x8d\x15" if kind == "sections" else rb"\x4c\x8d\x05"
            for m in re.finditer(op + rb"(....).{3,12}$", body, re.S):
                yield rel(d, site-60+m.start(1))

    def getter(count_fn):
        # Same field lookup. Count consumes size; value bounds-checks index,
        # then selects a record. Exclude typed copy/delete overloads.
        edges = list(calls(count_fn, 112))
        if not edges:
            return
        site, lookup = edges[0]
        size = rb"\x83\xc4\x0c\x85\xc0\x74.\x8b\x70\x04" if w == 4 else rb"\x48\x85\xc0\x74.\x8b\x78\x08"
        if not re.match(size, d[site+5:site+20], re.S):
            return
        check = (rb"\x83\xc4\x0c\x85\xc0\x74.\x8b\x55\x18\x3b\x50\x04\x73.\x8b\x00" if w == 4 else
                 rb"\x48\x85\xc0\x74.\x48\x3b\x78\x08\x73.\x48\x8b\x00")
        for m in re.finditer(rb"\xe8(....)" + check, d, re.S):
            if rel(d, m.start(1)) != lookup:
                continue
            # Verify the entry through a caller passing the extra index.
            for site in indexed:
                addr = rel(d, site+1)
                if not 0 < m.start()-addr < 100 or not image.executable(addr):
                    continue
                ops = list(calls(addr, 112))
                if not ops or ops[0] != (m.start(), lookup):
                    continue
                if w == 4:
                    if releases(count_fn) and releases(addr):
                        yield addr
                elif len(edges) > 1 and len(ops) > 1 and edges[1][1] == ops[1][1] and releases(ops[1][1]):
                    yield addr

    def owners(ctor, method):
        init, read = list(calls(ctor, 100)), list(calls(method, 100))
        if len(init) < 2 or not read:
            return
        create, move = init[0][1], init[1][1]
        prefix = d[create:create+96]
        counters = b"".join(b"\xc7\x42"+bytes([n])+b"\x01\0\0\0" for n in (w, w+4))
        if counters not in prefix or not releases(move):
            return
        if w == 4:
            if len(read) != 2 or read[1][0]-read[0][0] != 5:
                return
            copy = read[0][1]
            if b"\xf0\x0f\xb1" not in d[copy:copy+64] or not releases(read[-1][1]):
                return
        else:
            if b"\xf0\x41\x0f\xb1" not in d[method:read[0][0]]:
                return
            drops = list(calls(read[-1][1], 960))
            if not any(releases(fn) for _, fn in drops):
                return
            copy = None
        yield create, move, read[-1][1], copy

    # Intersect the permanent profile loader with a temporary database pass.
    # Discard incomplete chains instead of publishing independent guesses.
    index_pattern = (rb"\x57\x51\x83\xec\x08\x8b\xcc\x50\xe8....\xe8" if w == 4 else
                     rb"\x44\x8b\xcd\x4c\x8b\xc6\x48\x8b\xd3\x48\x8b\xc8\xe8")
    indexed = {m.end()-1 for m in re.finditer(index_pattern, d, re.S) if image.executable(m.start())}
    for table, length in runs:
        for ctor, method in sorted(set(loops(image, table, length))):
            for create, move, load, copy in owners(ctor, method):
                for m in re.finditer(rb"\xe8(?=....)", d, re.S):
                    if rel(d, m.start()+1) != create or not image.executable(m.start()):
                        continue
                    edges = list(calls(m.start()+5, 240))
                    if copy:
                        edges = [(s, f) for s, f in edges if f != copy]
                    if len(edges) < 2 or edges[0][1] != load:
                        continue
                    section_site, sections = edges[1]
                    for row in visitor(section_site, "sections"):
                        for key_site, keys in calls(row, 212):
                            for field in visitor(key_site, "keys"):
                                seen = Counter(f for _, f in calls(field, 416) if f != copy)
                                for count, n in seen.items():
                                    if n != 2:
                                        continue
                                    for value in getter(count):
                                        if not releases(sections) or not releases(keys):
                                            continue
                                        chain = (create, move, load, sections, keys, count, value)
                                        if len(set(chain)) == 7:
                                            yield chain, copy
