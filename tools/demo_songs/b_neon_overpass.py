"""Synthwave at 108, F# minor: Neon Overpass. Also the helpers that the other b_ modules share."""
from make_demos import Song, note


def dx7(name, algo, feedback, ops, pitch=((99, 99, 99, 0), (50, 50, 50, 50)), lfo=(35, 0, 0, 0), wave=0, pms=0, sync=1):
    """A DX7 voice as the 128 bytes of a bulk dump, in hex, for a `patch` record.

    ops: operator 1 to 6, each a dict: ratio (coarse, fine), level, rates, levels, and if needed detune (-7..7),
    vel (0..7), scale (rates, 0..7), low and high (level scaling to both sides of `at`), fixed.
    pitch: rates and levels of the pitch envelope. 50 is no change. lfo: speed, delay, pitch depth, amp depth.
    """
    out = []
    for op in reversed(ops):  # the dump starts with operator 6
        coarse, fine = op.get("ratio", (1, 0))
        out += op.get("rates", (99, 50, 40, 60))
        out += op.get("levels", (99, 90, 0, 0))
        out += [op.get("at", 39), op.get("low", 0), op.get("high", 0), 0, (op.get("detune", 0) + 7) << 3 | op.get("scale", 0),
                op.get("vel", 0) << 2, op.get("level", 0), coarse << 1 | op.get("fixed", 0), fine]
    out += [*pitch[0], *pitch[1], algo - 1, sync << 3 | feedback, *lfo, pms << 4 | wave << 1 | 1, 24]
    out += name.upper().ljust(10)[:10].encode()
    assert len(out) == 128 and all(0 <= b < 128 for b in out), name
    return bytes(out).hex()


def seq(text, vel=100, at=0, up=0, **lock):
    """Steps from words like `5:c#5:3:96/cond=1:2/ratchet=2`: step, note, length in steps, velocity, more fields.

    `at` is added to the steps, `up` to the notes, and `lock` puts the same locks on every step.
    """
    steps = {}
    for word in text.split():
        head, *more = word.split("/")
        step, pitch, *rest = head.split(":")
        gate = rest[0] if rest and rest[0] else None
        loud = int(rest[1]) if len(rest) > 1 else vel
        more = ([f"gate={gate}"] if gate else []) + more + [f"lock.{k}={v}" for k, v in lock.items()]
        steps[int(step) + at] = (note(int(pitch) if pitch.isdigit() else pitch) + up, loud, *more)
    return steps


def euclid(hits, length, rotate=0):
    """The steps that the EUCLID and ROTATE knobs make (ApplyEuclidean in Sequencer.cpp). The file has to hold both."""
    return sorted((i + rotate) % length + 1 for i in range(length) if i * hits % length < hits)


def fill_rests(s, *tracks):
    """Gives the steps without a note the pitch of the note before, so that what VARIATION or a pad switches on is in key."""
    for track in tracks:
        used = {}
        for line in s.body:
            word = line.split()
            if word[0] == "step" and int(word[1]) == track:
                used.setdefault(int(word[2]), {})[int(word[3])] = int(word[4 + (word[4] == "active=off")][5:])
        length = {int(w[2]): int(w[3][7:]) for w in map(str.split, s.body) if w[0] == "pattern" and int(w[1]) == track}
        for slot, notes in used.items():
            last = notes[max(notes)]
            for n in range(1, length.get(slot, 16) + 1):
                last = notes.get(n, last)
                if n not in notes:
                    s.body.append(f"step {track} {slot} {n} active=off note={last} vel=92")


def start_on_scene_1(s):
    """Loading a project does not apply its first scene, so every track has to name the pattern itself."""
    for i, line in enumerate(s.body):
        if line.startswith("track "):
            _, number, engine, rest = line.split(" ", 3)
            s.body[i] = f"track {number} {engine} pattern={s.scenes[0][1][int(number) - 1]} {rest}"
    return s


KICK, SNARE, HAT, OPEN = 36, 38, 42, 46

# Three pairs of operators, each a carrier with its modulator. The carriers stand 1 : 1.5 : 2.25, root, fifth and
# ninth, so one note is a chord that is neither major nor minor and fits on every step of the scale.
_carrier = dict(rates=(97, 38, 28, 52), levels=(99, 90, 72, 0), vel=3)
_modulator = dict(rates=(99, 42, 28, 50), levels=(99, 80, 58, 0), vel=4)
NEON_STACK = dx7("Neon Stack", 5, 6, [
    dict(_carrier, ratio=(1, 0), level=99, detune=1), dict(_modulator, ratio=(1, 0), level=86, detune=-1),
    dict(_carrier, ratio=(1, 50), level=95, detune=-2), dict(_modulator, ratio=(1, 50), level=82, detune=1),
    dict(_carrier, ratio=(2, 12), level=89, detune=7), dict(_modulator, ratio=(1, 12), level=78, detune=3)])

# Six slow sines: the same chord with its octave and twelfth, two of them beating around the root.
_sine = dict(rates=(46, 35, 30, 38), levels=(99, 97, 94, 0), vel=1)
NIGHT_PAD = dx7("Night Pad", 32, 4, [
    dict(_sine, ratio=(1, 0), level=93, detune=-4), dict(_sine, ratio=(1, 0), level=93, detune=4),
    dict(_sine, ratio=(1, 50), level=90, detune=1), dict(_sine, ratio=(2, 12), level=87, detune=7),
    dict(_sine, ratio=(3, 0), level=80, detune=-3), dict(_sine, ratio=(2, 0), level=84, detune=3)],
    lfo=(32, 30, 5, 0), pms=2)

# Roots of the four bars of each pattern, and what the arpeggio plays over them.
CHORDS = {
    1: (("f#2", "f#3 c#4 f#4 a4 c#5 a4 f#4 c#4"), ("d2", "d3 a3 d4 f#4 a4 f#4 d4 a3"),
        ("a1", "e3 a3 c#4 e4 a4 e4 c#4 a3"), ("e2", "e3 b3 e4 g#4 b4 g#4 e4 b3")),
    2: (("d2", "d3 a3 d4 f#4 c#5 a4 f#4 d4"), ("e2", "e3 b3 e4 g#4 b4 g#4 e4 b3"),
        ("f#2", "f#3 c#4 f#4 a4 c#5 a4 f#4 c#4"), ("a1", "e3 a3 c#4 e4 b4 a4 e4 c#4")),
    3: (("d2", "d3 a3 d4 f#4 c#5 a4 f#4 d4"), ("e2", "e3 b3 e4 g#4 b4 g#4 e4 b3"),
        ("c#2", "c#3 g#3 c#4 e4 g#4 e4 c#4 g#3"), ("f#2", "f#3 c#4 f#4 a4 c#5 f#5 a5 c#6")),
    4: (("b1", "b3 d4 f#4 b4 d5 b4 f#4 d4"), ("d2", "a3 d4 f#4 a4 d5 a4 f#4 d4"),
        ("e2", "b3 e4 g#4 b4 e5 b4 g#4 e4"), ("c#2", "c#4 f4 g#4 c#5 f5 c#5 g#4 f4"))}


def neon_drums(s):
    s.track(1, "drum", dict(level=0.79), dict(tune=0.47, length=0.4, punch=0.75, noise=0.45, cutoff=1, reso=0, decay=0.5, fxsend=0))
    four = {n: (KICK, 120) for n in (1, 5, 9, 13)}
    offs = {n: (OPEN, 92) for n in (3, 7, 11, 15)}
    s.pattern(1, 1, {**four, **offs, **{n: (HAT, 60) for n in (2, 6, 10, 14)}, 16: (HAT, 66, "prob=60")})
    s.pattern(1, 2, {**{n: (HAT, 62 if n % 4 == 3 else 36, f"prob={100 if n % 2 else 70}") for n in range(1, 17)}, 15: (OPEN, 50, "cond=2:2")})
    s.pattern(1, 3, {**four, **offs, **{n: (HAT, 66) for n in (2, 4, 6, 8, 10, 12, 14)}, 8: (KICK, 84, "cond=2:4"),
                     16: (KICK, 92, "ratchet=2", "cond=4:4")})
    # The build: quarters, eighths, sixteenths, and nothing on the last beat.
    build = {n: (KICK, 112) for n in range(1, 33, 4)}
    build.update({n: (KICK, 96 + n // 4) for n in range(33, 49, 2)})
    build.update({n: (KICK, 90 + 3 * (n - 49)) for n in range(49, 61)})
    s.pattern(1, 4, build, length=64)


def neon_snare(s):
    s.track(2, "plaits", dict(level=0.80, sendb=0),
            dict(model="snare", harmonics=0.62, timbre=0.45, morph=0.56, cutoff=0.95, reso=0, decay=0.6, fxsend=0.42))
    s.pattern(2, 1, {5: (55, 116), 13: (55, 118), 8: (55, 46, "prob=40"), 16: (55, 58, "ratchet=2", "cond=2:2")})
    # Without its noise and tuned down, the same model is a tom.
    tom = ("lock.harmonics=0.08", "lock.morph=0.68", "lock.fxsend=0.55")
    back = {n: (55, 118) for n in range(5, 64, 8)}
    back.update({56: (50, 104, *tom), 58: (50, 108, *tom, "lock.pan=0.3"), 59: (50, 100, *tom, "lock.pan=0.3"),
                 60: (45, 110, *tom, "lock.pan=0.5"), 62: (41, 114, *tom, "lock.pan=0.7"), 63: (41, 104, *tom, "lock.pan=0.7"),
                 64: (38, 116, *tom), 24: (55, 60, "cond=2:2"), 40: (55, 64, "ratchet=3", "prob=50")})
    s.pattern(2, 2, back, length=64)
    # Half time for the break: one wide snare a bar.
    s.pattern(2, 3, {9: (52, 118, "lock.fxsend=0.8", "lock.morph=0.7"), 25: (52, 120, "lock.fxsend=0.8", "lock.morph=0.7"),
                     31: (41, 90, *tom), 32: (38, 98, *tom, "ratchet=2")}, length=32)
    roll = {n: (55, 62 + n) for n in (5, 13, 21, 29)}
    roll.update({n: (55, 40 + n, f"lock.cutoff={0.5 + n / 130:.3f}") for n in range(33, 49, 2)})
    roll.update({n: (55 + (n - 49) // 4, 78 + 3 * (n - 49), "ratchet=" + ("2" if n < 53 else "3" if n < 57 else "4")) for n in range(49, 61)})
    s.pattern(2, 4, roll, length=64)


def neon_bass(s):
    s.track(3, "daisy", dict(level=0.91, pump=0.42),
            dict(shape=0.34, detune=0.32, fold=0.1, sub=0.6, cutoff=0.5, reso=0.25, decay=0.3, fxsend=0))
    gallop = ((1, 0, 112), (3, 0, 92), (4, 0, 84), (5, 0, 104), (7, 12, 100), (8, 0, 84), (9, 0, 108), (11, 0, 92), (12, 12, 88),
              (13, 0, 104), (15, 7, 96), (16, 12, 90))
    for slot in (1, 2, 3):
        steps = {}
        for bar, (root, _) in enumerate(CHORDS[slot]):
            for n, up, vel in gallop:
                more = ["gate=0.85"] + ([f"lock.cutoff={0.48 + 0.04 * bar + (0.14 if up else 0):.2f}"] if slot != 1 or up else [])
                steps[bar * 16 + n] = (note(root) + up, vel, *more)
        if slot == 3:  # the song ends on a long low note that opens its fold
            steps = {n: v for n, v in steps.items() if n <= 48}
            steps[49] = (note("f#1") + 12, 112, "gate=16", "lock.decay=1", "lock.cutoff=0.42", "lock.fold=0.4", "lock.level=0.8")
        s.pattern(3, slot, steps, length=64)
    steps = {}
    for bar, (root, _) in enumerate(CHORDS[4]):
        for n in range(1, 17, 2):
            at = bar * 16 + n
            steps[at] = (note(root), 88 + bar * 8, "gate=1.6", f"lock.cutoff={0.34 + at / 190:.3f}", f"lock.fold={at / 200:.3f}")
    del steps[63], steps[61]
    s.pattern(3, 4, steps, length=64)


def neon_chords(s):
    s.track(4, "dx7", dict(level=0.71, pan=0.42, sendb=0.22, pump=0.35, trim=5),
            dict(algo=5, ratio=0.5, index=0.5, feedback=6, cutoff=0.84, reso=0.05, decay=0.5, fxsend=0.24))
    s.body.append("patch 4 dx7=" + NEON_STACK)
    root = {1: ("f#3", "d3", "a3", "e3"), 2: ("d3", "e3", "f#3", "a3"), 3: ("d3", "e3", "c#3", "f#3"), 4: ("b2", "d3", "e3", "c#3")}
    for slot, rhythm in ((1, ((4, 2, 88), (7, 1, 74), (11, 3, 92))), (2, ((1, 2.5, 104), (4, 2.5, 96), (7, 1.5, 92), (9, 5, 104), (15, 1.5, 90))),
                         (3, ((1, 2.5, 104), (4, 2.5, 96), (7, 1.5, 92), (9, 7, 104))), (4, ((1, 14, 90),))):
        steps = {}
        for bar, name in enumerate(root[slot]):
            for n, gate, vel in rhythm:
                steps[bar * 16 + n] = (note(name), vel, f"gate={gate}")
        if slot == 3:
            steps = {n: v for n, v in steps.items() if n <= 49}
            steps[49] = (note("f#3"), 110, "gate=15", "lock.index=0.62")
        if slot == 4:  # the last bar pushes
            steps.update({49: (49, 100, "gate=3"), 52: (49, 100, "gate=3"), 55: (49, 104, "gate=2"), 57: (49, 112, "gate=3.5", "lock.index=0.66")})
        s.pattern(4, slot, steps, length=64)


def neon_lead(s):
    s.track(5, "daisy", dict(level=0.56, pan=0.54, sendb=0.36, pump=0.12),
            dict(shape=0.6, detune=0.42, fold=0.12, sub=0.18, cutoff=0.8, reso=0.12, decay=1, fxsend=0.26))
    # The hook climbs one step of the scale with every bar: three, three and two sixteenths, then a long note.
    hook = seq("1:a4:2.5 4:a4:2.5 7:b4:1.6 9:c#5:5.5 15:a4:1.7 "
               "17:b4:2.5 20:b4:2.5 23:c#5:1.6 25:e5:5.5 31:b4:1.7 "
               "33:c#5:2.5 36:c#5:2.5 39:e5:1.6 41:f#5:5.5 47:e5:1.7 49:e5:2.5 "
               "52:c#5:2.5/cond=1:2 55:b4:1.6/cond=1:2 57:c#5:7/cond=1:2 "
               "51:f#5:1.7/cond=2:2 53:g#5:2.7/cond=2:2 56:a5:8/cond=2:2/lock.fold=0.3", 108)
    for n in (9, 25, 41):
        hook[n] += ("lock.fold=0.3", "lock.sendb=0.5")
    s.pattern(5, 2, hook, length=64)
    s.pattern(5, 1, seq("1:c#5:6:116 9:a4:3 12:b4:3 15:c#5:9 33:e5:6:116 41:c#5:3 44:b4:3 47:g#4:10", 112, shape=0.42), length=64)
    s.pattern(5, 3, seq("1:a4:2.5 4:a4:2.5 7:b4:1.6 9:c#5:5.5 15:a4:1.7 17:b4:2.5 20:b4:2.5 23:c#5:1.6 25:e5:5.5 31:f#5:1.7 "
                        "33:g#5:2.5 36:g#5:2.5 39:f#5:1.6 41:e5:3 44:c#5:4.5 49:f#5:14/lock.fold=0.3/lock.sendb=0.6", 108), length=64)
    rise = seq("1:f#4:7 9:b4:7 17:a4:7 25:d5:7 33:b4:7 41:e5:7 49:f5:3 52:f5:3 55:g#5:2", 98)
    rise[57] = (note("c#6"), 112, "gate=4", "lock.fold=0.4", "lock.sendb=0.7")
    for n in rise:  # from triangle to a narrow pulse
        if n < 57:
            rise[n] += (f"lock.shape={0.05 + n / 60:.3f}",)
    s.pattern(5, 4, rise, length=64)


def neon_arp(s):
    s.track(6, "plaits", dict(level=0.66, sendb=0.26, pump=0.4),
            dict(model="phase-dist", harmonics=0.4, timbre=0.3, morph=0.6, cutoff=0.92, reso=0.12, decay=0.28, fxsend=0.12))
    for slot, bars in CHORDS.items():
        steps = {}
        for bar, (_, names) in enumerate(bars):
            for n in range(16):
                at = bar * 16 + n + 1
                bright = 0.3 + 0.2 * (0.5 - abs(at / 64 - 0.5)) * 2 if slot != 4 else 0.28 + at / 220
                steps[at] = (note(names.split()[n % 8]), 96 if n % 4 == 0 else 74, f"lock.pan={0.22 if n % 2 else 0.78}",
                             f"lock.timbre={bright:.3f}")
        if slot == 3:
            steps = {n: v for n, v in steps.items() if n <= 57}
        if slot == 4:
            steps = {n: v for n, v in steps.items() if n <= 60}
        s.pattern(6, slot, steps, length=64)


def neon_pad(s):
    s.track(7, "dx7", dict(level=0.62, pan=0.5, pump=0.55, trim=6),
            dict(algo=32, ratio=0.5, index=0.5, feedback=4, cutoff=0.72, reso=0.1, decay=0.5, fxsend=0.45))
    s.body.append("patch 7 dx7=" + NIGHT_PAD)
    s.pattern(7, 1, seq("1:f#3:16 17:d3:16 33:a3:16 49:e3:16", 96), length=64)
    s.pattern(7, 2, seq("1:d3:16 17:e3:16 33:f#3:16 49:a3:16", 100), length=64)
    s.pattern(7, 3, seq("1:d3:16 17:e3:16 33:c#3:16 49:f#3:16", 100), length=64)
    # One note for the whole build. The steps without a note only move CUTOFF and RESO, as AUTO records them.
    sweep = seq("1:b2:64/lock.cutoff=0.3", 104)
    s.pattern(7, 4, sweep, length=64)
    for n in range(5, 64, 4):
        s.body.append(f"step 7 4 {n} active=off note=47 vel=104 lock.cutoff={0.3 + n / 110:.3f} lock.reso={n / 200:.3f}")


def neon_choir(s):
    s.track(8, "plaits", dict(level=0.54, pan=0.62, sendb=0.3, pump=0.3),
            dict(model="formant", harmonics=0.5, timbre=0.52, morph=0.5, cutoff=0.72, reso=0.05, decay=1, fxsend=0.36))
    s.pattern(8, 1, seq("1:c#5:2.5 4:c#5:2.5 7:e5:1.6 9:f#5:7 33:c#5:2.5 36:c#5:2.5 39:b4:1.6 41:a4:7 "
                        "57:g#4:3/cond=2:2 60:b4:4/cond=2:2", 84), length=64)
    s.pattern(8, 2, seq("1:f#4:7 9:a4:7 17:g#4:7 25:b4:7 33:a4:7 41:c#5:7 49:c#5:7 57:e5:7", 92, timbre=0.6), length=64)
    s.pattern(8, 3, seq("1:f#4:7 9:a4:7 17:g#4:7 25:b4:7 33:e5:7 41:g#4:7 49:a4:15", 92), length=64)
    vowels = seq("1:d4:16 17:f#4:16 33:g#4:16 49:g#4:11", 90)
    vowels = {n: v + (f"lock.timbre={0.36 + n / 160:.3f}", f"lock.harmonics={0.3 + n / 160:.3f}") for n, v in vowels.items()}
    s.pattern(8, 4, vowels, length=64)


def song():
    s = Song("Neon Overpass", 108, 0, "f#", "minor")
    s.head[-1] = "key root=f# scale=minor chord=7th follow=3,4,5,6,7,8"
    s.head.append("repeat rate=1/16t gate=0.5 velocity=0.8")
    s.fx(clouds_mode="granular", clouds_position=0.25, clouds_size=0.7, clouds_density=0.78, clouds_texture=0.75,
         clouds_pitch=12, clouds_feedback=0.25, clouds_reverb=0.72, clouds_level=0.68)
    s.fx(delay_time="1/4", delay_feedback=0.38, delay_tone=0.36, delay_width=0.9, delay_level=0.66, delay_toclouds=0.1)
    s.fx(pump_source=1, pump_release=0.42)
    s.macro(1, 0, cutoff="3:0.4", timbre="6:0.35", fold="5:0.4", reso="3:0.2")
    s.macro(2, 0, sendb="5:0.4", fxsend="2:0.4")
    for part in (neon_drums, neon_snare, neon_bass, neon_chords, neon_lead, neon_arp, neon_pad, neon_choir):
        part(s)
    # A pattern of four bars starts again only every four bars of the song, so every scene is a multiple of that.
    #        T1 T2 T3 T4 T5 T6 T7 T8
    s.scene(4, (2, 1, 1, 1, 1, 1, 1, 1), muted="1,2,3,4,5")
    s.scene(8, (1, 1, 1, 1, 1, 1, 1, 1), muted="5")
    s.scene(4, (4, 4, 4, 4, 4, 4, 4, 4), muted="5")
    s.scene(8, (3, 2, 2, 2, 2, 2, 2, 2), muted="8")
    s.scene(4, (2, 3, 1, 1, 1, 1, 1, 1), muted="3,4,8")
    s.scene(4, (4, 4, 4, 4, 4, 4, 4, 4))
    s.scene(8, (3, 2, 2, 2, 2, 2, 2, 2))
    s.scene(4, (1, 1, 3, 3, 3, 3, 3, 3))
    fill_rests(s, 3, 5)
    return start_on_scene_1(s)
