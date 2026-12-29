"""Build the portable FO station. Does not read simulator settings or use the network."""
from pathlib import Path
from hashlib import sha256
from base64 import b64encode
import shutil
import zipfile

root = Path(__file__).resolve().parent.parent
out = root / "dist"
out.mkdir(exist_ok=True)
tools = root / "tools"
app = out / "CrewLink777-FO.html"
helper = out / "FO-Address-Mac.command"
version = "v1.1-alpha.2"

def build():
    template = (tools / "fo-station.html").read_text(encoding="utf-8")
    script = "\n".join((tools / name).read_text(encoding="utf-8") for name in
                       ("fo-address.js", "fo-station.js"))
    assert "</script" not in script.lower() and template.count("@SCRIPT@") == 1
    digest = b64encode(sha256(script.encode()).digest()).decode()
    css = (tools / "fo-station.css").read_text(encoding="utf-8")
    page = template.replace("@SCRIPT_HASH@",digest).replace("@SCRIPT@",script).replace("@STYLE@",css)
    # Pack the three Commons preview JPEGs as-is. The same data URLs are reused by the gallery.
    for scene in ("sunset", "flightdeck", "perth"):
        tag = "@" + scene.upper() + "@"
        photo = (tools / "fo-photos" / (scene + ".jpg")).read_bytes()
        assert page.count(tag) == 1 and photo.startswith(b"\xff\xd8") and photo.endswith(b"\xff\xd9")
        page = page.replace(tag, "data:image/jpeg;base64," + b64encode(photo).decode())
    app.write_bytes(page.encode())
    shutil.copy2(tools / helper.name,helper)
    helper.chmod(0o755)
    print("Build",app.name,helper.name)

def bundle():
    package = out / ("CrewLink777-FO-" + version + ".zip")
    files = {app.name: app, helper.name: helper, "README.md":root / "docs" / "fo-station.md", "LICENSE":root / "LICENSE"}
    with zipfile.ZipFile(package, "w", zipfile.ZIP_DEFLATED) as z:
        for name, path in files.items():
            info = zipfile.ZipInfo(name)
            info.create_system = 3
            info.external_attr = (0o100755 if name == helper.name else 0o100644) << 16
            z.writestr(info, path.read_bytes(), compress_type=zipfile.ZIP_DEFLATED)
    with zipfile.ZipFile(package) as z:
        assert not z.testzip() and set(z.namelist()) == set(files)
        assert z.getinfo(helper.name).external_attr >> 16 & 0o111
        for name, path in files.items():
            data = z.read(name)
            assert data == path.read_bytes() and b"/Users/" not in data
    checksum = out / (package.name + ".sha256")
    checksum.write_text("".join(sha256(p.read_bytes()).hexdigest()+"  "+p.name+"\n"
                                for p in (package,)))
    print("Package",package.name)

if __name__ == "__main__":
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--package",action="store_true")
    args = parser.parse_args()
    build()
    if args.package:
        bundle()
