"""COMPAT-01 and MCM-01. All data is synthetic, including the PE sections."""

from pathlib import Path
import struct
from tempfile import TemporaryDirectory
import unittest

from tools.probe_settings import Inconclusive, probe


class MenuImage:
    """Small synthetic UE4 metadata records with independent address and file layouts."""

    def __init__(self, base=0x100000000):
        self.base = base
        self.code = base + 0x1000
        self.names = bytearray()
        self.records = bytearray()

    def constant(self, payload):
        self.names.extend(bytes(-len(self.names) % 8))
        address = self.base + 0x2000 + len(self.names)
        self.names.extend(payload)
        return address

    def categories(self, entries):
        tag = self.constant(b"EMenuItemCategory\0")
        pairs = []
        for name, value in entries:
            address = self.constant(f"EMenuItemCategory::{name}\0".encode())
            pairs.append(struct.pack("<Qq", address, value))
        array = self.constant(b"".join(pairs))
        self.records.extend(struct.pack("<5Qi4x", self.code, 0, tag, tag, array, len(entries)))

    def callbacks(self, owner, groups=("Category", "Option"), *, wrong_type=False):
        for group in groups:
            for event in ("PressedItem", "SetupItem", "SelectedIndexChanged"):
                name = f"On{group}List{event}"
                self.constant(f"&UEndMainOptionsMenu::{name}\0".encode("utf-16-le"))
                tag = self.constant(name.encode() + b"\0")
                setup = event == "SetupItem"
                fields = [("CellIndex", 10 if wrong_type else 3, 8 if setup else 0)]
                if setup:
                    fields.insert(0, ("ItemWidget", 18, 0))
                pointers = []
                for key, kind, offset in fields:
                    key_address = self.constant(key.encode() + b"\0")
                    descriptor = struct.pack("<QQQIIII", key_address, 0, 0x80, kind, 0, 1, offset)
                    pointers.append(struct.pack("<Q", self.constant(descriptor)))
                params = self.constant(b"".join(pointers))
                self.records.extend(struct.pack(
                    "<7Q3I4x", self.code + owner, 0, tag, 0, 0,
                    16 if setup else 4, params, len(fields), 0, 0x400,
                ))

    def run(self):
        image = bytearray(512)
        image[:2] = b"MZ"
        struct.pack_into("<I", image, 60, 64)
        struct.pack_into("<4sHH", image, 64, b"PE\0\0", 0x8664, 3)
        struct.pack_into("<HHH", image, 84, 240, 0, 0x20B)
        struct.pack_into("<Q", image, 112, self.base)
        sections = [(b".text", bytes(128)), (b".rdata", self.names), (b".data", self.records)]
        for index, (name, payload) in enumerate(sections):
            struct.pack_into("<8sIIII", image, 328 + index * 40, name, len(payload),
                             4096 * (index + 1), len(payload), len(image))
            image.extend(payload)
        with TemporaryDirectory() as directory:
            path = Path(directory) / "synthetic.bin"
            path.write_bytes(image)
            return probe(path)


class SettingsProbeTests(unittest.TestCase):
    def setUp(self):
        self.image = MenuImage()
        self.image.categories([("Graphics", 4), ("GamePlay", 0)])

    def test_shared_category_names_do_not_confuse_owners(self):
        self.image.callbacks(0, ("Category",))
        self.image.callbacks(1)
        self.image.constant(b"LeftMenu_ScrollBox\0")
        report = self.image.run()
        self.assertEqual(report["owners_sharing_any_callback"], 2)
        self.assertEqual(len(report["checked_callbacks"]), 6)
        self.assertTrue(report["widget_name_literals"]["LeftMenu_ScrollBox"])
        self.assertFalse(report["widget_name_literals"]["SettingList"])
        self.assertEqual(report["category_ids"], {"GamePlay": 0, "Graphics": 4})

    def test_changed_base_and_additional_category(self):
        image = MenuImage(0x180000000)
        image.callbacks(1)
        image.categories([("GamePlay", 0), ("GameBooster", 7), ("Future", 12)])
        self.assertEqual(image.run()["category_ids"]["Future"], 12)

    def test_incomplete_owners_cannot_be_combined(self):
        self.image.callbacks(0, ("Category",))
        self.image.callbacks(1, ("Option",))
        with self.assertRaisesRegex(Inconclusive, "found 0"):
            self.image.run()

    def test_ambiguous_complete_owners(self):
        self.image.callbacks(1)
        self.image.callbacks(2)
        with self.assertRaisesRegex(Inconclusive, "found 2"):
            self.image.run()

    def test_parameter_change_with_same_size(self):
        self.image.callbacks(1, wrong_type=True)
        with self.assertRaisesRegex(Inconclusive, "incompatible callback"):
            self.image.run()

    def test_duplicate_category_id(self):
        image = MenuImage()
        image.callbacks(0)
        image.categories([("Existing", 7), ("Collision", 7)])
        with self.assertRaisesRegex(Inconclusive, "Ambiguous category"):
            image.run()

    def test_truncated_image_is_inconclusive(self):
        with TemporaryDirectory() as directory:
            path = Path(directory) / "short.bin"
            path.write_bytes(b"Unrecognized file")
            with self.assertRaises(Inconclusive):
                probe(path)

    def test_missing_qualified_name(self):
        self.image.callbacks(0)
        self.image.names[0:] = self.image.names.replace(
            "UEndMainOptionsMenu".encode("utf-16-le"), "UEndFakeOptionsMenu".encode("utf-16-le")
        )
        with self.assertRaisesRegex(Inconclusive, "Missing qualified"):
            self.image.run()
