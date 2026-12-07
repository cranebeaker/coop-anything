#!/usr/bin/env python3
"""
PE Import/Export Analyzer for Mafia II DE
Identifies hook candidates and DLL dependencies.
"""

import sys
import json
import struct
import mmap
from pathlib import Path
from typing import Dict, List, Any
from dataclasses import dataclass, asdict


@dataclass
class ImportEntry:
    dll: str
    function: str
    address: int  # IAT address
    ordinal: int = 0


@dataclass
class ExportEntry:
    name: str
    address: int
    ordinal: int


@dataclass
class SectionInfo:
    name: str
    virtual_address: int
    virtual_size: int
    raw_size: int
    characteristics: int
    executable: bool
    writable: bool
    readable: bool


def parse_pe(exe_path: Path) -> Dict[str, Any]:
    """Parse PE headers, imports, exports, sections."""
    with open(exe_path, 'rb') as f:
        with mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as mm:
            data = mm.read()

    # DOS header
    if data[:2] != b'MZ':
        raise ValueError("Not a valid PE file")

    pe_offset = struct.unpack('<I', data[0x3C:0x40])[0]
    if data[pe_offset:pe_offset+4] != b'PE\0\0':
        raise ValueError("Invalid PE signature")

    # COFF header
    machine = struct.unpack('<H', data[pe_offset+4:pe_offset+6])[0]
    num_sections = struct.unpack('<H', data[pe_offset+6:pe_offset+8])[0]
    timestamp = struct.unpack('<I', data[pe_offset+8:pe_offset+12])[0]
    opt_header_offset = pe_offset + 24

    # Optional header (PE32+)
    magic = struct.unpack('<H', data[opt_header_offset:opt_header_offset+2])[0]
    is_64bit = magic == 0x20b

    if is_64bit:
        image_base = struct.unpack('<Q', data[opt_header_offset+0x30:opt_header_offset+0x38])[0]
        entry_point = struct.unpack('<I', data[opt_header_offset+0x28:opt_header_offset+0x2C])[0]
        data_dir_offset = opt_header_offset + 0x70
    else:
        image_base = struct.unpack('<I', data[opt_header_offset+0x1C:opt_header_offset+0x20])[0]
        entry_point = struct.unpack('<I', data[opt_header_offset+0x10:opt_header_offset+0x14])[0]
        data_dir_offset = opt_header_offset + 0x60

    # Data directories
    # Index 1 = Import Table, Index 0 = Export Table
    import_rva = struct.unpack('<I', data[data_dir_offset+8:data_dir_offset+12])[0]
    import_size = struct.unpack('<I', data[data_dir_offset+12:data_dir_offset+16])[0]
    export_rva = struct.unpack('<I', data[data_dir_offset:data_dir_offset+4])[0]
    export_size = struct.unpack('<I', data[data_dir_offset+4:data_dir_offset+8])[0]

    # Sections
    sections = []
    section_table = opt_header_offset + (0xF0 if is_64bit else 0xE0)
    for i in range(num_sections):
        sec_offset = section_table + i * 40
        name = data[sec_offset:sec_offset+8].rstrip(b'\0').decode('ascii', errors='ignore')
        virtual_size = struct.unpack('<I', data[sec_offset+8:sec_offset+12])[0]
        virtual_addr = struct.unpack('<I', data[sec_offset+12:sec_offset+16])[0]
        raw_size = struct.unpack('<I', data[sec_offset+16:sec_offset+20])[0]
        raw_addr = struct.unpack('<I', data[sec_offset+20:sec_offset+24])[0]
        characteristics = struct.unpack('<I', data[sec_offset+36:sec_offset+40])[0]

        sections.append(SectionInfo(
            name=name,
            virtual_address=virtual_addr,
            virtual_size=virtual_size,
            raw_size=raw_size,
            characteristics=characteristics,
            executable=bool(characteristics & 0x20000000),
            writable=bool(characteristics & 0x80000000),
            readable=bool(characteristics & 0x40000000)
        ))

    # Helper: RVA to file offset
    def rva_to_offset(rva: int) -> int:
        for sec in sections:
            if sec.virtual_address <= rva < sec.virtual_address + sec.virtual_size:
                return sec.raw_size and (rva - sec.virtual_address + sec.raw_size - sec.virtual_size) or 0
                # Actually:
                return (rva - sec.virtual_address) + (raw_addr if 'raw_addr' in dir() else 0)
        return -1

    # Need section raw addresses
    section_map = {}
    for sec in sections:
        section_map[sec.virtual_address] = sec

    def rva_to_file_offset(rva: int) -> int:
        for sec in sections:
            if sec.virtual_address <= rva < sec.virtual_address + sec.virtual_size:
                return rva - sec.virtual_address + sec.raw_size  # This is wrong, need raw pointer
        return -1

    # Re-parse sections with raw pointer
    section_table = opt_header_offset + (0xF0 if is_64bit else 0xE0)
    section_infos = []
    for i in range(num_sections):
        sec_offset = section_table + i * 40
        name = data[sec_offset:sec_offset+8].rstrip(b'\0').decode('ascii', errors='ignore')
        virtual_size = struct.unpack('<I', data[sec_offset+8:sec_offset+12])[0]
        virtual_addr = struct.unpack('<I', data[sec_offset+12:sec_offset+16])[0]
        raw_size = struct.unpack('<I', data[sec_offset+16:sec_offset+20])[0]
        raw_ptr = struct.unpack('<I', data[sec_offset+20:sec_offset+24])[0]
        characteristics = struct.unpack('<I', data[sec_offset+36:sec_offset+40])[0]

        section_infos.append({
            "name": name,
            "virtual_address": virtual_addr,
            "virtual_size": virtual_size,
            "raw_size": raw_size,
            "raw_pointer": raw_ptr,
            "characteristics": characteristics,
            "executable": bool(characteristics & 0x20000000),
            "writable": bool(characteristics & 0x80000000),
            "readable": bool(characteristics & 0x40000000)
        })

    def rva_to_offset(rva: int) -> int:
        for sec in section_infos:
            if sec["virtual_address"] <= rva < sec["virtual_address"] + sec["virtual_size"]:
                return rva - sec["virtual_address"] + sec["raw_pointer"]
        return -1

    # Parse imports
    imports = []
    if import_rva and import_size:
        import_offset = rva_to_offset(import_rva)
        if import_offset >= 0:
            ptr = import_offset
            while ptr + 20 <= len(data):
                # IMAGE_IMPORT_DESCRIPTOR
                original_first_thunk = struct.unpack('<I', data[ptr:ptr+4])[0]
                time_date_stamp = struct.unpack('<I', data[ptr+4:ptr+8])[0]
                forwarder_chain = struct.unpack('<I', data[ptr+8:ptr+12])[0]
                name_rva = struct.unpack('<I', data[ptr+12:ptr+16])[0]
                first_thunk = struct.unpack('<I', data[ptr+16:ptr+20])[0]

                if name_rva == 0 and first_thunk == 0:
                    break

                dll_name = ""
                if name_rva:
                    name_offset = rva_to_offset(name_rva)
                    if name_offset >= 0:
                        dll_name = data[name_offset:].split(b'\0')[0].decode('ascii', errors='ignore')

                # Parse thunks
                if first_thunk:
                    thunk_rva = first_thunk
                    thunk_offset = rva_to_offset(thunk_rva)
                    if thunk_offset >= 0:
                        thunk_ptr = thunk_offset
                        while True:
                            if is_64bit:
                                thunk_val = struct.unpack('<Q', data[thunk_ptr:thunk_ptr+8])[0]
                                thunk_ptr += 8
                            else:
                                thunk_val = struct.unpack('<I', data[thunk_ptr:thunk_ptr+4])[0]
                                thunk_ptr += 4

                            if thunk_val == 0:
                                break

                            if thunk_val & 0x8000000000000000 if is_64bit else thunk_val & 0x80000000:
                                # Import by ordinal
                                ordinal = thunk_val & 0xFFFF
                                imports.append(ImportEntry(
                                    dll=dll_name,
                                    function=f"Ordinal_{ordinal}",
                                    address=image_base + thunk_rva,
                                    ordinal=ordinal
                                ))
                            else:
                                # Import by name
                                hint_name_rva = thunk_val & 0x7FFFFFFF if is_64bit else thunk_val
                                hint_name_offset = rva_to_offset(hint_name_rva)
                                if hint_name_offset >= 0:
                                    hint = struct.unpack('<H', data[hint_name_offset:hint_name_offset+2])[0]
                                    func_name = data[hint_name_offset+2:].split(b'\0')[0].decode('ascii', errors='ignore')
                                    imports.append(ImportEntry(
                                        dll=dll_name,
                                        function=func_name,
                                        address=image_base + thunk_rva,
                                        ordinal=hint
                                    ))

                ptr += 20

    # Parse exports
    exports = []
    if export_rva and export_size:
        export_offset = rva_to_offset(export_rva)
        if export_offset >= 0:
            # IMAGE_EXPORT_DIRECTORY
            flags = struct.unpack('<I', data[export_offset:export_offset+4])[0]
            timestamp = struct.unpack('<I', data[export_offset+4:export_offset+8])[0]
            major = struct.unpack('<H', data[export_offset+8:export_offset+10])[0]
            minor = struct.unpack('<H', data[export_offset+10:export_offset+12])[0]
            name_rva = struct.unpack('<I', data[export_offset+12:export_offset+16])[0]
            base = struct.unpack('<I', data[export_offset+16:export_offset+20])[0]
            num_functions = struct.unpack('<I', data[export_offset+20:export_offset+24])[0]
            num_names = struct.unpack('<I', data[export_offset+24:export_offset+28])[0]
            addr_funcs_rva = struct.unpack('<I', data[export_offset+28:export_offset+32])[0]
            addr_names_rva = struct.unpack('<I', data[export_offset+32:export_offset+36])[0]
            addr_ordinals_rva = struct.unpack('<I', data[export_offset+36:export_offset+40])[0]

            dll_name = ""
            if name_rva:
                name_off = rva_to_offset(name_rva)
                if name_off >= 0:
                    dll_name = data[name_off:].split(b'\0')[0].decode('ascii', errors='ignore')

            # Read function addresses
            func_addrs = []
            for i in range(num_functions):
                addr = rva_to_offset(addr_funcs_rva + i * 4)
                if addr >= 0:
                    func_addrs.append(struct.unpack('<I', data[addr:addr+4])[0])

            # Read name pointers
            name_ptrs = []
            for i in range(num_names):
                addr = rva_to_offset(addr_names_rva + i * 4)
                if addr >= 0:
                    name_ptrs.append(struct.unpack('<I', data[addr:addr+4])[0])

            # Read ordinals
            ordinals = []
            for i in range(num_names):
                addr = rva_to_offset(addr_ordinals_rva + i * 2)
                if addr >= 0:
                    ordinals.append(struct.unpack('<H', data[addr:addr+2])[0])

            for i in range(num_names):
                name_rva = name_ptrs[i]
                name_off = rva_to_offset(name_rva)
                if name_off >= 0:
                    func_name = data[name_off:].split(b'\0')[0].decode('ascii', errors='ignore')
                    ordinal = ordinals[i]
                    func_rva = func_addrs[ordinal] if ordinal < len(func_addrs) else 0
                    exports.append(ExportEntry(
                        name=func_name,
                        address=image_base + func_rva,
                        ordinal=base + ordinal
                    ))

    # Hook candidates
    hook_candidates = {
        "version_dll": any(i.dll.lower() == "version.dll" for i in imports),
        "dinput8_dll": any(i.dll.lower() == "dinput8.dll" for i in imports),
        "dxgi_dll": any(i.dll.lower() == "dxgi.dll" for i in imports),
        "d3d11_dll": any(i.dll.lower() == "d3d11.dll" for i in imports),
        "ws2_32_dll": any(i.dll.lower() == "ws2_32.dll" for i in imports),
        "xinput_dll": any("xinput" in i.dll.lower() for i in imports),
        "steam_api_dll": any("steam" in i.dll.lower() for i in imports),
        "eos_dll": any("eos" in i.dll.lower() for i in imports),
    }

    # Interesting imports
    interesting_imports = [
        i for i in imports
        if any(kw in i.dll.lower() for kw in ["version", "dinput", "dxgi", "d3d11", "ws2_32", "xinput", "steam", "eos"])
           or any(kw in i.function.lower() for kw in ["hook", "create", "get", "set", "send", "recv", "connect", "input"])
    ]

    return {
        "file": str(exe_path),
        "machine": "x64" if is_64bit else "x86",
        "image_base": hex(image_base),
        "entry_point": hex(image_base + entry_point),
        "timestamp": timestamp,
        "sections": [asdict(s) for s in section_infos],
        "imports": [asdict(i) for i in imports],
        "exports": [asdict(e) for e in exports],
        "hook_candidates": hook_candidates,
        "interesting_imports": [asdict(i) for i in interesting_imports],
        "dlls": sorted(set(i.dll for i in imports))
    }


def main():
    if len(sys.argv) < 2:
        print("Usage: scan_pe.py <exe_path> [output.json]")
        sys.exit(1)

    exe_path = Path(sys.argv[1])
    output_file = sys.argv[2] if len(sys.argv) > 2 else "pe_scan.json"

    print(f"Parsing PE: {exe_path}")
    results = parse_pe(exe_path)

    with open(output_file, 'w') as f:
        json.dump(results, f, indent=2)

    print(f"\nResults saved to {output_file}")
    print(f"Image base: {results['image_base']}")
    print(f"Entry point: {results['entry_point']}")
    print(f"Sections: {len(results['sections'])}")
    print(f"Imports: {len(results['imports'])} from {len(results['dlls'])} DLLs")
    print(f"Exports: {len(results['exports'])}")
    print(f"\nHook candidates:")
    for k, v in results['hook_candidates'].items():
        print(f"  {k}: {v}")
    print(f"\nDLLs: {', '.join(results['dlls'])}")


if __name__ == "__main__":
    main()