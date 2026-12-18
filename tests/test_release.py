"""Offline release checks. No built artifacts or game installation required."""
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
import zipfile

from tools import package_release as package


class ReleaseTests(unittest.TestCase):
    def test_imports_need_review_for_new_dependencies(self):
        package.check_imports("  KERNEL32.dll\n    api-ms-win-core-file-l1-1-0.dll\n")
        for text in ("", "   UE4SS.dll", "    user32.dll\n    unexpected.dll"):
            with self.assertRaises(ValueError):
                package.check_imports(text)

    def test_standalone_must_match_build_and_exclude_extras(self):
        with tempfile.TemporaryDirectory() as work:
            root = Path(work)
            files = {name: root / name for name in package.PLAYER}
            for name, path in files.items():
                path.write_bytes(name.encode())
            release = root / "reFramework.zip"
            package.write_player(release, files)
            with zipfile.ZipFile(release) as archive:
                self.assertEqual(archive.namelist(), [
                    "End/", "End/Binaries/", "End/Binaries/Win64/",
                    "End/Binaries/Win64/D3DCompiler_43.dll"])
                self.assertTrue(all(entry.compress_type == zipfile.ZIP_STORED for entry in archive.infolist()))
            player = root / "player.zip"
            with zipfile.ZipFile(player, "w") as archive:
                for name, path in files.items():
                    archive.write(path, name)
            package.verify_archive(player, files)
            files[package.PROXY].write_bytes(b"other build")
            with self.assertRaisesRegex(ValueError, "mismatch"):
                package.verify_archive(player, files)
            files[package.PROXY].write_bytes(package.PROXY.encode())
            with zipfile.ZipFile(player, "a") as archive:
                archive.writestr("retroFITS.outfits", "private")
            with self.assertRaisesRegex(ValueError, "exactly"):
                package.verify_archive(player, files)

    def test_existing_updaters_receive_identical_player_bytes(self):
        with tempfile.TemporaryDirectory() as work:
            root = Path(work)
            source = root / package.PROXY
            source.write_bytes(b"player")
            with patch.object(package, "PLAYER", {package.PROXY: source}):
                current, legacy = package.write_player_downloads(root)
            self.assertEqual(current.name, "reLink.zip")
            self.assertEqual(legacy.name, "reFramework.zip")
            self.assertEqual(current.read_bytes(), legacy.read_bytes())

    def test_companion_is_a_separate_download(self):
        self.assertEqual(list(package.COMPANION), ["reFrameworkUpdater.exe"])
        self.assertTrue(package.PLAYER.keys().isdisjoint(package.COMPANION))

    def test_kit_offline_links_and_player_separation(self):
        with tempfile.TemporaryDirectory() as work:
            kit = Path(work) / "kit.zip"
            with zipfile.ZipFile(kit, "w") as archive:
                archive.writestr("docs/Guide.md", "[SDK](../sdk/Page.h#example) [web](https://example.org)")
            with self.assertRaisesRegex(ValueError, "offline"):
                package.verify_archive(kit, {}, author=True)
            with zipfile.ZipFile(kit, "a") as archive:
                archive.writestr("sdk/Page.h", "header")
            package.verify_archive(kit, {}, author=True)
            with zipfile.ZipFile(kit, "a") as archive:
                archive.writestr("examples/player.DLL", "foreign")
            with self.assertRaisesRegex(ValueError, "binary"):
                package.verify_archive(kit, {}, author=True)

    def test_reject_local_preview_or_noncanonical_zip_paths(self):
        with tempfile.TemporaryDirectory() as work:
            kit = Path(work) / "kit.zip"
            for name in ("../foreign", "dir/../file", "C:/private", "/data", "dir\\file", "dir//file"):
                with self.subTest(name=name):
                    with zipfile.ZipFile(kit, "w") as archive:
                        archive.writestr("raw/file" if "\\" in name else name, b"fixture")
                    if "\\" in name:
                        # Windows zipfile converts separators when writing, too.
                        kit.write_bytes(kit.read_bytes().replace(b"raw/file", name.encode()))
                    with self.assertRaisesRegex(ValueError, "archive path"):
                        package.verify_archive(kit, {}, author=True)
            with zipfile.ZipFile(kit, "w") as archive:
                archive.writestr("docs/IconBrowser.html", "const sheet='private';")
            with self.assertRaisesRegex(ValueError, "artwork"):
                package.verify_archive(kit, {}, author=True)

    def test_notices_match_vendored_licenses(self):
        text = (package.ROOT / package.NOTICE).read_text(encoding="utf-8")
        self.assertIn((package.ROOT / "LICENSE").read_text(encoding="utf-8").strip(), text)
        for name in ("RebirthUI/LICENSE.txt", "rebirth_addr/LICENSE"):
            source = package.ROOT / "third_party" / name
            self.assertIn(source.read_text(encoding="utf-8-sig").strip(), text)
        header = (package.ROOT / "third_party/puff/puff.h").read_text(encoding="utf-8")
        self.assertIn(header.split("*/", 1)[0] + "*/", text)
