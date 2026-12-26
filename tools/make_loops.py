#!/usr/bin/env python3
"""Makes the files of the factory sounds for SAMPLER: the loops and hits of tools/factory_sounds/loops.py.

usage: python3 tools/make_loops.py DEMO_TEST OUT [NAME...]     DEMO_TEST: the built tests/demo_test, which plays them

Each one is a small song of factory sounds. It is played twice in a row and the second time is kept, so that the tails of the end
are in the beginning, and the loop closes. Then it goes through a worn tape or an old converter. Needs numpy.
"""
import concurrent.futures
import os
import subprocess
import sys
import tempfile

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from factory_sounds.loops import DRUMS, LOOPS, ROOM  # noqa: E402
from make_demos import Song  # noqa: E402

RATE = 24000  # 12 kHz of treble is what a loop from a record has


def rows(track):
    """(kind of track, its steps) for each track it takes on the box, which plays one new note per step."""
    if track[0] == "drums":
        yield {i + 1: (DRUMS[c.upper()], 112 if c.isupper() else 62) for i, c in enumerate(track[2]) if c != "."}
        return
    events = [e.split(":") for e in track[2].split()]
    for voice in range(max(e[1].count(",") + 1 for e in events)):
        yield {int(at): (notes.split(",")[voice], int(vel), f"gate={length}")
               for at, notes, length, vel in events if voice <= notes.count(",")}


def song(name, spec):
    s = Song(name, spec["bpm"], spec["swing"], "c", "minor")
    s.fx(**ROOM)
    number = 0
    for track in spec["tracks"]:
        for steps in rows(track):
            number += 1
            level, send = track[3], track[4]
            engine, knobs = (track[5], track[6]) if track[0] == "notes" else ("kit", {})
            s.sound(number, track[1], dict(level=level), engine, fxsend=send, **knobs)
            s.pattern(number, 1, steps, length=spec["bars"] * 16)
    assert number <= 8, name
    s.scene(spec["bars"] * 2 if spec["slices"] > 1 else spec["bars"], (1,) * 8)
    return s


def read(path):
    data = open(path, "rb").read()
    x = np.frombuffer(data[44:], "<i2").astype(np.float64) / 32768
    return x.reshape(-1, 2).mean(axis=1)


def band(x, low, high):
    """Round and round, so that a loop stays one."""
    s, f = np.fft.rfft(x), np.fft.rfftfreq(len(x), 1 / 48000)
    s *= 1 / np.sqrt(1 + (f / high) ** 6) * (f / low) ** 2 / (1 + (f / low) ** 2)
    return np.fft.irfft(s, len(x))


def treat(x, name, spec):
    random = np.random.default_rng(sum(name.encode()))
    n = len(x)
    if spec.get("speed"):  # a record at the wrong speed: shorter and higher
        ratio = 2 ** (spec["speed"] / 12)
        x = np.interp(np.arange(int(n / ratio)) * ratio, np.arange(n + 1), np.append(x, x[0]))
        n = len(x)
    x = x / (np.max(np.abs(x)) + 1e-9)
    tape = spec.get("tape", 0)
    if tape:
        t = np.arange(n) / n
        turns = max(1, round(n / 48000 * 0.6))  # whole turns, or the loop would jump
        shift = 38 * tape * np.sin(2 * np.pi * turns * t) + 4 * tape * np.sin(2 * np.pi * turns * 11 * t)
        x = np.interp((np.arange(n) + shift) % n, np.arange(n + 1), np.append(x, x[0]))
        drive = 1 + 1.6 * tape
        x = band(np.tanh(drive * x) / np.tanh(drive), 30 + 25 * tape, 11000 / (1 + 0.9 * tape))
    if spec.get("crush"):
        steps = 2 ** (11 - 5 * spec["crush"])
        x = np.round(x * steps) / steps
    if spec.get("crackle"):
        clicks = np.zeros(n)
        for at in random.integers(0, n - 200, int(n / 48000 * 14)):
            size = int(random.integers(12, 90))
            clicks[at:at + size] += random.standard_normal(size) * np.exp(-np.arange(size) / size * 4) * random.random() ** 3 * 6
        hiss = band(random.standard_normal(n), 300, 5000)
        x = x + spec["crackle"] * (clicks + 0.35 * hiss / hiss.std())
        if not spec["tracks"]:  # nothing but noise: the clicks may not stand out so far
            x = np.tanh(x / (3 * x.std()))
    return x


def make(name, spec, path, out):
    x = read(path)
    if spec["slices"] > 1:
        bar = 48000 * 240 / spec["bpm"]
        n = int(round(bar * spec["bars"]))
        start = min(len(x) - n, n)
        blend = np.linspace(0, 1, 720)  # into what came before the start, so that the end meets it
        before = x[start - 720:start].copy()
        x = x[start:start + n].copy()
        x[-720:] = x[-720:] * (1 - blend) + before * blend
        x = treat(x, name, spec)
    else:
        n = int(spec["seconds"] * 48000)
        x = x[:n + 9600]
        loud = np.nonzero(np.abs(x) > 0.02 * (np.max(np.abs(x)) + 1e-9))[0]
        x = x[max(0, loud[0] - 100) if len(loud) else 0:][:n]
        if spec.get("reverse"):  # without the silence at its end, which would come first
            x = x[:np.nonzero(np.abs(x) > 0.01 * np.max(np.abs(x)))[0][-1] + 1]
            n = len(x)
        x = np.append(x, np.zeros(n - len(x)))
        fade = int(n * (0.35 if len(loud) else 0.05))
        x[n - fade:] *= np.cos(np.linspace(0, np.pi / 2, fade)) ** 2
        if spec.get("reverse"):
            x = x[::-1]
        x = treat(x, name, spec)
        if spec["tracks"]:
            x[:64] *= np.linspace(0, 1, 64)
        x[-480:] *= np.linspace(1, 0, 480)
    m = int(round(len(x) * RATE / 48000)) // 2 * 2
    x = np.fft.irfft(np.fft.rfft(x)[:m // 2 + 1], m)
    x = np.round(x / np.max(np.abs(x)) * 30000 * spec.get("level", 1)).astype("<i2").tobytes()
    head = b"RIFF" + (36 + len(x)).to_bytes(4, "little") + b"WAVEfmt " + (16).to_bytes(4, "little")
    head += b"".join(v.to_bytes(b, "little") for v, b in ((1, 2), (1, 2), (RATE, 4), (RATE * 2, 4), (2, 2), (16, 2)))
    with open(os.path.join(out, name + ".wav"), "wb") as f:
        f.write(head + b"data" + len(x).to_bytes(4, "little") + x)
    return f"{(len(x) + 44) / 1000:6.0f} KB  {name}"


def main():
    if len(sys.argv) < 3:
        raise SystemExit(__doc__)
    program, out, names = os.path.abspath(sys.argv[1]), sys.argv[2], sys.argv[3:]
    os.makedirs(out, exist_ok=True)
    chosen = {n: s for n, s in LOOPS.items() if not names or n in names}
    with tempfile.TemporaryDirectory() as work:
        parts = 3
        for i, (name, spec) in enumerate(chosen.items()):
            song(name, spec).write(os.path.join(work, f"in{i % parts}"))
        folders = [i for i in range(parts) if os.path.isdir(os.path.join(work, f"in{i}"))]
        with concurrent.futures.ThreadPoolExecutor(parts) as pool:
            list(pool.map(lambda i: subprocess.run([program, os.path.join(work, "wav"), "bundles", os.path.join(work, f"in{i}")], check=True), folders))
        for name, spec in chosen.items():
            print(make(name, spec, os.path.join(work, "wav", name + ".wav"), out))
    print(f"{sum(os.path.getsize(os.path.join(out, n + '.wav')) for n in chosen) / 1e6:.1f} MB")


if __name__ == "__main__":
    main()
