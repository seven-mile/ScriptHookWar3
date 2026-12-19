#!/usr/bin/env python3
"""Extract read-only native registration evidence from unmodified x86 PE files."""

from __future__ import annotations

import argparse
import hashlib
import json
import re
import struct
from dataclasses import dataclass
from datetime import datetime, timezone
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "artifacts" / "python"))
import capstone


IMAGE_SCN_MEM_EXECUTE = 0x20000000
IMAGE_SCN_MEM_READ = 0x40000000
MAX_SIGNATURE_LENGTH = 256
MAX_NATIVE_NAME_LENGTH = 64
SIGNATURE_PATTERN = re.compile(r"^\((?:[A-Z][A-Za-z0-9_]*;?)*\)(?:V|[A-Z][A-Za-z0-9_]*;?)$")


@dataclass(frozen=True)
class Section:
    name: str
    rva: int
    file_offset: int
    file_size: int
    virtual_size: int
    characteristics: int

    def contains_rva(self, value: int, size: int = 1) -> bool:
        limit = max(self.file_size, self.virtual_size)
        return self.rva <= value and value + size <= self.rva + limit

    def contains_file(self, value: int, size: int = 1) -> bool:
        return self.file_offset <= value and value + size <= self.file_offset + self.file_size


class PEFile:
    def __init__(self, path: Path):
        self.path = path
        self.data = path.read_bytes()
        self.sha256 = hashlib.sha256(self.data).hexdigest()
        pe_offset = self.unpack(0x3C, "I") if len(self.data) >= 0x40 else 0
        if self.data[:2] != b"MZ" or self.data[pe_offset:pe_offset + 4] != b"PE\0\0":
            raise ValueError(f"{path}: not a valid PE file")
        machine, count, timestamp, unused0, unused1, optional_size, unused2 = self.unpack(
            pe_offset + 4, "HHIIIHH")
        optional = pe_offset + 24
        if self.unpack(optional, "H") != 0x10B:
            raise ValueError(f"{path}: expected x86 PE32")
        self.machine = machine
        self.timestamp = timestamp
        self.image_base = self.unpack(optional + 28, "I")
        self.image_size = self.unpack(optional + 56, "I")
        self.sections = []
        table = optional + optional_size
        for index in range(count):
            raw_name, virtual_size, rva, file_size, file_offset = self.unpack(
                table + index * 40, "8sIIII")
            characteristics = self.unpack(table + index * 40 + 36, "I")
            self.sections.append(Section(
                raw_name.rstrip(b"\0").decode("ascii"), rva, file_offset,
                file_size, virtual_size, characteristics))

    def unpack(self, offset: int, layout: str):
        values = struct.unpack_from("<" + layout, self.data, offset)
        return values[0] if len(values) == 1 else values

    def section_at_rva(self, rva: int) -> Section | None:
        return next((item for item in self.sections if item.contains_rva(rva)), None)

    def is_executable(self, rva: int) -> bool:
        section = self.section_at_rva(rva)
        return bool(section and section.characteristics & IMAGE_SCN_MEM_EXECUTE)

    def rva_to_offset(self, rva: int, size: int = 1) -> int:
        section = self.section_at_rva(rva)
        if section is None:
            raise ValueError(f"RVA 0x{rva:X} is outside the image")
        offset = section.file_offset + rva - section.rva
        if not section.contains_file(offset, size):
            raise ValueError(f"RVA 0x{rva:X} is not backed by file bytes")
        return offset

    def c_string(self, rva: int, maximum: int = MAX_SIGNATURE_LENGTH) -> str | None:
        section = self.section_at_rva(rva)
        if section is None or not section.characteristics & IMAGE_SCN_MEM_READ:
            return None
        offset = self.rva_to_offset(rva)
        section_end = section.file_offset + section.file_size
        search_end = min(offset + maximum, section_end)
        limit = self.data.find(b"\0", offset, search_end)
        if limit < 0 or limit == offset:
            return None
        value = self.data[offset:limit]
        if any(byte < 0x20 or byte > 0x7E for byte in value):
            return None
        return value.decode("ascii")

    def references_to(self, rva: int) -> list[dict]:
        needle = struct.pack("<I", self.image_base + rva)
        result = []
        cursor = 0
        while (cursor := self.data.find(needle, cursor)) >= 0:
            for section in self.sections:
                if section.contains_file(cursor, 4):
                    result.append({
                        "reference_rva": section.rva + cursor - section.file_offset,
                        "section": section.name,
                        "immediate_offset": cursor - section.file_offset,
                        "executable": bool(section.characteristics & IMAGE_SCN_MEM_EXECUTE),
                    })
                    break
            cursor += 1
        return result

    def disassemble(self, rva: int, count: int = 25):
        offset = self.rva_to_offset(rva)
        code = self.data[offset:offset + count * 8]
        decoder = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
        decoder.detail = True
        result = []
        for instruction in decoder.disasm(code, self.image_base + rva):
            operands = []
            for operand in instruction.operands:
                item = {"type": int(operand.type)}
                if operand.type == capstone.x86.X86_OP_IMM:
                    item["value_rva"] = int(operand.imm) - self.image_base
                elif operand.type == capstone.x86.X86_OP_MEM:
                    item["disp_rva"] = operand.mem.disp - self.image_base
                operands.append(item)
            result.append({
                "rva": instruction.address - self.image_base,
                "bytes": instruction.bytes.hex(),
                "text": f"{instruction.mnemonic} {instruction.op_str}".rstrip(),
                "groups": list(instruction.groups),
                "operands": operands,
            })
            if len(result) >= count:
                break
        return result

    def registration_sequences(self, start_name: str = "Deg2Rad", maximum: int = 3000) -> list[dict]:
        name_raw = start_name.encode("ascii") + b"\0"
        entries = []
        for section in self.sections:
            if not section.characteristics & IMAGE_SCN_MEM_READ:
                continue
            cursor = section.file_offset
            while (cursor := self.data.find(name_raw, cursor,
                    section.file_offset + section.file_size)) >= 0:
                rva = section.rva + cursor - section.file_offset
                for reference in self.references_to(rva):
                    if not reference["executable"]:
                        continue
                    for instruction_rva in range(reference["reference_rva"] - 6,
                                                  reference["reference_rva"] + 1):
                        if self.data[self.rva_to_offset(instruction_rva)] != 0xBA:
                            continue
                        entry = self.registration_at(instruction_rva - 5)
                        if entry is not None and entry["name"] == start_name:
                            entries.append(entry)
                            break
                cursor += 1
        entries = list({item["register_rva"]: item for item in entries}.values())
        entries.sort(key=lambda item: item["register_rva"])
        sequences = []
        for entry in entries:
            sequence = []
            names = set()
            skipped = []
            current = entry
            for unused in range(maximum):
                if current["binder_rva"] != entry["binder_rva"]:
                    raise ValueError("Unexpected binder inside a registration sequence")
                if current["name"]:
                    if current["name"] in names:
                        raise ValueError(f"Duplicate native within one sequence: {current['name']}")
                    names.add(current["name"])
                    sequence.append({key: value for key, value in current.items() if key != "instructions"})
                else:
                    skipped.append({
                        key: value for key, value in current.items()
                        if key in ("register_rva", "signature", "function_rva", "name_rva")
                    })
                next_entry = self.registration_at(current["register_rva"] + 20)
                if next_entry is None:
                    break
                current = next_entry
            sequences.append({
                "anchor": entry["name"],
                "register_rva": entry["register_rva"],
                "binder_rva": entry["binder_rva"],
                "count": len(sequence),
                "natives": sequence,
                "empty_names": skipped,
                "end_rva": current["register_rva"],
            })
        return sequences

    def registration_at(self, register_rva: int):
        decoded = self.disassemble(register_rva, 4)
        expected = (0x68, 0xBA, 0xB9, 0xE8)
        if len(decoded) != 4:
            return None
        if any(len(item["bytes"]) != 10 or item["bytes"][:2] != f"{opcode:02x}"
               for item, opcode in zip(decoded, expected)):
            return None
        for item, mnemonic in zip(decoded, ("push", "mov", "mov", "call")):
            if not item["text"].startswith(mnemonic + " "):
                return None
        signature_rva = next(item["value_rva"] for item in decoded[0]["operands"] if "value_rva" in item)
        name_rva = next(item["value_rva"] for item in decoded[1]["operands"] if "value_rva" in item)
        function_rva = next(item["value_rva"] for item in decoded[2]["operands"] if "value_rva" in item)
        relative_call = self.unpack(self.rva_to_offset(decoded[3]["rva"]) + 1, "i")
        name = self.c_string(name_rva, MAX_NATIVE_NAME_LENGTH)
        signature = self.c_string(signature_rva)
        section = self.section_at_rva(function_rva)
        name_section = self.section_at_rva(name_rva)
        if name is None or signature is None or name_section is None or section is None:
            return None
        if name_section.characteristics & IMAGE_SCN_MEM_EXECUTE:
            return None
        if not section.characteristics & IMAGE_SCN_MEM_EXECUTE:
            return None
        if not self.is_executable(register_rva):
            return None
        if not SIGNATURE_PATTERN.fullmatch(signature):
            return None
        binder_rva = decoded[-1]["rva"] + 5 + relative_call
        if not self.is_executable(binder_rva):
            return None
        return {
            "register_rva": register_rva,
            "name_rva": name_rva,
            "signature_rva": signature_rva,
            "function_rva": function_rva,
            "binder_rva": binder_rva,
            "signature": signature,
            "name": name,
            "instructions": decoded,
        }


def inspect_version(path: Path) -> dict:
    pe = PEFile(path)
    result = {
        "path": str(path),
        "sha256": pe.sha256,
        "machine": pe.machine,
        "timestamp": pe.timestamp,
        "image_base": hex(pe.image_base),
        "image_size": hex(pe.image_size),
        "note": "Read-only static candidates; never call or patch these addresses without validation.",
        "sections": [item.__dict__ for item in pe.sections],
        "anchors": {},
    }
    for name in ("Deg2Rad", "(R)R", "Rad2Deg", "EnableSelect", "StringCase"):
        cursor = 0
        raw_name = name.encode("ascii") + b"\0"
        matches = []
        while (cursor := pe.data.find(raw_name, cursor)) >= 0:
            section = next((item for item in pe.sections if item.contains_file(cursor)), None)
            if section is not None:
                rva = section.rva + cursor - section.file_offset
                matches.append({
                    "string_rva": rva,
                    "references": pe.references_to(rva),
                })
            cursor += 1
        result["anchors"][name] = matches
    result["deg2rad_candidates"] = []
    for anchor in result["anchors"]["Deg2Rad"]:
        for reference in anchor["references"]:
            candidate = {
                **reference,
                "window_before_anchor": pe.disassemble(reference["reference_rva"] - 16, 32),
            }
            if reference["executable"]:
                for instruction_rva in range(reference["reference_rva"] - 6,
                                              reference["reference_rva"] + 1):
                    if pe.data[pe.rva_to_offset(instruction_rva)] != 0xBA:
                        continue
                    entry = pe.registration_at(instruction_rva - 5)
                    if entry is not None and entry["name"] == "Deg2Rad":
                        candidate["parsed_registration"] = entry
                        break
            result["deg2rad_candidates"].append(candidate)
    result["sequences"] = pe.registration_sequences()
    result["game_candidate"] = select_game_sequence(result["sequences"])
    return result


def select_game_sequence(sequences: list[dict]) -> dict | None:
    """Select the complete native block; reject ambiguous/editor-only results."""
    candidates = []
    for sequence in sequences:
        natives = {item["name"]: item for item in sequence["natives"]}
        if len(natives) != sequence["count"] or "Preloader" not in natives:
            continue
        probe_names = ("Deg2Rad", "Rad2Deg", "Sin", "Cos", "Tan", "Asin", "Acos", "Atan", "Pow")
        functions = {natives[name]["function_rva"] for name in probe_names if name in natives}
        if len(functions) >= 2:
            candidates.append((sequence, natives))
    if len(candidates) != 1:
        return None
    sequence, by_name = candidates[0]
    return {
        "count": sequence["count"],
        "start_register_rva": sequence["register_rva"],
        "last_register_rva": sequence["natives"][-1]["register_rva"],
        "binder_rva": sequence["binder_rva"],
        "distinct_implementations": len({item["function_rva"] for item in sequence["natives"]}),
        "selection_reason": "Includes Preloader; mathematical anchors have distinct implementations, unlike editor stubs",
        "excluded_sequences": [item["count"] for item in sequences if item is not sequence],
        "sample": {
            name: by_name[name] for name in (
                "Deg2Rad", "Player", "CreateGroup", "IsUnitType", "GetPlayerName", "Preloader")
            if name in by_name
        },
    }


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game_dll", type=Path, nargs="+")
    parser.add_argument("--output", required=True, type=Path)
    arguments = parser.parse_args()
    output = {
        "generated_at": datetime.now(timezone.utc).isoformat(),
        "versions": [inspect_version(path) for path in arguments.game_dll],
    }
    arguments.output.parent.mkdir(parents=True, exist_ok=True)
    arguments.output.write_text(json.dumps(output, indent=2), encoding="utf-8")
    print(arguments.output)
    for version in output["versions"]:
        print(version["path"], version["sha256"])
        for name, anchors in version["anchors"].items():
            count = sum(len(item["references"]) for item in anchors)
            print(f"  {name}: {len(anchors)} strings, {count} direct references")
        print("  registration sequences:", [item["count"] for item in version["sequences"]])
        candidate = version["game_candidate"]
        if candidate is None:
            print("  game candidate: REJECTED (zero or multiple Preloader-containing blocks)")
            continue
        print(f"  game candidate: {candidate['count']} natives")
        for name, item in candidate["sample"].items():
            print(f"    {name}: {item['signature']} @ Game.dll+0x{item['function_rva']:X}")


if __name__ == "__main__":
    main()
