#!/usr/bin/env python3
"""Copies a file to the board over its serial console on the network (docs/HARDWARE.md), where there is no scp.

    python3 tools/serial_send.py FILE /path/on/the/board [--host 192.168.1.112] [--port 6638]

About 3 minutes for the program. The file goes to the board gzipped and as base64, in parts whose checksums are checked.
The link can stall in the middle. Then it connects again and goes on with the parts that are missing, also when it is
started again later. The file at the target is only written when all of them are there.
"""
import argparse
import base64
import gzip
import hashlib
import re
import shlex
import socket
import time

PART = 24000  # bytes of gzip data, about 32 KB as text and 3 seconds
FOLDER = "/tmp/xfer"  # in the memory of the board
STALLS = 6  # in a row, without one part that arrives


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


def missing(console, parts):
    """The numbers of the parts that the board does not have yet."""
    console.run(f"mkdir -p {FOLDER}")
    there = dict(re.findall(rf"([0-9a-f]{{64}})\s+{FOLDER}/(\d{{4}})\b", console.run(f"sha256sum {FOLDER}/* 2>/dev/null")))
    there = {name: check for check, name in there.items()}
    return [n for n, part in enumerate(parts) if there.get(f"{n:04d}") != hashlib.sha256(part).hexdigest()]


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("file")
    parser.add_argument("target", help="full path on the board")
    parser.add_argument("--host", default="192.168.1.112")
    parser.add_argument("--port", type=int, default=6638)
    args = parser.parse_args()

    with open(args.file, "rb") as f:
        data = f.read()
    packed = gzip.compress(data, 9, mtime=0)  # the same parts each time
    parts = [packed[i:i + PART] for i in range(0, len(packed), PART)]
    names = " ".join(f"{FOLDER}/{n:04d}" for n in range(len(parts)))
    target = shlex.quote(args.target)

    stalls, started = 0, time.time()
    while True:
        console = None
        try:
            console = Console(args.host, args.port)
            console.login()
            wanted = missing(console, parts)
            print(f"{len(parts) - len(wanted)} of {len(parts)} parts are there", flush=True)
            for n in wanted:
                send_part(console, parts[n], f"{FOLDER}/{n:04d}")
                stalls = 0
                print(f"\r{n + 1}/{len(parts)}, {time.time() - started:.0f} s ", end="", flush=True)
            # A line of a console holds no more than about 4000 letters.
            assert len(names) < 3500, "too many parts for one line"
            answer = console.run(f"cat {names} | gzip -d > {target} && sha256sum {target}", 120)
            if hashlib.sha256(data).hexdigest() not in answer:
                raise SystemExit("\nthe checksum on the board differs")
            console.run(f"rm -rf {FOLDER}")
            print(f"\n{args.target} arrived intact")
            return
        except (Stalled, OSError) as why:
            stalls += 1
            print(f"\nafter {time.time() - started:.0f} s: {why}", flush=True)
            if stalls == STALLS:
                raise SystemExit(f"{STALLS} stalls in a row. Start it again later: what has arrived stays until the board restarts")
        finally:
            if console:
                console.close()
        time.sleep(3)


if __name__ == "__main__":
    main()
