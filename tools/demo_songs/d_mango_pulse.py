"""Mango Pulse: reggaeton pop at 94, B minor.

The hook is six notes in the rhythm of the snare (3 + 3 + 2), on a steel pan that is computed here, with a sung "oh" and
"eh" a third below it in the chorus. The kick is DAISY DRUM and pumps everything else. Plaits plays the bass (HARMONIC),
the stabs (CHORD), an arpeggio in 12, 10 and 7 steps (WAVETABLE), and on track 8 two instruments at once: a marimba
(MODAL) and a spray of drops (PARTICLE) that steps choose with a lock on MODEL. Clouds in STRETCH puts a dark copy of
the stabs and the voice an octave below.
"""
import math

from demo_songs.d_veranda_season import (ATTACK, DECAY, RELEASE, SUSTAIN, VIB_DELAY, VIB_PITCH, VIB_RATE, Demo, cents,
                                         font,
                                         human, hz, level, line, note, shake, slices, struck)

MOD_PITCH, MOD_ATTACK, MOD_DECAY, MOD_SUSTAIN = 7, 26, 28, 29

SNARE, TIMBAL, TIMBAL_LOW, CLAP, GUIRO, SCRATCH, SHAKER, BLOCK, CRASH, STICK = range(36, 46)


def street_kit():
    rate, seconds = 32000, 0.4
    count = int(seconds * rate)
    mix = lambda *parts: [sum(v) for v in zip(*parts)]

    def ticks(length, slow, fast):
        """When the stick meets the next notch of the guiro."""
        t = 0.0
        while t < length:
            yield t
            t += 1 / (slow + (fast - slow) * t / length)

    def guiro(length, slow, fast):
        out = [0.0] * count
        tick = struck(rate, 0.02, ((2350, 1.0, 330), (3900, 0.6, 420), (1180, 0.4, 300)), 0.6, 600, 31, bright=0.8)
        for i, t in enumerate(ticks(length, slow, fast)):
            start = int(t * rate)
            loud = 0.45 + 0.55 * t / length
            for n in range(min(len(tick), count - start)):
                out[start + n] += loud * tick[n]
        return out

    def clap():
        out = [0.0] * count
        burst = struck(rate, seconds, ((1100, 0.05, 60),), 1.0, 26, 33, bright=0.55)
        tight = struck(rate, 0.02, ((1100, 0.05, 60),), 1.0, 280, 34, bright=0.55)
        for delay in (0.0, 0.010, 0.021):
            for n, v in enumerate(tight):
                out[int(delay * rate) + n] += v
        for n in range(count - int(0.03 * rate)):
            out[int(0.03 * rate) + n] += 0.55 * burst[n]
        low = 0.0
        for n in range(count):  # a high-pass, so it does not thump
            low += 0.12 * (out[n] - low)
            out[n] -= low
        return out

    return slices([
        level(1.00, mix(struck(rate, seconds, ((232, 1.0, 24), (418, 0.5, 36), (640, 0.25, 50)), 1.1, 30, 30,
                               glide=0.25, glide_fall=90, bright=0.7),
                        shake(rate, seconds, 35, 0.002, 34, 0))),
        level(0.86, struck(rate, seconds, ((392, 1.0, 11), (611, 0.6, 15), (905, 0.4, 19), (1490, 0.25, 28)), 0.5, 90,
                           36, glide=0.04)),
        level(0.92, struck(rate, seconds, ((294, 1.0, 9), (458, 0.6, 13), (690, 0.4, 17), (1120, 0.25, 26)), 0.5, 90,
                           37, glide=0.04)),
        level(0.78, clap()),
        level(0.44, guiro(0.33, 42, 78)),
        level(0.40, guiro(0.07, 95, 110)),
        level(0.34, shake(rate, seconds, 38, 0.012, 34, 1)),
        level(0.56, struck(rate, seconds, ((1046, 1.0, 38), (1570, 0.45, 55), (2620, 0.2, 90)), 0.2, 300, 39)),
        level(0.50, struck(rate, seconds, ((3410, 0.12, 5), (4730, 0.10, 6), (6120, 0.10, 7), (8800, 0.06, 9)), 1.0,
                           7, 40, bright=0.95)),
        level(0.52, struck(rate, seconds, ((1720, 0.8, 95), (815, 0.6, 70)), 0.5, 320, 41)),
    ], seconds, rate)


def pan_font():
    """A steel pan: the octave of a note is hammered into the same dent, and it swells after the stroke."""
    rate = 32000
    zones = []
    for i, (low, high, root) in enumerate(((0, 73, "a4"), (74, 79, "e5"), (80, 127, "b5"))):
        freq, count = hz(root), int(0.95 * rate)
        partials = ((1.0, 1.0, 6.5, 0.002), (2.003, 0.75, 5.5, 0.022), (3.01, 0.26, 9.0, 0.012),
                    (4.02, 0.30, 11.0, 0.006),
                    (5.38, 0.07, 22.0, 0.001), (6.05, 0.06, 26.0, 0.001))
        out = [0.0] * count
        for ratio, loud, fall, rise in partials:
            w = 2 * math.pi * freq * ratio / rate
            for n in range(count):
                t = n / rate
                shape = (1 - math.exp(-t / rise)) * math.exp(-t * fall)
                out[n] += loud * shape * math.sin(w * n + 0.25 * math.exp(-t * 60))
        tap = struck(rate, 0.05, ((1900, 0.4, 160),), 0.5, 200, 50 + i)
        for n, v in enumerate(tap):
            out[n] += 0.22 * v
        for n in range(1200):
            out[count - 1 - n] *= n / 1200
        zones.append((low, high, note(root), out, rate, None, {RELEASE: cents(0.7)}))
    return font([("Mango Pan", zones)])


VOWELS = {  # formants: Hz, width, level
    "Oh": ((430, 90, 1.0), (820, 110, 0.55), (2650, 200, 0.10), (3300, 260, 0.05)),
    "Eh": ((560, 90, 1.0), (1780, 160, 0.42), (2540, 200, 0.26), (3450, 260, 0.08))}


def voice_font():
    rate = 24000
    presets = []
    for vowel, formants in VOWELS.items():
        zones = []
        for low, high, root in ((0, 63, 61), (64, 68, 66), (69, 72, 70), (73, 127, 75)):
            freq, periods = hz(root), 24
            size = round(periods * rate / freq)
            voice = []
            for k in range(1, int(4600 / freq) + 1):
                f = k * freq
                form = sum(v / (1 + ((f - at) / wide) ** 2) for at, wide, v in formants)
                voice.append((k, (form + (0.35 if k == 1 else 0)) / k ** 0.25))
            wave = [sum(v * math.sin(2 * math.pi * k * periods * n / size + 0.35 * k * k) for k,
                        v in voice) for n in range(size)]
            zones.append((low, high, root, wave + wave[:64], rate, (32, size + 32),
                          {ATTACK: cents(0.018), DECAY: cents(0.5), SUSTAIN: 70, RELEASE: cents(0.16),
                           MOD_PITCH: -160 & 0xFFFF,
                           MOD_ATTACK: cents(0.002), MOD_DECAY: cents(0.09), MOD_SUSTAIN: 1000,
                           VIB_DELAY: cents(0.22), VIB_RATE: cents(5.4 / 8.176), VIB_PITCH: 28}))
        presets.append((vowel, zones))
    return font(presets)


OH, EH = "lock.preset=0", "lock.preset=1"
MINOR7, MAJOR = "lock.harmonics=0.409", "lock.harmonics=0.955"  # of the CHORD model


def song():
    s = Demo("Mango Pulse", 94, 0.06, "b", "minor", chord="triad", follow="3,4,5,6", quantize="1/4",
             repeat=("1/32", 0.4, 0.8))
    s.fx(clouds_mode="stretch", clouds_position=0.18, clouds_size=0.58, clouds_density=0.5, clouds_texture=0.44,
         clouds_pitch=-12, clouds_feedback=0.28, clouds_reverb=0.5, clouds_level=0.66)
    s.fx(delay_time="1/8d", delay_feedback=0.42, delay_tone=0.62, delay_width=1, delay_level=0.6)
    s.fx(pump_source=1, pump_release=0.42)
    s.macro(1, 0, cutoff="4:0.4", timbre="7:0.45", sendb="5:0.35")     # heat
    s.macro(2, 0, level="1:-0.9", cutoff="3:-0.25", fxsend="2:0.6")    # next door: the party through a wall

    # ---- 1: kick
    s.track(1, "drum", dict(level=0.92, trim=0.5), dict(tune=0.46, length=0.4, punch=0.62, noise=0.3, cutoff=0.86,
                                                        reso=0.05, decay=0.5, fxsend=0))
    four = {n: (36, 120) for n in (1, 5, 9, 13)}
    s.pattern(1, 1, four)
    s.pattern(1, 2, {**four, 16: (36, 84, "cond=2:2"), 12: (37, 70, "cond=4:4")})
    build = {16 * b + n: (36, 116) for b in range(3) for n in (1, 5, 9, 13)}
    build.update({49: (36, 116), 53: (36, 112), 57: (36, 104, "ratchet=2"), 59: (36, 100, "ratchet=2"),
                  61: (36, 108, "ratchet=4")})
    s.pattern(1, 3, build, length=64)
    s.pattern(1, 4, {1: (36, 112), 9: (36, 92, "cond=1:2")})

    # ---- 2: the dembow and what is around it
    s.track(2, "sampler", dict(level=0.8, pan=0.5, sendb=0.03, trim=1.5),
            dict(start=0, end=1, slices=10, pitch=0, cutoff=1, reso=0, decay=1, fxsend=0.03),
            "mango street.wav", street_kit())
    feel = human(2, 5)
    beat = {4: (SNARE, 108), 7: (SNARE, 94), 12: (SNARE, 110), 15: (SNARE, 96)}
    small = {1: (SHAKER, feel(74)), 3: (SHAKER, feel(88)), 5: (SHAKER, feel(70)), 6: (SHAKER, feel(56)),
             9: (SHAKER, feel(74)),
             11: (SHAKER, feel(88)), 13: (SHAKER, feel(70)), 14: (SHAKER, feel(56))}
    s.pattern(2, 1, {**beat, **small, 8: (STICK, 60, "prob=60"), 16: (SCRATCH, 70, "cond=2:2")})
    big = {**beat, 1: (SHAKER, 80), 3: (BLOCK, 78), 5: (SCRATCH, 66), 6: (BLOCK, 56), 9: (GUIRO, 92),
           13: (SCRATCH, 70), 14: (BLOCK, 66)}
    fill = {**big, 9: (TIMBAL, 96), 10: (TIMBAL, 74), 11: (TIMBAL_LOW, 92), 13: (TIMBAL, 88, "ratchet=2"),
            14: (TIMBAL_LOW, 90), 16: (TIMBAL_LOW, 98, "ratchet=3")}
    s.pattern(2, 2, {**big, **{16 + n: v for n, v in {**big, 8: (CLAP, 70, "prob=70")}.items()},
                     **{32 + n: v for n, v in big.items()},
                     **{48 + n: v for n, v in fill.items()}, 1: (CRASH, 96, "gate=4")}, length=64)
    pre = {}
    for bar in range(3):
        pre.update({16 * bar + n: v for n, v in {**beat, 1: (CLAP, 70 + 10 * bar), 9: (CLAP, 76 + 10 * bar),
                                                 3: (SHAKER, 80), 11: (SHAKER, 80)}.items()})
    pre.update({49: (CLAP, 90), 52: (SNARE, 84), 53: (SNARE, 88), 55: (SNARE, 92), 57: (SNARE, 94, "ratchet=2"),
                58: (SNARE, 90), 59: (SNARE, 98, "ratchet=2"),
                60: (SNARE, 94), 61: (SNARE, 102, "ratchet=4"), 62: (SNARE, 108, "ratchet=4"), 63: (TIMBAL, 112)})
    s.pattern(2, 3, pre, length=64)
    s.pattern(2, 4, {1: (SHAKER, 72), 3: (SHAKER, 88), 5: (SHAKER, 66), 7: (SHAKER, 84), 9: (GUIRO, 86),
                     12: (BLOCK, 66), 15: (BLOCK, 74), 16: (SCRATCH, 60, "prob=50")})

    # ---- 3: bass, in the holes that the kick leaves
    s.track(3, "plaits", dict(level=0.8, pan=0.5, pump=0.55, trim=-6.5),
            dict(model="harmonic", harmonics=0, timbre=0.05, morph=0.3, cutoff=0.6, reso=0.1, decay=1, fxsend=0))

    def bass(roots, rhythm):
        steps = {}
        for bar, (root, high) in enumerate(roots):
            for at, length, up, vel in rhythm:
                steps[16 * bar + at] = (high if up else root, vel, f"gate={length}")
        return steps

    loop = (("b1", "f#2"), ("g1", "d2"), ("d2", "a2"), ("a1", "e2"))
    turn = (("e2", "b2"), ("g1", "d2"), ("b1", "f#2"), ("f#1", "c#2"))
    s.pattern(3, 1, bass(loop, ((1, 2.6, 0, 110), (4, 2.4, 0, 96), (7, 1.6, 0, 92), (12, 2.4, 0, 104),
                                (15, 1.6, 1, 96))), length=64)
    chorus = bass(loop, ((1, 2.6, 0, 114), (4, 2.4, 0, 100), (7, 1.6, 1, 98), (9, 2.4, 0, 104), (12, 2.4, 0, 106),
                         (15, 1.6, 1, 100)))
    chorus.update({63: ("a#1", 104, "gate=1.6", "cond=2:2")})
    s.pattern(3, 2, chorus, length=64)
    s.pattern(3, 3, bass(turn, ((1, 7.5, 0, 104), (9, 3.5, 0, 98), (13, 3.5, 1, 100))), length=64)
    s.pattern(3, 4, {1: ("b1", 100, "gate=14"), 17: ("g1", 98, "gate=14"), 33: ("a1", 98, "gate=14"),
                     49: ("b1", 100, "gate=15")}, length=64)

    # ---- 4: stabs. HARMONICS picks the chord, TIMBRE its inversion, so they are locked for each one.
    s.track(4, "plaits", dict(level=0.76, pan=0.36, sendb=0.22, pump=0.3, trim=4),
            dict(model="chord", harmonics=0.409, timbre=0.2, morph=0.3, cutoff=0.72, reso=0.15, decay=0.38,
                 fxsend=0.36))
    turnaround = (("b3", MINOR7, 0.2), ("g3", MAJOR, 0.25), ("d4", MAJOR, 0.1), ("a3", MAJOR, 0.2))
    rise = (("e3", MINOR7, 0.3), ("g3", MAJOR, 0.25), ("b3", MINOR7, 0.2), ("f#3", MAJOR, 0.3))

    def stabs(chords, rhythm, *more):
        steps = {}
        for bar, (root, kind, inversion) in enumerate(chords):
            for at, vel, length in rhythm:
                steps[16 * bar + at] = (root, vel, f"gate={length}", kind, f"lock.timbre={inversion}", *more)
        return steps

    s.pattern(4, 1, stabs(turnaround, ((3, 92, 0.8), (6, 76, 0.5), (11, 90, 0.8), (14, 74, 0.5))), length=64)
    s.pattern(4, 2, stabs(turnaround, ((1, 102, 2), (4, 88, 1.5), (7, 92, 1), (11, 84, 0.8), (12, 96, 1.5),
                                       (15, 92, 1)), "lock.cutoff=0.82"), length=64)
    climb = {}
    for bar, (root, kind, inversion) in enumerate(rise):
        for i, at in enumerate((1, 4, 7, 9, 12, 15)):
            climb[16 * bar + at] = (root, 78 + 8 * bar + 2 * i, "gate=1.5", kind, f"lock.timbre={inversion}",
                                    f"lock.cutoff={0.4 + 0.1 * bar + 0.015 * i:.2f}",
                                    f"lock.decay={0.3 + 0.05 * bar:.2f}")
    s.pattern(4, 3, climb, length=64)
    home = (turnaround[0], turnaround[1], turnaround[3], turnaround[0])
    s.pattern(4, 4, stabs(home, ((1, 96, 8),), "lock.decay=0.8"), length=64)

    # ---- 5: the hook
    s.track(5, "soundfont", dict(level=0.8, pan=0.52, sendb=0.18, pump=0.08, trim=1.5),
            dict(bank=0, preset=0, detune=0.5, stereo=1, cutoff=0.9, reso=0, decay=1, fxsend=0.1),
            "mango pan.sf2", pan_font())
    call = {1: ("f#5", 2, 108), 4: ("f#5", 2, 98), 7: ("e5", 1.5, 92), 9: ("d5", 2.5, 100), 12: ("e5", 2.5, 98),
            15: ("f#5", 2, 104)}
    hook = {**call, 17: ("d5", 2.5, 106), 20: ("b4", 2.5, 94), 23: ("d5", 1.5, 96), 25: ("b4", 5, 102),
            **{32 + n: v for n, v in call.items()}, 47: ("a5", 2, 112), 49: ("e5", 2.5, 104), 52: ("c#5", 2.5,
                    94), 55: ("e5", 1.5, 96), 57: ("c#5", 4, 102)}
    s.pattern(5, 1, line({**hook, 62: ("a4", 1, 80), 63: ("b4", 1, 84), 64: ("d5", 1, 88)}, 51), length=64)
    s.pattern(5, 2, line({**hook, 17: ("g5", 2.5, 110), 20: ("f#5", 2.5, 98), 23: ("d5", 1.5, 96), 25: ("b4", 3, 100),
                          29: ("d5", 1, 88), 31: ("e5", 1, 92),
                          49: ("a5", 2.5, 112), 52: ("e5", 2.5, 98), 55: ("a5", 1.5, 104), 57: ("c#6", 3,
                                  112), 60: ("b5", 1, 94), 61: ("a5", 1, 92), 62: ("f#5", 1, 90),
                          63: ("e5", 1, 90, "ratchet=2")}, 52), length=64)
    s.pattern(5, 3, line({7: ("b5", 1, 70), 9: ("f#5", 2, 76, "ratchet=3"), 23: ("d6", 1, 70), 25: ("b5", 2, 76),
                          39: ("a5", 1, 72), 41: ("d6", 2, 78, "ratchet=3"), 55: ("c#6", 1, 74), 57: ("e6", 2, 80),
    60: ("c#6", 2, 74)}, 53), length=64)
    s.pattern(5, 4, line({**{n: v for n, v in hook.items() if n < 32}, 33: ("e5", 2, 104), 36: ("e5", 2, 94),
                          39: ("d5", 1.5, 88), 41: ("c#5", 2.5, 96), 44: ("d5", 2.5, 92),
                          47: ("e5", 2, 100), 49: ("d5", 2.5, 98), 52: ("c#5", 1.5, 84), 54: ("b4", 10,
                                  102)}, 54), length=64)

    # ---- 6: the voice. PRESET is locked on each step: OH or EH.
    s.track(6, "soundfont", dict(level=0.74, pan=0.6, sendb=0.16, pump=0.15),
            dict(bank=0, preset=0, detune=0.5, stereo=0, cutoff=0.86, reso=0, decay=1, fxsend=0.22),
            "mango voice.sf2", voice_font())
    s.pattern(6, 1, line({1: ("b4", 1, 98, EH), 3: ("b4", 0.9, 88, EH), 4: ("a4", 2, 90, OH), 7: ("b4", 1.5, 94, EH),
                          9: ("d5", 2.5, 106, OH), 12: ("b4", 2, 92, EH), 15: ("a4", 1.5, 86, OH),
                          17: ("b4", 2.5, 98, OH), 20: ("g4", 4, 94, OH), 28: ("d4", 1, 76, EH,
                                  "cond=2:2"), 29: ("e4", 1, 80, EH, "cond=2:2"), 31: ("f#4", 1.5, 86, OH),
                          33: ("f#4", 1, 96, EH), 35: ("f#4", 0.9, 86, EH), 36: ("e4", 2, 90, OH), 39: ("f#4", 1.5,
                                  92, EH), 41: ("a4", 2.5, 104, OH), 44: ("f#4", 2, 90, EH), 47: ("d4", 1.5, 84, OH),
                          49: ("e4", 2.5, 98, OH), 52: ("c#4", 4, 92, OH), 59: ("e4", 1, 84, EH), 61: ("a4", 1.5, 92,
                                  EH), 63: ("a4", 1, 88, EH, "cond=2:2")}, 61), length=64)
    s.pattern(6, 2, line({1: ("g4", 6, 90, OH), 9: ("e4", 3.5, 84, OH), 13: ("g4", 3.5, 90, EH),
                          17: ("b4", 8, 98, OH), 27: ("a4", 1.5, 86, EH), 29: ("b4", 3, 92, EH),
                          33: ("d5", 6, 104, OH), 41: ("c#5", 3.5, 96, EH), 45: ("b4", 3.5, 94, OH), 49: ("a#4", 3.5,
                                  100, OH), 53: ("c#5", 3.5, 106, EH), 57: ("f#5", 5, 114, OH)}, 62), length=64)
    third = {1: ("d5", 2, 98, EH), 4: ("d5", 2, 90, EH), 7: ("c#5", 1.5, 86, OH), 9: ("b4", 2.5, 94, OH),
             12: ("c#5", 2.5, 92, EH), 15: ("d5", 2, 96, OH),
             17: ("b4", 2.5, 96, OH), 20: ("g4", 2.5, 88, OH), 23: ("b4", 1.5, 90, EH), 25: ("g4", 5, 94, OH),
             33: ("d5", 2, 98, EH), 36: ("d5", 2, 90, EH), 39: ("c#5", 1.5, 86, OH), 41: ("a4", 2.5, 94,
                     OH), 44: ("c#5", 2.5, 92, EH), 47: ("d5", 2, 98, OH),
             49: ("c#5", 2.5, 96, OH), 52: ("a4", 2.5, 88, OH), 55: ("c#5", 1.5, 90, EH), 57: ("a4", 5, 94, OH)}
    s.pattern(6, 3, line(third, 63), length=64)
    s.pattern(6, 4, line({25: ("d4", 5, 78, OH), 31: ("b3", 1.5, 70, EH), 57: ("f#4", 5, 80, OH),
                          63: ("e4", 1.5, 74, EH)}, 64), length=64)

    # ---- 7: arpeggio in 12, 10 and 7 steps against the 16 of the beat, and one that climbs with the chords
    s.track(7, "plaits", dict(level=0.72, pan=0.84, sendb=0.3, pump=0.35, trim=3),
            dict(model="wavetable", harmonics=0.143, timbre=0.3, morph=0.857, cutoff=0.72, reso=0.2, decay=0.1,
                 fxsend=0.08))
    s.pattern(7, 1, {1: ("b4", 88), 3: ("f#5", 74), 4: ("e5", 66), 6: ("a5", 84, "lock.timbre=0.5"), 8: ("f#5", 72),
                     9: ("b5", 80, "lock.timbre=0.6"), 11: ("e5", 70, "prob=80")}, length=12)
    s.pattern(7, 2, {1: ("d5", 84), 2: ("f#5", 70), 4: ("b5", 86, "lock.timbre=0.55"), 6: ("a5", 74), 7: ("f#5", 66),
                     9: ("e5", 78, "ratchet=2")}, length=10)
    tops = (("e5", "g5", "b5"), ("d5", "g5", "b5"), ("f#5", "b5", "d6"), ("f#5", "a#5", "c#6"))
    run = {}
    for bar, chord in enumerate(tops):
        for i in range(16):
            at = 16 * bar + i + 1
            run[at] = (chord[(0, 1, 2, 1)[i % 4]], 60 + 10 * bar + (12 if i % 4 == 0 else 0),
                       f"lock.cutoff={0.42 + 0.0068 * at:.3f}", f"lock.timbre={0.1 + 0.0085 * at:.3f}")
    s.pattern(7, 3, run, length=64)
    s.pattern(7, 4, {1: ("f#5", 76), 3: ("b5", 70, "prob=70"), 6: ("a5", 74, "cond=1:2"), 7: ("e5", 60, "cond=2:2")},
              length=7)

    # ---- 8: two instruments on one track, a marimba and drops of PARTICLE
    drops = ("lock.model=particle", "lock.level=0.5")
    s.track(8, "plaits", dict(level=0.8, pan=0.2, sendb=0.14, pump=0.15, trim=2),
            dict(model="modal", harmonics=0.3, timbre=0.1, morph=0.3, cutoff=0.86, reso=0, decay=0.5, fxsend=0.12))
    bubble = {}
    for bar, (a, b, c) in enumerate((("b3", "d4", "f#4"), ("g3", "b3", "d4"), ("a3", "d4", "f#4"),
                                     ("a3", "c#4", "e4"))):
        for at, n, vel in ((1, a, 88), (3, c, 70), (4, b, 80), (7, c, 86), (10, b, 70), (12, a, 82), (15, c, 84)):
            bubble[16 * bar + at] = (n, vel, "gate=1")
    s.pattern(8, 1, bubble, length=64)
    s.pattern(8, 2, {**bubble, 14: ("f#6", 66, *drops, "lock.morph=0.9", "lock.timbre=0.2"),
                     30: ("d6", 66, *drops, "lock.morph=0.92", "lock.timbre=0.2"),
                     46: ("a6", 66, *drops, "lock.morph=0.9", "lock.timbre=0.2"), 62: ("e6", 70, *drops,
                             "lock.morph=0.86", "lock.timbre=0.3", "ratchet=3")}, length=64)
    spray = {}
    for i in range(16):
        spray[4 * i + 1] = ("f#6" if i % 2 else "c#6" if i > 11 else "b5", 30 + 3 * i, drops[0],
                            f"lock.timbre={0.15 + 0.03 * i:.2f}", f"lock.morph={0.88 - 0.012 * i:.3f}",
        f"lock.harmonics={0.2 + 0.03 * i:.2f}",
                            f"ratchet={1 + i // 5}", "gate=3")
    s.pattern(8, 3, spray, length=64)
    octave = {n: (note(p) - 12, vel - 6, f"gate={length}") for n, (p, length, vel) in hook.items()}
    s.pattern(8, 4, {**octave, 30: ("f#6", 62, *drops, "lock.morph=0.9", "lock.timbre=0.2"),
                     62: ("e6", 66, *drops, "lock.morph=0.86", "lock.timbre=0.3", "ratchet=4")}, length=64)

    #        kick beat bass stabs pan voice arp two
    s.scene(4, (4, 4, 4, 1, 1, 4, 4, 1), muted="1,3,7,8")
    s.scene(8, (1, 1, 1, 1, 3, 1, 1, 1), muted="5,7")
    s.scene(4, (3, 3, 3, 3, 3, 2, 3, 3), muted="5")
    s.scene(8, (2, 2, 2, 2, 1, 3, 1, 4), muted="7")
    s.scene(4, (4, 4, 1, 1, 3, 4, 2, 2), muted="1,4")
    s.scene(4, (3, 3, 3, 3, 3, 2, 3, 3), muted="5")
    s.scene(8, (2, 2, 2, 2, 2, 3, 1, 4))
    s.scene(4, (4, 4, 4, 4, 4, 4, 4, 1), muted="1,2,8")
    return s
