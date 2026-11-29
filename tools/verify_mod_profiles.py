"""Verify every native ABI/profile anchor against locally owned DOOM binaries."""

import argparse
import hashlib
import json
import re
import struct
from pathlib import Path
from verify_game_build import PEImage

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("game_directory", type=Path)
args = parser.parse_args()
source = (root / "src/mod/builds.hpp").read_text()
pattern = r'\{L"([^"]+)",\s*"([^"]+)",\s*"([0-9a-f]{64})",(.*?)\},?(?=\s*(?:\{L|\};))'
# Read the checked-in profiles directly so validation does not maintain a second
# address list that could drift from the DLL's actual build definitions.
reports = []
for match in re.finditer(pattern, source, re.S):
    filename, renderer, expected_hash, fields = match.groups()
    values = [int(number, 16) for number in re.findall(r"0x[0-9a-f]+", fields)]
    if len(values) != 19:
        raise SystemExit(f"Unexpected profile field count for {filename}: {len(values)}")
    cvar, register, ctor, startup, game, send, activate, printer, console_event, *remaining = values
    messages, (gold, policy, execute, false, true) = remaining[:5], remaining[5:]
    data = (args.game_directory / filename).read_bytes()
    pe = PEImage(data)
    if hashlib.sha256(data).hexdigest() != expected_hash:
        raise SystemExit(f"Unsupported {filename} hash")
    checks = {
        "cvar_constructor": pe.at_rva(cvar, 5) == bytes.fromhex("48 89 5c 24 08"),
        "command_registration": pe.at_rva(register, 5) == bytes.fromhex("48 89 5c 24 08"),
        "command_definition": pe.at_rva(ctor, 5) == bytes.fromhex("48 8b 44 24 28"),
        "static_registration_hook": pe.at_rva(startup, 4) == bytes.fromhex("48 83 ec 38"),
        "console_event": pe.at_rva(console_event, 17)
        == bytes.fromhex("48 89 5c 24 08 57 48 83 ec 20 32 c0 48 8b fa 83 3a"),
        "console_callback": pe.at_rva(activate, 7) == bytes.fromhex("48 83 ec 48 83 39 02"),
        "gold_gate": pe.at_rva(gold - 6, 14) == bytes.fromhex("84 db 74 39 84 c0 75 35 41 8b d7 48 8b ce"),
        "pulse_execute": struct.unpack("<Q", pe.at_rva(policy - 0x28, 8))[0] == pe.base + execute,
        "pulse_policy": struct.unpack("<Q", pe.at_rva(policy, 8))[0] == pe.base + false,
        "false_method": pe.at_rva(false, 3) == bytes.fromhex("32 c0 c3"),
        "true_method": pe.at_rva(true, 3) == bytes.fromhex("b0 01 c3"),
    }

    def executable(rva):
        return any(
            start <= rva < start + size and flags & 0x20000000 for _, start, size, _, _, flags in pe.sections
        )

    checks["native_entrypoints"] = executable(send) and executable(printer)
    checks["five_message_vtables"] = all(
        executable(struct.unpack("<Q", pe.at_rva(vtable + 0x10, 8))[0] - pe.base) for vtable in messages
    )
    reports.append({"executable": filename, "renderer": renderer, "checks": checks})
    if not all(checks.values()):
        print(json.dumps(reports, indent=2))
        raise SystemExit(f"Native profile verification failed: {filename}")
if len(reports) != 2:
    raise SystemExit("Expected exactly two executable profiles")
print(json.dumps(reports, indent=2))
