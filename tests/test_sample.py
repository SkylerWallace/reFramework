import unittest

from tools.check_sample import verify


def run(pid, editing):
    values = (1, 5, 0) if editing else (0, 6, 1)
    messages = ["editor registered", "append stock=7 count=8"]
    messages += [f"value row={i} index={val}" for i, val in enumerate(values)]
    messages += ["open count=1 focus=0", "settings open ok=1 fields=3"]
    if editing:
        for row, old, new in [(0, 1, 0), (1, 5, 6), (2, 0, 1)]:
            for action in ("cancel", "commit"):
                messages += [f"edit row={row} index={old} ok=1", f"{action} row={row} index={new}"]
    messages += ["settings back restored=1", "back count=8 focus=7"]
    return ([f"1 t=1 reFramework title MCM prototype pid={pid}"] +
            ["2 t=1 MCM " + message for message in messages] +
            ["3 t=1 #1 OnOptionListPressedItem index=0 left=8 right=15 bytes=4",
             "4 t=1 detaching callbacks=1"])


class SampleTraceTests(unittest.TestCase):
    def test_edits_survive_process_exit(self):
        verify(run(1, True), run(2, False))

    def test_reject_lost_settings_and_incomplete_tests(self):
        for before, after in [("cancel row=1", "commit row=1"), ("commit row=0", "save-error row=0"),
                              ("value row=1 index=6", "value row=1 index=5"), ("pid=2", "pid=1"),
                              ("focus=7", "focus=0"), ("restored=1", "restored=0"),
                              ("right=15", "right=3"), ("detaching", "missing")]:
            with self.subTest(before=before), self.assertRaises(ValueError):
                verify(*([s.replace(before, after) for s in lines] for lines in (run(1, True), run(2, False))))
