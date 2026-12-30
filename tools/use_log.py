#!/usr/bin/env python3
"""Reads what was done on the board and the marks that were made there with SHIFT + SETTINGS (docs/USE_LOG.md).

    python3 tools/use_log.py fetch FOLDER [--lines 80] [--all]  the last lines, and the marks that FOLDER lacks, as text and PNG
    python3 tools/use_log.py show FILE.mark...                  the same for files that are here already

It only reads, over the serial console on the network (docs/HARDWARE.md), and logs out. Needs PIL.
"""
import argparse
import base64
import gzip
import hashlib
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import serial_send

LOG, PLACES = "/tmp/picosynth-use.log", "/mnt/sd/MARKS/mark_*.mark /tmp/mark_*.mark"
LINES = 40  # of base64 at once, to begin with: the console loses characters in longer answers
# A whole line of base64. "SUM=..." and "DONE=0" are in the same answer and are none, because = is only at the end of one.
BASE64 = re.compile(r"(?=.)(?:[A-Za-z0-9+/]{4})*(?:[A-Za-z0-9+/]{2}==|[A-Za-z0-9+/]{3}=)?")


def split(data):
    """The text of a mark and its two pictures, each as rows of RGB bytes."""
    text, rest = re.split(rb"(?=^picture )", data, maxsplit=1, flags=re.M)
    head, runs = rest.split(b"\n", 1)
    width, height = (int(n) for n in head.split()[1:])
    out = bytearray()
    for i in range(0, len(runs) - 2, 3):
        c = runs[i + 1] | runs[i + 2] << 8
        out += bytes(((c >> 11) * 255 // 31, (c >> 5 & 63) * 255 // 63, (c & 31) * 255 // 31)) * (runs[i] + 1)
    size = width * height * 3
    if len(out) != 2 * size:
        raise SystemExit("the picture is damaged")
    return text.decode(errors="replace"), width, height, (bytes(out[:size]), bytes(out[size:]))


def show(path):
    from PIL import Image

    text, width, height, screens = split(open(path, "rb").read())
    both = Image.new("RGB", (2 * width + 8, height), (70, 70, 70))
    for i, pixels in enumerate(screens):
        both.paste(Image.frombytes("RGB", (width, height), pixels), (i * (width + 8), 0))
    png = os.path.splitext(path)[0] + ".png"
    both.save(png)
    print(text + "-> " + png)


def read_file(console, path):
    """One file, gzipped and as base64 in parts, each of them with its checksum."""
    count = console.run(f"gzip -c '{path}' | base64 > /tmp/use_log.b64; echo LINES=$(wc -l < /tmp/use_log.b64)")
    want = re.search(r"([0-9a-f]{32})  ?/", console.run(f"md5sum '{path}'"))
    lines, first, at_once, failed = int(re.search(r"LINES=(\d+)", count).group(1)), 1, LINES, 0
    text = ""
    while first <= lines:
        answer = console.run(f"sed -n '{first},{first + at_once - 1}p' /tmp/use_log.b64 | tee /tmp/use_log.part; "
                             "echo SUM=$(md5sum < /tmp/use_log.part | cut -c1-32)").replace("\r", "")
        part = "".join(line + "\n" for line in answer.split("\n") if BASE64.fullmatch(line))
        total = re.search(r"SUM=(\w+)", answer)  # not the one in the echo of the command
        if total and hashlib.md5(part.encode()).hexdigest() == total.group(1):
            text += part
            first += at_once
            failed = 0
            continue
        failed += 1
        if failed == 12:
            raise SystemExit(f"{path} does not arrive intact")
        at_once = max(2, at_once // 2)  # how much gets through depends on the network
    console.run("rm -f /tmp/use_log.b64 /tmp/use_log.part")
    data = gzip.decompress(base64.b64decode(text))
    if not want or hashlib.md5(data).hexdigest() != want.group(1):
        raise SystemExit(f"{path} has changed meanwhile, try again")
    return data


def fetch(folder, lines, everything, host, port):
    os.makedirs(folder, exist_ok=True)
    console = serial_send.Console(host, port)
    console.login()
    try:
        # Times in the log count from the start of the board, whose clock is not set.
        up = re.search(r"UP=([\d.]+)", console.run("echo UP=$(cut -d ' ' -f 1 /proc/uptime)"))
        print(f"now is {up.group(1)}" if up else "no time")
        console.run(f"tail -n {lines} {LOG} > /tmp/use_log.tail 2>/dev/null")
        print(read_file(console, "/tmp/use_log.tail").decode(errors="replace"))
        console.run("rm -f /tmp/use_log.tail")
        found = re.findall(r"^(/\S+\.mark)\s*$", console.run(f"ls -1 {PLACES} 2>/dev/null").replace("\r", ""), re.M)
        for path in found:
            here = os.path.join(folder, os.path.basename(path))
            if os.path.exists(here) and not everything:
                continue
            with open(here, "wb") as out:
                out.write(read_file(console, path))
            show(here)
    finally:
        console.send("exit\n")
        console.until("login:", 5)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("what", choices=["fetch", "show"])
    parser.add_argument("where", nargs="+")
    parser.add_argument("--lines", type=int, default=80)
    parser.add_argument("--all", action="store_true", help="also the marks that are here already")
    parser.add_argument("--host", default="192.168.1.77")
    parser.add_argument("--port", type=int, default=6638)
    a = parser.parse_args()
    if a.what == "show":
        for path in a.where:
            show(path)
    else:
        fetch(a.where[0], a.lines, a.all, a.host, a.port)


if __name__ == "__main__":
    main()
