"""Exercise the address helper without querying the real network or installation."""
from contextlib import redirect_stdout
import io
import json
from pathlib import Path
import socket
import subprocess
import tempfile
import threading
import types
import unittest
from unittest.mock import patch


TOOL = Path(__file__).resolve().parents[1] / "tools/FO-Address-Mac.command"
code = TOOL.read_text(encoding="utf8").split("<<'CREW_PY'\n", 1)[1].split("\nCREW_PY\n", 1)[0]
app = types.ModuleType("fo_address")
exec(compile(code, str(TOOL), "exec"), vars(app))
GOOD = dict(BackendState="Running", TUN=False, Self=dict(Online=True, HostName="DO_NOT_PRINT"),
            TailscaleIPs=["fd7a::1", "192.168.9.100", "100.77.1.15", "100.88.4.9"])


class AddressTests(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory(dir="/tmp")
        self.addCleanup(directory.cleanup)
        self.support = Path(directory.name)
        self.ini = self.support / app.SETTINGS
        self.ini.parent.mkdir(parents=True)
        self.ini.write_bytes(b"[misc]\nport>num=20000\n[general]\r\npilotName>str=DO_NOT_PRINT\r\n"
                             b"port>num=18387.0000\r\n[other]\nport>num=30000\n")
        self.config = self.support / "CrewLink777/tailscale.conf"
        self.config.parent.mkdir(mode=0o700)
        self.config.write_bytes(b"test-user\n1080\n")
        self.config.chmod(0o600)
        self.endpoint = self.support / "test-user/control.sock"
        self.endpoint.parent.mkdir(mode=0o700)

    def output(self, first=b"192.168.100.77\n", second=b"10.0.0.2\n"):
        stream = io.StringIO()
        calls = []

        def fake_run(argv, **kwargs):
            self.assertEqual(argv[:2], ["/usr/sbin/ipconfig", "getifaddr"])
            self.assertIn(argv[2], ["en0", "en1"])
            self.assertEqual(len(argv), 3)
            self.assertEqual(kwargs["stderr"], subprocess.DEVNULL)
            calls.append(argv[2])
            return subprocess.CompletedProcess(argv, 0, first if argv[2] == "en0" else second)

        with patch.object(subprocess, "run", fake_run), redirect_stdout(stream):
            app.main(self.support)
        self.assertIn(calls, [[], ["en0"], ["en0", "en1"]])
        result = stream.getvalue()
        for hidden in ["DO_NOT_PRINT", "test-user", str(self.support), "1080", "100.88.4.9"]:
            self.assertNotIn(hidden, result)
        return result

    def urls(self, *args):
        return [s for s in self.output(*args).splitlines() if s.startswith("http://")]

    def respond(self, payload):
        received = []
        with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as server:
            server.bind(str(self.endpoint))
            server.listen(1)
            server.settimeout(2)

            def handle():
                with server.accept()[0] as client:
                    client.settimeout(2)
                    data = b""
                    while b"\r\n\r\n" not in data:
                        block = client.recv(512)
                        if not block:
                            break
                        data += block
                    received.append(data)
                    client.sendall(payload)

            worker = threading.Thread(target=handle)
            worker.start()
            urls = self.urls()
            worker.join(timeout=3)
            self.assertFalse(worker.is_alive())
        self.endpoint.unlink()
        self.assertEqual(received, [b"GET /localapi/v0/status?peers=false HTTP/1.0\r\n"
                                    b"Host: local-tailscaled.sock\r\nConnection: close\r\n\r\n"])
        return urls

    def test_userspace_status(self):
        ok = b"HTTP/1.0 200 OK\r\n\r\n"
        lan = ["http://192.168.100.77:18388/"]
        self.assertEqual(self.respond(ok + json.dumps(GOOD).encode()), lan + ["http://100.77.1.15:18388/"])
        for delta in [dict(TUN=True), dict(TUN=0), dict(Self=dict(Online=False)),
                      dict(BackendState="Stopped"), dict(TailscaleIPs=["100.128.1.1", "8.8.8.8"])]:
            self.assertEqual(self.respond(ok + json.dumps(dict(GOOD, **delta)).encode()), lan)
        self.assertEqual(self.respond(b"HTTP/1.0 302 Found\r\nLocation: http://example.invalid\r\n\r\n"), lan)
        self.assertEqual(self.respond(ok + b"{DO_NOT_PRINT"), lan)

    def test_lan_and_fallback(self):
        self.assertEqual(self.urls(b"127.0.0.1"), ["http://10.0.0.2:18388/"])
        self.assertEqual(self.urls(b"100.70.1.9", b"172.31.1.1"), ["http://172.31.1.1:18388/"])
        for ip in [b"172.32.0.1", b"8.8.8.8", b"fd7a::1", b"192.168.1.3/path", b"169.254.1.1"]:
            self.assertEqual(self.urls(ip, b""), [])
        self.assertIn("手動組合", self.output(b"", b""))
        self.ini.unlink()
        self.assertIn("右 CDU 埠", self.output())
        self.ini.symlink_to(self.config)
        self.assertEqual(self.urls(), [])

    def test_ini(self):
        for value in ["1024", "65532.0"]:
            self.ini.write_text("[general]\nport>num=" + value)
            self.assertEqual(self.urls(), [f"http://192.168.100.77:{int(float(value))+1}/"])
        for value in ["", "1023", "65533", "18000.01", "18387\nport>num=9999", "18387/DO_NOT_PRINT"]:
            self.ini.write_text("[general]\nport>num=" + value)
            self.assertEqual(self.urls(), [])
        self.ini.write_text("[other]\nport>num=18000")
        self.assertEqual(self.urls(), [])

    def test_reject_unsafe_profile_before_contact(self):
        with patch.object(socket, "socket", side_effect=AssertionError("unexpected socket")):
            self.endpoint.write_bytes(b"not a socket")
            self.assertEqual(len(self.urls()), 1)
            self.endpoint.unlink()
            with patch.object(app, "tail_status", side_effect=AssertionError("unexpected service")):
                self.config.chmod(0o644)
                self.assertEqual(len(self.urls()), 1)
                self.config.chmod(0o600)
                for content in [b"../test-user\n12345", b"test-user\n49777", b"test-user\n1023",
                                b"test-user\n65536", b"test-user\n1080\nDO_NOT_PRINT"]:
                    self.config.write_bytes(content)
                    self.assertEqual(len(self.urls()), 1)
                self.config.write_bytes(b"test-user\n1080")
                self.endpoint.parent.chmod(0o755)
                self.assertEqual(len(self.urls()), 1)


if __name__ == "__main__":
    unittest.main()
