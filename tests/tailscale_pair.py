"""Optional local-only Tailscale check. Both seats use this Mac's userspace node."""
import argparse
import errno
import socket
import time
import ipaddress
import os
from pathlib import Path
import re
import secrets
import subprocess
from mixed_link import ROOT, wait_for_listener


def run(host_cmd, fo_cmd, target):
    # Wine uses an exclusive bind. A previous listener on this same computer
    # can leave the identical loopback address in TIME_WAIT after a test.
    # Do not change socket exclusivity or connect to an existing listener.
    deadline = time.monotonic() + 75
    while True:
        with socket.socket() as probe:
            if host_cmd[0] != "wine64":
                probe.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
            try:
                probe.bind(('127.0.0.1', 49777))
                break
            except OSError as e:
                if e.errno != errno.EADDRINUSE or time.monotonic() >= deadline:
                    raise
                time.sleep(1)
    # Pass the local service address and random pairing secret only via stdin.
    body = target + b' ' + secrets.token_hex(16).upper().encode() + b'\n'
    with subprocess.Popen([*host_cmd, 'tail-host'], stdin=subprocess.PIPE, stdout=subprocess.PIPE) as host:
        try:
            host.stdin.write(body)
            host.stdin.flush()
            wait_for_listener(host)
            subprocess.run([*fo_cmd, 'tail-join'], input=body, check=True, timeout=25)
            out, _ = host.communicate(timeout=24)
            if host.returncode or b'CAPT peer exchange passed' not in out:
                raise RuntimeError('Local Tailscale test did not complete')
            print('Local userspace Tailscale: CAPT', Path(host_cmd[-1]).name,
                  'FO', Path(fo_cmd[-1]).name, 'passed')
        finally:
            if host.poll() is None:
                host.terminate()
                host.wait(timeout=5)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--wine', action='store_true')
    opts = parser.parse_args()
    support = Path.home() / 'Library/Application Support'
    config = support / 'CrewLink777/tailscale.conf'
    profile = re.fullmatch(r'([A-Za-z0-9_-]{1,48})\n([0-9]{4,5})\n?', config.read_text())
    if not profile or not 1024 <= int(profile[2]) <= 65535 or int(profile[2]) == 49777:
        raise RuntimeError('Check local profile')
    node = support / profile[1] / 'control.sock'
    ip = ipaddress.IPv4Address(subprocess.check_output(
        ['tailscale', '--socket=' + str(node), 'ip', '-4'], timeout=3, text=True).strip())
    if ip not in ipaddress.ip_network('100.64.0.0/10'):
        raise RuntimeError('No local Tailscale IP')
    target = f'{ip} {profile[2]}'.encode()
    native = [str(ROOT / '.build/test')]
    if opts.wine:
        os.environ.update(WINEPREFIX=str(ROOT / '.build/wine'), WINEDEBUG='-all')
        win = ['wine64', str(ROOT / '.build/test.exe')]
        run(win, native, target)
        run(native, win, target)
    run(native, native, target)
