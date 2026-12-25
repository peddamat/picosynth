"""Masquerade of Moths: an orchestral waltz in D minor, played by one SoundFont that is computed here.

A step is an eighth note, so a bar of the waltz has 6 steps and a pattern of 48 steps has 8 bars. Scenes are counted
in bars of 16 steps, so every scene here is 3 of those (48 steps) or a multiple: then all patterns start together.

A step holds one note. Full chords come from the font: its chord presets play up to four pitches per key, and the
steps pick the kind of chord with lock.preset. BANK then picks who plays the chords, so that one knob turns the
strings into brass or a choir.

The first half of this file is a small SoundFont writer and the score helpers. The other songs of this set use them too.
"""
import math, random, struct

from make_demos import Song, chunk, note

TAU = 2 * math.pi


# ---- Sounds ------------------------------------------------------------------------------------------

def hz(key):
    return 440.0 * 2 ** ((note(key) - 69) / 12)


def level(samples, rms, peak=0.92):
    """Equal loudness instead of equal peaks, but never above the peak."""
    now = math.sqrt(sum(s * s for s in samples) / len(samples))
    gain = min(rms / now, peak / max(abs(s) for s in samples))
    return [s * gain for s in samples]


def single_cycle(harmonics, size=2048, seed=1):
    """harmonics: levels of harmonic 1, 2, ... The phases are random, which keeps the peak low."""
    spread = random.Random(seed)
    sine = [math.sin(TAU * n / size) for n in range(size)]
    out = [0.0] * size
    for k, value in enumerate(harmonics, 1):
        if abs(value) > 1e-5:
            at = spread.randrange(size)
            out = [o + value * sine[(k * n + at) % size] for n, o in enumerate(out)]
    return out


def ensemble(rate, key, seconds, spectrum, players=1, cents=0.0, vibrato=0.0, breath=0.0, seed=1, top=60):
    """A loop without a seam: every player's pitch wanders, but is back where it began after one round.

    spectrum(harmonic, hz) is the level of a harmonic. cents is how far the players drift from the pitch, vibrato how
    far they move at about 5.5 Hz. breath adds noise, also as a loop.
    """
    noise = random.Random(seed)
    cycles = round(seconds * hz(key))
    count = round(cycles * rate / hz(key))
    base = hz(key)
    levels = [spectrum(k, k * base) if k * base < rate * 0.46 else 0.0 for k in range(1, top + 1)]
    size, block = 2048, 64
    out = [0.0] * count
    for player in range(players):
        wave = single_cycle(levels, size, seed * 31 + player)
        wave.append(wave[0])
        turns = [(j, noise.random() * TAU, cents * (0.5 + noise.random()) / 1.6) for j in (1, 2, 3)]
        fast = max(4, round(count / rate * (5.2 + 0.7 * noise.random())))
        turns.append((fast, noise.random() * TAU, vibrato))
        # A sine of j rounds per loop and this depth in cycles moves the pitch by the given cents.
        depth = [(j, at, base * (2 ** (c / 1200) - 1) * count / rate / (TAU * j)) for j, at, c in turns]
        start = noise.random()

        def phase(n):
            return start + cycles * n / count + sum(d * math.sin(TAU * j * n / count + at) for j, at, d in depth)

        for first in range(0, count, block):
            last = min(count, first + block)
            p = phase(first)
            step = (phase(last) - p) / (last - first)
            for n in range(first, last):
                x = (p % 1.0) * size
                i = int(x)
                out[n] += wave[i] + (wave[i + 1] - wave[i]) * (x - i)
                p += step
    if breath:
        white = [noise.random() * 2 - 1 for _ in range(count)]
        low = high = 0.0
        for n in range(-count // 2, count):  # half a round first, so that the filters have settled at the seam
            low += 0.35 * (white[n % count] - low)
            high += 0.06 * (low - high)
            if n >= 0:
                out[n] += breath * (low - high) * players
    return out


def struck(rate, seconds, partials, attack=0.001, hiss=0.0, seed=1):
    """partials: (hz, level, how many times 1/e per second it falls). For all that is plucked or hit."""
    count = int(rate * seconds)
    out = [0.0] * count
    noise = random.Random(seed)
    for freq, value, fall in partials:
        if freq > rate * 0.46 or value == 0:
            continue
        r = math.exp(-fall / rate)
        turn = 2 * r * math.cos(TAU * freq / rate)
        back = r * r
        one, two = 0.0, -value * math.sin(TAU * freq / rate) / r  # so that it starts as a sine
        for n in range(count):
            now = turn * one - back * two
            out[n] += one
            two, one = one, now
    if hiss:
        last = 0.0
        for n in range(min(count, int(rate * 0.03))):
            white = noise.random() * 2 - 1
            out[n] += hiss * (white - 0.6 * last) * math.exp(-n / rate * 260)
            last = white
    ramp, end = max(1, int(rate * attack)), int(rate * 0.02)
    return [s * min(1.0, n / ramp, (count - n) / end) for n, s in enumerate(out)]


def string_partials(key, bright, fall, point=0.17, top=36):
    """A plucked string. point is where it is plucked, as a part of its length."""
    f = hz(key)
    return [(f * k * math.sqrt(1 + 0.00012 * k * k), math.sin(math.pi * k * point) / k * bright ** (k - 1),
             fall * (1 + 0.10 * k + 0.012 * k * k)) for k in range(1, top + 1)]


def hits(rate, seconds, shape, seed):
    """shape(t, white, high) with white noise and the same noise without its low end."""
    noise = random.Random(seed)
    out, last = [], 0.0
    count = int(rate * seconds)
    for n in range(count):
        white = noise.random() * 2 - 1
        out.append(shape(n / rate, white, white - last) * min(1.0, (count - n) / 300))
        last = white
    return out


# ---- SoundFont files ---------------------------------------------------------------------------------

def timecents(seconds):
    return round(1200 * math.log2(seconds))


# Name: (number of the generator, how its value is written).
GENERATORS = {
    "start": (0, int), "vibrato": (6, int), "mod_pitch": (7, int),
    "filter": (8, lambda f: round(1200 * math.log2(f / 8.1758))), "mod_filter": (11, int),
    "tremolo": (13, lambda db: round(db * 10)), "pan": (17, lambda p: round(p * 1000)),
    "tremolo_hz": (22, lambda f: round(1200 * math.log2(f / 8.1758))), "vibrato_delay": (23, timecents),
    "vibrato_hz": (24, lambda f: round(1200 * math.log2(f / 8.1758))), "mod_attack": (26, timecents),
    "mod_decay": (28, timecents), "mod_sustain": (29, lambda part: round((1 - part) * 1000)),
    "attack": (34, timecents), "hold": (35, timecents), "decay": (36, timecents),
    "sustain": (37, lambda db: round(db * 10)), "release": (38, timecents),
    "keys": (43, lambda r: r[0] | r[1] << 8), "velocities": (44, lambda r: r[0] | r[1] << 8),
    "quieter": (48, lambda db: round(db * 10)), "up": (51, int), "cents": (52, int), "loop": (54, int),
    "choke": (57, int), "root": (58, int)}
FIRST = ("keys", "velocities")  # the order that the format wants


class Font:
    def __init__(self, name):
        self.name = name
        self.smpl, self.shdr, self.insts, self.presets = [], [], [], []

    def sample(self, data, rate, key, looped):
        """Returns its number. data is -1 to 1."""
        start = len(self.smpl)
        body = [int(round(max(-1.0, min(1.0, s)) * 32767)) for s in data]
        self.smpl += body + (body[:8] if looped else []) + [0] * 46
        self.shdr.append((start, start + len(body), start if looped else 0, start + len(body) if looped else 0, rate,
                          note(key), 0))
        return len(self.shdr) - 1

    def instrument(self, name, zones, **common):
        """zones: (sample number, generators). common is for all zones."""
        self.insts.append((name, [(sample, {**common, **more}) for sample, more in zones]))
        return len(self.insts) - 1

    def preset(self, bank, number, name, layers):
        """layers: (instrument number, generators that are added to those of the instrument)."""
        self.presets.append((bank, number, name, layers))

    def knobs(self, bank, number):
        """The positions of BANK and PRESET for this sound."""
        banks = sorted({p[0] for p in self.presets})
        numbers = sorted(p[1] for p in self.presets if p[0] == bank)
        part = lambda items, item: round(items.index(item) / max(1, len(items) - 1), 4)
        return part(banks, bank), part(numbers, number)

    def data(self):
        def bags(owners, target):
            head, bag, gen = [], b"", b""
            for zones in owners:
                head.append(len(bag) // 4)
                for number, values in zones:
                    bag += struct.pack("<HH", len(gen) // 4, 0)
                    for name in sorted(values, key=lambda n: (FIRST.index(n) if n in FIRST else 2, GENERATORS[n][0])):
                        code, write = GENERATORS[name]
                        gen += struct.pack("<HH", code, write(values[name]) & 0xFFFF)
                    gen += struct.pack("<HH", target, number)
            head.append(len(bag) // 4)
            return head, bag + struct.pack("<HH", len(gen) // 4, 0), gen + bytes(4)

        label = lambda text: text.encode()[:19].ljust(20, b"\0")
        presets = sorted(self.presets, key=lambda p: p[:2])
        first, pbag, pgen = bags([p[3] for p in presets], 41)
        phdr = b"".join(label(p[2]) + struct.pack("<HHHIII", p[1], p[0], at, 0, 0, 0) for p, at in zip(presets, first))
        phdr += label("EOP") + struct.pack("<HHHIII", 0, 0, first[-1], 0, 0, 0)
        first, ibag, igen = bags([i[1] for i in self.insts], 53)
        inst = b"".join(label(i[0]) + struct.pack("<H", at) for i, at in zip(self.insts, first))
        inst += label("EOI") + struct.pack("<H", first[-1])
        shdr = b"".join(label(f"sample {n}") + struct.pack("<5IBbHH", *s, 0, 1) for n, s in enumerate(self.shdr))
        shdr += label("EOS") + bytes(26)
        smpl = struct.pack(f"<{len(self.smpl)}h", *self.smpl)
        tables = b"".join(chunk(name, body) for name, body in (
            (b"phdr", phdr), (b"pbag", pbag), (b"pmod", bytes(10)), (b"pgen", pgen), (b"inst", inst), (b"ibag", ibag),
            (b"imod", bytes(10)), (b"igen", igen), (b"shdr", shdr)))
        title = self.name.encode() + b"\0" * (2 - len(self.name) % 2)
        info = chunk(b"ifil", struct.pack("<HH", 2, 1)) + chunk(b"INAM", title)
        return chunk(b"RIFF", b"sfbk" + chunk(b"LIST", b"INFO" + info) +
                     chunk(b"LIST", b"sdta" + chunk(b"smpl", smpl)) + chunk(b"LIST", b"pdta" + tables))


# ---- Score -------------------------------------------------------------------------------------------

class ChainSong(Song):
    """A Song whose scenes can be left out of the chain, for launching them by hand."""

    def __init__(self, name, bpm, swing, root, scale, chord="triad", follow="none", quantize="bar"):
        super().__init__(name, bpm, swing, root, scale)
        self.head[-1] += f" chord={chord} follow={follow}"
        self.quantize = quantize
        self.loose = set()

    def scene(self, bars, patterns, muted="none", chain=True):
        super().scene(bars, patterns, muted)
        if not chain:
            self.loose.add(len(self.scenes))

    def moves(self, track, slot, knob, points):
        """Steps without a note that move a knob: {step: value}."""
        for step, value in points.items():
            self.body.append(f"step {track} {slot} {step} active=off note=48 vel=108 lock.{knob}={value:g}")

    def write(self, folder):
        super().write(folder)
        path = f"{folder}/{self.name}/{self.name}.monad"
        with open(path, encoding="utf-8") as f:
            lines = f.read().split("\n")
        for i, line in enumerate(lines):
            if line.startswith("scene ") and int(line.split()[1]) in self.loose:
                lines[i] = line.replace("chain=on", "chain=off")
            elif line.startswith("song "):
                lines[i] = line.replace("quantize=bar", "quantize=" + self.quantize)
        with open(path, "w", encoding="utf-8", newline="\n") as f:
            f.write("\n".join(lines))


def melody(text, velocity=90, accents=(), length=1.0, more=(), start=1, up=0):
    """'d5:2 a5:4 | g#5:2 ...' as steps: note and its length in steps, '-' for a rest, bars only for the eye.

    accents are added to the velocity and repeat. length scales the gate. '^' and '_' after a note are louder and
    softer. '!name=value' adds a field to this step.
    """
    steps, at = {}, start
    for word in text.replace("|", " ").split():
        word, *extra = word.split("!")
        name, _, size = word.partition(":")
        size = int(size or 1)
        push = 14 * name.count("^") - 14 * name.count("_")
        name = name.strip("^_")
        if name != "-":
            v = velocity + push + (accents[(at - 1) % len(accents)] if accents else 0)
            gate = max(0.0625, round(size * length * 16) / 16)
            fields = list(more) + extra
            steps[at] = (note(name) + up, max(1, min(127, v)), f"gate={gate:g}", *fields)
        at += size
    return steps


class Chords:
    """Collects the chords of a song as shapes above their lowest note. Every shape becomes one preset."""

    def __init__(self):
        self.shapes = []

    def add(self, *pitches):
        pitches = sorted(note(p) for p in pitches)
        shape = tuple(p - pitches[0] for p in pitches)
        if shape not in self.shapes:
            self.shapes.append(shape)
        return pitches[0], self.shapes.index(shape)

    NAMES = {(0, 3, 7): "m", (0, 4, 7): "maj", (0, 4, 9): "m/3", (0, 5, 8): "m/5", (0, 3, 8): "maj/3",
             (0, 5, 9): "maj/5", (0, 3, 6): "dim", (0, 3, 9): "dim/3", (0, 6, 9): "dim/5", (0, 5, 7): "sus4",
             (0, 2, 7): "sus2", (0, 5, 10): "4ths", (0, 7): "5"}

    def name(self, shape):
        near = tuple(sorted({s % 12 for s in shape}))
        return self.NAMES.get(near, "") or " ".join(str(s) for s in shape)

    def into(self, font, bank, title, instrument, width=0.5, **more):
        """One preset per shape. The voices of a chord are spread from left to right."""
        for number, shape in enumerate(self.shapes):
            layers = []
            for i, up in enumerate(shape):
                side = 0.0 if len(shape) == 1 else width * ((i * 2 % 3 - 1) if i else 0)
                layers.append((instrument, {"up": up, "pan": max(-0.5, min(0.5, side)), **more}))
            font.preset(bank, number, f"{title} {self.name(shape)}", layers)


# ---- The orchestra -----------------------------------------------------------------------------------

def bump(f, centre, width, gain):
    return gain / (1 + ((f - centre) / width) ** 2)


def bowed(k, f):
    """A violin family: a saw wave through the body of the instrument."""
    body = 0.35 + bump(f, 290, 90, 0.8) + bump(f, 520, 150, 0.7) + bump(f, 1100, 350, 0.5) + bump(f, 2700, 900, 0.9)
    return body / k * (1 / (1 + (f / 7500) ** 2))


def brassy(k, f):
    return k ** -0.75 * (0.5 + bump(f, 550, 300, 0.9) + bump(f, 1300, 600, 0.8)) / (1 + (f / 6500) ** 3)


def fluted(k, f):
    return (1.0, 0.42, 0.16, 0.06, 0.03, 0.012)[k - 1] if k < 7 else 0.0


def clarinet(k, f):
    return (1.0 if k % 2 else 0.10 + 0.03 * k) / k ** 1.05 / (1 + (f / 3300) ** 3)


def oboe(k, f):
    return (0.25 + bump(f, 1150, 380, 1.5) + bump(f, 2900, 500, 0.7)) / k ** 0.6 / (1 + (f / 4600) ** 4)


def sung(k, f):
    """An "ah"."""
    mouth = bump(f, 660, 110, 1.0) + bump(f, 1080, 130, 0.62) + bump(f, 2650, 220, 0.16) + bump(f, 3300, 300, 0.10)
    return (0.05 + mouth) / k ** 0.75


STRINGS, SHORT, PIZZ, TREMOLO, CELLI, HORN, TRUMPET, LOW_BRASS, FLUTE, CLARINET, OBOE, CHOIR, HARP, CELESTA, BELLS, \
    TIMPANI, PERCUSSION, TUTTI = range(18)
BASS_DRUM, SNARE, TAMBOURINE, TRIANGLE, CRASH, SWELL, TUTTI_HIT = 36, 38, 42, 46, 49, 51, 57


def orchestra(chords):
    font = Font("Moth Orchestra")
    zone = lambda data, rate, key, looped, low, high, **more: (
        font.sample(data, rate, key, looped), {"keys": (low, high), **({"loop": 1} if looped else {}), **more})

    bows = [zone(level(ensemble(rate, key, seconds, bowed, 4, 7, 9, 0.03, seed), 0.17), rate, key, True, low, high)
            for rate, key, seconds, low, high, seed in (
                (24000, 40, 0.8, 0, 45, 1), (32000, 52, 0.75, 46, 57, 2), (32000, 64, 0.8, 58, 69, 3),
                (32000, 76, 0.8, 70, 127, 4))]
    strings = font.instrument("Strings", bows, attack=0.09, release=0.45)
    short = font.instrument("Strings short", bows, attack=0.012, decay=1.1, sustain=30, release=0.16)
    tremolo = font.instrument("Strings tremolo", bows, attack=0.15, release=0.4, tremolo=5, tremolo_hz=11.5)
    soft = font.instrument("Strings soft", bows, attack=0.25, release=0.7, filter=1900)

    plucks = [zone(level(struck(24000, seconds, string_partials(key, 0.86, fall), 0.0015, 0.05, key), 0.15), 24000, key,
                   False, low, high)
              for key, seconds, fall, low, high in ((40, 0.8, 3.2, 0, 47), (55, 0.6, 5.0, 48, 62),
                                                    (69, 0.45, 8.0, 63, 127))]
    pizz = font.instrument("Pizzicato", plucks, release=0.35)
    picked = [zone(level(struck(24000, seconds, string_partials(key, 0.80, fall, 0.31, 24), 0.0012, 0.0, key), 0.14),
                   24000, key, False, low, high)
              for key, seconds, fall, low, high in ((50, 1.3, 1.3, 0, 57), (65, 1.1, 1.8, 58, 72),
                                                    (79, 0.8, 2.6, 73, 127))]
    harp = font.instrument("Harp", picked, release=1.1)

    blown = [zone(level(ensemble(32000, key, 0.45, brassy, 2, 5, 3, 0.0, seed), 0.18), 32000, key, True, low, high)
             for key, low, high, seed in ((43, 0, 49, 11), (56, 50, 62, 12), (69, 63, 127, 13))]
    # The filter opens with every note. That is what makes it brass.
    horn = font.instrument("Horn", blown, attack=0.05, release=0.28, filter=650, mod_filter=1500, mod_attack=0.09,
                           mod_decay=0.7, mod_sustain=0.55)
    trumpet = font.instrument("Trumpet", blown, attack=0.018, release=0.16, filter=1500, mod_filter=2500,
                              mod_attack=0.035,
                              mod_decay=0.5, mod_sustain=0.7, vibrato=9, vibrato_hz=5.4, vibrato_delay=0.25)
    trombone = font.instrument("Low brass", blown, attack=0.03, release=0.22, filter=700, mod_filter=2300,
                               mod_attack=0.05, mod_decay=0.6, mod_sustain=0.6)

    def wind(name, spectrum, keys, breath, **more):
        zones = [zone(level(ensemble(32000, key, 0.35, spectrum, 1, 2, 0, breath, key), 0.2), 32000, key, True, low,
                      high)
                 for key, low, high in keys]
        return font.instrument(name, zones, vibrato_hz=5.3, vibrato_delay=0.22, **more)

    flute = wind("Flute", fluted, ((72, 0, 77), (84, 78, 127)), 0.10, attack=0.045, release=0.18, vibrato=14)
    reed = wind("Clarinet", clarinet, ((58, 0, 64), (70, 65, 127)), 0.02, attack=0.04, release=0.14, vibrato=4)
    oboes = wind("Oboe", oboe, ((64, 0, 69), (75, 70, 127)), 0.015, attack=0.035, release=0.14, vibrato=12)

    voices = [zone(level(ensemble(24000, key, 0.9, sung, 4, 9, 14, 0.05, seed), 0.17), 24000, key, True, low, high)
              for key, low, high, seed in ((48, 0, 53, 21), (59, 54, 64, 22), (70, 65, 127, 23))]
    choir = font.instrument("Choir", voices, attack=0.22, release=0.8)

    bars = [zone(level(struck(32000, seconds, [(hz(key) * r, a, d) for r, a, d in (
        (1, 1, 3.0), (2.0, 0.18, 5), (4.02, 0.30, 9), (6.7, 0.10, 16))], 0.001, 0.03, key), 0.14), 32000, key, False,
                 low, high)
            for key, seconds, low, high in ((74, 0.9, 0, 79), (86, 0.7, 80, 127))]
    celesta = font.instrument("Celesta", bars, release=0.8)
    tubes = zone(level(struck(24000, 1.7, [(hz(62) * r, a, d) for r, a, d in (
        (0.5, 0.35, 0.8), (1, 1, 1.4), (1.506, 0.55, 1.8), (2.0, 0.7, 2.0), (2.66, 0.45, 2.7), (3.43, 0.3, 3.6),
        (4.2, 0.2, 5.0))], 0.001, 0.05, 62), 0.17), 24000, 62, False, 0, 127)
    bells = font.instrument("Tubular bells", [tubes], release=1.5)
    skin = zone(level(struck(16000, 1.5, [(hz(41) * r, a, d) for r, a, d in (
        (1, 1, 2.2), (1.504, 0.55, 2.8), (1.998, 0.35, 3.6), (2.46, 0.2, 5), (2.9, 0.12, 7))], 0.002, 0.25, 41), 0.2),
                16000, 41, False, 0, 127)
    timpani = font.instrument("Timpani", [skin], release=0.9)

    boom = level(hits(16000, 0.8, lambda t, w, h: math.exp(-t * 6) * math.sin(
        TAU * (46 * t + 0.5 * (1 - math.exp(-t * 30)))) + 0.10 * w * math.exp(-t * 45), 31), 0.22)
    snare = level(hits(32000, 0.32, lambda t, w, h: 0.5 * h * math.exp(-t * 17) + 0.25 * w * math.exp(-t * 60)
                       + 0.5 * math.sin(TAU * 205 * t) * math.exp(-t * 38), 32), 0.15)
    jingle = level(hits(32000, 0.22, lambda t, w, h: h * (math.exp(-t * 30) + 0.5 * math.exp(-((t - 0.03) * 90) ** 2)) *
                        (1 + math.sin(TAU * 6900 * t) * math.sin(TAU * 8100 * t)), 33), 0.12)
    ting = level(struck(32000, 1.0, ((3950, 1, 3.4), (6480, 0.7, 4.2), (9210, 0.5, 5.5), (12400, 0.3, 8)), 0.0005),
                 0.10)
    metal = random.Random(34)
    plate = [(2300 + 9500 * metal.random() ** 1.4, metal.random() * TAU) for _ in range(14)]
    wash = level(hits(32000, 1.7, lambda t, w, h: (0.8 * h + 0.10 * sum(math.sin(TAU * f * t + p) for f, p in plate)) *
                      (0.65 * math.exp(-t * 2.6) + 0.5 * math.exp(-t * 14)), 34), 0.13)
    # The same metal without its fall, as a loop: its second half fades into what comes before its start.
    even = hits(32000, 0.7, lambda t, w, h: 0.8 * h + 0.10 * sum(math.sin(TAU * f * t + p) for f, p in plate), 35)
    half = len(even) // 2
    roll = level([even[half + n] * (1 - n / half) ** 0.5 + even[n] * (n / half) ** 0.5 for n in range(half)], 0.13)
    boom, snare, jingle, ting, wash = (
        font.sample(data, rate, 60, False)
        for data, rate in ((boom, 16000), (snare, 32000), (jingle, 32000), (ting, 32000), (wash, 32000)))
    roll = font.sample(roll, 32000, 60, True)
    fixed = lambda key: {"keys": (key, key), "root": key, "release": 1.0}
    percussion = font.instrument("Percussion", [
        (boom, fixed(BASS_DRUM)), (snare, fixed(SNARE)), (jingle, fixed(TAMBOURINE)), (ting, fixed(TRIANGLE)),
        (wash, fixed(CRASH)), (roll, {**fixed(SWELL), "attack": 1.9, "release": 0.5, "loop": 1}),
        (boom, fixed(TUTTI_HIT)), (wash, {**fixed(TUTTI_HIT), "quieter": 3})])

    alone = lambda number, name, instrument, **more: font.preset(0, number, name, [(instrument, more)])
    wide = lambda instrument, **more: [(instrument, {"pan": -0.48, **more}),
                                       (instrument, {"pan": 0.48, "start": 7000, **more})]
    font.preset(0, STRINGS, "Strings", wide(strings))
    font.preset(0, SHORT, "Strings Short", wide(short))
    alone(PIZZ, "Pizzicato", pizz)
    font.preset(0, TREMOLO, "Tremolo", wide(tremolo))
    font.preset(0, CELLI, "Celli+Basses", [(strings, {}), (strings, {"up": -12, "quieter": 5})])
    alone(HORN, "Horn", horn)
    alone(TRUMPET, "Trumpet", trumpet)
    font.preset(0, LOW_BRASS, "Low Brass", [(trombone, {}), (trombone, {"up": -12, "quieter": 7})])
    alone(FLUTE, "Flute", flute)
    alone(CLARINET, "Clarinet", reed)
    alone(OBOE, "Oboe", oboes)
    font.preset(0, CHOIR, "Choir", wide(choir))
    alone(HARP, "Harp", harp)
    alone(CELESTA, "Celesta", celesta)
    alone(BELLS, "Tubular Bells", bells)
    alone(TIMPANI, "Timpani", timpani)
    alone(PERCUSSION, "Percussion", percussion)
    font.preset(0, TUTTI, "Tutti Theme", [(trumpet, {}), (strings, {"up": 12, "pan": -0.3}), (strings, {
        "up": 12, "pan": 0.3, "start": 7000}), (flute, {"up": 12, "quieter": 4})])

    chords.into(font, 1, "Str", soft, 0.48)
    chords.into(font, 2, "Pizz", pizz, 0.4)
    chords.into(font, 3, "Short", short, 0.45)
    chords.into(font, 4, "Brass", trombone, 0.42)
    chords.into(font, 5, "Choir", choir, 0.5)
    return font


# ---- The waltz ---------------------------------------------------------------------------------------

BAR = 6
FIRST_PASS, SECOND_PASS = "cond=1:2", "cond=2:2"  # of a pattern with 48 steps, counted from the start of the song


def song():
    s = ChainSong("Masquerade of Moths", 80, 0, "d", "harmonic-minor", "triad", "7")
    # Grains so dense and soft that they only blur, into a long reverb: a hall.
    s.fx(clouds_mode="granular", clouds_position=0.12, clouds_size=0.58, clouds_density=0.88, clouds_texture=0.82,
         clouds_pitch=0, clouds_feedback=0.22, clouds_reverb=0.82, clouds_level=0.64)
    s.fx(delay_time="1/8d", delay_feedback=0.30, delay_tone=0.36, delay_width=1, delay_level=0.60, delay_toclouds=0.25)
    s.fx(pump_source=1, pump_release=0.4)
    s.macro(1, 0, cutoff="6:0.4", sendb="7:0.5")
    s.macro(2, 0, fxsend="4:0.45", level="8:0.15")

    chords = Chords()
    held = {
        1: ("d3 a3 d4 f4", "d3 a3 d4 f4", "d3 a#3 d4 g4", "e3 a3 c#4 g4", "e3 a#3 c#4 g4", "e3 a3 c#4 g4",
            "f3 a3 d4 f4",
            "d3 a3 d4 f4"),
        2: ("f3 a3 c4 f4", "f3 c4 f4 a4", "f3 a#3 d4 f4", "f3 a#3 c#4 f4", "f3 a3 c4 f4", "f#3 a3 c4 d4",
            "g3 a#3 d4 g4",
            "g3 a3 c#4 e4"),
        3: ("d3 a3 d4 f4", "d3 f3 a#3 d4", "d3 g3 a#3 d4", "e3 a3 c#4 g4", "d#3 g3 a#3 c#4", "e3 g3 a3 c#4",
            "d3 f3 a#3 d4",
            "d3 g3 a#3 d4"),
        4: ("d3 a3 d4 f4", "c#3 a#3 c#4 f4", "d3 g3 a#3 d4", "d3 a3 d4 e4", "c#3 a3 c#4 e4")}
    after = {  # the "pah pah" after the "oom"
        1: ("f3 a3 d4", "a3 d4 f4", "g3 a#3 d4", "g3 c#4 e4", "g3 a#3 e4", "g3 c#4 e4", "f3 a3 d4", "f3 a3 d4"),
        2: ("a3 c4 f4", "a3 c4 f4", "a#3 d4 f4", "a#3 c#4 f4", "a3 c4 f4", "a3 c4 f#4", "a#3 d4 g4", "g3 c#4 e4"),
        3: ("f3 a3 d4", "f3 a#3 d4", "g3 a#3 d4", "g3 c#4 e4", "g3 a#3 c#4", "g3 c#4 e4", "f3 a#3 d4", "g3 a#3 d4")}
    held = {slot: [chords.add(*c.split()) for c in row] for slot, row in held.items()}
    after = {slot: [chords.add(*c.split()) for c in row] for slot, row in after.items()}
    font = orchestra(chords)
    data = font.data()
    s.fonts = {t: font for t in range(1, 9)}

    def play(track, sound, mixer, **knobs):
        bank, preset = font.knobs(*sound)
        s.track(track, "soundfont", mixer, {**dict(bank=bank, preset=preset, detune=0.5, stereo=1, cutoff=1, reso=0,
                                                   decay=1,
                                                   fxsend=0.3), **knobs}, "moth orchestra.sf2", data)

    def on(number, bank=None):
        """The locks for an instrument, or for the kind of a chord if the bank is left to the knob."""
        at, preset = font.knobs(bank or 0, number)
        return (f"lock.preset={preset}",) if bank is None else (f"lock.bank={at}", f"lock.preset={preset}")

    instrument = lambda number: on(number, 0)
    shape = lambda number, bank=None: (f"lock.preset={font.knobs(1, number)[1]}",) + (
        () if bank is None else (f"lock.bank={font.knobs(bank, 0)[0]}",))

    # 1: percussion. Timpani on the beat, the small instruments between.
    play(1, (0, PERCUSSION), dict(level=0.80), fxsend=0.22)
    drum, hit = instrument(TIMPANI), instrument(PERCUSSION)
    s.pattern(1, 1, {1: (BASS_DRUM, 58, "gate=2", *hit), 3: (TAMBOURINE, 64, *hit), 5: (TAMBOURINE, 52, *hit),
                     7: ("a2", 44, "gate=2", *drum), 9: (TAMBOURINE, 66, *hit), 11: (TRIANGLE, 72, "gate=4", *hit)}, 12)
    s.pattern(1, 2, {1: ("f2", 62, "gate=4", *drum), 5: (TRIANGLE, 66, "gate=2", *hit), 7: (TAMBOURINE, 60, *hit),
                     11: (TRIANGLE, 58, "gate=2", *hit), 13: ("a#2", 60, "gate=4", *drum),
                     17: (TRIANGLE, 54, "gate=2", *hit),
                     19: (TAMBOURINE, 60, *hit), 21: (SNARE, 48, *hit), 23: (SNARE, 56, "ratchet=2", *hit)}, 24)
    full = {}
    for bar, root in enumerate(("d2", "a#2", "g2", "a2", "d#2", "a2", "a#2", "d2")):
        at = bar * BAR + 1
        full[at] = (root, 104, "gate=3", *drum)
        full[at + 2] = (SNARE, 74, *hit)
        full[at + 4] = (SNARE, 66, *hit) if bar % 2 == 0 else (SNARE, 72, "ratchet=2", *hit)
        if bar % 2:
            full[at + 5] = (SNARE, 56, *hit)
    full[1] = (TUTTI_HIT, 116, "gate=6", *hit)
    full[25] = (CRASH, 84, "gate=6", *hit)
    for step, v in ((43, 84), (44, 88), (45, 94), (46, 100), (47, 106), (48, 112)):
        full[step] = ("d2" if step < 47 else "a2", v, "ratchet=4", *drum)
    s.pattern(1, 3, full, 48)
    s.pattern(1, 4, {1: ("d2", 88, "gate=4", *drum), 5: ("d2", 58, *drum), 7: ("d2", 72, "gate=4", *drum),
                     13: ("f2", 84, "gate=4", *drum), 17: ("f2", 56, *drum), 19: ("a#2", 70, "gate=4", *drum),
                     25: ("g2", 84, "gate=4", *drum), 29: ("g2", 56, *drum), 31: ("d2", 72, "gate=4", *drum),
                     **{step: ("a2", 40 + 6 * (step - 37), "ratchet=4", *drum) for step in range(37, 49)}}, 48)

    # 2: the bass, plucked, and bowed or blown when it gets loud.
    play(2, (0, PIZZ), dict(level=0.74, pan=0.54), fxsend=0.12)
    roots = lambda text, v, *more: melody(text, v, more=more)
    s.pattern(2, 1, roots("d2:6 | f2:6 | g2:6 | e2:6 | c#2:6 | a2:6 | d2:6 | d2:4 a2:2", 96, *instrument(PIZZ)), 48)
    s.pattern(2, 2, roots("f2:4 c3:2 | a2:6 | a#2:4 f2:2 | c#3:6 | c3:4 a2:2 | f#2:6 | g2:4 d2:2 | a2:4 e2:2", 78,
                          *instrument(CELLI)), 48)
    s.pattern(2, 3, roots("d2:4 a2:2 | a#2:4 f2:2 | g2:4 d2:2 | e2:4 a2:2 | d#2:4 a#2:2 | a2:4 e2:2 | a#2:4 f2:2 | "
                          "g2:4 a2:2",
                          94, *instrument(LOW_BRASS)), 48)
    s.pattern(2, 4, roots("d3:12 | c#3:12 | d3:12 | a2:6 | a2:6", 82, *instrument(CELLI)), 48)

    # 3: the chords after the beat. BANK is left to the knob in the first two patterns.
    play(3, (2, 0), dict(level=0.77, pan=0.34), fxsend=0.2)
    for slot, bank, loud in ((1, None, 84), (2, None, 76), (3, 3, 116)):
        steps = {}
        more = () if bank is None else ("lock.level=0.95",)  # short strings against the brass
        for bar, (low, kind) in enumerate(after[slot]):
            for step, v in ((3, loud), (5, loud - 10)):
                steps[bar * BAR + step] = (low, v, "gate=1.25", *shape(kind, bank), *more)
        if slot == 3:  # the last beat leads back to the start
            low, kind = after[3][3]
            steps[47] = (low, 106, "gate=1.25", *shape(kind, 3), *more)
        s.pattern(3, slot, steps, 48)

    # 4: the tune.
    theme = ("d5:2 a5^:4 | g#5:2 a5:2 f5:2 | d5:2 a#5^:4 | a5:2 g5:2 e5:2 | c#5:2 g5^:4 | f#5:2 g5:2 e5:2 | "
             "d5:2 f5:2 a5:2 | d6^:4 a5_:2!%s")
    song_like = ("a4:3 a#4:1 c5:2 | f5^:6 | d5:3 e5:1 f5:2 | c#5^:6 | c5:3 a#4:1 a4:2 | a4:2 d5:2 f#5:2 | "
                 "g5:3 a5:1 a#5^:2 | a5:4 c#5:2")
    play(4, (0, FLUTE), dict(level=0.76, pan=0.46, sendb=0.12), fxsend=0.42)
    s.pattern(4, 1, melody(theme % SECOND_PASS, 88, more=instrument(FLUTE)), 48)
    s.pattern(4, 2, melody(song_like, 92, more=instrument(STRINGS)), 48)
    s.pattern(4, 3, melody(theme % FIRST_PASS, 98, more=instrument(TUTTI), up=-12), 48)
    # The end: the first notes of the tune once more, further and further apart.
    s.pattern(4, 4, melody("-:12 | -:6 | -:6 | -:6 | -:6 | d5:2 f5:2 a5:2 | d6_:6", 70,
                           more=(SECOND_PASS, *instrument(OBOE))), 48)

    # 5: the answers, in the bars where the tune holds its note.
    play(5, (0, CLARINET), dict(level=0.77, pan=0.68, sendb=0.10), fxsend=0.36)
    s.pattern(5, 1, melody("-:2 f4:1 e4:1 d4:1 e4:1 | f4:6 | -:2 a#4:1 a4:1 g4:1 a4:1 | g4:6 | "
                           "-:2 g4:1 f4:1 e4:1 f4:1 | "
                           "e4:4 c#4:2 | d4:2 c4:2 a3:2 | f3:4 a3:2", 84, more=(FIRST_PASS, *instrument(CLARINET))), 48)
    s.pattern(5, 2, melody("f4:6 | a4:2 g4:2 f4:2 | f4:6 | a#4:2 g#4:2 g4:2 | f4:6 | c4:6 | a#3:4 d4:2 | c#4:4 e4:2",
                           86,
                           more=(FIRST_PASS, *instrument(HORN))), 48)
    s.pattern(5, 3, melody("-:2 d4:1 e4:1 f4:1 a4:1 | f4:4 d4:2 | -:2 d4:1 f4:1 g4:1 a#4:1 | a4:4 g4:2 | "
                           "-:2 a#3:1 c#4:1 d#4:1 g4:1 | g4:2 e4:2 c#4:2 | d4:2 f4:2 a4:2 | a#4:4 a4:2", 104,
                           more=instrument(HORN)), 48)
    s.pattern(5, 4, melody("d4:12 | -:12 | g3:12 | -:6 | d4^:6", 74, more=(SECOND_PASS, *instrument(BELLS))), 48)

    # 6: the held chords, soft strings unless the scene wants more.
    play(6, (1, 0), dict(level=0.63, sendb=0.0), fxsend=0.5, cutoff=0.86)
    for slot, bank, loud in ((1, None, 56), (2, None, 78), (3, 4, 92)):
        s.pattern(6, slot, {bar * BAR + 1: (low, loud, f"gate={3.8 if slot == 3 and bar == 7 else 5.8}",
                                            *shape(kind, bank))
                            for bar, (low, kind) in enumerate(held[slot])}, 48)
    s.pattern(6, 4, {step: (low, 92, f"gate={size}", *shape(kind, 5))
                     for (low, kind), step, size in zip(held[4], (1, 13, 25, 37, 43), (11.5, 11.5, 11.5, 6, 6))}, 48)
    s.moves(6, 4, "level", {37 + n: 0.63 + 0.014 * n for n in (2, 4, 7, 9, 11)})

    # 7: the music box. In the second pass at the end of the song, only its strong notes are left.
    play(7, (0, CELESTA), dict(level=0.78, pan=0.60, sendb=0.30), fxsend=0.35)
    once = "!" + FIRST_PASS
    s.pattern(7, 1, melody(f"d6:2 a6^:4 | g#6:2{once} a6:2{once} f6:2{once} | d6:2 a#6^:4 | "
                           f"a6:2{once} g6:2{once} e6:2{once} | "
                           f"c#6:2 g6^:4 | f#6:2{once} g6:2{once} e6:2{once} | d6:2{once} f6:2{once} a6:2{once} | "
                           f"d7:6{once}", 92, more=instrument(CELESTA)), 48)
    wave = lambda low, *up: " ".join(f"{n}:1" for n in (low, *up, *reversed(up[:-1])))
    s.pattern(7, 2, melody(" | ".join(wave(*c.split()) for c in (
        "f3 a3 c4 f4", "a3 c4 f4 a4", "a#3 d4 f4 a#4", "a#3 c#4 f4 g4", "c4 f4 a4 c5", "f#3 c4 d4 f#4", "g3 a#3 d4 g4",
        "a3 c#4 e4 g4")), 78, (8, 0, 0, 4, 0, 0), more=instrument(HARP)), 48)
    s.pattern(7, 3, melody(" | ".join(wave(*c.split()) for c in (
        "d4 f4 a4 d5", "d4 f4 a#4 d5", "d4 g4 a#4 d5", "c#4 e4 a4 c#5", "d#4 g4 a#4 c#5", "c#4 e4 g4 a4",
        "d4 f4 a#4 d5")) +
        " | d4 g4 a#4 d5 c#5 a4", 84, (8, 0, 0, 4, 0, 0), more=instrument(SHORT)), 48)
    s.pattern(7, 4, melody("d6:2 a6^:4 | g#6:2 a6:2 f6:2 | a#5:2 f6^:4 | e6:2 f6:2 c#6:2 | g5:2 d6^:4 | "
                           "c#6:2 d6:2 a#5:2 | "
                           "a5:2 e6^:4 | d#6:2 e6:2 c#6:2", 90, more=instrument(CELESTA)), 48)

    # 8: what glitters: the harp, and the cymbal that grows into the loudest scene.
    play(8, (0, HARP), dict(level=0.74, pan=0.30, sendb=0.18), fxsend=0.38)
    s.pattern(8, 1, melody(" | ".join(wave(*c.split()) for c in (
        "d3 a3 d4 f4", "f3 a3 d4 f4", "g3 a#3 d4 g4", "e3 g3 c#4 e4", "c#3 g3 a#3 e4", "a2 g3 c#4 e4", "d3 f3 a3 d4",
        "d3 a3 d4 f4")), 64, (12, -4, 0, 4, 0, -4), more=instrument(HARP)), 48)
    s.pattern(8, 2, melody("-:6 | f6:1 e6:1 f6:1 a6:1 g6:1 f6:1 | -:6 | f6:1 c#6:1 a#5:1 c#6:1 f6:1 g6:1 | -:6 | "
                           "f#6:2 d6:2 c6:2 | a#5:1 c6:1 d6:1 e6:1 f6:1 g6:1 | e6:4 c#6:2", 82,
                           more=(FIRST_PASS, *instrument(FLUTE))), 48)
    s.pattern(8, 3, melody("f6:2 e6:1 f6:1 a6:2 | -:6 | g6:2 f6:1 g6:1 a#6:2 | -:6 | c#6:2 a#5:1 c#6:1 d#6:2 | -:6 | "
                           "f6:1 e6:1 f6:1 a6:1 g6:1 f6:1 | g6:4 a6:2", 86, more=instrument(FLUTE)), 48)
    s.pattern(8, 4, {**melody("a4:12 | a#4:12 | a#4:12 | a4:6", 60, more=instrument(TREMOLO)),
                     43: (SWELL, 112, "gate=6", *hit)}, 48)

    #        T1 T2 T3 T4 T5 T6 T7 T8
    s.scene(3, (1, 1, 1, 1, 1, 1, 1, 1), muted="1,2,3,4,5")
    s.scene(6, (1, 1, 1, 1, 1, 1, 1, 1), muted="7")
    s.scene(6, (2, 2, 2, 2, 2, 2, 2, 2))
    s.scene(3, (4, 4, 4, 4, 4, 4, 4, 4), muted="3,4,5")
    s.scene(6, (3, 3, 3, 3, 3, 3, 3, 3))
    s.scene(6, (1, 1, 1, 4, 4, 1, 1, 1), muted="1,3")
    # Not in the song, to be started by hand: the waltz without its tune, and its middle part for the whole orchestra.
    s.scene(6, (1, 1, 1, 1, 1, 1, 1, 1), muted="4,5,7", chain=False)
    s.scene(6, (3, 2, 2, 2, 2, 2, 2, 2), chain=False)
    return s
