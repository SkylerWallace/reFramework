"""Validate a complete Phase 0 trace after following docs/SettingsDiagnostic.md."""

import argparse
from collections import Counter
from pathlib import Path
import re
import sys


CALLBACKS = {
    f"On{group}List{event}"
    for group in ("Category", "Option")
    for event in ("SetupItem", "SelectedIndexChanged", "PressedItem")
}


def check(lines, require_system=False):
    """Check trace integrity and group list callbacks by the last System press."""
    registered = False
    detached = False
    calls = 0
    pending = []
    threads = set()
    interval = 0
    counts = {}
    sizes = {}
    for number, line in enumerate(lines, 1):
        prefix = f"Line {number}"
        match = re.fullmatch(r"\d+ t=(\d+) (.+)", line.strip())
        if not match or detached:
            raise ValueError(f"{prefix} has unexpected content")
        thread, message = match.groups()
        if number == 1:
            if not re.fullmatch(r"reFramework Phase 0 settings observer pid=\d+", message):
                raise ValueError("Missing session header")
            continue
        if message == "EndMainOptionsMenu registered":
            registered = True
            continue
        if message in ("EndMainSystemMenu registered", "EndStartMenu registered"):
            continue
        if message == f"detaching callbacks={calls}":
            detached = True
            continue
        event = re.fullmatch(r"#(\d+) (\w+)(.*)", message)
        if not event or not registered:
            raise ValueError(f"{prefix} has unexpected status {message}")
        seq, name, args = event.groups()
        threads.add(thread)
        if name == "returned":
            if not pending or pending.pop() != seq or args:
                raise ValueError(f"{prefix} has an unmatched return")
            continue
        calls += 1
        if int(seq) != calls or "frame=" in args or "failed" in args:
            raise ValueError(f"{prefix} has a missing or undecoded callback")
        if not name.endswith("SetupItem"):
            pending.append(seq)
        if name == "OnLeftMenuPressedItem":
            interval += 1
            continue
        if name == "OnOptions":
            continue
        if name not in CALLBACKS:
            raise ValueError(f"{prefix} has unknown event {name}")
        fields = dict(re.findall(r"(\w+)=(\S+)", args))
        if (fields.get("owner", "?") == "?" or int(fields.get("instance", -1)) < 0
                or int(fields.get("index", -1)) < 0):
            raise ValueError(f"{prefix} lacks a valid menu or index")
        if name.endswith("SetupItem"):
            if fields.get("bytes") not in {"12", "16"} or fields.get("cell", "-") == "-":
                raise ValueError(f"{prefix} has invalid widget parameters")
        elif fields.get("bytes") != "4":
            raise ValueError(f"{prefix} has invalid index parameters")
        key = interval, fields["owner"], fields["instance"]
        counts.setdefault(key, Counter())[name] += 1
        left, right = int(fields.get("left", -1)), int(fields.get("right", -1))
        if left > 0 and right > 0:
            sizes.setdefault(key, set()).add((left, right))

    if not detached or pending or not registered or len(threads) != 1:
        raise ValueError("Incomplete session, missing return, or unexpected callback thread")
    # A System press alone does not identify Options. Require a complete
    # observation in a single interval, never splice events across intervals.
    complete = [
        key for key, group in counts.items()
        if CALLBACKS <= group.keys() and len(sizes.get(key, ())) >= 2
    ]
    if not complete or (require_system and not any(key[0] > 0 for key in complete)):
        raise ValueError("Missing six callbacks and changing list counts in the requested interval")
    return [
        f"interval {key[0]}, {key[1]} instance {key[2]}, "
        f"{sum(counts[key].values())} list callbacks, counts {sorted(sizes[key])}"
        for key in complete
    ]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("traces", nargs="+", type=Path)
    parser.add_argument("--require-system", action="store_true",
                        help="Require a full sample after a System menu press")
    args = parser.parse_args()
    failed = False
    for path in args.traces:
        try:
            with path.open(encoding="utf-8") as stream:
                result = check(stream, args.require_system)
            print(path.name, *result, sep="\n  ")
        except (OSError, ValueError) as error:
            print(f"{path.name} failed. {error}", file=sys.stderr)
            failed = True
    return int(failed)


if __name__ == "__main__":
    sys.exit(main())
