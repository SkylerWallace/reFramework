"""Read a local Rebirth executable as data and report Settings metadata.

This offline probe recognizes the observed x64 Unreal 4.26 code-generation
layout. It never loads the game, publishes addresses, or authorizes hooks.
"""

import argparse
from dataclasses import dataclass
import hashlib
import json
from pathlib import Path
import re
import struct


class Inconclusive(ValueError):
    """The observed metadata is insufficient or ambiguous."""


@dataclass(frozen=True)
class Section:
    start: int
    data: bytes

    def contains(self, address: int, size: int = 1) -> bool:
        return self.start <= address and address + size <= self.start + len(self.data)

    def offset(self, address: int, size: int) -> int:
        if not self.contains(address, size):
            raise Inconclusive("Metadata reference outside its expected section")
        return address - self.start

    def string(self, address: int) -> str:
        pos = self.offset(address, 1)
        end = self.data.find(b"\0", pos, pos + 256)
        if end < 0:
            raise Inconclusive("Unterminated metadata name")
        return self.data[pos:end].decode("ascii")

    def references(self, address: int):
        pointer = struct.pack("<Q", address)
        pos = self.data.find(pointer)
        while pos >= 0:
            if pos % 8 == 0:
                yield pos
            pos = self.data.find(pointer, pos + 1)


def read_sections(image: bytes) -> dict[str, Section]:
    """Only file-backed sections of a PE32+ AMD64 image are relevant."""
    if image[:2] != b"MZ":
        raise Inconclusive("Expected a Windows executable")
    pe, = struct.unpack_from("<I", image, 60)
    signature, machine, count = struct.unpack_from("<4sHH", image, pe)
    optional_size, _, magic = struct.unpack_from("<HHH", image, pe + 20)
    if (signature, machine, magic) != (b"PE\0\0", 0x8664, 0x20B) or optional_size < 32:
        raise Inconclusive("Expected a 64-bit x86 PE image")
    base, = struct.unpack_from("<Q", image, pe + 24 + 24)
    table = pe + 24 + optional_size
    sections = {}
    required = {".text", ".rdata", ".data"}
    for index in range(count):
        row = table + 40 * index
        name, virtual_size, rva, size, start = struct.unpack_from("<8sIIII", image, row)
        name = name.rstrip(b"\0").decode("ascii")
        if name not in required:
            continue
        if name in sections or not min(virtual_size, size) or start + size > len(image):
            raise Inconclusive(f"Invalid or duplicate {name} section")
        sections[name] = Section(base + rva, image[start:start + min(size, virtual_size)])
    if missing := required.difference(sections):
        raise Inconclusive(f"Missing sections: {sorted(missing)}")
    return sections


# UE4CodeGen_Private property kinds from UObjectGlobals.h. These are serialized
# metadata contracts to check, never offsets into a live widget or game image.
INT, OBJECT = 0x03, 0x12
INDEX = (4, (("CellIndex", INT, 0),))
SETUP = (16, (("ItemWidget", OBJECT, 0), ("CellIndex", INT, 8)))
EXPECTED = {
    f"On{group}List{event}": shape
    for group in ("Category", "Option")
    for event, shape in (("SetupItem", SETUP), ("PressedItem", INDEX),
                         ("SelectedIndexChanged", INDEX))
}


def read_shape(constants: Section, parameters: int, count: int, size: int):
    if count not in (1, 2):
        raise Inconclusive(f"Unexpected parameter count {count}")
    array = constants.offset(parameters, count * 8)
    fields = []
    for i in range(count):
        address, = struct.unpack_from("<Q", constants.data, array + i * 8)
        pos = constants.offset(address, 40)
        # FPropertyParamsBaseWithOffset, without WITH_METADATA.
        name, _, flags, kind, _, dimension, offset = struct.unpack_from(
            "<QQQIIII", constants.data, pos
        )
        # CPF_Parm must be set, CPF_OutParm and CPF_ReturnParm must be clear.
        if dimension != 1 or (flags & 0x580) != 0x80:
            raise Inconclusive("Expected a scalar input parameter")
        fields.append((constants.string(name), kind, offset))
    return size, tuple(fields)


def settings_callbacks(sections: dict[str, Section]) -> int:
    constants = sections[".rdata"]
    records = sections[".data"]
    code = sections[".text"]
    owners = {}
    for name in EXPECTED:
        qualified = f"&UEndMainOptionsMenu::{name}\0".encode("utf-16-le")
        if qualified not in constants.data:
            raise Inconclusive(f"Missing qualified Settings delegate name for {name}")
        for match in re.finditer(name.encode("ascii") + b"\0", constants.data):
            for ref in records.references(constants.start + match.start()):
                # FFunctionParams starts two pointers before NameUTF8.
                pos = ref - 16
                if pos < 0 or pos + 72 > len(records.data):
                    continue
                outer, parent, _, _, _, size, parameters, count, _, flags = (
                    struct.unpack_from("<7Q3I", records.data, pos)
                )
                if parent or not code.contains(outer) or not flags & 0x400:  # FUNC_Native
                    continue
                group = owners.setdefault(outer, {})
                group.setdefault(name, []).append((parameters, count, size))

    # Battle Settings shares the three category names. Never combine two owners.
    candidates = [group for group in owners.values() if group.keys() == EXPECTED.keys()]
    if len(candidates) != 1:
        raise Inconclusive(f"Expected one complete callback owner, found {len(candidates)}")
    for name, expected in EXPECTED.items():
        declarations = candidates[0][name]
        if len(declarations) != 1 or read_shape(constants, *declarations[0]) != expected:
            raise Inconclusive(f"Duplicate or incompatible callback: {name}")
    return len(owners)


def category_ids(sections: dict[str, Section]) -> dict[str, int]:
    """Read the counted FEnumParams array, independent of order and category count."""
    constants = sections[".rdata"]
    records = sections[".data"]
    candidates = []
    for match in re.finditer(rb"EMenuItemCategory\x00", constants.data):
        address = constants.start + match.start()
        for pos in records.references(address):
            # NameUTF8 and CppTypeUTF8 both refer to this enum's name.
            if pos < 16 or pos + 28 > len(records.data):
                continue
            outer, _, _, cpp_type, pairs, count = struct.unpack_from(
                "<5Qi", records.data, pos - 16
            )
            if cpp_type == address and sections[".text"].contains(outer):
                candidates.append((pairs, count))
    if len(candidates) != 1:
        raise Inconclusive(f"Expected one category enum, found {len(candidates)}")

    pairs, count = candidates[0]
    if not 0 < count <= 256:
        raise Inconclusive("Invalid category count for byte-sized IDs")
    start = constants.offset(pairs, 16 * count)
    categories = {}
    for index in range(count):
        address, value = struct.unpack_from("<Qq", constants.data, start + 16 * index)
        name = re.fullmatch(r"EMenuItemCategory::(\w+)", constants.string(address))
        if not name or not 0 <= value <= 255:
            raise Inconclusive("Invalid category entry")
        if name[1] in categories or value in categories.values():
            raise Inconclusive(f"Ambiguous category: {name[1]} ({value})")
        categories[name[1]] = value
    return dict(sorted(categories.items(), key=lambda item: item[1]))


def probe(path: Path) -> dict:
    image = path.read_bytes()
    sections = read_sections(image)
    return {
        "sha256": hashlib.sha256(image).hexdigest(),
        "category_ids": category_ids(sections),
        "owners_sharing_any_callback": settings_callbacks(sections),
        "widget_name_literals": {
            name: name.encode("ascii") + b"\0" in sections[".rdata"].data
            for name in ("LeftMenu_ScrollBox", "SettingList")
        },
        "matching_groups": 1,
        "checked_callbacks": list(EXPECTED),
        "scope": "Offline metadata only. Live owner, list, and dispatch unverified.",
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executables", type=Path, nargs="+")
    failed = False
    reports = []
    for path in parser.parse_args().executables:
        try:
            reports.append(probe(path))
        except (OSError, ValueError, struct.error) as error:
            reports.append({"file": path.name, "inconclusive": str(error)})
            failed = True
    print(json.dumps(reports, indent=2))
    return int(failed)


if __name__ == "__main__":
    raise SystemExit(main())
