#!/usr/bin/env python3
"""Makes the sample files of the factory sounds for SF2 from free recordings.

usage: python3 tools/make_samples.py RECORDINGS OUT [NAME...]

RECORDINGS has `vsco` (VSCO 2 Community Edition by Versilian Studios, CC0) and `fluidr3` (FluidR3_GM.sf2 by Frank Wen, MIT).
presets/samples/README.md says where to get them. What is made of them is in tools/factory_sounds/instruments.py. Each
instrument becomes a SoundFont of its own, mono and small, because a track keeps its whole file in RAM. Needs numpy and ffmpeg.
"""
import concurrent.futures
import glob
import os
import re
import struct
import subprocess
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from factory_sounds import instruments  # noqa: E402

NOTES = {n: i for i, n in enumerate("C C# D D# E F F# G G# A A# B".split())}
ATTACK, HOLD, DECAY, SUSTAIN, RELEASE, ATTENUATION, FINE, SAMPLE, MODES, ROOT = 34, 35, 36, 37, 38, 48, 52, 53, 54, 58


class Zone:
    """One recording and the keys it plays. loop is None or (start, end) in samples."""

    def __init__(self, x, rate, root, cents=0.0, loop=None, gens=None):
        self.x, self.rate, self.root, self.cents, self.loop, self.gens = x, rate, root, cents, loop, dict(gens or {})
        self.low, self.high = 0, 127


def load(path, rate):
    raw = subprocess.run(["ffmpeg", "-v", "error", "-i", path, "-ac", "1", "-ar", str(rate), "-f", "f32le", "-"],
                         capture_output=True, check=True).stdout
    return np.frombuffer(raw, np.float32).astype(np.float64)


def resample(x, length):
    """The same sound in `length` samples."""
    if length == len(x):
        return x
    spectrum = np.fft.rfft(x)
    out = np.zeros(length // 2 + 1, complex)
    n = min(len(out), len(spectrum))
    out[:n] = spectrum[:n]
    return np.fft.irfft(out, length) * (length / len(x))


def rms(x):
    return float(np.sqrt(np.mean(x * x) + 1e-18))


def loudest(x, rate):
    n = max(1, int(0.3 * rate))
    return max(rms(x[i:i + n]) for i in range(0, max(1, len(x) - n // 2), n // 2))


def onset(x, rate, before=0.004):
    """Cuts the silence in front of a note."""
    n = max(1, rate // 1000)
    level = np.sqrt(np.convolve(x * x, np.ones(n) / n, "same"))
    start = int(np.argmax(level > 0.03 * level.max()))
    x = x[max(0, start - int(before * rate)):].copy()
    ramp = min(len(x), max(1, int(before * rate * 0.7)))
    x[:ramp] *= np.linspace(0, 1, ramp)
    return x


def rough_pitch(x, rate):
    """The key of a note by autocorrelation, good to about a semitone."""
    part = x[int(0.1 * rate):int(0.1 * rate) + rate // 2]
    if len(part) < rate // 8:
        part = x
    part = part * np.hanning(len(part))
    auto = np.fft.irfft(np.abs(np.fft.rfft(part, 2 * len(part))) ** 2)[:len(part)]
    low, high = int(rate / 4500), int(rate / 28)
    dip = low + int(np.argmax(auto[low:high] < 0.3 * auto[0])) if np.any(auto[low:high] < 0.3 * auto[0]) else low
    seen = auto[dip:high]
    first = dip + int(np.argmax(seen > 0.88 * seen.max()))
    while first + 1 < len(auto) and auto[first + 1] > auto[first]:
        first += 1
    return 69 + 12 * np.log2(rate / first / 440)


def fine_pitch(x, rate, key):
    """How many cents a note is off its key."""
    part = x[int(0.08 * rate):int(0.08 * rate) + rate]
    part = part * np.hanning(len(part))
    size = 1 << 18
    spectrum = np.abs(np.fft.rfft(part, size))
    best = (-1.0, 0.0)
    for cents in range(-70, 71, 2):
        f = 440 * 2 ** ((key - 69 + cents / 100) / 12)
        bins = [int(round(f * h * size / rate)) for h in range(1, 7) if f * h < rate * 0.45]
        best = max(best, (sum(float(spectrum[b]) for b in bins), float(cents)))
    return best[1]


def crossfade_loop(x, rate, seconds, start_at):
    """Cuts a held note to `seconds` and gives it a loop that nobody should hear."""
    end = min(len(x) - 1, int(seconds * rate))
    fade, span = int(min(0.35, seconds * 0.2) * rate), int(0.03 * rate)
    guess = max(fade + 1, min(int(start_at * rate), end - 2 * fade - span))
    # The start of the loop goes where the wave runs most like it does at the end
    tail = x[end - fade:end]
    options = [(float(np.dot(tail, x[a - fade:a])) / (rms(x[a - fade:a]) + 1e-9), a)
               for a in range(max(fade, guess - span), min(guess + span, end - 2 * fade))]
    alike, start = max(options)
    alike = alike / (rms(tail) * fade + 1e-9)
    x = x[:end].copy()
    slope = np.linspace(1.0, rms(x[start - fade:start]) / rms(tail), end - start)
    x[start:end] *= slope
    ramp = np.linspace(0, 1, fade)
    # Waves that run together are mixed by level, others by power
    k = 0.5 + 0.5 * (1 - min(1.0, max(0.0, alike)))
    x[end - fade:end] = x[end - fade:end] * (1 - ramp) ** (1.5 - k) + x[start - fade:start] * ramp ** (1.5 - k)
    return x, (start, end)


def fade_out(x, rate, seconds):
    x = x[:int(seconds * rate)].copy()
    n = min(len(x), int(min(0.6, seconds * 0.4) * rate))
    x[len(x) - n:] *= np.cos(np.linspace(0, np.pi / 2, n)) ** 2
    return x


def frozen(x, rate, seconds, seed):
    """The colour of a note without its time: the same spectrum with random phases, which is a loop by itself."""
    n = int(seconds * rate) // 2 * 2
    part = np.resize(x[int(0.25 * rate):int(0.25 * rate) + n], n) * np.hanning(n)
    spectrum = np.abs(np.fft.rfft(part))
    spectrum[:int(35 * seconds)] = 0
    random = np.random.default_rng(seed)
    return np.fft.irfft(spectrum * np.exp(2j * np.pi * random.random(len(spectrum))), n)


def vsco(root, spec, rate):
    """The recordings of a folder. The library counts octaves in more than one way, so the notes are measured."""
    zones = []
    for part in spec["from"]:
        folder, low, high = part if isinstance(part, tuple) else (part, 0, 127)
        paths = sorted(p for p in glob.glob(os.path.join(glob.escape(os.path.join(root, "vsco", folder)), "*.wav"))
                       if not re.search(r"_1_2\.|_v1_2\.", p))
        notes = []
        for path in paths:
            m = re.search(r"[_ ]([A-G]#?)(\d)(?=[_.])", os.path.basename(path))
            x = onset(load(path, rate), rate)
            notes.append((NOTES[m[1]] + 12 * int(m[2]) + 12, x))
        shift = int(np.median([round((rough_pitch(x, rate) - key) / 12) for key, x in notes])) * 12
        for key, x in notes:
            if low <= key + shift <= high:
                zones.append(Zone(x / loudest(x, rate), rate, key + shift, fine_pitch(x, rate, key + shift)))
    return zones


class Font:
    """What is needed of an SF2 file."""

    def __init__(self, path):
        with open(path, "rb") as f:
            self.data = f.read()
        self.tables = {}
        for kind, at, n in self.chunks(12, len(self.data)):
            if kind == b"LIST":
                for inner, a, m in self.chunks(at + 4, at + n):
                    self.tables[inner.decode("latin1")] = (a, m)
        rows = lambda name, form: list(struct.iter_unpack(form, self.data[self.tables[name][0]:sum(self.tables[name])]))
        self.phdr, self.pbag, self.pgen = rows("phdr", "<20sHHHIII"), rows("pbag", "<HH"), rows("pgen", "<Hh")
        self.inst, self.ibag, self.igen = rows("inst", "<20sH"), rows("ibag", "<HH"), rows("igen", "<Hh")
        self.shdr = rows("shdr", "<20sIIIIIBbHH")

    def chunks(self, at, end):
        while at + 8 <= end:
            n = struct.unpack_from("<I", self.data, at + 4)[0]
            yield self.data[at:at + 4], at + 8, n
            at += 8 + n + (n & 1)

    @staticmethod
    def merged(bags, gens, first, last, final):
        """The zones of a preset or an instrument, each with what the first, global one sets for all."""
        common, out = {}, []
        for b in range(first, last):
            own = dict(gens[bags[b][0]:bags[b + 1][0]])
            if final in own:
                out.append({**common, **own})
            elif b == first:
                common = own
        return out

    def zones(self, number, velocity):
        at = next(i for i, p in enumerate(self.phdr[:-1]) if p[1] == number and p[2] == 0)
        inside = lambda g, id, v: id not in g or (g[id] & 0xff) <= v <= (g[id] >> 8 & 0xff)
        out = []
        for p in self.merged(self.pbag, self.pgen, self.phdr[at][3], self.phdr[at + 1][3], 41):
            if not inside(p, 44, velocity):
                continue
            k = p[41]
            for g in self.merged(self.ibag, self.igen, self.inst[k][1], self.inst[k + 1][1], SAMPLE):
                s = self.shdr[g[SAMPLE]]
                if not inside(g, 44, velocity) or s[9] & 0x7fff == 2:  # the right side of a stereo pair
                    continue
                a = self.tables["smpl"][0]
                x = np.frombuffer(self.data[a + s[1] * 2:a + s[2] * 2], "<i2") / 32768.0
                for id, v in p.items():
                    if id not in (41, 43, 44) and id in (8, 9, 11, 26, 33, 34, 35, 36, 37, 38, 48, 51, 52):
                        g[id] = g.get(id, {8: 13500, 33: -12000, 34: -12000, 35: -12000, 36: -12000, 38: -12000}.get(id, 0)) + v
                root = g.pop(ROOT, s[6])
                cents = -(g.pop(FINE, 0) + 100 * g.pop(51, 0) + s[7])
                loop = (s[3] - s[1], s[4] - s[1]) if g.get(MODES, 0) & 1 and s[4] - s[3] > 8 else None
                z = Zone(x.astype(np.float64), s[5], root, float(cents), loop,
                         {i: v for i, v in g.items() if i in (7, 8, 9, 11, 25, 26, 27, 28, 29, 30, 33, 34, 35, 36, 37, 38, 48)})
                z.low, z.high = g.get(43, 0x7f00) & 0xff, g.get(43, 0x7f00) >> 8 & 0xff
                out.append(z)
        return out


def fluid(root, spec, rate):
    path = glob.glob(os.path.join(root, "fluidr3", "**", "FluidR3_GM.sf2"), recursive=True)[0]
    zones = {}
    for z in Font(path).zones(spec["preset"], spec.get("velocity", 100)):
        best = zones.setdefault(z.root * 100 + round(z.cents), z)  # one of several layers of a note
        if len(z.x) > len(best.x):
            zones[z.root * 100 + round(z.cents)] = z
    out = []
    for z in zones.values():
        ratio = min(1.0, rate / z.rate)
        if z.loop:  # the loop has to stay a whole number of samples
            ratio = round((z.loop[1] - z.loop[0]) * ratio) / (z.loop[1] - z.loop[0])
        length = max(16, int(round(len(z.x) * ratio)))
        true = length / len(z.x)
        if z.loop:
            size, start = round((z.loop[1] - z.loop[0]) * true), round(z.loop[0] * true)
            z.loop = (start, min(length, start + size))
        z.x, z.rate = resample(z.x, length), z.rate * true
        if spec.get("tune"):  # the font has it wrong
            z.cents = fine_pitch(z.x, int(round(z.rate)), z.root)
        out.append(z)
    return out


def thin(zones, step):
    """No two recordings closer than `step` keys, and every key played by the nearest one."""
    zones.sort(key=lambda z: z.root + z.cents / 100)
    kept = []
    for z in zones:
        if not kept or z.root - kept[-1].root >= step:
            kept.append(z)
    for i, z in enumerate(kept):
        z.low = 0 if i == 0 else kept[i - 1].high + 1
        z.high = 127 if i == len(kept) - 1 else (z.root + kept[i + 1].root + 1) // 2
    return kept


def timecents(seconds):
    return int(round(1200 * np.log2(max(seconds, 0.001))))


def shape(z, spec, seed):
    """Length, loop and treatment of one recording."""
    rate, seconds = z.rate, spec["seconds"]
    if not spec.get("frozen"):  # high notes die away sooner, and a loop of them needs less time
        seconds *= min(1.0, 2 ** ((62 - z.root) / 36))
    if "treat" in spec:
        z.x = spec["treat"](z.x, rate, z.root)
    if spec.get("reverse"):
        z.x, z.loop = onset(fade_out(z.x, rate, seconds)[::-1], rate), None
    elif spec.get("frozen"):
        z.x = frozen(z.x, rate, seconds, seed)
        z.x, z.loop = z.x / rms(z.x), (0, len(z.x))
    elif z.loop and z.loop[1] <= seconds * rate * 1.6:
        z.x = z.x[:z.loop[1]]
    elif spec.get("held"):
        z.x, z.loop = crossfade_loop(z.x, rate, min(seconds, len(z.x) / rate - 0.05), min(spec["held"], len(z.x) / rate * 0.4))
    else:
        z.x, z.loop = fade_out(z.x, rate, seconds), None
        for id in (HOLD, DECAY, SUSTAIN):  # the recording dies away by itself
            z.gens.pop(id, None)
    if "attack" in spec:
        z.gens[ATTACK] = timecents(spec["attack"])
    if "release" in spec:
        z.gens[RELEASE] = timecents(spec["release"])
    if "decay" in spec:
        z.gens[DECAY], z.gens[SUSTAIN] = timecents(spec["decay"]), 1000


def write_font(path, name, zones, wide):
    """An SF2 with one preset. wide: a second, detuned copy of each recording on the other side, without more RAM."""
    peak = max(float(np.max(np.abs(z.x))) for z in zones)
    smpl, shdr, ibag, igen = bytearray(), bytearray(), bytearray(), bytearray()
    gens = 0
    for i, z in enumerate(zones):
        start = len(smpl) // 2
        x = z.x
        loop = z.loop or (0, len(x))
        tail = np.resize(x[loop[0]:loop[1]], 16) if z.loop else np.zeros(16)
        smpl += np.round(np.concatenate([x, tail, np.zeros(46)]) / peak * 32000).astype("<i2").tobytes()
        rate = int(round(z.rate))
        cents = z.cents + 1200 * np.log2(rate / z.rate)
        shdr += struct.pack("<20sIIIIIBbHH", f"{name[:14]} {i}".encode(), start, start + len(x) + 16, start + loop[0],
                            start + loop[1], rate, z.root, 0, 0, 1)
        for side in ((0,) if not wide else (-1, 1)):
            ibag += struct.pack("<HH", gens, 0)
            own = dict(z.gens)
            own[FINE] = int(round(-cents + side * wide))
            own[MODES] = 1 if z.loop else 0
            if side:
                own[17] = side * 330
                if side > 0 and z.loop:
                    own[0] = min(int(z.rate * 0.012), 32000)  # a little later in the recording
            items = [(43, z.low | z.high << 8)] + sorted(own.items()) + [(SAMPLE, i)]
            for id, v in items:
                igen += struct.pack("<HH", id, v & 0xffff)
            gens += len(items)
    ibag += struct.pack("<HH", gens, 0)
    igen += struct.pack("<HH", 0, 0)
    shdr += struct.pack("<20sIIIIIBbHH", b"EOS", 0, 0, 0, 0, 0, 0, 0, 0, 0)
    count = len(zones) * (2 if wide else 1)
    chunk = lambda kind, data: kind + struct.pack("<I", len(data)) + bytes(data) + (b"\0" if len(data) & 1 else b"")
    text = lambda s: s.encode("ascii") + b"\0" * (2 - len(s) % 2)
    info = chunk(b"ifil", struct.pack("<HH", 2, 1)) + chunk(b"isng", text("EMU8000")) + chunk(b"INAM", text(name))
    pdta = (chunk(b"phdr", struct.pack("<20sHHHIII", name[:19].encode(), 0, 0, 0, 0, 0, 0) + struct.pack("<20sHHHIII", b"EOP", 0, 0, 1, 0, 0, 0))
            + chunk(b"pbag", struct.pack("<HHHH", 0, 0, 1, 0)) + chunk(b"pmod", b"\0" * 10) + chunk(b"pgen", struct.pack("<HHHH", 41, 0, 0, 0))
            + chunk(b"inst", struct.pack("<20sH", name[:19].encode(), 0) + struct.pack("<20sH", b"EOI", count))
            + chunk(b"ibag", ibag) + chunk(b"imod", b"\0" * 10) + chunk(b"igen", igen) + chunk(b"shdr", shdr))
    body = b"sfbk" + chunk(b"LIST", b"INFO" + info) + chunk(b"LIST", b"sdta" + chunk(b"smpl", smpl)) + chunk(b"LIST", b"pdta" + pdta)
    with open(path, "wb") as f:
        f.write(chunk(b"RIFF", body))


def make(task):
    root, out, name, spec = task
    rate = spec.get("rate", 24000)
    zones = (fluid if "preset" in spec else vsco)(root, spec, rate)
    zones = thin([z for z in zones if spec.get("low", 0) <= z.root <= spec.get("high", 127)], spec.get("step", 4))
    for i, z in enumerate(zones):
        shape(z, spec, sum(name.encode()) * 100 + i)
    path = os.path.join(out, name + ".sf2")
    write_font(path, name, zones, spec.get("wide", 0))
    return f"{os.path.getsize(path) / 1000:7.0f} KB  {name}: " + " ".join(f"{z.root}{z.cents:+.0f}" + ("o" if z.loop else "") for z in zones)


def main():
    if len(sys.argv) < 3:
        raise SystemExit(__doc__)
    root, out, names = sys.argv[1], sys.argv[2], sys.argv[3:]
    os.makedirs(out, exist_ok=True)
    tasks = [(root, out, n, s) for n, s in instruments.INSTRUMENTS.items() if not names or n in names]
    with concurrent.futures.ProcessPoolExecutor(4) as pool:
        for line in pool.map(make, tasks):
            print(line)
    print(f"{sum(os.path.getsize(p) for p in glob.glob(os.path.join(out, '*.sf2'))) / 1e6:.1f} MB in {out}")


if __name__ == "__main__":
    main()
