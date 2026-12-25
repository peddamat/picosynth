"""Velvet Turnstile: UK garage at 132, swung, in G minor. All six engines.

The singer is one computed WAV file with eight syllables. The notes of the steps are the tune, and lock.start picks the
syllable. The chords are presets of a small SoundFont, picked by lock.preset, so one step plays a whole chord and BANK
turns the electric piano into an organ or strings.
"""
import math, random, struct

from make_demos import note
from demo_songs.e_masquerade import TAU, ChainSong, Chords, Font, bump, ensemble, hits, hz, level, melody, struck

KICK, SNARE, RIM, HAT, OPEN = 36, 38, 40, 42, 46


def wav_file(channels, rate, peak=0.9):
    """16 bits, with one list of samples per channel."""
    top = max(max(abs(s) for s in c) for c in channels)
    frames = [int(round(s / top * peak * 32767)) for frame in zip(*channels) for s in frame]
    data = struct.pack(f"<{len(frames)}h", *frames)
    n = len(channels)
    return struct.pack("<4sI4s4sIHHIIHH4sI", b"RIFF", 36 + len(data), b"WAVE", b"fmt ", 16, 1, n, rate, rate * 2 * n,
                       2 * n, 16,
                       b"data", len(data)) + data


# ---- The singer --------------------------------------------------------------------------------------

# Three formants with their levels: where the mouth rings.
MOUTH = {"ah": ((880, 1.0), (1280, 0.75), (2850, 0.35)), "oo": ((430, 1.0), (900, 0.30), (2650, 0.08)),
         "oh": ((560, 1.0), (930, 0.60), (2700, 0.14)), "ee": ((390, 1.0), (2500, 0.50), (3250, 0.35)),
         "eh": ((640, 1.0), (2000, 0.60), (2900, 0.35)), "mm": ((300, 1.0), (1150, 0.06), (2300, 0.03))}
SYLLABLES = (("ah",), ("oo",), ("ee", "ah"), ("eh", "ee"), ("oh",), ("oo", "ah"), ("mm",), ("ah", "oh"))
SUNG_AT, SYLLABLE_SECONDS = "a#4", 0.46


def syllable(rate, vowels, seed, table):
    """One sung syllable. With two vowels the mouth moves from one to the other."""
    chance = random.Random(seed)
    base, count = hz(SUNG_AT), int(rate * SYLLABLE_SECONDS)
    voices = int(min(rate * 0.45, 9000) / base)
    drift, wobble = chance.uniform(-7, 7), chance.random()
    out, phase, before, breath = [], chance.random(), None, 0.0
    size = len(table)
    for first in range(0, count, 64):
        t = first / rate
        move = min(1.0, max(0.0, (t - 0.05) / 0.11))
        shape = [(a[0] + (b[0] - a[0]) * move, a[1] + (b[1] - a[1]) * move)
                 for a, b in zip(MOUTH[vowels[0]], MOUTH[vowels[-1]])]
        now = [sum(bump(k * base, f, 70 + 0.07 * f, a) for f, a in shape) / k ** 0.8 + 0.012 / k for k in range(1,
            voices + 1)]
        before = before or now
        # It slides up to the note, and trembles at the end.
        cents = drift - 170 * math.exp(-t * 26) + 24 * min(1.0, t * 4) * math.sin(TAU * (5.6 * t + wobble))
        step = base * 2 ** (cents / 1200) / rate
        air = 0.03 + 0.30 * math.exp(-t * 38)
        for n in range(64):
            part = n / 64
            total = sum((a + (b - a) * part) * table[int(phase * k * size) % size]
                        for k, (a, b) in enumerate(zip(before, now), 1))
            breath += 0.5 * (chance.random() * 2 - 1 - breath)
            out.append(total + air * breath)
            phase += step
        before = now
    fade = int(rate * 0.05)
    soft = [min(1.0, n / (rate * 0.012), (count - n) / fade) if n < count else 0.0 for n in range(len(out))]
    return level([o * max(0.0, g) for o, g in zip(out, soft)][:count], 0.2)


def singer(rate=32000):
    """Sung three times: once for the middle, and once more for each side."""
    table = [math.sin(TAU * n / 2048) for n in range(2048)]
    middle, left, right = ([s for i, vowels in enumerate(SYLLABLES) for s in syllable(rate, vowels, 10 * take + i,
        table)]
                           for take in (1, 2, 3))
    return [[a + 0.55 * b for a, b in zip(middle, side)] for side in (left, right)]


# ---- Percussion, 16 slices ---------------------------------------------------------------------------

CLAP, WOOD, SHAKE, SHAKE_BACK, TICK, PING, CONGA_HIGH, CONGA_LOW, TAMBOURINE, SNAP, BLIP, PUFF, CLAP_SOFT, \
    WOOD_LOW, DUST, BOTTLE = range(36, 52)


def percussion(rate=48000, seconds=0.18):
    sound = lambda shape, seed, rms, peak=0.9: level(hits(rate, seconds, shape, seed), rms, peak)
    ring = lambda partials, rms, hiss=0.0: level(struck(rate, seconds, partials, 0.0006, hiss, 5), rms)
    drum = lambda f, fall: lambda t, w, h: (
        math.exp(-t * fall) * math.sin(TAU * (f * t + 0.35 * (1 - math.exp(-t * 60)))) + 0.25 * h * math.exp(-t * 300))
    claps = lambda t, w, h: h * (sum(math.exp(-(t - d) * 300) for d in (0, 0.009, 0.019) if t >= d) +
                                 (0.55 * math.exp(-(t - 0.026) * 22) if t > 0.026 else 0))
    slices = [
        sound(claps, 1, 0.13), ring(((1850, 1, 60), (2790, 0.6, 75), (980, 0.4, 70)), 0.07, 0.1),
        sound(lambda t, w, h: h * min(1, t * 60) * math.exp(-t * 24), 2, 0.075),
        sound(lambda t, w, h: h * min(1, t * 130) * math.exp(-t * 48), 3, 0.05),
        sound(lambda t, w, h: h * math.exp(-t * 130), 4, 0.05),
        ring(((3100, 1, 18), (4720, 0.8, 22), (7350, 0.6, 30)), 0.05),
        sound(drum(390, 26), 5, 0.12), sound(drum(262, 20), 6, 0.14),
        sound(lambda t, w, h: h * (math.exp(-t * 34) + 0.6 * math.exp(-((t - 0.045) * 75) ** 2)) *
              (1 + math.sin(TAU * 7300 * t) * math.sin(TAU * 9100 * t)), 7, 0.075),
        sound(lambda t, w, h: h * math.exp(-t * 90) + 0.5 * math.sin(TAU * 1750 * t) * math.exp(-t * 120), 8, 0.06),
        ring(((1568, 1, 24), (3136, 0.4, 34)), 0.06), sound(lambda t, w, h: w * (t / seconds) ** 2.5, 9, 0.10),
        sound(claps, 10, 0.07), ring(((1240, 1, 55), (1870, 0.6, 70)), 0.07, 0.1),
        sound(lambda t, w, h: h * (1 if int(t * 1000) % 37 < 1 else 0.02), 11, 0.03),
        ring(((2093, 1, 26), (5320, 0.5, 40)), 0.06, 0.05)]
    return [s for one in slices for s in one]


# ---- Keys --------------------------------------------------------------------------------------------

def keys(chords):
    font = Font("Turnstile Keys")
    tines = []
    for key, low, high in ((48, 0, 54), (60, 55, 65), (72, 66, 127)):
        f = hz(key)
        for soft in (True, False):
            bark = 0.10 if soft else 0.42
            partials = [(f, 1, 1.6), (f * 2.001, bark, 3.4), (f * 3.0, bark * 0.55, 5.5), (f * 4.01, bark * 0.3, 8),
                        (f * 7.03, 0.05 if soft else 0.13, 16), (f * 14.2, 0.02 if soft else 0.05, 30)]
            sample = font.sample(level(struck(24000, 1.0, partials, 0.0015, 0.02, key), 0.17), 24000, key, False)
            tines.append((sample, {"keys": (low, high), "velocities": (0, 91) if soft else (92, 127)}))
    piano = font.instrument("Electric piano", tines, release=0.22)
    drawbars = lambda k, f: {1: 1.0, 2: 0.75, 3: 0.55, 4: 0.30, 6: 0.16, 8: 0.12}.get(k, 0.0)
    organ = font.instrument("Organ", [
        (font.sample(level(ensemble(32000, key, 0.5, drawbars, 2, 3, 5, 0.0, key), 0.15), 32000, key, True),
         {"loop": 1, "keys": (low, high)}) for key, low, high in ((55, 0, 63), (70, 64, 127))], attack=0.004,
                            release=0.06)
    saw = lambda k, f: 1 / k / (1 + (f / 5000) ** 2)
    strings = font.instrument("Strings", [
        (font.sample(level(ensemble(24000, key, 0.9, saw, 5, 11, 4, 0.0, key), 0.16), 24000, key, True),
         {"loop": 1, "keys": (low, high)}) for key, low, high in ((53, 0, 61), (66, 62, 127))],
        attack=0.12, release=0.5, filter=4200)
    font.preset(0, 0, "Tines", [(piano, {})])
    font.preset(0, 1, "Organ", [(organ, {})])
    font.preset(0, 2, "Strings", [(strings, {"pan": -0.45}), (strings, {"pan": 0.45, "start": 9000})])
    chords.into(font, 1, "EP", piano, 0.3)
    chords.into(font, 2, "Org", organ, 0.3)
    chords.into(font, 3, "Str", strings, 0.5)
    return font


def dx7_patch(name, algorithm, feedback, operators, transpose=24):
    """operators: OP1 to OP6 as (ratio, output level, rates, levels, velocity). Ratio 0 is a half."""
    data = b""
    for ratio, out, rates, levels, velocity in reversed(operators):
        data += bytes(rates) + bytes(levels) + bytes((39, 0, 0, 0, 7 << 3 | 1, velocity << 2, out, ratio << 1, 0))
    data += bytes((99, 99, 99, 99, 50, 50, 50, 50, algorithm - 1, 8 | feedback, 35, 0, 0, 0, 0, transpose))
    return (data + name.encode()[:10].ljust(10)).hex()


# ---- The song ----------------------------------------------------------------------------------------

def song():
    s = ChainSong("Velvet Turnstile", 132, 0.48, "g", "dorian", "7th", "4,8")
    s.fx(clouds_mode="granular", clouds_position=0.22, clouds_size=0.45, clouds_density=0.82, clouds_texture=0.70,
         clouds_pitch=0, clouds_feedback=0.25, clouds_reverb=0.60, clouds_level=0.62)
    # Too fast to be a rhythm: a flutter from side to side behind the voice.
    s.fx(delay_time="1/16t", delay_feedback=0.72, delay_tone=0.62, delay_width=1, delay_level=0.62, delay_toclouds=0.15)
    s.fx(pump_source=3, pump_release=0.34)  # the strings make room for every note of the bass
    s.macro(1, 0, cutoff="4:-0.45", sendb="5:0.6")
    s.macro(2, 0, fold="3:0.5", reso="3:0.35")

    chords = Chords()
    flat_six, five, one, four, five_held, five_soft = (chords.add(*c.split()) for c in (
        "f3 g3 a#3 d4", "f#3 a3 c4 f4", "f3 a3 a#3 d4", "e3 g3 a#3 d4", "f#3 a3 c4 d4", "f3 a3 c4 d4"))
    font = keys(chords)
    s.fonts = {4: font, 7: font}
    shape = lambda number: f"lock.preset={font.knobs(1, number)[1]}"

    # 1: the drum kit. It holds one hit per step, so the open hat is cut by the closed one after it.
    s.track(1, "drum", dict(level=0.79), dict(tune=0.52, length=0.34, punch=0.62, noise=0.42, cutoff=1, reso=0,
                                              decay=0.5, fxsend=0.02))
    rim = ("lock.tune=0.95", "lock.length=0", "lock.punch=1", "lock.noise=0.05")
    ghost = ("lock.length=0.12", "lock.noise=0.8", "lock.punch=0.3")
    two_step = {1: (KICK, 118), 3: (HAT, 66), 5: (SNARE, 108), 7: (OPEN, 70), 8: (HAT, 48), 9: (HAT, 58),
                10: (RIM, 62, *rim),
                11: (KICK, 108, "lock.punch=0.8"), 13: (SNARE, 112), 15: (OPEN, 78), 16: (HAT, 50),
                17: (KICK, 118), 19: (HAT, 66), 20: (KICK, 84, "cond=2:2"), 21: (SNARE, 108), 22: (HAT, 44, "prob=70"),
                23: (OPEN, 70), 24: (HAT, 48), 26: (RIM, 66, *rim), 27: (KICK, 110, "lock.punch=0.8"), 29: (SNARE, 112),
                30: (KICK, 78, "prob=60"), 31: (OPEN, 78), 32: (SNARE, 56, "ratchet=2", *ghost)}
    s.pattern(1, 1, two_step, 32)
    s.pattern(1, 2, {3: (HAT, 60), 7: (OPEN, 64), 8: (HAT, 46), 10: (RIM, 64, *rim), 11: (HAT, 58), 13: (RIM, 74, *rim),
                     15: (OPEN, 70),
                     16: (HAT, 48)})
    busy = {**two_step, 4: (SNARE, 44, *ghost), 12: (HAT, 54, "ratchet=2"), 14: (HAT, 46), 18: (HAT, 44),
            25: (HAT, 58, "ratchet=3")}
    s.pattern(1, 3, busy, 32)
    # The bar in which everything stops, and the roll out of the quiet part: the same drums, tuned step by step.
    s.pattern(1, 4, {1: (KICK, 124, "lock.length=0.75", "lock.punch=1"),
                     **{n: (SNARE, 50 + 5 * (n - 9), f"ratchet={2 if n < 13 else 4}",
                            f"lock.tune={0.46 + 0.055 * (n - 9):.3f}",
                            f"lock.length={0.30 - 0.03 * (n - 9):.2f}",
                            f"lock.noise={0.2 + 0.09 * (n - 9):.2f}") for n in range(9, 17)}})

    # 2: hands, shakers and skins, one WAV cut into 16.
    s.track(2, "sampler", dict(level=0.91, pan=0.54, sendb=0.05),
            dict(start=0, end=1, slices=16, pitch=0, cutoff=1, reso=0, decay=1, fxsend=0.06),
            "loops/turnstile hands.wav", wav_file([percussion()], 48000))
    hands = {1: (SHAKE, 84), 2: (SHAKE_BACK, 58), 3: (TAMBOURINE, 86), 4: (CONGA_HIGH, 78, "lock.pan=0.3"),
             5: (CLAP, 112), 6: (SHAKE_BACK, 62),
             7: (SHAKE, 92), 8: (CONGA_LOW, 84, "lock.pan=0.66"), 9: (SHAKE, 78), 10: (CONGA_HIGH, 66, "lock.pan=0.3"),
             11: (WOOD, 88),
             12: (SHAKE_BACK, 60), 13: (CLAP, 116), 14: (SHAKE_BACK, 64), 15: (TAMBOURINE, 92),
             16: (CONGA_HIGH, 70, "prob=60")}
    s.pattern(2, 1, hands)
    s.pattern(2, 2, {**{n: (SHAKE if n % 2 else SHAKE_BACK, 92 if n % 4 == 3 else 62) for n in range(1, 17)},
                     5: (SNAP, 90),
                     8: (WOOD_LOW, 80, "lock.pan=0.7"), 11: (WOOD, 84, "lock.pan=0.35"), 13: (SNAP, 96)})
    s.pattern(2, 3, {**{n: (CLAP_SOFT if n % 8 == 5 else DUST, 96) for n in range(1, 33, 4)},
                     32: (PUFF, 110, "lock.sendb=0.3")}, 32)

    # 3: the bass, a sine an octave down with a little edge on top.
    s.track(3, "daisy", dict(level=0.80), dict(shape=0.52, detune=0.12, fold=0.16, sub=0.55, cutoff=0.40, reso=0.24,
                                               decay=0.52, fxsend=0))
    open_up = "!lock.cutoff=0.54"
    walk = lambda root, fifth, lead: (f"{root}2:2 -:1 {root}2:1 -:1 {root}3:1{open_up} -:1 {fifth}:2 -:1 {root}2:2 -:1 "
                                      f"{lead}:1 -:2")
    line = " | ".join((walk("d#", "a#1", "f2"), walk("d", "a1", "f#2"), "g1:2 -:1 g1:1 -:1 g2:1" + open_up +
                       " -:1 d2:2 -:1 g1:2 -:1 a#1:1 -:2", walk("c", "g1", "d2")))
    s.pattern(3, 1, melody(line, 102, (8, 0, 0, -8, 0, -4, 0, 0), 0.9), 64)
    warp = "!lock.cutoff=0.62!lock.fold=0.42!lock.reso=0.5"
    s.pattern(3, 2, melody(
        f"g1:3 g1:1 -:2 g2:1{warp} f2:1{warp} -:2 g1:2 a#1:2 -:2 | "
        f"g1:3 g1:1 -:2 g2:1{warp} f2:1{warp} d2:2 -:1 a#1:1 c2:1 c#2:1 d2:1 -:1 | "
        f"c2:3 c2:1 -:2 c3:1{warp} a#2:1{warp} -:2 c2:2 d2:2 -:2 | "
        f"d2:3 d2:1 -:2 d3:1{warp} c3:1{warp} a2:2 -:1 f#2:1 a2:1 f#2:1 d2:1 -:1",
        104, (6, 0, 0, -8), 0.95), 64)
    s.pattern(3, 3, melody(line, 104, (8, 0, 0, -8, 0, -4, 0, 0), 0.9, more=("cond=1:2",)), 64)

    # 4: the chords, a little ahead of the bar. BANK: piano, organ, strings.
    piano_bank = font.knobs(1, 0)[0]
    s.track(4, "soundfont", dict(level=0.72, pan=0.44, sendb=0.10),
            dict(bank=piano_bank, preset=0, detune=0.5, stereo=1, cutoff=0.88, reso=0.05,
                 decay=1, fxsend=0.20), "turnstile keys.sf2",
            font.data())

    def stabs(plan):
        return {step: (chord[0], v, f"gate={size}", shape(chord[1])) for step, chord, v, size in plan}

    s.pattern(4, 1, stabs((
        (1, flat_six, 100, 2), (4, flat_six, 76, 0.8), (7, flat_six, 94, 1.5), (12, flat_six, 78, 0.8),
        (15, five, 100, 3),
        (20, five, 76, 0.8), (23, five, 94, 1.5), (27, five, 80, 0.8), (31, one, 102, 3),
        (36, one, 76, 0.8), (39, one, 94, 1.5), (44, one, 78, 0.8), (47, four, 100, 3),
        (52, four, 76, 0.8), (55, four, 94, 1.5), (58, four, 80, 0.8), (61, four, 90, 1.5))), 64)
    s.pattern(4, 2, stabs((
        (3, one, 98, 0.8), (6, one, 74, 0.8), (11, one, 94, 1.5), (19, one, 98, 0.8), (22, one, 74, 0.8),
        (27, one, 94, 1.5),
        (35, four, 98, 0.8), (38, four, 74, 0.8), (43, four, 94, 1.5), (51, five, 98, 0.8), (54, five, 74, 0.8),
        (59, five, 96, 1.5))), 64)
    s.pattern(4, 3, stabs(((1, flat_six, 84, 12), (17, five_soft, 82, 12), (33, one, 84, 12), (49, four, 82, 12))), 64)

    # 5: the voice.
    s.track(5, "sampler", dict(level=0.63, pan=0.5, sendb=0.20),
            dict(start=0, end=1, slices=1, pitch=0, cutoff=0.96, reso=0, decay=1, fxsend=0.16),
            "turnstile voice.wav", wav_file(singer(), 32000))
    up = 48 - note(SUNG_AT)  # note 48 plays the file as it was sung
    say = lambda name: f"!lock.start={SAY[name]}"
    SAY = {name: round(i / 8 + 0.0006, 4)
           for i, name in enumerate(("ah", "ooh", "yeah", "hey", "oh", "wah", "mm", "aoh"))}
    hook = (f"d5:3{say('ooh')} d5:2{say('ah')} f5^:4{say('yeah')} -:1 d5:2{say('ah')} -:1 c5:3{say('ooh')} | "
            f"a4:2{say('oh')} -:1 c5:2{say('ah')} -:1 a4:3{say('ooh')} -:7 | "
            f"d5:3{say('ooh')} d5:2{say('ah')} f5^:4{say('yeah')} -:1 g5:2{say('ah')} -:1 f5:2{say('ah')} -:1 | "
            f"d5:2{say('oh')} -:1 c5:2{say('ah')} -:1 a#4:3{say('ooh')} g4:3{say('oh')} -:4")
    s.pattern(5, 1, {**melody(hook, 100, up=up), 61: (note("d5") + up, 92, "gate=1", "lock.start=0.3756", "cond=1:2",
                                                      "lock.sendb=0.6"),
                     63: (note("d5") + up, 84, "gate=1.5", "ratchet=2", "lock.start=0.3756", "cond=1:2",
                          "lock.sendb=0.6")}, 64)
    s.pattern(5, 2, melody(f"-:16 | -:4 d5:2{say('hey')}!lock.sendb=0.7 -:10 | -:16 | "
                           f"-:4 d5:2{say('hey')}!lock.sendb=0.7 -:2 f5:4{say('wah')}!lock.sendb=0.7 -:4",
                           104, up=up), 64)
    s.pattern(5, 3, {**melody(hook, 102, up=up), 26: (note("f5") + up, 84, "gate=1", "ratchet=3", "lock.start=0.0006",
                                                      "lock.sendb=0.5"),
                     28: (note("d5") + up, 88, "gate=2", "lock.start=0.6256", "lock.sendb=0.5"),
                     58: (note("a#4") + up, 80, "gate=1", "ratchet=4", "lock.start=0.0006", "lock.sendb=0.6"),
                     60: (note("d5") + up, 90, "gate=3", "lock.start=0.2506", "lock.sendb=0.6")}, 64)
    s.pattern(5, 4, melody(f"f5:4{say('ooh')} d5:4{say('mm')} -:8 | a5:4{say('ooh')} f5:4{say('mm')} -:8 | "
                           f"g5:4{say('ooh')} f5:4{say('oh')} d5:4{say('mm')} -:4 | "
                           f"e5:4{say('ooh')} d5:4{say('oh')} c5:4{say('ah')} d5:4{say('wah')}", 88,
                           more=("lock.sendb=0.45",), up=up), 64)

    # 6: a struck bar that answers the voice. HARMONICS bends the model's partials: only near 0.27 is it in tune.
    s.track(6, "plaits", dict(level=0.90, pan=0.66, sendb=0.28),
            dict(model="modal", harmonics=0.28, timbre=0.55, morph=0.32, cutoff=0.92, reso=0,
                 decay=0.42, fxsend=0.16))
    answer = "-:16 | -:8 a5:1 -:1 f#5:1 -:1 d5:1 c5:1 -:2 | -:16 | -:9 e5:1 g5:1 -:1 a#5:1 a5:1 g5:1 -:1"
    s.pattern(6, 1, melody(answer, 96), 64)
    s.pattern(6, 2, {1: ("d6", 88), 4: ("a#5", 72), 6: ("g5", 80, "lock.timbre=0.75"), 9: ("f5", 70, "prob=75"),
                     11: ("g5", 78)}, 12)
    climb = lambda a, b, c: f"{a}:1 -:1 {b}:1 -:1 {c}:1 -:1 {b}:1 {c}:1 -:1 {b}:1 -:1 {a}:1 -:1 {b}:1 {c}:1 -:1"
    s.pattern(6, 3, melody(" | ".join((climb("g5", "a#5", "d6"), climb("f5", "a5", "c6"), climb("f5", "a#5", "d6"),
                                       climb("e5", "g5", "a#5"))), 76, (10, 0, 0, 4)), 64)

    # 7: strings behind it all.
    s.track(7, "soundfont", dict(level=0.62, sendb=0.0, pump=0.65),
            dict(bank=1, preset=0, detune=0.5, stereo=1, cutoff=0.80, reso=0.08,
                 decay=1, fxsend=0.32), "turnstile keys.sf2",
            font.data())
    long = lambda row, v: {16 * i + 1: (low, v, "gate=15.5", shape(kind)) for i, (low, kind) in enumerate(row)}
    # Here they change with the piano, two steps before the bar.
    s.pattern(7, 1, stabs(((1, flat_six, 92, 13.5), (15, five_held, 92, 15.5), (31, one, 92, 15.5),
                           (47, four, 92, 15.5),
                           (63, flat_six, 92, 2))), 64)
    s.pattern(7, 2, long((one, one, four, five_held), 84), 64)
    s.pattern(7, 4, long((flat_six, five_soft, one, four), 100), 64)
    s.moves(7, 4, "cutoff", {n: 0.42 + 0.0085 * (n - 1) for n in range(3, 64, 4) if n % 16 != 1})

    # 8: the organ. A DX7 voice made for this song: three pipes, each with a short click of its own.
    s.track(8, "dx7", dict(level=0.98, trim=4, pan=0.36, sendb=0.18),
            dict(algo=5, ratio=0.5, index=0.5, feedback=3, cutoff=0.86, reso=0, decay=0.6, fxsend=0.10))
    pipe, click = ((99, 58, 40, 72), (99, 90, 78, 0)), ((99, 72, 40, 72), (99, 40, 0, 0))
    s.body.append("patch 8 dx7=" + dx7_patch("TURNSTILE", 5, 3, (
        (1, 99, *pipe, 2), (2, 62, *click, 4), (2, 86, *pipe, 2), (1, 58, *click, 4),
        (3, 80, (99, 66, 45, 72), (99, 82, 30, 0), 3),
        (5, 52, *click, 5))))
    s.pattern(8, 1, melody("g4:1 -:2 g4:1 -:2 a#4:1 -:4 a#4:1 -:4 | f#4:1 -:2 f#4:1 -:2 a4:1 -:3 c5:1 -:5 | "
                           "a#4:1 -:2 a#4:1 -:2 d5:1 -:4 d5:1 -:4 | a#4:1 -:2 a#4:1 -:2 g4:1 -:2 e4:1 -:2 g4:1 -:3", 90,
                           (8, 0, 0, -8)), 64)
    s.pattern(8, 2, melody("-:2 d5:1 -:1 d5:1 f5^:1 -:1 d5:2 -:1 c5:1 a#4:1 -:1 g4:2 -:1 | "
                           "-:2 d5:1 -:1 d5:1 f5:1 -:1 g5^:3 -:6 | "
                           "-:2 e5:1 -:1 e5:1 g5^:1 -:1 e5:2 -:1 d5:1 c5:1 -:1 a#4:2 -:1 | "
                           "-:2 f#5:1 -:1 f#5:1 a5:1 -:1 c6^:3 -:6", 92), 64)

    #        T1 T2 T3 T4 T5 T6 T7 T8
    s.scene(4, (2, 2, 1, 1, 4, 1, 1, 1), muted="3,5,8")
    s.scene(8, (1, 1, 1, 1, 1, 1, 1, 1), muted="7,8")
    s.scene(7, (1, 2, 2, 2, 2, 2, 2, 2))
    s.scene(1, (4, 2, 2, 2, 2, 2, 2, 2), muted="2,3,4,6,7")
    s.scene(4, (2, 3, 1, 3, 4, 3, 4, 1), muted="1,3,8")
    s.scene(8, (3, 1, 1, 1, 3, 1, 1, 1), muted="8")
    s.scene(8, (3, 1, 3, 1, 1, 3, 1, 1))
    # Not in the song, to be started by hand: drums, bass and the calls, for playing over it.
    s.scene(8, (3, 2, 2, 2, 2, 2, 2, 2), muted="4,6,7,8", chain=False)
    return s
