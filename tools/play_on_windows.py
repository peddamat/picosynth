#!/usr/bin/env python3
"""For WSL: plays raw S16 stereo, 48 kHz, from standard input on the default Windows output.

    monad-pico-web --mk3 --pipe-audio tools/play_on_windows.py
    tools/play_on_windows.py [--blocks N] [--effects] < FILE

--blocks N   blocks of 10 ms on their way to the sound card, which is the delay (default 6, at least 4)
--effects    with the sound effects of the PC, such as Dolby

WSL's own way to the Windows sound card crackles. This one gives the player (windows_player.cs) a block whenever it asks
for one: left to itself, the bridge between the two buffers over a second.
"""
import argparse
import os
import signal
import subprocess
import sys

BLOCK = 480 * 4
POWERSHELL = "/mnt/c/Windows/System32/WindowsPowerShell/v1.0/powershell.exe"


def read_block():
    data = b""
    while len(data) < BLOCK:
        more = os.read(0, BLOCK - len(data))
        if not more:
            return None
        data += more
    return data


def main():
    args = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    args.add_argument("--blocks", type=int, default=6)
    args.add_argument("--effects", action="store_true")
    args = args.parse_args()
    signal.signal(signal.SIGINT, signal.SIG_IGN)  # Ctrl+C is for the program, whose end closes the input

    source = os.path.join(os.path.dirname(os.path.abspath(__file__)), "windows_player.cs")
    source = subprocess.run(["wslpath", "-w", source], check=True, capture_output=True, text=True).stdout.strip()
    command = "Add-Type -LiteralPath '%s'; [WasapiPlayer]::Run(%d, 3, $%s)" % (
        source.replace("'", "''"), max(4, args.blocks), str(args.effects).lower())
    player = subprocess.Popen([POWERSHELL, "-NoProfile", "-Command", command], stdin=subprocess.PIPE,
                              stdout=subprocess.PIPE)
    try:
        while asked := os.read(player.stdout.fileno(), 64):
            blocks = [read_block() for _ in asked]
            if None in blocks:
                break
            player.stdin.write(b"".join(blocks))
            player.stdin.flush()
        player.stdin.close()
    except BrokenPipeError:
        pass
    sys.exit(player.wait())


if __name__ == "__main__":
    main()
