from pathlib import Path
import unittest

from tools.audit_public import REVIEWED_IMAGES, ROOT, findings


class PublicSourceTests(unittest.TestCase):
    def test_only_reviewed_image_bytes_are_accepted(self):
        for name in REVIEWED_IMAGES:
            with self.subTest(name=name):
                path = Path(name)
                image = (ROOT / path).read_bytes()
                self.assertFalse(list(findings(path, image)))
                self.assertTrue(list(findings(path, image + b"!")))
                self.assertTrue(list(findings(path.with_name("unknown.jpg"), image)))

    def test_private_markers(self):
        for value in (b"C:" + b"\\Users\\Tester\\game", b"7656119" + b"0" * 10,
                      b"-----BEGIN " + b"PRIVATE KEY-----", b"ghp_" + b"a" * 36,
                      b"https://" + b"tester:secret@example.org", b"iVBORw0KGgo" + b"A" * 150):
            with self.subTest(prefix=value[:3]):
                self.assertTrue(list(findings(Path("README.md"), value)))

    def test_unexpected_files_and_binaries(self):
        for name in (".env", "mod.DLL", "save.sav", "game.utoc", "retroFITS.outfits"):
            self.assertTrue(list(findings(Path(name), b"private")))
        for content in (b"MZ", b"PK\x03\x04", b"\0"):
            self.assertTrue(list(findings(Path("docs/file.md"), content)))
        self.assertFalse(list(findings(Path("docs/guide.md"), b"Use reFrameworkHost.exe.")))
