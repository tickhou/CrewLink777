"""Exercise setup and recovery against temporary folders, never against a real simulator."""
from pathlib import Path
import tempfile
import unittest
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import install


class Installation(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve() / "X-Plane 12"
        self.plugins = self.root / "Resources/plugins"
        self.plugins.mkdir(parents=True)
        (self.root / "X-Plane.app").mkdir()
        (self.root / "X-Plane.exe").touch()
        self.binary = self.root.parent / "release.xpl"
        self.binary.write_bytes(b"new")
        self.sha = install.digest(self.binary)

    def run_install(self, arch="mac_x64", check=lambda: None):
        return install.deploy(self.root, self.binary, arch, self.sha, check)

    def test_new_upgrade_restore(self):
        for arch in ("mac_x64", "win_x64"):
            self.assertIsNone(self.run_install(arch))
            self.assertIsNone(self.run_install(arch))
            target = self.plugins / "CrewLink777" / arch / install.NAME
            target.write_bytes(b"old")
            save = self.run_install(arch)
            self.assertEqual(save.read_bytes(), b"old")
            self.assertNotIn(self.plugins, save.parents)
            self.assertEqual(target.read_bytes(), b"new")
            install.deploy(self.root, save, arch, install.digest(save), lambda: None)
            self.assertEqual(target.read_bytes(), b"old")

    def test_unknown_or_damaged(self):
        self.binary.write_bytes(b"broken")
        with self.assertRaises(RuntimeError):
            self.run_install()
        self.assertEqual(list(self.plugins.iterdir()), [])

    def test_simulator_starts_during_copy(self):
        counter = []
        def check():
            if counter:
                raise RuntimeError("running")
            counter.append(1)
        with self.assertRaisesRegex(RuntimeError, "running"):
            self.run_install(check=check)
        self.assertEqual(list(self.plugins.rglob("*.xpl")), [])

    def test_link(self):
        (self.plugins / "CrewLink777").symlink_to(self.root.parent, target_is_directory=True)
        with self.assertRaisesRegex(RuntimeError, "redirected"):
            self.run_install()


if __name__ == "__main__":
    unittest.main()
