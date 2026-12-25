"""Veranda Season: bossa nova in G major, 140 in the feet and 70 on the display.

One step is an eighth note of the bossa, so one pattern of 64 steps is a whole eight-bar phrase and the clave fits into
16 steps. All instruments that sound wooden here are computed below: nylon guitar chords (a sliced sample, because a
step plays one note), an upright bass and a flute (SoundFonts), and a percussion kit (another sliced sample). Plaits
adds the vibraphone (MODAL) and the strings (WAVETABLE), and Clouds is a small room in LOOP DLY.

The instruments and the class Demo are also used by the other d_ songs.
"""
import math, os, random, struct

from make_demos import NOTES, Song, chunk, note


# ---- A Song with the records that make_demos has no method for ---------------------------------------

class Demo(Song):
    def __init__(self, name, bpm, swing, root, scale, chord="7th", follow="1,2,3,4,5,6,7,8", quantize="bar",
                 repeat=("1/16", 0.65, 0.88)):
        super().__init__(name, bpm, swing, root, scale)
        self.quantize = quantize
        self.head[-1] += f" chord={chord} follow={follow}"
        self.head.insert(3, f"repeat rate={repeat[0]} gate={repeat[1]} velocity={repeat[2]}")

    def write(self, folder):
        super().write(folder)
        path = os.path.join(folder, self.name, self.name + ".monad")
        with open(path) as f:
            text = f.read()
        with open(path, "w", newline="\n") as f:
            f.write(text.replace(" quantize=bar ", f" quantize={self.quantize} ", 1))


def hz(pitch):
    return 440.0 * 2 ** ((note(pitch) - 69) / 12)


def human(seed, spread=5):
    """Small differences in velocity, the same in every run."""
    rng = random.Random(seed)
    return lambda v: max(1, min(127, v + rng.randint(-spread, spread)))


# ---- Sound files -------------------------------------------------------------------------------------

def ints(samples, peak):
    top = max(1e-9, max(abs(s) for s in samples))
    return [int(round(s / top * peak * 32767)) for s in samples]


def wave_file(samples, rate, peak=0.88):
    data = struct.pack(f"<{len(samples)}h", *ints(samples, peak))
    head = struct.pack("<4sI4s4sIHHIIHH4sI", b"RIFF", 36 + len(data), b"WAVE", b"fmt ", 16, 1, 1, rate, rate * 2, 2, 16,
                       b"data", len(data))
    return head + data


def slices(sounds, seconds, rate, peak=0.88):
    """Puts sounds of any length into slices of the same length, each with a short fade at its end."""
    size = int(seconds * rate)
    out = []
    for sound in sounds:
        cut = list(sound[:size]) + [0.0] * (size - len(sound))
        fade = min(size, int(0.03 * rate))
        for i in range(fade):
            cut[size - 1 - i] *= i / fade
        out += cut
    return wave_file(out, rate, peak)


def cents(seconds):
    return int(round(1200 * math.log2(seconds)))


def font(presets):
    """presets: (name, zones). A zone is (lowest key, highest key, root key, samples, rate, loop or None, generators).

    Several zones make a multisample. A loop is (first sample, sample after the last one).
    """
    smpl = shdr = phdr = pbag = pgen = inst = ibag = igen = b""
    bags = gens = samples = 0
    for i, (name, zones) in enumerate(presets):
        label = name.encode().ljust(20, b"\0")
        phdr += label + struct.pack("<HHHIII", i, 0, i, 0, 0, 0)
        pbag += struct.pack("<HH", i, 0)
        pgen += struct.pack("<HH", 41, i)
        inst += label + struct.pack("<H", bags)
        for low, high, root, wave, rate, loop, more in zones:
            body = ints(wave, 0.8)
            first = len(smpl) // 2
            a, b = loop or (0, len(body))
            if loop:
                body = body[:b] + body[a:a + 16]  # the interpolation reads past the end of the loop
            smpl += struct.pack(f"<{len(body)}h", *body) + bytes(92)
            shdr += label + struct.pack("<5IBbHH", first, first + len(body), first + a, first + b, rate, root, 0, 0, 1)
            ibag += struct.pack("<HH", gens, 0)
            zone = [(43, low | high << 8)] + sorted(more.items()) + [(54, 1 if loop else 0), (53, samples)]
            for gen, value in zone:
                igen += struct.pack("<HH", gen, value & 0xFFFF)
            gens += len(zone)
            bags += 1
            samples += 1
    phdr += b"EOP".ljust(20, b"\0") + struct.pack("<HHHIII", 0, 0, len(presets), 0, 0, 0)
    pbag += struct.pack("<HH", len(presets), 0)
    inst += b"EOI".ljust(20, b"\0") + struct.pack("<H", bags)
    ibag += struct.pack("<HH", gens, 0)
    shdr += b"EOS".ljust(46, b"\0")
    tables = b"".join((chunk(b"phdr", phdr), chunk(b"pbag", pbag), chunk(b"pmod", bytes(10)),
                       chunk(b"pgen", pgen + bytes(4)), chunk(b"inst", inst), chunk(b"ibag", ibag),
                       chunk(b"imod", bytes(10)), chunk(b"igen", igen + bytes(4)), chunk(b"shdr", shdr)))
    info = chunk(b"ifil", struct.pack("<HH", 2, 1)) + chunk(b"INAM", b"picosynth demo\0\0")
    return chunk(b"RIFF", b"sfbk" + chunk(b"LIST", b"INFO" + info) + chunk(b"LIST", b"sdta" + chunk(b"smpl", smpl)) +
                 chunk(b"LIST", b"pdta" + tables))


# SoundFont generators, by number
PAN, VIB_PITCH, VIB_DELAY, VIB_RATE, FILTER = 17, 6, 23, 24, 8
ATTACK, DECAY, SUSTAIN, RELEASE = 34, 36, 37, 38


# ---- Strings and wood --------------------------------------------------------------------------------

def resonate(samples, rate, modes):
    """Adds the resonances of a body: (frequency, seconds to fall by 60 dB, level)."""
    out = list(samples)
    for freq, fall, level in modes:
        r = 10 ** (-3 / (fall * rate))
        a1, a2, gain = 2 * r * math.cos(2 * math.pi * freq / rate), -r * r, (1 - r) * level * 6
        y1 = y2 = 0.0
        for n, x in enumerate(samples):
            y1, y2 = gain * x + a1 * y1 + a2 * y2, y1
            out[n] += y1
    return out


GUITAR_BODY = ((102, 0.12, 0.6), (212, 0.08, 0.45), (405, 0.05, 0.5), (1150, 0.02, 0.5))


def string(pitch, seconds, rate, seed, tone=0.45, ring=2.6, at=0.16):
    """A plucked nylon string (Karplus-Strong). tone: 0 dull to 1 bright. at: where the finger is, 0 to 0.5."""
    freq = hz(pitch)
    noise = random.Random(seed)
    damp = 0.36  # what the loop loses at the top on every round
    total = rate / freq - damp
    whole = int(total - 0.1)
    part = total - whole
    allpass = (1 - part) / (1 + part)
    fall = 10 ** (-3 / (freq * ring))
    shape, a, b = [], 0.0, 0.0
    for _ in range(whole):
        a += tone * (noise.uniform(-1, 1) - a)
        b += tone * (a - b)
        shape.append(b)
    comb = max(1, int(at * whole))
    shape = [shape[n] - shape[n - comb] for n in range(whole)]
    middle = sum(shape) / whole
    top = max(abs(v - middle) for v in shape)
    line = [(v - middle) / top for v in shape]
    out, k, last, ax, ay = [], 0, 0.0, 0.0, 0.0
    for _ in range(int(seconds * rate)):
        x = line[k]
        out.append(x)
        y = fall * ((1 - damp) * x + damp * last)
        last = x
        ay = allpass * (y - ay) + ax
        ax = y
        line[k] = ay
        k = k + 1 if k + 1 < whole else 0
    return out


def mixed(parts, seconds, rate):
    """parts: (seconds of delay, level, samples)"""
    out = [0.0] * int(seconds * rate)
    for delay, level, samples in parts:
        start = int(delay * rate)
        for n in range(min(len(samples), len(out) - start)):
            out[start + n] += level * samples[n]
    return out


def level(peak, samples):
    top = max(abs(s) for s in samples)
    return [peak * s / top for s in samples]


def nylon_chord(notes, seconds, rate, seed, spread=0.004, tone=0.42):
    """Fingers pluck almost at once, the lowest string first and the highest a little louder."""
    parts = [(i * spread, 0.8 + 0.1 * i, string(n, seconds, rate, seed * 10 + i, tone)) for i, n in enumerate(notes)]
    return resonate(mixed(parts, seconds, rate), rate, GUITAR_BODY)


def nylon_note(pitch, seconds, rate, seed, tone=0.5):
    return resonate(string(pitch, seconds, rate, seed, tone, ring=3.2), rate, GUITAR_BODY)


def upright(pitch, seconds, rate, seed):
    """A bass string pulled with the finger: a soft thump, then a tone that starts a little sharp."""
    freq, noise = hz(pitch), random.Random(seed)
    count = int(seconds * rate)
    out = [0.0] * count
    for k in range(1, 15):
        if k * freq > 0.4 * rate:
            break
        level = abs(math.sin(math.pi * k * 0.21)) / k ** 1.05 + (0.25 if k in (2, 3) else 0)
        fall = 10 ** (-3 / ((2.6 / (1 + 0.42 * (k - 1))) * rate))
        stretch = k * math.sqrt(1 + 0.00035 * k * k)
        phase, env = noise.random(), level
        for n in range(count):
            t = n / rate
            phase += stretch * freq * (1 + 0.009 * math.exp(-t * 32)) / rate
            out[n] += env * min(1.0, n / (0.004 * rate)) * math.sin(2 * math.pi * phase)
            env *= fall
    low = 0.0
    for n in range(int(0.06 * rate)):
        low += 0.12 * (noise.uniform(-1, 1) - low)
        out[n] += 2.2 * low * math.exp(-n / rate * 75)
    for n in range(min(count, int(0.04 * rate))):
        out[count - 1 - n] *= n / (0.04 * rate)
    return out


def flute(pitch, rate, seed, breath=0.05):
    """An attack with more breath, then a loop of 60 periods or so. Returns the samples and the loop."""
    freq, noise = hz(pitch), random.Random(seed)
    periods = int(0.42 * freq)
    size = round(periods * rate / freq)
    lead = int(0.16 * rate)
    turn = 2 * math.pi * periods / size  # exactly whole periods in the loop
    levels = (1.0, 0.42, 0.2, 0.07, 0.045, 0.02)
    # Breath: noise around the second partial, the same at both ends of the loop.
    cross = int(0.05 * rate)
    raw, low, band = [], 0.0, 0.0
    f, q = 2 * math.sin(math.pi * min(0.2, 2.1 * freq / rate)), 0.5
    for _ in range(size + cross):
        band += f * (noise.uniform(-1, 1) - low - q * band)
        low += f * band
        raw.append(band)
    air = raw[:size]
    for n in range(cross):
        w = n / cross
        air[n] = raw[n] * math.sqrt(w) + raw[size + n] * math.sqrt(1 - w)
    tone = [sum(v * math.sin(turn * (k + 1) * n + 0.6 * k * k) for k, v in enumerate(levels)) for n in range(size)]
    out = []
    for n in range(lead):
        t = n / lead
        body = min(1.0, t * 1.6)
        at = (n - lead) % size
        puff = 1 + 5 * math.exp(-t * 5) * min(1.0, t * 12)
        out.append(tone[at] * body * body + breath * puff * air[at] * min(1.0, t * 10))
    out += [tone[n] + breath * air[n] for n in range(size)]
    return out, (lead, lead + size)


# ---- Percussion --------------------------------------------------------------------------------------

def struck(rate, seconds, modes, noise=0.0, noise_fall=60, seed=1, glide=0.0, glide_fall=40, bright=0.5):
    """Damped partials (frequency, level, fall per second) that can start higher, and a burst of noise."""
    rng = random.Random(seed)
    count = int(seconds * rate)
    out = [0.0] * count
    for freq, level, fall in modes:
        phase = 0.0
        for n in range(count):
            t = n / rate
            phase += freq * (1 + glide * math.exp(-t * glide_fall)) / rate
            out[n] += level * math.exp(-t * fall) * math.sin(2 * math.pi * phase) * min(1.0, n / 12)
    low = 0.0
    for n in range(count if noise else 0):
        white = rng.uniform(-1, 1)
        low += bright * (white - low)
        out[n] += noise * low * math.exp(-n / rate * noise_fall)
    return out


def shake(rate, seconds, seed, rise, fall, tone):
    """Seeds that hit the wall of a shaker: noise that swells and dies, without lows. tone: 0 dark to 1 thin."""
    rng = random.Random(seed)
    out, low, last = [], 0.0, 0.0
    for n in range(int(seconds * rate)):
        t = n / rate
        white = rng.uniform(-1, 1) * (1.0 if rng.random() < 0.45 else 0.25)
        low += 0.55 * (white - low)
        high = white - low if tone > 0.5 else low - last
        last = low
        out.append(high * (min(1.0, t / rise) ** 2) * math.exp(-max(0.0, t - rise) * fall))
    return out


# The slices of the kit. Slice 1 is note 36.
SHAKER, SHAKER_UP, RIM, SURDO, CONGA, TUMBA, SLAP, HEEL, TRI, TRI_OPEN, BRUSH, CLAVE = range(36, 48)


def latin_kit(rate, seconds):
    skin = lambda f, fall: ((f, 1.0, fall), (f * 1.52, 0.35, fall * 1.5), (f * 2.05, 0.22, fall * 2),
                            (f * 2.9, 0.1, fall * 3))
    bar = ((4120, 1.0, 1), (5630, 0.7, 1.4), (7310, 0.5, 1.8), (9840, 0.4, 2.4), (12600, 0.2, 3.2))
    return slices([
        level(0.36, shake(rate, seconds, 3, 0.030, 38, 1)),
        level(0.52, shake(rate, seconds, 4, 0.014, 26, 1)),
        level(0.72, struck(rate, seconds, ((1720, 0.8, 95), (815, 0.6, 70), (2890, 0.35, 140)), 0.5, 320, 5)),
        level(1.00, struck(rate, seconds, ((58, 1.0, 9), (116, 0.12, 18)), 0.25, 160, 6, glide=0.5, glide_fall=45,
                           bright=0.12)),
        level(0.74, struck(rate, seconds, skin(292, 13), 0.5, 130, 7, glide=0.05)),
        level(0.80, struck(rate, seconds, skin(218, 11), 0.45, 120, 8, glide=0.05)),
        level(0.68, struck(rate, seconds, skin(420, 34), 1.5, 62, 9, glide=0.03, bright=0.75)),
        level(0.34, struck(rate, seconds, skin(240, 48), 0.8, 110, 10, bright=0.3)),
        level(0.26, struck(rate, seconds, [(f, v, 42 * d) for f, v, d in bar], 0.3, 300, 11)),
        level(0.30, struck(rate, seconds, [(f, v, 7 * d) for f, v, d in bar], 0.3, 300, 12)),
        level(0.34, shake(rate, seconds, 13, 0.09, 16, 0)),
        level(0.60, struck(rate, seconds, ((2480, 1.0, 55), (4100, 0.2, 90)))),
    ], seconds, rate)


# ---- The song ----------------------------------------------------------------------------------------

CHORDS = (  # name, strings. Slice 1 is note 36. No roots: the bass has them.
    ("Gmaj9", ("f#3", "b3", "d4", "a4")), ("C#m7b5", ("g3", "b3", "e4", "g4")), ("F#7b9", ("e3", "a#3", "c#4", "g4")),
    ("Bm7", ("f#3", "a3", "d4", "f#4")), ("E13", ("d3", "g#3", "c#4", "f#4")), ("Am9", ("c3", "g3", "b3", "e4")),
    ("D13", ("c3", "f#3", "b3", "e4")), ("Cmaj9", ("e3", "b3", "d4", "g4")), ("Cm6", ("d#3", "a3", "c4", "g4")),
    ("Ab7#11", ("f#3", "c4", "d4", "a#4")), ("D9sus", ("g3", "c4", "e4", "a4")), ("Am9 high", ("g3", "c4", "e4", "b4")),
    ("G69 roll", ("g2", "d3", "b3", "e4", "a4", "d5")), ("harmonics", ("d4", "g4", "b4", "d5")))
CHORD = {name: 36 + i for i, (name, _) in enumerate(CHORDS)}
CHORD["Bbdim"] = CHORD["F#7b9"]  # the same four strings
CHUCK, KNOCK = 50, 51

# One chord per bar of 8 steps
HEAD = ("Gmaj9", "Gmaj9", "C#m7b5", "F#7b9", "Bm7", "E13", "Am9", "D13")
BRIDGE = ("Cmaj9", "Cm6", "Bm7", "Bbdim", "Am9 high", "Ab7#11", "Gmaj9", "D9sus")
VAMP = ("Gmaj9", "Gmaj9", "Cm6", "Cm6", "Gmaj9", "Gmaj9", "Cm6", "D13")
ENDING = ("Gmaj9", "Gmaj9", "Cm6", "Cm6", "Gmaj9", "Cm6", "G69 roll", None)

ROOTS = {"Gmaj9": ("g1", "d2"), "Am9 high": ("a1", "e2"), "C#m7b5": ("c#2", "g1"), "F#7b9": ("f#1", "c#2"),
         "Bm7": ("b1", "f#1"), "E13": ("e1", "b1"), "Am9": ("a1", "e2"), "D13": ("d2", "a1"), "Cmaj9": ("c2", "g1"),
         "Cm6": ("c2", "g1"), "Bbdim": ("a#1", "e2"), "Ab7#11": ("g#1", "d#2"), "D9sus": ("d2", "a1")}


def guitar_file():
    rate, seconds = 22050, 1.02
    sounds = []
    for i, (name, notes) in enumerate(CHORDS):
        rolled = name.endswith("roll")
        chord = nylon_chord(notes, seconds, rate, 40 + i, 0.055 if rolled else 0.004,
                            0.36 if name == "harmonics" else 0.55)
        sounds.append(level(1, chord))
    chuck = nylon_chord(("e3", "a3", "d4", "g4"), 0.12, rate, 77, 0.003, 0.7)
    sounds.append(level(0.4, [v * math.exp(-n / rate * 55) for n, v in enumerate(chuck)]))
    sounds.append([0.6 * v for v in struck(rate, 0.3, ((196, 1.0, 26), (102, 0.8, 18), (410, 0.3, 50)), 0.6, 150, 78)])
    return slices(sounds, seconds, rate)


def bass_font():
    rate = 16000
    zones, edges = [], ((0, 30, "e1"), (31, 35, "g#1"), (36, 40, "c#2"), (41, 127, "g2"))
    for i, (low, high, root) in enumerate(edges):
        zones.append((low, high, note(root), upright(root, 1.45, rate, 60 + i), rate, None,
                      {ATTACK: cents(0.002), RELEASE: cents(0.09)}))
    return font([("Veranda Bass", zones)])


def flute_font():
    rate = 24000
    zones, edges = [], ((0, 73, "b4"), (74, 79, "e5"), (80, 127, "a5"))
    for i, (low, high, root) in enumerate(edges):
        samples, loop = flute(root, rate, 80 + i)
        zones.append((low, high, note(root), samples, rate, loop,
                      {ATTACK: cents(0.025), RELEASE: cents(0.14), VIB_DELAY: cents(0.32), VIB_RATE: cents(5.1 / 8.176),
                       VIB_PITCH: 22}))
    return font([("Veranda Flute", zones)])


def comping(chords, seed, busy=False):
    """The clave as the fingers play it. The last hit of two bars is early and has the next chord already."""
    feel, steps = human(seed, 6), {}
    for bar in range(0, 8, 2):
        one, two = chords[bar], chords[bar + 1]
        after = chords[(bar + 2) % 8]
        at = bar * 8
        hits = [(1, one, 92), (4, one, 78), (7, one if busy else two if one == two else one, 74), (9, two, 88),
                (12, two, 80), (15, two, 70)]
        if busy:
            hits = [(1, one, 94), (3, one, 62), (4, one, 82), (7, one, 78), (8, two, 90), (11, two, 80),
                    (14, two, 82), (16, after, 74)]
        for step, chord, vel in hits:
            if chord:
                steps[at + step] = (CHORD[chord], feel(vel), "gate=2")
    return steps


def bossa_bass(chords, seed):
    """Root, fifth on the and of two, fifth on three, and a step towards the next chord."""
    feel, steps = human(seed, 4), {}
    for bar, chord in enumerate(chords):
        root, fifth = ROOTS[chord]
        after = note(ROOTS[chords[(bar + 1) % len(chords)]][0])
        at = bar * 8
        steps[at + 1] = (root, feel(108), "gate=2.75")
        steps[at + 4] = (fifth, feel(84), "gate=0.8")
        steps[at + 5] = (fifth, feel(100), "gate=2.5")
        here = note(root)
        lead = here if after == here else after - 1 if after > here else after + 1
        steps[at + 8] = (lead, feel(80), "gate=0.85")
    return steps


def line(notes, seed=1, spread=4, **more):
    """notes: {step: (pitch, length in steps, velocity, more fields...)}"""
    feel = human(seed, spread)
    return {step: (pitch, feel(vel), f"gate={length}", *extra) for step, (pitch, length, vel, *extra) in notes.items()}


def song():
    s = Demo("Veranda Season", 70, 0.08, "g", "major", chord="7th", follow="1,2,3,7,8", quantize="1/2",
             repeat=("1/16", 0.5, 0.7))
    s.fx(clouds_mode="loop", clouds_position=0.11, clouds_size=0.45, clouds_density=0.55, clouds_texture=0.46,
         clouds_pitch=0, clouds_feedback=0.32, clouds_reverb=0.56, clouds_level=0.74)
    s.fx(delay_time="1/8d", delay_feedback=0.3, delay_tone=0.4, delay_width=0.85, delay_level=0.62, delay_toclouds=0.25)
    s.fx(pump_source=5, pump_release=0.35)
    s.macro(1, 0, fxsend="1:0.45", cutoff="2:-0.35", sendb="8:0.4")   # the band moves to the far end of the garden
    s.macro(2, 0, level="4:-0.6", decay="6:-0.7")                      # quieter hands

    # ---- 1: the flute has the tune. Four notes down, then the same one step higher, and back again.
    s.track(1, "soundfont", dict(level=0.72, pan=0.54, sendb=0.14, trim=-1),
            dict(bank=0, preset=0, detune=0.5, stereo=1, cutoff=0.86, reso=0, decay=1,
                 fxsend=0.3), "veranda flute.sf2", flute_font())
    first = {1: ("f#5", 2.9, 104), 4: ("e5", 1.9, 88), 6: ("d5", 1.9, 92), 8: ("b4", 5.5, 100), 15: ("d5", 1, 76),
             16: ("f#5", 1, 84),
             17: ("g5", 2.9, 108), 20: ("f#5", 1.9, 90), 22: ("e5", 1.9, 92), 24: ("c#5", 5.5, 102), 31: ("c#5", 1,
                     76), 32: ("e5", 1, 82)}
    s.pattern(1, 1, line({**first, 33: ("f#5", 2.9, 104), 36: ("e5", 1.9, 88), 38: ("d5", 1.9, 92),
                          40: ("b4", 5.5, 100),
                          47: ("b4", 1, 74), 48: ("c#5", 1, 80), 49: ("e5", 2.9, 102), 52: ("d5", 1.9, 88), 54: ("c5",
                                  1.9, 90),
                          56: ("a4", 1.8, 88), 58: ("b4", 4.5, 98), 63: ("d5", 1, 74, "cond=1:2"), 64: ("e5", 1, 80,
                                  "cond=1:2")}, 1), length=64)
    s.pattern(1, 2, line({3: ("e5", 1, 84), 4: ("g5", 1, 92), 5: ("b5", 3.8, 108), 9: ("a5", 2.9, 102),
                          12: ("g5", 1.9, 90),
                          14: ("d#5", 3.4, 98), 19: ("d5", 1, 82), 20: ("f#5", 1, 90), 21: ("a5", 3.8,
                                  106), 25: ("g5", 2.9, 100),
                          28: ("e5", 1.9, 88), 30: ("c#5", 3.4, 96), 35: ("c5", 1, 80), 36: ("e5", 1, 86), 37: ("g5",
                                  1.9, 94),
                          39: ("b5", 1.9, 106), 41: ("a#5", 2.9, 108), 44: ("g#5", 1.9, 96), 46: ("f#5", 2.6, 94),
                          49: ("a5", 2.9, 108), 52: ("f#5", 1.9, 92), 54: ("d5", 1.9, 88), 56: ("b4", 3.6, 94),
                          61: ("c5", 1, 74), 62: ("d5", 1, 80), 63: ("e5", 1.6, 88)}, 2), length=64)
    s.pattern(1, 3, line({**first, 12: ("a4", 0.9, 70), 13: ("b4", 1.6, 82), 33: ("f#5", 1.9, 104),
                          35: ("g5", 0.9, 90), 36: ("f#5", 1.9, 98),
                          38: ("d5", 1.9, 90), 40: ("g#5", 4.5, 106), 46: ("b5", 1, 92), 47: ("a5", 1,
                                  88), 48: ("g#5", 1, 84),
                          49: ("g5", 2.9, 104), 52: ("e5", 1.9, 92), 54: ("c5", 1.9, 88), 56: ("e5", 1.8,
                                  92), 58: ("f#5", 5.5, 104)}, 3), length=64)
    s.pattern(1, 4, line({1: ("f#5", 2.9, 96), 4: ("e5", 1.9, 82), 6: ("d5", 1.9, 84), 8: ("b4", 6.5, 92),
                          17: ("g5", 2.9, 96), 20: ("f5", 1.9, 82), 22: ("d#5", 1.9, 84), 24: ("c5", 6.5, 90),
                          33: ("f#5", 2.9, 90), 36: ("e5", 1.9, 78), 38: ("d5", 1.9, 80), 40: ("d#5", 3.9,
                                  88), 44: ("d5", 1.9, 78),
                          46: ("c5", 1.9, 74), 48: ("b4", 13, 84)}, 4), length=64)

    # ---- 2: nylon guitar. DECAY is locked where the hand stops the strings.
    s.track(2, "sampler", dict(level=0.8, pan=0.3, sendb=0, trim=4), dict(start=0, end=1, slices=16, pitch=0,
            cutoff=0.9, reso=0, decay=0.62, fxsend=0.2),
            "veranda guitar.wav", guitar_file())
    s.pattern(2, 1, comping(HEAD, 21), length=64)
    bridge = comping(BRIDGE, 22, busy=True)
    s.pattern(2, 2, bridge, length=64)
    vamp = comping(VAMP, 23)
    for step in (6, 22, 38, 54):
        vamp[step] = (CHUCK, 70, "lock.decay=0.06")
    vamp[63] = (KNOCK, 84, "cond=2:2")
    s.pattern(2, 3, vamp, length=64)
    last = {k: v for k, v in comping(ENDING[:6] + ("Gmaj9", "Gmaj9"), 24).items() if k < 48}
    last[49] = (CHORD["G69 roll"], 96, "gate=8", "lock.decay=1")
    last[57] = (CHORD["harmonics"], 58, "gate=8", "lock.decay=1", "lock.fxsend=0.6")
    s.pattern(2, 4, last, length=64)

    # ---- 3: upright bass
    s.track(3, "soundfont", dict(level=0.86, pan=0.5, sendb=0), dict(bank=0, preset=0, detune=0.5, stereo=0,
            cutoff=0.62, reso=0, decay=1, fxsend=0.03),
            "veranda bass.sf2", bass_font())
    s.pattern(3, 1, bossa_bass(HEAD, 31), length=64)
    s.pattern(3, 2, bossa_bass(BRIDGE, 32), length=64)
    s.pattern(3, 3, bossa_bass(VAMP, 33), length=64)
    tail = {k: v for k, v in bossa_bass(ENDING[:6] + ("Gmaj9", "Gmaj9"), 34).items() if k < 49}
    tail[49] = ("g1", 104, "gate=14")
    s.pattern(3, 4, tail, length=64)

    # ---- 4: shaker, all the way to the right as on the records of that time
    kit = latin_kit(32000, 0.36)
    knobs = dict(start=0, end=1, slices=12, pitch=0, cutoff=1, reso=0, decay=1, fxsend=0.04)
    s.track(4, "sampler", dict(level=0.78, pan=1, sendb=0, trim=9), knobs, "veranda hands.wav", kit)
    feel = human(4, 6)
    s.pattern(4, 1, {n: (SHAKER_UP if n % 4 == 1 else SHAKER,
                         feel(92 if n % 4 == 1 else 78 if n % 2 else 64)) for n in range(1, 9)}, length=8)
    drive = {n: (SHAKER_UP if n in (1, 4, 7, 11, 14) else SHAKER, feel(96 if n in (1, 4, 7, 11,
            14) else 70)) for n in range(1, 17)}
    drive[8] = (SHAKER, 74, "ratchet=2")
    drive[16] = (SHAKER, 78, "ratchet=2", "cond=2:2")
    s.pattern(4, 2, drive)
    s.pattern(4, 3, {1: (BRUSH, 84), 3: (BRUSH, 54), 4: (SHAKER, 58), 5: (BRUSH, 74), 7: (BRUSH, 54, "prob=70"),
                     8: (SHAKER, 60)}, length=8)
    s.pattern(4, 4, {**{n: (SHAKER, feel(66)) for n in range(1, 48)}, 49: (SHAKER_UP, 90)}, length=64)

    # ---- 5: rim click on the clave, and a soft surdo between
    s.track(5, "sampler", dict(level=0.7, pan=0.5, sendb=0.05), {**knobs, "fxsend": 0.12}, "veranda hands.wav", kit)
    clave = {n: (RIM, 88 if n in (1, 11) else 78) for n in (1, 4, 7, 11, 14)}
    s.pattern(5, 1, clave)
    s.pattern(5, 2, {**clave, 5: (SURDO, 92), 8: (SURDO, 58), 9: (SURDO, 76), 13: (SURDO, 94), 16: (SURDO, 60)})
    s.pattern(5, 3, {1: (SURDO, 84), 5: (SURDO, 96), 8: (SURDO, 60), 9: (SURDO, 80), 13: (SURDO, 96),
                     15: (RIM, 62, "prob=60"), 16: (SURDO, 60)})
    s.pattern(5, 4, {**{b + n: (RIM, v) for b in (0, 16, 32) for n, (_, v) in clave.items()}, 49: (SURDO, 92)},
              length=64)

    # ---- 6: congas, and in the bridge a triangle in twelve against the sixteen of the others
    s.track(6, "sampler", dict(level=0.8, pan=0.14, sendb=0, trim=3), {**knobs, "fxsend": 0.1}, "veranda hands.wav",
            kit)
    s.pattern(6, 1, {1: (HEEL, 78), 2: (HEEL, 60), 3: (SLAP, 80), 4: (HEEL, 62), 5: (HEEL, 76), 6: (HEEL, 58),
                     7: (CONGA, 92), 8: (CONGA, 88)}, length=8)
    s.pattern(6, 2, {1: (TRI, 84), 2: (TRI, 60), 3: (TRI_OPEN, 92), 4: (TRI, 66), 5: (TRI, 80), 6: (TRI, 58),
                     7: (TRI_OPEN, 88),
                     8: (TRI, 62), 9: (TRI, 78), 10: (TRI_OPEN, 84), 11: (TRI, 58), 12: (TRI, 64,
                             "ratchet=2")}, length=12)
    s.pattern(6, 3, {1: (HEEL, 78), 2: (HEEL, 60), 3: (SLAP, 82), 4: (HEEL, 62), 5: (HEEL, 76), 6: (TUMBA, 84),
                     7: (CONGA, 94), 8: (CONGA, 88),
                     9: (HEEL, 78), 10: (HEEL, 60), 11: (SLAP, 86), 12: (TUMBA, 90), 13: (HEEL, 74), 14: (TUMBA,
                             82), 15: (CONGA, 96),
                     16: (CONGA, 86, "ratchet=2", "cond=2:2")})
    s.pattern(6, 4, {3: (TRI_OPEN, 70), 7: (TRI, 60), 10: (TRI_OPEN, 64, "prob=70")}, length=20)

    # ---- 7: strings hold one long note, a line that falls by half steps under the whole tune
    s.track(7, "plaits", dict(level=0.56, pan=0.62, sendb=0.1, pump=0.12, trim=-3),
            dict(model="wavetable", harmonics=0.143, timbre=0.4, morph=0.857, cutoff=0.66, reso=0.05, decay=1,
                 fxsend=0.42))
    held = lambda notes, vel: {1 + 8 * bar: (p, vel, f"gate={8 * size}") for bar, p, size in notes}
    s.pattern(7, 1, held(((0, "b3", 3), (3, "a#3", 1), (4, "a3", 1), (5, "g#3", 1), (6, "g3", 1), (7, "f#3", 1)), 74),
              length=64)
    s.pattern(7, 2, held([(i, p, 1) for i, p in enumerate(("e4", "d#4", "d4", "c#4", "c4", "c4", "b3", "c4"))], 80),
              length=64)
    s.pattern(7, 3, held(((0, "b4", 3), (3, "a#4", 1), (4, "a4", 1), (5, "g#4", 1), (6, "g4", 1), (7, "f#4", 1)), 72),
              length=64)
    s.pattern(7, 4, held(((0, "d4", 2), (2, "d#4", 2), (4, "d4", 1), (5, "d#4", 1), (6, "d4", 2)), 74), length=64)

    # ---- 8: vibraphone. It answers where the flute breathes, and has a chorus of its own.
    s.track(8, "plaits", dict(level=0.8, pan=0.74, sendb=0.26, trim=2),
            dict(model="modal", harmonics=0.3, timbre=0.03, morph=0.5, cutoff=0.78, reso=0, decay=0.6, fxsend=0.24))
    s.pattern(8, 1, line({10: ("d5", 1, 70), 11: ("f#5", 1, 78), 12: ("a5", 2, 88), 26: ("e5", 1, 70),
                          27: ("g5", 1, 78), 28: ("a#5", 2, 88),
                          42: ("d5", 1, 70), 43: ("f#5", 1, 76), 44: ("g#5", 2, 86), 60: ("e5", 1, 70,
                                  "prob=80"), 61: ("f#5", 1, 78), 62: ("a5", 2, 84)}, 81), length=64)
    s.pattern(8, 2, line({1: ("d5", 2, 72), 7: ("g5", 1, 70), 10: ("d5", 2, 74), 16: ("g5", 1, 66),
                          17: ("f#5", 2, 74), 23: ("d5", 1, 68),
                          27: ("a#4", 1, 72), 33: ("e5", 2, 74), 34: ("b4", 1, 66), 42: ("c5", 1, 70), 43: ("d5", 1,
                                  74), 48: ("d5", 1, 72),
                          51: ("a4", 1, 66), 53: ("b4", 1, 70), 57: ("g4", 1, 66), 58: ("c5", 1, 70), 59: ("e5", 1,
                                  74), 60: ("a5", 2, 82)}, 82), length=64)
    s.pattern(8, 3, line({1: ("f#5", 1, 96), 2: ("d5", 1, 78), 3: ("b4", 1, 80), 4: ("a4", 1, 74), 5: ("b4", 1, 78),
                          6: ("d5", 1, 82), 7: ("f#5", 1, 88), 8: ("a5", 3, 104),
                          12: ("f#5", 1, 84), 13: ("e5", 1, 78), 14: ("d5", 1, 78), 15: ("b4", 1, 74), 16: ("d5", 1,
                                  78),
                          17: ("e5", 1, 92), 18: ("g5", 1, 84), 19: ("b5", 2, 100), 21: ("g5", 1, 82), 22: ("e5", 1,
                                  78), 23: ("c#5", 1, 78), 24: ("a#4", 3, 96),
                          28: ("c#5", 1, 78), 29: ("e5", 1, 84), 30: ("g5", 1, 92, "ratchet=2"), 31: ("f#5", 1,
                                  84), 32: ("e5", 1, 78),
                          33: ("d5", 2, 98), 36: ("f#5", 1, 84), 37: ("a5", 2, 96), 39: ("f#5", 1, 80), 40: ("g#5", 3,
                                  104), 43: ("b5", 1, 90), 44: ("a5", 1, 84),
                          45: ("g#5", 1, 82), 46: ("f#5", 1, 80), 47: ("e5", 1, 78), 48: ("d5", 1, 78),
                          49: ("c5", 1, 88), 50: ("e5", 1, 82), 51: ("g5", 1, 88), 52: ("b5", 3, 104), 55: ("a5", 1,
                                  82), 56: ("f#5", 2, 94), 58: ("e5", 1, 78),
                          59: ("d5", 1, 76), 60: ("b4", 3, 88), 64: ("c#5", 1, 72)}, 83), length=64)
    s.pattern(8, 4, line({7: ("a5", 2, 66), 11: ("f#5", 1, 62), 12: ("d5", 2, 70), 23: ("g5", 2, 66),
                          27: ("d#5", 1, 62), 28: ("d5", 2, 70),
                          39: ("a5", 2, 66), 43: ("d#5", 1, 62), 44: ("g5", 2, 68), 55: ("b5", 2, 64), 57: ("d6", 3,
                                  58, "prob=75")}, 84), length=64)

    #        flute guitar bass shaker rim conga strings vibes
    s.scene(4, (1, 3, 3, 3, 1, 4, 4, 4), muted="1,5,7")
    s.scene(4, (1, 1, 1, 1, 1, 1, 1, 1), muted="6,7,8")
    s.scene(4, (3, 1, 1, 1, 2, 1, 1, 1))
    s.scene(4, (2, 2, 2, 2, 2, 2, 2, 2), muted="5")
    s.scene(4, (1, 1, 1, 2, 2, 3, 1, 3), muted="1,7")
    s.scene(4, (2, 2, 2, 2, 3, 2, 2, 2))
    s.scene(4, (3, 1, 1, 2, 2, 3, 3, 1))
    s.scene(4, (4, 4, 4, 4, 4, 4, 4, 4))
    return s
