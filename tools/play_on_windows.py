#!/usr/bin/env python3
"""For WSL: plays raw S16 stereo, 48 kHz, from standard input on the default Windows output.

    monad-pico-web --mk3 --pipe-audio tools/play_on_windows.py
    tools/play_on_windows.py [--blocks N] [--effects] < FILE

--blocks N   blocks of 10 ms on their way to the sound card, which is the delay (default 6, at least 4)
--effects    with the sound effects of the PC, such as Dolby

WSL's own way to the Windows sound card crackles. This one gives the player (windows_player.cs) a block whenever it asks
for one: left to itself, the bridge between the two buffers over a second.

The player is started again when it ends, or when Windows changes its default output. Until it is back, the sound is
read and dropped at its normal pace, so that the song goes on.
"""
import argparse
import os
import signal
import subprocess
import sys
import time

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
    wait = 1.0
    while True:
        started = time.monotonic()
        if not play([POWERSHELL, "-NoProfile", "-Command", command]):
            return
        # A player that fails at once, as with no output device, is tried less and less often.
        wait = 1.0 if time.monotonic() - started > 10 else min(wait * 2, 10.0)
        if not drop(wait):
            return
        print("play_on_windows: starting the player again", file=sys.stderr, flush=True)


def play(command):
    """Plays until the input ends, which returns False, or until the player ends, which returns True."""
    player = subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE, bufsize=0)
    try:
        while asked := os.read(player.stdout.fileno(), 64):
            for _ in asked:
                block = read_block()
                if block is None:
                    return False
                data = memoryview(block)
                while data:
                    data = data[player.stdin.write(data):]
        return True
    except OSError:  # the player went while it was written to
        return True
    finally:
        player.stdin.close()
        player.wait()


def drop(seconds):
    """Reads and drops the input at the pace of playback. False if it ended."""
    due = time.monotonic()
    for _ in range(int(seconds * 100)):
        if read_block() is None:
            return False
        due += 0.01
        time.sleep(max(0.0, due - time.monotonic()))
    return True


if __name__ == "__main__":
    main()
