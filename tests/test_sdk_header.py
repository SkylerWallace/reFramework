"""The portable C++ header embeds the canonical C declarations verbatim."""
from pathlib import Path
import unittest


class SdkHeaderTests(unittest.TestCase):
    def test_embedded_c_interface(self):
        root = Path(__file__).resolve().parents[1] / "sdk"
        c = (root / "reFramework.h").read_text(encoding="utf-8")
        cpp = (root / "reFramework.hpp").read_text(encoding="utf-8")
        self.assertIn(c.removeprefix("#pragma once\n").strip(), cpp)
        self.assertNotIn('#include "', cpp)
