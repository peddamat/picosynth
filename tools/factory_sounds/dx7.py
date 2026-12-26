"""DX7: six operators each. An operator is "ratio level envelope" and may have vN (velocity, 0..7) and kN (how much faster
high notes are, 0..7). A ratio is 1, 3.17 (coarse 3, fine 17), 1+3 (detuned by 3) or f2.40 (fixed: 10^2 Hz, fine 40).
0 is half the pitch. The operators are written from 1 to 6, separated by |, and missing ones are off.
"""

ENVELOPES = dict(  # rates 1..4, levels 1..4
    K=((95, 35, 25, 60), (99, 80, 0, 0)),   # keys
    P=((95, 40, 30, 55), (99, 70, 0, 0)),   # pluck
    M=((99, 55, 35, 55), (99, 50, 0, 0)),   # mallet
    X=((99, 65, 45, 70), (99, 40, 0, 0)),   # short
    T=((99, 80, 70, 75), (99, 0, 0, 0)),    # tick
    L=((95, 25, 20, 40), (99, 75, 0, 0)),   # long bell
    R=((90, 20, 14, 30), (99, 85, 0, 0)),   # rings for ever
    H=((80, 50, 40, 55), (99, 95, 92, 0)),  # holds
    O=((99, 99, 99, 72), (99, 99, 99, 0)),  # organ
    B=((62, 45, 40, 60), (99, 90, 88, 0)),  # brass
    C=((52, 40, 35, 60), (99, 78, 68, 0)),  # the colour of brass
    S=((45, 40, 30, 40), (99, 95, 90, 0)),  # slow
    V=((40, 30, 30, 34), (99, 94, 90, 0)),  # very slow
    D=((99, 28, 20, 45), (70, 99, 60, 0)),  # comes later
    U=((99, 60, 99, 65), (99, 72, 72, 0)),  # bite, then steady
)

# name, kind, algorithm, feedback, transpose (24 = as written), extras, text, operators
# extras: vib=DEPTH,SPEED,DELAY  pitch=RATE,START (START 50 = none)
SOUNDS = [
    # ---- Keys
    ("Soft Tines", "keys", 5, 5, 24, "", "The electric piano everyone knows, turned down low.",
     "1 99 K | 1 58 K v3 | 1+3 94 K | 1 54 K v3 | 1-3 80 K | 14 50 T v6"),
    ("Hard Tines", "keys", 5, 6, 24, "", "The same piano played with fists. Barks at the top.",
     "1 99 K v3 | 1 84 P v6 | 1+2 96 K v3 | 3 76 X v6 | 2-2 72 P | 11 70 T v7"),
    ("Glass Keys", "keys", 5, 3, 24, "", "Clear water over a round piano.",
     "1 99 L | 3 60 X | 2 88 K | 7 62 X | 4+4 80 K | 1 40 K"),
    ("Clav FM", "keys", 3, 7, 24, "", "Nasal, dry and quick. Sixteenths only.",
     "1 99 P v3 | 3 84 X v4 | 5 78 X | 1 92 P v3 | 6 82 X v5 | 2 66 X"),
    ("Harpsichord", "keys", 5, 5, 24, "", "Quills on wire, with the lid open.",
     "1 96 P v0 | 4 84 P v0 | 2 94 P v0 | 9 80 P v0 | 1+2 78 P v0 | 13 80 X v0"),
    # ---- Organ
    ("Six Sines", "organ", 32, 0, 24, "", "Drawbars: six sine waves and nothing between them.",
     "1 99 O v0 | 2 90 O v0 | 3 84 O v0 | 4 74 O v0 | 6 66 O v0 | 0 94 O v0"),
    ("Chapel Pipes", "organ", 5, 2, 24, "", "A small pipe organ with a cough of air at the start.",
     "1 94 S v0 | 2 66 S v0 | 2 90 S v0 | 4 60 S v0 | 4 84 S v0 | 6 58 U v0"),
    ("Click Organ", "organ", 32, 7, 24, "vib=22,42,0", "Jazz organ with a hard click and a quick spin.",
     "0 96 O v0 | 1 96 O v0 | 1.50 84 O v0 | 3 90 M v0 | 8 54 T v0 | 14 74 T v0"),
    # ---- Bells
    ("Silver Bell", "bells", 5, 2, 24, "", "A long ringing bell, slightly wrong, exactly right.",
     "1 96 R | 3.17 74 L | 1+4 90 R | 5.41 66 L | 2.06 70 L | 9 55 K"),
    ("Black Bell", "bells", 19, 5, 12, "", "Low and cold. One note for a whole bar.",
     "1 99 R v1 | 1.41 82 L | 2.76 70 P | 2.02 82 R | 1+5 88 R | 3.53 78 L"),
    ("Crystal Drops", "bells", 32, 4, 36, "", "Tiny bells falling a long way apart.",
     "1 94 L | 2.76 78 P | 5.40 74 M | 8.93 66 X | 1+6 80 L | 13.3 58 T"),
    ("Tubular", "bells", 5, 7, 24, "", "Orchestral chimes for the last chorus.",
     "1 99 L | 3.50 72 L | 1-4 92 L | 3.52 78 L | 2 80 K | 7.07 74 X"),
    # ---- Pluck
    ("Kalimba", "pluck", 5, 3, 24, "", "Small metal tongues on a wooden box.",
     "1 99 M | 5.40 58 T | 3 60 X | 9 54 T | 1+3 70 P | 0 60 T"),
    ("Marimba", "pluck", 5, 0, 24, "", "Struck rosewood, warm below and short above.",
     "1 99 M k3 | 4 58 X | 1 78 M k3 | 10 60 T | 0 72 M | 1 30 X"),
    ("Nylon FM", "pluck", 3, 6, 24, "", "A guitar that never saw a tree.",
     "1 99 P v3 | 3 66 X v4 | 1 60 P | 1 84 P | 2 72 P v4 | 8 52 T"),
    ("Jade Koto", "pluck", 1, 7, 24, "pitch=70,57", "Thirteen strings and a bend at the front.",
     "1 99 P v3 | 7 74 X v5 | 2 88 P | 5 74 X | 1 58 P | 11 66 T"),
    ("Oil Drum", "pluck", 7, 4, 24, "", "Steel pan on a hot day.",
     "1 99 M | 2.02 76 M v4 | 2 84 M | 3 60 X | 4.04 72 X v3 | 1 66 T"),
    # ---- Bass
    ("Deep Bass", "bass", 16, 4, 12, "", "Solid, low and honest.",
     "1 99 U | 1 64 K | 0 70 K | 1 44 X"),
    ("Lately", "bass", 17, 7, 12, "", "The hard digital bass of 1987. It has its own suit.",
     "1 99 P v2 | 1 86 M v3 | 3 68 X v3 | 0 82 P | 5 58 X | 0 60 P"),
    ("Slap Chrome", "bass", 18, 6, 12, "", "Thumb, string and a shiny amplifier.",
     "1 99 P v3 | 2 74 X v5 | 1 78 P v3 | 0 80 P | 7 72 T v6 | 13 66 T v6"),
    ("Rubber FM", "bass", 1, 5, 12, "pitch=80,42", "Bends into the note, then growls a little.",
     "1 99 H | 1 78 D | 0 84 H | 1 58 D | 3 40 X"),
    ("Donk", "bass", 5, 0, 12, "pitch=94,80", "The hollow bounce under every bassline record.",
     "1 99 X v1 | 2 80 T v2 | 1 94 X v1 | 3 76 T | 0 90 M | 1 40 T"),
    # ---- Strings
    ("Air Strings", "strings", 2, 6, 24, "vib=16,34,40", "A slow, airy section with rosin on top.",
     "1 99 S v1 | 2 70 S | 2+4 84 S v1 | 1-4 70 S | 3 58 S | 5 46 S"),
    ("Silk Quartet", "strings", 5, 7, 24, "vib=22,38,30", "Four players, close and quick.",
     "1 97 B v2 | 1 72 C | 1+6 95 B v2 | 2 66 C | 2-5 80 B | 1 76 B"),
    # ---- Brass
    ("Brass Swell", "brass", 22, 7, 24, "", "Opens up like a horn section.",
     "1 99 B | 1 76 C v4 | 1+4 94 B | 1-4 92 B | 2 70 B | 1 80 C v4"),
    ("Fanfare FM", "brass", 5, 7, 24, "pitch=75,47", "Bright trumpets for good news.",
     "1 99 U v3 | 1 84 C v4 | 2 92 U v3 | 2 76 C v4 | 1+3 96 U v3 | 3 66 X"),
    # ---- Voice
    ("Vox Humana", "voice", 7, 5, 24, "vib=24,34,46", "Half choir, half machine, all vowels.",
     "1 96 S v0 | 1 50 S | 1 94 S v0 | 3 56 V | 7 52 S | 1 62 S"),
    ("Breath Choir", "voice", 29, 7, 24, "vib=14,30,30", "Whispers around a soft note.",
     "1 92 S v0 | 2+3 82 S v0 | 1-3 90 S v0 | 5 58 S | 1 74 V v0 | 9 84 V"),
    # ---- Pad
    ("Warm Pad", "pad", 19, 4, 24, "", "Fades in with soft edges.",
     "1 96 V v0 | 1 52 V | 1 40 V | 1+5 92 V v0 | 2-5 82 V v0 | 1 50 V"),
    ("Digital Dawn", "pad", 5, 6, 24, "vib=10,20,0", "Glass first, warmth later.",
     "1 94 V v0 | 1 60 V | 3+5 86 L v1 | 7 66 L | 1-6 92 S v0 | 1 72 V"),
    ("Frozen Lake", "pad", 26, 3, 24, "", "High ice over deep water.",
     "0 94 V v0 | 1 90 V v0 | 4.02 62 V | 6 78 R v0 | 11.3 60 R | 1 56 V"),
    # ---- Lead
    ("Square Lead", "lead", 1, 0, 24, "vib=16,38,50", "Hollow and steady, close to a clarinet.",
     "1 99 H v1 | 2 74 H | 1+3 84 H v1 | 2 70 H"),
    ("Harmonica FM", "lead", 16, 7, 24, "vib=26,40,30", "A blues harp under a streetlight.",
     "1 99 B v2 | 2 70 C v3 | 1 68 B | 5 52 C | 3 64 B v3 | 1 72 H"),
    ("Scream Lead", "lead", 4, 7, 24, "vib=20,42,46 pitch=70,46", "Feedback at the edge of the stage.",
     "1 99 H v0 | 1 86 H | 1 78 D | 2 88 H v0 | 3 80 H | 1 90 D"),
    ("Pan Pipe FM", "lead", 5, 7, 24, "vib=12,32,40", "Air first, and then a mountain.",
     "1 99 S v1 | 1 34 S | 2 60 S | 1 30 S | 1 82 T | 7 99 T"),
    # ---- Stab, chip, percussion, fx
    ("Rave Stab FM", "stab", 21, 6, 24, "", "Fifths and octaves in one short shout.",
     "1 99 M v0 | 1.50 96 M v0 | 1 80 X | 2 94 M v0 | 3 88 M v0 | 2 82 M"),
    ("Mega Chip", "chip", 32, 7, 24, "pitch=99,62", "The sixteen-bit lead with a blip in front.",
     "1 99 U v0 | 2 80 U v0 | 3 88 U v0 | 5 78 U v0 | 7 72 U v0 | 1 92 U v0"),
    ("Log Drum", "perc", 5, 5, 12, "pitch=88,66", "The knocking bass drum of a Pretoria summer.",
     "1 99 M v2 | 1 78 T v3 | 0 96 X | 1 80 T | 3 66 T | 5.30 74 T"),
    ("Tin Gamelan", "perc", 17, 7, 24, "", "Bronze plates in the wrong tuning.",
     "1 99 L | 2.71 84 L | 1.53 74 K | 3.36 70 L | 4.90 62 X | 7.19 66 X"),
    ("Dial Tone", "fx", 32, 0, 24, "vib=80,60,0", "Somebody is calling from a long time ago.",
     "f2.64 90 H v0 | f2.55 90 H v0 | 1 70 H v0 | f3.05 60 X v0"),
    ("Falling Sky", "fx", 4, 7, 24, "pitch=22,99", "Everything comes down at once, slowly.",
     "1 96 R v0 | 1.43 86 R | 3.71 82 R | 1+7 92 R v0 | 2.33 88 R | 5.77 90 R"),
]


def operator(text):
    words = text.split()
    ratio, level, env = words[:3]
    velocity, scale = 2, 1
    for extra in words[3:]:
        if extra[0] == "v":
            velocity = int(extra[1:])
        else:
            assert extra[0] == "k", text
            scale = int(extra[1:])
    fixed = ratio.startswith("f")
    detune = 0
    for sign in "+-":
        if sign in ratio:
            ratio, amount = ratio.split(sign)
            detune = int(sign + amount)
    coarse, _, fine = ratio.lstrip("f").partition(".")
    fine = int((fine + "0")[:2]) if fine else 0
    assert 0 <= int(coarse) <= 31 and 0 <= int(level) <= 99 and -7 <= detune <= 7 and 0 <= velocity <= 7 and 0 <= scale <= 7, text
    rates, levels = ENVELOPES[env]
    return bytes(rates) + bytes(levels) + bytes((39, 0, 0, 0, (7 + detune) << 3 | scale, velocity << 2, int(level),
                                                 int(coarse) << 1 | fixed, fine))


def pack(name, algorithm, feedback, transpose, extras, operators):
    ops = [operator(o) for o in operators.split("|")]
    ops += [operator("1 0 K")] * (6 - len(ops))
    out = bytearray(b"".join(reversed(ops)))  # OP6 first
    assert len(out) == 102 and len(ops) == 6, name
    extra = dict(e.split("=") for e in extras.split())
    rate, start = (int(v) for v in extra.get("pitch", "99,50").split(","))
    out += bytes((99, rate, rate, 99, start, 50, 50, 50))
    depth, speed, delay = (int(v) for v in extra.get("vib", "0,35,0").split(","))
    # Oscillators start together, the vibrato is a sine wave
    out += bytes((algorithm - 1, feedback | 8, speed, delay, depth, 0, 1 | 4 << 1 | 3 << 4, transpose))
    out += name.upper()[:10].ljust(10).encode("ascii")
    assert len(out) == 128, name
    return out.hex()
