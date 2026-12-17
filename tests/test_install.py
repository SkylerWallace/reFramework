"""Test the shipped installer on disposable trees with inert ZIP entries."""
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest
import zipfile


SCRIPT = Path(__file__).resolve().parents[1] / "tools" / "Manage-Install.ps1"
PROXY = "D3DCompiler_43.dll"
HOST = "reFrameworkHost.exe"
CORE = "reFramework.dll"


@unittest.skipUnless(os.name == "nt", "Windows installer")
class InstallTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name) / "Game copy \u2605"
        self.bin = self.root / "End/Binaries/Win64"
        self.bin.mkdir(parents=True)
        self.deployed = self.root / "End/Content/Paks/~reFramework"
        self.deployed.parent.mkdir(parents=True)
        self.protected = {}
        for name in ("ff7rebirth_.exe", "retroFITS.ini", "reFramework.library.txt",
                     "reFramework/Data/Profiles/Default/Local/mod-Example/reFramework.state.json",
                     "reFramework/Mods/Example/values.json",
                     "reFramework/Mods/Example/reFramework.state.json"):
            path = self.bin / name
            path.parent.mkdir(exist_ok=True, parents=True)
            self.protected[path] = ("original " + name).encode()
            path.write_bytes(self.protected[path])
        self.old = self.bundle("original", "")
        self.new = self.bundle("paired", "Win64/", paired=True)

    def bundle(self, version, prefix, paired=False):
        path = self.root.parent / (version + ".zip")
        with zipfile.ZipFile(path, "w") as package:
            for name in [PROXY, HOST] + ([CORE] if paired else []):
                package.writestr(prefix + name, version + name)
            package.writestr(prefix + "retroFITS.ini", "unwanted")
            package.writestr("../foreign", "unwanted")
        return path

    def manage(self, *args, error=None):
        result = subprocess.run(
            [shutil.which("pwsh") or "powershell.exe", "-NoProfile", "-NonInteractive",
             "-File", str(SCRIPT), "-GameRoot", str(self.root), *map(str, args)],
            capture_output=True, text=True, errors="replace", timeout=45)
        for path, data in self.protected.items():
            self.assertEqual(path.read_bytes(), data)
        self.assertFalse((self.root.parent / "foreign").exists())
        if error is not None:
            self.assertNotEqual(result.returncode, 0)
            self.assertIn(error, result.stderr + result.stdout)
            return
        self.assertEqual(result.returncode, 0, result.stderr)
        if "-Rollback" not in args:
            return re.search(r"Recovery ID ([a-f0-9]{32})", result.stdout)[1]

    def test_game_root_layout_rejects_ambiguous_pairs(self):
        package = self.bundle("root", "End/Binaries/Win64/")
        change = self.manage("-Package", package)
        self.assertEqual((self.bin / HOST).read_text(), "root" + HOST)
        self.manage("-Rollback", change)
        with zipfile.ZipFile(package, "a") as archive:
            archive.writestr(HOST, "ambiguous")
        self.manage("-Package", package, error="ambiguous")
        self.assertFalse((self.bin / PROXY).exists())

    def test_single_dll_keeps_other_mod_notices(self):
        package = self.root.parent / "single.zip"
        notice = self.bin / "ThirdPartyNotices.txt"
        notice.write_text("another mod")
        with zipfile.ZipFile(package, "w") as archive:
            archive.writestr("End/Binaries/Win64/" + PROXY, "direct")
        self.manage("-Package", package)
        self.assertEqual((self.bin / PROXY).read_text(), "direct")
        self.assertEqual(notice.read_text(), "another mod")
        self.manage("-Remove", "-InstalledPackage", package)
        self.assertEqual(notice.read_text(), "another mod")

    def test_direct_upgrade_parks_verified_deployment_and_restores_host(self):
        self.manage("-Package", self.old)
        self.deployed.mkdir()
        receipt = self.deployed / "deployment.txt"
        receipt.write_text("RF1 0\n")
        package = self.root.parent / "direct.zip"
        with zipfile.ZipFile(package, "w") as archive:
            archive.writestr("End/Binaries/Win64/" + PROXY, "direct")
            archive.writestr("End/Binaries/Win64/ThirdPartyNotices.txt", "notice")
        change = self.manage("-Package", package, "-InstalledPackage", self.old)
        self.assertFalse(self.deployed.exists())
        self.assertFalse((self.bin / HOST).exists())
        self.assertEqual((self.bin / PROXY).read_text(), "direct")
        self.manage("-Rollback", change)
        self.assertEqual(receipt.read_text(), "RF1 0\n")
        self.assertEqual((self.bin / HOST).read_text(), "original" + HOST)

    def test_clean_upgrade_and_rollback(self):
        first = self.manage("-Package", self.old)
        change = self.manage("-Package", self.new, "-InstalledPackage", self.old)
        for name in (PROXY, HOST, CORE):
            self.assertEqual((self.bin / name).read_text(), "paired" + name)
        self.manage("-Rollback", change)
        self.assertFalse((self.bin / CORE).exists())
        for name in (PROXY, HOST):
            self.assertEqual((self.bin / name).read_text(), "original" + name)
        self.manage("-Rollback", first)
        self.assertFalse((self.bin / PROXY).exists())
        self.assertFalse((self.bin / HOST).exists())

    def test_refuse_foreign_or_changed_files(self):
        proxy = self.bin / PROXY
        proxy.write_bytes(b"unrelated")
        self.manage("-Package", self.old, error="Unexpected D3DCompiler")
        self.assertEqual(proxy.read_bytes(), b"unrelated")
        self.assertFalse((self.bin / HOST).exists())
        proxy.unlink()
        change = self.manage("-Package", self.new)
        (self.bin / HOST).write_bytes(b"edited")
        self.manage("-Rollback", change, error="changed file")
        self.manage("-Remove", "-InstalledPackage", self.new, error="Unexpected reFrameworkHost")
        self.assertEqual(proxy.read_text(), "paired" + PROXY)

    def test_mid_upgrade_failure_restores_old_set(self):
        self.manage("-Package", self.old)
        with (self.bin / HOST).open("rb"):
            self.manage("-Package", self.new, "-InstalledPackage", self.old, error="Restored")
        self.assertEqual((self.bin / PROXY).read_text(), "original" + PROXY)
        self.assertEqual((self.bin / HOST).read_text(), "original" + HOST)
        self.assertFalse((self.bin / CORE).exists())

    def test_merge_report_is_verified_on_removal_and_recovery(self):
        self.manage("-Package", self.new)
        self.deployed.mkdir()
        contents = b"hash CharaSpec partyfix + streamguardsword\n"
        digest = hashlib.sha256(contents).hexdigest()
        receipt = self.deployed / "deployment.txt"
        foreign = self.deployed / "notes.txt"
        foreign.write_bytes(contents)
        receipt.write_text(f"RF1 0\nnotes.txt {digest}\n")
        self.manage("-Remove", "-InstalledPackage", self.new, error="Unexpected archive")
        report = self.deployed / "merged.txt"
        foreign.rename(report)
        receipt.write_text(f"RF1 0\nmerged.txt {digest}\n")
        report.write_bytes(b"edited")
        self.manage("-Remove", "-InstalledPackage", self.new, error="changed archive")
        self.assertTrue((self.bin / PROXY).exists())
        report.write_bytes(contents)
        undo = self.manage("-Remove", "-InstalledPackage", self.new)
        parked = self.root / "End/reFramework-recovery" / undo / "deployment/merged.txt"
        self.assertEqual(parked.read_bytes(), contents)
        parked.write_bytes(b"edited")
        self.manage("-Rollback", undo, error="changed archive")
        self.assertFalse(self.deployed.exists())
        self.assertTrue(all(not (self.bin / name).exists() for name in (CORE, PROXY, HOST)))
        parked.write_bytes(contents)
        self.manage("-Rollback", undo)
        self.assertEqual(report.read_bytes(), contents)

    def test_clean_rollback_cannot_orphan_a_later_deployment(self):
        first = self.manage("-Package", self.old)
        self.deployed.mkdir()
        receipt = self.deployed / "deployment.txt"
        receipt.write_text("RF1 0\n")
        self.manage("-Rollback", first, error="-Remove")
        self.assertEqual((self.bin / PROXY).read_text(), "original" + PROXY)
        self.assertTrue(receipt.exists())
        self.manage("-Remove", "-InstalledPackage", self.old)
        self.assertFalse(self.deployed.exists())

    def test_preexisting_deployment_survives_clean_install_rollback(self):
        self.deployed.mkdir()
        receipt = self.deployed / "deployment.txt"
        receipt.write_text("RF1 0\n")
        first = self.manage("-Package", self.old)
        receipt.write_text("RF1 1\nother 1 0\n")
        self.manage("-Rollback", first, error="-Remove")
        self.assertTrue((self.bin / HOST).exists())
        receipt.write_text("RF1 0\n")
        self.manage("-Rollback", first)
        self.assertEqual(receipt.read_text(), "RF1 0\n")
        self.assertFalse((self.bin / PROXY).exists())

    def test_legacy_install_record_does_not_assume_archive_ownership(self):
        first = self.manage("-Package", self.old)
        journal = self.root / "End/reFramework-recovery" / first / "transaction.json"
        plan = json.loads(journal.read_text(encoding="utf-8"))
        del plan["initialDeployment"]
        journal.write_text(json.dumps(plan), encoding="utf-8")
        self.deployed.mkdir()
        self.manage("-Rollback", first, error="-Remove")
        self.assertTrue((self.bin / PROXY).exists())
        self.deployed.rmdir()
        self.manage("-Rollback", first)
        self.assertFalse((self.bin / PROXY).exists())

    def test_resume_interrupted_upgrade_rollback(self):
        self.manage("-Package", self.old)
        change = self.manage("-Package", self.new, "-InstalledPackage", self.old)
        recovery = self.root / "End/reFramework-recovery" / change
        for name in (PROXY, CORE, HOST):
            (self.bin / name).rename(recovery / "staged" / name)
        (recovery / "before" / HOST).rename(self.bin / HOST)
        self.manage("-Rollback", change)
        self.assertFalse((self.bin / CORE).exists())
        for name in (PROXY, HOST):
            self.assertEqual((self.bin / name).read_text(), "original" + name)
        self.manage("-Rollback", change, error="Already restored")

    def test_remove_and_recover_deployment(self):
        self.manage("-Package", self.new)
        self.deployed.mkdir()
        source = self.root.parent / "source.pak"
        source.write_bytes(b"original")
        name = "pack with spaces.pak"
        os.link(source, self.deployed / name)
        receipt = self.deployed / "deployment.txt"
        digest = hashlib.sha256(source.read_bytes()).hexdigest()
        receipt.write_text(f'RF1 1\nexample 2 -1\n"{name}" {digest}\n')
        unknown = self.deployed / "foreign.pak"
        unknown.write_bytes(b"foreign")
        self.manage("-Remove", "-InstalledPackage", self.new, error="changed archive")
        self.assertTrue((self.bin / PROXY).exists())
        unknown.unlink()
        undo = self.manage("-Remove", "-InstalledPackage", self.new)
        self.assertFalse(self.deployed.exists())
        self.assertTrue(all(not (self.bin / f).exists() for f in (CORE, PROXY, HOST)))
        self.assertEqual(source.read_bytes(), b"original")
        self.manage("-Rollback", undo)
        self.assertTrue((self.deployed / name).samefile(source))
        self.assertTrue((self.bin / CORE).exists())
