import json
from pathlib import Path
import unittest

from tools.check_registry import verify


def trace(editing):
    lines = ["1 t=1 reFramework title MCM prototype pid=" + ("1" if editing else "2")]
    rows = [
        ("example.atlas", [1, 6] if editing else [0, 7]),
        ("example.echo", [0] if editing else [1]),
        ("sample", [0, 6, 1]),
        ("example.wardrobe", [1, 0] if editing else [1, 1]),
    ]
    events = ["registry count=4"]
    for name, values in rows:
        events.append(f"registered id={name} fields={len(values)}")
        events.extend(f"value row={i} index={value}" for i, value in enumerate(values))
    events += ["append stock=7 count=8", "open count=4 focus=0"]
    events.extend(f"icon count=18 slot={slot}" for slot in (7, 8, 6, 13))
    for i, (name, values) in enumerate(rows):
        events += [f"page id={name} header=1 banner={int(i == 0)}", f"settings open ok=1 fields={len(values)}"]
        if editing:
            if i in (0, 3):
                events.append("cancel row=0 index=0")
            for field, value in enumerate(([0, 7], [1], [], [None, 1])[i]):
                if value is not None:
                    events.append(f"commit row={field} index={value}")
        events += ["settings back restored=1", f"return row={i} selected=1"]
    events.append("back count=8 focus=7")
    lines.extend("2 t=1 MCM " + event for event in events)
    if editing:
        lines.append("3 t=1 #1 OnOptionListPressedItem index=0 left=8 right=15 bytes=4")
    lines.append("4 t=1 detaching callbacks=1")
    return lines


class RegistryTests(unittest.TestCase):
    def test_restart(self):
        verify(trace(True), trace(False))

    def test_detect_regressions(self):
        for old, new in [("banner=1", "banner=0"), ("slot=8", "slot=6"),
                         ("return row=2", "return row=0"), ("commit row=1", "save-error row=1"),
                         ("index=7", "index=6"), ("right=15", "right=1"),
                         ("id=example.echo", "id=example.atlas")]:
            with self.subTest(old=old), self.assertRaises(ValueError):
                verify(*([s.replace(old, new) for s in trace(edit)] for edit in (True, False)))

    def test_examples_have_distinct_identities(self):
        root = Path(__file__).resolve().parents[1] / "examples"
        seen = set()
        for path in root.glob("*/settings.json"):
            data = json.loads(path.read_text(encoding="utf-8-sig"))
            key = data["id"].lower()
            self.assertNotIn(key, seen)
            seen.add(key)
            if data.get("banner"):
                png = path.with_name("banner.png").read_bytes()
                self.assertEqual(png[16:24], b"\x00\x00\x02\x00\x00\x00\x00\xa0")
        self.assertTrue({"example.atlas", "example.echo", "sample", "example.wardrobe"} <= seen)
