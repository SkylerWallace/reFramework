"""Build an offline reference from a local Rebirth installation (Windows x64)."""
import argparse
import base64
import ctypes
import io
import json
from pathlib import Path
import re
import struct

from PIL import Image
from icon_catalog import render

DOCS = Path(__file__).resolve().parents[1] / "docs"


def packages(paks, wanted):
    """Read the directory index of UE4.26 IoStore containers without mounting them."""
    for path in sorted(paks.glob("pakchunk*-WindowsNoEditor.utoc")):
        data = path.read_bytes()
        if not any((key + ".uasset").encode() in data for key in wanted):
            continue
        if data[:16] != b"-==--==--==--==-" or data[16] != 2 or data[80] & 6:
            raise ValueError(f"Unsupported container {path.name}")
        header, count, blocks, stride, codecs, width, block_size = struct.unpack_from("<7I", data, 20)
        if header != 144 or stride != 12 or block_size != 65536:
            raise ValueError(f"Unexpected index layout in {path.name}")
        block_table = header + count * 22
        cursor = block_table + blocks * stride + codecs * width

        def take(fmt):
            nonlocal cursor
            value = struct.unpack_from(fmt, data, cursor)
            cursor += struct.calcsize(fmt)
            return value

        def string():
            length, = take("<I")
            return take(f"<{length}s")[0].rstrip(b"\0").decode()

        mount = string()
        dirs = [take("<4I") for _ in range(take("<I")[0])]
        files = [take("<3I") for _ in range(take("<I")[0])]
        names = [string() for _ in range(take("<I")[0])]

        def walk(index, prefix):
            name, child, _, entry = dirs[index]
            if index:
                prefix += names[name] + "/"
            while entry < len(files):
                n, entry, chunk = files[entry]
                if names[n].endswith(".uasset") and names[n][:-7] in wanted:
                    key = (prefix + names[n][:-7]).replace("../../../End/Content/", "/Game/")
                    pos = header + 12 * count + 10 * chunk
                    offset = int.from_bytes(data[pos:pos+5], "big")
                    size = int.from_bytes(data[pos+5:pos+10], "big")
                    if offset % block_size or size > 16 * 1024 * 1024:
                        raise ValueError(f"Unsupported package {key}")
                    start = block_table + (offset // block_size) * stride
                    yield key, (path.with_suffix(".ucas"), size,
                                data[start:start + ((size + block_size - 1) // block_size) * stride])
            while child < len(dirs):
                yield from walk(child, prefix)
                child = dirs[child][2]

        yield from walk(0, mount)


def read_package(package, decode):
    path, size, blocks = package
    result = bytearray()
    with path.open("rb") as f:
        for offset in range(0, len(blocks), 12):
            b = blocks[offset:offset+12]
            f.seek(int.from_bytes(b[:5], "little"))
            packed = int.from_bytes(b[5:8], "little")
            length = int.from_bytes(b[8:11], "little")
            if not 0 < length <= 65536 or not 0 < packed <= 65536:
                raise ValueError("Unexpected block length")
            raw = f.read(packed)
            if len(raw) != packed:
                raise ValueError(f"Short read from {path.name}")
            if b[11]:
                buf = ctypes.create_string_buffer(length)
                if b[11] != 1 or decode(raw, packed, buf, length, 1, 0, 0, None, 0, None, None, None, 0, 3) != length:
                    raise ValueError(f"Cannot decode {path.name}")
                raw = buf.raw
            result.extend(raw)
    if len(result) < size:
        raise ValueError(f"Incomplete package in {path.name}")
    return bytes(result[:size])


def texture(raw):
    marker = raw.rfind(b"PF_", 0, 1500)
    if marker < 16:
        raise ValueError("Missing texture format")
    w, h, _, length = struct.unpack_from("<4I", raw, marker-16)
    fmt = raw[marker:marker+length-1]
    codec = {b"PF_BC7": (7, "BC7"), b"PF_DXT5": (3,)}[fmt]
    start = marker + length + 32
    if not (0 < w <= 4096 and 0 < h <= 4096 and start + w*h <= len(raw)):
        raise ValueError("Unexpected atlas dimensions")
    return Image.frombytes("RGBA", (w, h), raw[start:start+w*h], "bcn", codec)


def preview(data, paks, decode):
    wanted = {row[field] for row in data for field in ("a", "n")}
    index = dict(packages(paks, wanted))
    sheet = Image.new("RGBA", (32*64, ((len(data)+31)//32)*64))
    for atlas in sorted({row["a"] for row in data}):
        image = None
        for i, row in enumerate(data):
            if row["a"] != atlas:
                continue
            sprite = read_package(index[row["p"]], decode)
            refs = [p.decode() for p in re.findall(rb"/Game/[\w/]+", sprite)
                    if p.endswith(("/"+atlas).encode())]
            if len(refs) != 1 or b"BakedSourceUV" not in sprite:
                raise ValueError(f"Sprite layout changed for {row['n']}")
            if image is None:
                image = texture(read_package(index[refs[0]], decode))
                source = refs[0]
            vertices = list(struct.iter_unpack("<4f", sprite[-100:-4]))
            box = tuple(round(fn(v[j+2] for v in vertices)*image.size[j])
                        for fn in (min, max) for j in (0, 1))
            if (source != refs[0] or box[2]-box[0] != row["w"] or box[3]-box[1] != row["h"]
                    or min(box) < 0 or box[2] > image.width or box[3] > image.height):
                raise ValueError(f"Atlas changed for {row['n']}")
            tile = image.crop(box)
            scale = 58/max(tile.size)
            w, h = [max(1, round(x*scale)) for x in tile.size]
            sheet.paste(tile.resize((w, h), Image.Resampling.LANCZOS),
                        (i%32*64+(64-w)//2, i//32*64+(64-h)//2))
    buf = io.BytesIO()
    sheet.save(buf, format="PNG")
    return base64.b64encode(buf.getvalue()).decode()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path, help="Rebirth installation folder")
    parser.add_argument("oodle", type=Path, help="Trusted local 64-bit Oodle DLL")
    parser.add_argument("output", type=Path, help="New local HTML file")
    args = parser.parse_args()
    data = json.loads((DOCS/"NativeIcons.json").read_text(encoding="utf-8"))
    dll = ctypes.CDLL(str(args.oodle.resolve(strict=True)))
    art = preview(data, args.game/"End/Content/Paks", dll.OodleLZ_Decompress)
    with args.output.open("x", encoding="utf-8") as f:
        f.write(render(data, art))


if __name__ == "__main__":
    main()
