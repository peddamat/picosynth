#!/usr/bin/env python3
"""Copies a file to the board over its serial console on the network (docs/HARDWARE.md), where there is no scp.

    python3 tools/serial_send.py FILE /path/on/the/board [--host 192.168.1.112] [--port 6638]

About 3 minutes for the program. The file goes to the board gzipped and as base64, in parts whose checksums are checked.
The link can stall in the middle. Then it connects again and goes on with the parts that are missing, also when it is
started again later. The file at the target is only written when all of them are there.

The parts wait next to the target and not in /tmp, which is memory: a board that is short of it ends the groovebox. With
too little memory left it does not even begin.
"""
import argparse
import base64
import gzip
import hashlib
import posixpath
import re
import shlex
import signal
import socket
import sys
import time

PART = 24000  # bytes of gzip data, about 32 KB as text and 3 seconds
FOLDER = ".serial_send"
STALLS_IN_A_ROW, STALLS = 5, 12
MEMORY_KB = 8000  # that must be available. 10 MB are with the groovebox running (docs/ROADMAP.md)
AT_ONCE = 8  # checksums in one command


class Stalled(Exception):
    pass


class Console:
    def __init__(self, host, port):
        self.socket = socket.create_connection((host, port), timeout=10)
        self.socket.settimeout(0.2)

    def send(self, text):
        # Not sendall with the short timeout of the reading side: a full buffer is no fault.
        self.socket.settimeout(20)
        try:
            self.socket.sendall(text.encode())
        finally:
            self.socket.settimeout(0.2)

    def until(self, pattern, seconds):
        end, text = time.time() + seconds, ""
        while time.time() < end:
            try:
                data = self.socket.recv(4096)
            except socket.timeout:
                continue
            if not data:
                raise Stalled("the bridge has closed the connection")
            text += data.decode(errors="replace")
            if re.search(pattern, text):
                return text, True
        return text, False

    def run(self, command, seconds=30):
        # The quotes keep the echo of the command from looking like its end.
        self.send(command + "; echo DO''NE=$?\n")
        text, found = self.until(r"DONE=\d+", seconds)
        if not found:
            raise Stalled(f"no answer to: {command}. The last text was {text[-120:]!r}")
        return text

    def login(self):
        """From whatever state the console is in: logged out, logged in, or in the middle of a part that was cut off."""
        for _ in range(4):
            self.send("\x03\n")  # not Ctrl-D, which logs out
            text, _ = self.until(r"login: $|# $", 6)
            if text.endswith("login: "):
                self.send("root\n")
                self.until("assword", 5)
                self.send("luckfox\n")
                text, _ = self.until("# $", 8)
            if text.endswith("# "):
                self.run("stty echo", 10)
                return
        raise Stalled(f"no prompt. The last text was {text[-120:]!r}")

    def close(self):
        try:
            self.send("\x03\nstty echo; exit\n")  # a session left open stays logged in
            time.sleep(1)
        except OSError:
            pass
        self.socket.close()


def send_part(console, part, path):
    # "fiq" on the console opens the kernel's debugger, and base64 -d ignores extra line breaks.
    text = base64.encodebytes(part).decode().replace("fiq", "fi\nq")
    console.send(f"stty -echo; head -n {text.count(chr(10))} | base64 -d > {path}; stty echo; echo RE''ADY\n")
    time.sleep(0.4)
    console.send(text)
    answer, ready = console.until("READY", 25)
    if not ready:
        raise Stalled(f"a part did not arrive whole. The last text was {answer[-120:]!r}")
    if hashlib.sha256(part).hexdigest() not in console.run(f"sha256sum {path}"):
        raise Stalled("a part arrived with faults")


def check_memory(console):
    found = re.search(r"MemAvailable:\s+(\d+) kB", console.run("grep MemAvailable /proc/meminfo"))
    if found and int(found.group(1)) < MEMORY_KB:
        raise SystemExit(f"only {found.group(1)} KB of memory are available on the board, so nothing was sent. Restart it first")


def missing(console, parts, folder):
    """The numbers of the parts that the board does not have yet."""
    console.run(f"mkdir -p {folder}")
    there = {}
    for first in range(0, len(parts), AT_ONCE):
        names = " ".join(f"{folder}/{n:04d}" for n in range(first, min(first + AT_ONCE, len(parts))))
        for check, name in re.findall(r"([0-9a-f]{64})\s+\S*/(\d{4})\b", console.run(f"sha256sum {names} 2>/dev/null")):
            there[int(name)] = check
    return [n for n, part in enumerate(parts) if there.get(n) != hashlib.sha256(part).hexdigest()]


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("file")
    parser.add_argument("target", help="full path on the board")
    parser.add_argument("--host", default="192.168.1.112")
    parser.add_argument("--port", type=int, default=6638)
    args = parser.parse_args()
    if not args.target.startswith("/"):  # Git Bash on Windows turns /root/x into C:/Program Files/Git/root/x
        parser.error(f"{args.target} is no full path on the board. In Git Bash, set MSYS_NO_PATHCONV=1")
    signal.signal(signal.SIGTERM, lambda *_: sys.exit("stopped"))  # so that it logs out, also under "timeout"

    with open(args.file, "rb") as f:
        data = f.read()
    packed = gzip.compress(data, 9, mtime=0)  # the same parts each time
    parts = [packed[i:i + PART] for i in range(0, len(packed), PART)]
    target = shlex.quote(args.target)
    folder = shlex.quote(posixpath.join(posixpath.dirname(args.target), FOLDER))
    stalls, in_a_row, started = 0, 0, time.time()
    while True:
        console = None
        try:
            console = Console(args.host, args.port)
            console.login()
            check_memory(console)
            wanted = missing(console, parts, folder)
            print(f"{len(parts) - len(wanted)} of {len(parts)} parts are there", flush=True)
            for n in wanted:
                send_part(console, parts[n], f"{folder}/{n:04d}")
                in_a_row = 0
                print(f"\r{n + 1}/{len(parts)}, {time.time() - started:.0f} s ", end="", flush=True)
            # By name, because parts of an older and longer file may be there too. A line there holds about 4000 letters.
            names = " ".join(f"{n:04d}" for n in range(len(parts)))
            answer = console.run(f"(cd {folder} && cat {names}) | gzip -d > {target} && sha256sum {target}", 120)
            if hashlib.sha256(data).hexdigest() not in answer:
                raise SystemExit("\nthe checksum on the board differs")
            console.run(f"rm -rf {folder}")
            print(f"\n{args.target} arrived intact")
            return
        except (Stalled, OSError) as why:
            stalls, in_a_row = stalls + 1, in_a_row + 1
            print(f"\nafter {time.time() - started:.0f} s: {why}", flush=True)
            if stalls == STALLS or in_a_row == STALLS_IN_A_ROW:
                raise SystemExit("too many stalls. What has arrived stays there, so it goes on when started again")
        finally:
            if console:
                console.close()
        time.sleep(3)


if __name__ == "__main__":
    main()
