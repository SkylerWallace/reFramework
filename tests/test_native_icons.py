import base64
import struct
import json
from pathlib import Path
import re
import unittest
import zlib

from tools.icon_catalog import render

ROOT = Path(__file__).resolve().parents[1]


class NativeIconTests(unittest.TestCase):
    def test_author_catalog_matches_runtime(self):
        data = json.loads((ROOT / "docs/NativeIcons.json").read_text(encoding="utf-8"))
        source = (ROOT / "src/NativeIcons.inc").read_text(encoding="utf-8")
        rows = re.findall(r'\{L"([^"]+)", L"([^"]+)"\}', source)
        self.assertEqual(len(rows), 1192)
        self.assertEqual(len(set(key for key, _ in rows)), len(rows))
        self.assertEqual(len(set(path for _, path in rows)), len(rows))
        self.assertEqual(rows, sorted((x["key"], x["p"]+"."+x["n"]) for x in data))
        for key, path in rows:
            self.assertRegex(key, r"^native:[A-Za-z0-9_:]{1,57}$")
            self.assertRegex(path, r"^/Game/Menu/[A-Za-z0-9_/]+[.][A-Za-z0-9_]+$")
        self.assertEqual(sum(x["s"] for x in data), 17)
        self.assertEqual(sum(x["t"] for x in data), 42)
        self.assertEqual(len(set(x["a"] for x in data)), 29)

    def test_offline_gallery(self):
        html = (ROOT / "docs/IconBrowser.html").read_text(encoding="utf-8")
        template = (ROOT / "tools/IconBrowser.template.html").read_text(encoding="utf-8")
        data = json.loads((ROOT / "docs/NativeIcons.json").read_text(encoding="utf-8"))
        self.assertEqual(html, render(data))
        self.assertIn("const sheet='';", html)
        self.assertNotIn("iVBORw0KGgo", html)

        # Verify the full local preview mode using an original blank PNG.
        def chunk(kind, payload):
            return (struct.pack(">I", len(payload)) + kind + payload +
                    struct.pack(">I", zlib.crc32(kind + payload)))

        width, height = 2048, 2432
        source = (b"\x89PNG\r\n\x1a\n" +
                  chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 0, 0, 0, 0)) +
                  chunk(b"IDAT", zlib.compress(bytes((width + 1) * height))) + chunk(b"IEND", b""))
        html = render(data, base64.b64encode(source).decode("ascii"))
        sheet = re.search(r"const sheet='([^']+)'", html)[1]
        png = base64.b64decode(sheet, validate=True)
        self.assertEqual(png, source)
        self.assertEqual(png[:8], bytes.fromhex("89504e470d0a1a0a"))
        self.assertEqual(struct.unpack(">II", png[16:24]), (2048, 2432))
        self.assertEqual(html, template.replace("/*CATALOG*/[]", json.dumps(data))
                         .replace("/*SHEET*/", sheet))
