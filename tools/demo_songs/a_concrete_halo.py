"""Concrete Halo: peak-time techno at 134, F harmonic minor.

The drum kit is three Plaits models on tracks 3, 4 and 5, so the kick that everything ducks under is on track 3. The
hook is a folded sine on track 1, and a swarm of saws follows it. All four macros have all of their four targets.
"""
from demo_songs.a_glitter_tax import FULL, bars, turn
from make_demos import Song


def dx7_voice(name, algorithm, feedback, operators, transpose=24):
    """The 128 bytes of a DX7 voice, for a patch line. operators: 1 to 6 as (ratio, output level, rates, levels, detune
    from -7 to 7, how much velocity counts from 0 to 7)."""
    packed = b""
    for ratio, output, rates, levels, detune, touch in reversed(operators):
        coarse = int(ratio)
        fine = round((ratio / (coarse or 0.5) - 1) * 100)
        packed += bytes([*rates, *levels, 39, 0, 0, 0, (detune + 7) << 3, touch << 2, output, coarse << 1, fine])
    packed += bytes([99, 99, 99, 99, 50, 50, 50, 50, algorithm - 1, 8 | feedback, 35, 0, 0, 0, 0, transpose])
    return (packed + name.encode()[:10].ljust(10)).hex()


HALO_BELL = dx7_voice("HALO BELL", 5, 5, (
    (1, 99, (99, 52, 34, 50), (99, 78, 0, 0), 0, 3), (3.5, 74, (99, 62, 40, 50), (99, 60, 0, 0), 0, 5),
    (1, 92, (99, 58, 38, 50), (99, 70, 0, 0), 3, 3), (1.41, 66, (99, 55, 40, 50), (99, 55, 0, 0), -2, 5),
    (2, 84, (99, 66, 46, 55), (99, 60, 0, 0), -3, 3), (7, 62, (99, 72, 50, 55), (99, 40, 0, 0), 0, 6)))

KICK, CLAP, HAT = 29, 57, 62  # the kick is tuned to F


def song():
    # The song is in F harmonic minor. The pads play all twelve notes, so CHORDS moves one shape in semitones.
    s = Song("Concrete Halo", 134, 0, "f", "chromatic")
    s.head[-1] += " chord=sus4"
    s.head.append("repeat rate=1/16t gate=0.4 velocity=0.8")
    s.fx(clouds_mode="granular", clouds_position=0.3, clouds_size=0.66, clouds_density=0.80, clouds_texture=0.82,
         clouds_pitch=0,
         clouds_feedback=0.3, clouds_reverb=0.72, clouds_level=0.74, clouds_freeze="off")
    # Every second repeat falls together with the next note of the hook, which moves in threes.
    s.fx(delay_time="1/16d", delay_feedback=0.62, delay_tone=0.82, delay_width=1, delay_level=0.66,
         delay_toclouds=0.15)
    s.fx(pump_source=3, pump_release=0.6)
    # OPEN, STRIP (kick and bass go, the lead stays in the air), SPACE and SPIN. Two of them are not at zero.
    s.head += ["macro 1 value=0.3 cutoff=1:0.3 timbre=1:0.35 cutoff=6:0.35 reso=6:0.3",
               "macro 2 value=0 level=3:-0.9 level=6:-0.8 sendb=1:0.45 fxsend=4:0.5",
               "macro 3 value=0.25 fxsend=1:0.5 sendb=4:0.5 sendb=7:0.45 fxsend=2:0.4",
               "macro 4 value=0.5 pan=5:-0.36 pan=7:0.4 harmonics=2:0.22 decay=7:-0.3"]

    # ---- The hook: 3+3+3+3+2+2 over four bars of Fm, Fm, Db and C7.
    s.track(1, "plaits", dict(level=0.93, sendb=0.26, pump=0.3),
            dict(model="waveshaper", harmonics=0.62, timbre=0.42, morph=0.28, cutoff=0.80, reso=0.12, decay=0.30,
                 fxsend=0.14))
    beat = (1, 4, 7, 10, 13, 15)
    line = lambda *names: {at: (n, v, FULL) for at, n, v in zip(beat, names, (116, 98, 106, 96, 110, 100))}
    knock = {}
    for n in range(64):  # one note, and a filter that opens for four bars, with and without notes
        cutoff = f"cutoff={0.40 + 0.42 * n / 63 + 0.04 * (n % 3 == 0):.3f}"
        if n % 16 + 1 in beat:
            knock[n + 1] = ("f4", 110 if n % 16 == 0 else 96, FULL, "lock." + cutoff,
                            f"lock.timbre={0.15 + 0.45 * n / 63:.3f}")
        else:
            knock[n + 1] = turn("f4", cutoff)
    s.pattern(1, 1, knock, length=64)
    hook = bars(line("f4", "c5", "g#4", "g4", "f4", "e4"), line("f4", "c5", "g#4", "a#4", "c5", "g#4"),
                line("f4", "c#5", "c5", "a#4", "g#4", "f4"), line("g4", "a#4", "g#4", "g4", "e4", "g4"))
    accents = {4: 0.68, 20: 0.68, 36: 0.74, 45: 0.6, 52: 0.7, 61: 0.62}
    sung = {at: (*step, f"lock.timbre={accents[at]}") if at in accents else step for at, step in hook.items()}
    s.pattern(1, 2, sung, length=64)
    high = dict(sung)
    high.update({16: ("e4", 84, "cond=2:2"), 20: ("c5", 112, FULL, "lock.timbre=0.8", "lock.morph=0.12",
        "lock.harmonics=0.8", "lock.pan=0.35"),
                 31: ("g#5", 104, FULL, "lock.pan=0.65"), 36: ("c#5", 116, FULL, "lock.timbre=0.85",
                     "lock.morph=0.12", "lock.harmonics=0.8", "lock.pan=0.65"),
                 47: ("f5", 104, FULL, "lock.pan=0.35"), 48: ("g#5", 92, "prob=70", "lock.pan=0.35"),
                 55: ("c5", 112, FULL, "lock.timbre=0.75"),
                 61: ("e5", 112, "ratchet=2", "lock.timbre=0.7"), 63: ("g5", 116, "ratchet=3", "lock.timbre=0.8")})
    s.pattern(1, 3, high, length=64)
    calm = "lock.decay=0.62"
    s.pattern(1, 4, bars({1: ("f4", 88, "gate=6", calm), 7: ("c5", 84, "gate=6", calm),
                          13: ("g#4", 80, "gate=4", calm)}, {1: ("g4", 88, "gate=8", calm),
                              13: ("g#4", 76, "gate=4", calm)},
                         {1: ("f4", 88, "gate=6", calm), 7: ("c#5", 86, "gate=6", calm),
                          13: ("c5", 80, "gate=4", calm)}, {1: ("a#4", 88, "gate=6", calm),
                              7: ("g#4", 82, "gate=4", calm), 11: ("g4", 80, "gate=6", calm)}), length=64)

    # ---- Eight saws. In the break they carry a line that falls through the chords.
    s.track(2, "plaits", dict(level=0.76, sendb=0.12, pump=0.75),
            dict(model="swarm", harmonics=0.12, timbre=0.35, morph=0.95, cutoff=0.62, reso=0.15, decay=0.33,
                 fxsend=0.35))
    s.pattern(2, 1, {1: ("f3", 80, "gate=60", "lock.decay=1", "lock.cutoff=0.2",
                         "lock.level=0.46")} | {4 * n + 1: turn("f3", "decay=1", f"cutoff={0.2 + 0.025 * n:.3f}")
                                                for n in range(1, 16)}, length=64)
    stab = lambda n: {3: (n, 104), 6: (n, 84), 11: (n, 104), 14: (n, 88)}
    s.pattern(2, 2, bars(stab("f3"), {**stab("f3"), 16: ("g#3", 84)}, stab("c#3"),
                         {**stab("c3"), 14: ("e3", 92), 16: ("g3", 88)}), length=64)
    held = lambda n, gate, cutoff: (n, 100, f"gate={gate}", "lock.decay=1", f"lock.cutoff={cutoff}",
                                    "lock.level=0.49")
    fall = {1: held("g#4", 15.5, 0.50), 17: held("g4", 15.5, 0.56), 33: held("f4", 15.5, 0.62),
            49: held("e4", 11.5, 0.68), 61: held("g4", 3.5, 0.74)}
    s.pattern(2, 3, fall, length=64)
    push = {}
    for n in range(64):
        if n % 4 == 0 or (n >= 32 and n % 2 == 0) or n >= 48:
            push[n + 1] = (("f3", "f3", "c#3", "c3")[n // 16], 84 + n // 3, f"lock.cutoff={0.34 + 0.42 * n / 63:.3f}",
                           f"lock.level={0.44 + 0.15 * n / 63:.3f}")
    del push[63], push[64]
    s.pattern(2, 4, push, length=64)

    # ---- The kit.
    s.track(3, "plaits", dict(level=0.72), dict(model="bassdrum", harmonics=1, timbre=1, morph=0.24, cutoff=1,
                                                reso=0.05, decay=0.5, fxsend=0))
    four = {n: (KICK, 124) for n in (1, 5, 9, 13)}
    s.pattern(3, 1, four)
    s.pattern(3, 2, bars(four, four, four, {**four, 16: (KICK, 100), 12: (KICK, 84, "cond=1:2")}), length=64)
    # The build: it gets faster and quieter, so that the next first beat is the loudest one.
    faster = bars(four, four, {n: (KICK, 104 + n) for n in range(1, 17, 2)},
                  {n: (KICK, 84 + 2 * n, "lock.morph=0.12") for n in range(1, 13)})
    s.pattern(3, 3, {at: (*step, f"lock.level={0.64 - 0.0036 * at:.3f}") for at, step in faster.items()}, length=64)
    s.pattern(3, 4, {1: (KICK, 124, "lock.morph=0.4")}, length=64)

    s.track(4, "plaits", dict(level=0.72, pan=0.5, sendb=0.125),
            dict(model="snare", harmonics=0.92, timbre=0.55, morph=0.40, cutoff=0.95, reso=0.05, decay=0.5,
                 fxsend=0.12))
    claps = {5: (CLAP, 112), 13: (CLAP, 116)}
    s.pattern(4, 1, claps)
    s.pattern(4, 2, {**claps, 8: (CLAP, 52, "prob=60", "lock.level=0.55"),
                     15: (CLAP, 60, "cond=2:4", "lock.level=0.6"),
                     16: (CLAP, 84, "ratchet=3", "cond=4:4", "lock.level=0.62")})
    roll = {}
    for n in range(60):
        if n % 4 == 0 or (n >= 16 and n % 2 == 0) or n >= 32:
            roll[n + 1] = (CLAP + n // 12, 60 + n, "ratchet=2" if n >= 48 else "ratchet=1",
                           f"lock.level={0.24 + 0.17 * n / 63:.3f}", f"lock.morph={0.28 + 0.2 * n / 63:.3f}")
    s.pattern(4, 3, roll, length=64)
    s.pattern(4, 4, {13: (CLAP, 96, "lock.sendb=0.8", "lock.level=0.6")}, length=32)

    s.track(5, "plaits", dict(level=0.80, pan=0.32, pump=0.15),
            dict(model="hihat", harmonics=0.45, timbre=0.72, morph=0.2, cutoff=1, reso=0, decay=0.3, fxsend=0.02))
    offs = {n: (HAT, 112, "lock.morph=0.56") for n in (3, 7, 11, 15)}
    s.pattern(5, 1, offs)
    s.pattern(5, 2, {**{n: (HAT, 84 if n % 4 == 1 else 62) for n in range(1, 17)}, **offs})
    s.pattern(5, 3, {**{n: (HAT, 88 if n % 4 == 1 else 64, f"lock.pan={0.5 + 0.22 * (-1) ** (n // 2):.2f}")
                        for n in range(1, 33)}, **offs, **{n + 16: v for n, v in offs.items()},
                     8: (HAT, 84, "ratchet=2", "lock.pan=0.7"), 24: (HAT, 84, "ratchet=3", "lock.pan=0.25"),
                     32: (HAT, 90, "ratchet=4", "prob=75", "lock.pan=0.7")}, length=32)
    s.pattern(5, 4, {n: (HAT + 5, 70 + 20 * (n % 4 == 1), "lock.morph=0.68") for n in range(1, 17, 2)})

    # ---- Between the kicks. The second oscillator is an octave lower.
    s.track(6, "daisy", dict(level=0.86, pump=0.85), dict(shape=0.36, detune=0.2, fold=0.22, sub=0.62, cutoff=0.47,
        reso=0.33, decay=0.10, fxsend=0))
    roll6 = lambda n, up=None: {at: (up if up and at == 15 else n, v, *more) for at, v, *more in (
        (2, 74), (3, 112, "lock.cutoff=0.54"), (4, 88), (6, 74), (7, 112, "lock.cutoff=0.54"), (8, 88), (10, 74),
            (11, 112, "lock.cutoff=0.54"), (12, 88), (14, 74), (15, 112, "lock.cutoff=0.58"), (16, 88))}
    s.pattern(6, 1, {at: (step[0], step[1]) for at, step in roll6("f2").items()})
    s.pattern(6, 2, bars(roll6("f2"), roll6("f2", "g#2"), roll6("c#2"), roll6("c2", "e2")), length=64)
    s.pattern(6, 3, bars({**roll6("f2", "f3"), 8: ("c3", 92)}, {**roll6("f2", "g#2"), 8: ("f3", 92), 16: ("e3", 90)},
                         {**roll6("c#2", "c#3"), 8: ("g#2", 92)},
                         {**roll6("c2", "e2"), 8: ("c3", 92), 16: ("g2", 96, "ratchet=2")}), length=64)
    deep = {1: ("f2", 104, "gate=30", "lock.decay=1", "lock.cutoff=0.22", "lock.level=0.52"),
            33: ("c#2", 104, "gate=15", "lock.decay=1", "lock.cutoff=0.3", "lock.level=0.52"),
            49: ("c2", 104, "gate=12", "lock.decay=1", "lock.cutoff=0.34", "lock.level=0.52")}
    deep.update({n: turn("f2", "decay=1", f"cutoff={0.22 + 0.16 * n / 60:.3f}") for n in range(5, 61, 4)
                 if n not in deep})
    s.pattern(6, 4, deep, length=64)

    # ---- Twelve and fourteen steps against sixteen.
    s.track(7, "dx7", dict(level=0.92, pan=0.70, sendb=0.3, pump=0.25),
            dict(algo=5, ratio=0.5, index=0.52, feedback=5, cutoff=0.88, reso=0.05, decay=0.40, fxsend=0.22))
    s.body.append("patch 7 dx7=" + HALO_BELL)
    s.pattern(7, 1, {1: ("c5", 92), 4: ("g5", 78), 6: ("c6", 84), 9: ("g5", 74, "prob=80"), 11: ("f5", 80)},
              length=12)
    s.pattern(7, 2, {1: ("c5", 96), 3: ("c6", 76), 6: ("g5", 88), 8: ("c5", 70, "prob=75"), 9: ("f5", 84),
                     12: ("c6", 90, "ratchet=2")}, length=14)
    s.pattern(7, 3, {1: ("c6", 98), 3: ("g5", 80), 4: ("c5", 72), 6: ("f5", 90, "lock.index=0.72"),
                     8: ("c6", 76, "prob=70"), 9: ("g5", 94), 11: ("c5", 78),
                     12: ("f5", 88, "ratchet=3", "lock.index=0.66"),
                     14: ("c6", 90, "lock.index=0.75")}, length=14)
    s.pattern(7, 4, bars({5: ("c6", 70), 11: ("g#5", 64)}, {5: ("c6", 70), 11: ("g5", 64)},
                         {5: ("c#6", 72), 11: ("f5", 64)}, {5: ("a#5", 72), 9: ("g5", 66), 13: ("e5", 68)}),
              length=64)

    s.track(8, "plaits", dict(level=0.64, sendb=0.15, pump=0.45),
            dict(model="noise", harmonics=0.6, timbre=1, morph=0.04, cutoff=0.92, reso=0.1, decay=0.66, fxsend=0.25))
    crash = (102, 126, "gate=16", "lock.level=1", "lock.decay=0.85")
    s.pattern(8, 1, {1: crash}, length=64)
    rise = {n + 1: turn(64, "decay=1", f"cutoff={0.3 + 0.62 * n / 59:.3f}",
                        f"level={0.16 + 0.36 * (n / 59) ** 1.6:.3f}", f"harmonics={0.3 + 0.5 * n / 59:.3f}")
            for n in range(1, 60)}
    rise[1] = (64, 104, "gate=60", "lock.decay=1", "lock.cutoff=0.3", "lock.level=0.16", "lock.harmonics=0.3")
    s.pattern(8, 2, rise, length=64)
    s.pattern(8, 3, {**{1: crash}, **{n: (108, 84, "lock.decay=0.1", "lock.level=0.5") for n in range(19, 64, 4)}},
              length=64)
    wind = {n + 1: turn(80, "decay=1", f"cutoff={0.42 + 0.14 * (1 - abs(n - 32) / 32):.3f}", "level=0.42",
                        f"morph={0.3 + 0.2 * (1 - abs(n - 32) / 32):.3f}") for n in range(4, 64, 4)}
    wind[1] = (80, 96, "gate=63", "lock.decay=1", "lock.cutoff=0.42", "lock.level=0.42", "lock.morph=0.3")
    s.pattern(8, 4, wind, length=64)

    #        T1 T2 T3 T4 T5 T6 T7 T8
    s.scene(8, (1, 1, 1, 1, 1, 1, 1, 1), muted="1,4,7")
    s.scene(8, (1, 1, 1, 1, 2, 1, 1, 1), muted="2")
    s.scene(4, (1, 4, 3, 3, 1, 1, 1, 2), muted="6")
    s.scene(16, (2, 2, 2, 2, 2, 2, 2, 1))
    s.scene(8, (4, 3, 4, 4, 1, 4, 4, 4), muted="5")
    s.scene(4, (1, 4, 3, 3, 4, 4, 4, 2), muted="6")
    s.scene(16, (3, 2, 2, 2, 3, 3, 3, 3))
    s.scene(8, (1, 1, 1, 2, 1, 1, 1, 1), muted="1")
    return s
