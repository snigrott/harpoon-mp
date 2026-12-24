#!/usr/bin/env python3
"""Black-box security regressions for harpoon_web_gateway (standard library only).

Usage: test_security.py PATH_TO_GATEWAY. No simulation server is needed.
"""
import os
import signal
import socket
import struct
import subprocess
import sys
import tempfile
import time

HOST = "127.0.0.1"


def free_port():
    with socket.socket() as s:
        s.bind((HOST, 0))
        return s.getsockname()[1]


PORT = free_port()
LOCAL = f"{HOST}:{PORT}"


def read_all(s):
    data = b""
    try:
        while chunk := s.recv(65536):
            data += chunk
    except (TimeoutError, ConnectionError):
        pass
    return data


def request(raw, timeout=4):
    with socket.create_connection((HOST, PORT), 3) as s:
        s.settimeout(timeout)
        s.sendall(raw)
        return read_all(s)


def get(target, host=LOCAL):
    return request(f"GET {target} HTTP/1.1\r\nHost: {host}\r\n\r\n".encode())


def upgrade(host=LOCAL, origin=None):
    s = socket.create_connection((HOST, PORT), 3)
    s.settimeout(4)
    s.sendall((f"GET /ws HTTP/1.1\r\nHost: {host}\r\nOrigin: {origin or 'http://' + host}\r\n"
               "Upgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Version: 13\r\n"
               "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n\r\n").encode())
    head = b""
    try:
        while b"\r\n\r\n" not in head and (byte := s.recv(1)):
            head += byte
    except (TimeoutError, ConnectionError):
        pass
    return s, head.split(b"\r\n")[0]


def frame(payload, opcode=1, masked=True):
    n = len(payload)
    bit = 0x80 if masked else 0
    head = bytes([0x80 | opcode])
    if n < 126:
        head += bytes([bit | n])
    elif n < 65536:
        head += bytes([bit | 126]) + struct.pack(">H", n)
    else:
        head += bytes([bit | 127]) + struct.pack(">Q", n)
    if not masked:
        return head + payload
    key = b"abcd"
    return head + key + bytes(c ^ key[i % 4] for i, c in enumerate(payload))


def alive():
    return b'"status":"ok"' in get("/health")


def check(name, ok):
    print(("ok   " if ok else "FAIL ") + name, flush=True)
    if not ok:
        raise SystemExit(1)


def closes(payload):
    s, status = upgrade()
    assert b"101" in status
    s.sendall(payload)
    s.settimeout(3)
    closed = False
    try:
        while s.recv(65536):
            pass
        closed = True
    except ConnectionError:
        closed = True
    except TimeoutError:
        pass
    s.close()
    return closed


def main():
    with tempfile.TemporaryDirectory() as tmp:
        root = os.path.join(tmp, "web")
        os.mkdir(root)
        with open(os.path.join(root, "index.html"), "w") as f:
            f.write("<p>index</p>")
        secret = os.path.join(tmp, "secret.txt")
        with open(secret, "w") as f:
            f.write("TOPSECRET")
        try:
            os.symlink(secret, os.path.join(root, "link.txt"))
        except OSError:  # Windows needs Developer Mode or administrator rights.
            print("note: symlinks unavailable; the link check only sees a missing file")
        gateway = subprocess.Popen([sys.argv[1], "--http-port", str(PORT), "--udp-port", str(free_port()),
                                    "--web-root", root, "--allowed-host", "play.example"],
                                   creationflags=getattr(subprocess, "CREATE_NEW_PROCESS_GROUP", 0))
        try:
            for _ in range(50):
                try:
                    if alive():
                        break
                except OSError:
                    time.sleep(0.1)
            check("serves index with security headers",
                  b"<p>index</p>" in get("/") and b"Content-Security-Policy" in get("/?v=1"))
            for target in ("/" + secret.replace("\\", "/"), "//etc/passwd", "/../secret.txt", "/link.txt", "/.", "/nul\\x",
                           "/C:/Windows/win.ini", "/C:secret.txt", "/index.html::$DATA", "/nul"):
                reply = get(target)
                check(f"refuses {'absolute path' if target.endswith('/secret.txt') and '..' not in target else target}",
                      b" 404 " in reply and b"TOPSECRET" not in reply and b"root:" not in reply)
            request(b"GET\r\n\r\n")
            request(f"GET\r\nHost: {LOCAL}\r\n\r\n".encode())
            check("survives a request without a path", alive())

            check("refuses an unknown Host", b" 403 " in get("/", "evil.example"))
            s, status = upgrade("evil.example")
            s.close()
            check("refuses a rebound WebSocket host", b"101" not in status)
            s, status = upgrade(LOCAL, "http://evil.example")
            s.close()
            check("refuses a cross-origin WebSocket", b"101" not in status)
            check("accepts a configured Host", b" 200 " in get("/", "play.example:443"))

            s, status = upgrade()
            check("accepts a local WebSocket", b"101" in status)
            s.sendall(frame(b'{"type":"\xff"}'))
            s.sendall(frame(b"[1,2]") + frame(b'{"type":5}') + frame(b"hi", opcode=9))
            time.sleep(0.5)
            received = s.recv(65536)
            check("answers ping", b"\x8a\x02hi" in received)
            s.close()
            check("survives malformed messages", alive())
            check("closes on an unmasked frame", closes(frame(b"{}", masked=False)))
            check("closes on an oversized frame", closes(bytes([0x81, 0xFF]) + struct.pack(">Q", 1 << 40) + b"abcd"))

            s, _ = upgrade()
            s.sendall(frame(b"{}") * 200)
            time.sleep(0.5)
            check("limits message rate", b"Too many messages" in s.recv(1 << 20))
            s.close()

            time.sleep(0.6)
            held = [upgrade() for _ in range(20)]
            accepted = sum(b"101" in status for _, status in held)
            check(f"caps browser sessions ({accepted})", accepted == 16)
            for s, _ in held:
                s.close()
            time.sleep(1)
            idle = [socket.create_connection((HOST, PORT), 3) for _ in range(100)]
            time.sleep(11.5)
            check("recovers from idle connections", alive())
            for s in idle:
                s.close()
            check("still running", gateway.poll() is None)
        finally:
            # terminate() cannot be caught on Windows; Ctrl-Break can.
            gateway.send_signal(getattr(signal, "CTRL_BREAK_EVENT", signal.SIGTERM))
            code = gateway.wait(timeout=10)
        check("clean shutdown", code == 0)


if __name__ == "__main__":
    main()
