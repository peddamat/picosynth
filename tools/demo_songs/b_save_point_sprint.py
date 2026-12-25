"""Chiptune at 150, D major: Save Point Sprint. Pulse, square, triangle and noise as in an 8-bit console, with the FM
chip of an arcade board next to them, a voice chip that counts, and effects made here from squares and shifted bits."""
from make_demos import RATE, Song, note, wav
from demo_songs.b_neon_overpass import dx7, euclid, fill_rests, seq, start_on_scene_1

KICK, SNARE, HAT, OPEN = 36, 38, 42, 46

# Algorithm 7 with full feedback: a body with a modulator at twice its pitch, which gives odd harmonics like a square,
# and a second carrier, bent by three operators, for the bite at the start of a note.
ARCADE_BRASS = dx7("Arcade Brs", 7, 7, [
    dict(ratio=(1, 0), level=99, rates=(82, 40, 30, 62), levels=(99, 92, 84, 0), vel=3, detune=2),
    dict(ratio=(2, 0), level=80, rates=(76, 44, 30, 60), levels=(99, 84, 74, 0), vel=4),
    dict(ratio=(1, 0), level=92, rates=(86, 48, 32, 62), levels=(99, 80, 66, 0), vel=4, detune=-3),
    dict(ratio=(1, 0), level=76, rates=(80, 50, 36, 60), levels=(99, 76, 60, 0), vel=5),
    dict(ratio=(3, 0), level=62, rates=(90, 62, 40, 60), levels=(99, 60, 30, 0), vel=5),
    dict(ratio=(1, 0), level=66, rates=(95, 60, 40, 60), levels=(99, 70, 40, 0), vel=3)],
    lfo=(38, 40, 8, 0), pms=2)

# Effects for the sampler, one per slice.
COIN, JUMP, POWER, LASER, BOOM, BLIP, EXTRA, WARP = range(36, 44)
SLICE = 0.4


def effects():
    """Eight slices of 0.4 s. The levels fall in 15 steps, as they did when four bits had to do."""
    size = int(SLICE * RATE)

    def tone(pitch_at, fall, duty=0.5):
        out, phase = [], 0.0
        for n in range(size):
            t = n / RATE
            phase += 440 * 2 ** ((pitch_at(t) - 69) / 12) / RATE
            level = max(0.0, 1 - t / fall)
            out.append((1.0 if phase % 1 < duty else -1.0) * int(level * 15) / 15 * 0.6)
        return out

    def run(notes, each):
        return lambda t: note(notes[min(len(notes) - 1, int(t / each))])

    def boom():
        out, bits, held, clock = [], 1, 0.0, 0.0
        for n in range(size):
            t = n / RATE
            clock += 9000 * 2.718 ** (-t * 7) / RATE
            while clock >= 1:  # a 15 bit shift register, read more slowly all the time
                clock -= 1
                bits = bits >> 1 | ((bits ^ bits >> 1) & 1) << 14
                held = 1.0 if bits & 1 else -1.0
            out.append(held * int(max(0.0, 1 - t / 0.38) * 15) / 15 * 0.8)
        return out

    parts = [tone(run(("f#6", "d7"), 0.055), 0.36), tone(lambda t: 57 + 26 * min(1, t / 0.16), 0.2, 0.25),
             tone(run("d5 f#5 a5 d6 e5 g#5 b5 e6 f#5 a#5 c#6 f#6".split(), 0.03), 0.4, 0.25),
             tone(lambda t: 98 - 170 * t, 0.26, 0.125), boom(), tone(run(("a5",), 1), 0.05),
             tone(run("a5 d6 f#6 e6 a6 d7".split(), 0.055), 0.42, 0.25), tone(lambda t: 74 - 24 * t + 5 * (int(t * 32) % 2), 0.4)]
    return sum(parts, [])


def chip_lead(s):
    s.track(1, "daisy", dict(level=0.70, pan=0.4, sendb=0.16),
            dict(shape=1, detune=0.12, fold=0, sub=0, cutoff=0.92, reso=0, decay=1, fxsend=0.06))
    theme = seq("1:a4:1.4 3:d5:1.4 5:e5:1.4 7:f#5:3.4 11:e5:0.8 12:d5:0.8 13:e5:1.6 15:a4:1.6 "
                "17:b4:1.4 19:d5:1.4 21:e5:1.4 23:f#5:3.4 27:a5:1.6 29:f#5:3 "
                "33:g5:2.4 36:f#5:2.4 39:e5:1.6 41:d5:2.4 44:e5:2.4 47:f#5:1.6 49:e5:3 "
                "52:e5:0.6/cond=2:2 53:e5:1.4/cond=2:2 55:c#5:1.6/cond=2:2 57:a4:3/cond=2:2 61:b4:1.6/cond=2:2 63:c#5:1.6/cond=2:2 "
                "54:f#5:1.4/cond=1:2 56:g5:1.4/cond=1:2 58:a5:1.4/cond=1:2 60:c#6:1.4/cond=1:2 62:d6:3/cond=1:2", 108)
    s.pattern(1, 1, theme, length=64)
    second = seq("1:d5:2.4 4:c#5:2.4 7:b4:3.4 11:f#5:5.4 17:e5:2.4 20:c#5:2.4 23:a4:3.4 27:c#5:5.4 "
                 "33:b4:2.4 36:d5:2.4 39:g5:3.4 43:f#5:2.4 46:e5:2.4 49:e5:3.4 53:f#5:3.4 "
                 "57:e5:1.6/cond=2:2 59:c#5:1.6/cond=2:2 61:a4:3.4/cond=2:2 "
                 "58:a5:1/cond=1:2/ratchet=2 60:a5:1/cond=1:2/ratchet=3 62:a5:1/cond=1:2/ratchet=4 63:c#6:1.8/cond=1:2", 108)
    s.pattern(1, 2, second, length=64)
    s.pattern(1, 3, seq("1:d5:0.4 3:f5:0.4 5:g#5:0.4 6:g5:0.4 8:f5:0.4 11:d5:0.4 13:c5:0.4 15:d5:0.4 "
                        "17:a5:0.4 19:g#5:0.4 21:g5:0.4 22:f5:0.4 24:d5:0.4 27:f5:0.4 29:e5:0.4 31:c#5:0.4", 104, shape=0.75), length=32)
    s.pattern(1, 4, seq("1:d5:2.4 4:f5:2.4 7:a#5:1.4 9:a#5:5.4 15:a5:1.6 17:g5:2.4 20:e5:2.4 23:c5:1.4 25:e5:3.4 29:g5:3.4 "
                        "33:a5:1.4 35:f#5:0.8 36:a5:0.8 37:d6:10 49:d5:0.8 50:f#5:0.8 51:a5:0.8 52:d6:2 55:a5:1.6 57:d6:6.5", 112), length=64)
    return theme, second


def echo_of(steps, late, loud):
    """The same notes some steps later and softer, the usual way to get an echo out of a chip without one."""
    return {n + late: (pitch, int(vel * loud), *more) for n, (pitch, vel, *more) in steps.items() if n + late <= 64}


def chip_second(s, theme, second):
    s.track(2, "daisy", dict(level=0.55, pan=0.8, sendb=0.05),
            dict(shape=0.667, detune=0.2, fold=0, sub=0, cutoff=0.84, reso=0, decay=1, fxsend=0.06))
    s.pattern(2, 1, echo_of(theme, 3, 0.5), length=64)
    s.pattern(2, 2, echo_of(second, 3, 0.5), length=64)
    s.pattern(2, 3, seq("1:d4:0.4 3:f4:0.4 5:g#4:0.4 6:g4:0.4 8:f4:0.4 11:d4:0.4 13:c4:0.4 15:d4:0.4 "
                        "17:a4:0.4 19:g#4:0.4 21:g4:0.4 22:f4:0.4 24:d4:0.4 27:f4:0.4 29:e4:0.4 31:c#4:0.4", 84), length=32)
    s.pattern(2, 4, seq("1:a#4:2.4 4:d5:2.4 7:f5:1.4 9:f5:5.4 15:f5:1.6 17:e5:2.4 20:c5:2.4 23:g4:1.4 25:c5:3.4 29:e5:3.4 "
                        "33:f#5:1.4 35:d5:0.8 36:f#5:0.8 37:a5:10 49:a4:0.8 50:d5:0.8 51:f#5:0.8 52:a5:2 55:f#5:1.6 57:f#5:6.5", 84), length=64)


def chip_bass(s):
    s.track(3, "daisy", dict(level=0.62), dict(shape=0, detune=0, fold=0.22, sub=0, cutoff=0.8, reso=0, decay=1, fxsend=0))
    bounce, push = {}, {}
    for bar, root in enumerate(("d2", "b1", "g1", "a1")):
        for n, up in ((1, 0), (3, 12), (5, 0), (7, 12), (9, 0), (11, 12), (13, 7), (15, 12)):
            bounce[bar * 16 + n] = (note(root) + up, 112 if up == 0 else 98, "gate=1.4")
    for bar, root in enumerate(("b1", "f#1", "g1", "a1")):
        for n, up, gate in ((1, 0, 2.4), (4, 0, 2.4), (7, 12, 1.4), (9, 0, 2.4), (12, 0, 2.4), (15, 12, 1.4)):
            push[bar * 16 + n] = (note(root) + up, 112 if up == 0 else 98, f"gate={gate}")
    s.pattern(3, 1, bounce, length=64)
    s.pattern(3, 2, push, length=64)
    s.pattern(3, 3, seq("1:d2:1.4 3:d2:0.6 4:f2:1.4 6:d2:1.4 8:g#2:0.8 9:g2:1.6 11:f2:1.4 13:d2:1.4 15:c2:1.4 "
                        "17:d2:1.4 19:d2:0.6 20:f2:1.4 22:d2:1.4 24:a2:0.8 25:g#2:1.6 27:g2:1.4 29:e2:1.4 31:c#2:1.4", 112), length=32)
    last = seq("1:a#1:2.4 4:a#1:2.4 7:a#2:1.4 9:a#1:2.4 12:a#1:2.4 15:a#2:1.4 17:c2:2.4 20:c2:2.4 23:c3:1.4 25:c2:2.4 28:c2:2.4 31:c3:1.4 "
               "33:d2:2.4 36:d2:2.4 39:d3:1.4 41:d2:2.4 44:a1:2.4 47:b1:1 48:c#2:1 49:d2:0.8 50:f#2:0.8 51:a2:0.8 52:d3:2 55:a1:1.6 57:d2:6.5", 112)
    s.pattern(3, 4, last, length=64)


# Positions of HARMONICS for the chord table of CHIPTUNE.
CHORD = {"5": 0.134, "sus4": 0.223, "m": 0.312, "m7": 0.401, "M7": 0.847, "M": 0.936}


def chip_arps(s):
    """Every ratchet of the CHIPTUNE model plays the next note of the chord. Its notes never end by themselves,
    so steps without a note lock LEVEL to nothing after each one."""
    s.track(4, "plaits", dict(level=0.42, pan=0.28, sendb=0.1),
            dict(model="chiptune", harmonics=CHORD["M"], timbre=0.04, morph=0.5, cutoff=0.86, reso=0, decay=0.5, fxsend=0.1))

    def bars(slot, chords, hits, octave=0, ratchet=3, length=64, more=()):
        steps, rests = {}, set()
        for bar, (root, kind) in enumerate(chords):
            for start, long in hits:
                for n in range(start, start + long):
                    at = bar * 16 + n
                    steps[at] = (note(root) + octave, 104 if n == start else 88, f"ratchet={ratchet}", f"lock.harmonics={CHORD[kind]}",
                                 f"lock.morph={0.5 if bar % 2 else 0.36}", *more)
                rests.add(bar * 16 + start + long)
        s.pattern(4, slot, steps, length)
        rest(slot, {n for n in rests if n <= length and n not in steps})

    def rest(slot, steps):
        s.body.extend(f"step 4 {slot} {n} active=off note=60 vel=100 lock.level=0" for n in sorted(steps))

    bars(1, (("d4", "M"), ("b3", "m"), ("g3", "M"), ("a3", "M")), ((1, 2), (4, 2), (7, 1), (9, 2), (12, 2), (15, 1)))
    bars(2, (("b3", "m"), ("f#3", "m"), ("g3", "M"), ("a3", "M")), ((3, 1), (5, 1), (7, 1), (11, 1), (13, 1), (15, 1)), octave=12)
    # EUCLID 5 of 16, turned by two: the numbers are for the knobs, the steps have to be here as well.
    hits = euclid(5, 16, 2)
    s.body.append("pattern 4 3 length=16 euclid=5 rotate=2")
    s.pattern(4, 3, {n: (note("d4"), 92, "ratchet=4", f"lock.harmonics={CHORD['m7']}", "lock.timbre=0.12", "lock.morph=0.62") for n in hits})
    rest(3, {n % 16 + 1 for n in hits})
    bars(4, (("a#3", "M"), ("c4", "M"), ("d4", "M"), ("d4", "M")), ((1, 2), (4, 2), (7, 2), (9, 4), (14, 2)), more=("lock.timbre=0.12",))


def chip_noise(s):
    s.track(5, "drum", dict(level=0.79), dict(tune=0.6, length=0.16, punch=0.55, noise=0.85, cutoff=1, reso=0, decay=0.4, fxsend=0))
    beat = {1: (KICK, 118), 3: (HAT, 76), 5: (SNARE, 112), 7: (HAT, 76), 8: (HAT, 50), 9: (KICK, 112), 11: (KICK, 96), 13: (SNARE, 116), 15: (HAT, 80)}
    s.pattern(5, 1, {**beat, 16: (SNARE, 84, "ratchet=2", "cond=4:4")})
    s.pattern(5, 2, {**beat, 2: (HAT, 48), 4: (KICK, 90, "cond=2:2"), 7: (HAT, 80, "ratchet=2"), 10: (HAT, 54, "prob=70"), 12: (HAT, 50),
                     14: (SNARE, 70, "cond=3:4"), 15: (OPEN, 84), 16: (SNARE, 92, "ratchet=3", "cond=4:4")})
    s.pattern(5, 3, {1: (KICK, 114), 4: (HAT, 66), 7: (KICK, 96), 9: (SNARE, 100), 12: (HAT, 66, "ratchet=2"), 15: (HAT, 60, "prob=60")})
    roll = {n: (KICK, 116) for n in (1, 5, 9, 13, 17, 21, 25, 29)}
    roll.update({n: (HAT, 70) for n in (3, 7, 11, 15, 19, 23, 27, 31)})
    roll.update({n: (SNARE, 60 + n) for n in range(33, 49, 2)})
    roll.update({n: (SNARE, 64 + n, f"ratchet={2 if n < 57 else 3}") for n in range(49, 61)})
    roll[61] = (KICK, 120)
    s.pattern(5, 4, roll, length=64)


def chip_brass(s):
    s.track(6, "dx7", dict(level=0.65, pan=0.62, sendb=0.14, trim=6),
            dict(algo=7, ratio=0.5, index=0.5, feedback=7, cutoff=0.84, reso=0.05, decay=0.55, fxsend=0.14))
    s.body.append("patch 6 dx7=" + ARCADE_BRASS)
    s.pattern(6, 1, seq("1:f#4:7 9:a4:3 13:a4:3 17:d4:7 25:f#4:3 29:f#4:3 33:b4:7 41:g4:7 49:c#5:7 57:e5:7", 92), length=64)
    s.pattern(6, 2, seq("1:b4:2.4 4:a4:2.4 7:f#4:3.4 11:d5:5.4 17:c#5:2.4 20:a4:2.4 23:f#4:3.4 27:a4:5.4 "
                        "33:g4:2.4 36:b4:2.4 39:d5:3.4 43:d5:2.4 46:c#5:2.4 49:c#5:3.4 53:d5:3.4 57:c#5:7", 96), length=64)
    s.pattern(6, 3, seq("1:d3:7/lock.index=0.7 9:f3:4/lock.index=0.7 17:d3:5/lock.index=0.7 "
                        "24:a3:0.8/lock.index=0.8 25:g#3:1.6/lock.index=0.8 27:g3:1.4/lock.index=0.8 29:c#3:3/lock.index=0.7", 104), length=32)
    s.pattern(6, 4, seq("1:f4:2.4 4:a#4:2.4 7:d5:1.4 9:d5:6 17:e4:2.4 20:g4:2.4 23:e4:1.4 25:g4:3.4 29:c5:3.4 "
                        "33:d5:3 37:f#5:10/lock.index=0.6 49:d4:0.8 50:a4:0.8 51:d5:0.8 52:f#5:2 55:d5:1.6 57:a5:6.5/lock.index=0.6", 108), length=64)


def words(bank, count, index):
    """HARMONICS and MORPH that pick a word of the SPEECH model: 0 colours, 1 numbers, 2 letters, 3 call signs, 4 synthesis."""
    return f"lock.harmonics={((bank + 1.5) / 1.65 + 2) / 6:.3f}", f"lock.morph={(index + 0.5) / count:.3f}"


def number(n):
    return words(1, 11, n)


def chip_voice(s):
    s.track(7, "plaits", dict(level=0.79, pan=0.5, sendb=0.2, trim=-3),
            dict(model="speech", harmonics=0.586, timbre=0.66, morph=0.3, cutoff=0.95, reso=0, decay=0.5, fxsend=0.1))
    s.pattern(7, 1, {17: (62, 118, *number(3)), 33: (62, 118, *number(2)), 49: (69, 122, *number(1))}, length=64)
    # A lap counter: every pass of the four bars says the next number.
    s.pattern(7, 2, {59 + n: (62 + 2 * n, 112, f"cond={n}:4", *number(n)) for n in (1, 2, 3, 4)}, length=64)
    s.pattern(7, 3, {1: (57, 116, *number(4)), 17: (57, 116, *number(3)), 33: (57, 118, *number(2)), 49: (57, 120, *number(1)),
                     57: (69, 122, *number(0))}, length=64)
    s.pattern(7, 4, {37: (62, 118, *number(9)), 45: (69, 122, *number(10))}, length=64)


def chip_effects(s):
    s.track(8, "sampler", dict(level=0.57, pan=0.7, sendb=0.18), dict(start=0, end=1, slices=8, pitch=0, cutoff=1, reso=0, decay=1, fxsend=0.08),
            "sprint effects.wav", wav(effects(), 0.7))
    s.pattern(8, 1, {1: (POWER, 104), 15: (BLIP, 90), 31: (BLIP, 90), 47: (BLIP, 96), 63: (BLIP, 100, "ratchet=2")}, length=64)
    s.pattern(8, 2, {7: (JUMP, 80, "prob=70"), 16: (COIN, 92), 23: (JUMP, 84, "lock.pan=0.3"), 32: (COIN, 92, "cond=2:2"), 40: (COIN, 80, "prob=50"),
                     48: (COIN, 92, "ratchet=2"), 56: (JUMP, 84, "cond=1:2"), 64: (EXTRA, 96, "cond=1:2")}, length=64)
    # Twelve steps against sixteen: the lasers and drips wander through the cave.
    s.body.append("pattern 8 3 length=12 euclid=3 rotate=2")
    s.pattern(8, 3, dict(zip(euclid(3, 12, 2), ((LASER, 74, "lock.pan=0.25", "prob=75"), (BLIP, 84, "lock.pitch=-5"), (WARP, 72, "lock.pan=0.8", "cond=1:2")))))
    s.pattern(8, 4, {1: (BOOM, 116), 16: (COIN, 90), 32: (COIN, 90), 37: (EXTRA, 104), 57: (POWER, 112), 61: (BOOM, 90)}, length=64)


def song():
    s = Song("Save Point Sprint", 150, 0, "d", "major")
    s.head[-1] = "key root=d scale=major chord=triad follow=1,2,3,4,6"
    s.head.append("repeat rate=1/32 gate=0.5 velocity=0.85")
    s.fx(clouds_mode="stretch", clouds_position=0.2, clouds_size=0.4, clouds_density=0.5, clouds_texture=0.6,
         clouds_pitch=0, clouds_feedback=0.1, clouds_reverb=0.42, clouds_level=0.6)
    s.fx(delay_time="1/8", delay_feedback=0.3, delay_tone=0.45, delay_width=1, delay_level=0.62)
    s.fx(pump_source=5, pump_release=0.2)
    s.macro(1, 0, shape="1:-0.6", detune="1:0.6", cutoff="1:-0.3")
    s.macro(2, 0, morph="4:0.4", timbre="4:0.3", feedback="6:-0.8", index="6:0.4")
    theme, second = chip_lead(s)
    chip_second(s, theme, second)
    for part in (chip_bass, chip_arps, chip_noise, chip_brass, chip_voice, chip_effects):
        part(s)
    # Conditions count from the start of the song: the first pass of each eight bars is 2:2, the second 1:2.
    #        T1 T2 T3 T4 T5 T6 T7 T8
    s.scene(4, (1, 1, 1, 1, 4, 1, 1, 1), muted="1,2,3,6")
    s.scene(8, (1, 1, 1, 1, 1, 1, 2, 2), muted="6,7")
    s.scene(8, (2, 2, 2, 2, 2, 2, 2, 2), muted="7")
    s.scene(8, (1, 1, 1, 1, 2, 1, 2, 2))
    s.scene(4, (3, 3, 3, 3, 3, 3, 3, 3), muted="1,2,7")
    s.scene(4, (3, 3, 3, 3, 4, 3, 3, 3))
    s.scene(8, (2, 2, 2, 2, 2, 2, 2, 2))
    s.scene(4, (4, 4, 4, 4, 1, 4, 4, 4))
    fill_rests(s, 1, 3)
    return start_on_scene_1(s)
