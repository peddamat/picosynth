"""Trap at 140, felt at half that, F harmonic minor: Zero Voltage. A struck-bar melody, a long bass with a falling start,
hats that roll in twos, threes and fours, and the words of the SPEECH model cut up as a hook."""
import math, random

from make_demos import RATE, Song, clap, note, wav
from demo_songs.b_neon_overpass import dx7, euclid, fill_rests, seq, start_on_scene_1
from demo_songs.b_save_point_sprint import number, words

KICK, OPEN = 36, 46

# Five carriers over one modulator (algorithm 24). Two of them make a pure fundamental, three get dirt from operator 6 so
# that small speakers have something to play. The pitch envelope starts an octave high and falls in 80 ms.
_low = dict(rates=(99, 27, 22, 50), levels=(99, 94, 0, 0), vel=2)
VOLT_808 = dx7("Volt 808", 24, 5, [
    dict(_low, ratio=(1, 0), level=99), dict(_low, ratio=(1, 0), level=99), dict(_low, ratio=(1, 0), level=97),
    dict(_low, ratio=(2, 0), level=86, rates=(99, 40, 26, 50)), dict(_low, ratio=(3, 0), level=78, rates=(99, 48, 30, 50)),
    dict(ratio=(1, 0), level=74, rates=(99, 42, 28, 50), levels=(99, 80, 40, 0), vel=4)],
    pitch=((99, 99, 99, 0), (50, 50, 50, 82)))

# Operator 6 at seven times the pitch strikes two carriers, and a chain with 3.5 gives the third its clang.
VOID_BELL = dx7("Void Bell", 19, 3, [
    dict(ratio=(1, 0), level=99, rates=(96, 34, 26, 44), levels=(99, 74, 0, 0), vel=3),
    dict(ratio=(3, 50), level=72, rates=(98, 44, 30, 50), levels=(99, 60, 0, 0), vel=5),
    dict(ratio=(1, 0), level=40, rates=(98, 40, 30, 50), levels=(99, 50, 0, 0), vel=3),
    dict(ratio=(2, 0), level=90, rates=(96, 42, 30, 46), levels=(99, 62, 0, 0), vel=4, detune=3),
    dict(ratio=(1, 0), level=92, rates=(96, 36, 28, 44), levels=(99, 70, 0, 0), vel=3, detune=-4),
    dict(ratio=(7, 0), level=66, rates=(99, 56, 40, 60), levels=(99, 40, 0, 0), vel=5)])

# The slices of the sampler, two beats each.
CLAP, SNAP, RIM, CRASH, IMPACT, RISER, SWELL, HEY = range(36, 44)
SLICE = 60 / 140 * 2


def resonator(hz, width):
    """A band-pass as a function that takes one sample at a time. The frequency can move."""
    a = b = 0.0
    fall = math.exp(-math.pi * width / RATE)

    def run(x, at=hz):
        nonlocal a, b
        a, b = x * (1 - fall) + 2 * fall * math.cos(2 * math.pi * at / RATE) * a - fall * fall * b, a
        return a - b * 0.5

    return run


def hey():
    """Six voices shouting: sawtooths through the formants of an E that closes to an I."""
    noise = random.Random(5)
    voices = [(f, noise.random()) for f in (174.6, 176.9, 172.1, 261.6, 207.7, 349.2)]
    formants = [resonator(hz, width) for hz, width in ((530, 90), (1840, 130), (2500, 180))]
    out = []
    for n in range(int(0.62 * RATE)):
        t = n / RATE
        glide = min(1.0, max(0.0, (t - 0.1) / 0.2))
        source = sum(((p + f * (1 - 0.1 * t) * t) % 1) - 0.5 for f, p in voices) * min(1.0, t / 0.035)
        source += (noise.random() - 0.5) * (4 * math.exp(-t * 28) + 0.25)
        level = min(1.0, t / 0.012) * math.exp(-max(0.0, t - 0.16) * 8)
        moved = zip(formants, (530 - 210 * glide, 1840 + 400 * glide, 2500 + 450 * glide), (1.0, 0.8, 0.5))
        out.append(level * sum(f(source, hz) * gain for f, hz, gain in moved))
    return out


def trap_kit():
    size = int(SLICE * RATE)
    noise = random.Random(23)
    white = lambda: noise.random() * 2 - 1

    def made(seconds, sound):
        return [sound(n / RATE) for n in range(int(seconds * RATE))]

    def bright(samples):  # only what changes fast
        return [b - a for a, b in zip([0.0] + samples, samples)]

    snap_band, rise_band = resonator(1900, 260), resonator(500, 300)
    snap = [snap_band(white()) * (math.exp(-abs(t - 0.012) * 420) + 0.8 * math.exp(-max(0, t - 0.013) * 48) * (t > 0.013))
            for t in (n / RATE for n in range(int(0.25 * RATE)))]
    rim = made(0.16, lambda t: math.exp(-t * 60) * (math.sin(2 * math.pi * 1720 * t) + 0.7 * math.sin(2 * math.pi * 455 * t)) + 0.3 * white() * math.exp(-t * 600))
    crash = bright(made(SLICE, lambda t: white() * math.exp(-t * 4.2)))
    impact = made(SLICE, lambda t: math.tanh(2.2 * math.exp(-t * 3.6) * math.sin(2 * math.pi * (43.65 * t + 3.2 * (1 - math.exp(-t * 26))))) +
                  0.35 * white() * math.exp(-t * 16))
    riser = [(0.2 + 0.8 * t / SLICE) ** 2 * (rise_band(white(), 500 * 2 ** (4 * t / SLICE)) * 2.2 + 0.12 * (((174.6 * t * 2 ** (t / SLICE)) % 1) - 0.5))
             for t in (n / RATE for n in range(size))]
    swell = bright(made(SLICE, lambda t: white() * math.exp((t - SLICE) * 7)))
    out = []
    for part, loud in ((clap(31), 1.0), (snap, 0.8), (rim, 0.7), (crash, 0.7), (impact, 1.0), (riser, 0.75), (swell, 0.75), (hey(), 0.9)):
        part = part[:size]
        top = max(abs(v) for v in part)
        out += [v / top * loud for v in part] + [0.0] * (size - len(part))
    return out


BASS = {1: "1:f1:6 8:f1:1.8 11:f1:5 17:c#2:7 27:c#2:1.8 30:c#2:2 33:a#1:6 40:a#1:1.8 43:a#1:5 49:c2:7 59:c2:1.8 62:e2:2",
        2: "1:f1:3.5 5:f1:1.8 8:f2:1.6 11:f1:3.5 15:g#1:1.8 17:c#2:3.5 21:c#2:1.8 24:c#2:1.6 27:c#2:3.5 31:c2:1.8 "
           "33:a#1:3.5 37:a#1:1.8 40:a#2:1.6 43:a#1:3.5 47:c#2:1.8 49:c2:3.5 53:c2:1.8 56:c2:1.6 59:c2:1.8 62:e2:2.5"}


def volt_drums(s):
    s.track(1, "drum", dict(level=0.79), dict(tune=0.5, length=0.3, punch=0.85, noise=0.5, cutoff=1, reso=0, decay=0.5, fxsend=0))
    # The kick goes with the bass, and the open hat answers.
    for slot in (1, 2):
        steps = {n: (KICK, 122 if n % 16 == 1 else 108) for n in seq(BASS[slot])}
        steps.update({n: (OPEN, 74) for n in ((15, 47) if slot == 1 else (3, 19, 35, 51))})
        if slot == 2:
            steps.update({29: (KICK, 84, "cond=1:2"), 45: (KICK, 84, "cond=2:2"), 61: (KICK, 96, "ratchet=2", "cond=4:4")})
        s.pattern(1, slot, steps, length=64)
    s.pattern(1, 3, {1: (KICK, 122), 33: (KICK, 112)}, length=64)
    build = {n: (KICK, 110) for n in range(1, 33, 4)}
    build.update({n: (KICK, 104) for n in range(33, 49, 2)})
    build.update({n: (KICK, 86 + 3 * (n - 49)) for n in range(49, 57)})
    s.pattern(1, 4, build, length=64)


def volt_bass(s):
    s.track(2, "dx7", dict(level=0.76, pump=0.35, trim=2.5),
            dict(algo=24, ratio=0.5, index=0.5, feedback=5, cutoff=0.62, reso=0.05, decay=0.55, fxsend=0))
    s.body.append("patch 2 dx7=" + VOLT_808)
    s.pattern(2, 1, seq(BASS[1], 114), length=64)
    drop = seq(BASS[2], 118)
    for n in (8, 24, 40, 56):
        drop[n] += ("lock.index=0.75", "lock.cutoff=0.75")
    drop[62] += ("ratchet=2",)
    s.pattern(2, 2, drop, length=64)
    s.pattern(2, 3, seq("1:f1:30 33:a#1:14 49:c2:14", 106), length=64)
    s.pattern(2, 4, seq("1:f1:14 17:c#2:14 33:a#1:7 41:c2:7 49:f1:16/lock.index=0.7", 116), length=64)


def volt_snare(s):
    s.track(3, "plaits", dict(level=0.81), dict(model="snare", harmonics=0.72, timbre=0.55, morph=0.42, cutoff=1, reso=0, decay=0.5, fxsend=0.16))
    s.pattern(3, 1, {9: (57, 120), 25: (57, 122), 31: (57, 50, "prob=45"), 32: (59, 58, "ratchet=2", "cond=2:2")}, length=32)
    hits = {n: (57, 122) for n in (9, 25, 41, 57)}
    hits.update({16: (57, 52, "prob=50"), 30: (57, 64, "cond=2:2"), 31: (59, 70, "ratchet=2", "cond=2:2"), 32: (60, 78, "ratchet=3", "cond=2:2"),
                 61: (57, 70, "ratchet=2", "cond=1:2"), 62: (59, 78, "ratchet=3", "cond=1:2"), 63: (61, 86, "ratchet=4", "cond=1:2"),
                 64: (64, 94, "ratchet=4", "cond=1:2")})
    s.pattern(3, 2, hits, length=64)
    s.pattern(3, 3, {9: (52, 112, "lock.fxsend=0.6", "lock.morph=0.6"), 25: (52, 112, "lock.fxsend=0.6", "lock.morph=0.6")}, length=32)
    # The roll climbs in pitch and gets denser: single, double, triple, fourfold.
    roll = {n: (53 + n // 8, 44 + n // 2) for n in range(1, 33, 4)}
    roll.update({n: (57 + (n - 33) // 4, 44 + n // 2, "ratchet=2") for n in range(33, 49, 2)})
    roll.update({n: (61 + (n - 49) // 2, 64 + 3 * (n - 49), f"ratchet={3 if n < 53 else 4}") for n in range(49, 57)})
    s.pattern(3, 4, roll, length=64)


def volt_hats(s):
    s.track(4, "plaits", dict(level=0.85, pan=0.66, sendb=0.04),
            dict(model="hihat", harmonics=0.35, timbre=0.72, morph=0.2, cutoff=1, reso=0, decay=0.16, fxsend=0.02))
    eighths = {n: (60, 92 if n % 8 == 1 else 74) for n in range(1, 33, 2)}
    s.pattern(4, 1, {**eighths, 7: (60, 82, "ratchet=3"), 14: (60, 60, "prob=60"), 23: (60, 84, "ratchet=2"), 24: (62, 78, "ratchet=2"),
                     30: (60, 70, "ratchet=3", "cond=1:2"), 31: (60, 84, "ratchet=4", "cond=2:2")}, length=32)
    busy = {n: (60, 94 if n % 4 == 1 else 72 if n % 2 else 50) for n in range(1, 33)}
    busy.update({4: (60, 70, "ratchet=2", "cond=1:4"), 6: (60, 70, "ratchet=3", "cond=2:4"), 8: (60, 72, "ratchet=2", "cond=3:4"),
                 10: (60, 72, "ratchet=4", "cond=4:4"), 12: (60, 76, "ratchet=3", "lock.pan=0.2"), 13: (62, 80, "ratchet=3", "lock.pan=0.35"),
                 14: (64, 84, "ratchet=3", "lock.pan=0.5"), 20: (60, 60, "prob=50"), 22: (60, 62, "prob=65"), 24: (60, 76, "ratchet=2"),
                 27: (67, 84, "ratchet=4", "lock.pan=0.8"), 28: (64, 80, "ratchet=4", "lock.pan=0.65"), 29: (60, 78, "ratchet=4", "lock.pan=0.5"),
                 30: (57, 74, "ratchet=2", "lock.pan=0.35"), 32: (60, 90, "lock.decay=0.45", "lock.morph=0.55")})
    s.pattern(4, 2, busy, length=32)
    s.pattern(4, 3, {n: (60, 66) for n in (5, 13)})
    s.body.append("pattern 4 4 length=16 euclid=11 rotate=1")
    s.pattern(4, 4, {n: (60, 88 if i % 3 == 0 else 62, *(("ratchet=2",) if i in (4, 9) else ()), *(("prob=70",) if i % 4 == 3 else ()))
                     for i, n in enumerate(euclid(11, 16, 1))})


def volt_voice(s):
    s.track(5, "plaits", dict(level=0.71, pan=0.5, sendb=0.2),
            dict(model="speech", harmonics=0.889, timbre=0.5, morph=0.5, cutoff=0.92, reso=0.05, decay=0.5, fxsend=0.12))
    synth = {w: words(4, 22, i) for i, w in enumerate(
        "analog circuit clock control digital electronic filter frequency generator instrument knob machine modular modulator "
        "operator oscillator patch sequencer synthesizer vca voltage waveform".split())}
    zero, dry, wet = number(0), "lock.sendb=0.05", "lock.sendb=0.5"
    s.pattern(5, 1, {49: (53, 112, *zero, dry), 55: (56, 116, *synth["voltage"], wet)}, length=64)
    s.pattern(5, 2, {1: (53, 118, *zero, dry), 3: (53, 104, *zero, dry), 5: (53, 118, *zero, dry), 11: (56, 122, *synth["voltage"], wet),
                     33: (53, 118, *zero, dry), 35: (53, 104, *zero, dry), 37: (53, 118, *zero, dry), 43: (60, 122, *synth["voltage"], wet),
                     57: (48, 116, *synth["control"], dry, "cond=1:2"), 58: (48, 112, *synth["circuit"], dry, "cond=2:2")}, length=64)
    s.pattern(5, 3, {33: (53, 112, *number(4)), 37: (53, 112, *number(3)), 41: (56, 114, *number(2)), 45: (56, 116, *number(1)),
                     49: (60, 118, *zero, dry), 51: (60, 118, *zero, dry), 53: (60, 118, *zero, dry), 55: (60, 118, *zero, dry), 57: (65, 124, *zero, wet)}, length=64)
    deep = "lock.timbre=0.36"
    s.pattern(5, 4, {1: (41, 116, *synth["electronic"], deep), 21: (41, 116, *synth["frequency"], deep), 41: (41, 118, *synth["machine"], deep),
                     57: (53, 118, *zero, dry)}, length=64)


def volt_bell(s):
    s.track(6, "dx7", dict(level=0.67, pan=0.36, sendb=0.3, pump=0.1, trim=4),
            dict(algo=19, ratio=0.5, index=0.5, feedback=3, cutoff=0.86, reso=0, decay=0.5, fxsend=0.3))
    s.body.append("patch 6 dx7=" + VOID_BELL)
    # Two rising notes, a long one and a turn. Only one or two notes change from chord to chord.
    tune = ("1:f5:1.8 3:g#5:1.8 5:c6:3.8 9:b5:1.8 11:c6:1.8 13:g#5:3.8 17:f5:1.8 19:g#5:1.8 21:c#6:3.8 25:c6:3.8 29:g#5:3.8 "
            "33:f5:1.8 35:a#5:1.8 37:c#6:3.8 41:c6:1.8 43:c#6:1.8 45:a#5:3.8 49:e5:1.8 51:g5:1.8 53:c6:3.8 57:a#5:3.8 61:g5:1.8 63:e5:1.8")
    s.pattern(6, 1, seq(tune, 100), length=64)
    high = seq(tune, 108)
    high.update(seq("15:f6:1/ratchet=2/cond=1:2 16:c6:1/ratchet=2/cond=1:2 31:f6:1/ratchet=3/cond=2:2 32:c#6:1/ratchet=3/cond=2:2 "
                    "48:f6:1/ratchet=4/prob=60/lock.index=0.7", 84))
    s.pattern(6, 2, high, length=64)
    s.pattern(6, 3, seq("1:c6:6 9:b5:2 11:c6:5 17:c#6:6 25:c6:6 33:a#5:6 41:c6:2 43:c#6:5 49:c6:7 57:e6:7", 92), length=64)
    s.pattern(6, 4, seq("1:f5:1.8 3:g#5:1.8 5:c6:3.8 9:b5:1.8 11:c6:1.8 13:g#5:3.8 17:f5:1.8 19:g#5:1.8 21:c#6:3.8 25:c6:3.8 29:g#5:3.8 "
                        "33:a#5:1.8 35:c#6:1.8 37:f6:3.8 41:e6:1.8 43:c6:1.8 45:g5:3.8 49:f5:14", 104), length=64)


def volt_drone(s):
    s.track(7, "plaits", dict(level=0.42, pan=0.68, sendb=0.1, pump=0.5),
            dict(model="terrain", harmonics=0.24, timbre=0.35, morph=0.3, cutoff=0.56, reso=0.1, decay=1, fxsend=0.4))
    # F lies in three of the four chords, and E, the note next to it, in the last one.
    s.pattern(7, 1, seq("1:f3:48 49:e3:16", 88), length=64)
    s.pattern(7, 2, seq("1:g#3:16/lock.morph=0.3 17:f3:16/lock.morph=0.42 33:c#4:16/lock.morph=0.5 49:c4:16/lock.morph=0.36", 96), length=64)
    s.pattern(7, 3, seq("1:c4:64/lock.cutoff=0.3/lock.morph=0.1", 98), length=64)
    for n in range(5, 64, 4):  # sixteen steps without a note turn CUTOFF and MORPH during the one long note
        s.body.append(f"step 7 3 {n} active=off note=60 vel=98 lock.cutoff={0.3 + n / 120:.3f} lock.morph={0.1 + n / 80:.3f}")
    s.pattern(7, 4, seq("1:f3:32 33:a#2:8 41:c3:8 49:f3:16", 90, timbre=0.45), length=64)


def volt_kit(s):
    s.track(8, "sampler", dict(level=0.72, pan=0.46, sendb=0.08), dict(start=0, end=1, slices=8, pitch=0, cutoff=1, reso=0, decay=1, fxsend=0.12),
            "volt kit.wav", wav(trap_kit(), 0.85))
    s.pattern(8, 1, {1: (CRASH, 84, "cond=1:2"), 9: (CLAP, 104), 25: (CLAP, 106), 28: (RIM, 74, "prob=60", "lock.pan=0.2"), 41: (CLAP, 104),
                     47: (SNAP, 84, "lock.pan=0.8"), 57: (CLAP, 108), 61: (HEY, 96, "cond=2:2")}, length=64)
    s.pattern(8, 2, {1: (IMPACT, 112, "cond=2:2"), 5: (HEY, 100), 9: (CLAP, 112), 13: (HEY, 88, "lock.pan=0.75"), 21: (HEY, 100), 25: (CLAP, 114),
                     31: (SNAP, 88, "lock.pan=0.8"), 37: (HEY, 100), 41: (CLAP, 112), 45: (HEY, 88, "lock.pan=0.2"), 57: (CLAP, 114),
                     60: (RIM, 80, "ratchet=3")}, length=64)
    # Seven hits in twelve steps, against sixteen of everything else.
    s.body.append("pattern 8 3 length=12 euclid=7 rotate=3")
    s.pattern(8, 3, {n: (RIM if i % 3 else SNAP, 78 - 6 * (i % 2), f"lock.pan={0.2 + 0.1 * i:.1f}", *(("prob=60",) if i % 3 == 2 else ()))
                     for i, n in enumerate(euclid(7, 12, 3))})
    s.pattern(8, 4, {1: (CRASH, 90), 17: (SNAP, 80), 25: (SNAP, 84), 33: (SNAP, 88), 41: (SNAP, 92), 49: (RISER, 118), 57: (SWELL, 118)}, length=64)


def song():
    s = Song("Zero Voltage", 140, 0.08, "f", "harmonic-minor")
    s.head[-1] = "key root=f scale=harmonic-minor chord=power follow=2,6,7"
    s.head.append("repeat rate=1/16t gate=0.35 velocity=0.8")
    s.fx(clouds_mode="granular", clouds_position=0.4, clouds_size=0.8, clouds_density=0.7, clouds_texture=0.8,
         clouds_pitch=-12, clouds_feedback=0.2, clouds_reverb=0.66, clouds_level=0.68)
    # Three repeats fill a bar, in triplets like the rolls of the hats.
    s.fx(delay_time="1/2t", delay_feedback=0.36, delay_tone=0.62, delay_width=1, delay_level=0.64)
    s.fx(pump_source=1, pump_release=0.34)
    s.macro(1, 0, index="2:0.5", feedback="2:0.4", cutoff="2:0.3")
    s.macro(2, 0, timbre="5:0.45", sendb="5:0.4", fxsend="6:0.4")
    s.macro(3, 0, harmonics="7:0.6", morph="7:0.4")
    for part in (volt_drums, volt_bass, volt_snare, volt_hats, volt_voice, volt_bell, volt_drone, volt_kit):
        part(s)
    # The drops start on an odd pass of four bars, so 2:2 comes first there and 1:2 closes them.
    #        T1 T2 T3 T4 T5 T6 T7 T8
    s.scene(8, (3, 3, 3, 3, 1, 1, 1, 3), muted="1,2,3,8")
    s.scene(8, (1, 1, 1, 1, 1, 1, 1, 1), muted="5")
    s.scene(4, (4, 3, 4, 3, 3, 1, 3, 4), muted="2,6")
    s.scene(8, (2, 2, 2, 2, 2, 2, 2, 2))
    s.scene(4, (3, 3, 3, 3, 4, 3, 1, 3))
    s.scene(4, (4, 3, 4, 4, 3, 3, 3, 4), muted="2")
    s.scene(8, (2, 2, 2, 2, 2, 2, 2, 2))
    s.scene(4, (3, 4, 3, 4, 1, 4, 4, 3))
    fill_rests(s, 2, 6)
    return start_on_scene_1(s)
