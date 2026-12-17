"""Verify an isolated independent provider and emit a disabled group for reFramework."""
import argparse
import hashlib
import json
import re
import stat
import struct
from pathlib import Path

if __package__:
    from .check_blueprint_provider import check, read_archive, require
else:
    from check_blueprint_provider import check, read_archive, require


# Digest of the twelve descriptor and archive digests in the verified
# independent V8 group. No Reunion installation is needed for this set.
TESTED_GROUP = "8335ec4511f95d73fa24fe6001fe982a1dfdd8efeafc00c97215cb4bd997521d"
PLUGINS = ("FF7RML", "FF7RModToolsAPI", "PartyModMenu")


def inspect_plugin(root, name):
    plugin = root / name
    descriptor = plugin / (name + ".uplugin")
    require(not (plugin / "reFramework.json").exists(), "Remove duplicate host declarations")
    setup = json.loads(descriptor.read_text(encoding="utf-8-sig"))
    require(not setup.get("Modules"), "Expected content-only plugin")
    if name == "FF7RML":
        require(setup["FriendlyName"] == "reFramework experimental legacy provider",
                "Use only the independent compatibility provider")
    packs = plugin / "Content/Paks/WindowsNoEditor"
    tocs = list(packs.glob("*.utoc"))
    require(len(tocs) == 1 and len(list(packs.iterdir())) == 3, "Expected one archive trio")
    toc = tocs[0]
    paths = [descriptor, toc, toc.with_suffix(".pak"), toc.with_suffix(".ucas")]
    return toc, "".join(hashlib.sha256(file.read_bytes()).hexdigest() for file in paths)


def verify_ownership(end, inspected):
    """Match the runtime guard before creating a profile or starting Rebirth."""
    remaining = 200_000
    expected = {toc for toc, _ in inspected}
    reserved = set()

    def exports(toc):
        nonlocal remaining
        with toc.open("rb") as stream:
            h = stream.read(144)
            require(len(h) == 144 and h[:16] == b"-==--==--==--==-",
                    f"Invalid IoStore header in {toc}")
            size, count, _, stride = struct.unpack_from("<4I", h, 20)
            require((h[16] == 2 or (h[16] == 3 and struct.unpack_from("<I", h, 52)[0] == 1))
                    and not h[80] & ~9 and size == 144 and stride == 12
                    and 0 < count <= remaining and toc.stat().st_size >= size + count * 22,
                    f"Unsupported or oversized IoStore index in {toc}")
            remaining -= count
            raw = stream.read(count * stride)
            require(len(raw) == count * stride, f"Truncated IoStore index in {toc}")
            for key, kind in struct.iter_unpack("<Q3xB", raw):
                if key and kind == 2:
                    yield key

    def plain(path):
        attrs = getattr(path.lstat(), "st_file_attributes", 0)
        require(not path.is_symlink() and not attrs & stat.FILE_ATTRIBUTE_REPARSE_POINT,
                f"Cannot verify linked path {path}")

    for toc in expected:
        plain(toc)
        before = len(reserved)
        for key in exports(toc):
            require(key not in reserved, f"Duplicate party package {key:016X} in {toc}")
            reserved.add(key)
        require(len(reserved) > before, f"No package exports in {toc}")

    # Avoid following junctions, including on Python versions before 3.12.
    stock = re.compile(r"global\.utoc|pakchunk[0-9]+(?:optional)?-WindowsNoEditor\.utoc", re.I)
    pending = [(end / "Mods", 0)]
    paks = end / "Content/Paks"
    if paks.exists():
        pending.append((paks, 0))
    entries = 0
    while pending:
        folder, depth = pending.pop()
        plain(folder)
        for path in folder.iterdir():
            entries += 1
            require(depth <= 12 and entries <= 20_000, "Party ownership scan limit exceeded")
            plain(path)
            if path.is_dir():
                pending.append((path, depth + 1))
            elif path.suffix.lower() == ".utoc" and path not in expected:
                if folder == paks and stock.fullmatch(path.name):
                    continue
                for key in exports(path):
                    require(key not in reserved, f"Duplicate party package {key:016X} in {path}")
    return len(reserved)


def prepare(end, reference, codec, *, check_only=False):
    inspected = [inspect_plugin(end / "Mods", name) for name in PLUGINS]
    receipt = "".join(h for _, h in inspected).encode("ascii")
    if reference is None:
        require(hashlib.sha256(receipt).hexdigest() == TESTED_GROUP,
                "Unknown content set. Run the developer contract verifier for this version.")
        print("Matched the verified independent party profile.")
    else:
        validate(inspected, reference, codec)
    count = verify_ownership(end, inspected)
    require(inspected == [inspect_plugin(end / "Mods", name) for name in PLUGINS],
            "File changed during inspection")
    print(f"Verified independent ownership of {count} party packages.")
    if check_only:
        return
    folder = end / "Binaries/Win64/reFramework/Mods/PartyCompatibility"
    folder.mkdir(parents=True, exist_ok=False)
    manifest = {"schema": 2, "id": "reframework.party", "name": "Party Compatibility",
                "description": "Experimental independent host for Modded Command Menu and Party Mod Manager.",
                "management": {"type": "legacyParty"}}
    (folder / "contracts.sha256").write_bytes(receipt)
    (folder / "reFramework.json").write_text(json.dumps(manifest, indent=2), encoding="utf-8")
    print(f"Created disabled profile at {folder}")


def validate(inspected, reference, codec):
    provider, commands, party = [read_archive(path, codec) for path, _ in inspected]
    result = check(read_archive(reference, codec), provider, [commands, party])
    require(not result["errors"], "\n".join(result["errors"]))
    require(result["imports"] >= 31 and result["additional_contracts"] >= 17,
            "Expected the complete party and command menu import set")
    for name, packages, actor in (("FF7RModToolsAPI", commands, "BP_ModToolsAPISingleton"),
                                  ("PartyModMenu", party, "PartyModMenu_Singleton")):
        expected = {f"/{name}/{file}" for file in (actor, "MetaData/DA_ModConfig", "MetaData/DA_ModMetaData")}
        require(expected.issubset({p.path for p in packages.values()}), "Missing actor or metadata")
    print(f"Verified {result['imports']} direct and {result['additional_contracts']} additional contracts.")


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--end", type=Path, required=True)
    cli.add_argument("--reference", type=Path)
    cli.add_argument("--oodle", type=Path)
    cli.add_argument("--check-only", action="store_true",
                     help="Check the installed archive set without creating a profile")
    args = cli.parse_args()
    prepare(args.end, args.reference, args.oodle, check_only=args.check_only)
