"""Run two native test peers through a loopback-only latency and jitter shim."""
from collections import deque
import argparse
import random
import selectors
import socket
import subprocess
import time
from pathlib import Path

if __package__:
    from .mixed_link import wait_for_listener
else:
    from mixed_link import wait_for_listener


def run(to_captain=(65, 125), to_fo=(65, 125), seed=777):
    exe = Path(__file__).resolve().parents[1] / ".build" / "test"
    rng = random.Random(seed)
    addr = "127.0.0.1"
    with socket.socket() as listener:
        listener.bind((addr, 0))
        listener.listen(1)
        listener.settimeout(5)
        with socket.socket() as probe:
            probe.bind((addr, 0))
            port = probe.getsockname()[1]
        host = subprocess.Popen([exe, "host", str(port)], stdout=subprocess.PIPE)
        client = None
        try:
            # The relay can accept its side before the host has even bound.
            # Wait for the real listener without consuming a crew slot.
            wait_for_listener(host)
            client = subprocess.Popen([exe, "join", str(listener.getsockname()[1])])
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
                            limits = to_captain if key.data is left else to_fo
                            delay = rng.uniform(*limits) / 1000
                            pending[key.data].append((time.monotonic() + delay, buf))
                        for sock, queue in pending.items():
                            while queue and queue[0][0] <= time.monotonic():
                                _, data = queue.popleft()
                                if sock in sel.get_map():
                                    try:
                                        sock.sendall(data)
                                    except (BrokenPipeError, ConnectionResetError):
                                        sel.unregister(sock)
            output, _ = host.communicate(timeout=4)
            print(output.decode(errors="replace").rstrip(), flush=True)
            if host.returncode or client.wait(timeout=4):
                raise RuntimeError("Delayed link failed")
            print(f"Passed synthetic delay in ms, FO to CAPT {to_captain}, CAPT to FO {to_fo}")
        finally:
            for p in (client, host):
                if p is None:
                    continue
                if p.poll() is None:
                    p.terminate()
                p.wait()
            host.stdout.close()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--matrix", action="store_true", help="Include near, asymmetric and longer paths")
    args = parser.parse_args()
    run()
    if args.matrix:
        run((1, 6), (1, 6), 778)
        run((30, 55), (135, 175), 779)
        run((135, 175), (30, 55), 780)
        run((155, 195), (155, 195), 781)
