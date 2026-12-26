"""Slow, expensive trap: 140, felt at 70, C harmonic minor. Corner Suite. Everything in it is a factory sound of KIT and
POLY: low strings that open over two bars, horns in fifths for the entrance, a long 808 that slides, cold bells."""
from make_demos import Song
from demo_songs.b_neon_overpass import fill_rests, seq, start_on_scene_1

KICK, RIM, SNARE, CLAP, HAT, SHAKER, OPEN, CRASH = 36, 37, 38, 39, 42, 44, 46, 49


def chord(at, notes, length, vel):
    """One note per step, rolled upwards. All of them end together."""
    return {at + i: (n, vel - 4 * i, f"gate={length - i}") for i, n in enumerate(notes)}


def song():
    s = Song("Corner Suite", 140, 0, "c", "harmonic-minor")
    s.fx(clouds_mode="granular", clouds_position=0.4, clouds_size=0.75, clouds_density=0.6, clouds_texture=0.8, clouds_pitch=0,
         clouds_feedback=0.3, clouds_reverb=0.75, clouds_level=0.6)
    s.fx(delay_time="1/8d", delay_feedback=0.42, delay_tone=0.35, delay_width=1, delay_level=0.55, delay_toclouds=0.2)
    s.fx(pump_source=1, pump_release=0.4)
    s.macro(1, 0, cutoff="4:0.3", fxsend="6:0.3")
    s.macro(2, 0, sendb="6:0.4", level="3:-0.5")

    # The clap is on the third beat of the slow bar. One step can hold one drum, so the hats have a track to themselves.
    s.sound(1, "Trap Machine", dict(level=0.95))
    clap = {9: (CLAP, 112), 25: (CLAP, 116)}
    s.pattern(1, 1, {1: (KICK, 120), 4: (KICK, 84, "cond=2:2"), 11: (KICK, 112), 14: (KICK, 96), 20: (KICK, 110), 27: (KICK, 114),
                     **clap}, length=32)
    s.pattern(1, 2, {1: (KICK, 122), 7: (KICK, 100), 11: (KICK, 112), 17: (KICK, 118), 20: (KICK, 96), 23: (KICK, 104),
                     30: (SNARE, 84, "ratchet=2"), 32: (SNARE, 104, "ratchet=3", "cond=2:2"), **clap}, length=32)
    s.sound(2, "Trap Machine", dict(level=0.86, pan=0.56, sendb=0.06))
    hats = {n: (HAT, 92 if n % 8 == 1 else 74 if n % 4 == 1 else 60) for n in range(1, 33, 2)}
    s.pattern(2, 1, {**hats, 7: (HAT, 76, "ratchet=3"), 23: (HAT, 80, "ratchet=2"), 24: (HAT, 66), 31: (HAT, 86, "ratchet=4", "cond=2:2"),
                     29: (OPEN, 70)}, length=32)
    s.pattern(2, 2, {**hats, 4: (HAT, 58), 6: (HAT, 70, "ratchet=2"), 13: (OPEN, 72), 15: (HAT, 84, "ratchet=4"), 22: (HAT, 58),
                     27: (HAT, 78, "ratchet=3"), 28: (HAT, 70, "ratchet=3"), 32: (OPEN, 66, "prob=60")}, length=32)

    # Notes that touch the next one slide.
    s.sound(3, "Long 808", dict(level=0.96))
    s.pattern(3, 1, seq("1:c2:9:118 11:c2:3:104 14:d#2:3:96 17:g#1:9:116 27:g#1:4:108 31:g1:2:100"), length=32)
    s.pattern(3, 2, seq("1:f1:9:118 11:f1:4:106 15:g#1:2:98 17:g1:10:118 27:g1:2:104 29:b1:2:100 31:d2:2:104"), length=32)
    s.pattern(3, 3, seq("1:c2:6:118 7:c3:4:92 11:c2:3:108 14:d#2:3:96 17:g#1:6:116 23:g#2:4:92 27:g#1:4:108 31:g1:2:100"), length=32)

    s.sound(4, "Black Car Strings", dict(level=0.62, pan=0.46, pump=0.35), fxsend=0.3)
    s.pattern(4, 1, {**chord(1, ("c3", "g3", "d#4"), 15, 96), **chord(17, ("g#2", "g#3", "c4"), 15, 94)}, length=32)
    s.pattern(4, 2, {**chord(1, ("f2", "g#3", "c4"), 15, 96), **chord(17, ("g2", "g3", "b3"), 15, 98)}, length=32)

    s.sound(5, "Boss Horns", dict(level=0.6, pan=0.54, sendb=0.12), fxsend=0.22)
    s.pattern(5, 1, seq("1:c3:3:112 5:c3:1:84 7:d#3:3:104 11:d3:5:100 17:g#2:3:110 21:g#2:1:84 23:c3:3:104 27:b2:5:102"), length=32)
    s.pattern(5, 2, seq("1:f3:6:112 9:d#3:3:98 13:d3:3:96 17:g2:9:114 29:b2:2:96 31:d3:2:104"), length=32)

    s.sound(6, "Midnight Bells", dict(level=0.56, pan=0.62, sendb=0.35), fxsend=0.2)
    s.pattern(6, 1, seq("1:g4:3:92 4:d#4:2:72 7:c4:3:80 11:d4:3:76 15:d#4:2:70 17:c5:3:94 20:g#4:2:72 23:d#4:4:80 29:g4:3:74/cond=2:2"), length=32)
    s.pattern(6, 2, seq("1:g#4:3:92 4:f4:2:72 7:c4:3:80 13:c5:2:76 17:b4:3:94 20:g4:2:72 23:d4:4:82 27:f4:2:70 29:d#4:2:72 31:d4:2:78"), length=32)

    s.sound(7, "Choir Aah", dict(level=0.42, pan=0.4, pump=0.3), fxsend=0.4)
    s.pattern(7, 1, {**chord(1, ("g4", "c5"), 15, 80), **chord(17, ("g#4", "d#5"), 15, 84)}, length=32)
    s.pattern(7, 2, {**chord(1, ("g#4", "f5"), 15, 82), **chord(17, ("g4", "d5"), 15, 88)}, length=32)

    s.sound(8, "Penthouse Harp", dict(level=0.52, pan=0.7, sendb=0.3), fxsend=0.3)
    s.pattern(8, 1, seq("25:c4:4:70 26:d#4:4:72 27:g4:4:76 28:c5:4:80 29:d#5:4:84 30:g5:3:88"), length=32)
    s.pattern(8, 2, seq("25:b5:3:86 26:g5:4:82 27:d5:4:78 28:b4:4:74 29:g4:4:70 30:d4:3:66"), length=32)

    s.scene(4, (1, 1, 1, 1, 1, 1, 1, 1), muted="1,2,3,5,7")
    s.scene(4, (1, 1, 2, 2, 1, 2, 1, 2), muted="1,2,5,7")
    s.scene(4, (1, 1, 1, 1, 1, 1, 1, 1), muted="5,7")
    s.scene(4, (2, 2, 2, 2, 2, 2, 2, 2), muted="5")
    s.scene(4, (1, 2, 3, 1, 1, 1, 1, 1))
    s.scene(4, (2, 2, 2, 2, 2, 2, 2, 2))
    s.scene(4, (1, 1, 1, 1, 1, 1, 1, 1), muted="1,2,6")
    fill_rests(s, 3, 6)
    return start_on_scene_1(s)
