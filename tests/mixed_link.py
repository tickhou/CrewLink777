"""Exercise the Windows build under Wine and the native test binary on loopback."""
import argparse
from pathlib import Path
import select
import socket
import subprocess
import time

ROOT = Path(__file__).resolve().parents[1]


def wait_for_listener(host):
    deadline = time.monotonic() + 25
    while (remaining := deadline - time.monotonic()) > 0:
        if not select.select([host.stdout], [], [], remaining)[0]:
            break
        line = host.stdout.readline()
        if not line:
            raise RuntimeError("Test peer exited before binding")
        if line.strip() == b"Host listening":
            return
        print(line.decode(errors="replace").rstrip())
    raise RuntimeError("No listener in the test process")


def run(captain, officer):
    with socket.socket() as probe:
        probe.bind(("127.0.0.1", 0))
        port = str(probe.getsockname()[1])
    print("CAPT", Path(captain[-1]).name, "FO", Path(officer[-1]).name, flush=True)
    host = subprocess.Popen([*captain, "host", port], stdout=subprocess.PIPE)
    try:
        # Cold Wine startup can take longer than its previous one-second sleep.
        # A probing connection would consume the only accepted cockpit slot.
        wait_for_listener(host)
        result = subprocess.run([*officer, "join", port], timeout=35)
        output, _ = host.communicate(timeout=23)
        print(output.decode(errors="replace").rstrip(), flush=True)
        result.check_returncode()
        if host.returncode:
            raise RuntimeError("CAPT peer exchange failed")
    finally:
        if host.poll() is None:
            host.terminate()
        host.wait(timeout=10)
        host.stdout.close()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repeat", type=int, default=1)
    args = parser.parse_args()
    for name in ("test", "ff_checkpoint-test"):
        native = [str(ROOT / ".build" / name)]
        win = ["wine64", str(ROOT / ".build" / (name + ".exe"))]
        for _ in range(args.repeat):
            run(native, win)
            run(win, native)
