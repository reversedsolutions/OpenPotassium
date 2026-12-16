#!/usr/bin/env python3
"""Regenerate the embedded Potassium driver blob in the injector.

The injector embeds two drivers:
  * g_EmbeddedIntelDriver      -- signed Intel iqvw64e.sys (BYOVD vehicle).
                                  NOT included in this repository: it is a
                                  proprietary third-party signed binary. The
                                  build embeds it only when the user supplies it
                                  via -DPOTASSIUM_IQVW64E_PATH=<path> (see
                                  src/injector/CMakeLists.txt).
  * g_EmbeddedPotassiumDriver  -- the \\Device\\$rdp kernel driver (B4), rebuilt
                                  from src/driver. This is the source-first
                                  blob managed by this script.

Usage:
  python tools/regen_embedded_potassium.py --check
  python tools/regen_embedded_potassium.py build/driver/Release/potassium_driver.sys
"""
import hashlib
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CPP = ROOT / "src" / "injector" / "src" / "embedded_drivers.cpp"
HPP = ROOT / "src" / "injector" / "src" / "injector_types.hpp"


def extract_array(text: str, name: str) -> tuple[bytes, re.Match]:
    m = re.search(
        r"uint8_t " + name + r"\[(\d+)\] = \{(.*?)\};", text, re.S)
    if not m:
        raise SystemExit(f"array {name} not found")
    data = bytes(int(x, 16) for x in re.findall(r"0x([0-9A-Fa-f]{2})", m.group(2)))
    assert len(data) == int(m.group(1)), (name, len(data), m.group(1))
    return data, m


def format_array(data: bytes) -> str:
    lines = []
    for i in range(0, len(data), 16):
        chunk = data[i:i + 16]
        lines.append("    " + ", ".join(f"0x{b:02X}" for b in chunk)
                     + ("," if i + 16 < len(data) else ""))
    return "\n".join(lines)


def main() -> int:
    text = CPP.read_text(encoding="utf-8")
    potas, _ = extract_array(text, "g_EmbeddedPotassiumDriver")
    print(f"Potassium blob:  {len(potas)} B  sha256={hashlib.sha256(potas).hexdigest()}")
    print("Intel blob:      supplied externally via -DPOTASSIUM_IQVW64E_PATH=<path> (not redistributed)")

    if len(sys.argv) == 2 and sys.argv[1] == "--check":
        return 0
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)

    sys_path = Path(sys.argv[1])
    new = sys_path.read_bytes()
    if new[:2] != b"MZ":
        raise SystemExit(f"{sys_path} is not a PE image")
    new_sha = hashlib.sha256(new).hexdigest()
    print(f"New driver:      {len(new)} B  sha256={new_sha}  ({sys_path})")

    old_sha = hashlib.sha256(potas).hexdigest()
    cpp_repl = (
        f"// @0x14004f1e0: {len(new)} bytes (SHA-256: {new_sha})\n"
        f"// OpenPotassium: rebuilt from src/driver (BSOD fixes applied); "
        f"original blob was {len(potas)} B sha256={old_sha}.\n"
        f"// Regenerate with: python tools/regen_embedded_potassium.py <potassium_driver.sys>\n"
        f"uint8_t g_EmbeddedPotassiumDriver[{len(new)}] = {{\n"
        f"{format_array(new)}\n}};")
    text_new, count = re.subn(
        r"// @0x14004f1e0: \d+ bytes \(SHA-256: [0-9a-f]+\)\n"
        r"(//[^\n]*\n)*"
        r"uint8_t g_EmbeddedPotassiumDriver\[\d+\] = \{.*?\};",
        lambda m: cpp_repl,
        text, flags=re.S)
    if count != 1:
        raise SystemExit("embedded_drivers.cpp pattern did not match")
    CPP.write_text(text_new, encoding="utf-8")

    hpp = HPP.read_text(encoding="utf-8")
    hpp_repl = (
        f"// Embedded custom `\\Device\\$rdp` driver ({len(new):,} B, SHA-256: {new_sha[:8]}...)\n"
        f"// Rebuilt from src/driver - see tools/regen_embedded_potassium.py.\n"
        f"extern uint8_t g_EmbeddedPotassiumDriver[{len(new)}];")
    hpp_new, hpp_count = re.subn(
        r"// (@0x14004f1e0\.\.0x1400520f7: )?Embedded custom `\\Device\\\$rdp` driver "
        r"\(\d[\d,]* B, SHA-256: [0-9a-f.]+\)\n"
        r"(//[^\n]*\n)*"
        r"extern uint8_t g_EmbeddedPotassiumDriver\[\d+\];",
        lambda m: hpp_repl,
        hpp)
    if hpp_count != 1:
        raise SystemExit("injector_types.hpp pattern did not match; fix manually")
    HPP.write_text(hpp_new, encoding="utf-8")
    print("embedded_drivers.cpp + injector_types.hpp updated")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
