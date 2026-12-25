"""Slow Lanterns: ambient and downtempo at 66, D major.

The tune is one short figure, two quick notes up and one long one, that the bell (Plaits MODAL) says in every bar and
that a nylon guitar takes over in the bridge. Under it are two kinds of slow pad: a HARMONIC voice whose overtones are
moved by locks on steps without notes, and a SoundFont choir whose notes swell one after the other. The small parts run
in 7, 9, 11, 13, 22 and 1 steps, so they meet the bar line somewhere else each time. Clouds in GRANULAR throws all of it
an octave up into the reverb, and everything breathes with the bass (the pump listens to track 6, not to a drum).
"""
import math

from demo_songs.d_veranda_season import (ATTACK, DECAY, PAN, RELEASE, SUSTAIN, VIB_DELAY, VIB_PITCH, VIB_RATE, Demo,
                                         cents, font, human, level, line, note, nylon_note, shake, slices, struck)

FELT, TAP, SWISH, KNOCK, HAT, HISS, TOM, DUST = range(36, 44)


def lantern_kit():
    rate, seconds = 32000, 0.42
    brush = lambda seed, rise, fall: shake(rate, seconds, seed, rise, fall, 0)
    snare = [a + b for a, b in zip(brush(21, 0.003, 22), struck(rate, seconds, ((186, 0.10, 24), (331, 0.05, 34))))]
    return slices([
        level(1.0, struck(rate, seconds, ((51, 1.0, 10), (102, 0.10, 22)), 0.2, 180, 20, glide=0.7, glide_fall=50,
                          bright=0.1)),
        level(0.62, snare),
        level(0.36, brush(22, 0.10, 14)),
        level(0.50, struck(rate, seconds, ((640, 0.8, 60), (1290, 0.4, 85), (395, 0.5, 45)), 0.3, 300, 23)),
        level(0.26, shake(rate, seconds, 24, 0.002, 70, 1)),
        level(0.30, shake(rate, seconds, 25, 0.035, 30, 1)),
        level(0.80, struck(rate, seconds, ((92, 1.0, 9), (146, 0.4, 14)), 0.2, 130, 26, glide=0.12, bright=0.15)),
        level(0.22, struck(rate, seconds, ((3300, 0.5, 260), (2100, 0.5, 190)), 0.8, 500, 27)),
    ], seconds, rate)


def choir_font():
    """Two singers a few cents apart, one on each side. 40 periods in the loop, so 81 beats against 80."""
    rate, period, periods = 24000, 0, 40
    zones = []
    for low, high, root in ((0, 58, 55), (59, 65, 62), (66, 127, 69)):
        freq = 440 * 2 ** ((root - 69) / 12)
        size = round(periods * rate / freq)
        for side, seed in ((-420, 0.4), (420, 1.9)):
            # An open vowel: the partials near 600 and 1000 Hz are stronger.
            voice = []
            for k in range(1, 13):
                f = k * freq
                form = sum(v * math.exp(-((f - at) / wide) ** 2)
                           for at, wide, v in ((620, 260, 1), (1040, 260, 0.5), (2500, 500, 0.12)))
                voice.append((k * periods, (0.9 if k == 1 else 0.0) + form / k ** 0.35))
                voice.append((k * periods + (1 if side < 0 else -1), 0.6 * form / k ** 0.35))
            wave = [sum(v * math.sin(2 * math.pi * c * n / size + seed * c * c) for c, v in voice) for n in range(size)]
            zones.append((low, high, root, wave + wave[:64], rate, (32, size + 32),
                          {PAN: side, ATTACK: cents(0.75), DECAY: cents(9), SUSTAIN: 60, RELEASE: cents(11),
                           VIB_DELAY: cents(0.9), VIB_RATE: cents((4.3 if side < 0 else 4.9) / 8.176), VIB_PITCH: 9}))
    return font([("Lantern Choir", zones)])


def nylon_font():
    rate = 22050
    zones = []
    for i, (low, high, root) in enumerate(((0, 53, "c3"), (54, 60, "a3"), (61, 67, "e4"), (68, 127, "b4"))):
        zones.append((low, high, note(root), nylon_note(root, 1.5, rate, 90 + i, 0.6), rate, None,
                      {RELEASE: cents(0.9)}))
    return font([("Lantern Nylon", zones)])


def swell(chords, vel=78):
    """A chord a bar: the notes come in one quarter after the other and ring on together."""
    feel = human(5, 4)
    steps = {}
    for bar, notes in enumerate(chords):
        for i, n in enumerate(notes):
            steps[1 + 16 * bar + 4 * i] = (n, feel(vel + (6 if i == 0 else 0)), "gate=4")
    return steps


def song():
    # The song is in D major. The pads leave out G and C#, so any of them fits any bar.
    s = Demo("Slow Lanterns", 66, 0.24, "d", "major-pentatonic", chord="sus2", follow="1,3,4,8", quantize="off",
             repeat=("1/8t", 0.9, 0.5))
    s.fx(clouds_mode="granular", clouds_position=0.24, clouds_size=0.74, clouds_density=0.8, clouds_texture=0.84,
         clouds_pitch=12, clouds_feedback=0.38, clouds_reverb=0.78, clouds_level=0.7)
    s.fx(delay_time="1/2", delay_feedback=0.46, delay_tone=0.36, delay_width=1, delay_level=0.66, delay_toclouds=0.3)
    s.fx(pump_source=6, pump_release=0.92)
    s.macro(1, 0, cutoff="3:0.2", timbre="2:0.22", fxsend="8:0.5")    # light
    s.macro(2, 0, level="7:-0.75", sendb="1:0.5", decay="4:0.4")       # the beat walks away, the echoes stay

    # ---- 1: the bell. Two quick notes up, one long one: every bar says it again somewhere else.
    s.track(1, "plaits", dict(level=0.86, pan=0.47, sendb=0.26, trim=-1),
            dict(model="modal", harmonics=0.3, timbre=0.06, morph=0.66, cutoff=0.84, reso=0, decay=0.8, fxsend=0.4))
    s.pattern(1, 1, line({1: ("b4", 2, 84), 3: ("d5", 2, 90), 5: ("a5", 8, 108), 13: ("f#5", 4, 88),
                          17: ("b4", 2, 82), 19: ("d5", 2, 88), 21: ("f#5", 8, 104), 29: ("e5", 4, 86),
                          33: ("a4", 2, 82), 35: ("c#5", 2, 88), 37: ("e5", 8, 102), 45: ("c#5", 2, 80), 47: ("d5", 2,
                                  82),
                          49: ("b4", 10, 96), 61: ("f#4", 2, 70, "cond=2:2"), 63: ("a4", 2, 74,
                                  "cond=2:2")}, 11), length=64)
    s.pattern(1, 2, line({1: ("b4", 2, 84), 3: ("d5", 2, 92), 5: ("a5", 8, 110), 13: ("b5", 4, 98),
                          17: ("a5", 2, 96), 19: ("f#5", 2, 90), 21: ("d5", 8, 100), 29: ("e5", 4, 88),
                          33: ("g5", 2, 98), 35: ("f#5", 2, 90), 37: ("e5", 6, 102), 43: ("d5", 2, 82), 45: ("e5", 4,
                                  90),
                          49: ("d5", 4, 98), 53: ("c#5", 8, 92), 61: ("a4", 2, 74), 63: ("a4", 2, 68,
                                  "prob=50")}, 12), length=64)
    s.pattern(1, 3, line({5: ("b4", 2, 70), 7: ("d5", 2, 76), 9: ("a5", 8, 92), 37: ("a4", 2, 68), 39: ("c#5", 2, 74),
                          41: ("e5", 8, 88),
                          57: ("f#5", 6, 64, "prob=70")}, 13), length=64)
    s.pattern(1, 4, line({1: ("b4", 2, 80), 3: ("d5", 2, 84), 5: ("a5", 8, 100), 13: ("f#5", 4, 82),
                          17: ("c#5", 2, 76), 19: ("e5", 2, 80), 21: ("b5", 8, 96), 29: ("a5", 4, 78),
                          33: ("a4", 2, 70), 35: ("d5", 2, 74), 37: ("f#5", 12, 90), 49: ("a4", 2, 60), 51: ("d5", 2,
                                  62), 53: ("d6", 12, 72)}, 14), length=64)

    # ---- 2: one HARMONIC voice that holds a note for a bar or two. Locks on empty steps walk along its overtones.
    s.track(2, "plaits", dict(level=0.6, pan=0.42, sendb=0.08, pump=0.45, trim=-8.5),
            dict(model="harmonic", harmonics=0, timbre=0.0, morph=0.42, cutoff=0.6, reso=0.08, decay=1, fxsend=0.5))
    drift = (0.0, 0.03, 0.07, 0.1, 0.13, 0.09, 0.05, 0.02)

    def overtones(notes, depth):
        steps = {}
        for at, pitch, length, vel in notes:
            steps[at] = (pitch, vel, f"gate={length}")
        for i in range(16):
            at = 4 * i + 1
            lock = [f"lock.timbre={drift[i % 8] * depth:.3f}", f"lock.morph={0.42 + 0.05 * math.sin(i * 0.8):.3f}"]
            if at in steps:
                steps[at] = (*steps[at], *lock)
            else:
                steps[at] = ("d4", 80, "active=off", *lock)
        return steps

    s.pattern(2, 1, overtones(((1, "f#3", 32, 70), (33, "e3", 16, 68), (49, "d3", 16, 70)), 0.6), length=64)
    s.pattern(2, 2, overtones(((1, "f#3", 16, 74), (17, "e3", 16, 72), (33, "d3", 16, 74), (49, "e3", 16, 72)), 1),
              length=64)
    s.pattern(2, 3, overtones(((1, "d3", 16, 74), (17, "f#3", 16, 72), (33, "b2", 16, 74), (49, "a2", 16, 76)), 1),
              length=64)
    s.pattern(2, 4, overtones(((1, "g3", 16, 76), (17, "a3", 16, 78), (33, "b3", 16, 82), (49, "e3", 16, 84)), 1.3),
              length=64)

    # ---- 3: the choir
    s.track(3, "soundfont", dict(level=0.68, pan=0.5, sendb=0.06, pump=0.35, trim=-7.5),
            dict(bank=0, preset=0, detune=0.5, stereo=1, cutoff=0.74, reso=0, decay=1,
                 fxsend=0.4), "lantern choir.sf2", choir_font())
    s.pattern(3, 1, swell((("b3", "f#4", "d4", "a4"), ("a3", "e4", "c#4", "b4"), ("a3", "e4", "c#4", "f#4"),
                           ("a3", "f#4", "d4", "c#5"))), length=64)
    s.pattern(3, 2, swell((("b3", "f#4", "d4", "a4"), ("a3", "e4", "d4", "a4"), ("g3", "f#4", "b3", "d4"),
                           ("a3", "e4", "d4", "c#4"))), length=64)
    s.pattern(3, 3, swell((("g3", "d4", "b3", "f#4"), ("a3", "e4", "c#4", "a4"), ("b3", "f#4", "d4", "a4"),
                           ("g3", "e4", "b3", "c#4")), 84), length=64)
    s.pattern(3, 4, swell((("b3", "f#4", "d4", "a4"), ("a3", "e4", "c#4", "b4"), ("a3", "f#4", "e4", "c#5"),
                           ("a3", "d4", "f#4", "a4")), 72), length=64)

    # ---- 4: small lights. Only notes that fit every chord, in 11, 13, 22 and 9 steps.
    s.track(4, "plaits", dict(level=0.6, pan=0.78, sendb=0.46, pump=0.1, trim=5),
            dict(model="wavetable", harmonics=0.143, timbre=0.1, morph=0.857, cutoff=0.7, reso=0.12, decay=0.3,
                 fxsend=0.3))
    s.pattern(4, 1, {1: ("d5", 80, "lock.timbre=0.1"), 3: ("a4", 66), 6: ("e5", 74, "lock.timbre=0.4"),
                     8: ("b4", 62, "prob=70"), 10: ("f#5", 78, "lock.timbre=0.25")}, length=11)
    s.pattern(4, 2, {1: ("f#5", 78), 3: ("e5", 64, "prob=75"), 4: ("a5", 82, "lock.timbre=0.5"), 7: ("e5", 72),
                     9: ("b4", 66), 11: ("d5", 74, "lock.timbre=0.35"), 12: ("a4", 58, "cond=2:2")}, length=13)
    s.pattern(4, 3, {1: ("a5", 74), 4: ("e5", 66), 7: ("b5", 78, "lock.timbre=0.5"), 11: ("a5", 62, "prob=70"),
                     13: ("e5", 70), 16: ("f#5", 74, "ratchet=2"), 20: ("b4", 64)}, length=22)
    s.pattern(4, 4, {1: ("d5", 70), 4: ("a5", 66, "prob=60"), 6: ("f#5", 64), 8: ("d6", 58, "cond=3:4")}, length=9)

    # ---- 5: fireflies. One pattern has a single step that plays once in a while, one has seven and
    # jumps from side to side.
    s.track(5, "plaits", dict(level=0.5, pan=0.5, sendb=0.5, trim=5),
            dict(model="particle", harmonics=0.3, timbre=0.1, morph=0.88, cutoff=0.82, reso=0, decay=0.45, fxsend=0.6))
    s.pattern(5, 1, {1: ("a5", 62, "prob=10", "gate=1")}, length=1)
    s.pattern(5, 2, {1: ("a6", 58, "prob=45", "lock.pan=0"), 3: ("b5", 66, "prob=50", "lock.pan=1",
            "lock.harmonics=0.1"),
                     6: ("e6", 60, "prob=35", "lock.pan=0.15", "lock.morph=0.95")}, length=7)
    s.pattern(5, 3, {1: ("e7", 54, "prob=40", "lock.pan=1"), 2: ("a5", 62, "prob=30", "lock.pan=0",
            "lock.morph=0.94"), 4: ("b6", 52, "prob=40", "lock.pan=0.8")}, length=5)

    # ---- 6: bass, a triangle with its octave below
    s.track(6, "daisy", dict(level=0.8, pan=0.5, trim=-5), dict(shape=0.02, detune=0.12, fold=0.1, sub=0.5,
            cutoff=0.34, reso=0.1, decay=1, fxsend=0))
    s.pattern(6, 1, {1: ("g2", 96, "gate=9"), 11: ("d3", 78, "gate=3"), 15: ("g2", 70, "gate=1.75"),
                     17: ("a2", 96, "gate=9"), 27: ("e3", 78, "gate=3"),
                     33: ("f#2", 96, "gate=9"), 43: ("c#3", 78, "gate=3"), 47: ("a2", 72, "gate=1.75"), 49: ("b2", 98,
                             "gate=9"), 59: ("f#2", 80, "gate=3"), 63: ("a2", 74, "gate=1.75")}, length=64)
    s.pattern(6, 2, {1: ("g2", 96, "gate=9"), 11: ("d3", 78, "gate=3"), 15: ("g2", 70, "gate=1.75"),
                     17: ("f#2", 96, "gate=9"), 27: ("d3", 78, "gate=3"),
                     33: ("e2", 98, "gate=9"), 43: ("b2", 80, "gate=3"), 47: ("e2", 72, "gate=1.75"), 49: ("a2", 98,
                             "gate=9"), 59: ("e2", 80, "gate=3"), 63: ("a2", 74, "gate=1.75", "ratchet=2")}, length=64)
    s.pattern(6, 3, {1: ("e2", 90, "gate=15"), 17: ("f#2", 92, "gate=15"), 33: ("g2", 94, "gate=15"),
                     49: ("a2", 96, "gate=11"), 61: ("a2", 80, "gate=1.75"), 63: ("b2", 84, "gate=1.75")}, length=64)
    s.pattern(6, 4, {1: ("g2", 92, "gate=14"), 17: ("a2", 90, "gate=14"), 33: ("d2", 94, "gate=30")}, length=64)

    # ---- 7: brushes and felt, half asleep
    s.track(7, "sampler", dict(level=0.8, pan=0.5, sendb=0.1, trim=-1.5),
            dict(start=0, end=1, slices=8, pitch=0, cutoff=0.8, reso=0.05, decay=1, fxsend=0.1),
            "lantern kit.wav", lantern_kit())
    feel = human(7, 6)
    hats = {n: (HAT, feel(70 if n % 4 == 3 else 48)) for n in (3, 7, 8, 10, 15, 16)}
    first = {**hats, 1: (FELT, 104), 5: (TAP, 82), 11: (FELT, 92), 13: (TAP, 88)}
    second = {**hats, 1: (FELT, 104), 4: (FELT, 66, "prob=60"), 5: (TAP, 82), 9: (HISS, 60), 11: (FELT, 94),
              12: (KNOCK, 58, "cond=2:2"), 13: (TAP, 90), 14: (TAP, 44, "ratchet=2")}
    s.pattern(7, 1, {1: (FELT, 96), 9: (HISS, 58), 11: (FELT, 84), 13: (KNOCK, 72), 16: (HISS, 50, "prob=60")})
    s.pattern(7, 2, {**first, **{16 + n: v for n, v in second.items()}}, length=32)
    s.pattern(7, 3, {**first, 6: (KNOCK, 50, "prob=50"), 9: (SWISH, 74), **{16 + n: v for n, v in second.items()},
                     25: (SWISH, 78), 30: (TOM, 70, "cond=1:2"), 32: (TOM, 80, "cond=1:2")}, length=32)
    s.pattern(7, 4, {1: (DUST, 60, "prob=60"), 4: (DUST, 44, "prob=40"), 9: (SWISH, 56), 12: (DUST, 54, "prob=50"),
                     17: (DUST, 60, "prob=40"), 19: (HISS, 44)}, length=19)

    # ---- 8: nylon guitar. Answers the bell, then has the tune to itself in the bridge.
    s.track(8, "soundfont", dict(level=0.74, pan=0.24, sendb=0.18, pump=0.08, trim=6.5),
            dict(bank=0, preset=0, detune=0.5, stereo=1, cutoff=0.86, reso=0, decay=1, fxsend=0.22),
            "lantern nylon.sf2", nylon_font())
    s.pattern(8, 1, line({7: ("d4", 2, 70), 8: ("f#4", 2, 72), 9: ("a4", 3, 80), 12: ("f#4", 2, 66),
                          23: ("c#4", 2, 70), 24: ("e4", 2, 72), 25: ("a4", 3, 80), 28: ("e4", 2, 66),
                          39: ("a3", 2, 70), 40: ("c#4", 2, 72), 41: ("f#4", 3, 80), 44: ("c#4", 2, 66), 51: ("b3", 2,
                                  68), 53: ("d4", 2, 70), 55: ("f#4", 2, 76), 57: ("c#5", 4, 82), 61: ("a4", 3, 72)},
                          81), length=64)
    s.pattern(8, 2, line({1: ("g3", 2, 84), 3: ("b3", 2, 88), 5: ("f#4", 7, 104), 13: ("d4", 3, 86),
                          17: ("a3", 2, 84), 19: ("c#4", 2, 90), 21: ("a4", 7, 108), 29: ("e4", 3, 88),
                          33: ("b3", 2, 86), 35: ("d4", 2, 92), 37: ("b4", 7, 112), 45: ("a4", 2, 94), 47: ("f#4", 2,
                                  86), 49: ("g4", 3, 96), 52: ("f#4", 1, 78), 53: ("e4", 8, 100), 61: ("a4", 2, 80),
                          63: ("c#5", 2, 86)}, 82), length=64)
    s.pattern(8, 3, line({1: ("g3", 2, 78), 3: ("d4", 2, 68), 5: ("f#4", 2, 72), 7: ("a4", 2, 78), 9: ("d4", 2, 66),
                          11: ("f#4", 2, 70), 13: ("b4", 3, 82), 17: ("f#3", 2, 78), 19: ("d4", 2, 68),
                          21: ("a4", 2, 74), 23: ("d4", 2, 66), 25: ("e4", 2, 70), 27: ("f#4", 2, 72), 29: ("a4", 3,
                                  80), 33: ("e3", 2, 80), 35: ("b3", 2, 68), 37: ("g4", 2, 76), 39: ("b3", 2, 66),
                          41: ("d4", 2, 70), 43: ("f#4", 2, 74),
                          45: ("b4", 3, 82), 49: ("a3", 2, 80), 51: ("e4", 2, 70), 53: ("a4", 2, 74), 55: ("c#5", 2,
                                  82), 57: ("e4", 2, 68), 59: ("a4", 2, 74), 61: ("e5", 3, 86)}, 83), length=64)
    s.pattern(8, 4, line({9: ("b3", 3, 62), 12: ("d4", 3, 60), 25: ("c#4", 3, 60), 28: ("e4", 3, 58),
                          33: ("d3", 2, 74), 35: ("a3", 2, 66), 37: ("d4", 2, 66), 39: ("e4", 2, 64),
    41: ("f#4", 2, 64), 43: ("a4", 2, 62), 45: ("c#5", 3, 62),
                          49: ("d3", 14, 76), 57: ("a4", 7, 54)}, 84), length=64)

    #        bell harm choir lights flies bass kit nylon
    s.scene(4, (3, 1, 1, 1, 2, 1, 4, 1), muted="3,4,6,8")
    s.scene(4, (1, 1, 1, 1, 1, 1, 1, 1), muted="6,8")
    s.scene(4, (2, 2, 2, 1, 2, 2, 1, 1), muted="8")
    s.scene(4, (1, 1, 1, 2, 1, 1, 2, 1))
    s.scene(4, (2, 2, 2, 2, 2, 2, 3, 3))
    s.scene(4, (3, 4, 3, 3, 3, 3, 4, 2), muted="1")
    s.scene(4, (1, 1, 1, 2, 2, 1, 3, 1))
    s.scene(4, (4, 3, 4, 4, 3, 4, 4, 4))
    return s
