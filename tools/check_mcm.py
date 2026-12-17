"""Check a completed title → MCM → Camera → title → MCM smoke run."""

import argparse
from pathlib import Path
import re

if __package__:
    from .check_trace import check
else:
    from check_trace import check


def verify(lines):
    # Run the existing callback/return and thread checks without relaxing
    # what the diagnostic-only checker accepts.
    trace = []
    stock = None
    sessions = []
    page = False
    row_seen = None
    camera = False
    slider = False
    for number, raw in enumerate(lines, 1):
        line = raw.strip()
        if number == 1:
            if not re.fullmatch(r"\d+ t=\d+ reFramework title MCM prototype pid=\d+", line):
                raise ValueError("Expected a title MCM prototype trace")
            trace.append(line.replace("title MCM prototype", "Phase 0 settings observer"))
            continue
        if " MCM " not in line:
            if "OnLeftMenuPressedItem" in line:
                raise ValueError("Expected a title-only run")
            if "OnCategoryListPressedItem" in line and " index=1 " in line and not page:
                camera = bool(sessions and sessions[-1])
            if camera and "OnOptionListPressedItem" in line and " index=0 " in line and " right=15 " in line:
                slider = True
            trace.append(line)
            continue
        status = line.split(" MCM ", 1)[1]
        if re.fullmatch(r"gear=-?\d+", status):
            continue
        row = re.fullmatch(r"row page=([01]) rendered=1", status)
        if row:
            row_seen = int(row.group(1))
            continue
        added = re.fullmatch(r"append stock=(\d+) count=(\d+)", status)
        if added:
            stock, count = map(int, added.groups())
            if page or row_seen != 0 or stock < 2 or count != stock + 1:
                raise ValueError(f"Line {number} has an invalid insertion")
            sessions.append(0)
            row_seen = None
            continue
        if stock and not page and status == "open count=1 focus=0" and row_seen == 1:
            page = True
        elif page and status == f"back count={stock + 1} focus={stock}" and row_seen == 0:
            sessions[-1] += 1
            page = False
        else:
            raise ValueError(f"Line {number} has an unexpected transition or failure")
        row_seen = None
    check(trace)
    if page or len(sessions) < 2 or not all(sessions) or not slider:
        raise ValueError("Need MCM round trips on two openings and a stock Camera slider press")
    return sessions


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    args = parser.parse_args()
    with args.log.open(encoding="utf-8") as source:
        visits = verify(source)
    print(f"PASS: {len(visits)} Options openings, {sum(visits)} MCM round trips, Camera slider")
