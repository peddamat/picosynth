"""Glitter Tax: filter disco at 123, F# minor.

The disco loop is computed here: electric piano, guitar chops, strings and horns, four bars, one slice per beat. So the
sequencer can play it straight, chop it, or make another chord progression out of it, and the step locks sweep its
filter. The kick is on track 2, and everything else ducks under it.
"""
import math, random, struct

from make_demos import KICK, Song, chunk, note

BPM, SWING = 123, 0.16
FULL = "gate=1"


# ---- Helpers, also for the other songs that start with a_ ------------------------------------------

def wave_file(samples, rate, peak=0.85):
    """A mono WAV file at any rate. Half the rate is half the RAM, and enough for sounds without much treble."""
    top = max(abs(s) for s in samples)
    data = struct.pack(f"<{len(samples)}h", *(int(round(s / top * peak * 32767)) for s in samples))
    return struct.pack("<4sI4s4sIHHIIHH4sI", b"RIFF", 36 + len(data), b"WAVE", b"fmt ", 16, 1, 1, rate, rate * 2, 2,
                       16,
                       b"data", len(data)) + data


def stereo_font(presets):
    """A SoundFont whose presets are stereo: (name, left, right, attack, decay, sustain in dB below full, release).

    left and right are lists of (cycles in the loop, level). The loop has 160 periods of the note, so 160 is the
    fundamental and 161 is 11 cents above it. Both sides are looped samples, panned hard, for the STEREO knob.
    """
    period, periods = 100, 160
    loop = period * periods
    smpl = shdr = phdr = pbag = pgen = inst = ibag = igen = b""
    time = lambda seconds: int(round(1200 * math.log2(seconds)))
    sine = [math.sin(2 * math.pi * n / loop) for n in range(loop)]
    zones = gens = 0
    for i, (name, left, right, attack, decay, sustain, release) in enumerate(presets):
        label = name.encode().ljust(20, b"\0")
        phdr += label + struct.pack("<HHHIII", i, 0, i, 0, 0, 0)
        pbag += struct.pack("<HH", i, 0)
        pgen += struct.pack("<HH", 41, i)
        inst += label + struct.pack("<H", zones)
        for side, partials in ((-500, left), (500, right)):
            wave = [0.0] * loop
            for k, (cycles, level) in enumerate(partials):
                at = int(loop * (0.37 * k * k % 1.0))  # phases spread out, for a lower peak
                for n in range(loop):
                    wave[n] += level * sine[at]
                    at += cycles
                    if at >= loop:
                        at -= loop
            top = max(abs(w) for w in wave)
            ints = [int(round(w / top * 24000)) for w in wave]
            start = len(smpl) // 2
            body = ints + ints[:16]  # the interpolation reads past the end of the loop
            smpl += struct.pack(f"<{len(body)}h", *body) + b"\0" * 92
            shdr += label + struct.pack("<5IBbHH", start, start + len(body), start + 8, start + loop + 8,
                                        round(261.6256 * period), 60, 0, 0, 1)
            ibag += struct.pack("<HH", gens, 0)
            for gen, value in ((17, side), (34, time(attack)), (36, time(decay)), (37, sustain * 10),
                               (38, time(release)),
                               (54, 1), (53, zones)):
                igen += struct.pack("<Hh", gen, value)
                gens += 1
            zones += 1
    n = len(presets)
    phdr += b"EOP".ljust(20, b"\0") + struct.pack("<HHHIII", 0, 0, n, 0, 0, 0)
    pbag += struct.pack("<HH", n, 0)
    inst += b"EOI".ljust(20, b"\0") + struct.pack("<H", zones)
    ibag += struct.pack("<HH", gens, 0)
    shdr += b"EOS".ljust(46, b"\0")
    tables = b"".join(chunk(name, body) for name, body in (
        (b"phdr", phdr), (b"pbag", pbag), (b"pmod", bytes(10)), (b"pgen", pgen + bytes(4)), (b"inst", inst),
            (b"ibag", ibag),
        (b"imod", bytes(10)), (b"igen", igen + bytes(4)), (b"shdr", shdr)))
    info = chunk(b"ifil", struct.pack("<HH", 2, 1)) + chunk(b"INAM", b"picosynth demo\0\0")
    return chunk(b"RIFF", b"sfbk" + chunk(b"LIST", b"INFO" + info) + chunk(b"LIST", b"sdta" + chunk(b"smpl", smpl)) +
                 chunk(b"LIST", b"pdta" + tables))


def saws(voices, harmonics, dull):
    """Partials of detuned saws for stereo_font. voices: (steps of 11 cents, level). dull: harmonics where it falls off."""
    return [(k * 160 + k * d, level / k * math.exp(-k / dull)) for k in range(1, harmonics + 1) for d,
            level in voices]


def turn(pitch, *locks):
    """A step without a note that only moves knobs, as AUTO records them. The note is for whoever switches it on."""
    return (pitch, 100, "active=off", *(f"lock.{lock}" for lock in locks))


def bars(*each):
    """One pattern from dictionaries that each count their steps from 1. Bars have 16 steps."""
    return {16 * b + s: step for b, bar in enumerate(each) for s, step in bar.items()}


def table(partials, size=2048):
    """One period, from (harmonic, level)."""
    return [sum(level * math.sin(2 * math.pi * k * n / size + 0.4 * k * k) for k, level in partials)
            for n in range(size)]


class Tape:
    """Sounds are added at any time. What rings past the end comes in again at the start, so that it loops."""

    def __init__(self, seconds, rate):
        self.rate, self.out = rate, [0.0] * int(round(seconds * rate))

    def tone(self, at, seconds, hz, wave, level, attack, fall, release=0.01):
        """fall: the envelope is exp(-fall * t)."""
        out, count, size = self.out, len(self.out), len(wave)
        start, frames = int(at * self.rate), int(seconds * self.rate)
        up, down = max(1, int(attack * self.rate)), max(1, int(release * self.rate))
        keep, env, phase, step = math.exp(-fall / self.rate), level, 0.0, hz * size / self.rate
        for n in range(frames):
            gain = env * min(1.0, n / up, (frames - n) / down)
            out[(start + n) % count] += gain * wave[int(phase)]
            phase += step
            if phase >= size:
                phase -= size
            env *= keep

    def noise(self, at, seconds, level, fall, low, high, seed, attack=0.0005):
        """White noise between two frequencies."""
        out, count, rand = self.out, len(self.out), random.Random(seed)
        start, frames, up = int(at * self.rate), int(seconds * self.rate), max(1, int(attack * self.rate))
        a, b = (1 - math.exp(-2 * math.pi * hz / self.rate) for hz in (high, low))
        keep, env, x, y, z = math.exp(-fall / self.rate), level, 0.0, 0.0, 0.0
        for n in range(frames):
            x += a * (rand.random() * 2 - 1 - x)
            y += a * (x - y)
            z += b * (y - z)
            out[(start + n) % count] += env * (y - z) * min(1.0, n / up, (frames - n) / 64)
            env *= keep


def hertz(pitch):
    return 440 * 2 ** ((note(pitch) - 69) / 12)


# ---- The loop --------------------------------------------------------------------------------------

def disco_loop():
    rate, step = 32000, 60 / BPM / 4
    tape = Tape(64 * step, rate)
    when = lambda s: (s - 1 + (SWING / 2 if s % 2 == 0
                               else 0)) * step  # steps from 1, late like those of the sequencer

    #          from  steps  middle voices                high strings
    chords = ((1, 16, ("f#3", "a3", "c#4", "e4"), ("c#5", "e5")),   # Dmaj9
              (17, 8, ("e3", "g#3", "b3", "c#4"), ("b4", "e5")),    # C#m7
              (25, 8, ("e3", "g#3", "a3", "c#4"), ("a4", "c#5")),   # F#m9
              (33, 16, ("f#3", "a3", "c#4", "d4"), ("a4", "d5")),   # Bm9
              (49, 8, ("f#3", "a3", "b3", "d4"), ("a4", "d5")),     # E9sus4
              (57, 8, ("f#3", "g#3", "b3", "d4"), ("g#4", "d5")))   # E9
    soft = table(((1, 1.0), (2, 0.25), (3, 0.06)))
    tine = table(((1, 0.3), (2, 0.5), (3, 0.4), (4, 0.45), (5, 0.3), (6, 0.25), (7, 0.2), (9, 0.12), (11, 0.08)))
    plucked = table([(k, abs(math.sin(k * math.pi * 0.21)) / k ** 0.75) for k in range(1, 19)])
    bowed = table([(k, math.exp(-k / 7) / k) for k in range(1, 25)])
    brass = table([(k, math.exp(-k / 8) / k ** 0.6) for k in range(1, 21)])

    piano = {1: 1.0, 4: 0.75, 7: 0.9, 11: 0.8, 14: 0.7}
    guitar = {1: 0.6, 3: 0.35, 4: 1.0, 7: 0.9, 9: 0.5, 11: 0.4, 12: 1.0, 15: 0.9, 16: 0.4}
    scratch = {2: 0.5, 5: 0.7, 6: 0.4, 8: 0.6, 10: 0.5, 13: 0.7, 14: 0.4}
    for first, length, middle, high in chords:
        for s in range(first, first + length):
            inside = (s - 1) % 16 + 1
            if inside in piano or s == first:
                loud = piano.get(inside, 0.9)
                for i, n in enumerate(middle):
                    tape.tone(when(s), 0.42, hertz(n), soft, 0.20 * loud, 0.003, 6)
                    tape.tone(when(s), 0.2, hertz(n), tine, 0.085 * loud, 0.002, 22)
            if inside in guitar:
                for i, n in enumerate(middle[1:]):
                    tape.tone(when(s) + 0.006 * i, 0.11, 2 * hertz(n), plucked, 0.07 * guitar[inside], 0.001, 26)
            if inside in scratch:
                tape.noise(when(s), 0.03, 0.55 * scratch[inside], 130, 1500, 3800, s)
        for n in high:
            for cents, level in ((-9, 0.030), (0, 0.034), (8, 0.030)):
                tape.tone(when(first), length * step + 0.12, hertz(n) * 2 ** (cents / 1200), bowed, level, 0.09, 0,
                          0.12)
    for s, length, chord in ((31, 1.6, ("a4", "c#5", "e5")), (59, 0.9, ("g#4", "b4", "e5")),
                             (62, 1.8, ("g#4", "b4", "e5"))):
        for n in chord:
            for cents in (-7, 6):
                tape.tone(when(s), length * step, hertz(n) * 2 ** (cents / 1200), brass, 0.045, 0.012, 3, 0.03)
    for beat in range(16):
        tape.noise(when(4 * beat + 3), 0.05, 0.30, 70, 6000, 14000, 100 + beat)
        if beat % 2:
            for d in (0.0, 0.010, 0.021):
                tape.noise(when(4 * beat + 1) + d, 0.09, 0.35, 45 if d > 0.02 else 200, 700, 2600, 200 + beat)
    low, shine = 0.0, []
    for v in tape.out:  # a little more treble, and then the soft edge of a tape
        low += 0.38 * (v - low)
        shine.append(math.tanh(1.6 * (v + 0.9 * (v - low))))
    return wave_file(shine, rate)


def percussion():
    """Eight sounds of a quarter second each: clap, tambourine, shaker, two congas, bell, snap and a shout."""
    rate, part = 32000, 0.25
    tape = Tape(8 * part, rate)
    sine = table(((1, 1.0),))
    for d in (0.0, 0.011, 0.022):
        tape.noise(d, 0.2 if d > 0.02 else 0.012, 2.6, 24 if d > 0.02 else 150, 800, 2800, 7)
    tape.tone(0, 0.12, 190, sine, 0.25, 0.001, 38)
    for i, hz in enumerate((5230, 6120, 7410, 8890, 9730)):
        tape.tone(part, 0.2, hz, sine, 0.07, 0.001, 24 + 4 * i)
    tape.noise(part, 0.16, 0.9, 30, 5000, 13000, 8)
    tape.noise(2 * part, 0.11, 0.9, 42, 4500, 12000, 9, attack=0.012)
    for i, (hz, level) in enumerate(((172, 0.8), (246, 0.7))):
        tape.tone((3 + i) * part, 0.22, hz, table(((1, 1.0), (2, 0.18), (3, 0.1))), level, 0.001, 19 + 7 * i)
        tape.noise((3 + i) * part, 0.02, 0.8, 260, 900, 3500, 10 + i)
    square = table([(k, 1 / k) for k in range(1, 12, 2)])
    tape.tone(5 * part, 0.23, 587, square, 0.22, 0.001, 17)
    tape.tone(5 * part, 0.23, 845, square, 0.22, 0.001, 17)
    tape.noise(6 * part, 0.09, 2.4, 60, 1700, 3400, 12)
    for hz in (311, 370, 466):  # "hey": a buzz with the formants of an open e, and breath before it
        voice = table([(k, sum(a * math.exp(-((k * hz - f) / w) ** 2) for f, a,
                               w in ((620, 1.0, 190), (1850, 0.5, 260), (2600, 0.28, 300))) + 0.02)
                       for k in range(1, 16)])
        tape.tone(7 * part + 0.02, 0.2, hz, voice, 0.42, 0.02, 9, 0.06)
    tape.noise(7 * part, 0.06, 0.8, 50, 1200, 4000, 13, attack=0.01)
    return wave_file([math.tanh(v) for v in tape.out], rate)


CLAP, TAMB, SHAKE, LOW, HIGH, BELL, SNAP, HEY = range(36, 44)


# ---- The song --------------------------------------------------------------------------------------

def song():
    s = Song("Glitter Tax", BPM, SWING, "f#", "minor")
    # What FREEZE catches while the song plays is a loop as long as a beat. In a file it has to be off: a project that opens
    # frozen holds silence.
    s.fx(clouds_mode="loop", clouds_position=0.02, clouds_size=0.779, clouds_density=0.2, clouds_texture=0.5,
         clouds_pitch=0,
         clouds_feedback=0.1, clouds_reverb=0.3, clouds_level=0.9, clouds_freeze="off")
    s.fx(delay_time="1/8d", delay_feedback=0.42, delay_tone=0.36, delay_width=0.9, delay_level=0.6)
    s.fx(pump_source=2, pump_release=0.5)

    s.track(1, "sampler", dict(level=0.65, pump=0.55),
            dict(start=0, end=1, slices=16, pitch=0, cutoff=0.86, reso=0.22, decay=1, fxsend=0.5), "disco loop.wav",
            disco_loop())
    # A slice on every beat. The steps between them have no note and only move the filter.
    sweep = lambda n, low, high: round(low + (high - low) * n / 63, 3)
    closed = {}
    for n in range(64):
        cutoff = f"cutoff={sweep(n, 0.30, 0.62) + (0.05 if n % 8 == 4 else 0):.3f}"
        closed[n + 1] = (36 + n // 4, 104, "lock." + cutoff, "lock.reso=0.45") if n % 4 == 0 else turn(36 + n // 4,
            cutoff)
    closed[61] = (*closed[61],
                  "cond=1:2")  # so the last beat before both drops is empty, but not in the intro and the end
    s.pattern(1, 1, closed, length=64)
    straight = {4 * n + 1: (36 + n, 108) for n in range(16)}
    s.pattern(1, 2, straight, length=64)
    short, cut = "lock.decay=0.07", {}
    for n in range(16):  # the beats of the loop, some of them cut into repeats
        cut[4 * n + 1] = (36 + n, 108)
    for n in (2, 6, 10):
        cut[4 * n + 1] = (36 + n, 108, short)
        cut[4 * n + 3] = (36 + n, 98, short)
        cut[4 * n + 4] = (36 + n, 92, short, "lock.cutoff=0.7")
    cut[29] = (36 + 7, 108, short, "ratchet=2")
    cut[31] = (36 + 7, 100, short, "ratchet=2")
    cut[57] = (36 + 14, 108, short, "ratchet=3", "lock.cutoff=0.80")
    cut[59] = (36 + 14, 106, short, "ratchet=3", "lock.cutoff=0.68")
    cut[61] = (36 + 15, 108)
    s.pattern(1, 3, cut, length=64)
    other = (8, 9, 10, 11, 0, 1, 2, 3, 6, 7, 4, 5, 12, 13, 14, 15)  # Bm9, Dmaj9, F#m9, C#m7, E9
    s.pattern(1, 4, {4 * n + 1: (36 + b, 108) for n, b in enumerate(other)}, length=64)

    s.track(2, "drum", dict(level=0.86), dict(tune=0.52, length=0.34, punch=0.72, noise=0.3, cutoff=0.9, reso=0.05,
                                              decay=0.5, fxsend=0))
    four = {n: (KICK, 120) for n in (1, 5, 9, 13)}
    s.pattern(2, 1, four)
    s.pattern(2, 2, {**four, 16: (KICK, 74, "cond=4:4")})
    s.pattern(2, 3, bars(four, four, four, {1: (KICK, 120), 5: (KICK, 120), 9: (KICK, 120), 12: (KICK, 96),
                                            15: (KICK, 104, "ratchet=2")}), length=64)
    s.pattern(2, 4, {1: (KICK, 120)}, length=64)

    s.track(3, "plaits", dict(level=0.88, pump=0.35), dict(model="va-vcf", harmonics=0.45, timbre=0.68, morph=0.3,
        cutoff=0.74, reso=0.15, decay=0.34, fxsend=0))
    s.pattern(3, 1, bars({1: ("d2", 108, "gate=2"), 11: ("a1", 90), 13: ("b1", 92), 15: ("c#2", 96)},
                         {1: ("c#2", 108, "gate=2"), 9: ("f#1", 108, "gate=2"), 15: ("a1", 92)},
                         {1: ("b1", 108, "gate=2"), 11: ("f#1", 90), 13: ("a1", 92), 15: ("b1", 96)},
                         {1: ("e2", 108, "gate=2"), 9: ("e2", 100), 13: ("b1", 94), 15: ("c#2", 98)}), length=64)
    line = bars({1: ("d2", 114, FULL), 4: ("d3", 92), 7: ("d2", 100), 8: ("d3", 72), 11: ("a2", 96), 13: ("b2", 92),
                 15: ("d3", 100)},
                {1: ("c#2", 114, FULL), 4: ("c#3", 92), 7: ("g#2", 96), 9: ("f#2", 112, FULL), 12: ("f#3", 92),
                 13: ("f#2", 84), 15: ("c#2", 100)},
                {1: ("b1", 114, FULL), 4: ("b2", 92), 7: ("b1", 100), 8: ("b2", 72), 11: ("f#2", 96), 13: ("a2", 92),
                 15: ("b2", 100)},
                {1: ("e2", 114, FULL), 4: ("e3", 92), 7: ("e2", 100), 9: ("e2", 110, FULL), 11: ("g#2", 94),
                 13: ("b2", 96), 15: ("c#3", 102)})
    s.pattern(3, 2, line, length=64)
    busy = dict(line)
    busy.update({3: ("d2", 70), 6: ("d3", 80, "lock.timbre=0.75"), 16: ("c#3", 82),
                 22: ("c#3", 78, "lock.timbre=0.75"), 32: ("a2", 84, "prob=75"),
                 35: ("b1", 70), 38: ("b2", 80, "lock.timbre=0.75"), 48: ("d3", 82),
                 54: ("e3", 80, "lock.timbre=0.75"),
                 62: ("d3", 90, "cond=2:2"), 64: ("c#3", 96, "ratchet=2")})
    s.pattern(3, 3, busy, length=64)
    s.pattern(3, 4, bars({1: ("b1", 114, FULL), 4: ("b2", 92), 7: ("b1", 100), 11: ("f#2", 96), 13: ("a2", 92),
                          15: ("c#3", 100)},
                         {1: ("d2", 114, FULL), 4: ("d3", 92), 7: ("d2", 100), 11: ("a2", 96), 13: ("f#2", 92),
                          15: ("e2", 100)},
                         {1: ("f#2", 114, FULL), 4: ("f#3", 92), 7: ("f#2", 96), 9: ("c#2", 112, FULL),
                          12: ("c#3", 92), 15: ("d2", 98)},
                         {1: ("e2", 114, FULL), 4: ("e3", 92), 7: ("e2", 100), 9: ("e2", 108), 11: ("f#2", 96),
                          13: ("g#2", 98), 15: ("a2", 102)}), length=64)

    # The hook. Every note opens its filter on the next step, like a mouth: "got to pay the glit-ter tax".
    # TIMBRE is a saw and MORPH a square, and HARMONICS a little off its middle detunes them by 7 cents.
    s.track(4, "plaits", dict(level=0.74, sendb=0.3, pump=0.12),
            dict(model="va", harmonics=0.518, timbre=0.33, morph=0.66, cutoff=0.62, reso=0.55, decay=0.30, fxsend=0))
    def sung(line, shut=0.52, wide=0.76):
        out = {at: (*step, f"lock.cutoff={shut}") for at, step in line.items()}
        out.update({at + 1: turn(step[0], f"cutoff={wide}") for at, step in line.items() if at + 1 not in line
                    and at < 64})
        return out
    hook = bars({1: ("c#5", 112, FULL), 4: ("c#5", 98, FULL), 7: ("e5", 114, FULL), 9: ("c#5", 100, FULL),
                 12: ("b4", 104, FULL), 14: ("a4", 100, FULL)},
                {1: ("b4", 112, FULL), 4: ("b4", 98, FULL), 7: ("c#5", 112, FULL), 9: ("a4", 104, "gate=2"),
                 12: ("f#4", 108, "gate=4")},
                {1: ("a4", 112, FULL), 4: ("a4", 98, FULL), 7: ("b4", 114, FULL), 9: ("a4", 100, FULL),
                 12: ("f#4", 104, FULL), 14: ("e4", 100, FULL)},
                {1: ("f#4", 112, FULL), 4: ("a4", 100, FULL), 7: ("b4", 112, FULL), 9: ("g#4", 106, FULL),
                 12: ("b4", 110, FULL), 14: ("e5", 116, "gate=2")})
    s.pattern(4, 1, sung(hook), length=64)
    more = dict(hook)
    more.update({15: ("c#5", 84, FULL, "cond=2:2"), 30: ("a4", 88, FULL), 31: ("c#5", 96, FULL),
                 47: ("f#4", 86, FULL), 55: ("b4", 112, FULL, "ratchet=2"),
                 63: ("f#5", 104, FULL), 64: ("e5", 96, FULL, "prob=70")})
    s.pattern(4, 2, sung(more, 0.56, 0.82), length=64)
    s.pattern(4, 3, bars({1: ("e5", 92, "gate=6"), 9: ("c#5", 84, "gate=4"), 13: ("b4", 80, "gate=3")},
                         {1: ("b4", 90, "gate=6"), 9: ("a4", 88, "gate=6")},
                         {1: ("d5", 92, "gate=6"), 9: ("c#5", 84, "gate=4"), 13: ("a4", 80, "gate=3")},
                         {1: ("b4", 90, "gate=6"), 9: ("g#4", 88, "gate=3"), 13: ("b4", 94, "gate=2"),
                          15: ("e5", 100, "gate=2")}), length=64)
    s.pattern(4, 4, sung(bars({1: ("d5", 114, FULL), 5: ("c#5", 100, FULL), 7: ("b4", 104, FULL),
                               11: ("f#4", 98, FULL), 13: ("a4", 104, FULL), 15: ("b4", 106, FULL)},
                              {1: ("c#5", 114, FULL), 5: ("b4", 100, FULL), 7: ("a4", 104, FULL),
                               11: ("f#4", 98, FULL), 13: ("e4", 100, FULL), 15: ("f#4", 104, FULL)},
                              {1: ("a4", 114, FULL), 5: ("g#4", 100, FULL), 7: ("f#4", 104, FULL),
                               11: ("e4", 98, FULL), 13: ("g#4", 106, FULL), 15: ("b4", 108, FULL)},
                              {1: ("d5", 116, FULL), 5: ("c#5", 102, FULL), 7: ("b4", 108, FULL),
                               10: ("e5", 112, FULL), 13: ("e5", 114, FULL), 15: ("e5", 116, FULL)})), length=64)

    s.track(5, "sampler", dict(level=0.67, sendb=0.05), dict(start=0, end=1, slices=8, pitch=0, cutoff=0.97, reso=0,
        decay=1, fxsend=0.1),
            "disco percussion.wav", percussion())
    claps = {5: (CLAP, 106), 13: (CLAP, 110)}
    s.pattern(5, 1, claps)
    groove = {**claps, 3: (TAMB, 70, "lock.pan=0.66"), 7: (HIGH, 78, "lock.pan=0.3"), 8: (HIGH, 62, "lock.pan=0.3"),
              11: (LOW, 84, "lock.pan=0.36"),
              15: (TAMB, 74, "lock.pan=0.66"), 16: (LOW, 66, "lock.pan=0.36")}
    s.pattern(5, 2, groove)
    s.pattern(5, 3, bars({**groove, 1: (BELL, 60, "lock.pan=0.72")},
                         {**groove, 9: (BELL, 56, "lock.pan=0.72"), 14: (HIGH, 72, "ratchet=2", "lock.pan=0.3")},
                         {**groove, 1: (HEY, 88), 4: (BELL, 54, "lock.pan=0.72")},
                         {**groove, 9: (HEY, 92), 11: (HEY, 80, "cond=2:2"), 16: (CLAP, 90, "ratchet=3")}), length=64)
    roll = {4 * n + 1: (SNAP, 70 + 2 * n, f"lock.level={0.40 + 0.012 * n:.3f}") for n in range(8)}
    roll.update({32 + 2 * n + 1: (CLAP, 72 + 3 * n, f"lock.level={0.42 + 0.012 * n:.3f}") for n in range(8)})
    roll.update({48 + n + 1: (CLAP, 80 + 3 * n, f"lock.level={0.44 + 0.012 * n:.3f}", f"lock.pitch={n // 4}")
                 for n in range(14)})
    roll[61] = (CLAP, 116, "ratchet=4", "lock.level=0.6", "lock.pitch=4")
    roll[63] = (HEY, 110, "lock.level=0.66")
    roll.pop(62, None)
    s.pattern(5, 4, roll, length=64)

    s.track(6, "plaits", dict(level=0.73, pan=0.58), dict(model="hihat", harmonics=0.42, timbre=0.66, morph=0.18,
        cutoff=1, reso=0, decay=0.3, fxsend=0))
    opened = lambda v, *more: (60, v, "lock.morph=0.52", *more)
    s.pattern(6, 1, {n: opened(88) for n in (3, 7, 11, 15)})
    s.pattern(6, 2, {n: opened(92) if n % 4 == 3 else (60, 74 if n % 4 == 1 else 54) for n in range(1, 17)})
    s.pattern(6, 3, {n: opened(94) if n % 4 == 3 else (60, 78 if n % 4 == 1 else 56, "ratchet=2" if n in (8, 20, 30)
        else "ratchet=1") for n in range(1, 33)}, length=32)
    s.pattern(6, 4, {n: (60, 60 + 6 * (n % 3)) for n in range(1, 13)}, length=12)

    strings = stereo_font([("Disco Strings", saws(((-1, 1), (0, 0.8), (1, 1)), 18, 6) + saws(((0, 0.5),), 9,
        5) + [(320 * k + k, 0.4 / k) for k in range(1, 7)],
                            saws(((-1, 0.9), (0, 0.8), (2, 0.8)), 18, 6) + [(320 * k - k, 0.4 / k)
                                for k in range(1, 7)], 0.05, 3, 3, 0.35)])
    s.track(7, "soundfont", dict(level=0.62, pan=0.45, sendb=0.18, pump=0.6),
            dict(bank=0, preset=0, detune=0.5, stereo=1, cutoff=0.82, reso=0.05, decay=1, fxsend=0.6),
            "disco strings.sf2", strings)
    run = {9: ("e4", 80), 10: ("f#4", 82), 11: ("g#4", 85), 12: ("a4", 88), 13: ("b4", 92), 14: ("c#5", 96),
           15: ("d5", 100), 16: ("e5", 106)}
    s.pattern(7, 1, bars({1: ("f#4", 84, "gate=15")}, {1: ("e4", 84, "gate=8"), 9: ("a4", 84, "gate=7")},
                         {1: ("f#4", 84, "gate=15")}, {1: ("d4", 84, "gate=8"), 9: ("g#4", 84, "gate=7")}), length=64)
    s.pattern(7, 2, bars({1: ("a4", 92, "gate=12"), 13: ("e5", 92, "gate=4")},
                         {1: ("e5", 92, "gate=8"), 9: ("c#5", 92, "gate=8")},
                         {1: ("d5", 92, "gate=12"), 13: ("c#5", 88, "gate=4")}, {1: ("b4", 92, "gate=8"), **run}),
              length=64)
    s.pattern(7, 3, bars({1: ("f#5", 96, "gate=8"), 11: ("a5", 92, "gate=1"), 13: ("g#5", 90, "gate=3")},
                         {1: ("e5", 96, "gate=8"), 9: ("c#5", 94, "gate=5"), 15: ("e5", 90, "gate=2")},
                         {1: ("d5", 96, "gate=8"), 11: ("f#5", 92, "gate=1"), 13: ("e5", 90, "gate=3")},
                         {1: ("d5", 94, "gate=8"), **run}), length=64)
    s.pattern(7, 4, bars({1: ("f#5", 94, "gate=10"), 13: ("d5", 90, "gate=4")},
                         {1: ("f#5", 94, "gate=10"), 13: ("a5", 92, "gate=4")},
                         {1: ("e5", 94, "gate=8"), 9: ("g#5", 94, "gate=8")}, {1: ("b4", 94, "gate=8"), **run}),
              length=64)

    s.track(8, "plaits", dict(pattern=4, level=0.60, sendb=0.1, pump=0.3),
            dict(model="noise", harmonics=0.55, timbre=1, morph=0.05, cutoff=0.9, reso=0.1, decay=0.62, fxsend=0.1))
    crash = (100, 124, "gate=14", "lock.level=0.95", "lock.cutoff=0.95", "lock.decay=0.8")
    s.pattern(8, 1, {1: crash}, length=64)
    # One note for four bars, and 63 steps without a note that open it up.
    rise = {1: (72, 100, "gate=62", "lock.decay=1", "lock.cutoff=0.35", "lock.level=0.12", "lock.harmonics=0.35")}
    rise.update({n + 1: turn(72, "decay=1", f"cutoff={0.35 + 0.55 * n / 61:.3f}",
                             f"level={0.12 + 0.36 * (n / 61) ** 1.5:.3f}",
                             f"harmonics={0.35 + 0.4 * n / 61:.3f}") for n in range(1, 62)})
    s.pattern(8, 2, rise, length=64)
    s.pattern(8, 3, {1: crash, 57: (88, 80, "gate=6", "lock.level=0.4", "lock.cutoff=0.7")}, length=64)
    s.pattern(8, 4, {n: (112, 60, "lock.decay=0.12", "lock.level=0.4") for n in (4, 12)})

    s.macro(1, 0, cutoff="1:-0.5", timbre="3:-0.4", reso="1:0.4")
    #        T1 T2 T3 T4 T5 T6 T7 T8
    s.scene(4, (1, 1, 1, 1, 1, 1, 1, 4), muted="2,3,4,7")
    s.scene(4, (1, 1, 1, 1, 1, 2, 1, 2), muted="4,7")
    s.scene(8, (2, 2, 2, 1, 2, 2, 1, 1), muted="7")
    s.scene(4, (4, 2, 4, 4, 2, 2, 4, 1))
    s.scene(4, (1, 4, 1, 3, 4, 4, 2, 2), muted="3,6")
    s.scene(12, (3, 3, 3, 2, 3, 3, 3, 1))
    s.scene(8, (4, 2, 4, 4, 3, 3, 4, 3))
    s.scene(4, (1, 1, 1, 3, 1, 1, 1, 1))
    return s
