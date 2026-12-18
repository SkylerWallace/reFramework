"""Build tested player, author, and optional update packages on Windows. Never upload, tag, or edit a game."""
import argparse
import hashlib
import os
from pathlib import Path, PurePosixPath
import posixpath
import re
import shutil
import subprocess
import tempfile
import zipfile


ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "build"
PROXY = "D3DCompiler_43.dll"
HOST = "reFrameworkHost.exe"
CHECKER = "reFrameworkCheck.exe"
NOTICE = "ThirdPartyNotices.txt"
UPDATER = "reFrameworkUpdater.exe"
PLAYER = {PROXY: BUILD / "DllOnly" / PROXY}
COMPANION = {UPDATER: BUILD / "Updater" / UPDATER}
BIN = "End/Binaries/Win64/"
DIRECTORIES = ("End/", "End/Binaries/", BIN)
SHELL = shutil.which("pwsh") or "powershell.exe"


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def check_imports(report):
    # dumpbin emits a single DLL name on each import line, even on localized systems.
    system = {"bcrypt.dll", "comctl32.dll", "dbghelp.dll", "kernel32.dll",
              "oleaut32.dll", "version.dll", "winhttp.dll", "shell32.dll", "user32.dll"}
    names = re.findall(r"^\s*([^\s]+\.dll)\s*$", report.lower(), re.MULTILINE)
    unexpected = {name for name in names if name not in system and not name.startswith("api-ms-win-")}
    if not names or unexpected:
        raise ValueError(f"Review native dependencies: {sorted(unexpected) or 'missing report'}")


def check_guide_links(kit):
    files = set(kit.namelist())
    for page in sorted(files):
        if not page.endswith(".md"):
            continue
        for link in re.findall(r"\]\(([^ )\n]+)\)", kit.read(page).decode("utf-8")):
            path = link.partition("#")[0]
            if not path or path.startswith(("https://", "http://", "mailto:")):
                continue
            target = posixpath.normpath(posixpath.join(posixpath.dirname(page), path))
            if target not in files and not any(name.startswith(target + "/") for name in files):
                raise ValueError(f"Missing offline resource in {page}: {link}")


def write_player(path, files):
    with zipfile.ZipFile(path, "x", zipfile.ZIP_STORED) as archive:
        # Vortex detects a game-root package by its explicit End directory.
        for folder in DIRECTORIES:
            archive.writestr(folder, b"")
        for name, source in files.items():
            archive.write(source, BIN + name)
    verify_archive(path, {BIN + name: source for name, source in files.items()},
                   directories=DIRECTORIES)


def write_player_downloads(stage):
    package = stage / "reLink.zip"
    write_player(package, PLAYER)
    # Installed updaters and the signing tool use this exact asset name.
    legacy = stage / "reFramework.zip"
    shutil.copyfile(package, legacy)
    if digest(legacy) != digest(package):
        raise ValueError("Legacy player download differs from reLink.zip")
    return package, legacy


def verify_archive(path, expected, author=False, directories=()):
    with zipfile.ZipFile(path) as archive:
        # ZipInfo.filename normalizes backslashes on Windows and truncates
        # at NUL. Check the original entry before trusting the normalized key.
        names = [entry.orig_filename for entry in archive.infolist()]
        if len(set(name.casefold() for name in names)) != len(names):
            raise ValueError("Duplicate ZIP entry")
        for name in names:
            if name in directories and not archive.getinfo(name).file_size:
                continue
            path_in_zip = PurePosixPath(name)
            if ("\0" in name or path_in_zip.is_absolute() or ".." in path_in_zip.parts or
                    "\\" in name or ":" in name or path_in_zip.as_posix() != name):
                raise ValueError(f"Unexpected archive path: {name}")
        if not author and set(names) != set(expected).union(directories):
            raise ValueError("Package must contain exactly the expected files")
        for name, source in expected.items():
            if archive.read(name) != source.read_bytes():
                raise ValueError(f"Build mismatch: {name}")
        if archive.testzip():
            raise ValueError(f"ZIP integrity failure: {path.name}")
        if author:
            for name in names:
                if name != CHECKER and name.lower().endswith((".exe", ".dll", ".asi", ".pak", ".utoc", ".ucas")):
                    raise ValueError(f"Unexpected author kit binary: {name}")
            if "docs/IconBrowser.html" in names:
                catalog = archive.read("docs/IconBrowser.html")
                if b"const sheet='';" not in catalog or b"iVBORw0KGgo" in catalog:
                    raise ValueError("Local icon artwork in author kit")
            check_guide_links(archive)


def check_install(game, package, previous):
    """Exercise real ZIPs through the normal installer, without launching any binary."""
    binary = game / "End/Binaries/Win64"
    binary.mkdir(parents=True)
    (game / "End/Content/Paks").mkdir(parents=True)
    protected = [NOTICE, "ff7rebirth_.exe", "retroFITS.outfits", "reFramework/Mods/Keep/settings.json",
                 "reFramework/Data/Profiles/Default/Local/mod-Keep/values.json"]
    for name in protected:
        path = binary / name
        path.parent.mkdir(exist_ok=True, parents=True)
        path.write_bytes(name.encode())

    def run(expected, *args):
        output = subprocess.check_output(
            [SHELL, "-NoProfile", "-NonInteractive", "-File", ROOT / "tools/Manage-Install.ps1",
             "-GameRoot", game, *args], text=True, timeout=60)
        for name in protected:
            if (binary / name).read_bytes() != name.encode():
                raise ValueError(f"Installer modified {name}")
        for name in (PROXY, HOST, "reFramework.dll"):
            path = binary / name
            if (path.read_bytes() if path.exists() else None) != expected.get(name):
                raise ValueError(f"Wrong installed state: {name}")
        if "-Rollback" not in args:
            return re.search(r"Recovery ID ([a-f0-9]{32})", output)[1]

    current = {PROXY: PLAYER[PROXY].read_bytes()}
    if previous:
        with zipfile.ZipFile(previous) as old:
            prefix = BIN if BIN + PROXY in old.namelist() else ""
            before = {name: old.read(prefix + name) for name in (PROXY, HOST, "reFramework.dll")
                      if prefix + name in old.namelist()}
        run(before, "-Package", previous)
        transaction = run(current, "-InstalledPackage", previous, "-Package", package)
        run(before, "-Rollback", transaction)
        run({}, "-Remove", "-InstalledPackage", previous)
    run(current, "-Package", package)
    removal = run({}, "-Remove", "-InstalledPackage", package)
    run(current, "-Rollback", removal)
    run({}, "-Remove", "-InstalledPackage", package)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("version", help="Artifact label, e.g. 1.1.0")
    parser.add_argument("--previous", type=Path, help="Trusted earlier standalone ZIP for upgrade checks")
    parser.add_argument("--update-key", type=Path, help="External P-256 signing key for a stable release")
    args = parser.parse_args()
    if not re.fullmatch(r"\d+\.\d+\.\d+(?:-[a-zA-Z0-9]+(?:\.[a-zA-Z0-9]+)*)?", args.version):
        parser.error("Use a numeric version with an optional prerelease suffix")
    prefix = f"reLink-{args.version}"
    target = BUILD / "packages" / prefix
    if target.exists():
        parser.error(f"Output already exists: {target}")
    if args.previous and not args.previous.is_file():
        parser.error("Missing previous standalone ZIP")
    # Build once, test those exact binaries, stage privately, and promote only on success.
    env = os.environ.copy()
    env["RF_FILE_VERSION"] = args.version
    env.pop("RF_UPDATE_CONFIG", None)
    updater = ROOT / "tools/update.cjs"
    key = args.update_key
    if key:
        key = key.resolve(strict=True)
        if not key.is_file() or ROOT in key.parents:
            parser.error("Keep the private signing key outside the checkout")
        if "-" in args.version:
            parser.error("Only stable releases can use --update-key")
    BUILD.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=BUILD) as cfg:
        if key:
            header = Path(cfg) / "release.h"
            subprocess.run(["node", updater, "config", key, args.version, header], check=True)
            env["RF_UPDATE_CONFIG"] = str(header)
        checks = [str(ROOT / "TestBatch.cmd")]
        if key:
            checks.append("--rehearse-updates")
        subprocess.run(checks, cwd=ROOT, check=True, env=env)
    for name in (PROXY, HOST, CHECKER):
        check_imports((BUILD / (name + ".imports")).read_text(errors="replace"))
    report = (BUILD / "DllOnly" / (PROXY + ".imports")).read_text()
    check_imports(report)
    if "winhttp" in report.lower() or HOST.encode("utf-16le") in PLAYER[PROXY].read_bytes():
        raise ValueError("Unexpected deployment host or network dependency in the player DLL")
    notices = (ROOT / NOTICE).read_bytes()
    if not notices or notices not in PLAYER[PROXY].read_bytes():
        raise ValueError("Missing or outdated notices in the player DLL")
    target.parent.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=target.parent) as temp:
        stage = Path(temp) / "assets"
        stage.mkdir()
        package, legacy = write_player_downloads(stage)
        kit = stage / (prefix + "-AuthorKit.zip")
        subprocess.run([SHELL, "-NoProfile", "-NonInteractive", "-File", ROOT / "tools/Build-AuthorKit.ps1",
                        "-OutputFile", kit], check=True)
        verify_archive(kit, {CHECKER: BUILD / CHECKER, NOTICE: ROOT / NOTICE,
                             "README.md": ROOT / "AuthorGuide.md", "sdk/SettingsPage.h": ROOT / "sdk/SettingsPage.h"},
                       author=True)
        check_install(Path(temp) / "Game copy", package, args.previous)
        assets = [package, legacy, kit]
        if key:
            check_imports((BUILD / "Updater" / (UPDATER + ".imports")).read_text())
            companion = stage / (prefix + "-Updater.zip")
            write_player(companion, COMPANION)
            assets.append(companion)
            extension = Path(temp) / "reframework-updates"
            subprocess.run(["node", updater, "extension", key, args.version, extension], check=True)
            bridge = stage / (prefix + "-VortexExtension.zip")
            contents = {name: extension / name for name in ("index.js", "info.json", "public.pem")}
            contents["LICENSE"] = ROOT / "LICENSE"
            with zipfile.ZipFile(bridge, "x", zipfile.ZIP_DEFLATED) as archive:
                for name, source in contents.items():
                    archive.write(source, name)
            verify_archive(bridge, contents)
            subprocess.run(["node", updater, "sign", key, args.version, stage], check=True)
            assets.extend([bridge, stage / "reFramework.update"])
        sums = "".join(f"{digest(file)}  {file.name}\n" for file in assets)
        (stage / "SHA256SUMS.txt").write_text(sums, encoding="ascii")
        stage.rename(target)
    print(f"Verified local packages in {target}\n{sums}")


if __name__ == "__main__":
    main()
