"""Compare UE4.26 IoStore Blueprint imports with a candidate provider, offline.

See docs/BlueprintContracts.md. This is a developer preflight for small, trusted
mod fixtures. It cannot establish runtime behavior or certify a whole loadout.
"""

import argparse
import ctypes
import json
import struct
import sys
from dataclasses import dataclass
from pathlib import Path


NULL = (1 << 64) - 1
# Stable UE script object IDs, resolved from the global script table.
FUNCTION = 0x574F27AEC05072D0
USER_STRUCT = 0x4882920A53C21DDE
USER_ENUM = 0x69D2CD4F296D360F
BLUEPRINT = 0x6B62D0815847A520
FUNC_HAS_DEFAULTS = 0x00800000
MIB = 1024 * 1024


def require(condition, detail):
    if not condition:
        raise ValueError(detail)


def u32(data, at):
    return struct.unpack_from("<I", data, at)[0]


def u64(data, at):
    return struct.unpack_from("<Q", data, at)[0]


def load_oodle(path):
    require(path and path.is_absolute() and path.is_file(),
            "Oodle block requires --oodle and an absolute path to a trusted codec")
    require(sys.platform == "win32" and ctypes.sizeof(ctypes.c_void_p) == 8,
            "Oodle fixtures require 64-bit Windows Python")
    dll = ctypes.WinDLL(str(path), winmode=0x900)
    decode = dll.OodleLZ_Decompress
    ptr, size, number = ctypes.c_void_p, ctypes.c_ssize_t, ctypes.c_int
    decode.argtypes = [ptr, size, ptr, size, number, number, number, ptr,
                       size, ptr, ptr, ptr, size, number]
    decode.restype = size

    def decompress(data, expected):
        dest = ctypes.create_string_buffer(expected)
        count = decode(data, len(data), dest, expected, 1, 0, 0, None,
                       0, None, None, None, 0, 3)
        require(count == expected, "Oodle block size mismatch")
        return dest.raw

    return decompress


def chunks(path, oodle):
    """Read just the container header and export bundles, ignoring bulk data."""
    require(path.suffix.lower() == ".utoc" and 144 <= path.stat().st_size <= 16 * MIB,
            "expected a small mod .utoc")
    toc = path.read_bytes()
    require(toc[:17] == b"-==--==--==--==-\x02", "expected IoStore version 2")
    header, count, blocks, stride, methods, width, block_size = struct.unpack_from(
        "<7I", toc, 20)
    require(header == 144 and stride == 12 and block_size == 65536 and
            u32(toc, 52) <= 1 and not toc[80] & ~9, "unsupported IoStore layout or flags")
    block_table = header + 22 * count
    method_table = block_table + stride * blocks
    require(0 < count <= 4096 and methods <= 16 and width <= 64 and
            method_table + methods * width <= len(toc), "invalid IoStore tables")
    codecs = [toc[i:i + width].split(b"\0")[0].lower()
              for i in range(method_table, method_table + methods * width, width or 1)]
    container_id = u64(toc, 56)
    decode = None
    total = 0
    with path.with_suffix(".ucas").open("rb") as stream:
        for i in range(count):
            key, index, kind = struct.unpack_from("<Q3sB", toc, header + 12 * i)
            if kind not in (2, 10):
                continue
            pos = header + 12 * count + 10 * i
            start = int.from_bytes(toc[pos:pos + 5], "big")
            length = int.from_bytes(toc[pos + 5:pos + 10], "big")
            total += length
            require(index == bytes(3) and start % block_size == 0 and
                    0 < length <= 16 * MIB and total <= 128 * MIB, "invalid chunk span")
            result = bytearray()
            for offset in range(start, start + length, block_size):
                n = offset // block_size
                require(n < blocks, "chunk outside compression table")
                pos = block_table + n * stride
                physical = int.from_bytes(toc[pos:pos + 5], "little")
                size = int.from_bytes(toc[pos + 5:pos + 8], "little")
                raw = int.from_bytes(toc[pos + 8:pos + 11], "little")
                codec = toc[pos + 11]
                require(0 < size <= block_size and raw == min(length - len(result), block_size),
                        "invalid compression block lengths")
                stream.seek(physical)
                data = stream.read(size)
                require(len(data) == size, "truncated UCAS")
                if codec:
                    require(codec <= len(codecs) and codecs[codec - 1] == b"oodle",
                            "unsupported compression method")
                    decode = decode or load_oodle(oodle)
                    data = decode(data, raw)
                require(len(data) == raw, "raw block length mismatch")
                result.extend(data)
            if kind == 10:
                require(container_id == key == u64(result, 0), "container ID mismatch")
            yield kind, key, result


def read_store(data):
    """Map package ID to serialized size, export/bundle counts, and dependencies."""
    count = u32(data, 8)
    require(u32(data, 12) == 0 and count == u32(data, 32) and 0 < count <= 4096,
            "unsupported container name batch or package count")
    start = 40 + 8 * count
    end = start + u32(data, start - 4)
    require(start + count * 32 <= end <= len(data), "invalid package store length")
    records = {}
    for i in range(count):
        key = u64(data, 36 + i * 8)
        pos = start + i * 32
        size, exports, bundles, entries, offset = struct.unpack_from("<QII8xII", data, pos)
        deps = pos + 24 + offset
        require(key not in records and deps + entries * 8 <= end and
                (not entries or deps >= start + count * 32), "invalid package store entry")
        ids = {u64(data, deps + 8 * j) for j in range(entries)}
        require(len(ids) == entries, "duplicate package dependency")
        records[key] = size & ((1 << 62) - 1), exports, bundles, ids
    return records


def read_names(data, start, size, count):
    pos, end = start, start + size
    names = []
    for _ in range(count):
        length = struct.unpack_from(">H", data, pos)[0]
        pos += 2
        wide = bool(length & 0x8000)
        if wide:
            pos += pos % 2
        stop = pos + (length & 0x7fff) * (2 if wide else 1)
        require(pos < stop <= end, "invalid name length")
        names.append(data[pos:stop].decode("utf-16le" if wide else "utf8"))
        pos = stop
    require(pos == end, "unparsed name map")
    return names


def fname(names, data, pos):
    index, number = struct.unpack_from("<II", data, pos)
    require(index < len(names), "invalid name index")
    return names[index] + (f"_{number - 1}" if number else "")


@dataclass
class Export:
    name: str
    size: int
    outer: int
    cls: int
    parent: int
    template: int
    public_id: int
    body: bytes = b""


@dataclass
class Package:
    path: str
    names: list
    imports: list
    exports: list
    bundles: int
    graph: dict

    def resolve(self, index):
        if index >> 62:
            return index
        require(index < len(self.exports), f"{self.path} invalid local export index")
        obj = self.exports[index]
        return obj.public_id if obj.public_id != NULL else obj.name

    def field_type(self, index):
        if index < 0:
            require(-index <= len(self.imports), "invalid field import")
            return self.imports[-index - 1]
        return self.resolve(index - 1) if index else NULL


def read_graph(data, pos, end, bundles):
    graph = {}
    count = u32(data, pos)
    pos += 4
    for _ in range(count):
        target, arcs = struct.unpack_from("<QI", data, pos)
        pos += 12
        require(target not in graph and pos + 8 * arcs <= end, "invalid external graph")
        links = list(struct.iter_unpack("<ii", data[pos:pos + 8 * arcs]))
        for source, dest in links:
            require(source >= -1 and 0 <= dest < bundles, "invalid local bundle edge")
        graph[target] = links
        pos += 8 * arcs
    require(pos == end, "unparsed graph data")
    return graph


def read_package(data):
    npos, nsize, hpos, hsize, imp, exp, cmd, graph, gsize = struct.unpack_from(
        "<9I", data, 24)
    require(64 <= npos <= npos + nsize <= hpos <= hpos + hsize <= imp <= exp <=
            cmd <= graph <= graph + gsize <= len(data) and hsize >= 16 and
            not (hsize % 8 or (exp - imp) % 8 or (cmd - exp) % 72 or (graph - cmd) % 8),
            "invalid Zen package sections")
    names = read_names(data, npos, nsize, hsize // 8 - 1)
    path = fname(names, data, 0)
    imports = [u64(data, pos) for pos in range(imp, exp, 8)]
    exports = [Export(fname(names, data, pos + 16), u64(data, pos + 8),
                      *struct.unpack_from("<5Q", data, pos + 24))
               for pos in range(exp, cmd, 72)]
    # Each export has one Create command and one Serialize command.
    bundles = (graph - cmd) // 8 - 2 * len(exports)
    require(0 < bundles <= 2 * len(exports), f"{path} invalid bundle count")
    size = 0
    for i in range(bundles):
        start, count = struct.unpack_from("<II", data, cmd + i * 8)
        require(start == size and count, f"{path} invalid bundle range")
        size += count
    require(size == len(exports) * 2, f"{path} incomplete bundles")
    pos = graph + gsize
    states = [0] * len(exports)
    for offset in range(cmd + 8 * bundles, graph, 8):
        index, operation = struct.unpack_from("<II", data, offset)
        require(index < len(exports) and operation < 2 and states[index] == operation,
                f"{path} invalid bundle command")
        states[index] += 1
        if operation:
            obj = exports[index]
            obj.body = data[pos:pos + obj.size]
            pos += obj.size
    require(pos == len(data), f"{path} export sizes disagree")
    return Package(path, names, imports, exports, bundles,
                   read_graph(data, graph, graph + gsize, bundles))


def read_archive(path, oodle=None):
    packages = {}
    store = None
    for kind, key, data in chunks(path, oodle):
        if kind == 10:
            require(store is None, "duplicate container header")
            store = read_store(data)
        else:
            require(key not in packages, "duplicate package")
            packages[key] = read_package(data), len(data)
    require(store and store.keys() == packages.keys(), "inconsistent package IDs")
    for key, (pkg, size) in packages.items():
        require(store[key] == (size, len(pkg.exports), pkg.bundles, set(pkg.graph)),
                f"{pkg.path} package store disagrees with Zen graph")
    return {key: pkg for key, (pkg, _) in packages.items()}


# FProperty subtypes used by the selected functions and configuration assets.
# Additional types need a tested payload layout before they can pass.
TYPE_INDICES = {
    "ClassProperty": 2, "ObjectProperty": 1, "StructProperty": 1, "ByteProperty": 1,
    "StrProperty": 0, "IntProperty": 0, "FloatProperty": 0, "NameProperty": 0,
    "BoolProperty": 0, "ArrayProperty": 0, "MapProperty": 0,
}


def read_field(pkg, data, pos, depth=0):
    kind = fname(pkg.names, data, pos)
    name = fname(pkg.names, data, pos + 8)
    require(depth < 5 and kind in TYPE_INDICES, f"unsupported field {kind} {name}")
    dimension, size, flags = struct.unpack_from("<IIQ", data, pos + 20)
    require(dimension and size and fname(pkg.names, data, pos + 38) == "None",
            f"unexpected field layout for {name}")
    pos += 47
    details = []
    if kind == "BoolProperty":
        details.append(data[pos:pos + 6].hex())
        pos += 6
    for _ in range(TYPE_INDICES[kind]):
        index = struct.unpack_from("<i", data, pos)[0]
        details.append(pkg.field_type(index))
        pos += 4
    for _ in range({"ArrayProperty": 1, "MapProperty": 2}.get(kind, 0)):
        child, pos = read_field(pkg, data, pos, depth + 1)
        details.append(child)
    require(pos <= len(data), "truncated property")
    return (name, kind, dimension, size, flags, details), pos


def signature(pkg, obj):
    """Read parameters, UDS fields, or PDA schema. Ignore implementation locals."""
    data = obj.body
    start = 0
    guid = ""
    if obj.cls == USER_STRUCT:
        require(fname(pkg.names, data, 0) == "Guid" and
                fname(pkg.names, data, 8) == "StructProperty" and
                fname(pkg.names, data, 24) == "Guid" and u32(data, 16) == 16 and
                data[48] == 0, "unsupported user struct header")
        guid = data[49:65].hex()
        start = 65
    require(fname(pkg.names, data, start) == "None" and
            u32(data, start + 8) == 0 and u32(data, start + 16) == 0,
            f"unsupported tagged properties or children in {obj.name}")
    pos = start + 24
    fields = []
    has_locals = False
    for _ in range(u32(data, start + 20)):
        field, pos = read_field(pkg, data, pos)
        if obj.cls != FUNCTION or field[4] & 0x80:  # CPF_Parm
            fields.append(field)
        else:
            has_locals = True
    flags = 0
    if obj.cls == FUNCTION:
        # UStruct serializes bytecode size followed by on-disk script size.
        pos += 8 + u32(data, pos + 4)
        require(pos + 12 == len(data), f"unsupported function trailer in {obj.name}")
        flags = u32(data, pos)
        require(has_locals or not flags & FUNC_HAS_DEFAULTS,
                f"unexpected local defaults flag in {obj.name}")
    return guid, flags, fields


def object_index(packages):
    result = {}
    paths = set()
    for key, pkg in packages.items():
        require(pkg.path.startswith("/") and pkg.path.casefold() not in paths,
                f"invalid or duplicate package path {pkg.path}")
        paths.add(pkg.path.casefold())
        for obj in pkg.exports:
            if obj.public_id == NULL:
                continue
            require(obj.public_id >> 62 == 2 and obj.public_id not in result,
                    f"invalid or duplicate global ID for {pkg.path}.{obj.name}")
            result[obj.public_id] = key, obj
    return result


def enum_values(pkg, data):
    # Localized display strings can change. Compare the serialized names and
    # numeric values used by config objects after the tagged display map.
    require(fname(pkg.names, data, 0) == "DisplayNameMap" and
            fname(pkg.names, data, 8) == "MapProperty" and data[40] == 0,
            "unsupported config enum header")
    pos = 41 + u32(data, 16)
    require(fname(pkg.names, data, pos) == "None" and u32(data, pos + 8) == 0,
            "unsupported config enum properties")
    count = u32(data, pos + 12)
    pos += 16
    require(pos + count * 16 + 1 == len(data), "unsupported config enum entries")
    return [(fname(pkg.names, data, k), u64(data, k + 8))
            for k in range(pos, pos + 16 * count, 16)]


def compare_object(before, expected, after, actual, notes=None):
    issues = []
    if expected.name != actual.name:
        issues.append("export name")
    for label in ("outer", "cls", "parent", "template"):
        if before.resolve(getattr(expected, label)) != after.resolve(getattr(actual, label)):
            issues.append(label)
    is_asset = expected.cls == BLUEPRINT and expected.name in (
        "PDA_ModConfig_C", "PDA_ModMetaData_C")
    if "cls" not in issues and (expected.cls in (FUNCTION, USER_STRUCT) or is_asset):
        left, right = signature(before, expected), signature(after, actual)
        for label, a, b in zip(("struct GUID", "function flags", "fields"), left, right):
            # UE4.26 KismetCompiler sets this for non-parameter locals requiring
            # initialization. Report it separately from the caller's contract.
            if label == "function flags" and (a ^ b) == FUNC_HAS_DEFAULTS:
                if notes is not None:
                    notes.append(f"{before.path}.{expected.name} differs in local initialization")
            elif a != b:
                issues.append(label)
    if expected.cls == actual.cls == USER_ENUM:
        if enum_values(before, expected.body) != enum_values(after, actual.body):
            issues.append("enum values")
    return issues


def additional_contracts(reference, affected):
    """Published interface, two loader calls, and nested types used in 1.005."""
    paths = {reference[key].path for key in affected}
    structs = "/FF7RML/ModLoaders/Structs/"
    extra = set()
    for pkg in reference.values():
        if pkg.path in paths and pkg.path == "/FF7RML/Interfaces/BPI_Mods":
            extra.update(obj.public_id for obj in pkg.exports if obj.cls == FUNCTION)
        if pkg.path in paths and pkg.path == "/FF7RML/FunctionLibs/BPFL_FF7RModLoader":
            extra.update(obj.public_id for obj in pkg.exports if obj.name == "GetModLoader")
        if pkg.path in paths and pkg.path == "/FF7RML/ModLoaders/BP_FF7RModLoader":
            extra.update(obj.public_id for obj in pkg.exports if obj.name == "GetModExports")
        if structs + "UDS_ModMetaData" in paths and pkg.path == structs + "UDS_Dependencies":
            extra.update(obj.public_id for obj in pkg.exports if obj.cls == USER_STRUCT)
        if structs + "UDS_ModConfigOption" in paths and pkg.path == "/FF7RML/Enums/UDE_ModConfigType":
            extra.update(obj.public_id for obj in pkg.exports if obj.cls == USER_ENUM)
    require(NULL not in extra, "non-public reference contract")
    return extra


def check(reference, provider, consumers):
    require(consumers, "at least one consumer is required")
    original = object_index(reference)
    candidate = object_index(provider)
    required = set()
    affected = set()
    errors = set()
    notes = []
    summaries = []
    deployed = provider.copy()
    for consumer in consumers:
        require(not consumer.keys() & (deployed.keys() | reference.keys()),
                "duplicate package ownership or embedded provider")
        deployed.update(consumer)
        imports = {g for pkg in consumer.values() for g in pkg.imports if g in original}
        keys = {original[g][0] for g in imports}
        require(keys, "consumer has no imports matching the reference")
        summaries.append({"imports": len(imports), "packages": len(keys)})
        required.update(imports)
        affected.update(keys)

    # Validate both directions of every edge whose endpoint was supplied.
    # An external source of -1 is a sentinel, never an explicit array index.
    provided = object_index(deployed)
    for pkg in deployed.values():
        for dep in pkg.imports:
            if dep in provided and provided[dep][0] not in pkg.graph:
                errors.add(f"{pkg.path} has no graph edge to {deployed[provided[dep][0]].path}")
        for key, arcs in pkg.graph.items():
            if key in deployed:
                target = deployed[key]
                for source, _ in arcs:
                    if source >= target.bundles:
                        errors.add(f"{pkg.path} needs {target.path} bundle {source}, "
                                   f"provider has {target.bundles}")
            elif key in reference:
                errors.add(f"missing package {reference[key].path}")

    extra = additional_contracts(reference, affected)
    for pkg in provider.values():
        for dep in pkg.imports:
            if dep in original and dep not in candidate:
                key, obj = original[dep]
                errors.add(f"{pkg.path} needs {reference[key].path}.{obj.name}")
    contracts = {}
    for public_id in sorted(required | extra):
        key, expected = original[public_id]
        before = reference[key]
        label = f"{before.path}.{expected.name}"
        contracts[f"{public_id:016X}"] = {
            "object": label, "package_id": f"{key:016X}",
            "direct": public_id in required, "present": public_id in candidate,
        }
        if public_id not in candidate:
            errors.add(f"missing export {label}")
            continue
        found_key, actual = candidate[public_id]
        after = provider[found_key]
        if key != found_key or before.path != after.path:
            errors.add(f"wrong package for {label}")
            continue
        try:
            issues = compare_object(before, expected, after, actual, notes)
        except (ValueError, struct.error) as exc:
            raise ValueError(f"{label} could not be compared: {exc}") from exc
        if issues:
            errors.add(f"{label} differs in {', '.join(issues)}")
    return {"consumers": summaries, "packages": len(affected), "imports": len(required),
            "present": len(required.intersection(candidate)),
            "additional_contracts": len(extra - required), "errors": sorted(errors),
            "contracts": contracts, "notes": notes}


def main(argv=None):
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--reference", type=Path, required=True, help="original provider .utoc")
    cli.add_argument("--provider", type=Path, required=True, help="candidate .utoc")
    cli.add_argument("--consumer", type=Path, action="append", required=True,
                     help="unchanged client .utoc, repeat for each client")
    cli.add_argument("--oodle", type=Path, help="absolute path to trusted local Oodle DLL")
    cli.add_argument("--json", action="store_true")
    args = cli.parse_args(argv)
    try:
        report = check(read_archive(args.reference, args.oodle),
                       read_archive(args.provider, args.oodle),
                       [read_archive(item, args.oodle) for item in args.consumer])
    except (ValueError, IndexError, OSError, AttributeError, struct.error) as exc:
        print(f"Blueprint preflight incomplete: {exc}", file=sys.stderr)
        return 2
    if args.json:
        print(json.dumps(report, indent=2))
    else:
        print(f"Provider exports present: {report['present']}/{report['imports']} "
              f"across {report['packages']} package(s). "
              f"Additional contracts: {report['additional_contracts']}.")
        for note in report["notes"]:
            print(f"Note: {note}")
        for issue in report["errors"]:
            print(issue)
        print("BLOCKED" if report["errors"] else "Static checks passed. Runtime unverified.")
    return int(bool(report["errors"]))


if __name__ == "__main__":
    sys.exit(main())
