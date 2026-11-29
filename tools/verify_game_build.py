"""Read-only PE/build checks for the current Gold-rating experiment. Python 3.10+."""

from __future__ import annotations

import argparse
import hashlib
import json
import struct
from pathlib import Path


class PEImage:
    def __init__(self, data: bytes):
        self.data = data
        if data[:2] != b"MZ" or len(data) < 0x40:
            raise ValueError("Not a DOS/PE executable")
        header = self.u32(0x3C)
        if data[header : header + 4] != b"PE\0\0":
            raise ValueError("Invalid PE signature")
        machine, count = struct.unpack_from("<HH", data, header + 4)
        optional_size = struct.unpack_from("<H", data, header + 20)[0]
        optional = header + 24
        if machine != 0x8664 or struct.unpack_from("<H", data, optional)[0] != 0x20B:
            raise ValueError("Expected a 64-bit AMD64 PE image")
        self.base = struct.unpack_from("<Q", data, optional + 24)[0]
        self.sections = []
        for i in range(count):
            pos = optional + optional_size + i * 40
            name, virtual_size, rva, raw_size, offset = struct.unpack_from("<8sIIII", data, pos)
            flags = self.u32(pos + 36)
            if offset + raw_size > len(data):
                raise ValueError("Section extends beyond the executable")
            self.sections.append((name.rstrip(b"\0").decode(), rva, virtual_size, offset, raw_size, flags))

    def u32(self, offset: int) -> int:
        return struct.unpack_from("<I", self.data, offset)[0]

    def rva_for_offset(self, offset: int) -> int:
        for _, rva, _, raw, size, _ in self.sections:
            if raw <= offset < raw + size:
                return rva + offset - raw
        raise ValueError("File offset is outside mapped sections")

    def at_rva(self, rva: int, size: int) -> bytes:
        for _, start, _, raw, raw_size, _ in self.sections:
            if start <= rva and rva + size <= start + raw_size:
                offset = raw + rva - start
                return self.data[offset : offset + size]
        raise ValueError("RVA does not have the requested file-backed bytes")


def inspect(path: Path) -> dict:
    data = path.read_bytes()
    pe = PEImage(data)
    # The entire immediate neighborhood, including the private-match branch.
    signature = bytes.fromhex("84 db 74 39 84 c0 75 35 41 8b d7 48 8b ce")
    gates = []
    for _, start, _, raw, size, flags in pe.sections:
        if not flags & 0x20000000:
            continue
        offset = raw
        while (offset := data.find(signature, offset, raw + size)) != -1:
            gates.append(start + offset - raw + 6)
            offset += 1
    stats = {}
    for name in (
        "STAT_EQUIPMENT_THREAT_PULSE_DETECTED",
        "STAT_MP_PHOENIX_GOLD_RATINGS",
        "STAT_WEAPON_GRENADE_LAUNCHER_KILLS",
        "STAT_MP_DEMON_HARVESTER_KILLS",
        "STAT_EQUIPMENT_SLICER_MINE_KILLS",
        "STAT_WEAPON_SALVO_CANNON_KILLS",
        "STAT_WEAPON_PISTOL_KILLS",
    ):
        marker = name.encode() + b"\0"
        strings = []
        offset = 0
        while (offset := data.find(marker, offset)) != -1:
            strings.append(pe.base + pe.rva_for_offset(offset))
            offset += 1
        ids = set()
        for address in strings:
            pointer = struct.pack("<Q", address)
            offset = 0
            while (offset := data.find(pointer, offset)) != -1:
                if offset % 8 == 0 and offset + 16 <= len(data):
                    value = struct.unpack_from("<Q", data, offset + 8)[0]
                    if 0 < value < 0x10000:
                        ids.add(value)
                offset += 1
        stats[name] = [hex(value) for value in sorted(ids)]
    report = {
        "executable": path.name,
        "sha256": hashlib.sha256(data).hexdigest(),
        "image_base": hex(pe.base),
        "gold_gate_candidates_rva": [hex(value) for value in gates],
        "stat_enum_candidates": stats,
        "status": "Static validation only; live gameplay results are documented separately",
    }
    if report["sha256"] == "1bddecaa4e86850412f96e3117978bce1ec7bb701ae1b5a33120c21e4421e51e":
        expected = {
            "execute_pointer": (0x222E5E8, struct.pack("<Q", pe.base + 0xB33250)),
            "local_policy_pointer": (0x222E610, struct.pack("<Q", pe.base + 0x722ED0)),
            "constant_false": (0x722ED0, bytes.fromhex("32 c0 c3")),
            "constant_true": (0x7CA090, bytes.fromhex("b0 01 c3")),
        }
        report["threat_pulse_layout_checks"] = {
            name: pe.at_rva(rva, len(blob)) == blob for name, (rva, blob) in expected.items()
        }
    return report


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    parser.add_argument("--expect-gate", type=lambda value: int(value, 0))
    args = parser.parse_args()
    report = inspect(args.executable)
    print(json.dumps(report, indent=2))
    if args.expect_gate is not None:
        if report["gold_gate_candidates_rva"] != [hex(args.expect_gate)]:
            raise SystemExit("FAIL: Gold gate signature was absent, ambiguous, or at a different RVA")
        expected = {
            "STAT_EQUIPMENT_THREAT_PULSE_DETECTED": ["0x42a"],
            "STAT_MP_PHOENIX_GOLD_RATINGS": ["0x458"],
            "STAT_WEAPON_GRENADE_LAUNCHER_KILLS": ["0x44c"],
            "STAT_MP_DEMON_HARVESTER_KILLS": ["0x1cf"],
            "STAT_EQUIPMENT_SLICER_MINE_KILLS": ["0x12c"],
            "STAT_WEAPON_SALVO_CANNON_KILLS": ["0x3f3"],
            "STAT_WEAPON_PISTOL_KILLS": ["0xc8"],
        }
        if report["stat_enum_candidates"] != expected:
            raise SystemExit("FAIL: Target stat enum mapping differs")
        if not all(report.get("threat_pulse_layout_checks", {}).values()):
            raise SystemExit("FAIL: Threat Pulse local-dispatch layout differs")


if __name__ == "__main__":
    main()
