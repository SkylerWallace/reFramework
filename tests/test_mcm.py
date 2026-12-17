import unittest

from test_trace import trace
from tools.check_mcm import verify


def sample():
    # Start from the existing synthetic callback fixture. The measured title
    # smoke test on these builds uses Camera at position 1 and 15 controls.
    lines = [s.replace("Phase 0 settings observer", "title MCM prototype")
             .replace("right=12", "right=15") for s in trace()]
    for i, line in enumerate(lines):
        if "OnCategoryListPressedItem" in line:
            lines[i] = line.replace("index=0", "index=1")
    visit = [f"100 t=8 MCM {s}" for s in (
        "row page=0 rendered=1", "append stock=8 count=9",
        "row page=1 rendered=1", "open count=1 focus=0",
        "row page=0 rendered=1", "back count=9 focus=8",
    )]
    return lines[:5] + visit + lines[5:-1] + visit + lines[-1:]


class McmTraceTests(unittest.TestCase):
    def test_two_visits_and_camera_control(self):
        self.assertEqual(verify(sample()), [1, 1])

    def test_rejects_missing_page_duplicate_row_or_lost_focus(self):
        for before, after in (("page=1", "page=0"), ("stock=8", "stock=7"),
                              ("focus=8", "focus=0"), ("rendered=1", "rendered=0"),
                              ("right=15", "right=11"), ("#6 returned", "#5 returned")):
            with self.subTest(before=before), self.assertRaises(ValueError):
                verify([s.replace(before, after) for s in sample()])

    def test_requires_reopen_and_clean_exit(self):
        lines = sample()
        with self.assertRaises(ValueError):
            verify(lines[:-7] + lines[-1:])
        with self.assertRaises(ValueError):
            verify(lines[:-1])
