"""Bundle only approved release files. Run through tools/package.sh after tools/build.sh."""
from hashlib import sha256
from pathlib import Path
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED
import json

TAG = "v0.17.0-alpha.1"
ROOT = Path(__file__).resolve().parents[1]
DIST = ROOT / "dist"
BASE = (
    "README.md LICENSE CHANGELOG.md CONTRIBUTING.md THIRD_PARTY.md "
    "third_party/monocypher/LICENCE.md docs/XPLM-LICENSE.txt "
    "docs/aircraft.md docs/build.md docs/privacy.md docs/verification.md "
    "docs/compatibility-research.md docs/iterations-zh.md docs/zh-Hant.md "
    "docs/fo-station.md docs/ground-test.md docs/ground-test.html "
    "docs/images/crewlink.png docs/images/mark.svg"
).split()


def build(suffix, arches):
    path = DIST / ("CrewLink777-" + TAG + suffix + ".zip")
    entries = {x: ROOT / x for x in BASE}
    entries.update({"CrewLink777-BugReport.html": ROOT / "tools/bug-report.html",
                    "install.py": ROOT / "tools/install.py"})
    for name in ["manifest.json", "background.js", "content.js"]:
        entries["efb-touch/" + name] = ROOT / "tools/efb-touch" / name
    if (DIST / "CrewLink777-QuickStart.html").exists():
        entries["CrewLink777-QuickStart.html"] = DIST / "CrewLink777-QuickStart.html"
    if "mac_x64" in arches:
        entries["Install-Mac.command"] = ROOT / "tools/Install-Mac.command"
    if "win_x64" in arches:
        entries["Install-Windows.cmd"] = ROOT / "tools/Install-Windows.cmd"
        if (DIST / "CrewLink777-Windows-Start.html").exists():
            entries["START-HERE.html"] = DIST / "CrewLink777-Windows-Start.html"
    hashes = {}
    for arch in arches:
        name = "CrewLink777/" + arch + "/CrewLink777.xpl"
        entries[name] = DIST / name
        hashes[arch] = sha256(entries[name].read_bytes()).hexdigest()
    files = {"plugins.json": (json.dumps(hashes, sort_keys=True) + "\n").encode()}
    for name, item in entries.items():
        if item.is_symlink() or not item.is_file():
            raise RuntimeError("Missing or redirected file: " + str(item))
        files[name] = item.read_bytes()
    with ZipFile(path, "w", ZIP_DEFLATED) as z:
        for name in sorted(files):
            info = ZipInfo(name)
            info.create_system = 3
            info.external_attr = (0o100755 if name.endswith((".command", ".xpl")) else 0o100644) << 16
            z.writestr(info, files[name], compress_type=ZIP_DEFLATED, compresslevel=9)
    with ZipFile(path) as z:
        if z.testzip() or any(z.read(n) != files[n] for n in files):
            raise RuntimeError("Damaged archive: " + path.name)
    path.with_suffix(".zip.sha256").write_text(sha256(path.read_bytes()).hexdigest() + "  " + path.name + "\n")
    print("Verified", path.name, len(files), "members")


if __name__ == "__main__":
    build("", ["mac_x64", "win_x64"])
    build("-macOS-Universal", ["mac_x64"])
    build("-Windows-x64", ["win_x64"])
