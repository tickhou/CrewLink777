"""Install a single verified binary from an extracted CrewLink release into a chosen sim."""
import argparse
from datetime import datetime
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ARCH = {"darwin": "mac_x64", "win32": "win_x64"}
NAME = "CrewLink777.xpl"
HERE = Path(__file__).resolve().parent


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def stopped():
    if sys.platform == "darwin":
        result = subprocess.run(["/usr/bin/pgrep", "-ix", "X-Plane"], capture_output=True)
        if result.returncode == 1:
            return
    elif sys.platform == "win32":
        result = subprocess.run(["tasklist.exe", "/FI", "IMAGENAME eq X-Plane.exe", "/FO", "CSV"],
                                capture_output=True)
        if result.returncode == 0 and b"x-plane.exe" not in result.stdout.lower():
            return
    raise RuntimeError("Quit X-Plane first. Could not confirm that it is closed.")


def safe(root, path):
    if path.resolve() != path or not root in path.parents:
        raise RuntimeError("Refusing a redirected path: " + str(path))
    return path


def deploy(root, source, arch, expected, check=stopped):
    check()
    root = root.expanduser().resolve(strict=True)
    plugins = safe(root, root / "Resources" / "plugins")
    if not plugins.is_dir() or not (root / ("X-Plane.app" if arch == "mac_x64" else "X-Plane.exe")).exists():
        raise RuntimeError("Select the X-Plane root folder, not the plugins folder.")
    if source.is_symlink() or not source.is_file() or digest(source) != expected:
        raise RuntimeError("Missing or changed plugin. Extract a fresh copy of the release.")
    target = safe(root, plugins / "CrewLink777" / arch / NAME)
    old = digest(target) if target.exists() else None
    if old == expected:
        print("Already installed and verified.")
        return None
    backup = None
    if old:
        folder = safe(root, root / "CrewLink777-backups" / datetime.now().strftime("%Y%m%d-%H%M%S-%f") / arch)
        folder.mkdir(mode=0o700, parents=True, exist_ok=False)
        backup = folder / NAME
        shutil.copy2(target, backup)
        if digest(backup) != old:
            raise RuntimeError("Backup failed verification. No plugin replaced.")
        (folder / "SHA256").write_text(old + "\n", encoding="ascii")
        print("Backup:", folder)
    target.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=target.parent, prefix=".crewlink-") as stage:
        tmp = Path(stage) / "new.xpl"
        shutil.copy2(source, tmp)
        if digest(tmp) != expected:
            raise RuntimeError("Staging failed verification.")
        if sys.platform == "darwin" and arch == "mac_x64" and check is stopped:
            subprocess.run(["/usr/bin/codesign", "--verify", "--strict", "--all-architectures", str(tmp)], check=True)
        check()
        if (digest(safe(root, target)) if target.exists() else None) != old or target.is_symlink():
            raise RuntimeError("Installed plugin changed. Stopping.")
        os.replace(tmp, target)
        try:
            if digest(target) != expected:
                raise RuntimeError("Final verification failed.")
        except BaseException:
            if backup:
                shutil.copy2(backup, tmp)
                os.replace(tmp, target)
            else:
                target.unlink()
            raise
    print("Verified:", target)
    return backup


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path, nargs="?")
    parser.add_argument("--restore", type=Path, metavar="BACKUP_FOLDER")
    args = parser.parse_args()
    arch = ARCH.get(sys.platform)
    if not arch:
        raise RuntimeError("This release supports macOS and Windows x64.")
    if args.root is None:
        raw = input("X-Plane installation folder / 输入或拖入 X-Plane 根目录: ").strip().strip('"').strip("'")
        if not raw:
            return
        args.root = Path(raw.replace("\\ ", " ") if sys.platform == "darwin" else raw)
    if args.restore:
        root = args.root.expanduser().resolve(strict=True)
        folder = args.restore.expanduser().resolve(strict=True)
        if folder.parent.parent != root / "CrewLink777-backups" or folder.name != arch:
            raise RuntimeError("Choose a matching backup from this simulator.")
        source = folder / NAME
        expected = (folder / "SHA256").read_text(encoding="ascii").strip()
    else:
        source = HERE / "CrewLink777" / arch / NAME
        expected = json.loads((HERE / "plugins.json").read_text(encoding="ascii")).get(arch)
    deploy(args.root, source, arch, expected)


if __name__ == "__main__":
    try:
        main()
    except (RuntimeError, OSError, subprocess.CalledProcessError, ValueError) as error:
        raise SystemExit(str(error))
