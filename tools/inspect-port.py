"""Read-only PE evidence for War3 adapter research. Never installs a binding."""
from collections import Counter, defaultdict
from pathlib import Path
import argparse
import json
import re
import struct

ROLES = ("CWorldFrameWar3", "CCustomUnitData", "CCustomAbilityData", "CCustomItemData",
         "CUnitDatabase", "CAbilityDatabase",
         "CUnitCustomData", "CAbilityCustomData", "CWar3SlkDatabase", "CSLKDatabase",
         "CFileStreamNGDP", "SFileStream")


class Image:
    def __init__(self, path):
        data = Path(path).read_bytes()
        pe, = struct.unpack_from("<I", data, 60)
        magic, arch, n, self.timestamp = struct.unpack_from("<4sHHI", data, pe)
        if magic != b"PE\0\0" or arch not in (0x14c, 0x8664):
            raise ValueError("expected i386 or AMD64 PE")
        self.w = 8 if arch == 0x8664 else 4
        self.fmt = "<Q" if self.w == 8 else "<I"
        self.base, = struct.unpack_from(self.fmt, data, pe + (48 if self.w == 8 else 52))
        size, = struct.unpack_from("<I", data, pe+80)
        if not 0 < size <= 128 << 20:
            raise ValueError("unexpected image size")
        self.exports = struct.unpack_from("<II", data, pe + (136 if self.w == 8 else 120))
        self.data = bytearray(size)
        self.code = []
        start = pe + 24 + struct.unpack_from("<H", data, pe+20)[0]
        for i in range(n):
            off = start + i*40
            vs, va, length, raw = struct.unpack_from("<IIII", data, off+8)
            if va + length > size or raw + length > len(data):
                raise ValueError("invalid section")
            self.data[va:va+length] = data[raw:raw+length]
            if self.u32_header(data, off+36) & 0x20000000:
                self.code.append((va, va+min(length, vs)))

    @staticmethod
    def u32_header(data, off):
        return struct.unpack_from("<I", data, off)[0]

    def executable(self, value):
        return any(a <= value < b for a,b in self.code)

    def refs(self, value, fmt):
        needle = struct.pack(fmt, value)
        return (m.start() for m in re.finditer(re.escape(needle), self.data))

    def ptr(self, off):
        return struct.unpack_from(self.fmt, self.data, off)[0] - self.base

    def rtti(self, name):
        # MSVC complete object locator. x64 uses image-relative type and self.
        w = self.w
        result = set()
        pattern = rb"\.\?A[UV]" + name.encode() + b"@@\0"
        for m in re.finditer(pattern, self.data):
            td = m.start() - 2*w
            if td < 0:
                continue
            for at in self.refs(td + (self.base if w == 4 else 0), "<I"):
                loc = at - 12
                if loc < 0 or self.data[loc:at] != struct.pack("<III", int(w == 8),0,0):
                    continue
                if w == 8 and self.u32_header(self.data, loc+20) != loc:
                    continue
                for ref in self.refs(self.base + loc, self.fmt):
                    table = ref + w
                    if table % w == 0 and table+w <= len(self.data) and self.executable(self.ptr(table)):
                        result.add(table)
        return result

    def extension(self, ext):
        # Independent evidence on older x86 builds without usable RTTI.
        if self.w != 4:
            return set()
        tables = set()
        for match in re.finditer(re.escape(ext.encode()+b"\0"), self.data, re.I):
            for at in self.refs(self.base + match.start(), "<I"):
                if not self.executable(at-1) or self.data[at-1] != 0xb8 or self.data[at+4] != 0xc3:
                    continue
                for t in self.refs(self.base + at - 1, "<I"):
                    if t >= 16 and all(self.executable(self.ptr(t-j*4)) for j in range(5)):
                        tables.add(t-16)
        return tables

    def natives(self):
        if self.w != 4:
            return {}
        # Three literals followed by one direct registration call. Reject
        # generic stubs assigned to many names. Do not assume section order.
        pattern = rb"\x68(.{4})(\xba|\x68)(.{4})(\xb9|\x68)(.{4})\xe8(.{4})"
        candidates = []
        for m in re.finditer(pattern, self.data, re.S):
            if not self.executable(m.start()):
                continue
            sig, key, fn = (int.from_bytes(m[i],"little") - self.base for i in (1,3,5))
            if not self.executable(fn) or not (0 < sig < len(self.data) and 0 < key < len(self.data)):
                continue
            name = bytes(self.data[key:key+65]).split(b"\0")[0]
            signature = bytes(self.data[sig:sig+256]).split(b"\0")[0]
            if not re.fullmatch(rb"[A-Za-z_]\w*",name) or not re.fullmatch(rb"\([\w;]*\)[\w;]+",signature):
                continue
            call = m.end()+int.from_bytes(m[6],"little",signed=True)
            if self.executable(call):
                candidates.append((call, name.decode(), fn, signature.decode(), (m[2]+m[4]).hex()))
        if not candidates:
            return {}
        binder, n = Counter(x[0] for x in candidates).most_common(1)[0]
        if n < 500:
            return {}
        matches = defaultdict(set)
        for call, name, fn, sig, convention in candidates:
            if call == binder:
                matches[name].add((fn,sig,convention))
        counts = Counter(fn for pairs in matches.values() for fn,_,_ in pairs)
        bindings = {}
        for name, pairs in matches.items():
            specific = [p for p in pairs if counts[p[0]] == 1]
            if len(specific) == 1:
                fn, sig, style = specific[0]
                bindings[name] = [hex(fn), sig, style]
        return dict(registrar=hex(binder), names=len(matches), unique=len(bindings),
                    bindings=bindings)

    def object_loader(self):
        # A virtual extension getter supplies the file type. Both forms push
        # a stream callback before the getter. The reader ABI then diverges.
        if self.w != 4:
            return {}
        pattern = (rb"\x8b\x01(?:\x8b\x50\x10)?\x6a\x00\x51\x68(.{4})"
                   rb"\xff(?:\x50\x10|\xd2)"
                   rb"(\x50\xff\x75\x08|(?:\x8b\x4d\x08|\x8b\x4c\x24\x10)\x8b\xd0)\xe8(.{4})")
        candidates = []
        for m in re.finditer(pattern, self.data, re.S):
            start = m.start()
            if self.data[start-3:start] == b"\x55\x8b\xec":
                start -= 3
            callback = int.from_bytes(m[1], "little") - self.base
            reader = m.end() + int.from_bytes(m[3], "little", signed=True)
            if not all(self.executable(t) for t in (start, callback, reader)):
                continue
            stack = m[2][0] == 0x50
            if stack and self.data[m.end():m.end()+3] != b"\x83\xc4\x14":
                continue
            callers = []
            for site in re.finditer(rb"\x8b\xce\xe8(.{4})\x85\xc0\x75", self.data, re.S):
                call = site.start()+2
                if call+5+int.from_bytes(site[1], "little", signed=True) == start:
                    callers.append(hex(call))
            if len(callers) == 1:
                candidates.append(dict(caller=callers[0], load=hex(start), callback=hex(callback),
                                       read_file=hex(reader), read_call=hex(m.end()-5),
                                       reader_args="stack5" if stack else "register2_stack3"))
        return candidates[0] if len(candidates)==1 else {}

    def exe_roles(self):
        """x86 evidence. Match reader factories by the SLK they open, not allocation size."""
        if self.w != 4:
            return {}
        def target(site):
            if self.data[site] != 0xe8:
                return -1
            return site + 5 + struct.unpack_from("<i", self.data, site + 1)[0]

        def factory(site):
            entry = target(site)
            if not self.executable(entry) or entry + 0x60 > len(self.data):
                return
            # A lazy singleton allocates the reader, then calls its constructor.
            if self.data[entry+0x35] != 0x68:
                return
            ctor = target(entry + 0x55)
            if self.executable(ctor):
                return entry, ctor, self.u32_header(self.data, entry + 0x36)

        readers = defaultdict(list)
        pair = rb"\xff\x71\x08\x6a\x00\xe8....\x8b\xc8\xe8....\xe8....\x8b\xc8\xe9"
        for m in re.finditer(pair, self.data, re.S):
            if not self.executable(m.start()):
                continue
            raw, meta = factory(m.start()+5), factory(m.start()+17)
            bind = target(m.start()+12)
            if not raw or not meta or not self.executable(bind):
                continue
            # Some other families use exactly the same two allocation sizes.
            body = self.data[raw[1]:raw[1]+96]
            for family in ("Unit", "Ability"):
                key = ("Units\\" + family + "Data\0").encode()
                if any(b"\x68" + struct.pack("<I", self.base + hit.start()) in body
                       for hit in re.finditer(re.escape(key), self.data)):
                    readers[family].append(dict(dispatch=hex(m.start()), bind=hex(bind),
                        roots=[hex(raw[0]), hex(meta[0])], constructors=[hex(raw[1]), hex(meta[1])],
                        sizes=[raw[2], meta[2]]))
        result = {k: rows[0] for k, rows in readers.items() if len(rows) == 1}
        # The inlined save writer still consumes entries created here.
        pattern = rb"\x8b\x89(.{4})\x56\xe8....\x53\x8d\x48\x18\x89\x30\xe8"
        reverse = []
        for m in re.finditer(pattern, self.data, re.S):
            insert, assign = target(m.start()+7), target(m.end()-1)
            if all(self.executable(x) for x in (m.start(), insert, assign)):
                reverse.append(dict(table=hex(int.from_bytes(m[1], 'little')),
                                    insert=hex(insert), assign=hex(assign)))
        if len(reverse) == 1:
            result['code_names'] = reverse[0]
        return result

    def plugin_evidence(self):
        # Validate the adjacent argument descriptors, not just a string match.
        d = self.data
        stride = 8 + 2*self.w
        options = []
        for match in re.finditer(b"\x00plugin\x00", d):
            for r in self.refs(match.start()+1+self.base, self.fmt):
                if r < stride+8 or r+stride+self.w > len(d):
                    continue
                def descriptor(off, name, index):
                    start = self.ptr(off)
                    return (start >= 0 and d.startswith(name + b"\0", start)
                            and self.u32_header(d, off-4) == index)
                if (descriptor(r-stride, b"nocasc", 15) and descriptor(r, b"plugin", 16)
                        and descriptor(r+stride, b"graphicsapi", 17)):
                    options.append(hex(r))
        rva, size = self.exports
        exported = False
        if size >= 40 and rva and rva+size <= len(d):
            count, names = struct.unpack_from("<I4xI", d, rva+24)
            if count < 65536 and names+4*count <= len(d):
                exported = any(d.startswith(b"w3_api_call\0", self.u32_header(d, names+4*i))
                               for i in range(count))
        return dict(option=options, api_export=exported,
                    labels=sorted(set(s.decode() for s in re.findall(rb"w3api::\w+", d))))

    def report(self):
        roles = {}
        for name in ROLES:
            rtti = self.rtti(name)
            ext = {"CCustomUnitData":".w3u","CCustomAbilityData":".w3a",
                   "CCustomItemData":".w3t"}.get(name)
            getter = self.extension(ext) if ext else set()
            tables = rtti | getter
            if len(tables) != 1:
                continue
            table, = tables
            slots = []
            for pos in range(table,min(len(self.data)-self.w+1,table+32*self.w),self.w):
                fn = self.ptr(pos)
                if not self.executable(fn):
                    break
                slots.append(hex(fn))
            roles[name] = dict(table=hex(table), rtti=bool(rtti), extension=bool(getter),
                               code_pointer_run=slots)
        return dict(bits=8*self.w, stamp=hex(self.timestamp), size=hex(len(self.data)),
                    roles=roles, object_loader=self.object_loader(), registrations=self.natives(),
                    exe_roles=self.exe_roles(), plugin=self.plugin_evidence())


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("file")
    parser.add_argument("--all",action="store_true")
    args = parser.parse_args()
    result = Image(args.file).report()
    if not args.all and result["registrations"]:
        bindings = result["registrations"]["bindings"]
        result["registrations"]["bindings"] = {k:bindings[k] for k in
          ["GetUnitTypeId","GetFoodUsed","CreateUnit","BlzGetUnitBaseDamage"] if k in bindings}
    print(json.dumps(result,indent=2))
