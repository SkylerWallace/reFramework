import json
from pathlib import Path
import unittest

from tools.check_fields import verify


def trace(restart):
    events = ["registered id=example.aether fields=36"]
    values = [1, 7, 0] * 11 + ([0, 8, 2] if restart else [1, 7, 0])
    events.extend(f"value row={i} index={value}" for i, value in enumerate(values))
    if restart:
        events.append("scroll rows=20 capacity=14 side=left original=1 ok=1")
    events += [f"open count={20 if restart else 5} focus=0", "page id=example.aether header=1 banner=0",
               "scroll rows=36 capacity=12 side=right original=1 ok=1", "settings open ok=1 fields=36",
               "scroll index=35 offset=1245.0 max=1248.0 visible=1"]
    if not restart:
        for row, cancel, commit in [(35, 1, 2), (34, 6, 8), (33, 0, 0)]:
            events += [f"cancel row={row} index={cancel}", f"commit row={row} index={commit}"]
    events += ["scroll restored=1", "settings back restored=1",
               f"return row={15 if restart else 0} selected=1"]
    if not restart:
        events += ["page id=example.atlas header=1 banner=1", "settings open ok=1 fields=2",
                   "scroll rows=36 capacity=12 side=right original=1 ok=1", "focus row=12",
                   "focus row=13", "cancel row=13 index=6"]
    events += ["scroll restored=1", "back count=8 focus=7"]
    return ([f"1 t=1 reFramework title MCM prototype pid={1 + restart}"] +
            ["2 t=1 MCM " + event for event in events] +
            ["3 t=1 OnOptionListPressedItem index=0 left=8 right=15 bytes=4",
             "4 t=1 detaching callbacks=1"])


class LongSettingsTests(unittest.TestCase):
    def test_long_page_and_nested_scroll(self):
        verify(trace(False), trace(True))

    def test_detect_scroll_and_save_regressions(self):
        for old, new in [("side=right", "side=left"), ("side=left", "side=right"),
                         ("offset=1245.0", "offset=0.0"), ("visible=1", "visible=0"),
                         ("row=34 index=8", "row=34 index=7"), ("restored=1", "restored=0"),
                         ("commit row=35", "commit row=11"), ("return row=15", "return row=0"),
                         ("right=15", "right=36"), ("focus row=12", "focus row=0")]:
            with self.subTest(old=old), self.assertRaises(ValueError):
                verify(*([s.replace(old, new) for s in trace(flag)] for flag in (False, True)))

    def test_example_matches_live_procedure(self):
        path = Path(__file__).resolve().parents[1] / "examples" / "AetherHUD" / "settings.json"
        fields = json.loads(path.read_text(encoding="utf-8-sig"))["settings"]
        self.assertEqual(len(fields), 36)
        self.assertEqual(len({field["id"] for field in fields}), 36)
        self.assertEqual([field["type"] for field in fields], ["toggle", "slider", "dropdown"] * 12)
        self.assertEqual([field["default"] for field in fields], [True, 70, "White"] * 12)
        self.assertEqual(fields[-1]["choices"][2], "Emerald")
        self.assertEqual(len(fields[-1]["choices"]), 6)
