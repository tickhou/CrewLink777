#!/bin/zsh -f
# No installer, clipboard, browser, external HTTP requests or simulator calls.
/usr/bin/python3 -I -B -S -X utf8 - <<'CREW_PY'
import ipaddress
import json
import os
from pathlib import Path
import re
import socket
import stat
import subprocess
import time

SETTINGS = Path("Steam/steamapps/common/X-Plane 12/Aircraft/FlightFactor & StepToSky/"
                "FlightFactor 777-(200ER)(300ER) v2 Ultimate/data/settings.ini")
LAN = tuple(map(ipaddress.IPv4Network, ("10.0.0.0/8", "172.16.0.0/12", "192.168.0.0/16")))
TAIL = (ipaddress.IPv4Network("100.64.0.0/10"),)


def require(condition):
    if not condition:
        raise ValueError()


def address(value, networks):
    if not isinstance(value, str) or not 7 <= len(value) <= 15:
        return None
    try:
        ip = ipaddress.IPv4Address(value)
    except ValueError:
        return None
    if str(ip) == value and any(ip in network for network in networks):
        return value


def read_file(path, private=False):
    require(stat.S_ISREG(path.lstat().st_mode))
    fd = os.open(path, os.O_RDONLY | os.O_NONBLOCK | os.O_NOFOLLOW | os.O_CLOEXEC)
    with os.fdopen(fd, "rb") as stream:
        info = os.fstat(fd)
        require(stat.S_ISREG(info.st_mode))
        if private:
            require(info.st_uid == os.geteuid() and not info.st_mode & 0o077)
            require(0 < info.st_size < 128)
            data = stream.read(128)
            require(len(data) == info.st_size)
            return data
        # Match ffWebPort, without decoding, retaining or printing unrelated keys.
        general, port = False, None
        for _ in range(256):
            line = stream.readline(1025)
            require(len(line) <= 1024 and b"\x00" not in line)
            if not line:
                break
            line = line.rstrip(b"\r\n")
            if line.startswith(b"["):
                if general:
                    break
                general = line == b"[general]"
            if general and line.startswith(b"port>num="):
                match = re.fullmatch(rb"port>num=([0-9]{4,5})(?:\.0+)?", line)
                require(port is None and match)
                port = int(match[1])
                require(1024 <= port <= 65532)
        require(port is not None)
        return port


def lan_address():
    for name in ("en0", "en1"):
        try:
            result = subprocess.run(["/usr/sbin/ipconfig", "getifaddr", name], timeout=1,
                                    stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                                    stderr=subprocess.DEVNULL, check=True)
            ip = address(result.stdout.decode("ascii").strip(), LAN)
            if ip:
                return ip
        except (OSError, ValueError, subprocess.SubprocessError):
            continue


def tail_status(path):
    info = path.lstat()
    require(stat.S_ISSOCK(info.st_mode) and info.st_uid == os.geteuid())
    deadline = time.monotonic() + 0.75
    with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as sock:
        sock.settimeout(0.75)
        sock.connect(str(path))
        sock.settimeout(max(0, deadline - time.monotonic()))
        sock.sendall(b"GET /localapi/v0/status?peers=false HTTP/1.0\r\n"
                     b"Host: local-tailscaled.sock\r\nConnection: close\r\n\r\n")
        reply = bytearray()
        while True:
            remaining = deadline - time.monotonic()
            require(remaining > 0)
            sock.settimeout(remaining)
            chunk = sock.recv(4096)
            if not chunk:
                break
            reply.extend(chunk)
            require(len(reply) <= 65536)
    header, sep, body = reply.partition(b"\r\n\r\n")
    require(sep and len(header) < 8192 and header.startswith(b"HTTP/1.0 200 "))
    status = json.loads(body)
    require(isinstance(status, dict) and status.get("BackendState") == "Running"
            and status.get("TUN") is False and isinstance(status.get("Self"), dict)
            and status["Self"].get("Online") is True)
    ips = status.get("TailscaleIPs")
    require(isinstance(ips, list) and len(ips) <= 16)
    for item in ips:
        ip = address(item, TAIL)
        if ip:
            return ip


def tail_address(support):
    # Same per-user profile, checks and socket as src/tailscale_mac.mm.
    def private_dir(directory):
        info = directory.lstat()
        require(stat.S_ISDIR(info.st_mode) and info.st_uid == os.geteuid() and not info.st_mode & 0o077)

    directory = support / "CrewLink777"
    private_dir(directory)
    settings = read_file(directory / "tailscale.conf", private=True)
    match = re.fullmatch(rb"([A-Za-z0-9_-]{1,48})\n([0-9]{4,5})\n?", settings)
    require(match and 1024 <= int(match[2]) <= 65535 and int(match[2]) != 49777)
    service = support / match[1].decode("ascii")
    private_dir(service)
    return tail_status(service / "control.sock")


def main(support):
    print("機長 Mac  ·  FF 777 v2  ·  給副駕工作台的右 CDU 網址")
    print("只顯示候選網址，不開啟瀏覽器，也不測試儀表能否連線。")
    try:
        right = read_file(support / SETTINGS) + 1
    except (OSError, ValueError):
        print("\n找不到有效的 FF 起始埠。請手動查看機模 data/settings.ini")
        print("中 [general] 的 port>num，只取數字，右 CDU 埠為該數字加 1。")
        right = None
    lan = lan_address() if right else None
    try:
        tail = tail_address(support) if right else None
    except (OSError, ValueError, RecursionError):
        tail = None
    if lan:
        print("\n同一個 Wi-Fi 或區域網路")
        print(f"http://{lan}:{right}/")
    if tail:
        print("\n跨地區 Tailscale（需已允許並轉送 FF 儀表埠）")
        print(f"http://{tail}:{right}/")
    if not lan or not tail:
        print("\n若缺少所需的網址，請在 Mac 的網路設定查看 Wi-Fi 或乙太網路私有 IPv4，")
        print("或在 Tailscale 確認機長節點的 IPv4 與儀表埠轉送。")
        port = str(right) if right else "右CDU埠"
        print(f"手動組合格式為 http://<機長私有IPv4>:{port}/")
    print("\n只將適用的一條網址私下交給副駕，手動貼入工作台。")
    print("儀表可能允許操作飛機。只用可信私網，勿公開轉發或分享設定檔。")


if __name__ == "__main__":
    main(Path.home() / "Library/Application Support")
CREW_PY
rc=$?
if (( rc != 0 )); then
    print '無法執行工具。可從機長 FF 取得右 CDU 的私網網址，再手動貼入副駕工作台。'
fi
if [[ -t 0 && -t 1 ]]; then
    read -r '?按 Return 結束。'
fi
exit $rc
