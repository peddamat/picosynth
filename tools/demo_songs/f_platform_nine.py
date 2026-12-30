"""Deep house at 124, A dorian: Platform Nine. A 909, the hollow organ bass, minor stabs into the delay. All of it is
factory sounds of KIT and POLY."""
from make_demos import Song
from demo_songs.b_neon_overpass import fill_rests, seq, start_on_scene_1
from demo_songs.f_corner_suite import chord

KICK, RIM, SNARE, CLAP, HAT, SHAKER, OPEN, CRASH, RIDE = 36, 37, 38, 39, 42, 44, 46, 49, 51


def song():
    s = Song("Platform Nine", 124, 0.22, "a", "dorian")
    s.fx(clouds_mode="granular", clouds_position=0.3, clouds_size=0.6, clouds_density=0.65, clouds_texture=0.7, clouds_pitch=0,
         clouds_feedback=0.25, clouds_reverb=0.6, clouds_level=0.62)
    s.fx(delay_time="1/8d", delay_feedback=0.55, delay_tone=0.4, delay_width=0.95, delay_level=0.65, delay_toclouds=0.15)
    s.fx(pump_source=1, pump_release=0.5)
    s.macro(1, 0, cutoff="4:0.35", sendb="4:0.35")
    s.macro(2, 0, cutoff="5:0.3", fxsend="5:0.3")

    s.sound(1, "909 Classic", dict(level=0.95))
    four = {n: (KICK, 118) for n in (1, 5, 9, 13)}
    s.pattern(1, 1, four)
    s.pattern(1, 2, {**four, 16: (KICK, 78, "prob=50"), 8: (KICK, 70, "cond=4:4")})
    s.sound(2, "909 Classic", dict(level=0.86, sendb=0.05))
    hats = {n: (OPEN, 84) for n in (3, 7, 11, 15)}
    hats.update({n: (HAT, 56) for n in (2, 4, 8, 10, 12, 16)})
    s.pattern(2, 1, {**hats, 5: (CLAP, 100), 13: (CLAP, 104)})
    s.pattern(2, 2, {**hats, 5: (CLAP, 100), 13: (CLAP, 104), 9: (RIDE, 70), 1: (RIDE, 74), 16: (SNARE, 72, "ratchet=2", "cond=2:2"),
                     12: (RIM, 66, "cond=1:2")})

    s.sound(3, "Garage Organ", dict(level=0.76, pump=0.3))
    s.pattern(3, 1, seq("1:a1:2:108 4:a1:1:86 7:g1:1:90 8:a1:2:100 11:e2:1:92 14:g1:2:98 16:e1:1:84/cond=2:2"))
    s.pattern(3, 2, seq("1:d2:2:108 4:d2:1:86 7:c2:1:90 8:d2:2:100 11:a1:1:92 14:f#1:2:98 16:g1:1:88"))

    s.sound(4, "Chain Stab", dict(level=0.6, pan=0.44, sendb=0.42), fxsend=0.18)
    s.pattern(4, 1, {4: ("a3", 104), 7: ("a3", 72, "cond=2:2"), 14: ("a3", 90)})
    s.pattern(4, 2, {4: ("e3", 104), 7: ("e3", 74), 11: ("e3", 88, "cond=1:2"), 14: ("e3", 92, "lock.cutoff=0.8")})

    s.sound(5, "Velvet Rope", dict(level=0.64, pan=0.55, pump=0.6), fxsend=0.3)
    s.pattern(5, 1, {**chord(1, ("a3", "c4", "g4"), 31, 84)}, length=32)
    s.pattern(5, 2, {**chord(1, ("d3", "a3", "f#4"), 15, 84), **chord(17, ("e3", "b3", "g4"), 15, 84)}, length=32)

    s.sound(6, "Velvet Tines", dict(level=0.62, pan=0.62, sendb=0.25), fxsend=0.15)
    # Twelve steps against sixteen
    s.pattern(6, 1, seq("1:e4:2:88 3:g4:1:70 6:a4:2:84 9:c5:1:76 11:b4:2:72/prob=75"), length=12)
    s.pattern(6, 2, seq("1:f#4:2:88 4:a4:1:70 6:c5:2:86 9:d5:1:78 12:b4:3:80 15:g4:1:70/prob=60"))

    s.sound(7, "Talk Wire", dict(level=0.52, pan=0.38, sendb=0.4), fxsend=0.12)
    s.pattern(7, 1, seq("3:e4:3:92 7:g4:2:84 10:a4:5:96 19:c5:2:88 21:b4:3:86 25:g4:3:84 29:e4:3:88/cond=1:2"), length=32)

    s.sound(8, "Havana Hands", dict(level=0.74, pan=0.7, sendb=0.1))
    s.pattern(8, 1, {3: (47, 78), 4: (45, 62), 8: (48, 84), 10: (47, 60, "prob=70"), 12: (50, 74), 15: (45, 80), 16: (43, 66, "cond=2:2")})

    s.scene(4, (1, 1, 1, 1, 1, 1, 1, 1), muted="2,3,4,6,7")
    s.scene(4, (1, 1, 1, 1, 1, 1, 1, 1), muted="3,6,7")
    s.scene(4, (1, 1, 1, 1, 1, 1, 1, 1), muted="7")
    s.scene(4, (2, 2, 2, 2, 2, 2, 1, 1), muted="7")
    s.scene(4, (1, 2, 1, 1, 1, 1, 1, 1), muted="6")
    s.scene(4, (1, 1, 2, 2, 2, 2, 1, 1), muted="1,2,3")
    s.scene(4, (2, 2, 2, 2, 2, 2, 1, 1))
    fill_rests(s, 3, 6, 7)
    return start_on_scene_1(s)
