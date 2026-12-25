"""Kite Season: liquid drum and bass at 174, G minor, with a rougher second bass in the middle.

The break is one computed bar in 16 slices, so a step can play any part of it at any pitch. The hook is a computed
voice, played like a keyboard. Clouds STRETCH plays the pad and the voice an octave higher.
"""
import math

from demo_songs.a_concrete_halo import dx7_voice
from demo_songs.a_glitter_tax import FULL, Tape, bars, table, turn, wave_file
from make_demos import KICK, SNARE, Song

BPM = 174

KITE_KEYS = dx7_voice("KITE KEYS", 5, 4, (
    (1, 99, (99, 38, 26, 48), (99, 78, 0, 0), 0, 2), (14, 56, (99, 70, 40, 50), (99, 30, 0, 0), 0, 6),
    (1, 94, (99, 40, 28, 48), (99, 76, 0, 0), 3, 2), (1, 72, (99, 45, 30, 48), (99, 60, 0, 0), 0, 5),
    (2, 78, (99, 50, 32, 50), (99, 60, 0, 0), -3, 3), (3, 60, (99, 55, 36, 50), (99, 40, 0, 0), 0, 6)))


def breakbeat():
    """One bar. Slice N of 16 is step N: kicks on 1, 3 and 11, the snare on 5 and 13, and quiet hits between them."""
    rate, step = 48000, 60 / BPM / 4
    tape = Tape(16 * step, rate)
    tape.out = [0.0] * (len(tape.out) // 16 * 16)
    drum = table(((1, 1.0), (2, 0.12)))
    for s, level in ((1, 1.0), (3, 0.55), (11, 0.95)):
        at = (s - 1) * step
        for part in range(12):  # the pitch falls in small stairs, too fast to hear them
            tape.tone(at + 0.006 * part, 0.0075 if part < 11 else 0.12, 58 + 95 * math.exp(-part / 2.6), drum,
                      0.85 * level * math.exp(-part / 14), 0.0006, 0 if part < 11 else 22, 0.0015)
        tape.noise(at, 0.012, 1.2 * level, 420, 1500, 7000, s)
    for s, level in ((5, 1.0), (8, 0.30), (10, 0.42), (13, 1.0), (16, 0.34)):
        at = (s - 1) * step + (0.004 if level < 0.5 else 0)
        for hz, tone, fall in ((186, 0.42, 26), (331, 0.24, 34), (478, 0.10, 44)):
            tape.tone(at, 0.16, hz, drum, tone * level, 0.0008, fall)
        tape.noise(at, 0.21, 1.15 * level, 21 if level > 0.5 else 38, 1100, 9500, 20 + s)
        tape.noise(at, 0.03, 0.9 * level, 160, 3500, 15000, 40 + s)
    metal = table([(k, 1 / math.sqrt(k)) for k in (3, 4, 7, 9, 13, 16, 19, 23, 27)])
    for s in range(1, 17):
        level = 0.9 if s % 4 == 1 else 0.75 if s % 2 else 0.32
        late = 0.007 if s % 2 == 0 else 0.0
        tape.noise((s - 1) * step + late, 0.09, 0.55 * level, 62 if s % 4 != 3 else 26, 6500, 19000, 60 + s)
        tape.tone((s - 1) * step + late, 0.05, 611, metal, 0.018 * level, 0.0005, 60)
    # The room: four echoes that repeat, which is enough at this speed.
    out, wet = tape.out, [0.0] * len(tape.out)
    for delay, keep in ((1423, 0.60), (1867, 0.56), (2311, 0.52), (2903, 0.47)):
        line, low = [0.0] * delay, 0.0
        for turn_ in range(2):  # twice, so that the end of the bar rings into its start
            for n, x in enumerate(out):
                y = line[n % delay]
                low += 0.45 * (y - low)
                line[n % delay] = x + keep * low
                if turn_:
                    wet[n] += 0.25 * y
    out = [math.tanh(1.5 * (x + 0.16 * w)) for x, w in zip(out, wet)]
    for _ in range(2):  # Nothing below 90 Hz: the clean kick and the bass have that to themselves.
        low = 0.0
        for turn_ in range(2):
            thin = []
            for x in out:
                low += (1 - math.exp(-2 * math.pi * 90 / rate)) * (x - low)
                thin.append(x - low)
        out = thin
    return wave_file(out, rate, 0.9)


def voice():
    """"Ooh" that opens to "ah", on C. Note 48 plays it as it is, so the notes below are two octaves lower than they sound."""
    rate, seconds, f0 = 32000, 1.15, 523.251
    frames = int(rate * seconds)
    closed, opened = ((430, 1.0, 130), (900, 0.45, 160), (2750, 0.10, 260), (3700, 0.05, 300)), ((860, 1.0, 190),
        (1330, 0.75, 210), (2850, 0.30, 280), (3900, 0.16, 350))
    size = 4096
    sine = [math.sin(2 * math.pi * n / size) for n in range(size)]
    gain = lambda hz, formants: sum(a * math.exp(-0.5 * ((hz - f) / w) ** 2) for f, a, w in formants) + 0.015
    partials = [(k, gain(k * f0, closed) / k ** 0.25, gain(k * f0, opened) / k ** 0.25) for k in range(1, 12)]
    out = [0.0] * frames
    for cents, level in ((0, 1.0), (-8, 0.55), (9, 0.55)):
        phase = 0.31 * abs(cents)
        for n in range(frames):
            t = n / rate
            bend = cents - 60 * math.exp(-t * 38) + 24 * min(1.0,
                max(0.0, (t - 0.18) / 0.3)) * sine[int(t * 5.6 * size) % size]
            phase += f0 * 2 ** (bend / 1200) / rate
            wide = min(1.0, t / 0.13)
            at = phase * size
            v = 0.0
            for k, a, b in partials:
                v += (a + (b - a) * wide) * sine[int(k * at) % size]
            out[n] += level * v
    breath = Tape(seconds, rate)
    breath.noise(0, seconds, 0.7, 2.2, 2500, 7000, 5, attack=0.02)
    for n in range(frames):
        t = n / rate
        out[n] = (out[n] + breath.out[n]) * min(1.0, t / 0.018,
                                                (seconds - t) / 0.12) * (0.72 + 0.28 * math.exp(-t * 7))
    return wave_file(out, rate)


def song():
    s = Song("Kite Season", BPM, 0.06, "g", "minor")
    s.fx(clouds_mode="stretch", clouds_position=0.25, clouds_size=0.62, clouds_density=0.62, clouds_texture=0.56,
         clouds_pitch=12,
         clouds_feedback=0.28, clouds_reverb=0.68, clouds_level=0.72)
    s.fx(delay_time="1/8d", delay_feedback=0.44, delay_tone=0.33, delay_width=1, delay_level=0.64,
         delay_toclouds=0.18)
    s.fx(pump_source=2, pump_release=0.36)
    s.head += ["macro 1 value=0 cutoff=1:-0.55 level=2:-0.6 fxsend=4:0.4 sendb=6:0.4",
               "macro 2 value=0 fold=3:0.5 detune=3:0.3 harmonics=8:-0.5 reso=3:0.35"]

    # ---- The break. Note 36 is slice 1.
    s.track(1, "sampler", dict(level=0.80, sendb=0.0, pump=0.1, pattern=4),
            dict(start=0, end=1, slices=16, pitch=0, cutoff=0.97, reso=0.05, decay=1, fxsend=0.02), "break 174.wav",
            breakbeat())
    straight = {n: (35 + n, 108) for n in range(1, 17)}
    s.pattern(1, 1, straight)
    part = lambda order: {n + 1: (36 + k, 108) for n, k in enumerate(order) if k is not None}
    up, down = "lock.pitch=3", "lock.pitch=-4"
    s.pattern(1, 2, bars(straight, {**part((0, 1, 2, 3, 4, 5, 10, 11, 4, 9, 10, 11, 12, 13, 12, 15)),
                                    9: (40, 96, up)},
                         {**straight, 7: (46, 104), 8: (47, 90), 15: (40, 92, "lock.pitch=5"),
                          16: (40, 84, "lock.pitch=7")},
                         {**part((0, 1, 2, 3, 4, 5, 6, 4, 0, 9, 10, 4, 12, None, None, None)), 8: (40, 96, down),
                          12: (40, 100, "ratchet=2"),
                          14: (40, 100, "ratchet=3", up), 15: (40, 104, "ratchet=4", "lock.pitch=5"),
                          16: (48, 112, "lock.start=0.2")}), length=64)
    s.pattern(1, 3, bars({**straight, 7: (36, 104), 8: (40, 88, "lock.pan=0.3"), 15: (43, 90, "ratchet=2")},
                         {**part((0, 1, 10, 3, 4, 7, 10, 0, 9, 9, 10, 11, 12, 12, 7, 15)),
                          3: (46, 100, "lock.pitch=2"), 9: (45, 92, "ratchet=2"), 14: (48, 80, "lock.pan=0.7")},
                         {**straight, 4: (40, 78, "lock.pan=0.7", up), 10: (40, 88, down),
                          12: (45, 90, "ratchet=3", "cond=2:2"), 16: (40, 84, "lock.start=0.5", "lock.end=0.75")},
                         {**part((4, None, 4, None, 0, 1, 4, 15, 10, 11, 4, None, 12, None, 4, None)),
                          1: (38, 110, "lock.slices=8"), 3: (38, 100, "lock.slices=8", "lock.pitch=-2"),
                          11: (40, 104, "ratchet=2", up), 12: (40, 104, "ratchet=2", "lock.pitch=5"),
                          15: (40, 108, "ratchet=4", "lock.pitch=7"), 16: (40, 112, "ratchet=4", "lock.pitch=12")}),
              length=64)
    # The filter opens from step to step for four bars.
    s.pattern(1, 4, {n + 1: (36 + n % 16, 100, f"lock.cutoff={0.30 + 0.42 * n / 63:.3f}", "lock.reso=0.35")
                     for n in range(64) if n % 16 not in (3, 9, 15)}, length=64)

    # ---- Kick and snare again, clean, under the break. They also work the pump.
    s.track(2, "drum", dict(level=0.83), dict(tune=0.56, length=0.24, punch=0.85, noise=0.55, cutoff=1, reso=0,
                                              decay=0.5, fxsend=0.02))
    two = {1: (KICK, 124), 5: (SNARE, 118), 11: (KICK, 116), 13: (SNARE, 122)}
    s.pattern(2, 1, two)
    s.pattern(2, 2, bars(two, {**two, 8: (KICK, 96)}, two, {**two, 3: (KICK, 92), 16: (KICK, 96, "cond=2:2")}),
              length=64)
    s.pattern(2, 3, {at: (n, v, "lock.level=0.7") for at, n, v in ((1, KICK, 118), (9, SNARE, 100), (17, KICK, 118),
        (23, KICK, 96), (25, SNARE, 104))}, length=32)
    roll = {}
    for n in range(60):
        if n % 8 == 4 or (n >= 32 and n % 4 == 0) or (n >= 48 and n % 2 == 0):
            roll[n + 1] = (SNARE, 64 + n, "cond=1:2", f"lock.level={0.40 + 0.24 * n / 60:.3f}",
                           f"lock.tune={0.46 + 0.14 * n / 60:.3f}")
    roll[59] = (SNARE, 122, "cond=1:2", "ratchet=4", "lock.level=0.62", "lock.tune=0.64")
    s.pattern(2, 4, roll, length=64)

    # ---- The bass: two saws that beat against each other. Steps without notes move its filter while it holds.
    s.track(3, "daisy", dict(level=0.80, pump=0.6, pattern=4),
            dict(shape=0.33, detune=0.66, fold=0.0, sub=0.38, cutoff=0.40, reso=0.22, decay=1, fxsend=0))
    def moving(line, low, high):
        out = {at: (*step, f"lock.cutoff={high}") for at, step in line.items()}
        for at in range(1, 65):
            if at not in out and at % 2 == 1:
                before = max(k for k in line if k < at)
                out[at] = turn(line[before][0], f"cutoff={max(low, high - 0.035 * (at - before)):.3f}")
        return out
    root = lambda n, *rest: {1: (n, 112, "gate=5.5"), 8: (n, 100, "gate=2.5"),
                             **{at: (m, 104, f"gate={g}") for at, m, g in rest}}
    s.pattern(3, 1, moving(bars(root("d#2", (11, "a#2", 1.5), (13, "g2", 1.8), (15, "d2", 1.5)),
                                root("f2", (11, "c3", 1.5), (13, "a2", 1.8), (15, "f2", 1.5)),
                                root("g2", (11, "d3", 1.5), (13, "a#2", 1.8), (15, "f2", 1.5)),
                                root("d2", (11, "a2", 1.5), (13, "f2", 1.8), (15, "d2", 1.5))), 0.28, 0.46),
              length=64)
    s.pattern(3, 2, moving(bars({1: ("c2", 114, "gate=3"), 5: ("c3", 96, "gate=1"), 7: ("c2", 104, "gate=2")},
                                {1: ("d2", 114, "gate=3"), 5: ("d3", 96, "gate=1"), 7: ("d2", 104, "gate=2")},
                                {1: ("d#2", 114, "gate=3"), 5: ("d#3", 96, "gate=1"), 7: ("d#2", 104, "gate=2")},
                                {1: ("f2", 114, "gate=3"), 5: ("f3", 96, "gate=1"), 7: ("f2", 104, "gate=2")}), 0.28,
                           0.44), length=64)
    s.pattern(3, 3, moving(bars({**root("d#2", (11, "a#2", 1.5), (13, "g2", 1.0), (14, "a#2", 1.0)),
                                 16: ("d#3", 100, "gate=0.8")},
                                root("f2", (11, "c3", 1.0), (12, "a2", 1.0), (13, "c3", 1.8), (15, "f2", 1.5)),
                                {**root("g2", (11, "d3", 1.5), (13, "a#2", 1.0), (14, "g2", 1.0)),
                                 16: ("g3", 100, "gate=0.8")},
                                {**root("d2", (11, "f2", 1.0), (12, "a2", 1.0), (13, "c3", 1.8)),
                                 15: ("d2", 108, "ratchet=2"), 16: ("d2", 108, "ratchet=2")}), 0.30, 0.52), length=64)
    s.pattern(3, 4, {at: (n, 100, f"gate={g}", "lock.level=0.68") for at, n,
                     g in ((1, "d#2", 14), (17, "f2", 14), (33, "g2", 14), (49, "d2", 11))}, length=64)

    # ---- Chords from the string machine. A step plays one key, and HARMONICS picks the chord on it.
    s.track(4, "plaits", dict(level=0.77, sendb=0.0, pump=0.55, trim=-8),
            dict(model="strings", harmonics=0.758, timbre=0.28, morph=0.2, cutoff=0.72, reso=0.05, decay=1, fxsend=0.4))
    kinds = ("oct", "5", "sus4", "m", "m7", "m9", "m11", "69", "M9", "M7", "M")
    def chord(n, kind, vel, gate, *locks):
        place = (kinds.index(kind) + 0.5) / 11.22  # the middle of its part of the knob
        return (n, vel, f"gate={gate}", f"lock.harmonics={place:.3f}", *(f"lock.{lock}" for lock in locks))
    first = (("d#3", "M9"), ("f3", "69"), ("g3", "m9"), ("d3", "m7"))
    others = (("c3", "m9"), ("d3", "m7"), ("d#3", "M9"), ("f3", "sus4"))
    def opening(each, low, high):
        """A chord for a whole bar, and a filter that opens over all four of them."""
        at = lambda n: f"cutoff={low + (high - low) * n / 63:.3f}"
        out = {n + 1: turn(each[n // 16][0], at(n)) for n in range(0, 64, 2)}
        return {**out, **{16 * b + 1: chord(*one, 92, 15.5, at(16 * b)) for b, one in enumerate(each)}}
    s.pattern(4, 1, opening(first, 0.52, 0.74), length=64)
    s.pattern(4, 2, bars(*({1: chord(*one, 104, 5, "timbre=0.4"), 7: chord(*one, 92, 3, "timbre=0.34"),
                            11: chord(*one, 98, 5.5, "timbre=0.4")} for one in others)), length=64)
    s.pattern(4, 3, bars(*({1: chord(*one, 104, 9.5), 11: chord(*one, 96, 5.5, "timbre=0.4", "morph=0.32")}
                           for one in first)), length=64)
    s.pattern(4, 4, opening(others, 0.46, 0.84), length=64)

    s.track(5, "dx7", dict(level=0.88, pan=0.36, sendb=0.30, pump=0.25),
            dict(algo=5, ratio=0.5, index=0.5, feedback=4, cutoff=0.86, reso=0, decay=0.5, fxsend=0.12))
    s.body.append("patch 5 dx7=" + KITE_KEYS)
    keys = lambda a, b, c, d: {3: (a, 84), 6: (b, 92, FULL), 8: (c, 74), 11: (d, 90, FULL), 14: (b, 80, FULL)}
    s.pattern(5, 1, bars(keys("a#4", "d5", "f5", "g5"), keys("a4", "c5", "f5", "g5"), keys("a#4", "d5", "f5", "a5"),
                         keys("a4", "c5", "f5", "g5")), length=64)
    s.pattern(5, 2, bars(*({**keys(*k), 1: (low, 88, FULL), 16: (k[2], 70, "prob=60")} for low,
                           k in (("g4", ("a#4", "d5", "f5", "g5")), ("f4", ("a4", "c5", "f5", "g5")),
                                 ("g4", ("a#4", "d5", "f5", "a5")), ("f4", ("a4", "c5", "f5", "g5"))))), length=64)
    s.pattern(5, 3, bars(*({n + 1: (k[(n * 3) % 4] if n % 2 == 0 else k[(n * 3 + 1) % 4], 62 + 8 * (n % 4 == 0) + n,
                                    "prob=90") for n in range(0, 16, 2)}
                           for k in (("c5", "d#5", "a#4", "g5"), ("d5", "f5", "a4", "a5"), ("d#5", "g5", "a#4", "f5"),
                                     ("f5", "a5", "c5", "g5")))), length=64)
    s.pattern(5, 4, bars({3: ("d#5", 90), 6: ("g5", 84), 11: ("d#5", 86), 14: ("a#4", 80)},
                         {3: ("f5", 90), 6: ("a5", 84), 11: ("f5", 86), 14: ("c5", 80)},
                         {3: ("g5", 90), 6: ("a#5", 84), 11: ("g5", 86), 14: ("d5", 80)},
                         {3: ("a5", 90), 6: ("c6", 84), 11: ("a5", 86), 14: ("f5", 88, "ratchet=2")}), length=64)

    # ---- The hook. It sounds two octaves above these notes.
    s.track(6, "sampler", dict(level=0.59, pan=0.5, sendb=0.30, pump=0.15, pattern=3),
            dict(start=0, end=1, slices=1, pitch=0, cutoff=0.9, reso=0.08, decay=1, fxsend=0.26), "kite voice.wav",
            voice())
    sing = lambda *notes: {at: (n, v, f"gate={g}") for at, n, g, v in notes}
    hook = bars(sing((1, "g2", 2.7, 112), (4, "a#2", 2.7, 104), (7, "d3", 3.7, 116), (11, "c3", 1.8, 98),
                     (13, "a#2", 3.5, 104)),
                sing((1, "a2", 2.7, 112), (4, "c3", 2.7, 104), (7, "d3", 5.5, 114), (13, "f3", 3.5, 116)),
                sing((1, "d3", 5.5, 116), (7, "a#2", 3.7, 106), (11, "a2", 1.8, 98), (13, "g2", 3.5, 106)),
                sing((1, "f2", 2.7, 110), (4, "a2", 2.7, 104), (7, "c3", 3.7, 112), (11, "a2", 1.8, 98),
                     (13, "a2", 3.5, 100)))
    s.pattern(6, 1, hook, length=64)
    stutter = dict(hook)
    stutter.update({1: ("g2", 112, "ratchet=2"), 2: ("g2", 100), 3: ("a#2", 96), 11: ("c3", 104, "ratchet=2"),
                    27: ("f3", 96), 28: ("g3", 104, FULL), 29: ("f3", 114, "gate=3.5"),
                    33: ("d3", 116, "gate=2.5"), 36: ("d3", 104), 37: ("f3", 108, "gate=1.8"),
                    59: ("a2", 104, "ratchet=3", "lock.start=0.08"), 63: ("f2", 92, "gate=1.5", "cond=2:2")})
    s.pattern(6, 2, stutter, length=64)
    s.pattern(6, 3, bars(sing((1, "a#2", 7, 96), (9, "g2", 6, 88)), sing((1, "a2", 7, 94), (9, "c3", 6, 92)),
                         sing((1, "a#2", 7, 98), (9, "d3", 6, 96)), sing((1, "c3", 7, 96), (9, "a2", 5, 90))),
              length=64)
    s.pattern(6, 4, bars(sing((1, "g3", 3.5, 112), (5, "f3", 1.8, 104), (7, "d#3", 3.5, 108), (11, "d3", 1.8, 100),
                              (13, "c3", 3.5, 104)), sing((1, "a2", 3.5, 108), (5, "c3", 1.8, 104),
                                  (7, "d3", 5, 110)),
                         sing((1, "a#2", 3.5, 110), (5, "c3", 1.8, 104), (7, "d3", 3.5, 112), (11, "f3", 1.8, 106),
                              (13, "g3", 3.5, 114)), sing((1, "a3", 5.5, 114), (7, "g3", 1.8, 104),
                                  (9, "f3", 3.5, 108), (13, "c3", 3.5, 104))), length=64)

    # ---- Three more Plaits models on one track: every step can lock another MODEL.
    s.track(7, "plaits", dict(level=0.88, pan=0.62, pump=0.1, pattern=4),
            dict(model="hihat", harmonics=0.5, timbre=0.8, morph=0.18, cutoff=1, reso=0, decay=0.2, fxsend=0.03))
    shake = lambda v: (110, v, "lock.model=noise", "lock.morph=0.05", "lock.decay=0.08", "lock.timbre=1")
    s.pattern(7, 1, {n: (62, 92 if n % 4 == 3 else 66) for n in range(1, 17, 2)})
    s.pattern(7, 2, {**{n: (62, 96 if n % 4 == 3 else 72) for n in range(1, 17, 2)}, 3: (62, 104, "lock.morph=0.5"),
                     11: (62, 104, "lock.morph=0.5"), 6: shake(84), 10: shake(72), 14: shake(90), 16: shake(66)})
    ping = lambda n, v: (n, v, "lock.model=particle", "lock.decay=0.3", "lock.morph=0.6", "lock.level=0.92",
                         "prob=70")
    s.pattern(7, 3, {**{n: (62, 100 if n % 4 == 3 else 76) for n in range(1, 33, 2)},
                     **{n: (62, 108, "lock.morph=0.55") for n in (3, 11, 19, 27)},
                     **{n: shake(82) for n in (6, 10, 14, 22, 26, 30)},
                     8: (62, 80, "ratchet=2"), 16: ping("d6", 90), 24: (62, 80, "ratchet=3"), 32: ping("g6", 90)},
              length=32)
    s.pattern(7, 4, {4: ping("g6", 84), 9: ping("d6", 76), 12: ping("a#6", 80), 15: ping("f6", 76)}, length=20)

    # ---- The other bass, and with other models the riser and the crash.
    s.track(8, "plaits", dict(level=0.70, sendb=0.08, pump=0.45),
            dict(model="waveshaper", harmonics=0.82, timbre=0.55, morph=0.7, cutoff=0.7, reso=0.3, decay=0.4,
                 fxsend=0.06))
    crash = (102, 124, "gate=14", "lock.model=noise", "lock.morph=0.04", "lock.level=1", "lock.decay=0.8")
    s.pattern(8, 1, {1: crash}, length=64)
    rise = {n + 1: turn("g3", "model=swarm", "decay=1", f"cutoff={0.25 + 0.5 * n / 59:.3f}",
                        f"level={0.22 + 0.36 * n / 59:.3f}") for n in range(1, 60)}
    rise[1] = ("g3", 100, "gate=60", "cond=1:2", "lock.model=swarm", "lock.decay=1", "lock.cutoff=0.25",
               "lock.level=0.22")
    s.pattern(8, 2, rise, length=64)
    growl = lambda n, *spec: {at: (n, v, f"gate={g}", f"lock.timbre={t}", f"lock.cutoff={c}") for at, v, g, t,
                              c in spec}
    talk = ((9, 112, 0.9, 0.35, 0.6), (10, 100, 0.9, 0.7, 0.75), (12, 112, 1.8, 0.9, 0.62), (15, 108, 0.9, 0.5, 0.8),
            (16, 100, 0.8, 0.8, 0.66))
    s.pattern(8, 3, bars(growl("c3", *talk), growl("d3", *talk), growl("d#3", *talk),
                         {**growl("f3", *talk), 14: ("f3", 110, "ratchet=3", "lock.timbre=0.6", "lock.cutoff=0.8")}),
              length=64)
    s.pattern(8, 4, bars({1: crash}, growl("f3", (15, 110, 0.9, 0.6, 0.78), (16, 104, 0.8, 0.9, 0.7)), {},
                         growl("d3", (11, 108, 0.9, 0.4, 0.7), (12, 112, 0.9, 0.8, 0.8), (14, 112, 1.6, 0.9, 0.62),
                               (16, 110, 0.8, 0.6, 0.85))), length=64)

    #        T1 T2 T3 T4 T5 T6 T7 T8
    s.scene(8, (4, 1, 4, 1, 1, 3, 4, 1), muted="2,3")
    s.scene(8, (4, 3, 4, 3, 1, 1, 1, 1))
    s.scene(4, (4, 4, 4, 1, 1, 2, 2, 2), muted="3")
    s.scene(16, (1, 1, 1, 3, 2, 1, 2, 1))
    s.scene(8, (2, 2, 2, 2, 4, 4, 3, 3))
    s.scene(8, (4, 4, 4, 4, 3, 4, 4, 2), muted="1,3")
    s.scene(16, (3, 2, 3, 3, 2, 2, 3, 4))
    s.scene(4, (4, 1, 4, 1, 1, 3, 4, 1), muted="2,3")
    return s
