#!/usr/bin/env python3
"""Copies a file to the board over its serial console on the network (docs/HARDWARE.md), where there is no scp.

    python3 tools/serial_send.py FILE /path/on/the/board [--host 192.168.1.112] [--port 6638]

About 3 minutes for the program. The file goes to the board gzipped and as base64, in parts whose checksums are checked.
"""
import argparse
import base64
import gzip
import hashlib
import re
import shlex
import socket
import time

PART = 24000  # bytes of gzip data, about 32 KB as text


class Console:
    def __init__(self, host, port):
        self.socket = socket.create_connection((host, port), timeout=10)
        self.socket.settimeout(0.2)

    def send(self, text):
        self.socket.sendall(text.encode())

    def until(self, pattern, seconds):
        end, text = time.time() + seconds, ""
        while time.time() < end:
            try:
                text += self.socket.recv(4096).decode(errors="replace")
            except socket.timeout:
                pass
            if re.search(pattern, text):
                return text, True
        return text, False

    def run(self, command, seconds=30):
        # The quotes keep the echo of the command from looking like its end.
        self.send(command + "; echo DO''NE=$?\n")
        text, found = self.until(r"DONE=\d+", seconds)
        if not found:
            raise SystemExit("no answer to: " + command)
        return text

    def login(self):
        self.send("\n")
        text, _ = self.until(r"login: |# ", 5)
        if "login:" in text:
            self.send("root\n")
            self.until("assword", 5)
            self.send("luckfox\n")
            self.until("# ", 8)


def send_part(console, part, path):
    # "fiq" on the console opens the kernel's debugger, and base64 -d ignores extra line breaks.
    text = base64.encodebytes(part).decode().replace("fiq", "fi\nq")
    for _ in range(3):
        console.send(f"stty -echo; head -n {text.count(chr(10))} | base64 -d > {path}; stty echo; echo RE''ADY\n")
        time.sleep(0.4)
        console.send(text)
        if not console.until("READY", 40)[1]:
            console.send("\x04")  # lines were lost and head still waits
            console.until("READY", 5)
            console.run("stty echo")
        if hashlib.sha256(part).hexdigest() in console.run(f"sha256sum {path}"):
            return
    raise SystemExit("a part did not arrive after 3 tries")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("file")
    parser.add_argument("target", help="full path on the board")
    parser.add_argument("--host", default="192.168.1.112")
    parser.add_argument("--port", type=int, default=6638)
    args = parser.parse_args()

    with open(args.file, "rb") as f:
        data = f.read()
    packed = gzip.compress(data, 9)
    parts = [packed[i:i + PART] for i in range(0, len(packed), PART)]
    target = shlex.quote(args.target)

    console = Console(args.host, args.port)
    console.login()
    try:
        console.run("rm -rf /tmp/xfer; mkdir /tmp/xfer")
        for n, part in enumerate(parts):
            send_part(console, part, f"/tmp/xfer/{n:04d}")
            print(f"\r{n + 1}/{len(parts)}", end="", flush=True)
        answer = console.run(f"cat /tmp/xfer/* | gzip -d > {target} && sha256sum {target}", 120)
        if hashlib.sha256(data).hexdigest() not in answer:
            raise SystemExit("\nthe checksum on the board differs")
        console.run("rm -rf /tmp/xfer")
        print(f"\n{args.target} arrived intact")
    finally:
        console.send("stty echo; exit\n")  # a session left open stays logged in
        time.sleep(1)


if __name__ == "__main__":
    main()
