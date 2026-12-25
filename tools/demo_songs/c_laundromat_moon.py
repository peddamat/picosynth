"""Laundromat Moon: lo-fi boom bap at 84, F minor, heavy swing. An invented soul record is cut into 16 slices and played
in another order, higher and lower. Also holds the SoundFont and WAV tools of the other two c_ songs."""
import math, os, random, struct

from make_demos import Song, chunk

NAMES = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}


def n(name):
    """Ab3 is 56, C4 is 60, F#2 is 42."""
    if not isinstance(name, str):
        return name
    return NAMES[name[0]] + {"b": -1, "#": 1}.get(name[1], 0) + 12 * (int(name[-1]) + 1)


def hz(note):
    return 440.0 * 2 ** ((n(note) - 69) / 12)


def steps(*events):
    """(step, note, velocity, gate, more fields...) -> what Song.pattern takes."""
    return {at: (n(pitch), velocity, f"gate={gate}", *more) for at, pitch, velocity, gate, *more in events}


def later(pattern, by):
    return {at + by: event for at, event in pattern.items()}


class Tune(Song):
    """A Song with the fields that Song has no arguments for."""

    def __init__(self, name, bpm, swing, root, scale, chord, follow, quantize="bar"):
        super().__init__(name, bpm, swing, root, scale)
        self.quantize = quantize
        self.head[3] = f"key root={root} scale={scale} chord={chord} follow={','.join(map(str, follow))}"

    def track(self, number, engine, mixer, params, file=None, data=None, mono=False):
        super().track(number, engine, mixer, params, file, data)
        if mono:
            self.body[-1] = self.body[-1].replace("mono=off", "mono=on")

    def write(self, folder):
        super().write(folder)
        path = os.path.join(folder, self.name, self.name + ".monad")
        with open(path) as f:
            text = f.read()
        with open(path, "w") as f:
            f.write(text.replace("quantize=bar", "quantize=" + self.quantize, 1))


# ---- Sound -----------------------------------------------------------------------------------------

def pcm(channels, peak=0.85, rate=48000):
    """A 16-bit WAV of one or two channels."""
    top = max(max(abs(s) for s in c) for c in channels)
    ints = [int(round(s / top * peak * 32767)) for frame in zip(*channels) for s in frame]
    data = struct.pack(f"<{len(ints)}h", *ints)
    count = len(channels)
    return struct.pack("<4sI4s4sIHHIIHH4sI", b"RIFF", 36 + len(data), b"WAVE", b"fmt ", 16, 1, count, rate,
                       rate * 2 * count, 2 * count, 16, b"data", len(data)) + data


def partials(rate, seconds, parts, attack=0.001):
    """Sines that fall towards a level: (Hz, level, falls per second, level that stays, phase)."""
    out = [0.0] * int(rate * seconds)
    for f, level, fall, stays, phase in parts:
        if f > 0.46 * rate:
            continue
        w = 2 * math.pi * f / rate
        k, a, b = 2 * math.cos(w), math.sin(phase), math.sin(phase - w)
        falling, less = level - stays, math.exp(-fall / rate)
        for i in range(len(out)):
            out[i] += a * (stays + falling)
            a, b, falling = k * a - b, a, falling * less
    rise = int(attack * rate)
    for i in range(rise):
        out[i] *= i / rise
    return out


def hiss(rate, seconds, seed, low, high):
    """Noise between two frequencies, 12 dB per octave at each side."""
    noise, out = random.Random(seed), []
    kl, kh = (1 - math.exp(-2 * math.pi * f / rate) for f in (high, low))
    a = b = c = d = 0.0
    for _ in range(int(rate * seconds)):
        a += (noise.random() * 2 - 1 - a) * kl
        b += (a - b) * kl
        c += (b - c) * kh
        d += (b - c - d) * kh
        out.append(b - c - d)
    top = max(map(abs, out))
    return [s / top for s in out]


def fall(sound, rate, per_second, attack=0.0, delay=0.0):
    return [s * math.exp(-(i / rate - delay) * per_second) * (min(1.0,
        (i / rate - delay) / attack) if attack else 1.0)
            if i >= delay * rate else 0.0 for i, s in enumerate(sound)]


def mix(*parts):
    """(level, samples) pairs of any length."""
    out = [0.0] * max(len(s) for _, s in parts)
    for level, sound in parts:
        for i, s in enumerate(sound):
            out[i] += level * s
    return out


def drive(sound, amount):
    top = max(map(abs, sound))
    return [math.tanh(amount * s / top) for s in sound]


def sweep(rate, seconds, base, more, bend, per_second):
    """A drum skin: a sine that starts at base + more Hz and falls to base."""
    out, phase = [], 0.0
    for i in range(int(rate * seconds)):
        t = i / rate
        phase += 2 * math.pi * (base + more * math.exp(-t * bend)) / rate
        out.append(math.sin(phase) * math.exp(-t * per_second) * min(1.0, t / 0.001))
    return out


# ---- SoundFont -------------------------------------------------------------------------------------

class Font:
    """Writes .sf2 with what the player supports: layers by key and velocity, panned layers for stereo, several banks,
    choke groups, a filter with an envelope, and vibrato."""

    SECONDS = dict(vibrato_after=23, env_attack=26, env_hold=27, env_decay=28, env_release=30, attack=34, hold=35,
                   decay=36,
                   release=38)
    PLAIN = dict(vibrato=6, env_pitch=7, env_cutoff=11, env_sustain=29, semitones=51, cents=52, group=57, root=58)
    TENTHS = dict(q=9, pan=17, sustain=37)  # dB, percent (-50 left to 50 right), dB below full
    HERTZ = dict(cutoff=8, vibrato_hz=24)

    def __init__(self):
        self.smpl, self.shdr, self.instruments, self.presets = b"", b"", [], []
        self.samples = 0

    def sample(self, name, sound, rate, root, loop=None, peak=0.7):
        """loop: (first, end) in samples. The sound must go on at `end` as it does at `first`."""
        top = max(map(abs, sound))
        ints = [int(round(s / top * peak * 32767)) for s in sound]
        start, count = len(self.smpl) // 2, len(ints)
        if loop:
            ints = ints[:loop[1]] + ints[loop[0]:loop[0] + 16]  # the interpolation reads past the end of the loop
            count = len(ints)
        a, b = loop or (0, 0)
        self.smpl += struct.pack(f"<{count}h", *ints) + bytes(92)
        self.shdr += name.encode().ljust(20, b"\0") + struct.pack("<5IBbHH", start, start + count, start + a,
            start + b,
                                                                  rate, root, 0, 0, 1)
        self.samples += 1
        return self.samples - 1, bool(loop)

    def zone(self, sample, keys=(0, 127), velocities=(0, 127), **values):
        index, looped = sample
        out = struct.pack("<HBB", 43, *keys) + struct.pack("<HBB", 44, *velocities)
        for key, value in values.items():
            if key in self.SECONDS:
                number, value = self.SECONDS[key], round(1200 * math.log2(value))
            elif key in self.HERTZ:
                number, value = self.HERTZ[key], round(1200 * math.log2(value / 8.1758))
            elif key in self.TENTHS:
                number, value = self.TENTHS[key], round(value * 10)
            else:
                number = self.PLAIN[key]
            out += struct.pack("<Hh", number, value)
        return out + struct.pack("<HhHh", 54, int(looped), 53, index)

    def preset(self, bank, number, name, zones):
        self.presets.append((bank, number, name.encode().ljust(20, b"\0"), len(self.instruments)))
        self.instruments.append((name.encode().ljust(20, b"\0"), zones))

    def bytes(self):
        phdr = pbag = pgen = inst = ibag = igen = b""
        zones = 0
        for i, (bank, number, name, instrument) in enumerate(self.presets):
            phdr += name + struct.pack("<HHHIII", number, bank, i, 0, 0, 0)
            pbag += struct.pack("<HH", i, 0)
            pgen += struct.pack("<HH", 41, instrument)
        for name, parts in self.instruments:
            inst += name + struct.pack("<H", zones)
            zones += len(parts)
            for part in parts:
                ibag += struct.pack("<HH", len(igen) // 4, 0)
                igen += part
        count = len(self.presets)
        phdr += b"EOP".ljust(20, b"\0") + struct.pack("<HHHIII", 0, 0, count, 0, 0, 0)
        pbag += struct.pack("<HH", count, 0)
        inst += b"EOI".ljust(20, b"\0") + struct.pack("<H", zones)
        ibag += struct.pack("<HH", len(igen) // 4, 0)
        tables = (("phdr", phdr), ("pbag", pbag), ("pmod", bytes(10)), ("pgen", pgen + bytes(4)), ("inst", inst),
                  ("ibag", ibag), ("imod", bytes(10)), ("igen", igen + bytes(4)),
                  ("shdr", self.shdr + b"EOS".ljust(46, b"\0")))
        info = chunk(b"ifil", struct.pack("<HH", 2, 1)) + chunk(b"INAM", b"picosynth demo\0\0")
        return chunk(b"RIFF", b"sfbk" + chunk(b"LIST", b"INFO" + info) +
                     chunk(b"LIST", b"sdta" + chunk(b"smpl", self.smpl)) +
                     chunk(b"LIST", b"pdta" + b"".join(chunk(k.encode(), v) for k, v in tables)))


def looped(rate, root, cycles, attack, parts):
    """A tone with a strike and a loop of `cycles` periods. parts: (ratio, level, falls per second, level in the loop).
    What stays in the loop needs a ratio that is a multiple of 1 / cycles. Returns the sound, its rate and the loop."""
    period = rate / hz(root)
    length = round(period * cycles)
    true_rate = round(length * hz(root) / cycles)  # so that the loop holds whole periods
    f = hz(root)
    first = int(attack * true_rate)
    sound = partials(true_rate, (first + length + 32) / true_rate,
                     [(round(ratio * cycles) / cycles * f if stays else ratio * f, level, down, stays, 0.7 * k * k)
                      for k, (ratio, level, down, stays) in enumerate(parts)])
    return sound, true_rate, (first, first + length)


def chord_zones(samples, chords, first_key, spread=36, **values):
    """Each key from first_key plays one chord. samples: {root: sample}, and each note takes the nearest one."""
    zones = []
    for key, chord in enumerate(chords, first_key):
        for i, note in enumerate(map(n, chord)):
            root = min(samples, key=lambda r: abs(r - note))
            side = spread * (2 * i / (len(chord) - 1) - 1) * (1 if key & 1 else -1)
            zones.append((samples[root], dict(keys=(key, key), root=root + key - note, pan=round(side), **values)))
    return zones


# ---- The sounds of this song -----------------------------------------------------------------------

FM9, DBMAJ9, BBM9, C7ALT, EB13, ABMAJ9, CM7, C7SUS, G7ALT, FM69 = CHORDS = (
    ("Ab3", "C4", "Eb4", "G4"), ("F3", "Ab3", "C4", "Eb4"), ("Ab3", "C4", "Db4", "F4"), ("E3", "Ab3", "Bb3", "Eb4"),
    ("G3", "C4", "Db4", "F4"), ("G3", "Bb3", "C4", "Eb4"), ("Bb3", "C4", "Eb4", "G4"), ("Bb3", "C4", "F4", "G4"),
    ("F3", "B3", "Eb4", "Bb4"), ("Ab3", "D4", "G4", "C5"))


def soul_record(bpm):
    """Two bars from a record that never was: electric piano, strings and a high line. Two chords a bar, so slices 1-4
    are Fm9, 5-8 Dbmaj9, 9-12 Bbm9 and 13-16 C7 altered. 24 kHz, with 12 bits left, as an old sampler had it."""
    rate = 24000
    half = int(rate * 60 / bpm * 2)
    total = half * 4
    left, right = [0.0] * total, [0.0] * total
    wow = [1 + 0.0016 * math.sin(2 * math.pi * 0.7 * i / rate) + 0.0007 * math.sin(2 * math.pi * 5.1 * i / rate)
           for i in range(total)]
    bow = [sum(math.sin(2 * math.pi * k * i / 2048) * math.exp(-0.32 * k) / k ** 0.4 for k in range(1, 9))
           for i in range(2048)]
    top = (("C6", "Ab5", "G5", "Eb5"), ("F5", "Ab5", "C6", "Eb6"), ("Db6", "C6", "Ab5", "F5"),
           ("E5", "Ab5", "Bb5", "C6"))
    for c, chord in enumerate((FM9, DBMAJ9, BBM9, C7ALT)):
        start = c * half
        for i, note in enumerate(map(n, chord)):
            side = 0.25 + 0.5 * i / 3
            step = 2 * math.pi * hz(note) / rate
            phase = 0.0
            for at, level in ((0, 1.0), (half // 2, 0.62), (half * 3 // 4, 0.45)):  # the piano strikes again
                for k in range(min(half, half + 400 - at) if at else half):
                    j = start + at + k
                    if j >= total:
                        break
                    t = k / rate
                    phase += step * wow[j]
                    env = level * math.exp(-t * 2.4) * min(1.0, t / 0.002) * (1.0 if at + k < half else 0.0)
                    s = env * math.sin(phase + (0.5 + 1.1 * level * math.exp(-t * 9)) * math.sin(phase)) + \
                        env * 0.12 * math.exp(-t * 26) * math.sin(14 * phase)
                    left[j] += 0.5 * (1 - side) * s
                    right[j] += 0.5 * side * s
            for d, (cents, pan) in enumerate(((-7, 0.1), (6, 0.9))):  # strings an octave up
                place = 300.0 * d + 77 * i
                inc = 2 * hz(note) * 2 ** (cents / 1200) * 2048 / rate
                for k in range(half):
                    j = start + k
                    place += inc * wow[j]
                    s = 0.075 * bow[int(place) & 2047] * min(1.0, k / (0.12 * rate), (half - k) / (0.02 * rate))
                    left[j] += s * (1 - pan)
                    right[j] += s * pan
        for q, note in enumerate(top[c]):
            inc, phase = 2 * math.pi * hz(note) / rate, 0.0
            for k in range(half // 4):
                j = start + q * (half // 4) + k
                t = k / rate
                phase += inc * wow[j] * (1 + 0.004 * math.sin(2 * math.pi * 5.6 * t) * min(1, t * 6))
                s = 0.13 * (math.sin(phase) + 0.25 * math.sin(2 * phase)) * min(1.0, t / 0.025, (half // 4 - k) / 500)
                left[j] += 0.6 * s
                right[j] += 0.4 * s
    dust = random.Random(5)
    for side in (left, right):
        side[:] = drive(side, 1.25)
        at = 0
        while (at := at + int(dust.expovariate(16) * rate) + 1) < total - 40:
            level = 0.5 if dust.random() < 0.07 else 0.09 * dust.random() + 0.02
            for k in range(30):
                side[at + k] += level * math.exp(-k / 5) * math.cos(1.9 * k)
        for i in range(total):
            side[i] = round((side[i] + 0.006 * (dust.random() - 0.5)) * 1024) / 1024
    return pcm((left, right), 0.8, rate)


def voices():
    """Two takes of the same person, left and right, so mono makes them one. Parts of 0.4 s: "yeah", "huh", a record
    scratched to and fro, and "ooh" on F3."""
    rate = 32000

    def sing(seconds, pitch, formants, breath, seed, detune):
        noise, phase, out = random.Random(seed), 0.0, []
        memory = [[0.0, 0.0] for _ in range(4)]
        for i in range(int(seconds * rate)):
            t = i / rate / seconds
            f0 = pitch(t) * detune
            phase += f0 / rate
            phase -= int(phase)
            glottis = (1 - 2 * phase) * (1 - math.exp(-phase * 30)) + breath(t) * (noise.random() * 2 - 1)
            s = 0.0
            for (f, level, width), m in zip(formants(t), memory):
                r = math.exp(-math.pi * width / rate)
                y = glottis * (1 - r) + 2 * r * math.cos(2 * math.pi * f / rate) * m[0] - r * r * m[1]
                m[0], m[1] = y, m[0]
                s += level * y
            out.append(s * min(1.0, t / 0.05, (1 - t) / 0.25))
        return out

    glide = lambda a, b, t: a + (b - a) * min(1.0, max(0.0, t))
    yeah = lambda t: ((glide(290, 740, t * 3), 1.0, 90), (glide(2250, 1250, t * 2.2), 0.7, 130), (2600, 0.35, 180),
                      (3500, 0.2, 250))
    huh = lambda t: ((640, 1.0, 120), (1150, 0.6, 150), (2500, 0.3, 200), (3400, 0.2, 280))
    ooh = lambda t: ((330, 1.0, 70), (870, 0.4, 100), (2300, 0.08, 200), (3300, 0.05, 280))
    takes = []
    for take, detune in enumerate((1.0, 1.009)):
        a = drive(sing(0.36, lambda t: 175 - 45 * t, yeah, lambda t: 0.06, 21 + take, detune), 1.6)
        b = drive(sing(0.26, lambda t: 150 - 50 * t, huh, lambda t: 0.5 * math.exp(-t * 6) + 0.05, 31 + take, detune),
                  1.6)
        d = drive(sing(0.38, lambda t: hz("F3") * (1 + 0.006 * math.sin(t * 13)), ooh, lambda t: 0.03, 41 + take,
                       detune), 1.2)
        scratch = []  # the hand moves the record: forward, back, forward, back
        place = 0.0
        for i in range(int(0.38 * rate)):
            t = i / rate / 0.38
            speed = 2.3 * math.sin(2 * math.pi * 2 * t) * (1 + 0.4 * math.sin(7 * t))
            place = min(len(a) - 2.0, max(1.0, place + speed))
            k = int(place)
            scratch.append((a[k] + (a[k + 1] - a[k]) * (place - k)) * min(1.0, abs(speed) * 1.5) * min(1.0, t / 0.02,
                (1 - t) / 0.05))
        line = []
        for part, wait in ((a, 0.004 * take), (b, 0.0), (scratch, 0.0), (d, 0.006 * take)):
            line += ([0.0] * int(wait * rate) + part + [0.0] * rate)[:int(0.4 * rate)]
        takes.append(line)
    return pcm(takes, 0.85, rate)


# The keys of the kit
KICK, KICK_SOFT, SNARE, RIM, HAT, SHAKER, OPEN, RIDE = range(48, 56)


def moon_font():
    font = Font()
    rate = 32000
    kick = drive(mix((1, sweep(rate, 0.34, 54, 150, 42, 11)),
                     (0.35, fall(hiss(rate, 0.05, 1, 900, 5000), rate, 160))),
                  1.9)
    soft = sweep(rate, 0.24, 52, 70, 38, 14)
    snap = lambda seed, low, high, level: drive(mix((0.62, sweep(rate, 0.2, 186, 60, 60, 24)),
                                                    (0.3, sweep(rate, 0.14, 331, 40, 60, 34)),
                                                    (level, fall(hiss(rate, 0.26, seed, low, high), rate, 17))),
                                                 1.7)
    hard, brush = snap(2, 700, 9000, 1.15), snap(3, 500, 3500, 0.6)
    rim = mix((1, partials(rate, 0.09, ((1730, 1, 60, 0, 0), (2460, 0.5, 85, 0, 0), (540, 0.7, 45, 0, 0)))))
    metal = lambda seconds, down, seed: mix((1, fall(hiss(rate, seconds, seed, 7200, 15000), rate, down)),
                                            (0.05, partials(rate, seconds, [
                                                (f, 1, down, 0, f) for f in (5430, 6890, 8210, 9930, 11870, 13310)])))
    closed, tight, opened = metal(0.09, 62, 4), metal(0.05, 110, 5), metal(0.42, 9, 6)
    shaker = [s * min(1.0, i / 700) * math.exp(-max(0, i - 700) / 700)
              for i, s in enumerate(hiss(rate, 0.13, 8, 4200, 11000))]
    ride = mix((0.3, metal(0.9, 5, 9)),
               (0.5, partials(rate, 0.9, [(f, 1, d, 0, f) for f, d in ((3110, 7), (4370, 8), (5280, 6), (7930, 9))])))
    kit = {name: font.sample(name, sound, rate, 60, peak=peak) for name, sound, peak in (
        ("kick", kick, .9), ("kick soft", soft, .6), ("snare", hard, .8), ("snare brush", brush, .5),
        ("rim", rim, .5),
        ("hat", closed, .5), ("hat tight", tight, .4), ("open", opened, .5), ("shaker", shaker, .35),
        ("ride", ride, .4))}
    ring = dict(root=60, release=2.0)

    def drums(tuned):
        hit = lambda name, key, low=0, high=127, **more: font.zone(kit[name], (key, key), (low, high), **{
            **ring, "root": key - tuned, **more})
        return [hit("kick", KICK), hit("kick soft", KICK_SOFT), hit("snare", SNARE, 80),
                hit("snare brush", SNARE, 0, 79),
                hit("rim", RIM, pan=18), hit("hat", HAT, 72, group=1, pan=-12),
                hit("hat tight", HAT, 0, 71, group=1, pan=-12),
                hit("shaker", SHAKER, pan=30), hit("open", OPEN, group=1, pan=-12), hit("ride", RIDE, pan=24)]

    font.preset(128, 0, "Dusty Kit", drums(0))
    font.preset(128, 16, "Dusty Kit Slow", drums(-4))

    tine = {}
    for name in ("F3", "B3", "F4", "B4"):
        for hit, bright in (("soft", 0.35), ("hard", 1.0)):
            sound, true_rate, loop = looped(24000, name, 40, 0.42, (
                (1, 1, 3, .8), (2, .5 * bright, 9, .07), (3, .28 * bright, 12, .03), (41 / 40, .16, 1, .12),
                (14.02, .1 * bright, 34, 0),
                (4, .1 * bright, 16, 0)))
            tine[hit, n(name)] = font.sample(f"tine {name} {hit}", sound, true_rate, n(name), loop, 0.5)
    layers = lambda hit: {root: s for (h, root), s in tine.items() if h == hit}
    keys = dict(decay=2.8, sustain=60, release=0.5)
    font.preset(0, 0, "Moon Chords",
                [font.zone(s, velocities=v, **z)
                 for hit, v in (("soft", (0, 84)), ("hard", (85, 127)))
                 for s, z in chord_zones(layers(hit), CHORDS, 48, **keys)])
    split = lambda roots: [(0 if i == 0 else (roots[i - 1] + r) // 2 + 1,
                            127 if i == len(roots) - 1 else (r + roots[i + 1]) // 2, r)
                           for i, r in enumerate(roots)]
    font.preset(0, 4, "Moon Piano",
                [font.zone(tine[hit, r], (a, b), v, pan=side, cents=side // 8, **keys)
                 for hit, v in (("soft", (0, 84)), ("hard", (85, 127)))
                 for a, b, r in split([53, 59, 65, 71]) for side in (-40, 40)])

    bows = {}
    for name, seed in (("G3", 1), ("Eb4", 2), ("C5", 3)):
        sound, true_rate, loop = looped(24000, name, 80, 0.02, [
            (k * (80 + d) / 80, math.exp(-0.3 * k) / k ** .3 * a, 1, math.exp(-0.3 * k) / k ** .3 * a)
            for k in range(1, 9) for d, a in ((0, 1), (1, .6), (-1, .6))])
        bows[n(name)] = font.sample(f"strings {name}", sound, true_rate, n(name), loop, 0.45)
    font.preset(8, 0, "Night Strings", [font.zone(s, **z) for s, z in chord_zones(
        bows, CHORDS, 48, 44, attack=0.35, decay=6, sustain=6, release=0.9, cutoff=2600, vibrato=7, vibrato_hz=5.2,
        vibrato_after=0.4)])
    return font.bytes()


# ---- The song --------------------------------------------------------------------------------------

def patch(index):
    """HARMONICS for one of the 32 patches of a 6-op model."""
    return round((index + 0.5) / 32 / 1.02, 4)


FENDER, VIBES, GLOCKEN = patch(1), patch(18), patch(19)


def song():
    s = Tune("Laundromat Moon", 84, 0.66, "f", "minor-pentatonic", "7th", (3, 4, 6))
    s.head.append("repeat rate=1/16t gate=0.5 velocity=0.8")
    s.fx(clouds_mode="granular", clouds_position=0.22, clouds_size=0.72, clouds_density=0.7, clouds_texture=0.78,
         clouds_pitch=0, clouds_feedback=0.25, clouds_reverb=0.52, clouds_level=0.72)
    s.fx(delay_time="1/8t", delay_feedback=0.46, delay_tone=0.3, delay_width=0.75, delay_level=0.66,
         delay_toclouds=0.12)
    s.fx(pump_source=2, pump_release=0.42)
    s.macro(1, 0, cutoff="1:-0.42", sendb="8:0.4", fxsend="5:0.4")
    s.macro(2, 0, sendb="4:0.45", fxsend="4:0.5", timbre="4:-0.3")

    # 1: the record. Slice 1 is note 36. A slice is two steps long and always plays to its end.
    s.track(1, "sampler", dict(level=0.67, pump=0.42),
            dict(start=0, end=1, slices=16, pitch=0, cutoff=0.86, reso=0.04, decay=1, fxsend=0.1),
            "records/soul never pressed.wav", soul_record(84))
    cut = lambda *hits: {at: (35 + slice_, vel, *more) for at, slice_, vel, *more in hits}
    s.pattern(1, 1,
              cut(*((2 * i + 1, i + 1, 100, f"lock.cutoff={min(0.9, 0.42 + 0.034 * i):.3f}") for i in range(16))), 32)
    flip = cut((1, 1, 112), (4, 2, 88), (7, 1, 98), (9, 5, 110), (12, 6, 90), (15, 8, 100),
               (17, 9, 112), (19, 10, 90), (20, 9, 86), (23, 11, 98), (25, 13, 110), (28, 13, 84), (29, 14, 96),
               (31, 16, 92))
    s.pattern(1, 2, {**flip, **later(flip, 32), 60: (48, 92, "ratchet=2"), 61: (49, 100),
                     63: (51, 104, "ratchet=4", "lock.cutoff=0.55")}, 64)
    # The bridge: the Db slices five semitones down are Abmaj9, and the Bb slices seven up are Fm9 as chipmunks sing it.
    s.pattern(1, 3, cut((1, 5, 110), (4, 6, 84), (7, 5, 92), (9, 7, 104), (13, 8, 96),
                        (17, 5, 110, "lock.pitch=-5"), (20, 6, 84, "lock.pitch=-5"), (23, 5, 92, "lock.pitch=-5"),
                        (25, 7, 104, "lock.pitch=-5"),
                        (29, 8, 90, "lock.pitch=-5"), (33, 9, 110), (36, 10, 84), (39, 9, 92),
                        (41, 9, 100, "lock.pitch=7"),
                        (42, 10, 88, "lock.pitch=7"), (43, 11, 96, "lock.pitch=7"), (45, 12, 96), (49, 13, 110),
                        (52, 14, 86), (55, 13, 92),
                        (57, 15, 104), (60, 16, 90, "ratchet=2"), (61, 13, 100), (63, 16, 96, "ratchet=3")), 64)
    s.pattern(1, 4, cut((1, 1, 104), (3, 2, 90), (5, 3, 90), (9, 5, 100), (13, 7, 90),
                        (17, 9, 100, "lock.cutoff=0.66"),
                        (21, 11, 90, "lock.cutoff=0.62"), (25, 13, 100, "lock.cutoff=0.58"),
                        (29, 14, 88, "lock.cutoff=0.54"),
                        (33, 1, 96, "lock.cutoff=0.7"), (35, 2, 84, "lock.cutoff=0.66"),
                        (37, 1, 96, "lock.pitch=-12", "lock.cutoff=0.6"),
                        (41, 2, 90, "lock.pitch=-12", "lock.cutoff=0.52"),
                        (45, 1, 92, "lock.pitch=-12", "lock.cutoff=0.42")), 64)

    # 2: kick and snare, the source of the pump. The snare has another sample below velocity 80.
    font = moon_font()
    s.track(2, "soundfont", dict(level=0.8),
            dict(bank=1, preset=0, detune=0.5, stereo=0.4, cutoff=0.92, reso=0, decay=1, fxsend=0.02), "moon.sf2",
            font)
    beat = steps((1, KICK, 118, 2), (5, SNARE, 112, 2), (8, KICK, 92, 1), (11, KICK, 112, 2), (13, SNARE, 118, 2),
                 (17, KICK, 118, 2), (20, KICK, 90, 1), (21, SNARE, 112, 2), (24, SNARE, 46, 1, "prob=70"),
                 (26, KICK_SOFT, 80, 1),
                 (27, KICK, 110, 2), (29, SNARE, 118, 2), (32, KICK_SOFT, 84, 1, "cond=2:2"))
    s.pattern(2, 1, beat, 32)
    s.pattern(2, 2, {**beat, **later(beat, 32), 58: (KICK, 96), 61: (SNARE, 118, "lock.sendb=0.7"),
                     63: (SNARE, 84, "ratchet=2"), 64: (SNARE, 104, "ratchet=3")}, 64)
    s.pattern(2, 3, steps((1, KICK, 104, 2), (5, RIM, 90, 1), (11, KICK_SOFT, 100, 2), (13, RIM, 96, 1),
                          (16, RIM, 60, 1, "prob=60"),
                          (17, KICK, 104, 2), (21, RIM, 90, 1), (27, KICK_SOFT, 100, 2),
                          (29, RIM, 100, 1, "lock.sendb=0.6")), 32)
    s.pattern(2, 4, steps((1, KICK, 116, 2), (13, SNARE, 112, 2, "lock.sendb=0.75", "lock.preset=1")), 64)

    # 3: a round bass from 2-op FM.
    s.track(3, "plaits", dict(level=0.86, pan=0.5, pump=0.18),
            dict(model="2op-fm", harmonics=0.236, timbre=0.3, morph=0.52, cutoff=0.62, reso=0.05, decay=0.66,
                 fxsend=0))
    low = steps((1, "F1", 112, 2.5), (4, "F1", 84, 1), (7, "Ab1", 92, 1.5), (8, "C2", 86, 1), (9, "Db2", 110, 2.5),
                (12, "Db2", 84, 1),
                (15, "Ab1", 92, 1), (16, "A1", 78, 0.8), (17, "Bb1", 112, 2.5), (20, "Bb1", 84, 1),
                (23, "Ab1", 88, 1.5), (24, "Bb1", 84, 1),
                (25, "C2", 110, 2.5), (28, "C2", 84, 1), (30, "G1", 86, 1), (31, "E1", 96, 1.6))
    s.pattern(3, 1, low, 32)
    s.pattern(3, 2,
              {**low, **later(low, 32),
               **steps((56, "F2", 90, 1, "lock.timbre=0.42"), (59, "Bb1", 88, 1), (60, "C2", 84, 1),
                       (61, "E2", 92, 1), (63, "G1", 90, 1), (64, "E1", 98, 1))},
               64)
    s.pattern(3, 3, steps((1, "Db2", 112, 5), (7, "Db2", 86, 1), (9, "Ab1", 96, 2), (12, "Db2", 84, 1),
                          (15, "C2", 90, 1.5),
                          (17, "Ab1", 112, 5), (23, "Ab1", 86, 1), (25, "Eb2", 96, 2), (28, "Eb2", 84, 1),
                          (31, "A1", 90, 1.5),
                          (33, "Bb1", 112, 5), (39, "Bb1", 86, 1), (41, "F1", 96, 2), (44, "Bb1", 84, 1),
                          (47, "B1", 88, 1.5),
                          (49, "C2", 112, 5), (55, "C2", 86, 1), (57, "G1", 96, 2), (60, "C2", 84, 1),
                          (61, "G1", 88, 1), (63, "E1", 100, 1.6)), 64)

    # 4: the hook, played by three patches of the 6-op model.
    s.track(4, "plaits", dict(level=0.58, pan=0.55, sendb=0.3),
            dict(model="6op-b", harmonics=FENDER, timbre=0.5, morph=0.5, cutoff=0.86, reso=0, decay=0.7, fxsend=0.22))
    call = steps((1, "C5", 108, 2.4), (4, "Eb5", 92, 1.6), (6, "F5", 104, 3.4), (11, "Eb5", 94, 1),
                 (12, "C5", 100, 2.4), (15, "Bb4", 88, 1.8),
                 (17, "Ab4", 104, 2.4), (20, "Bb4", 90, 1), (22, "C5", 104, 4.4), (28, "Bb4", 90, 1),
                 (29, "Ab4", 96, 1.6), (31, "G4", 100, 1.8))
    answer = {**call, **steps((22, "C5", 100, 1), (24, "Eb5", 104, 3), (28, "C5", 92, 1), (29, "E5", 104, 1.6),
                              (31, "C5", 98, 1.8, "lock.sendb=0.75"))}
    s.pattern(4, 1, {**call, **later(answer, 32)}, 64)
    loud = {VIBES: 0.76, GLOCKEN: 0.81}  # these two patches are quieter than the piano
    glow = lambda line, sound, every: {at: (*e, f"lock.harmonics={sound}",
                                            f"lock.level={loud[sound]}") if i % every == 0 else e
                                       for i, (at, e) in enumerate(sorted(line.items()))}
    s.pattern(4, 2, {**glow(call, VIBES, 1), **later(glow(answer, VIBES, 1), 32)}, 64)
    # High and thin over the bridge: the same rhythm, turned upside down.
    s.pattern(4, 3, glow(steps((1, "Ab5", 88, 3), (6, "F5", 84, 3), (12, "Eb5", 80, 2), (15, "F5", 82, 2),
                               (17, "Eb5", 88, 6), (28, "C5", 78, 1),
                               (29, "Eb5", 82, 3), (33, "F5", 90, 3), (38, "Db5", 84, 3), (44, "C5", 80, 2),
                               (47, "Db5", 82, 2), (49, "E5", 94, 6),
                               (57, "G5", 84, 2), (60, "Bb5", 88, 1), (61, "Ab5", 86, 2),
                               (63, "G5", 90, 2, "lock.sendb=0.7")), GLOCKEN, 1), 64)
    s.pattern(4, 4,
              {**glow(call, VIBES, 2),
               **later(glow(steps((1, "C5", 96, 2.4), (4, "Eb5", 84, 1.6), (6, "F5", 100, 9, "lock.sendb=0.8")),
                            VIBES, 1),
                        32)},
               64)

    # 5: chords, one on each key from C3. Pads 1 to 10 play the ten chords of the song.
    s.track(5, "soundfont", dict(level=0.8, pan=0.46, sendb=0.1, pump=0.5),
            dict(bank=0, preset=0, detune=0.48, stereo=1, cutoff=0.78, reso=0, decay=1, fxsend=0.26), "moon.sf2",
            font)
    s.pattern(5, 1, steps((1, 48, 96, 3), (4, 48, 74, 1), (9, 49, 94, 3), (12, 49, 72, 1), (15, 49, 80, 1),
                          (17, 50, 96, 3), (20, 50, 74, 1),
                          (25, 51, 94, 3), (28, 51, 74, 1), (31, 51, 84, 1.4)), 32)
    s.pattern(5, 2, steps((1, 49, 90, 6), (8, 49, 72, 1), (11, 52, 84, 3), (17, 53, 90, 6), (24, 53, 72, 1),
                          (27, 53, 82, 3), (33, 50, 90, 6),
                          (40, 50, 72, 1), (43, 55, 84, 3), (49, 55, 90, 6), (56, 51, 74, 1), (59, 51, 90, 5)), 64)
    held = ["lock.bank=0.5"]
    s.pattern(5, 3, steps((1, 48, 88, 7.8, *held), (9, 49, 86, 7.8, *held), (17, 50, 88, 7.8, *held),
                          (25, 51, 88, 7.6, *held)), 32)
    s.pattern(5, 4, steps((1, 48, 88, 15, *held), (17, 50, 88, 7.8, *held), (25, 51, 84, 7.6, *held),
                          (33, 57, 92, 24, *held)), 64)

    # 6: a plucked string. The first pattern has 24 steps, so it meets the chords in another place each time.
    s.track(6, "plaits", dict(level=0.9, pan=0.3, sendb=0.26, trim=8),
            dict(model="string", harmonics=0.25, timbre=0.42, morph=0.42, cutoff=0.8, reso=0, decay=0.6, fxsend=0.2))
    s.pattern(6, 1, steps((3, "C4", 84, 2), (6, "F4", 90, 2), (8, "Eb4", 80, 2), (11, "C4", 86, 2),
                          (14, "Bb3", 78, 2, "prob=80"), (16, "C4", 84, 3),
                          (20, "Ab3", 76, 2, "cond=1:2"), (20 + 2, "Bb3", 80, 2)), 24)
    s.pattern(6, 2, steps((1, "Ab4", 100, 2), (4, "C5", 92, 2), (6, "Eb5", 102, 4), (12, "Db5", 88, 1),
                          (13, "C5", 94, 2), (15, "Ab4", 88, 2),
                          (17, "G4", 100, 2), (20, "Bb4", 92, 2), (22, "C5", 102, 5), (28, "Bb4", 86, 1),
                          (29, "Ab4", 90, 2), (31, "Eb4", 86, 2),
                          (33, "F4", 100, 2), (36, "Ab4", 92, 2), (38, "Db5", 104, 4), (44, "C5", 88, 1),
                          (45, "Bb4", 94, 2), (47, "Ab4", 88, 2),
                          (49, "G4", 100, 2), (52, "Bb4", 92, 1), (54, "E4", 96, 3), (58, "G4", 84, 1, "ratchet=2"),
                          (59, "Bb4", 96, 2),
                          (61, "Db5", 100, 2), (63, "E5", 106, 2, "lock.sendb=0.8")), 64)

    # 7: hats and shaker from the same SoundFont file. The closed hat ends the open one.
    s.track(7, "soundfont", dict(level=0.75, pan=0.6, trim=10), dict(bank=1, preset=0, detune=0.5, stereo=1,
        cutoff=0.9, reso=0, decay=1, fxsend=0.04), "moon.sf2", font)
    hats = {at: (HAT, vel, "gate=0.5") for at, vel in zip((1, 3, 5, 7, 8, 9, 11, 13, 15, 16),
        (92, 74, 88, 78, 52, 92, 72, 88, 78, 56))}
    s.pattern(7, 1, {**hats, **later(hats, 16), 4: (HAT, 44, "prob=50"), 23: (OPEN, 80, "gate=1.5"),
                     26: (HAT, 48, "prob=60"), 32: (HAT, 60, "ratchet=2", "cond=2:2")}, 32)
    s.pattern(7, 2, {**{at: (SHAKER, 88 if at % 4 == 3 else 62, "gate=0.8") for at in range(1, 17)},
                     1: (RIDE, 92, "gate=2"), 9: (RIDE, 80, "gate=2"),
                     16: (OPEN, 72, "gate=1", "cond=2:4")})

    # 8: the voice. START and END pick one of four parts of a stereo file that is loaded as mono.
    part = lambda k: (f"lock.start={k / 4:.3f}", f"lock.end={(k + 1) / 4 - 0.008:.3f}")
    s.track(8, "sampler", dict(level=0.65, pan=0.62, sendb=0.3),
            dict(start=0, end=0.242, slices=1, pitch=0, cutoff=0.86, reso=0.05, decay=1, fxsend=0.16),
            "voice/two takes.wav", voices(), mono=True)
    s.pattern(8, 1, {13: (48, 96, "gate=2", *part(0)), 47: (48, 84, "gate=2", *part(1), "lock.pitch=-3"),
                     59: (48, 104, "gate=2", *part(2)), 61: (48, 100, "gate=2", *part(2), "lock.pitch=5"),
                     63: (48, 104, "gate=2", *part(2), "ratchet=2")}, 64)
    ooh = lambda at, pitch, vel=92: {at: (48, vel, "gate=4", *part(3), f"lock.pitch={pitch}")}  # on F3
    s.pattern(8, 2, {**ooh(1, 7), **ooh(17, 3), **ooh(33, 0), **ooh(49, -1), 15: (48, 88, "gate=2", *part(1)),
                     31: (48, 84, "gate=2", *part(1), "lock.pitch=4"),
                     61: (48, 104, "gate=2", *part(0), "lock.sendb=0.8")}, 64)

    #         T1 T2 T3 T4 T5 T6 T7 T8
    s.scene(4, (1, 3, 1, 1, 3, 1, 1, 1), muted="2,3,4,7,8")
    s.scene(4, (2, 1, 1, 1, 1, 1, 1, 1), muted="4,5")
    s.scene(4, (2, 2, 2, 1, 1, 1, 1, 1), muted="6")
    s.scene(4, (3, 1, 3, 3, 2, 2, 2, 2), muted="4")
    s.scene(4, (1, 3, 1, 2, 3, 1, 2, 1), muted="3,6,7")
    s.scene(4, (3, 2, 3, 3, 2, 2, 1, 2))
    s.scene(4, (2, 2, 2, 2, 1, 1, 1, 1))
    s.scene(4, (4, 4, 4, 4, 4, 1, 2, 1), muted="3,6,7,8")
    return s
