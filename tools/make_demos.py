#!/usr/bin/env python3
"""Writes the demo songs in demos/: original music, with samples that are computed here and copied from nowhere.

    python3 tools/make_demos.py [FOLDER [NAME...]]

Every demo is a bundle (docs/PROJECT_FORMAT.md). Change the music here and run it again. `demo_test FOLDER` turns
the demos into WAV files for listening.

More songs are modules in tools/demo_songs: each imports what it needs from make_demos and has a function
`song()` that returns a Song. NAME is the name of such a module, and then only those are written.
"""
import importlib, math, os, pkgutil, random, re, shutil, struct, sys, zlib

RATE = 48000


# ---- Files -----------------------------------------------------------------------------------------

def wav(samples, peak=0.85):
    top = max(abs(s) for s in samples)
    data = b"".join(struct.pack("<h", int(round(s / top * peak * 32767))) for s in samples)
    head = struct.pack("<4sI4s4sIHHIIHH4sI", b"RIFF", 36 + len(data), b"WAVE", b"fmt ", 16, 1, 1, RATE, RATE * 2, 2,
                       16, b"data", len(data))
    return head + data


def chunk(name, body):
    return name + struct.pack("<I", len(body)) + body + b"\0" * (len(body) & 1)


def soundfont(presets):
    """presets: (name, partials, attack, decay, sustain in dB below full, release). Each is one looped sample.

    A partial is (cycles in the loop, level). The loop holds 40 periods of the note, so 40 is the
    fundamental, and 81 next to 80 beats slowly like two detuned strings.
    """
    period, periods = 200, 40
    loop = period * periods
    smpl = shdr = phdr = pbag = pgen = inst = ibag = igen = b""
    time = lambda seconds: int(round(1200 * math.log2(seconds)))
    for i, (name, partials, attack, decay, sustain, release) in enumerate(presets):
        phase = [0.7 * k * k for k in range(len(partials))]  # spread, for a lower peak
        wave = [sum(level * math.sin(2 * math.pi * c * n / loop + p) for (c, level), p in zip(partials, phase))
                for n in range(loop)]
        top = max(abs(w) for w in wave)
        ints = [int(round(w / top * 22000)) for w in wave]
        start = len(smpl) // 2
        body = ints + ints[:16]  # the interpolation reads past the end of the loop
        smpl += struct.pack(f"<{len(body)}h", *body) + b"\0" * 92
        label = name.encode().ljust(20, b"\0")
        shdr += label + struct.pack("<5IBbHH", start, start + len(body), start + 8, start + loop + 8,
                                    round(261.6256 * period), 60, 0, 0, 1)
        phdr += label + struct.pack("<HHHIII", i, 0, i, 0, 0, 0)
        pbag += struct.pack("<HH", i, 0)
        pgen += struct.pack("<HH", 41, i)
        inst += label + struct.pack("<H", i)
        ibag += struct.pack("<HH", i * 6, 0)
        for gen, value in ((34, time(attack)), (36, time(decay)), (37, sustain * 10), (38, time(release)), (54, 1),
                           (53, i)):
            igen += struct.pack("<Hh", gen, value)
    n = len(presets)
    phdr += b"EOP".ljust(20, b"\0") + struct.pack("<HHHIII", 0, 0, n, 0, 0, 0)
    pbag += struct.pack("<HH", n, 0)
    inst += b"EOI".ljust(20, b"\0") + struct.pack("<H", n)
    ibag += struct.pack("<HH", n * 6, 0)
    shdr += b"EOS".ljust(46, b"\0")
    tables = (chunk(b"phdr", phdr) + chunk(b"pbag", pbag) + chunk(b"pmod", bytes(10)) + chunk(b"pgen", pgen + bytes(4)) +
              chunk(b"inst", inst) + chunk(b"ibag", ibag) + chunk(b"imod", bytes(10)) + chunk(b"igen", igen + bytes(4)) +
              chunk(b"shdr", shdr))
    info = chunk(b"ifil", struct.pack("<HH", 2, 1)) + chunk(b"INAM", b"picosynth demo\0\0")
    return chunk(b"RIFF", b"sfbk" + chunk(b"LIST", b"INFO" + info) + chunk(b"LIST", b"sdta" + chunk(b"smpl", smpl)) +
                 chunk(b"LIST", b"pdta" + tables))


# ---- Samples ---------------------------------------------------------------------------------------

def drum_loop(bpm, kicks, snares, hats, seed):
    """One bar. Steps count from 0, and hats is a list of 16 levels. Slice N of 16 is step N."""
    noise = random.Random(seed)
    step = int(RATE * 60 / bpm / 4)
    out = [0.0] * (step * 16)

    def add(at, seconds, sound):
        start = at * step
        last = 0.0
        for n in range(min(int(seconds * RATE), len(out) - start)):
            white = noise.random() * 2 - 1
            out[start + n] += sound(n / RATE, white, white - last)
            last = white

    for s, level in kicks:
        add(s, 0.28, lambda t, w, h: level * math.exp(-t * 13) *
            math.sin(2 * math.pi * (47 * t + 2.6 * (1 - math.exp(-t * 38)))) + 0.25 * h * math.exp(-t * 700))
    for s, level in snares:
        add(s, 0.22, lambda t, w, h: level * (0.55 * math.exp(-t * 26) * math.sin(2 * math.pi * 188 * t) +
                                              0.42 * math.exp(-t * 19) * (0.4 * w + 0.6 * h)))
    for s, level in enumerate(hats):
        if level:
            add(s, 0.07, lambda t, w, h: level * 0.3 * h * math.exp(-t * 75))
    return [math.tanh(1.5 * v) for v in out]


def clap(seed):
    noise = random.Random(seed)
    out, low, band = [], 0.0, 0.0
    for n in range(int(0.35 * RATE)):
        t = n / RATE
        bursts = sum(math.exp(-(t - d) * 260) for d in (0.0, 0.011, 0.023) if t >= d)
        tail = 0.7 * math.exp(-(t - 0.03) * 17) if t >= 0.03 else 0.0
        band += 0.17 * (noise.random() * 2 - 1 - low - 0.7 * band)  # a band-pass around 1.3 kHz
        low += 0.17 * band
        out.append(band * (bursts + tail))
    return out


def bell(seconds):
    """A struck bar, tuned to C (note 48 plays it as it is)."""
    partials = ((1.0, 1.0, 2.6), (2.756, 0.5, 4.5), (5.404, 0.22, 9.0), (8.933, 0.09, 16.0))
    count = int(seconds * RATE)
    return [sum(level * math.exp(-n / RATE * fall) * math.sin(2 * math.pi * 523.251 * ratio * n / RATE)
                for ratio, level, fall in partials) * min(1.0, n / 48, (count - n) / 2400) for n in range(count)]


# ---- Songs -----------------------------------------------------------------------------------------

NOTES = {"c": 0, "c#": 1, "d": 2, "d#": 3, "e": 4, "f": 5, "f#": 6, "g": 7, "g#": 8, "a": 9, "a#": 10, "b": 11}


def note(name):
    """a3 is 57, c4 is 60."""
    return NOTES[name[:-1]] + 12 * (int(name[-1]) + 1) if isinstance(name, str) else name


class Song:
    def __init__(self, name, bpm, swing, root, scale):
        self.name, self.files, self.tracks, self.body = name, {}, {}, []
        self.head = ["monad-project 2", f'meta title="{name}" author="picosynth"', f"tempo bpm={bpm} swing={swing}",
                     f"key root={root} scale={scale}"]
        self.scenes = []

    def fx(self, **values):
        self.head.append("fx " + " ".join(f"{k.replace('_', '.', 1)}={v}" for k, v in values.items()))

    def macro(self, number, value, **targets):
        self.head.append(f"macro {number} value={value} " + " ".join(f"{k}={v}" for k, v in targets.items()))

    def track(self, number, engine, mixer, params, file=None, data=None):
        self.body.append(f"track {number} engine={engine} " + " ".join(f"{k}={v}" for k, v in mixer.items()))
        self.body.append(f"param {number} " + " ".join(f"{k}={v}" for k, v in params.items()))
        if file:
            self.files[file] = data
            self.body.append(f'file {number} path="{file}" mono=off bytes={len(data)} crc32={zlib.crc32(data):08x}')

    def sound(self, number, name, mixer, engine=None, **params):
        """A track with a factory sound. params change its knobs, and fxsend is 0 unless it is one of them."""
        with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "presets", "factory.sounds")) as f:
            found = [m for m in (re.match(r'sound engine=(\w+) category=\w+ name="([^"]*)" ?(.*) about=', line) for line in f)
                     if m and m[2] == name and engine in (None, m[1])]
        assert len(found) == 1, f"{len(found)} sounds are called {name}"
        engine, _, rest = found[0].groups()
        fields = {k: v.strip('"') for k, v in re.findall(r'(\S+?)=("[^"]*"|\S+)', rest)}
        path = fields.pop("file", None)
        patch, trim = fields.pop(engine, None), fields.pop("trim", None)
        mixer = {**mixer, **({"trim": trim} if trim else {}), "sound": f'"{name}"'}
        self.track(number, engine, mixer, {**fields, "fxsend": 0, **params})
        if patch:
            self.body.append(f"patch {number} {engine}={patch}")
        if path:  # the program has it, so the song only names it
            with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "presets", "samples", path.split("/", 1)[1]), "rb") as f:
                data = f.read()
            self.body.append(f'file {number} path="{path}" mono=off bytes={len(data)} crc32={zlib.crc32(data):08x}')

    def pattern(self, track, slot, steps, length=16):
        """steps: {step from 1: (note, velocity, more fields)}"""
        if length != 16:
            self.body.append(f"pattern {track} {slot} length={length}")
        for step, (pitch, velocity, *more) in sorted(steps.items()):
            self.body.append(f"step {track} {slot} {step} note={note(pitch)} vel={velocity}" +
                             "".join(" " + m for m in more))

    def scene(self, bars, patterns, muted="none"):
        self.scenes.append((bars, patterns, muted))

    def write(self, folder):
        lines = self.head + ["song scene=1 quantize=bar chain=on muted=" + self.scenes[0][2]]
        for i in range(8):
            bars, patterns, muted = self.scenes[i] if i < len(self.scenes) else (4, (1,) * 8, "none")
            chain = "on" if i < len(self.scenes) else "off"
            lines.append(f"scene {i + 1} muted={muted} bars={bars} chain={chain} patterns={','.join(map(str, patterns))}")
        # As the program saves it: each track says which pattern it is on, here that of the first scene.
        first = self.scenes[0][1]
        body = [f"{line} pattern={first[int(line.split()[1]) - 1]}"
                if line.startswith("track ") and " pattern=" not in line and first[int(line.split()[1]) - 1] != 1 else line
                for line in self.body]
        text = "\n".join(lines + body + ["end"]) + "\n"
        home = os.path.join(folder, self.name)
        shutil.rmtree(home, ignore_errors=True)
        for path, data in list({f"samples/{k}": v for k, v in self.files.items()}.items()) + [
                (self.name + ".monad", text.encode())]:
            path = os.path.join(home, path)
            os.makedirs(os.path.dirname(path), exist_ok=True)
            with open(path, "wb") as f:
                f.write(data)


KICK, SNARE, RIM, HAT, OPEN = 36, 38, 40, 42, 46


def tidal_shelf():
    """House at 118, A minor. Clouds GRANULAR behind the chords, everything ducks under the kick."""
    s = Song("Tidal Shelf", 118, 0.14, "a", "minor")
    s.fx(clouds_mode="granular", clouds_position=0.35, clouds_size=0.62, clouds_density=0.74, clouds_texture=0.7,
         clouds_pitch=0, clouds_feedback=0.3, clouds_reverb=0.55, clouds_level=0.72)
    s.fx(delay_time="1/8d", delay_feedback=0.45, delay_tone=0.38, delay_width=0.9, delay_level=0.66)
    s.fx(pump_source=1, pump_release=0.52)
    s.macro(1, 0, cutoff="2:0.45", timbre="2:0.3", fxsend="2:0.3")

    s.track(1, "drum", dict(level=1.0), dict(tune=0.5, length=0.42, punch=0.55, noise=0.4, cutoff=0.95, reso=0.05, decay=0.55, fxsend=0))
    four = {n: (KICK, 118) for n in (1, 5, 9, 13)}
    offs = {n: (OPEN, 74) for n in (3, 7, 11, 15)}
    s.pattern(1, 1, four)
    s.pattern(1, 2, {**four, **offs})
    s.pattern(1, 3, {**four, **offs, 16: (KICK, 84, "prob=60"), 14: (HAT, 60, "ratchet=2")})

    s.track(2, "plaits", dict(level=0.85, pan=0.44, sendb=0.32, pump=0.55),
            dict(model="chord", harmonics=0.5, timbre=0.35, morph=0.42, cutoff=0.6, reso=0.12, decay=0.24, fxsend=0.34))
    s.pattern(2, 1, {1: ("a3", 96), 4: ("a3", 78), 11: ("f3", 92, "lock.harmonics=0.86"), 14: ("f3", 70, "lock.harmonics=0.86", "cond=2:2")})
    s.pattern(2, 2, {1: ("d3", 96, "lock.harmonics=0.41"), 4: ("d3", 78, "lock.harmonics=0.41"),
                     11: ("e3", 92, "lock.harmonics=0.41"), 14: ("e3", 74, "lock.harmonics=0.41", "lock.cutoff=0.78")})

    s.track(3, "daisy", dict(level=0.74, pump=0.4),
            dict(shape=0.4, detune=0.2, fold=0.06, sub=0.55, cutoff=0.42, reso=0.22, decay=0.17, fxsend=0))
    s.pattern(3, 1, {1: ("a1", 104, "gate=0.9"), 4: ("a1", 86), 7: ("e2", 80), 8: ("a2", 88, "lock.cutoff=0.56"),
                     11: ("f1", 102, "gate=0.9"), 14: ("f1", 84), 16: ("g1", 78, "cond=2:2")})
    s.pattern(3, 2, {1: ("d2", 104, "gate=0.9"), 4: ("d2", 86), 7: ("a1", 82), 8: ("d2", 88, "lock.cutoff=0.56"),
                     11: ("e2", 102, "gate=0.9"), 14: ("e1", 90), 16: ("g1", 82)})

    font = soundfont([("Tide Pad", ((40, 1), (41, .5), (79, .5), (81, .5), (120, .3), (122, .2), (161, .18), (199, .1)), .7, 4, 3, 2.2)])
    s.track(4, "soundfont", dict(level=0.95, pan=0.56, sendb=0.1, pump=0.7),
            dict(bank=0, preset=0, detune=0.5, stereo=1, cutoff=0.74, reso=0.05, decay=1, fxsend=0.22), "tide pad.sf2", font)
    s.pattern(4, 1, {1: ("a3", 78, "gate=1"), 2: ("c4", 74, "gate=1"), 3: ("e4", 74, "gate=1"), 11: ("a3", 74, "gate=1"), 12: ("c4", 70, "gate=1"), 13: ("f4", 72, "gate=1")})
    s.pattern(4, 2, {1: ("a3", 78, "gate=1"), 2: ("d4", 74, "gate=1"), 3: ("f4", 74, "gate=1"), 11: ("b3", 74, "gate=1"), 12: ("d4", 70, "gate=1"), 13: ("g4", 72, "gate=1")})

    s.track(5, "plaits", dict(level=0.62, pan=0.68, sendb=0.42, pump=0.2),
            dict(model="modal", harmonics=0.32, timbre=0.42, morph=0.36, cutoff=0.8, reso=0.05, decay=0.4, fxsend=0.12))
    # Twelve steps against sixteen, so it comes back to the start only every third bar.
    s.pattern(5, 1, {1: ("e5", 84), 4: ("c5", 70), 6: ("b4", 76), 9: ("g4", 72, "prob=75"), 11: ("a4", 80)}, length=12)

    s.track(6, "sampler", dict(level=0.72, sendb=0.14), dict(start=0, end=1, slices=1, pitch=0, cutoff=1, reso=0, decay=1, fxsend=0.08),
            "clap.wav", wav(clap(7)))
    s.pattern(6, 1, {5: (48, 100, "gate=1"), 13: (48, 104, "gate=1")})

    s.track(7, "plaits", dict(level=0.62, pan=0.38), dict(model="hihat", harmonics=0.45, timbre=0.62, morph=0.16, cutoff=1, reso=0, decay=0.2, fxsend=0))
    s.pattern(7, 1, {n: (60, 86 if n % 4 == 3 else 62 if n % 2 else 44) for n in range(1, 17)})

    #        T1 T2 T3 T4 T5 T6 T7
    s.scene(2, (1, 1, 1, 1, 1, 1, 1, 1), muted="3,5,6,7")
    s.scene(2, (1, 2, 2, 2, 1, 1, 1, 1), muted="5,6")
    s.scene(2, (2, 1, 1, 1, 1, 1, 1, 1))
    s.scene(2, (3, 2, 2, 2, 1, 1, 1, 1))
    s.scene(2, (2, 1, 1, 1, 1, 1, 1, 1), muted="1,3,7")
    s.scene(2, (3, 2, 2, 2, 1, 1, 1, 1), muted="5")
    return s


def solder_and_salt():
    """Electro at 132, E minor. A sliced loop, a DX7 bass, conditions and ratchets, Clouds STRETCH."""
    s = Song("Solder and Salt", 132, 0, "e", "minor")
    s.fx(clouds_mode="stretch", clouds_position=0.3, clouds_size=0.7, clouds_density=0.6, clouds_texture=0.55,
         clouds_pitch=12, clouds_feedback=0.35, clouds_reverb=0.6, clouds_level=0.7)
    s.fx(delay_time="1/8", delay_feedback=0.5, delay_tone=0.62, delay_width=1, delay_level=0.62)
    s.fx(pump_source=1, pump_release=0.3)

    loop = drum_loop(132, ((0, 1), (6, .8), (10, .9)), ((4, 1), (12, 1), (15, .35)),
                     (.9, .4, .7, .4, .5, .4, .8, .4, .9, .4, .5, .6, .4, .4, .8, .3), 11)
    s.track(1, "drum", dict(level=0.95), dict(tune=0.42, length=0.5, punch=0.7, noise=0.5, cutoff=1, reso=0, decay=0.6, fxsend=0))
    s.pattern(1, 1, {1: (KICK, 122), 7: (KICK, 104), 11: (KICK, 112)})
    s.pattern(1, 2, {1: (KICK, 122), 4: (KICK, 88, "cond=2:2"), 7: (KICK, 104), 11: (KICK, 112), 5: (SNARE, 112), 13: (SNARE, 116),
                     16: (SNARE, 80, "ratchet=3", "cond=4:4")})

    s.track(2, "sampler", dict(level=0.6, sendb=0.06), dict(start=0, end=1, slices=16, pitch=0, cutoff=0.95, reso=0.05, decay=1, fxsend=0.04),
            "loops/solder loop.wav", wav(loop))
    straight = {n: (35 + n, 104) for n in range(1, 17)}
    s.pattern(2, 1, straight)
    cut = dict(straight)
    cut.update({3: (36, 100, "ratchet=2"), 8: (40, 92, "lock.pan=0.2"), 9: (42, 104), 10: (50, 90, "ratchet=4", "lock.cutoff=0.6"),
                14: (40, 86, "lock.pan=0.8", "cond=2:2"), 16: (51, 96, "ratchet=3", "cond=1:2")})
    s.pattern(2, 2, cut)

    s.track(3, "dx7", dict(level=0.82, pump=0.25), dict(algo=5, ratio=0.5, index=0.62, feedback=6, cutoff=0.6, reso=0.18, decay=0.16, fxsend=0))
    s.pattern(3, 1, {1: ("e2", 110), 3: ("e2", 84), 4: ("e3", 92, "lock.index=0.8"), 7: ("g2", 100), 9: ("e2", 88), 10: ("d2", 96),
                     12: ("d3", 86, "lock.cutoff=0.8"), 15: ("b1", 104)})
    s.pattern(3, 2, {1: ("c2", 110), 3: ("c2", 84), 4: ("c3", 92, "lock.index=0.8"), 7: ("e2", 100), 9: ("b1", 100), 11: ("b1", 86, "ratchet=2"),
                     12: ("b2", 88, "lock.cutoff=0.8"), 15: ("d2", 104)})

    s.track(4, "plaits", dict(level=0.9, pan=0.36, sendb=0.38, pump=0.35),
            dict(model="wavetable", harmonics=0.4, timbre=0.5, morph=0.3, cutoff=0.7, reso=0.25, decay=0.13, fxsend=0.18))
    line = ("e4", "b4", "g4", "d5", "e4", "a4", "f#4")
    s.pattern(4, 1, {2 * i + 1: (n, 92 - 4 * (i % 3), f"lock.morph={0.2 + 0.1 * i:.1f}") for i, n in enumerate(line)}, length=14)

    s.track(5, "plaits", dict(level=0.72, pan=0.6, sendb=0.2, pump=0.5),
            dict(model="swarm", harmonics=0.35, timbre=0.4, morph=0.6, cutoff=0.55, reso=0.1, decay=0.85, fxsend=0.6))
    s.pattern(5, 1, {1: ("e3", 88, "gate=1"), 9: ("b3", 80, "gate=1")})
    s.pattern(5, 2, {1: ("c3", 88, "gate=1"), 9: ("b2", 84, "gate=1")})

    s.track(6, "daisy", dict(level=0.64, pan=0.7, sendb=0.45),
            dict(shape=0.85, detune=0.35, fold=0.2, sub=0, cutoff=0.66, reso=0.4, decay=0.1, fxsend=0.1))
    s.pattern(6, 1, {4: ("e5", 84, "prob=70"), 7: ("d5", 80), 12: ("b4", 86, "ratchet=2"), 15: ("g4", 78, "cond=2:4")})

    s.scene(2, (1, 1, 1, 1, 1, 1, 1, 1), muted="3,6")
    s.scene(2, (1, 1, 1, 1, 1, 1, 1, 1))
    s.scene(2, (2, 2, 2, 1, 2, 1, 1, 1), muted="6")
    s.scene(2, (2, 2, 1, 1, 1, 1, 1, 1))
    s.scene(2, (1, 1, 2, 1, 2, 1, 1, 1), muted="1,2")
    s.scene(4, (2, 2, 1, 1, 1, 1, 1, 1))
    return s


def paper_weather():
    """Slow and swung at 82, D dorian. Struck bars and soft keys through the Clouds LOOP DELAY."""
    s = Song("Paper Weather", 82, 0.34, "d", "dorian")
    s.fx(clouds_mode="loop", clouds_position=0.45, clouds_size=0.6, clouds_density=0.5, clouds_texture=0.65,
         clouds_pitch=0, clouds_feedback=0.4, clouds_reverb=0.5, clouds_level=0.7)
    s.fx(delay_time="1/4t", delay_feedback=0.38, delay_tone=0.34, delay_width=0.8, delay_level=0.6, delay_toclouds=0.2)
    s.fx(pump_source=1, pump_release=0.45)
    s.macro(1, 0, cutoff="4:0.35", sendb="2:0.4")

    s.track(1, "drum", dict(level=0.95), dict(tune=0.4, length=0.36, punch=0.3, noise=0.25, cutoff=0.72, reso=0.05, decay=0.5, fxsend=0.03))
    s.pattern(1, 1, {1: (KICK, 112), 4: (KICK, 74, "cond=2:2"), 8: (KICK, 92), 11: (KICK, 104), 5: (SNARE, 92), 13: (SNARE, 96),
                     3: (HAT, 58), 7: (HAT, 62), 9: (HAT, 52), 15: (OPEN, 54), 16: (RIM, 48, "prob=50")})

    keys = soundfont([("Paper Keys", ((40, 1), (80, .42), (120, .12), (160, .2), (280, .05)), .004, 1.6, 30, .9),
                      ("Paper Reed", ((40, 1), (120, .4), (121, .25), (200, .2), (281, .1)), .12, 3, 4, 1.1)])
    s.track(2, "soundfont", dict(level=0.68, pan=0.42, sendb=0.16, pump=0.12),
            dict(bank=0, preset=0, detune=0.5, stereo=1, cutoff=0.74, reso=0, decay=1, fxsend=0.24), "paper keys.sf2", keys)
    full = "gate=1"
    s.pattern(2, 1, {1: ("d3", 88, full), 2: ("a3", 72, full), 3: ("c4", 76, full), 4: ("f4", 82, full), 8: ("e4", 70, full),
                     9: ("g3", 84, full), 10: ("b3", 70, full), 11: ("d4", 74, full), 12: ("f4", 80, full), 15: ("e4", 66, full, "cond=2:2")})
    s.pattern(2, 2, {1: ("c3", 88, full), 2: ("g3", 72, full), 3: ("b3", 76, full), 4: ("e4", 82, full), 8: ("d4", 70, full),
                     9: ("a2", 84, full), 10: ("g3", 70, full), 11: ("c4", 74, full), 12: ("e4", 80, full), 15: ("f4", 68, full)})

    s.track(3, "plaits", dict(level=0.88, pump=0.3), dict(model="va-vcf", harmonics=0.3, timbre=0.35, morph=0.3, cutoff=0.4, reso=0.08, decay=0.32, fxsend=0))
    s.pattern(3, 1, {1: ("d2", 104, full), 4: ("d2", 76), 7: ("a1", 82), 9: ("g1", 102, full), 12: ("g1", 76), 15: ("b1", 84)})
    s.pattern(3, 2, {1: ("c2", 104, full), 4: ("c2", 76), 7: ("g1", 82), 9: ("a1", 102, full), 12: ("a1", 76), 15: ("c2", 84)})

    s.track(4, "sampler", dict(level=0.58, pan=0.64, sendb=0.4), dict(start=0, end=1, slices=1, pitch=0, cutoff=0.7, reso=0, decay=1, fxsend=0.35),
            "struck bar.wav", wav(bell(1.6)))
    # C is at note 48, so D is 50. Fifteen steps: the melody slides slowly over the chords.
    s.pattern(4, 1, {1: (57, 86, full), 4: (60, 76, full), 6: (59, 72, full), 10: (55, 82, full), 13: (52, 74, full, "prob=80")}, length=15)
    s.pattern(4, 2, {3: (62, 80, full), 7: (57, 76, full), 12: (59, 78, full), 15: (55, 70, full, "cond=1:2")})

    s.track(5, "dx7", dict(level=0.6, pan=0.3, sendb=0.3), dict(algo=5, ratio=0.5, index=0.4, feedback=2, cutoff=0.8, reso=0, decay=0.6, fxsend=0.3))
    s.pattern(5, 1, {6: ("a4", 64), 14: ("g4", 60, "cond=1:2"), 16: ("e4", 58, "cond=2:2")})

    s.track(6, "soundfont", dict(level=0.6, pan=0.58, sendb=0.2, pump=0.2),
            dict(bank=0, preset=1, detune=0.54, stereo=1, cutoff=0.6, reso=0, decay=1, fxsend=0.3), "paper keys.sf2", keys)
    s.pattern(6, 1, {1: ("d4", 66, full), 2: ("d4", 60, full), 9: ("d4", 64, full), 10: ("b3", 58, full)})
    s.pattern(6, 2, {1: ("e4", 66, full), 2: ("e4", 60, full), 9: ("c4", 64, full), 10: ("c4", 58, full)})

    s.track(7, "plaits", dict(level=0.6, pan=0.7), dict(model="particle", harmonics=0.6, timbre=0.35, morph=0.5, cutoff=0.8, reso=0, decay=0.3, fxsend=0.3))
    s.pattern(7, 1, {3: (72, 60, "prob=60"), 7: (76, 52, "prob=50"), 11: (79, 58, "prob=60"), 14: (72, 50, "prob=40")})

    s.scene(2, (1, 1, 1, 1, 1, 1, 1, 1), muted="1,3,5,6")
    s.scene(2, (1, 2, 2, 1, 1, 1, 1, 1), muted="5,6")
    s.scene(2, (1, 1, 1, 1, 1, 1, 1, 1))
    s.scene(2, (1, 2, 2, 2, 1, 2, 1, 1))
    s.scene(2, (1, 1, 1, 2, 1, 1, 1, 1), muted="1")
    return s


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    folder = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, "..", "demos")
    names = sys.argv[2:]
    makers = [] if names else [tidal_shelf, solder_and_salt, paper_weather]
    for name in names or sorted(m.name for m in pkgutil.iter_modules([os.path.join(here, "demo_songs")])):
        makers.append(importlib.import_module("demo_songs." + name).song)
    for make in makers:
        song = make()
        song.write(folder)
        print(song.name)


if __name__ == "__main__":
    sys.dont_write_bytecode = True
    sys.modules["make_demos"] = sys.modules["__main__"]  # so a song module gets this one, not a second copy
    main()
