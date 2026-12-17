"""Check the 36-row Aether HUD edit and nested scroll restart logs."""
import argparse
from pathlib import Path
import re


def inspect(lines, restart):
    if not lines or "title MCM prototype pid=" not in lines[0] or "detaching callbacks=" not in lines[-1]:
        raise ValueError("Expected a complete process log")
    events = [s.split(" MCM ", 1)[1].strip() for s in lines[1:] if " MCM " in s]
    if any(re.search(r"unavailable|failure|failed|disabled|save-error|skipped|ok=0|restored=0", e) for e in events):
        raise ValueError("Editor or restoration failure")

    first = events.index("registered id=example.aether fields=36") + 1
    saved = [1, 7, 0] * 11 + ([0, 8, 2] if restart else [1, 7, 0])
    if events[first:first+36] != [f"value row={row} index={value}" for row, value in enumerate(saved)]:
        raise ValueError("Unexpected values in Aether HUD")

    def require(message):
        if message not in events:
            raise ValueError(f"Missing {message}")

    count = 20 if restart else 5
    require(f"open count={count} focus=0")
    require("page id=example.aether header=1 banner=0")
    require("settings open ok=1 fields=36")
    require("settings back restored=1")
    require("scroll restored=1")
    require("back count=8 focus=7")
    require(f"return row={15 if restart else 0} selected=1")
    layouts = [e.split(" original=")[0] for e in events if e.startswith("scroll rows=")]
    right = "scroll rows=36 capacity=12 side=right"
    expected = ["scroll rows=20 capacity=14 side=left", right] if restart else [right, right]
    if layouts != expected or events.count("scroll restored=1") != len(expected):
        raise ValueError("Incorrect list layout, scrollbar side, or restoration")
    if not any(re.fullmatch(r"scroll index=35 offset=12\d\d\.\d max=1248\.0 visible=1", e) for e in events):
        raise ValueError("Final setting did not scroll into view")
    changes = [e for e in events if e.startswith(("commit ", "cancel "))]
    if restart:
        if any(e.startswith("commit ") for e in changes):
            raise ValueError("Unexpected edit on restart")
    else:
        require("page id=example.atlas header=1 banner=1")
        require("settings open ok=1 fields=2")
        require("focus row=12")
        require("focus row=13")
        if changes != ["cancel row=35 index=1", "commit row=35 index=2",
                       "cancel row=34 index=6", "commit row=34 index=8",
                       "cancel row=33 index=0", "commit row=33 index=0",
                       "cancel row=13 index=6"]:
            raise ValueError("Wrong field, draft, or saved value")
        start = next(i for i, s in enumerate(lines) if "MCM back count=" in s)
        if not any("OnOptionListPressedItem" in s and " index=0 " in s and " right=15 " in s
                   for s in lines[start+1:]):
            raise ValueError("Missing stock Camera slider")
    return lines[0].split("pid=")[1]


def verify(edit, restart):
    if inspect(edit, False) == inspect(restart, True):
        raise ValueError("Expected distinct processes")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("edit", type=Path)
    parser.add_argument("restart", type=Path)
    args = parser.parse_args()
    verify(*(p.read_text(encoding="utf-8").splitlines() for p in (args.edit, args.restart)))
    print("PASS: 36 settings, independent scrollbars, saved values, focus, and stock Camera")
