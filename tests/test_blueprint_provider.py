"""Small invented UE4.26 fixtures. No game, third-party DLLs, or assets required."""

import contextlib
import io
import json
import struct
import tempfile
import unittest
from pathlib import Path

from tools import check_blueprint_provider as verifier


PUBLIC = 1 << 63
NATIVE = 1 << 62
PARENT = PUBLIC + 1
CHILD = PUBLIC + 2
NULL = verifier.NULL


def zen(client=False, bundles=1, dest=0):
    names = (b"/Demo/Child", b"Child_C") if client else (b"/Demo/Parent", b"Parent_C")
    batch = b"".join(struct.pack(">H", len(n)) + n for n in names)
    hashes = (64 + len(batch) + 7) & ~7
    imports = hashes + 24
    exports = imports + (8 if client else 0)
    commands = exports + 72
    graph = commands + 8 * (bundles + 2)
    data = bytearray(graph)
    struct.pack_into("<9I", data, 24, 64, len(batch), hashes, 24,
                     imports, exports, commands, graph, 24 if client else 4)
    data[64:64 + len(batch)] = batch
    if client:
        struct.pack_into("<Q", data, imports, PARENT)
    struct.pack_into("<II5Q", data, exports + 16, 1, 0, NULL, verifier.BLUEPRINT,
                     PARENT if client else NATIVE, NULL, CHILD if client else PARENT)
    if bundles == 1:
        struct.pack_into("<II", data, commands, 0, 2)
    else:
        struct.pack_into("<4I", data, commands, 0, 1, 1, 1)
    struct.pack_into("<4I", data, graph - 16, 0, 0, 0, 1)
    data += struct.pack("<IQIii", 1, 7, 1, 1, dest) if client else bytes(4)
    return data


def archive(root, name, client=False, bundles=1):
    """Write a single package, store, and raw blocks in a temporary folder."""
    key = 8 if client else 7
    data = zen(client, bundles)
    store = bytearray(88 if client else 80)
    struct.pack_into("<QI", store, 0, 17, 1)
    struct.pack_into("<IQI", store, 32, 1, key, len(store) - 48)
    struct.pack_into("<QII", store, 48, len(data), 1, bundles)
    if client:
        struct.pack_into("<IIQ", store, 72, 1, 8, 7)
    toc = bytearray(144)
    toc[:17] = b"-==--==--==--==-\x02"
    struct.pack_into("<7I", toc, 20, 144, 2, 2, 12, 0, 32, 65536)
    struct.pack_into("<Q", toc, 56, 17)
    toc += struct.pack("<Q3xBQ3xB", 17, 10, key, 2)
    for offset, block in [(0, store), (65536, data)]:
        toc += offset.to_bytes(5, "big") + len(block).to_bytes(5, "big")
    for offset, block in [(0, store), (len(store), data)]:
        toc += offset.to_bytes(5, "little") + len(block).to_bytes(3, "little") * 2 + b"\0"
    path = root / (name + ".utoc")
    path.write_bytes(toc)
    path.with_suffix(".ucas").write_bytes(store + data)
    return path


class ProviderTests(unittest.TestCase):
    def setUp(self):
        self.reference = {7: verifier.read_package(zen(bundles=2))}
        self.provider = {7: verifier.read_package(zen(bundles=2))}
        self.clients = [{8: verifier.read_package(zen(client=True))}]

    def errors(self):
        return verifier.check(self.reference, self.provider, self.clients)["errors"]

    def test_source_bundle_exists_even_when_all_objects_resolve(self):
        self.assertEqual([], self.errors())
        self.provider[7] = verifier.read_package(zen())
        self.assertIn("bundle 1", self.errors()[0])
        self.clients[0][8].graph[7] = [(-1, 0)]
        self.assertEqual([], self.errors())

    def test_bad_destination_or_repeated_create(self):
        with self.assertRaisesRegex(ValueError, "local bundle"):
            verifier.read_package(zen(client=True, dest=1))
        data = zen()
        struct.pack_into("<I", data, len(data) - 8, 0)
        with self.assertRaisesRegex(ValueError, "bundle command"):
            verifier.read_package(data)

    def test_missing_and_wrong_type(self):
        obj = self.provider[7].exports[0]
        obj.parent = NATIVE + 1
        self.assertIn("differs in parent", self.errors()[0])
        obj.public_id = NULL
        self.assertIn("missing export", self.errors()[0])
        self.provider.clear()
        self.assertTrue(any("missing package" in e for e in self.errors()))

    def test_embedded_provider_and_vacuous_comparison_rejected(self):
        self.clients[0][7] = self.provider[7]
        with self.assertRaisesRegex(ValueError, "ownership"):
            self.errors()
        del self.clients[0][7]
        self.clients[0][8].imports.clear()
        with self.assertRaisesRegex(ValueError, "no imports"):
            self.errors()

    def test_raw_cli_pass_block_and_truncation(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            ref = archive(root, "reference", bundles=2)
            candidate = archive(root, "candidate", bundles=2)
            child = archive(root, "client", client=True)
            args = ["--reference", str(ref), "--provider", str(candidate),
                    "--consumer", str(child), "--json"]
            with contextlib.redirect_stdout(io.StringIO()) as output:
                self.assertEqual(0, verifier.main(args))
                self.assertEqual(1, json.loads(output.getvalue())["present"])
                archive(root, "candidate")
                self.assertEqual(1, verifier.main(args))
            candidate.with_suffix(".ucas").write_bytes(bytes(5))
            with contextlib.redirect_stderr(io.StringIO()) as error:
                self.assertEqual(2, verifier.main(args))
                self.assertIn("truncated UCAS", error.getvalue())

    def test_store_disagrees_with_payload(self):
        with tempfile.TemporaryDirectory() as temp:
            path = archive(Path(temp), "bad")
            ucas = path.with_suffix(".ucas")
            data = bytearray(ucas.read_bytes())
            struct.pack_into("<I", data, 60, 2)
            ucas.write_bytes(data)
            with self.assertRaisesRegex(ValueError, "store disagrees"):
                verifier.read_archive(path)


def function_package(type_index=-1, flags=0x94):
    pkg = verifier.read_package(zen())
    pkg.names.extend(["None", "ObjectProperty", "InObject"])
    pkg.imports = [NATIVE + 7, NATIVE + 8]
    data = bytearray(24 + 51 + 20)
    struct.pack_into("<I", data, 0, 2)
    struct.pack_into("<I", data, 20, 1)
    struct.pack_into("<7IQ", data, 24, 3, 0, 4, 0, 1, 1, 8, flags)
    struct.pack_into("<I", data, 24 + 38, 2)
    struct.pack_into("<i", data, 24 + 47, type_index)
    pkg.exports.append(verifier.Export("Apply", len(data), 0, verifier.FUNCTION,
                                       NULL, NULL, PUBLIC + 3, data))
    return pkg


class SignatureTests(unittest.TestCase):
    def test_local_initialization_is_reported_separately_from_pure_flag(self):
        ref = function_package()
        candidate = function_package()
        body = candidate.exports[1].body
        local = body[24:75]
        struct.pack_into("<Q", local, 28, 0)
        body[75:75] = local
        struct.pack_into("<I", body, 20, 2)
        struct.pack_into("<I", body, len(body) - 12, verifier.FUNC_HAS_DEFAULTS)
        notes = []
        args = (ref, ref.exports[1], candidate, candidate.exports[1], notes)
        self.assertEqual([], verifier.compare_object(*args))
        self.assertIn("local initialization", notes[0])
        struct.pack_into("<I", body, len(body) - 12, verifier.FUNC_HAS_DEFAULTS | 0x10000000)
        self.assertEqual(["function flags"], verifier.compare_object(*args))

    def test_struct_guid_and_field_name_are_contracts(self):
        pkg = verifier.read_package(zen())
        pkg.names.extend(["Guid", "StructProperty", "None", "IntProperty", "Slot", "Tier"])
        data = bytearray(89 + 47)
        struct.pack_into("<7I", data, 0, 2, 0, 3, 0, 16, 0, 2)
        struct.pack_into("<I", data, 65, 4)
        struct.pack_into("<I", data, 85, 1)
        struct.pack_into("<7I", data, 89, 5, 0, 6, 0, 1, 1, 4)
        struct.pack_into("<I", data, 89 + 38, 4)
        obj = verifier.Export("Slots", len(data), NULL, verifier.USER_STRUCT,
                              NULL, NULL, PUBLIC + 7, bytes(data))
        changed = verifier.Export("Slots", len(data), NULL, verifier.USER_STRUCT,
                                  NULL, NULL, PUBLIC + 7, data)
        data[49] = 1
        self.assertEqual(["struct GUID"], verifier.compare_object(pkg, obj, pkg, changed))
        data[49] = 0
        struct.pack_into("<I", data, 89 + 8, 7)
        self.assertEqual(["fields"], verifier.compare_object(pkg, obj, pkg, changed))

    def test_enum_preserves_numeric_meaning(self):
        pkg = verifier.read_package(zen())
        pkg.names.extend(["DisplayNameMap", "MapProperty", "None", "Mode::On"])
        data = bytearray(41 + 16 + 16 + 1)
        struct.pack_into("<III", data, 0, 2, 0, 3)
        struct.pack_into("<IIIII", data, 41, 4, 0, 0, 1, 5)
        struct.pack_into("<Q", data, 65, 1)
        self.assertEqual([("Mode::On", 1)], verifier.enum_values(pkg, data))
        with self.assertRaisesRegex(ValueError, "enum entries"):
            verifier.enum_values(pkg, data[:-1])

    def test_compare_resolved_parameter_types_and_direction(self):
        ref = function_package()
        candidate = function_package(-2)
        args = (ref, ref.exports[1], candidate, candidate.exports[1])
        self.assertEqual(["fields"], verifier.compare_object(*args))
        candidate.imports.reverse()
        self.assertEqual([], verifier.compare_object(*args))
        candidate = function_package(flags=0x180)
        self.assertEqual(["fields"], verifier.compare_object(
            ref, ref.exports[1], candidate, candidate.exports[1]))

    def test_bad_field_import_is_incomplete(self):
        pkg = function_package(-3)
        with self.assertRaisesRegex(ValueError, "field import"):
            verifier.signature(pkg, pkg.exports[1])

    def test_interface_methods_checked_without_method_import(self):
        ref = function_package()
        candidate = verifier.read_package(zen(bundles=2))
        candidate.path = ref.path = "/FF7RML/Interfaces/BPI_Mods"
        report = verifier.check({7: ref}, {7: candidate}, [{8: verifier.read_package(zen(True))}])
        self.assertEqual(1, report["present"])
        self.assertTrue(any("missing export" in issue and "Apply" in issue
                            for issue in report["errors"]))


if __name__ == "__main__":
    unittest.main()
