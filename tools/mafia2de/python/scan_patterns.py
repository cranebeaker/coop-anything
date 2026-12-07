#!/usr/bin/env python3
"""
Byte Pattern Scanner for Mafia II DE
Tests MafiaMP 394 byte patterns against Mafia II DE executable.
"""

import sys
import re
import json
import mmap
from pathlib import Path
from typing import List, Dict, Any, Tuple
from dataclasses import dataclass, asdict


@dataclass
class Pattern:
    name: str
    pattern: str  # IDA-style: "48 8B 05 ? ? ? ? 48 85 C0"
    description: str = ""


@dataclass
class Match:
    pattern_name: str
    offset: int
    virtual_address: int
    bytes_matched: str


def parse_ida_pattern(pattern: str) -> Tuple[bytes, bytes]:
    """
    Convert IDA-style pattern to regex bytes.
    "48 8B 05 ? ? ? ?" -> (b'\\x48\\x8B\\x05', b'\\x00\\x00\\x00\\x00')
    Returns (fixed_bytes, mask) where mask 0=wildcard, 1=fixed
    """
    parts = pattern.split()
    fixed = bytearray()
    mask = bytearray()

    for part in parts:
        if part == '?' or part == '??':
            fixed.append(0)
            mask.append(0)
        else:
            try:
                fixed.append(int(part, 16))
                mask.append(1)
            except ValueError:
                fixed.append(0)
                mask.append(0)

    return bytes(fixed), bytes(mask)


def find_pattern(data: bytes, fixed: bytes, mask: bytes, base_addr: int) -> List[int]:
    """Find all matches of pattern in data."""
    matches = []
    pattern_len = len(fixed)

    for i in range(len(data) - pattern_len + 1):
        match = True
        for j in range(pattern_len):
            if mask[j] and data[i + j] != fixed[j]:
                match = False
                break
        if match:
            matches.append(base_addr + i)

    return matches


def load_mafia_patterns(pattern_file: Path) -> List[Pattern]:
    """Load patterns from MafiaMP source or JSON file."""
    patterns = []

    if pattern_file.suffix == '.json':
        with open(pattern_file) as f:
            data = json.load(f)
            for item in data:
                patterns.append(Pattern(**item))
    else:
        # Try to parse from C++ source files (hook::get_opcode_address calls)
        # This is a placeholder - patterns would be extracted from MafiaMP repo
        pass

    return patterns


def scan_executable(exe_path: Path, patterns: List[Pattern]) -> Dict[str, Any]:
    """Scan executable for all patterns."""
    print(f"Loading {exe_path}...")
    with open(exe_path, 'rb') as f:
        with mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as mm:
            data = mm.read()

    # Get image base from PE header
    pe_offset = struct.unpack('<I', data[0x3C:0x40])[0]
    image_base = struct.unpack('<Q', data[pe_offset + 0x30:pe_offset + 0x38])[0]

    results = {
        "exe": str(exe_path),
        "image_base": hex(image_base),
        "file_size": len(data),
        "patterns_tested": len(patterns),
        "matches": [],
        "summary": {
            "total_matches": 0,
            "unique_matches": 0,
            "patterns_with_matches": 0,
            "patterns_no_matches": 0,
            "patterns_multiple_matches": 0
        }
    }

    all_matches = set()

    for pattern in patterns:
        fixed, mask = parse_ida_pattern(pattern.pattern)
        matches = find_pattern(data, fixed, mask, image_base)

        pattern_result = {
            "name": pattern.name,
            "pattern": pattern.pattern,
            "description": pattern.description,
            "match_count": len(matches),
            "matches": [hex(m) for m in matches]
        }

        results["matches"].append(pattern_result)
        results["summary"]["total_matches"] += len(matches)

        if len(matches) == 0:
            results["summary"]["patterns_no_matches"] += 1
        elif len(matches) == 1:
            results["summary"]["patterns_with_matches"] += 1
            all_matches.add(matches[0])
        else:
            results["summary"]["patterns_multiple_matches"] += 1
            for m in matches:
                all_matches.add(m)

    results["summary"]["unique_matches"] = len(all_matches)

    return results


def extract_patterns_from_mafia_mp(repo_path: Path) -> List[Pattern]:
    """Extract byte patterns from MafiaMP C++ source files."""
    patterns = []
    pattern_re = re.compile(r'get_opcode_address\s*\(\s*["\']([^"\']+)["\']')

    for cpp_file in repo_path.rglob("*.cpp"):
        try:
            content = cpp_file.read_text(encoding='utf-8', errors='ignore')
            for match in pattern_re.finditer(content):
                pattern_str = match.group(1)
                # Clean up pattern
                pattern_str = pattern_str.strip()
                if pattern_str:
                    patterns.append(Pattern(
                        name=cpp_file.stem + "_" + str(len(patterns)),
                        pattern=pattern_str,
                        description=f"From {cpp_file.relative_to(repo_path)}"
                    ))
        except Exception:
            pass

    # Deduplicate
    seen = set()
    unique = []
    for p in patterns:
        if p.pattern not in seen:
            seen.add(p.pattern)
            unique.append(p)

    return unique


import struct


def main():
    if len(sys.argv) < 3:
        print("Usage: scan_patterns.py <exe_path> <patterns.json|mafia_mp_repo> [output.json]")
        sys.exit(1)

    exe_path = Path(sys.argv[1])
    pattern_source = Path(sys.argv[2])
    output_file = sys.argv[3] if len(sys.argv) > 3 else "pattern_scan.json"

    # Load patterns
    if pattern_source.suffix == '.json':
        with open(pattern_source) as f:
            patterns_data = json.load(f)
        patterns = [Pattern(**p) for p in patterns_data]
    elif pattern_source.is_dir():
        print(f"Extracting patterns from MafiaMP repo: {pattern_source}")
        patterns = extract_patterns_from_mafia_mp(pattern_source)
        print(f"Extracted {len(patterns)} unique patterns")
        # Save extracted patterns for reuse
        with open("extracted_patterns.json", 'w') as f:
            json.dump([asdict(p) for p in patterns], f, indent=2)
    else:
        print(f"Unknown pattern source: {pattern_source}")
        sys.exit(1)

    print(f"Loaded {len(patterns)} patterns")

    # Scan
    results = scan_executable(exe_path, patterns)

    # Save results
    with open(output_file, 'w') as f:
        json.dump(results, f, indent=2)

    # Print summary
    s = results["summary"]
    print(f"\nScan complete:")
    print(f"  Patterns tested: {results['patterns_tested']}")
    print(f"  Total matches: {s['total_matches']}")
    print(f"  Unique matches: {s['unique_matches']}")
    print(f"  Patterns with 1 match: {s['patterns_with_matches']}")
    print(f"  Patterns with multiple matches: {s['patterns_multiple_matches']}")
    print(f"  Patterns with no matches: {s['patterns_no_matches']}")
    print(f"\nResults saved to {output_file}")


if __name__ == "__main__":
    main()