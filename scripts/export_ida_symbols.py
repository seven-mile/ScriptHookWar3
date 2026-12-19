"""Read-only anchor export for the supported local Warcraft III binaries.

Run with idat.exe -A -Sscripts/export_ida_symbols.py Game.dll.
SHW3_IDA_EXPORT is a workspace output directory; when it is absent IDA uses
the IDB directory. No input executable, IDB, names or types are modified.
"""

import json
from pathlib import Path
import os

import ida_auto
import ida_funcs
import ida_name
import ida_nalt
import idaapi
import idautils
import idc
import ida_bytes
import ida_segment
import ida_ua


ANCHORS = (
    "Deg2Rad", "Rad2Deg", "EnableSelect", "StringCase", "IsUnitType",
    "Jass.cpp", "Agile.cpp", "config", ".pdb", "Warcraft III (build ",
)


def rva(address, image_base):
    return address - image_base


def address_text(address, image_base):
    if address == idaapi.BADADDR:
        return None
    return "0x{:X}".format(rva(address, image_base))


def function_for(address):
    function = ida_funcs.get_func(address)
    return function.start_ea if function else None


def call_target(instruction):
    for operand in instruction.ops:
        if operand.type in (ida_ua.o_near, ida_ua.o_far):
            return operand.addr
    return idaapi.BADADDR


def operands(instruction, image_base):
    result = []
    for operand in instruction.ops:
        if operand.type == ida_ua.o_void:
            break
        item = {
            "type": int(operand.type),
            "text": idc.print_operand(instruction.ea, operand.n),
        }
        if operand.type == ida_ua.o_imm:
            item["value"] = address_text(operand.value, image_base)
        elif operand.type in (ida_ua.o_mem, ida_ua.o_near, ida_ua.o_far):
            item["value"] = address_text(operand.addr, image_base)
        elif operand.type == ida_ua.o_displ:
            item["value"] = address_text(operand.addr, image_base)
            item["phrase"] = int(operand.phrase)
        result.append(item)
    return result


def instruction_at(address, image_base):
    instruction = ida_ua.insn_t()
    size = ida_ua.decode_insn(instruction, address)
    if size == 0:
        return None
    item = {
        "rva": address_text(address, image_base),
        "size": size,
        "mnemonic": idc.print_insn_mnem(address),
        "text": idc.generate_disasm_line(address, 0),
        "bytes": ida_bytes.get_bytes(address, size).hex(),
        "operands": operands(instruction, image_base),
        "function_rva": address_text(function_for(address), image_base),
        "call_target_rva": address_text(call_target(instruction), image_base),
    }
    item["xrefs"] = [
        address_text(xref.frm, image_base)
        for xref in idautils.XrefsTo(address)
    ]
    return item


def nearby_instructions(reference, image_base):
    start = idc.prev_head(reference, 0)
    for unused in range(11):
        start = idc.prev_head(start, 0)
    result = []
    for unused in range(28):
        if start == idaapi.BADADDR:
            break
        instruction = instruction_at(start, image_base)
        if instruction:
            result.append(instruction)
        if start >= reference + 48:
            break
        start = idc.next_head(start, reference + 64)
    return result


def section_for(address):
    section = ida_segment.getseg(address)
    if not section:
        return None
    return {
        "name": ida_segment.get_segm_name(section),
        "start": section.start_ea,
        "end": section.end_ea,
        "permission": section.perm,
    }


def value_pointer(value, image_base):
    if value < image_base:
        return False
    return ida_bytes.is_loaded(value) and ida_segment.getseg(value) is not None


def main():
    ida_auto.auto_wait()
    image_base = ida_nalt.get_imagebase()
    input_path = Path(ida_nalt.get_input_file_path())
    functions = []
    for address in idautils.Functions():
        function = ida_funcs.get_func(address)
        functions.append({
            "rva": rva(address, image_base),
            "end_rva": rva(function.end_ea, image_base),
            "name": ida_name.get_name(address) or idc.get_func_name(address),
        })

    strings = []
    for item in idautils.Strings():
        value = str(item)
        if not any(token in value for token in ANCHORS):
            continue
        xrefs = [xref.frm for xref in idautils.XrefsTo(item.ea)]
        strings.append({
            "rva": rva(item.ea, image_base),
            "value": value,
            "section": section_for(item.ea),
            "xrefs": [rva(address, image_base) for address in xrefs],
            "windows": [
                {"reference_rva": rva(address, image_base),
                 "instructions": nearby_instructions(address, image_base)}
                for address in xrefs
            ],
        })

    # One instruction pass covers literal addresses including missed xrefs.
    anchor_values = {}
    for string in strings:
        for anchor in ANCHORS:
            if anchor in string["value"]:
                anchor_values.setdefault(image_base + string["rva"], set()).add(anchor)
    immediate_refs = []
    for address in idautils.Heads():
        if not ida_bytes.is_code(ida_bytes.get_full_flags(address)):
            continue
        instruction = ida_ua.insn_t()
        if ida_ua.decode_insn(instruction, address) == 0:
            continue
        for operand in instruction.ops:
            if operand.type == ida_ua.o_void:
                break
            value_address = None
            if operand.type == ida_ua.o_imm:
                value_address = operand.value
            elif operand.type in (ida_ua.o_mem, ida_ua.o_displ):
                value_address = operand.addr
            if value_address is None or not value_pointer(value_address, image_base):
                continue
            for anchor in anchor_values.get(value_address, ()):
                immediate_refs.append({
                    "anchor": anchor,
                    "value_rva": rva(value_address, image_base),
                    "instruction": instruction_at(address, image_base),
                    "windows": nearby_instructions(address, image_base),
                })

    result = {
        "input": str(input_path),
        "file_name": input_path.name.lower(),
        "image_base": image_base,
        "functions": sorted(functions, key=lambda item: item["rva"]),
        "strings": strings,
        "immediate_refs": immediate_refs,
        "note": "Static candidates only; bind to Game.dll SHA256 and validate dynamically before use.",
    }

    source = ida_nalt.retrieve_input_file_sha256()
    if source:
        result["input_sha256"] = source if isinstance(source, str) else bytes(source).hex()

    default_directory = os.environ.get("SHW3_IDA_EXPORT")
    if default_directory:
        os.makedirs(default_directory, exist_ok=True)
        output_path = Path(default_directory) / (input_path.parent.name + ".json")
    else:
        output_path = Path(idc.get_idb_path() + ".shw3.json")
    with output_path.open("w", encoding="utf-8") as output:
        json.dump(result, output, ensure_ascii=False, indent=2)
    print("ScriptHookWar3 IDA export: " + str(output_path), flush=True)


main()
idc.qexit(0)
