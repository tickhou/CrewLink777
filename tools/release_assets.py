"""Stage and validate one source archive, plugin builds, FO station and optional UI demo."""
from hashlib import sha256
from pathlib import Path
import argparse
import subprocess
import shutil
from zipfile import ZipFile
import json
from package_release import DIST, ROOT, TAG

BASE = "CrewLink777-" + TAG
PLUGINS = {BASE + ".zip": {"mac_x64", "win_x64"},
           BASE + "-Windows-x64.zip": {"win_x64"},
           BASE + "-macOS-Universal.zip": {"mac_x64"}}
FO = "CrewLink777-FO-v1.1-alpha.2.zip"
SRC = BASE + "-source.zip"
MOVIE = BASE + "-demo.mp4"
NAMES = set(PLUGINS) | {FO, SRC}


def require(value, message):
    if not value:
        raise SystemExit(message)


def hash_file(path):
    return sha256(path.read_bytes()).hexdigest()


def archive():
    return subprocess.check_output(["git", "archive", "--format=zip", "--prefix=CrewLink777/", "HEAD"], cwd=ROOT)


def stage(folder, demo):
    folder.mkdir(parents=True, exist_ok=True)
    for name in NAMES | {MOVIE, "SHA256SUMS"}:
        require(not (folder / name).is_symlink(), "Refusing release symlinks")
    for name in set(PLUGINS) | {FO}:
        shutil.copy2(DIST / name, folder / name)
    (folder / SRC).write_bytes(archive())
    names = set(NAMES)
    if demo:
        require(demo.read_bytes()[4:8] == b"ftyp", "The preview must be an MP4")
        shutil.copy2(demo, folder / MOVIE)
        names.add(MOVIE)
    (folder / "SHA256SUMS").write_text("".join(
        hash_file(folder / n) + "  " + n + "\n" for n in sorted(names)), encoding="ascii")


def check(folder):
    names = set(NAMES)
    if (folder / MOVIE).is_file():
        names.add(MOVIE)
    require(all(not p.is_symlink() for p in folder.iterdir()), "Refusing release symlinks")
    require({p.name for p in folder.iterdir() if p.name != ".DS_Store"} == names | {"SHA256SUMS"},
            "Only release assets may be staged here.")
    sums = "".join(hash_file(folder / n) + "  " + n + "\n" for n in sorted(names))
    require((folder / "SHA256SUMS").read_text(encoding="ascii") == sums, "Release hashes differ.")
    require((folder / SRC).read_bytes() == archive(), "Source differs from HEAD")
    for name in sorted(NAMES):
        if name != SRC:
            require(hash_file(folder / name) == hash_file(DIST / name), "Stale build: " + name)
        with ZipFile(folder / name) as z:
            require(not z.testzip() and len(z.namelist()) == len(set(z.namelist())), name)
            for p in z.namelist():
                require(not p.startswith("/") and ".." not in Path(p).parts and "\\" not in p, p)
                require(not p.endswith((".acf", ".obj", ".log", ".fms", ".ini", ".env", ".key")), p)
            if name == FO:
                require(set(z.namelist()) == {"CrewLink777-FO.html", "FO-Address-Mac.command", "README.md", "LICENSE"}, name)
            if name not in PLUGINS:
                continue
            hashes = json.loads(z.read("plugins.json"))
            require(set(hashes) == PLUGINS[name], "Unexpected architecture")
            actual = {p for p in z.namelist() if p.endswith(".xpl")}
            require(actual == {"CrewLink777/" + a + "/CrewLink777.xpl" for a in hashes}, name)
            for arch, digest in hashes.items():
                path = "CrewLink777/" + arch + "/CrewLink777.xpl"
                require(sha256(z.read(path)).hexdigest() == digest == hash_file(DIST / path), path)
    print("Verified", len(names), "release files and SHA256SUMS against HEAD and local builds.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=["stage", "check"])
    parser.add_argument("folder", type=Path)
    parser.add_argument("--demo", type=Path)
    opts = parser.parse_args()
    if opts.action == "stage":
        stage(opts.folder, opts.demo)
    check(opts.folder)
