"""Check candidate source files locally. Report file names and categories only."""
import hashlib
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]

# Only reviewed images can cross the binary check. A new image, even
# under the same name, needs review for paths, personal data, and overlays.
REVIEWED_IMAGES = {
    "docs/screenshots/mods.png": "63ea622d151e4f10923c9845c4e87041402e9d850fedc9a9f8b61c51ca4945cd",
    "docs/screenshots/live-mods.png": "aa4dd104bf28bf4b410d391349fda3c1a4527053921197aecba35447e21bbba5",
    "docs/screenshots/profiles.png": "6264155dc013ba300be3c88e3435eb83fb4e30b4435b50afb58af6b0554f909b",
    "docs/screenshots/load-order.png": "dd35558fff497250ae97347d3851ae4ab7f93d1286f9126119636a6afce9bd63",
    "docs/screenshots/compatibility.png": "e91ddb9f019afff5a3d2b08ff0a07aee1744bf52729408ca5cc1f86e9ca9eed4",
    "docs/screenshots/search-filter.png": "c3df60cb116fc673e3e1174238104e9ef2a3361a0c92eef5160830fb38b14dbc",
    ".github/assets/banner.png": "0e81180722e1fda843723dc6eb215b925807ec04303a4a998548da5815ebdb51",
    ".github/assets/hero.png": "00d93228458a549b3a782209cdbca0e473355cbf24010d0fea47be83e6fd4b58",
    "examples/AtlasCamera/banner.png": "aa6edd74b63fcdecdcd852adc210d6583fe02d78936dc11a2b7d1b3824fafc1b",
    "docs/screenshots/options.jpg": "95abd70b1c6223c4873cc0f6fc49177c0cd94ef2dacfb7ffe3c14efc6456b538",
    "docs/screenshots/profiles.jpg": "272d8a4e3953f0a670dbba97c85053acca75c9a784f89c7aa9a8a2a5bb333b86",
    "docs/screenshots/load-order.jpg": "6de7c2ddd0c35ff34df850a9ac1e2fd2e7fdc002315e2b485a860f71995d29b1",
    "docs/screenshots/compatibility-104.jpg": "f5f85a8aa1b7f04f6d9e33b23a999a3dbdab00fab25011f57f1496abe862c94c",
    "docs/screenshots/outfit-editor.jpg": "dafc531328e04c815d228e2168224b73d72726f42b548267cf20929803fa2968",
}

PRIVATE_SUFFIXES = {
    ".dll", ".exe", ".asi", ".pdb", ".obj", ".lib", ".dmp", ".log", ".zip",
    ".7z", ".rar", ".pak", ".utoc", ".ucas", ".uasset", ".umap", ".sav",
    ".pem", ".pfx", ".key", ".outfits",
}
PATTERNS = {
    "local user path": rb"(?i)(?:[a-z]:[\\/]+users|/home|/Users)[\\/]+[^\\/\s]+[\\/]",
    "Steam account number": rb"(?<!\d)7656119\d{10}(?!\d)",
    "private key": rb"-----BEGIN (?:[A-Z0-9]+ )*PRIVATE KEY-----",
    "GitHub token": rb"(?:gh[pousr]_[A-Za-z0-9]{36,}|github_pat_[A-Za-z0-9_]{60,})",
    "URL credentials": rb"https?://[^/\s:@]+:[^/\s@]+@",
    "embedded image": rb"(?:iVBORw0KGgo|/9j/)[A-Za-z0-9+/]{120,}",
}


def findings(path, content):
    if (path.suffix.lower() in PRIVATE_SUFFIXES or path.name.lower().startswith(".env")
            or path.name in {"reFramework.state.json", "reFramework.library.txt", "retroFITS.ini"}):
        yield "private file or build output"
    if content.startswith(b"MZ") or content.startswith(b"PK\x03\x04"):
        yield "binary or archive signature"
    expected = REVIEWED_IMAGES.get(path.as_posix())
    if expected:
        if hashlib.sha256(content).hexdigest() != expected:
            yield "image changed since review"
    elif b"\0" in content or path.suffix.lower() in {".png", ".jpg", ".jpeg"}:
        yield "unexpected binary content"
    for reason, pattern in PATTERNS.items():
        if re.search(pattern, content):
            yield reason


def main():
    # Include pending additions before the release tree is committed.
    files = subprocess.check_output(
        ["git", "ls-files", "--cached", "--others", "--exclude-standard", "-z"], cwd=ROOT)
    paths = {Path(name.decode("utf-8")) for name in files.split(b"\0") if name}
    failed = False
    for path in sorted(paths):
        source = ROOT / path
        if source.is_symlink() or not source.is_file():
            print(f"{path}: non-regular or missing file")
            failed = True
            continue
        for reason in findings(path, source.read_bytes()):
            print(f"{path}: {reason}")
            failed = True
    print(f"Checked {len(paths)} candidate files. History and GitHub assets require separate review.")
    if not any((ROOT / name).is_file() for name in ("LICENSE", "LICENSE.md", "LICENSE.txt")):
        print("Review required: no project license file at the root.")
    return int(failed)


if __name__ == "__main__":
    sys.exit(main())
