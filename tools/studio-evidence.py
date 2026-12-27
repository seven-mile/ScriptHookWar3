"""Cross-check Gx device slot candidates. No running process or adapter bindings required."""
import argparse
import hashlib
import json
from pathlib import Path
import runpy
import struct

import capstone as cs

Image = runpy.run_path(str(Path(__file__).with_name("inspect-port.py")))["Image"]


def identity(data):
    pe, = struct.unpack_from("<I", data, 60)
    if data[:2] != b"MZ" or data[pe:pe+4] != b"PE\0\0":
        raise ValueError("expected PE header")
    return tuple(struct.unpack_from(fmt, data, pe + off)[0]
                 for fmt, off in (("<H", 4), ("<I", 8), ("<I", 80)))


def imports(image, header):
    """Ordinary named imports only. Absence does not exclude dynamic loading."""
    pe, = struct.unpack_from("<I", header, 60)
    start, size = struct.unpack_from("<II", header, pe + (144 if image.w == 8 else 128))
    data = image.data
    for entry in range(start, start + size - 19, 20):
        names, _, _, dll, slots = struct.unpack_from("<5I", data, entry)
        if not dll:
            break
        for off in range(0, len(data) - (names or slots), image.w):
            rva, = struct.unpack_from(image.fmt, data, (names or slots) + off)
            if not rva:
                break
            if rva < len(data):
                yield bytes(data[rva+2:rva+96]).split(b"\0")[0].decode("ascii"), slots + off


def inspect_slot(md, image, code, table, index, swap):
    # Bounded linear evidence only, not reachability or interface identification.
    start = image.ptr(table + index * image.w)
    if not image.executable(start):
        raise ValueError("slot does not point into executable code")
    out = dict(rva=hex(start), indirect=[])
    loaded = {}
    for i in md.disasm(code[start:start + 1024], start):
        if i.mnemonic in ("ret", "int3"):
            break
        if i.mnemonic == "mov" and i.operands[0].type == cs.CS_OP_REG and i.operands[1].type == cs.CS_OP_MEM:
            loaded = {i.operands[0].reg: i.operands[1].mem.disp}
        elif i.mnemonic == "call":
            arg = i.operands[0]
            if arg.type == cs.CS_OP_IMM and image.executable(arg.imm):
                out.setdefault("first_direct", hex(arg.imm))
            if arg.type == cs.CS_OP_MEM and not arg.mem.base and swap and arg.mem.disp == image.base + swap:
                out["wgl_swap_call"] = hex(i.address)
            disp = loaded.get(arg.reg) if arg.type == cs.CS_OP_REG else None
            if arg.type == cs.CS_OP_MEM and arg.mem.base:
                disp = arg.mem.disp
            if disp in [n * image.w for n in (15, 17, 42, 43)]:
                out["indirect"].append([hex(i.address), hex(disp), i.op_str])
            loaded.clear()
        elif i.mnemonic != "push":
            loaded.clear()
    return out


def probe(args):
    image = Image(args.client)
    with args.client.open("rb") as stream:
        header = stream.read(4096)
    code = image.data
    result = dict(width=image.w, timestamp=hex(image.timestamp), code="disk")
    if args.view:
        code = args.view.read_bytes()
        if identity(code) != identity(header) or len(code) < max(end for _, end in image.code):
            raise ValueError("expected matching RVA-indexed view with PE header and full code")
        result.update(code="observation", view_sha256=hashlib.sha256(code).hexdigest())
    names = dict(imports(image, header))
    result["imports"] = sorted(names.keys() & {"GetCursorPos", "ClipCursor", "SetCapture",
                                                "DispatchMessageA", "DispatchMessageW", "wglSwapLayerBuffers"})
    result["literals"] = [name for name in ("Direct3DCreate8", "Direct3DCreate9", "D3D11CreateDevice",
                                            "D3D12CreateDevice") if name.encode() + b"\0" in image.data]
    result["rtti"] = {name: sorted(map(hex, tabs)) for name in (
        "CMouseEvent", "CLayerInputObserver", "CWorldFrameWar3", "GxDeviceD3d11@Gx2", "GxDeviceOpenGl@Gx2")
        if (tabs := image.rtti(name))}
    md = cs.Cs(cs.CS_ARCH_X86, cs.CS_MODE_64 if image.w == 8 else cs.CS_MODE_32)
    md.detail = True
    result["devices"] = []
    for name, manual in zip(("CGxDeviceD3d", "CGxDeviceOpenGl"), args.tables or (None, None)):
        tables = {manual} if manual else image.rtti(name) | image.rtti(name + "@Gx1")
        for table in sorted(tables):
            if not 0 < table <= len(image.data) - 19 * image.w:
                raise ValueError("invalid vtable RVA")
            slots = {j: inspect_slot(md, image, code, table, j, names.get("wglSwapLayerBuffers"))
                     for j in (17, 18)}
            result["devices"].append(dict(name=name, table=hex(table), manual=bool(manual), slots=slots))
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("client", type=Path)
    parser.add_argument("--view", type=Path, help="RVA-indexed code observation including PE header")
    parser.add_argument("--tables", nargs=2, type=lambda s: int(s, 0), metavar=("D3D_RVA", "GL_RVA"))
    print(json.dumps(probe(parser.parse_args()), indent=2))
