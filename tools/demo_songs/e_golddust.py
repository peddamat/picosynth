"""Gold Dust Taxi: amapiano at 112 in C sharp minor. The log drum has the tune in the bass, and a whistle answers it.

The percussion is split over three tracks that never do the same thing: a drum kit whose kick is tuned step by step for
the fills, a second kit for snares and hats, and shakers and bells from one WAV file cut into 16.
"""
import math

from make_demos import wav
from demo_songs.e_masquerade import (TAU, ChainSong, Chords, Font, ensemble, fluted, hits, hz, level, melody,
                                     string_partials,
                                     struck, sung)
from demo_songs.e_turnstile import HAT, KICK, OPEN, RIM, SNARE, dx7_patch

# ---- Shakers and bells, 16 slices --------------------------------------------------------------------

SHAKER, SHAKER_BACK, SHAKER_LONG, CLAVE, CLAVE_LOW, AGOGO, AGOGO_LOW, SLAP, OPEN_SKIN, LOW_SKIN, GUIRO, SHEKERE, SNAP, \
    WOOD, CLAP, SPLASH = range(36, 52)


def bells_and_shakers(rate=48000, seconds=0.2):
    sound = lambda shape, seed, rms: level(hits(rate, seconds, shape, seed), rms)
    ring = lambda rms, hiss, *partials: level(struck(rate, seconds, partials, 0.0006, hiss, 9), rms)
    skin = lambda f, fall, slap: lambda t, w, h: (
        math.exp(-t * fall) * math.sin(TAU * (f * t + 0.3 * (1 - math.exp(-t * 70)))) + slap * h * math.exp(-t * 160))
    beads = lambda rise, fall: lambda t, w, h: h * min(1, t * rise) * math.exp(-t * fall)
    slices = (
        sound(beads(90, 34), 1, 0.070), sound(beads(160, 62), 2, 0.045), sound(beads(28, 15), 3, 0.070),
        ring(0.07, 0.05, (2480, 1, 42), (4980, 0.35, 70)), ring(0.07, 0.05, (1860, 1, 40), (3790, 0.35, 70)),
        ring(0.07, 0.03, (932, 1, 20), (1398, 0.7, 24), (2610, 0.4, 34)),
        ring(0.07, 0.03, (622, 1, 18), (933, 0.7, 22), (1744, 0.4, 32)),
        sound(skin(520, 48, 0.9), 4, 0.11), sound(skin(330, 19, 0.25), 5, 0.13), sound(skin(208, 16, 0.2), 6, 0.14),
        sound(lambda t, w, h: h * (0.15 + (math.sin(TAU * (52 + 90 * t) * t) > 0.3)) * math.exp(-t * 11), 7, 0.055),
        sound(lambda t, w, h: h * (math.exp(-t * 42) + 0.7 * math.exp(-((t - 0.055) * 60) ** 2)), 8, 0.075),
        sound(lambda t, w, h: h * math.exp(-t * 85) + 0.5 * math.sin(TAU * 1650 * t) * math.exp(-t * 110), 9, 0.06),
        ring(0.07, 0.1, (1080, 1, 60), (1690, 0.6, 75)),
        sound(lambda t, w, h: h * (sum(math.exp(-(t - d) * 280) for d in (0, 0.010, 0.021) if t >= d) +
                                   (0.5 * math.exp(-(t - 0.028) * 20) if t > 0.028 else 0)), 10, 0.11),
        sound(lambda t, w, h: h * math.exp(-t * 7), 11, 0.07))
    return [s for one in slices for s in one]


# ---- Keys and whistle --------------------------------------------------------------------------------

def band(chords):
    font = Font("Taxi Band")
    zones = lambda rows, make: [(font.sample(level(struck(24000, seconds, make(key), 0.0015, 0.04, key), 0.16), 24000,
                                             key, False),
                                 {"keys": (low, high)}) for key, seconds, low, high in rows]
    reeds = lambda key: [(hz(key) * r, a, d) for r, a, d in (
        (1, 1, 1.5), (2.0, 0.24, 2.8), (3.0, 0.10, 4.5), (5.02, 0.05, 9), (9.1, 0.06, 26))]
    keys = font.instrument("Soft keys", zones(((52, 1.1, 0, 57), (64, 1.0, 58, 69), (76, 0.7, 70, 127)), reeds),
                           release=0.3)
    wires = lambda key: (string_partials(key, 0.80, 1.5 + (key - 48) * 0.05, 0.12, 24) +
                         [(f * 1.0012, a * 0.7, d * 0.8) for f, a, d in string_partials(key, 0.80, 1.5, 0.12, 8)])
    piano = font.instrument("Piano", zones(((50, 1.1, 0, 56), (62, 1.0, 57, 68), (74, 0.7, 69, 127)), wires),
                            release=0.2)
    air = lambda spectrum, key, seconds, players, cents, vibrato, breath: font.sample(
        level(ensemble(24000, key, seconds, spectrum, players, cents, vibrato, breath, key), 0.18), 24000, key, True)
    whistle = font.instrument("Whistle", [(air(fluted, key, 0.4, 1, 2, 0, 0.13), {"loop": 1, "keys": (low, high)})
                                          for key, low, high in ((71, 0, 76), (83, 77, 127))],
                              attack=0.03, release=0.14, vibrato=16, vibrato_hz=5.6, vibrato_delay=0.18)
    crowd = [(air(sung, key, 0.8, 4, 10, 12, 0.05), {"loop": 1, "keys": (low, high)})
             for key, low, high in ((54, 0, 59), (66, 60, 127))]
    pad = font.instrument("Voices", crowd, attack=0.35, release=0.9, filter=3600)
    shout = font.instrument("Shout", crowd, attack=0.015, decay=0.7, sustain=40, release=0.15, mod_pitch=-300,
                            mod_attack=0.2,
                            mod_decay=0.3, mod_sustain=0)
    font.preset(0, 0, "Soft Keys", [(keys, {})])
    font.preset(0, 1, "Piano", [(piano, {})])
    font.preset(0, 2, "Whistle", [(whistle, {})])
    font.preset(0, 3, "Shout", [(shout, {"pan": -0.4}), (shout, {"pan": 0.4, "start": 7000})])
    chords.into(font, 1, "Keys", keys, 0.35)
    chords.into(font, 2, "Piano", piano, 0.35)
    chords.into(font, 3, "Voices", pad, 0.5)
    return font


# ---- The song ----------------------------------------------------------------------------------------

def tuned(name):
    """TUNE of the drum kit for this pitch of its kick, which is G sharp 1 with the knob in the middle."""
    return f"lock.tune={0.5 + 12 * math.log2(hz(name) / 52.0) / 24:.4f}"


def song():
    s = ChainSong("Gold Dust Taxi", 112, 0.18, "c#", "minor", "7th", "6,7")
    s.fx(clouds_mode="loop", clouds_position=0.30, clouds_size=0.55, clouds_density=0.45, clouds_texture=0.60,
         clouds_pitch=0,
         clouds_feedback=0.30, clouds_reverb=0.62, clouds_level=0.62)
    s.fx(delay_time="1/16", delay_feedback=0.56, delay_tone=0.40, delay_width=0.9, delay_level=0.64)
    s.fx(pump_source=1, pump_release=0.45)
    s.macro(1, 0, index="4:0.35", cutoff="4:0.25")
    s.macro(2, 0, cutoff="5:-0.4", sendb="6:0.5")

    chords = Chords()
    four, five, three, six = (chords.add(*c.split()) for c in ("g#3 b3 c#4 e4", "a3 c#4 e4 f#4", "f#3 g#3 b3 d#4",
                                                               "e3 g#3 b3 d#4"))
    row = (four, five, three, six)
    font = band(chords)
    s.fonts = {5: font, 6: font, 8: font}
    data = font.data()
    shape = lambda number: f"lock.preset={font.knobs(1, number)[1]}"
    solo = lambda number: (f"lock.bank={font.knobs(0, 0)[0]}", f"lock.preset={font.knobs(0, number)[1]}")

    # 1: the kick, and its tuned fills. Everything else ducks under it.
    s.track(1, "drum", dict(level=0.83), dict(tune=0.5, length=0.34, punch=0.42, noise=0.20, cutoff=0.80, reso=0,
                                              decay=0.5, fxsend=0))
    four_floor = {1: (KICK, 104), 5: (KICK, 92), 9: (KICK, 100), 13: (KICK, 92)}
    long = ("lock.length=0.62", "lock.punch=0.25")
    s.pattern(1, 1, four_floor)
    roll = {n: (KICK, v, tuned(k), *long) for n, k, v in (
        (51, "g#2", 104), (53, "e2", 100), (54, "e2", 88), (56, "c#2", 104), (58, "b1", 100), (59, "b1", 88),
        (61, "g#1", 112), (63, "c#2", 104))}
    s.pattern(1, 2, {**{n + 16 * bar: v for bar in range(3) for n, v in four_floor.items()}, 49: (KICK, 104), **roll},
              64)
    s.pattern(1, 3, {1: (KICK, 116, tuned("c#2"), "lock.length=0.9"), **{n: (KICK, v, tuned(k), *long) for n, k, v in (
        (7, "g#2", 96), (8, "g#2", 80), (9, "e2", 100), (11, "f#2", 100), (12, "e2", 88), (13, "c#2", 108),
        (15, "b1", 104), (16, "a1", 100))}})

    # 2: a second kit, only snares, rims and hats.
    s.track(2, "drum", dict(level=0.80, pan=0.46, sendb=0.04),
            dict(tune=0.62, length=0.16, punch=0.55, noise=0.62, cutoff=1, reso=0, decay=0.5, fxsend=0.04))
    rim = ("lock.tune=1", "lock.length=0", "lock.punch=1", "lock.noise=0")
    kit = {3: (HAT, 74), 4: (RIM, 64, *rim), 7: (RIM, 72, *rim), 8: (HAT, 44), 10: (SNARE, 50, "lock.length=0.05"),
           11: (OPEN, 74, "lock.length=0.4"),
           12: (HAT, 56), 13: (SNARE, 84), 15: (HAT, 70), 16: (RIM, 58, "prob=70", *rim)}
    s.pattern(2, 1, kit)
    s.pattern(2, 2, {**kit, 19: (HAT, 74), 20: (RIM, 64, *rim), 23: (RIM, 72, *rim), 24: (HAT, 44),
                     26: (SNARE, 54, "lock.length=0.05"),
                     27: (OPEN, 78, "lock.length=0.4"), 28: (HAT, 56), 29: (SNARE, 88),
                     30: (SNARE, 46, "ratchet=2", "lock.length=0.05"),
                     31: (SNARE, 74, "lock.tune=0.78", "cond=2:2"),
                     32: (SNARE, 80, "ratchet=3", "lock.tune=0.9", "lock.length=0.04", "cond=2:2")}, 32)
    s.pattern(2, 3, {5: (HAT, 60), 13: (OPEN, 60, "lock.length=0.7", "lock.noise=0.9")})

    # 3: shakers, bells and skins.
    s.track(3, "sampler", dict(level=0.92, pan=0.55, sendb=0.06),
            dict(start=0, end=1, slices=16, pitch=0, cutoff=1, reso=0, decay=1, fxsend=0.05),
            "loops/taxi shakers.wav", wav(bells_and_shakers()))
    left, right = "lock.pan=0.28", "lock.pan=0.74"
    shake = {n: (SHAKER if n % 2 else SHAKER_BACK, 100 if n % 4 == 3 else 74 if n % 2 else 64) for n in range(1, 17)}
    s.pattern(3, 1, shake)
    s.pattern(3, 2, {**shake, 1: (SHEKERE, 96), 4: (CLAVE, 84, left), 7: (CLAVE, 90, left), 8: (OPEN_SKIN, 88, right),
                     11: (CLAVE_LOW, 84, left),
                     14: (LOW_SKIN, 96, right), 16: (SLAP, 78, right)})
    s.pattern(3, 3, {**shake, 1: (SHEKERE, 96), 4: (AGOGO, 80, left), 6: (AGOGO, 66, left), 7: (AGOGO_LOW, 88, left),
                     8: (OPEN_SKIN, 88, right),
                     10: (AGOGO, 76, left), 12: (SLAP, 80, right), 13: (CLAP, 92), 14: (LOW_SKIN, 96, right),
                     16: (SLAP, 78, right), 17: (SHEKERE, 96),
                     **{n + 16: v for n, v in shake.items() if n > 1}, 20: (AGOGO, 80, left), 23: (AGOGO_LOW, 88, left),
                     24: (OPEN_SKIN, 88, right),
                     26: (AGOGO_LOW, 76, left), 27: (AGOGO, 84, left), 29: (CLAP, 96), 30: (LOW_SKIN, 90, right),
                     31: (OPEN_SKIN, 94, right),
                     32: (SLAP, 96, "ratchet=2", right)}, 32)
    s.pattern(3, 4, {1: (SPLASH, 100, "lock.sendb=0.4"), 5: (SNAP, 88), 13: (SNAP, 92), 15: (GUIRO, 70, "prob=60")})

    # 4: the log drum, a DX7 voice made for this song. Its pitch falls at the start of each note, and MACRO 1 makes it
    # bark.
    s.track(4, "dx7", dict(level=1, pan=0.5), dict(algo=5, ratio=0.5, index=0.5, feedback=4, cutoff=0.62, reso=0.10,
                                                   decay=0.50, fxsend=0))
    wood = dx7_patch("LOG DRUM", 5, 4, (
        (1, 99, (99, 46, 38, 62), (99, 86, 0, 0), 2), (1, 74, (99, 62, 42, 60), (99, 62, 0, 0), 4),
        (2, 82, (99, 60, 48, 64), (99, 70, 0, 0), 3),
        (3, 60, (99, 74, 60, 64), (99, 40, 0, 0), 5), (1, 88, (99, 50, 40, 62), (99, 80, 0, 0), 2),
        (5, 48, (99, 82, 70, 64), (99, 20, 0, 0), 6)))
    drop = bytes((99, 78, 99, 99, 64, 50, 50, 50)).hex()  # the pitch envelope: up at once, then down to the note
    s.body.append("patch 4 dx7=" + wood[:204] + drop + wood[220:])
    log = ("-:3 a1:2 -:1 a1:1 a2^:2 -:1 e2:2 -:1 a1:1 b1:1 -:1 | "
           "b1:2 -:1 b1:2 -:1 b1:1 b2^:2 -:1 f#2:2 -:1 b1:1 a1:1 -:1 | "
           "g#1:2 -:1 g#1:2 -:1 g#1:1 g#2^:2 -:1 d#2:2 -:1 f#2:1 g#2:1 -:1 | "
           "c#2:2 -:1 c#2:2 -:1 c#2:1 c#3^:2 -:1 g#2:1 g#2:1 g#2:1 e2:1 c#2:1 -:1")
    s.pattern(4, 1, melody(log, 100, (4, 0, 0, 0), 0.95), 64)
    s.pattern(4, 2, melody(
        "-:3 a1:3 -:2 a1:2 -:6 | -:3 b1:3 -:2 b1:2 -:6 | -:3 g#1:3 -:2 g#1:2 -:6 | -:3 c#2:3 -:2 c#2:2 -:2 b1:2 -:2",
        106, length=0.95), 64)
    rolls = log.replace("a1:1 b1:1 -:1 | b1", "a1:1!ratchet=2 b1:1!ratchet=3!lock.index=0.8 -:1 | b1").replace(
        "g#2:1 g#2:1 g#2:1 e2:1", "g#2:1!lock.index=0.65 g#2:1!lock.index=0.75 g#2:1!ratchet=4!lock.index=0.85 "
        "e2:1!lock.index=0.9")
    s.pattern(4, 3, melody(rolls, 106, (4, 0, 0, 0), 0.95), 64)

    # 5: the chords. BANK: soft keys, piano, voices.
    s.track(5, "soundfont", dict(level=0.70, pan=0.44, sendb=0.08, pump=0.25),
            dict(bank=font.knobs(1, 0)[0], preset=0, detune=0.5, stereo=1, cutoff=0.86,
                 reso=0, decay=1, fxsend=0.24),
            "taxi band.sf2", data)

    def comp(hits_of_bar):
        return {bar * 16 + step: (row[bar][0], v, f"gate={size}", shape(row[bar][1]))
                for bar in range(4) for step, v, size in hits_of_bar[bar % 2]}

    s.pattern(5, 1, comp((((1, 92, 5.5), (8, 78, 2), (11, 88, 4)),
                          ((1, 90, 2.5), (4, 76, 1), (7, 88, 3), (12, 80, 2), (15, 70, 1)))), 64)
    s.pattern(5, 2, comp((((1, 90, 14),), ((1, 86, 10), (12, 72, 4)))), 64)
    s.pattern(5, 3, comp((((3, 94, 1), (6, 80, 1), (9, 96, 2), (14, 84, 1)),
                          ((1, 92, 1), (4, 80, 1), (7, 94, 2), (11, 90, 1), (14, 84, 1)))), 64)

    # 6: the whistle, and a piano riff in the verse.
    s.track(6, "soundfont", dict(level=0.80, pan=0.56, sendb=0.26),
            dict(bank=0, preset=font.knobs(0, 2)[1], detune=0.5, stereo=1, cutoff=0.95, reso=0,
                 decay=1, fxsend=0.22), "taxi band.sf2", data)
    tune = ("-:2 g#5:2 b5^:3 g#5:1 e5:2 -:1 f#5:2 g#5:3 | f#5^:4 -:2 e5:1 f#5:1 e5:2 c#5:3 -:3 | "
            "-:2 b4:2 d#5^:3 f#5:1 d#5:2 -:1 b4:2 c#5:3 | e5^:4 -:2 d#5:1 e5:1 d#5:2 b4:3 -:3")
    s.pattern(6, 1, melody(tune, 104, length=0.95, more=solo(2)), 64)
    s.pattern(6, 2, melody(
        "e4:1 -:1 g#4:1 b4:1 -:1 g#4:1 -:1 c#5^:2 -:1 b4:1 -:1 g#4:1 -:1 b4:1 -:1 | "
        "e4:1 -:1 f#4:1 a4:1 -:1 f#4:1 -:1 c#5^:2 -:1 b4:1 -:1 a4:1 -:3 | "
        "d#4:1 -:1 f#4:1 g#4:1 -:1 f#4:1 -:1 b4^:2 -:1 g#4:1 -:1 f#4:1 -:1 g#4:1 -:1 | "
        "e4:1 -:1 g#4:1 b4:1 -:1 g#4:1 -:1 d#5^:2 -:1 c#5:1 -:1 b4:1 -:3",
        92, more=solo(1)), 64)
    s.pattern(6, 3, {**melody(tune, 108, length=0.95, more=solo(2)), 30: (85, 80, "gate=1", "cond=2:2", *solo(2)),
                     31: (83, 84, "gate=1", "cond=2:2", *solo(2)),
                     32: (80, 88, "gate=1", "cond=2:2", *solo(2)), 62: (76, 84, "gate=1", "cond=1:2", *solo(2)),
                     63: (78, 88, "gate=1", "cond=1:2", *solo(2)),
                     64: (80, 92, "gate=1", "cond=1:2", *solo(2))}, 64)
    s.pattern(6, 4, {5: (64, 108, "gate=1.5", "lock.sendb=0.7", *solo(3)),
                     11: (64, 96, "gate=1", "lock.sendb=0.7", *solo(3)),
                     13: (68, 112, "gate=2", "lock.sendb=0.7", *solo(3))})

    # 7: a thumb piano in a bar of its own, 12 steps against 16.
    s.track(7, "plaits", dict(level=1, pan=0.30, sendb=0.22, pump=0.15, trim=-8),
            dict(model="string", harmonics=0.38, timbre=0.55, morph=0.30, cutoff=0.90, reso=0,
                 decay=0.40, fxsend=0.18))
    s.pattern(7, 1, {1: ("f#5", 88), 3: ("b4", 66), 4: ("g#5", 80), 6: ("b4", 62), 7: ("c#5", 84),
                     9: ("g#4", 64, "prob=80"), 10: ("b4", 78),
                     12: ("f#5", 60, "lock.timbre=0.8")}, 12)
    threes = lambda a, b, c: f"{a}:1 {b}:1 -:1 {c}:1 -:1 {b}:1 {c}:1 -:1 {a}:1 {b}:1 -:1 {c}:1 -:1 {b}:1 {a}:1 -:1"
    s.pattern(7, 2, melody(" | ".join((threes("c#5", "e5", "g#5"), threes("c#5", "e5", "f#5"),
                                       threes("b4", "d#5", "f#5"),
                                       threes("b4", "e5", "g#5"))), 78, (10, 0, 0, 0)), 64)

    # 8: voices behind the chords.
    s.track(8, "soundfont", dict(level=0.60, pump=0.6),
            dict(bank=1, preset=0, detune=0.5, stereo=1, cutoff=0.82, reso=0, decay=1, fxsend=0.34),
            "taxi band.sf2", data)
    s.pattern(8, 1, {16 * bar + 1: (low, 88, "gate=15.5", shape(kind)) for bar, (low, kind) in enumerate(row)}, 64)
    s.pattern(8, 2, {16 * bar + 1: (low, 98, "gate=15.5", shape(kind)) for bar, (low, kind) in enumerate(row)}, 64)
    s.moves(8, 2, "cutoff", {n: 0.45 + 0.0065 * n for n in range(5, 64, 4) if n % 16 != 1})

    #        T1 T2 T3 T4 T5 T6 T7 T8
    s.scene(4, (1, 1, 1, 2, 2, 1, 1, 1), muted="2,4,6,8")
    s.scene(8, (1, 1, 2, 2, 1, 1, 1, 1), muted="6")
    s.scene(7, (1, 2, 2, 2, 3, 2, 1, 1), muted="7")
    s.scene(1, (3, 3, 4, 2, 1, 4, 1, 1), muted="4,5,7,8")
    s.scene(8, (2, 2, 3, 1, 1, 1, 1, 1), muted="7")
    s.scene(4, (1, 3, 4, 2, 2, 1, 2, 2), muted="1,4")
    s.scene(8, (2, 2, 3, 3, 1, 3, 1, 1))
    # Not in the song, to be started by hand: only drums and log drum.
    s.scene(8, (2, 2, 3, 3, 1, 4, 1, 1), muted="5,6,7,8", chain=False)
    return s
