"""Validate a clean Sample Mod edit run followed by a separate process restart."""

import argparse
from pathlib import Path
import re

DEFAULTS = (1, 5, 0)
SAVED = (0, 6, 1)


def inspect(lines, expected, editing):
    rows = [s.strip() for s in lines]
    if not rows or "title MCM prototype pid=" not in rows[0] or "detaching callbacks=" not in rows[-1]:
        raise ValueError("Missing process start or exit")
    if any(re.search(r"frame=|unavailable|failure|failed|save-error|disabled|OnLeftMenuPressedItem", s)
           for s in rows):
        raise ValueError("Failed or non-title callback")
    messages = [s.split(" MCM ", 1)[1] for s in rows[1:] if " MCM " in s]
    if messages.count("editor registered") != 1 or messages.count("append stock=7 count=8") != 1:
        raise ValueError("Expected one title menu and editor registration")
    values = [f"value row={i} index={n}" for i, n in enumerate(expected)]
    if [s for s in messages if s.startswith("value ")] != values:
        raise ValueError("Unexpected persisted values")
    transitions = ["open count=1 focus=0", "settings open ok=1 fields=3",
                   "settings back restored=1", "back count=8 focus=7"]
    if [s for s in messages if s.startswith(("open ", "settings ", "back "))] != transitions:
        raise ValueError("Incomplete page or focus restoration")
    edits = [s for s in messages if s.startswith(("edit ", "cancel ", "commit "))]
    want = []
    if editing:
        for i, (old, new) in enumerate(zip(DEFAULTS, SAVED)):
            for action in ("cancel", "commit"):
                want.extend((f"edit row={i} index={old} ok=1", f"{action} row={i} index={new}"))
        stock = next(i for i, s in enumerate(rows) if "MCM back count=" in s)
        if not any("OnOptionListPressedItem" in s and " index=0 " in s and " right=15 " in s
                   for s in rows[stock+1:]):
            raise ValueError("Missing Camera slider")
    if edits != want:
        raise ValueError("Wrong edit order, draft, or saved value")
    return rows[0].split("pid=")[1]


def verify(first, restart):
    if inspect(first, DEFAULTS, True) == inspect(restart, SAVED, False):
        raise ValueError("Expected two different processes")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("edit", type=Path)
    parser.add_argument("restart", type=Path)
    args = parser.parse_args()
    verify(*(path.read_text(encoding="utf-8").splitlines() for path in (args.edit, args.restart)))
    print("PASS: toggle, slider, dropdown, cancel, commit, Camera, and restart")
