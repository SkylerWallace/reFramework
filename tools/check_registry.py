"""Validate the title Options registry edit and restart procedure in Registry.md."""
import argparse
from pathlib import Path
import re

MODS = ("example.atlas", "example.echo", "sample", "example.wardrobe")
SIZES = (2, 1, 3, 2)
EDITS = [
    "cancel row=0 index=0", "commit row=0 index=0", "commit row=1 index=7",
    "commit row=0 index=1", "cancel row=0 index=0", "commit row=1 index=1",
]


def inspect(lines, editing):
    if not lines or "title MCM prototype pid=" not in lines[0] or "detaching callbacks=" not in lines[-1]:
        raise ValueError("Expected process start and exit")
    if any(re.search(r"frame=|unavailable|failure|failed|save-error|disabled|skipped|OnLeftMenuPressedItem", line)
           for line in lines):
        raise ValueError("Bad callback, skipped mod, or failed edit")
    events = [s.split(" MCM ", 1)[1].strip() for s in lines[1:] if " MCM " in s]
    if events.count("registry count=4") != 1 or events.count("append stock=7 count=8") != 1:
        raise ValueError("Missing or duplicate registry")
    slots = [int(e.split("slot=")[-1]) for e in events if e.startswith("icon ")]
    if [7, 8, 6, 13] not in [slots[i:i+4] for i in range(len(slots))]:
        raise ValueError("Expected camera, music, fallback gear, and outfit icons")
    registration = [f"registered id={name} fields={size}" for name, size in zip(MODS, SIZES)]
    if [e for e in events if e.startswith("registered ")] != registration:
        raise ValueError("Unexpected registration order or field count")
    values = [int(e.split("index=")[1]) for e in events if e.startswith("value ")]
    expected = [1, 6, 0] if editing else [0, 7, 1]
    if len(values) != 8 or values[:3] != expected or values[6:] != [1, int(not editing)]:
        raise ValueError("Wrong persisted values")
    wanted = ["open count=4 focus=0"]
    for row, (name, size) in enumerate(zip(MODS, SIZES)):
        wanted += [f"page id={name} header=1 banner={int(row == 0)}", f"settings open ok=1 fields={size}"]
        if editing:
            wanted.extend((EDITS[:3], EDITS[3:4], [], EDITS[4:])[row])
        wanted += ["settings back restored=1", f"return row={row} selected=1"]
    wanted.append("back count=8 focus=7")
    if [e for e in events if e.startswith(("open ", "page ", "settings ", "return ", "back ", "cancel ", "commit "))] != wanted:
        raise ValueError("Wrong page, header, edit, or return focus")
    if editing:
        start = next(i for i, line in enumerate(lines) if "MCM back count=" in line)
        if not any("OnOptionListPressedItem" in s and " index=0 " in s and " right=15 " in s
                   for s in lines[start+1:]):
            raise ValueError("Missing stock Camera slider")
    return lines[0].split("pid=")[1], values[3:6]


def verify(first, restart):
    pid, sample = inspect(first, True)
    other, restored = inspect(restart, False)
    if pid == other or sample != restored:
        raise ValueError("Expected a new process with unchanged Sample Mod values")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("edit", type=Path)
    parser.add_argument("restart", type=Path)
    args = parser.parse_args()
    verify(*(path.read_text(encoding="utf-8").splitlines() for path in (args.edit, args.restart)))
    print("PASS: four mods, icons, headers, saves, focus, Camera, and restart")
