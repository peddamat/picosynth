"""Zinc Roof Relay: roots reggae that turns into dub, at 74 in F# harmonic minor. A melodica made as a SoundFont, rain
on a tin roof, and locks on SEND B that throw single hits into a long echo."""
import math, random

from demo_songs.c_laundromat_moon import (Font, Tune, chord_zones, drive, fall, hiss, hz, later, looped, mix,
                                          partials,
                                          patch, pcm, steps, sweep, n)

RATE = 32000


# ---- Sounds ----------------------------------------------------------------------------------------

def yard(bpm):
    """One bar of rain that joins up with itself, then a siren of 1 s and thunder of 2 s. Stereo, 24 kHz."""
    rate = 24000
    bar = round(rate * 240 / bpm)
    drops, out = random.Random(74), []
    for side in range(2):
        rain = [0.0] * bar
        low = 0.0
        for i in range(bar):
            low += 0.25 * (drops.random() * 2 - 1 - low)
            rain[i] = 0.05 * low
        for _ in range(int(150 * bar / rate)):  # each drop rings the metal for a moment
            at, f = drops.randrange(bar), 900 * 2 ** (drops.random() * 2.4)
            level, down = 0.5 * drops.random() ** 3 + 0.04, 90 + 260 * drops.random()
            w, phase = 2 * math.pi * f / rate, drops.random() * 6
            for k in range(int(rate * 5 / down)):
                rain[(at + k) % bar] += level * math.exp(-k * down / rate) * math.sin(w * k + phase)
        phase, siren = 0.0, []
        for i in range(rate):
            t = i / rate
            wail = (5 / 12) * (0.5 - 0.5 * math.cos(2 * math.pi * 6 * t)) * (1 if t < 0.66 else 1.4)
            f = hz("C#5") * 2 ** wail * (1 + 0.004 * side)
            phase += 2 * math.pi * f / rate
            siren.append(0.55 * math.tanh(1.6 * math.sin(phase)) * min(1, t / 0.01, (1 - t) / 0.12))
        thunder, a, b = [], 0.0, 0.0
        for i in range(2 * rate):
            t = i / rate
            a += 0.05 * (drops.random() * 2 - 1 - a)
            b += 0.03 * (a - b)
            rolls = 0.55 * math.exp(-((t - 0.5 - 0.1 * side) / 0.16) ** 2) + 0.3 * math.exp(-((t - 1.0) / 0.2) ** 2)
            swell = min(1, t / 0.02) * (math.exp(-t * 2.1) + rolls)
            thunder.append((9 * b + 1.6 * a * math.exp(-t * 7)) * swell * min(1, (2 - t) / 0.4))
        top = max(map(abs, thunder))
        out.append([s * 0.9 for s in rain] + siren + [0.85 * s / top for s in thunder])
    return pcm(out, 0.85, rate), bar / rate


CHORDS = FM, BM, CS7, D, FM_HIGH, CS7_HIGH, BM_HIGH, DMAJ7 = (
    ("C#4", "F#4", "A4"), ("D4", "F#4", "B4"), ("C#4", "F4", "B4"), ("D4", "F#4", "A4"), ("F#4", "A4", "C#5"),
    ("F4", "G#4", "B4"),
    ("F#4", "B4", "D5"), ("F#4", "A4", "C#5", "D4"))

# The keys of the kit. DROP is kick, rim and hat together, because a track plays one note per step.
KICK, DROP, RIM, SNARE, HAT, OPEN, TIMBALE_HIGH, TIMBALE_LOW, SHAKER, CRASH = range(48, 58)


def zinc_font():
    font = Font()
    chop = {}
    for name in ("D4", "A4"):
        for hit, bright in (("soft", 0.45), ("hard", 1.0)):
            parts = [(k * (1 + 0.0004 * k * k), bright ** (k / 4) / k ** 0.9, 7 + 2.4 * k, 0)
                     for k in range(1, 12)] + [(2.004, 0.4, 9, 0), (3.99, 0.25 * bright, 16, 0)]
            wood = fall(hiss(RATE, 0.05, 1, 700, 5000), RATE, 120)
            chop[hit, n(name)] = font.sample(f"skank {name} {hit}",
                mix((1, looped(RATE, name, 1, 0.42, parts)[0]), (0.5 * bright, wood)), RATE, n(name), None, 0.55)
    layers = lambda hit: {root: s for (h, root), s in chop.items() if h == hit}
    font.preset(0, 0, "Zinc Skank",
                [font.zone(s, velocities=v, **z)
                 for hit, v in (("soft", (0, 92)), ("hard", (93, 127)))
                 for s, z in chord_zones(layers(hit), CHORDS, 48, 30, release=0.06)])
    pipes = {}
    for name in ("D4", "A4"):
        sound, rate, loop = looped(24000, name, 80, 0.01,
                                   [(r, a, 1, a)
                                    for r, a in ((1, .8), (2, .55), (3, .4), (4, .2), (6, .1), (8, .1), (81 / 80, .3),
                                                 (161 / 80, .2))])
        pipes[n(name)] = font.sample(f"pipes {name}", sound, rate, n(name), loop, 0.4)
    font.preset(0, 1, "Zinc Organ", [font.zone(s, **z) for s, z in chord_zones(pipes, CHORDS, 48, 46, attack=0.02,
        release=0.12, vibrato=9, vibrato_hz=6.3)])
    reed = {}
    for name in ("G#4", "D5", "A5"):
        tone = lambda k: (1.0 if k & 1 else 0.62) / k ** 0.8 * (1.5 if 900 < k * hz(name) < 2600 else 1)
        sound, rate, loop = looped(RATE, name, 40, 0.09, [(k, tone(k) * 0.4, 38, tone(k)) for k in range(1, 13)])
        breath = hiss(rate, 0.09, 5, 1500, 7000)
        sound = [s + (0.5 * breath[i] * (1 - i / len(breath)) if i < len(breath) else 0) for i, s in enumerate(sound)]
        reed[n(name)] = font.sample(f"reed {name}", sound, rate, n(name), loop, 0.55)
    split = ((0, 71, 68), (72, 77, 74), (78, 127, 81))
    font.preset(1, 0, "Zinc Melodica", [font.zone(reed[r], (a, b), pan=pan, cents=cents, attack=0.03, decay=1.5,
        sustain=3, release=0.13, vibrato=depth, vibrato_hz=speed, vibrato_after=0.28,
                                                  cutoff=2600, env_cutoff=1500, env_attack=0.06, env_decay=0.5,
                                                  env_sustain=350)
                                        for a, b, r in split for pan, cents, depth,
                                        speed in ((-28, -4, 14, 5.3), (28, 5, 11, 5.7))])
    skin = lambda f, more, down, seconds: drive(mix((1, sweep(RATE, seconds, f, more, 32, down)),
        (0.35, partials(RATE, 0.2, ((f * 1.59, 1, 22, 0, 0), (f * 2.3, .6, 30, 0, 0)))),
                                                    (0.4, fall(hiss(RATE, 0.05, int(f), 1200, 9000), RATE, 120))),
                                                    1.4)
    kick = drive(mix((1, sweep(RATE, 0.42, 48, 90, 34, 9)), (0.18, fall(hiss(RATE, 0.03, 1, 600, 3000), RATE, 170))),
                 1.6)
    rim = mix((1, partials(RATE, 0.1, ((1660, 1, 55, 0, 0), (2390, .6, 75, 0, 1), (820, .5, 60, 0, 0)))),
              (0.3, fall(hiss(RATE, 0.02, 2, 2000, 9000), RATE, 260)))
    snare = drive(mix((0.7, sweep(RATE, 0.18, 224, 60, 60, 26)),
                      (1, fall(hiss(RATE, 0.24, 3, 1300, 10000), RATE, 20))), 1.5)
    brass = lambda seconds, down, seed: mix(
        (1, fall(hiss(RATE, seconds, seed, 7000, 15000), RATE, down)),
        (0.07, partials(RATE, seconds, [(f, 1, down, 0, f) for f in (5870, 7310, 9240, 12100)])))
    shaker = [s * min(1.0, i / 900) * math.exp(-max(0, i - 900) / 600)
              for i, s in enumerate(hiss(RATE, 0.12, 8, 4500, 12000))]
    sound = {name: font.sample(name, data, RATE, 60, peak=peak) for name, data, peak in (
        ("kick", kick, .95), ("rim", rim, .7), ("snare", snare, .7), ("hat", brass(0.08, 60, 4), .42),
        ("open", brass(0.36, 10, 5), .42), ("timbale high", skin(392, 60, 13, 0.4), .65),
        ("timbale low", skin(294, 50, 11, 0.45), .7), ("shaker", shaker, .35), ("crash", brass(1.3, 3.4, 6), .5))}
    hit = lambda key, name, pan=0, **more: font.zone(sound[name], (key, key), root=key, pan=pan, release=2.0, **more)
    font.preset(128, 0, "Yard Kit", [hit(KICK, "kick"), hit(DROP, "kick"), hit(DROP, "rim", 12),
                                     hit(DROP, "hat", -20, group=1), hit(RIM, "rim", 12), hit(SNARE, "snare", 6),
                                     hit(HAT, "hat", -20, group=1), hit(OPEN, "open", -20, group=1),
                                     hit(TIMBALE_HIGH, "timbale high", 26), hit(TIMBALE_LOW, "timbale low", 38),
                                     hit(SHAKER, "shaker", -36), hit(CRASH, "crash", -10)])
    return font.bytes()


# ---- The song --------------------------------------------------------------------------------------

MOOGER = patch(1)  # 6-op A: Mooger Low
DRUM, LATIN, WOOD, KETTLE = patch(26), patch(28), patch(27), patch(24)  # 6-op B
HAMMOND, ORGAN3 = patch(1), patch(2)  # 6-op C


def song():
    s = Tune("Zinc Roof Relay", 74, 0.42, "f#", "harmonic-minor", "triad", (1, 2, 5, 6), "1/2")
    s.head.append("repeat rate=1/8t gate=0.55 velocity=0.85")
    s.fx(clouds_mode="loop", clouds_position=0.38, clouds_size=0.55, clouds_density=0.4, clouds_texture=0.42,
         clouds_pitch=0, clouds_feedback=0.3, clouds_reverb=0.62, clouds_level=0.68)
    s.fx(delay_time="1/4d", delay_feedback=0.6, delay_tone=0.35, delay_width=0.85, delay_level=0.76,
         delay_toclouds=0.34)
    s.fx(pump_source=3, pump_release=0.36)
    s.macro(1, 0, sendb="2:0.8", fxsend="2:0.3", cutoff="2:-0.25")
    s.macro(2, 0, cutoff="3:-0.3", level="4:-0.75", timbre="1:0.35")
    throw = lambda v=1: f"lock.sendb={v}"

    # 1: the organ bubbles between the beats, one 6-op C patch for the low hand and one for the high.
    s.track(1, "plaits", dict(level=0.5, pan=0.36, sendb=0.05, pump=0.3),
            dict(model="6op-c", harmonics=HAMMOND, timbre=0.42, morph=0.5, cutoff=0.66, reso=0.05, decay=0.5,
                 fxsend=0.12))
    high = f"lock.harmonics={ORGAN3}"

    def bubble(at, low, top):
        """Half a bar: steps 2, 3, 4 and 6, 7, 8."""
        return steps(*((at + k, note, vel, .7, *more) for k, note, vel, *more in (
            (1, low, 82), (2, top, 104, high), (3, low, 76), (5, low, 82), (6, top, 108, high), (7, low, 78))))

    s.pattern(1, 1, {**bubble(1, "F#3", "A4"), **bubble(9, "A3", "C#5"), **bubble(17, "F#3", "B4"),
                     **bubble(25, "G#3", "B4")}, 32)
    s.pattern(1, 2, {**bubble(1, "F#3", "A4"), **bubble(9, "A3", "D5"), **bubble(17, "G#3", "C#5"),
                     **bubble(25, "F3", "B4"), **bubble(33, "F#3", "A4"), **bubble(41, "A3", "C#5"),
                     **bubble(49, "F#3", "D5"), **bubble(57, "G#3", "C#5")}, 64)
    s.pattern(1, 3, steps((3, "C#5", 108, .8, high, throw(.9)), (30, "B4", 104, .7, high),
                          (31, "F5", 108, .8, high, throw(.9)), (47, "A4", 108, .8, high, throw(.8)),
                          (59, "F4", 92, .7), (60, "G#4", 96, .7), (61, "B4", 104, .7),
                          (63, "C#5", 110, 1, high, throw(1))), 64)

    # 2: the skank, on every offbeat. One key is one chord.
    font = zinc_font()
    s.track(2, "soundfont", dict(level=0.86, pan=0.6, sendb=0.06, pump=0.12),
            dict(bank=0, preset=0, detune=0.5, stereo=0.8, cutoff=0.8, reso=0.05, decay=0.55, fxsend=0.1), "zinc.sf2",
            font)
    chops = lambda at, *keys: steps(*((at + 2 + 4 * i, k, 106 if i & 1 else 98, .6) for i, k in enumerate(keys)))
    s.pattern(2, 1, {**chops(1, 48, 48, 52, 48), 8: (48, 74, "gate=0.5"), **chops(17, 49, 49, 50, 53),
                     32: (50, 78, "gate=0.5", "prob=70")}, 32)
    s.pattern(2, 2, {**chops(1, 51, 51, 55, 51), 8: (51, 74, "gate=0.5"), **chops(17, 50, 50, 53, 50),
                     24: (50, 74, "gate=0.5"), **chops(33, 52, 48, 52, 48), 40: (48, 74, "gate=0.5"),
                     **chops(49, 54, 49, 53, 50), 64: (53, 88, "ratchet=3", "gate=0.4")}, 64)
    s.pattern(2, 3, steps((3, 52, 112, .8, throw()), (31, 53, 108, .8, throw(.9)), (35, 52, 112, .8, throw()),
                          (55, 54, 104, .6, throw(.6)), (59, 53, 100, .6), (63, 53, 112, .8, throw())), 64)
    long = "lock.preset=1", "lock.level=0.6"
    s.pattern(2, 4, steps((1, 48, 90, 15, *long), (17, 49, 90, 7.8, *long), (25, 50, 92, 7.6, *long),
                          (33, 48, 92, 14, *long), (59, 48, 104, .7), (63, 52, 112, .8, throw())), 64)

    # 3: the bass. It leads, and the pump takes the organ down under it.
    s.track(3, "plaits", dict(level=0.7, pan=0.5),
            dict(model="6op-a", harmonics=MOOGER, timbre=0.72, morph=0.5, cutoff=0.52, reso=0.05, decay=0.6,
                 fxsend=0))
    riddim = steps((1, "F#1", 118, 1.8), (3, "F#1", 96, .9), (4, "A1", 92, .8), (5, "C#2", 114, 2),
                   (8, "C#2", 88, .7), (9, "B1", 106, 1.6), (11, "A1", 102, 1.6), (13, "F#1", 114, 2.6),
                   (17, "B1", 118, 1.8), (19, "B1", 96, .9), (20, "D2", 92, .8), (21, "F#2", 114, 2),
                   (24, "D2", 88, .7), (25, "C#2", 112, 1.6), (27, "B1", 100, .9), (28, "G#1", 94, .8),
                   (29, "F1", 114, 2), (31, "G#1", 98, 1.4))
    s.pattern(3, 1, riddim, 32)
    s.pattern(3, 2, steps((1, "D2", 118, 3), (5, "A1", 104, 1.6), (7, "D2", 98, .9), (8, "D2", 86, .7),
                          (9, "F#2", 112, 2), (12, "D2", 90, .8), (13, "A1", 108, 2.4),
                          (17, "C#2", 118, 3), (21, "G#1", 104, 1.6), (23, "C#2", 98, .9), (24, "C#2", 86, .7),
                          (25, "F2", 112, 2), (28, "C#2", 90, .8), (29, "B1", 104, 1.6), (31, "G#1", 100, 1.4),
                          (33, "F#1", 118, 3), (37, "C#2", 104, 1.6), (39, "F#1", 98, .9), (40, "F#1", 86, .7),
                          (41, "A1", 112, 2), (44, "F#1", 90, .8), (45, "C#2", 106, 1.6), (47, "A1", 100, 1.4),
                          (49, "B1", 118, 3), (53, "F#1", 104, 1.6), (55, "B1", 98, .9), (57, "C#2", 114, 1.6),
                          (59, "C#2", 98, .9), (60, "B1", 92, .8), (61, "G#1", 106, 1.6), (63, "F1", 104, 1.4)), 64)
    s.pattern(3, 3, {**riddim, **later({at: e for at, e in riddim.items() if at < 9}, 32),
                     **steps((49, "B1", 118, 1.8), (51, "B1", 96, .9), (52, "D2", 92, .8),
                             (53, "F#2", 114, 2, "lock.cutoff=0.66"), (57, "C#2", 114, 7, "lock.cutoff=0.7"))}, 64)
    s.pattern(3, 4, steps((1, "F#1", 118, 6), (17, "B1", 114, 6), (25, "C#2", 114, 6), (33, "F#1", 120, 14)), 64)

    # 4: one drop: kick and rim on 2 and 4, nothing heavy on 1.
    s.track(4, "soundfont", dict(level=0.75, pan=0.5),
            dict(bank=1, preset=0, detune=0.5, stereo=1, cutoff=0.95, reso=0, decay=1, fxsend=0.05), "zinc.sf2", font)
    beat = {1: (HAT, 86), 3: (HAT, 100), 4: (HAT, 58), 5: (DROP, 118), 7: (HAT, 100), 8: (HAT, 62), 9: (HAT, 86),
            11: (HAT, 100), 12: (HAT, 56, "prob=75"), 13: (DROP, 120), 15: (OPEN, 78), 16: (HAT, 60)}
    fill = {57: (SNARE, 104), 58: (TIMBALE_HIGH, 92), 59: (TIMBALE_HIGH, 104, "ratchet=2"), 60: (TIMBALE_HIGH, 96),
            61: (DROP, 118), 62: (TIMBALE_LOW, 100, "ratchet=3"),
            63: (TIMBALE_LOW, 112, "ratchet=2"), 64: (TIMBALE_LOW, 104, throw(.7))}
    four = {**beat, **later(beat, 16), 28: (RIM, 88), **later(beat, 32), **later(beat, 48)}
    s.pattern(4, 1, {**{at: e for at, e in four.items() if at < 57}, **fill}, 64)
    # steppers: the kick on every beat
    walk = {**beat, 1: (KICK, 112), 9: (KICK, 112), 5: (DROP, 116), 10: (RIM, 66, "cond=2:2")}
    s.pattern(4, 2, {**walk, **later(walk, 16), **later(walk, 32),
                     **{at: e for at, e in later(walk, 48).items() if at < 61}, 1: (CRASH, 104), 17: (KICK, 112),
                     30: (SNARE, 84, "ratchet=3"),
                     61: (DROP, 116), 62: (SNARE, 92, "ratchet=3"), 63: (SNARE, 112),
                     64: (TIMBALE_LOW, 108, "ratchet=2")}, 64)
    dub = {at: e for at, e in beat.items() if at not in (15, 16)}
    s.pattern(4, 3, {**dub, 13: (DROP, 120, throw(.8)), **later(dub, 16), 28: (RIM, 100, throw(.9)),
                     **later({k: e for k, e in dub.items() if k < 12}, 32), 45: (SNARE, 118, throw()),
                     **later({k: e for k, e in dub.items() if k < 9}, 48), 59: (RIM, 104, "ratchet=3", throw(.7)),
                     61: (DROP, 120), 63: (TIMBALE_HIGH, 108, "ratchet=2", throw())}, 64)
    s.pattern(4, 4, {5: (RIM, 96, throw(.6)), 13: (RIM, 100), 29: (RIM, 104, throw(.8)), 37: (DROP, 112),
                     57: (TIMBALE_HIGH, 96, "ratchet=3"), 59: (TIMBALE_HIGH, 104, "ratchet=2"),
                     61: (TIMBALE_LOW, 108, "ratchet=3"),
                     63: (SNARE, 116, throw(.8))}, 64)

    # 5: the melodica.
    s.track(5, "soundfont", dict(level=0.8, pan=0.46, sendb=0.24),
            dict(bank=0.5, preset=0, detune=0.5, stereo=1, cutoff=0.84, reso=0, decay=1, fxsend=0.24), "zinc.sf2",
            font)
    first = steps((1, "C#5", 108, 2.8), (4, "D5", 92, .9), (5, "C#5", 104, 1.8), (7, "B4", 96, 1.8),
                  (9, "A4", 104, 2.8), (12, "B4", 90, .9), (13, "C#5", 106, 3.6),
                  (17, "D5", 108, 2.8), (20, "C#5", 92, .9), (21, "B4", 104, 1.8), (23, "A4", 96, 1.8),
                  (25, "G#4", 104, 2.8), (28, "A4", 90, .9), (29, "F4", 106, 3.4))
    second = {**{at: e for at, e in first.items() if at < 13}, **steps((13, "C#5", 104, 1.8), (15, "F#5", 110, 1.8),
        (17, "D5", 108, 2.8), (20, "C#5", 92, .9), (21, "B4", 104, 1.8), (23, "A4", 96, 1.8),
                                                                       (25, "G#4", 104, 1.8), (27, "B4", 98, .9),
                                                                       (28, "G#4", 92, .9),
                                                                       (29, "F4", 106, 3.4, throw(.9)))}
    s.pattern(5, 1, {**first, **later(second, 32)}, 64)
    s.pattern(5, 2, steps((1, "F#5", 110, 3.6), (5, "A5", 104, 1.8), (7, "F#5", 98, 1.8), (9, "D5", 106, 3.6),
                          (13, "F#5", 104, 3.4), (17, "F5", 110, 3.6), (21, "G#5", 104, 1.8), (23, "F5", 98, 1.8),
                          (25, "C#5", 108, 5.6), (31, "F5", 96, 1.8), (33, "F#5", 110, 3.6), (37, "A5", 106, 1.8),
                          (39, "G#5", 98, 1.8), (41, "F#5", 106, 3.6), (45, "C#5", 102, 3.4),
                          (49, "D5", 108, 2.8), (52, "C#5", 92, .9), (53, "B4", 104, 1.8), (55, "D5", 98, 1.8),
                          (57, "C#5", 106, 1.8), (59, "B4", 98, .9), (60, "A4", 92, .9), (61, "G#4", 104, 1.8),
                          (63, "F4", 106, 1.7, throw(.8))), 64)
    s.pattern(5, 3, steps((1, "C#5", 110, 2.8, throw(.7)), (4, "D5", 92, .9), (5, "C#5", 106, 2, throw(.9)),
                          (29, "F4", 96, 1.8), (31, "G#4", 104, 1.8, throw(.9)), (49, "D5", 108, 2.8),
                          (52, "C#5", 92, .9),
                          (53, "B4", 106, 2, throw())), 64)
    s.pattern(5, 4, steps((9, "A4", 98, 1.8), (11, "B4", 98, .9), (12, "C#5", 104, 4, throw(.8)),
                          (25, "G#4", 98, 1.8), (27, "A4", 92, .9), (28, "F4", 104, 4, throw(.7)),
                          (33, "F#4", 108, 12, throw(.6))), 64)

    # 6: a muted guitar plays the bass line two octaves up, or picks on its own over twelve steps.
    s.track(6, "plaits", dict(level=0.84, pan=0.28, sendb=0.12, trim=1),
            dict(model="string", harmonics=0.25, timbre=0.4, morph=0.2, cutoff=0.8, reso=0.05, decay=0.4,
                 fxsend=0.08))
    s.pattern(6, 1, {at: (e[0] + 24, max(60, e[1] - 8), "gate=0.6",
                          *(("ratchet=2",) if at in (8, 24) else ())) for at, e in riddim.items()}, 32)
    ring = "lock.morph=0.55"
    s.pattern(6, 2, steps((1, "F#4", 104, 2, ring), (4, "C#5", 92, 1.5), (6, "A4", 88, 1.5, "prob=80"),
                          (7, "C#5", 96, 1.5, ring), (10, "F#5", 100, 2, ring, "cond=1:2"),
                          (12, "D5", 84, 1, "cond=2:2")), 12)

    # 7: rain, a siren and thunder are parts of one stereo file. START and END pick them, PITCH moves them.
    sound, rain = yard(74)
    total = rain + 3
    s.track(7, "sampler", dict(level=0.62, pan=0.5, sendb=0.05), dict(start=0, end=round(rain / total, 6), slices=1,
        pitch=0, cutoff=0.8, reso=0, decay=1, fxsend=0.1), "yard/zinc roof.wav", sound)
    siren = f"lock.start={(rain + .005) / total:.3f}", f"lock.end={(rain + .98) / total:.3f}"
    thunder = f"lock.start={(rain + 1.01) / total:.3f}", "lock.end=1"
    s.pattern(7, 1, {1: (48, 104, "gate=16"), 17: (48, 104, "gate=16"), 33: (48, 104, "gate=16"),
                     49: (48, 104, "gate=8"), 57: (48, 100, "gate=7", *siren, throw(.6))}, 64)
    s.pattern(7, 2, {1: (48, 122, "gate=10", *thunder, throw(.3)), 17: (48, 96, "gate=16"), 33: (48, 96, "gate=8"),
                     41: (48, 92, "gate=5", *siren, "lock.pitch=-5"), 49: (48, 96, "gate=14"),
                     63: (48, 92, "gate=2", *siren, throw(.8))}, 64)
    s.pattern(7, 3, {15: (48, 92, "gate=1", *siren, throw(.8)), 45: (48, 90, "gate=2", *siren, "lock.pitch=3",
        throw(.7)), 57: (48, 88, "gate=1", "ratchet=3", *siren, "lock.pitch=-7")}, 64)
    s.pattern(7, 4, {1: (48, 104, "gate=16"), 17: (48, 104, "gate=16"),
                     33: (48, 126, "gate=14", *thunder, "lock.pitch=-4", throw(.5)), 49: (48, 100, "gate=16")}, 64)

    # 8: hand drums, all of them patches of 6-op B.
    s.track(8, "plaits", dict(level=0.7, pan=0.7, sendb=0.14), dict(model="6op-b", harmonics=DRUM, timbre=0.5,
        morph=0.45, cutoff=0.8, reso=0, decay=0.5, fxsend=0.12))
    deep, latin, wood = f"lock.harmonics={KETTLE}", f"lock.harmonics={LATIN}", f"lock.harmonics={WOOD}"
    s.pattern(8, 1, steps((1, "F#3", 104, 1, deep), (2, "F#3", 72, 1, deep), (6, "C#4", 90, 1), (7, "F#4", 98, 1),
                          (8, "F#4", 74, 1, "prob=70"), (9, "F#3", 100, 1, deep), (10, "F#3", 70, 1, deep),
                          (12, "C#4", 88, 1, latin), (14, "F#4", 96, 1, "ratchet=3", "cond=2:2"), (15, "C#4", 98, 1),
                          (16, "C#5", 78, 1, wood, "prob=60")))
    s.pattern(8, 2, steps((3, "C#5", 84, 1, wood), (6, "C#5", 74, 1, wood), (8, "F#4", 92, 1, latin),
                          (11, "C#5", 86, 1, wood), (14, "C#4", 90, 1), (15, "F#4", 84, 1, "prob=60")))

    #         T1 T2 T3 T4 T5 T6 T7 T8
    s.scene(4, (1, 4, 1, 4, 4, 2, 1, 1), muted="1,3,4,6,8")
    s.scene(4, (1, 1, 1, 1, 1, 1, 3, 1), muted="5,7,8")
    s.scene(4, (1, 1, 1, 1, 1, 1, 3, 2), muted="7")
    s.scene(4, (2, 2, 2, 2, 2, 2, 3, 2), muted="7")
    s.scene(4, (3, 3, 3, 3, 3, 1, 3, 1), muted="5,6")
    s.scene(4, (3, 3, 4, 4, 3, 2, 2, 1), muted="1,8")
    s.scene(4, (2, 2, 2, 2, 2, 1, 3, 1), muted="6,7")
    s.scene(4, (3, 4, 4, 4, 4, 2, 4, 1), muted="1,6,8")
    return s
