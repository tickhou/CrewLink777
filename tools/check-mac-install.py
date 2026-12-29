"""Verify local CrewLink installations against a trusted build without launching X-Plane."""
import argparse
from pathlib import Path
import subprocess
import tempfile

PROJECT = Path(__file__).resolve().parents[1]
PLUGIN = Path("CrewLink777/mac_x64/CrewLink777.xpl")


def output(*args):
    return subprocess.check_output(args, text=True).split()


def check(root, probe, work):
    xp = root / "X-Plane.app/Contents"
    plugins = root / "Resources/plugins"
    installed = plugins / PLUGIN
    if installed.read_bytes() != (PROJECT / "dist" / PLUGIN).read_bytes():
        raise SystemExit(f"{root.name} differs from this build. Skipping load.")
    subprocess.run(["codesign", "--verify", "--strict", "--all-architectures", installed], check=True)
    framework = plugins / "XPLM.framework"
    # Mirror @executable_path relative to the probe, without touching either app.
    local = work / "Resources/plugins"
    local.mkdir(parents=True)
    (local / "XPLM.framework").symlink_to(framework, target_is_directory=True)
    contents = work / "Probe.app/Contents"
    (contents / "MacOS").mkdir(parents=True)
    if (xp / "Frameworks").is_dir():
        (contents / "Frameworks").symlink_to(xp / "Frameworks", target_is_directory=True)
    exe = contents / "MacOS/check"
    exe.write_bytes(probe.read_bytes())
    exe.chmod(0o700)
    for arch in output("lipo", "-archs", xp / "MacOS/X-Plane"):
        imports = {s for s in output("nm", "-arch", arch, "-uj", installed) if s.startswith("_XPLM")}
        exports = set(output("nm", "-arch", arch, "-gjU", framework / "XPLM"))
        if not imports or imports - exports:
            raise SystemExit(f"{root.name} {arch} XPLM check failed {sorted(imports - exports)}")
        subprocess.run(["/usr/bin/arch", "-" + arch, exe, installed], check=True, timeout=25)
        print(f"{root.name} {arch} passed, {len(imports)} XPLM imports and 5 entry points")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("roots", type=Path, nargs="+", help="Trusted X-Plane installation directories")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="crewlink-load-") as temp:
        probe = Path(temp) / "check"
        subprocess.run(["clang", "-arch", "arm64", "-arch", "x86_64", PROJECT / "tests/macos_load.c",
                        "-Wl,-rpath,@executable_path/../Frameworks", "-o", probe], check=True)
        for index, root in enumerate(args.roots):
            check(root.resolve(), probe, Path(temp) / str(index))
