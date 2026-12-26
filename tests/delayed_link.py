"""Run two native test peers through a loopback-only latency and jitter shim."""
from collections import deque
import random
import selectors
import socket
import subprocess
import time
from pathlib import Path


def run():
    exe = Path(__file__).resolve().parents[1] / ".build" / "test"
    rng = random.Random(777)
    addr = "127.0.0.1"
    with socket.socket() as listener:
        listener.bind((addr, 0))
        listener.listen(1)
        listener.settimeout(5)
        with socket.socket() as probe:
            probe.bind((addr, 0))
            port = probe.getsockname()[1]
        host = subprocess.Popen([exe, "host", str(port)])
        client = subprocess.Popen([exe, "join", str(listener.getsockname()[1])])
        try:
            with listener.accept()[0] as right, socket.create_connection((addr, port), timeout=2) as left:
                with selectors.DefaultSelector() as sel:
                    sel.register(right, selectors.EVENT_READ, left)
                    sel.register(left, selectors.EVENT_READ, right)
                    pending = {left: deque(), right: deque()}
                    deadline = time.monotonic() + 15
                    while time.monotonic() < deadline and sel.get_map():
                        for key, _ in sel.select(.002):
                            try:
                                buf = key.fileobj.recv(4096)
                            except ConnectionResetError:
                                # A peer can exit with unread final telemetry. Both
                                # process exit codes must still report success.
                                buf = b""
                            if not buf:
                                sel.unregister(key.fileobj)
                                continue
                            # Preserve TCP order. Independent delays per direction.
                            delay = rng.uniform(.065, .125)
                            pending[key.data].append((time.monotonic() + delay, buf))
                        for sock, queue in pending.items():
                            while queue and queue[0][0] <= time.monotonic():
                                _, data = queue.popleft()
                                if sock in sel.get_map():
                                    try:
                                        sock.sendall(data)
                                    except (BrokenPipeError, ConnectionResetError):
                                        sel.unregister(sock)
            if host.wait(timeout=4) or client.wait(timeout=4):
                raise RuntimeError("Delayed link failed")
            print("Synthetic 65-125 ms per direction with jitter passed")
        finally:
            for p in (client, host):
                if p.poll() is None:
                    p.terminate()
                p.wait()


if __name__ == "__main__":
    run()
