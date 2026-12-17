import unittest

from tools.check_trace import check


def trace(system=False):
    lines = ["reFramework Phase 0 settings observer pid=21", "EndMainOptionsMenu registered"]
    names = ["OnCategoryListSetupItem", "OnOptionListSetupItem",
             "OnCategoryListSelectedIndexChanged", "OnCategoryListPressedItem",
             "OnOptionListSelectedIndexChanged", "OnOptionListPressedItem"]
    if system:
        names.insert(0, "OnLeftMenuPressedItem")
    for number, name in enumerate(names, 1):
        row = name.endswith("SetupItem")
        right = 12 if name == "OnOptionListPressedItem" else 9
        lines.append(f"#{number} {name} owner=Menu instance=40 outer=Game index=0 "
                     f"cell={'Widget' if row else '-'} left=9 right={right} bytes={12 if row else 4}")
        if not row:
            lines.append(f"#{number} returned")
    lines.append(f"detaching callbacks={len(names)}")
    return [f"100 t=8 {line}" for line in lines]


class TraceTests(unittest.TestCase):
    def test_twelve_byte_rows_and_dynamic_counts(self):
        self.assertIn("(9, 12)", check(trace())[0])
        self.assertTrue(check(trace(True), require_system=True))

    def test_title_only_cannot_prove_system_path(self):
        with self.assertRaises(ValueError):
            check(trace(), require_system=True)

    def test_rejects_bad_frames_and_truncation(self):
        for old, new in (("bytes=12", "bytes=8"), ("bytes=12", "frame=unverified"),
                         ("owner=Menu", "owner=?"), ("right=12", "right=9"),
                         ("#6 returned", "#3 returned"), ("callbacks=6", "callbacks=5")):
            with self.subTest(old=old, new=new), self.assertRaises(ValueError):
                check([line.replace(old, new) for line in trace()])
        with self.assertRaises(ValueError):
            check(trace()[:-1])

    def test_different_menu_instances_do_not_combine(self):
        lines = [line.replace("instance=40", "instance=99") if "OnOptionList" in line else line
                 for line in trace()]
        with self.assertRaises(ValueError):
            check(lines)

    def test_missing_header_and_duplicate_session_are_rejected(self):
        with self.assertRaises(ValueError):
            check(trace()[1:])
        with self.assertRaises(ValueError):
            check(trace() + trace())

    def test_partial_intervals_do_not_combine(self):
        lines = trace()
        lines = [line.replace("OnCategoryListPressedItem", "OnLeftMenuPressedItem")
                 for line in lines]
        with self.assertRaises(ValueError):
            check(lines)
