"""Ninety-Cent Strut: funk at 106, G dorian, no swing. A bass that pops, clavinet, scratched strings, a horn section
made as a SoundFont, and a drum break in stereo cut into 16 steps."""
import math, random

from demo_songs.c_laundromat_moon import (Font, Tune, chord_zones, drive, fall, hiss, later, looped, mix, partials,
                                          patch, pcm,
                                          steps, sweep, n)

RATE = 32000


# ---- Sounds ----------------------------------------------------------------------------------------

def strut_break(bpm):
    """One bar, a slice per step. Every drum has its place between left and right, and the room answers."""
    step = RATE * 60 / bpm / 4
    total = int(step * 16)
    left, right = [0.0] * total, [0.0] * total

    def add(at, sound, level, pan, late=0.0):
        start = int((at - 1 + late) * step)
        for i, s in enumerate(sound[:total - start]):
            left[start + i] += level * s * min(1.0, 2 - 2 * pan)
            right[start + i] += level * s * min(1.0, 2 * pan)

    kick = drive(mix((1, sweep(RATE, 0.22, 58, 170, 55, 17)), (0.3,
        fall(hiss(RATE, 0.03, 1, 1500, 7000), RATE, 200))), 2.2)
    snare = drive(mix((0.6, sweep(RATE, 0.16, 208, 90, 70, 30)), (0.35, sweep(RATE, 0.1, 372, 60, 70, 40)),
                      (1.0, fall(hiss(RATE, 0.2, 2, 1400, 12000), RATE, 24))), 1.8)
    ghost = mix((0.5, sweep(RATE, 0.08, 215, 30, 70, 50)), (0.6, fall(hiss(RATE, 0.09, 3, 1800, 8000), RATE, 55)))
    hat = fall(hiss(RATE, 0.06, 4, 7500, 15000), RATE, 90)
    opened = fall(hiss(RATE, 0.26, 5, 6800, 15000), RATE, 13)
    jingle = [s * (1 + 0.8 * math.sin(i * 0.021) * math.sin(i * 0.0173))
              for i, s in enumerate(fall(hiss(RATE, 0.13, 6, 6000, 14000), RATE, 34))]
    for at, level in ((1, 1), (4, .75), (10, .9), (11, .7)):
        add(at, kick, 0.95 * level, 0.5)
    for at, level in ((5, 1), (13, 1)):
        add(at, snare, 0.8 * level, 0.46)
        add(at, jingle, 0.3, 0.8)
    for at, level in ((7, .5), (8, .32), (12, .55), (15, .4), (16, .28)):
        add(at, ghost, 0.55 * level, 0.46, 0.03)
    for at in range(1, 17):
        add(at, opened if at == 15 else hat, (0.36, 0.17, 0.28, 0.2)[(at - 1) % 4], 0.3, 0.0 if at & 1 else 0.05)
    for channel, taps in ((left, ((331, .16), (787, .12), (1511, .09), (2503, .06))),
                          (right, ((449, .16), (919, .12), (1733, .09), (2851, .06)))):
        dry = channel[:]
        for back, level in taps:
            for i in range(total):
                channel[i] += level * dry[i - back]  # wraps round, so the end rings into the start
    for channel in (left, right):
        channel[:] = drive(channel, 1.5)
    return pcm((left, right), 0.85, RATE)


GM9, C13, BBMAJ9, AM7, G11, D7S9, GM7, C9 = HORN_CHORDS = (
    ("F4", "A4", "Bb4", "D5"), ("E4", "A4", "Bb4", "D5"), ("D4", "F4", "A4", "C5"), ("E4", "G4", "A4", "C5"),
    ("F4", "A4", "C5", "D5"), ("F#4", "A4", "C5", "F5"), ("G4", "Bb4", "D5", "F5"), ("G4", "Bb4", "D5", "E5"))

# The keys of the percussion
CONGA_LOW, CONGA_HIGH, SLAP, COWBELL, TAMBOURINE, CLAP = range(48, 54)


def strut_font():
    font = Font()
    brass = {}
    for name in ("E4", "A4", "D5"):
        parts = [(k, (1.0 if k < 3 else 1.15 if k < 6 else 0.9) / k ** 0.75, 1,
                  (1.0 if k < 3 else 1.15 if k < 6 else 0.9) / k ** 0.75) for k in range(1, 13)]
        # a second player, a little sharp
        parts += [(k + 1 / 40, 0.35 / k ** 0.75, 1, 0.35 / k ** 0.75) for k in range(1, 7)]
        sound, rate, loop = looped(RATE, name, 80, 0.01, [(round(r * 80) / 80, *rest) for r, *rest in parts])
        brass[n(name)] = font.sample(f"brass {name}", sound, rate, n(name), loop, 0.55)
    lips = dict(cutoff=900, env_cutoff=3000, q=1.5, env_attack=0.03, env_decay=0.35, env_sustain=450, attack=0.012)
    font.preset(0, 0, "Strut Stab",
                [font.zone(s, **z)
                 for s, z in chord_zones(brass, HORN_CHORDS, 60, 42, **lips, decay=0.9, sustain=14, release=0.09)])
    font.preset(0, 1, "Strut Fall",
                [font.zone(s, **z)
                 for s, z in chord_zones(brass, HORN_CHORDS, 60, 42,
                                         **{**lips, "env_attack": 0.55, "cutoff": 3200, "env_cutoff": -2400},
                                         env_pitch=-900, decay=0.7, sustain=30, release=0.12)])
    font.preset(0, 2, "Strut Swell",
                [font.zone(s, **z)
                 for s, z in chord_zones(brass, HORN_CHORDS, 60, 42,
                                         **{**lips, "env_attack": 1.5, "cutoff": 500, "env_cutoff": 4200,
                                            "attack": 0.9, "env_sustain": 0},
                                          vibrato=12, vibrato_hz=5.6, vibrato_after=0.8, release=0.15)])
    drop = lambda low, high, down: drive(mix((1, sweep(RATE, 0.34, low, 18, 40, down)),
                                             (0.25, partials(RATE, 0.12, ((high, 1, 45, 0, 0),
                                                                          (high * 1.52, .6, 60, 0, 0)))),
                                             (0.2, fall(hiss(RATE, 0.03, int(low), 900, 6000), RATE, 150))),
                                          1.2)
    clap = mix(*((level, fall(hiss(RATE, 0.24, 11 + i, 900, 6500), RATE, down, 0.0, wait))
                 for i, (wait, level, down) in enumerate(((0.0, .8, 190), (0.011, .8, 190), (0.022, 1, 26)))))
    hits = ((CONGA_LOW, "conga low", drop(196, 610, 13), -22, .8),
            (CONGA_HIGH, "conga high", drop(293.7, 880, 17), 14, .7),
            (SLAP, "conga slap", drive(mix((0.5, partials(RATE, 0.1, ((720, 1, 50, 0, 0), (1240, .8, 60, 0, 0)))),
                                           (1, fall(hiss(RATE, 0.08, 7, 1500, 9000), RATE, 75))), 1.6), 14, .6),
            (COWBELL, "cowbell", drive(partials(RATE, 0.3, ((587, 1, 16, 0, 0), (845, .9, 18, 0, 1),
                (1174, .3, 30, 0, 0), (2535, .25, 40, 0, 0))), 2.0), 30, .5),
            (TAMBOURINE, "tambourine", mix((1, fall(hiss(RATE, 0.2, 8, 6500, 15000), RATE, 22)),
                                           (0.12, partials(RATE, 0.2,
                                               ((7340, 1, 18, 0, 0), (9120, 1, 20, 0, 1), (11030, 1, 22, 0, 2))))),
                                               -34, .45),
            (CLAP, "clap", clap, 0, .7))
    font.preset(128, 0, "Strut Percussion",
                [font.zone(font.sample(name, sound, RATE, 60, peak=peak), (key, key), root=key, pan=pan, release=2.0,
                           **({"group": 1} if key in (CONGA_HIGH, SLAP) else {}))
                 for key, name, sound, pan, peak in hits])
    return font.bytes()


# ---- The song --------------------------------------------------------------------------------------

FINGER, POP, SYNTH = patch(7), patch(0), patch(10)  # 6-op A: ELEC BASS, SOLID BASS, SYN-BASS 2
CLAVINET, CLAV = patch(7), patch(15)  # 6-op B
HAMMOND, BRASS6, TRUMPET = patch(1), patch(30), patch(31)  # 6-op C


def song():
    s = Tune("Ninety-Cent Strut", 106, 0, "g", "dorian", "sus4", (1, 4, 7, 8), "1/4")
    s.head.append("repeat rate=1/16 gate=0.4 velocity=0.9")
    s.fx(clouds_mode="stretch", clouds_position=0.12, clouds_size=0.42, clouds_density=0.45, clouds_texture=0.55,
         clouds_pitch=0,
         clouds_feedback=0.1, clouds_reverb=0.42, clouds_level=0.7)
    s.fx(delay_time="1/32", delay_feedback=0.22, delay_tone=0.46, delay_width=1, delay_level=0.68)
    s.fx(pump_source=3, pump_release=0.3)
    s.macro(1, 0, cutoff="4:-0.4", timbre="4:0.35", sendb="4:0.4")
    s.macro(2, 0, cutoff="2:-0.55", level="3:-0.75")

    # 1: the bass. A lock on HARMONICS plays the popped notes with another of the 32 patches.
    pop = f"lock.harmonics={POP}", "lock.timbre=0.85"
    s.track(1, "plaits", dict(level=0.86, sendb=0.04),
            dict(model="6op-a", harmonics=FINGER, timbre=0.62, morph=0.5, cutoff=0.8, reso=0.05, decay=0.6, fxsend=0))
    vamp = steps((1, "G1", 120, 1.6), (3, "G1", 62, .4), (4, "G2", 108, .6, *pop), (7, "F2", 98, .8),
                 (8, "G2", 92, .6, *pop), (10, "D2", 92, .8),
                 (11, "F2", 102, .9), (13, "Bb1", 108, 1.2), (15, "Bb1", 78, .5), (16, "B1", 92, .8),
                 (17, "C2", 118, 1.6), (19, "C2", 62, .4), (20, "C3", 106, .6, *pop), (23, "Bb2", 98, .8),
                 (24, "C3", 90, .6, *pop), (26, "G2", 92, .8),
                 (27, "A2", 100, .9), (29, "Bb1", 106, .9), (30, "D2", 88, .7), (31, "F2", 100, .8),
                 (32, "F#2", 88, .6))
    s.pattern(1, 1, vamp, 32)
    climb = steps((1, "Bb1", 120, 1.5), (3, "Bb1", 70, .5), (4, "Bb2", 106, .6, *pop), (6, "F2", 96, .8),
                  (7, "Bb1", 90, .6), (9, "A1", 116, 1.5),
                  (11, "A1", 70, .5), (12, "A2", 104, .6, *pop), (14, "E2", 94, .8), (15, "G2", 90, .6),
                  (16, "G#1", 84, .6),
                  (17, "G1", 120, 1.5), (19, "G1", 70, .5), (20, "G2", 106, .6, *pop), (22, "D2", 96, .8),
                  (23, "F2", 96, .8), (25, "C2", 116, 1.5),
                  (27, "C2", 70, .5), (28, "C3", 104, .6, *pop), (30, "G1", 94, .8), (31, "A1", 98, 1.2))
    turn = {**{at: e for at, e in climb.items() if at < 25},
            **steps((25, "D2", 118, 1.5), (27, "D2", 72, .5), (28, "D3", 108, .6, *pop), (29, "C3", 92, .6, *pop),
                    (30, "A1", 94, .7), (31, "F#1", 104, .9), (32, "A1", 90, .7))}
    s.pattern(1, 2, {**climb, **later(turn, 32)}, 64)
    s.pattern(1, 3, steps((1, "G1", 120, 1), (4, "G2", 112, .5, *pop), (7, "G2", 96, .5, *pop), (15, "F2", 96, .6),
                          (16, "F#2", 92, .6), (17, "G1", 118, 1),
                          (20, "G2", 110, .5, *pop), (23, "Bb2", 98, .5, *pop), (24, "C3", 104, .5, *pop),
                          (28, "D2", 98, .6, "ratchet=2"), (29, "F2", 102, .8),
                          (31, "D2", 96, .6), (32, "F2", 92, .6)), 32)
    square = f"lock.harmonics={SYNTH}", "lock.timbre=0.55", "lock.level=0.71"
    s.pattern(1, 4, {**vamp, **later(steps((1, "G1", 122, 1), (4, "G1", 104, .6), (7, "G1", 110, .8),
                                           (11, "Bb1", 104, .8), (12, "C2", 100, .6), (13, "C#2", 96, .6),
                                           (14, "D2", 108, 1.2), (17, "G1", 122, .8, *square),
                                           (18, "G2", 96, .5, *pop), (20, "F2", 104, .6, *square),
                                           (23, "D2", 104, .6, *square), (25, "G1", 124, 6, *square)), 32)}, 64)

    # 2: the break. Slice N is step N, note 35 + N.
    s.track(2, "sampler", dict(level=0.64, pan=0.5, pump=0.08),
            dict(start=0, end=1, slices=16, pitch=0, cutoff=1, reso=0, decay=1, fxsend=0.05),
            "breaks/strut stereo.wav", strut_break(106))
    whole = {at: (35 + at, 104) for at in range(1, 17)}
    s.pattern(2, 1, {**whole, **later(whole, 16), 24: (36, 96), 26: (43, 90),
                     30: (40, 88, "lock.pitch=3", "cond=2:2"), 31: (47, 92), 32: (40, 104, "ratchet=2")}, 32)
    s.pattern(2, 2, {**whole, 8: (50, 100), 12: (43, 100, "cond=2:2"), 16: (43, 96, "ratchet=2", "cond=4:4")})
    chop = {1: (36, 110), 3: (36, 90), 4: (39, 104), 5: (40, 110), 7: (40, 84, "lock.pitch=-4"), 8: (50, 100),
            9: (36, 108, "lock.pitch=-3"), 11: (46, 100),
            12: (47, 96, "ratchet=2"), 13: (48, 112), 14: (48, 80, "lock.pitch=5"), 15: (50, 100),
            16: (51, 92, "ratchet=3"),
            17: (36, 110), 19: (45, 100), 20: (46, 96), 21: (40, 112), 22: (42, 88),
            23: (43, 90, "ratchet=4", "lock.pitch=7"), 25: (45, 104), 27: (36, 100),
            28: (39, 96), 29: (40, 110), 30: (40, 100, "ratchet=2", "lock.pitch=2"),
            31: (40, 106, "ratchet=3", "lock.pitch=4"), 32: (40, 112, "ratchet=4", "lock.pitch=7")}
    s.pattern(2, 3, chop, 32)
    s.pattern(2, 4, {**whole, **later(whole, 16), **{32 + at: (35 + at, 112) for at in (1, 4, 7, 11, 13, 14)},
                     **{45 + k: (40, 100, f"ratchet={r}") for k, r in ((2, 3), (3, 4))},
                     49: (36, 116), 52: (39, 104), 55: (40, 110), 57: (36, 120), 58: (50, 90, "lock.pitch=-5")}, 64)

    # 3: kick and snare under the break, the source of the pump. The kick is tuned to G.
    s.track(3, "drum", dict(level=0.76),
            dict(tune=0.458, length=0.34, punch=0.72, noise=0.42, cutoff=0.96, reso=0, decay=0.5, fxsend=0.02))
    K, S, HAT, OPEN = 36, 38, 42, 46
    s.pattern(3, 1, {1: (K, 118), 4: (K, 88), 5: (S, 108), 10: (K, 100), 11: (K, 92), 13: (S, 112),
                     16: (S, 50, "prob=60")})
    s.pattern(3, 2, {1: (K, 122), 4: (K, 92), 5: (S, 112), 7: (K, 84, "cond=2:2"), 10: (K, 104), 11: (K, 94),
                     13: (S, 116), 15: (OPEN, 66), 16: (S, 60, "cond=2:2")})
    s.pattern(3, 3, {1: (K, 118), 5: (K, 110), 9: (K, 114), 13: (K, 110), 11: (HAT, 70, "ratchet=2"),
                     16: (K, 84, "cond=2:2")})
    s.pattern(3, 4,
              {**{at + 16 * bar: (K if at in (1, 4, 10, 11) else S, 116 if at in (1, 5, 13) else 92)
                  for at in (1, 4, 5, 10, 11, 13) for bar in (0, 1)},
                **{32 + at: (K, 120) for at in (1, 4, 7, 11, 14)}, 45: (S, 112), 47: (S, 104, "ratchet=3"),
               48: (S, 112, "ratchet=4"), 49: (K, 124), 52: (S, 116), 55: (K, 116), 57: (K, 126)},
               64)

    # 4: clavinet, between the notes of the bass.
    s.track(4, "plaits", dict(level=0.7, pan=0.32, sendb=0.42, trim=1),
            dict(model="6op-b", harmonics=CLAVINET, timbre=0.6, morph=0.45, cutoff=0.86, reso=0.12, decay=0.5,
                 fxsend=0.06))
    wah = lambda v: f"lock.cutoff={v}"
    s.pattern(4, 1, steps((2, "G4", 78, .5), (3, "Bb4", 92, .5), (5, "G5", 108, .7, wah(.95)), (6, "F5", 88, .5),
                          (8, "D5", 98, .6), (10, "C5", 84, .5), (11, "D5", 96, .6),
                          (14, "Bb4", 90, .5), (15, "C5", 84, .5), (16, "D5", 94, .5), (18, "C5", 82, .5),
                          (19, "D5", 92, .5), (21, "G5", 108, .7, wah(.95)), (22, "E5", 90, .5),
                          (24, "D5", 98, .6), (26, "Bb4", 84, .5), (27, "C5", 96, .6), (30, "E5", 92, .5),
                          (31, "G5", 100, .6), (32, "Bb4", 84, .5, "prob=70")), 32)
    s.pattern(4, 2, steps((3, "F5", 94, .5), (4, "D5", 86, .5), (7, "F5", 98, .6), (11, "E5", 94, .5),
                          (12, "C5", 86, .5), (15, "E5", 98, .6), (19, "D5", 94, .5), (20, "Bb4", 86, .5),
                          (23, "D5", 98, .6), (27, "Bb4", 94, .5), (28, "C5", 88, .5), (31, "E5", 98, .5),
                          (32, "G5", 92, .5)), 32)
    dirty = f"lock.harmonics={CLAV}"
    s.pattern(4, 3, {at: (n(p), v, f"gate={g}", dirty, "lock.level=0.62", wah(c)) for at, p, v, g, c in (
        (1, "G4", 104, .8, .5), (3, "G4", 88, .5, .56), (4, "Bb4", 98, .6, .62), (6, "C5", 96, .6, .68),
        (7, "C#5", 92, .5, .74), (8, "D5", 104, 1.2, .82), (11, "F5", 98, .6, .9),
        (12, "D5", 90, .5, .8), (14, "C5", 94, .6, .7), (15, "Bb4", 92, .5, .6), (16, "G4", 96, .6, .5))})
    s.pattern(4, 4, {**steps((2, "G4", 78, .5), (3, "Bb4", 92, .5), (5, "G5", 108, .7), (6, "F5", 88, .5),
                             (8, "D5", 98, .6), (11, "D5", 96, .6), (14, "Bb4", 90, .5),
                             (16, "D5", 94, .5), (18, "C5", 82, .5), (19, "D5", 92, .5), (21, "G5", 108, .7),
                             (22, "E5", 90, .5), (24, "D5", 98, .6), (27, "C5", 96, .6), (30, "E5", 92, .5),
                             (33, "G4", 112, .8), (36, "Bb4", 104, .6), (39, "D5", 110, .8), (43, "F5", 104, .6),
                             (44, "F5", 98, .6), (45, "E5", 98, .6), (46, "D5", 108, 1.2),
                             (49, "G5", 114, .6), (52, "F5", 106, .6), (55, "D5", 106, .6),
                             (57, "G4", 116, 3, "lock.sendb=0.9", "lock.fxsend=0.5"))}, 64)

    # 5: a guitar that is mostly scratched. MORPH damps the string, and only the accents ring.
    ring = "lock.morph=0.46", "lock.timbre=0.62"
    s.track(5, "plaits", dict(level=0.88, pan=0.72, sendb=0.34, trim=-5),
            dict(model="string", harmonics=0.25, timbre=0.5, morph=0.1, cutoff=0.94, reso=0.05, decay=0.4,
                 fxsend=0.05))
    scratch = lambda a, b, accents: {at: (n(b if at in accents else a),
                                          112 if at in accents else (74, 46, 66, 52)[(at - 1) % 4],
                                          f"gate={1.2 if at in accents else .4}",
                                          *(ring if at in accents else ())) for at in range(1, 17)}
    s.pattern(5, 1, {**scratch("D5", "F5", (3, 8, 14)), **later(scratch("D5", "E5", (3, 8, 11)), 16)}, 32)
    s.pattern(5, 2, steps((3, "D5", 104, 1, *ring), (5, "F5", 110, 1.5, *ring), (8, "D5", 60, .4),
                          (11, "C5", 104, 1, *ring), (13, "E5", 110, 1.5, *ring), (16, "C5", 60, .4),
                          (19, "Bb4", 104, 1, *ring), (21, "D5", 110, 1.5, *ring), (24, "Bb4", 60, .4),
                          (27, "Bb4", 104, 1, *ring), (29, "E5", 110, 1.5, *ring), (30, "E5", 64, .4),
                          (31, "D5", 70, .4), (32, "C5", 66, .4)), 32)
    s.pattern(5, 3, {**scratch("G5", "G5", (5, 13)), 7: (n("G5"), 84, "ratchet=2", "gate=0.4"),
                     15: (n("G5"), 88, "ratchet=3", "gate=0.4")})

    # 6: the horns: a chord on each key from C4, three ways to play it, and percussion in bank 128.
    s.track(6, "soundfont", dict(level=0.68, pan=0.5, sendb=0.2, pump=0.15),
            dict(bank=0, preset=0, detune=0.53, stereo=1, cutoff=0.9, reso=0, decay=1, fxsend=0.14),
            "strut.sf2", strut_font())
    falls, swell = "lock.preset=0.5", "lock.preset=1"
    s.pattern(6, 1, steps((23, 61, 96, .6), (24, 61, 104, .6), (26, 61, 112, 3, falls), (55, 61, 96, .6),
                          (56, 61, 102, .6), (57, 60, 106, 7.5, swell)), 64)
    hook = [(1, 62, 112, .8), (6, 62, 104, .8), (8, 62, 96, .6), (11, 63, 108, .8), (13, 63, 112, 1.6),
            (17, 66, 112, .8), (22, 66, 104, .8), (24, 66, 96, .6)]
    s.pattern(6, 2, {**steps(*hook, (27, 61, 108, .8), (29, 61, 112, 3, falls)),
                     **later(steps(*hook, (27, 65, 110, .8), (29, 65, 112, .8), (30, 65, 100, .5), (32, 65, 112, .8)),
                             32)}, 64)
    drum = lambda key, vel, *more: (key, vel, "gate=1", "lock.bank=1", "lock.level=0.82", *more)
    s.pattern(6, 3,
              {at: drum(*e)
               for at, e in {1: (CONGA_LOW, 100), 3: (CONGA_HIGH, 70), 4: (SLAP, 104), 5: (COWBELL, 92),
                             7: (CONGA_HIGH, 96), 8: (CONGA_HIGH, 78), 9: (COWBELL, 84), 11: (CONGA_LOW, 104),
                             12: (CONGA_LOW, 84), 13: (CLAP, 104), 14: (CONGA_HIGH, 88, "ratchet=2"), 15: (SLAP, 98),
                             16: (TAMBOURINE, 84), 20: (SLAP, 104), 21: (CLAP, 100),
                             23: (CONGA_HIGH, 96, "ratchet=3"), 25: (COWBELL, 92), 26: (COWBELL, 70),
                             27: (CONGA_LOW, 104), 29: (CLAP, 106), 30: (CONGA_HIGH, 90), 31: (CLAP, 92),
                             32: (CONGA_LOW, 96, "ratchet=2")}.items()},
               32)
    s.pattern(6, 4, steps((23, 61, 96, .6), (24, 61, 104, .6), (26, 61, 112, 3, falls), (33, 60, 116, .7),
                          (36, 60, 106, .5), (39, 66, 112, .8), (43, 64, 106, .6), (44, 64, 100, .5),
                          (45, 65, 104, .5), (46, 65, 112, 1.2), (49, 66, 118, .6), (52, 64, 110, .5),
                          (55, 65, 112, .6), (57, 66, 122, 6, falls, "lock.sendb=0.6")), 64)

    # 7: an organ in the verse, and the hook in the chorus: six hits a bar, always at the same places.
    s.track(7, "plaits", dict(level=0.63, pan=0.44, sendb=0.18, pump=0.25),
            dict(model="6op-c", harmonics=BRASS6, timbre=0.5, morph=0.45, cutoff=0.82, reso=0, decay=0.6,
                 fxsend=0.12))
    organ = f"lock.harmonics={HAMMOND}", "lock.level=0.48"
    s.pattern(7, 1, steps((1, "F4", 84, 6, *organ), (8, "F4", 90, 1, *organ), (11, "F4", 88, 4, *organ),
                          (17, "E4", 84, 6, *organ), (24, "E4", 90, 1, *organ), (27, "E4", 88, 2, *organ),
                          (30, "G4", 86, 1, *organ), (31, "A4", 90, 1.6, *organ)), 32)
    line = lambda *notes: steps(*((at, p, 114 if at in (1, 6, 13) else 100, g)
                                  for (at, g), p in zip(((1, 1.4), (3, 1.4), (6, 1.4), (8, 2), (11, 1.4), (13, 3)),
                                                        notes)))
    tune = {**line("D5", "F5", "G5", "F5", "E5", "C5"), **later(line("D5", "Bb4", "C5", "D5", "C5", "Bb4"), 16),
            31: (n("G4"), 104, "gate=1.6"),
            **later(line("D5", "F5", "G5", "F5", "E5", "G5"), 32),
            **later(line("F5", "D5", "F5", "G5", "F5", "D5"), 48), 63: (n("C5"), 100, "gate=0.8"),
            64: (n("D5"), 96, "gate=0.8")}
    del tune[29]
    tune[29] = (n("Bb4"), 108, "gate=1.6")
    s.pattern(7, 2, tune, 64)
    s.pattern(7, 3,
              {at: (*e, f"lock.harmonics={TRUMPET}", "lock.level=0.75") if (at - 1) // 16 % 2 else e
               for at, e in tune.items()},
               64)
    s.pattern(7, 4, {**steps((33, "G4", 116, .8), (36, "Bb4", 106, .6), (39, "D5", 112, .9), (43, "F5", 108, .6),
                             (44, "F5", 100, .5), (45, "F#5", 104, .5), (46, "G5", 116, 1.6),
                             (49, "G5", 118, .7), (52, "F5", 110, .6), (55, "D5", 110, .7),
                             (57, "G5", 122, 5, "lock.sendb=0.8")),
                     **steps((1, "F4", 84, 6, *organ), (8, "F4", 90, 1, *organ), (11, "F4", 88, 4, *organ),
                             (17, "E4", 84, 6, *organ), (27, "E4", 88, 2, *organ))}, 64)

    # 8: a small synth, 2-op FM. Twelve steps in the verse, then the solo.
    s.track(8, "plaits", dict(level=0.73, pan=0.6, sendb=0.3),
            dict(model="2op-fm", harmonics=0.48, timbre=0.42, morph=0.62, cutoff=0.7, reso=0.3, decay=0.42,
                 fxsend=0.14))
    s.pattern(8, 1, steps((3, "D5", 78, .6, wah(.5)), (5, "F5", 84, .6, wah(.62)), (8, "G5", 88, .8, wah(.74)),
                          (10, "D5", 72, .5, "prob=70"), (11, "Bb4", 80, .6, wah(.56))), 12)
    bright = lambda v: f"lock.timbre={v}"
    s.pattern(8, 2, steps(
        (1, "G4", 100, 1), (2, "Bb4", 92, 1), (3, "C5", 96, 1), (4, "D5", 110, 2, bright(.56)), (6, "F5", 104, 1),
        (7, "D5", 96, 1), (8, "C5", 92, 1), (10, "D5", 112, 2.6, bright(.6)),
        (13, "Bb4", 96, 1), (14, "C5", 98, 1), (15, "Bb4", 92, 1), (16, "G4", 96, 1),
        (17, "E5", 114, 3, bright(.62)), (20, "D5", 98, 1), (21, "C5", 98, 1), (22, "Bb4", 94, 1), (23, "C5", 104, 2),
        (26, "G4", 92, 1), (27, "A4", 94, 1), (28, "Bb4", 96, 1),
        (29, "C5", 98, 1), (30, "D5", 102, 1), (31, "E5", 106, 1), (32, "G5", 110, 1),
        (33, "Bb5", 118, 3, bright(.7)), (36, "A5", 104, 1), (37, "G5", 104, 1), (38, "F5", 100, 1),
        (39, "D5", 106, 2), (41, "F5", 108, 1, "ratchet=2"), (42, "G5", 104, 1), (43, "D5", 100, 1),
        (44, "C5", 98, 1), (45, "D5", 112, 3, bright(.6)), (48, "F5", 96, 1),
        (49, "G5", 114, 1), (50, "E5", 100, 1), (51, "C5", 98, 1), (52, "Bb4", 94, 1), (53, "C5", 104, 2),
        (55, "E5", 104, 1), (56, "G5", 106, 1), (57, "A5", 116, 2, bright(.72)),
        (59, "G5", 104, 1), (60, "E5", 102, 1), (61, "D5", 108, 1, "ratchet=3"), (62, "C5", 98, 1),
        (63, "Bb4", 98, 1), (64, "A4", 96, 1)), 64)

    #         T1 T2 T3 T4 T5 T6 T7 T8
    s.scene(4, (1, 1, 1, 1, 1, 1, 1, 1), muted="1,3,6,7,8")
    s.scene(4, (1, 1, 1, 1, 1, 1, 1, 1), muted="6,7,8")
    s.scene(8, (1, 1, 2, 1, 1, 1, 1, 1))
    s.scene(8, (2, 2, 2, 2, 2, 2, 2, 1), muted="8")
    s.scene(4, (3, 3, 3, 3, 3, 3, 1, 1), muted="7,8")
    s.scene(8, (1, 1, 2, 1, 1, 1, 1, 2), muted="7")
    s.scene(8, (2, 2, 2, 2, 2, 2, 3, 1))
    s.scene(4, (4, 4, 4, 4, 1, 4, 4, 1), muted="5,8")
    return s
