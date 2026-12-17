import hashlib
import json
import struct
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from tools import prepare_party as setup


class PartyPreview(unittest.TestCase):
    @staticmethod
    def archive(path, key):
        header = bytearray(166)
        header[:16] = b"-==--==--==--==-"
        header[16] = 2
        struct.pack_into("<4I", header, 20, 144, 1, 1, 12)
        struct.pack_into("<Q3xB", header, 144, key, 2)
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(header)

    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.end = Path(temporary.name) / "End"
        self.mods = self.end / "Mods"
        self.group = self.end / "Binaries/Win64/reFramework/Mods/PartyCompatibility"
        for name in setup.PLUGINS:
            folder = self.mods / name
            archives = folder / "Content/Paks/WindowsNoEditor"
            archives.mkdir(parents=True)
            descriptor = {"FriendlyName": "reFramework experimental legacy provider"
                          if name == "FF7RML" else name}
            (folder / (name + ".uplugin")).write_text(json.dumps(descriptor))
            for extension in ("utoc", "pak", "ucas"):
                (archives / ("main." + extension)).write_bytes(b"")
            self.archive(archives / "main.utoc", 1 + setup.PLUGINS.index(name))
        self.receipt = "".join(setup.inspect_plugin(self.mods, key)[1]
                               for key in setup.PLUGINS).encode("ascii")
        digest = patch.object(setup, "TESTED_GROUP", hashlib.sha256(self.receipt).hexdigest())
        digest.start()
        self.addCleanup(digest.stop)

    def test_exact_set_creates_disabled_group_once_without_reference(self):
        setup.prepare(self.end, None, None)
        self.assertEqual((self.group / "contracts.sha256").read_bytes(), self.receipt)
        self.assertFalse((self.group / "reFramework.state.json").exists())
        manifest = self.group / "reFramework.json"
        self.assertEqual(json.loads(manifest.read_text())["management"], {"type": "legacyParty"})
        manifest.write_text("preserve")
        with self.assertRaises(FileExistsError):
            setup.prepare(self.end, None, None)
        self.assertEqual(manifest.read_text(), "preserve")

    def test_changed_client_blocks_setup(self):
        next((self.mods / "PartyModMenu").rglob("*.ucas")).write_bytes(b"changed")
        with self.assertRaisesRegex(ValueError, "Unknown content set"):
            setup.prepare(self.end, None, None)
        self.assertFalse(self.group.exists())

    def test_other_provider_is_rejected(self):
        (self.mods / "FF7RML/FF7RML.uplugin").write_text('{"FriendlyName":"Reunion"}')
        with self.assertRaisesRegex(ValueError, "independent"):
            setup.prepare(self.end, None, None)
        self.assertFalse(self.group.exists())

    def test_duplicate_owner_is_rejected(self):
        (self.mods / "PartyModMenu/reFramework.json").write_text("{}")
        with self.assertRaisesRegex(ValueError, "duplicate"):
            setup.prepare(self.end, None, None)
        self.assertFalse(self.group.exists())

    def test_conflict_check_before_creation_and_after_install(self):
        foreign = self.mods / "Additional/Content/Paks/Renamed.utoc"
        self.archive(foreign, 1)
        with self.assertRaisesRegex(ValueError, "Duplicate party package"):
            setup.prepare(self.end, None, None)
        self.assertFalse(self.group.exists())
        self.archive(foreign, 44)
        setup.prepare(self.end, None, None, check_only=True)
        self.assertFalse(self.group.exists())
        setup.prepare(self.end, None, None)
        self.archive(self.end / "Content/Paks/~mods/late.utoc", 2)
        with self.assertRaisesRegex(ValueError, "Duplicate party package"):
            setup.prepare(self.end, None, None, check_only=True)

    def test_unverified_index_blocks_activation(self):
        (self.mods / "unknown.utoc").write_bytes(b"short")
        with self.assertRaisesRegex(ValueError, "Invalid IoStore header"):
            setup.prepare(self.end, None, None)
        self.assertFalse(self.group.exists())
