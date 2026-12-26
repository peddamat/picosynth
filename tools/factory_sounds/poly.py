"""POLY: each sound is its knobs and its patch.

Knobs in percent: b=BLEND s=SPREAD a=ATTACK r=RELEASE | c=CUTOFF q=RESO d=DECAY | e=ENV AMT f=ENV DECAY g=GLIDE v=VEL
Patch: the fields of src/engine/Poly.h in lower case without "kPoly". Percent, but for
  names:            mode wave1 wave2 subwave filter lfowave effect vowel
  signed values:    interval transpose chord1..3 pitch (semitones), fine (cents), vowelmove (places in the row)
  table1, table2:   16 hexadecimal digits, the harmonics from 1 to 16: f = full, 3 dB less for each digit below, 0 = none
What is not named is 0, except in BASE.
"""
import os
import re

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

KNOBS = dict(b="blend", s="spread", a="attack", r="release", c="cutoff", q="reso", d="decay", e="envamt", f="envdecay",
             g="glide", v="vel")
KNOB_BASE = "b50 s0 a5 r30 c70 q5 d100 e0 f50 g0 v0"
BASE = "drift=20 keytrack=40 velamp=60 noisetone=80 filtersustain=25"

NAMES = dict(
    mode="poly mono legato", wave="saw pulse triangle sine saws table1 table2 noise", subwave="sine square sine2 square2",
    filter="low24 low12 band high acid notch off", lfowave="sine triangle fall square steps wander",
    effect="none chorus chorus2 ensemble rotary phaser flanger autopan",
    vowel="ah eh ee oh oo violin cello brass speaker")
SCALES = dict(interval=1, transpose=1, chord1=1, chord2=1, chord3=1, pitch=2, fine=2, vowelmove=32)

SOUNDS = [
    # ---- Strings
    ("Black Car Strings", "strings", "Slow, wide and expensive. Hold a minor chord low and let it grow.",
     "b50 s34 a66 r66 c58 q4 d100 e10 f80 v12",
     "wave1=saws wave2=saws interval=12 effect=ensemble effectmix=75 effectrate=30 pan=80 lfowave=sine lforate=74 lfodelay=30 lfopitch=17 highpass=22 keytrack=55 sub=18 velamp=50"),
    ("Violin Section", "strings", "Many players, quick enough for a melody, with the rosin at the start.",
     "b35 s42 a44 r44 c80 q3 d100 e8 f45 v14",
     "wave1=saws wave2=pulse width2=66 interval=12 vowel=violin vowelmix=82 click=16 noisetone=90 effect=ensemble effectmix=45 effectrate=50 pan=90 lforate=79 lfodelay=20 lfopitch=21 highpass=45 drift=45"),
    ("Solo Cello", "strings", "One player: slides between tied notes, and the vibrato comes late.",
     "b0 s0 a47 r36 c60 q8 d100 e14 f55 g38 v25",
     "mode=legato wave1=saw vowel=cello vowelmix=92 lforate=77 lfodelay=32 lfopitch=25 lfocutoff=6 noise=9 noisetone=55 click=12 effect=chorus effectmix=12 velamp=70 drift=40"),
    ("Pizzicato", "strings", "Plucked violins, dry and short. Good for a nervous eighth-note line.",
     "b40 s22 a0 r36 c50 q12 d38 e34 f26 v30",
     "wave1=saw wave2=triangle interval=12 sustain=0 vowel=violin vowelmix=45 click=30 noisetone=60 fade2=55 pan=70 effect=chorus effectmix=25 filtersustain=0 velamp=75"),
    ("Marcato", "strings", "Short hard bows, low and angry. Octaves below, bite above.",
     "b55 s26 a14 r38 c55 q6 d56 e36 f36 v30",
     "wave1=saws wave2=saws interval=-12 sustain=30 vowel=cello vowelmix=35 click=45 noisetone=75 drive=35 effect=ensemble effectmix=40 effectrate=40 pan=70 filtersustain=15 velamp=70"),
    ("Tremolo Fright", "strings", "Bows shaking on one note, before the door opens.",
     "b50 s30 a52 r52 c56 q4 d100 e0 v10",
     "wave1=saws wave2=saws interval=1 lfowave=triangle lforate=91 lfoamp=88 lfocutoff=22 vowel=cello vowelmix=55 effect=autopan effectmix=30 effectrate=70 pan=100 drift=70"),
    ("String Machine", "strings", "The seventies box with one big phaser over everything.",
     "b50 s8 a55 r60 c86 q0 d100 e0",
     "wave1=saw wave2=saw interval=12 filter=low12 highpass=50 effect=phaser effectmix=85 effectrate=34 pan=10 velamp=0 keytrack=20 drift=10"),
    # ---- Brass
    ("Boss Horns", "brass", "Low horns in fifths for an entrance. Play one note, leave space.",
     "b50 s30 a26 r40 c44 q8 d74 e40 f50 v32",
     "wave1=saws wave2=saw interval=-12 chord1=7 sustain=65 filterattack=42 filtersustain=48 pitch=-1 pitchdecay=45 drive=42 vowel=brass vowelmix=30 effect=chorus effectmix=35 velamp=65 pan=60"),
    ("Poly Brass", "brass", "The big eighties synth brass. Two hands, open voicing.",
     "b50 s38 a20 r46 c42 q12 d70 e44 f52 v22",
     "wave1=saw wave2=saw fine=7 sustain=75 filterattack=38 filtersustain=45 effect=chorus effectmix=70 effectrate=30 pan=60 drift=45 keytrack=60"),
    ("Soft Horn", "brass", "A round horn from the back row, for lines under the voice.",
     "b30 s6 a42 r42 c44 q4 d100 e14 f60 v24",
     "wave1=triangle wave2=pulse sub=0 filterattack=48 filtersustain=60 vowel=brass vowelmix=48 lforate=75 lfodelay=40 lfopitch=15 effect=chorus effectmix=30 fold=8 keytrack=70 velamp=60"),
    ("Muted Trumpet", "brass", "Small, nasal and late at night. One note at a time.",
     "b0 s0 a28 r30 c78 q14 d100 e18 f35 g22 v28",
     "mode=legato wave1=pulse width1=78 vowel=speaker vowelmix=80 pitch=-1 pitchdecay=30 lforate=78 lfodelay=30 lfopitch=24 noise=11 noisetone=90 highpass=38 drive=25 velamp=65"),
    # ---- Organ
    ("Cathedral", "organ", "Church organ with pipes from the floor to the roof. It leaves a room behind.",
     "b55 s12 a42 r68 c92 q0 d100 e0",
     "wave1=table1 wave2=table2 interval=-12 table1=f0dcbab09a008009 table2=fda8b00700600000 sub=35 noise=10 noisetone=70 filter=low12 effect=ensemble effectmix=35 effectrate=0 pan=100 velamp=0 keytrack=10 drift=20 click=8"),
    ("Drawbar Spin", "organ", "Three drawbars and a fast rotating horn, slightly burnt.",
     "b45 s0 a4 r18 c80 q0 d100 e0",
     "wave1=table1 wave2=table2 interval=-12 table1=ff0d0000a0000000 table2=f0e0000000000000 click=26 noisetone=100 heat=42 effect=rotary effectmix=90 effectrate=88 velamp=0 keytrack=0 drift=0 filter=low12"),
    ("Sunday Organ", "organ", "Gospel: warm drawbars, a percussive third harmonic, slow rotor.",
     "b40 s0 a3 r24 c72 q0 d100 e0 v10",
     "wave1=table1 wave2=table2 table1=fe0b000900000000 table2=00f0000000000000 fade2=62 sub=45 click=18 heat=22 effect=rotary effectmix=80 effectrate=4 velamp=15 keytrack=0 drift=0 filter=low12"),
    ("Garage Organ", "organ", "The short hollow organ bass of a thousand house records.",
     "b45 s4 a0 r26 c62 q10 d52 e20 f26 v15",
     "wave1=table1 wave2=sine interval=19 table1=ff00e000000a0000 sustain=35 fade2=48 click=22 filtersustain=20 velamp=30 effect=chorus2 effectmix=12 drift=0 keytrack=20"),
    ("Harbour Accordion", "organ", "Two reeds that disagree a little, and a bellows that breathes.",
     "b50 s0 a34 r24 c84 q2 d100 e0 v10",
     "wave1=table1 table1=8c0f0d0b09070500 wave2=pulse width2=80 fine=13 lforate=72 lfoamp=14 vowel=eh vowelmix=38 noise=8 highpass=40 velamp=30 pan=50 drift=20"),
    # ---- Voice
    ("Choir Aah", "voice", "A mixed choir on an open vowel. Slow chords.",
     "b50 s44 a58 r60 c76 q2 d100 e0 v10",
     "wave1=saws wave2=pulse width2=30 fine=-8 vowel=ah vowelmix=92 noise=14 noisetone=85 lforate=76 lfodelay=35 lfopitch=20 effect=ensemble effectmix=60 effectrate=20 pan=90 drift=70 velamp=45 highpass=20"),
    ("Dark Hall Voices", "voice", "Low men humming in a stone room. Sits under everything.",
     "b50 s36 a68 r74 c58 q2 d100 e0",
     "wave1=saws wave2=saw interval=-12 chord1=7 vowel=oo vowelmix=90 noise=12 noisetone=45 effect=ensemble effectmix=70 effectrate=0 pan=80 drift=80 velamp=30 lfowave=wander lforate=48 lfoamp=25"),
    ("Talk Wire", "voice", "A synth through a tube in the mouth. It says wow on every note.",
     "b30 s10 a8 r26 c82 q4 d100 e0 f58 g34 v15",
     "mode=mono wave1=saw wave2=pulse interval=-12 vowel=ah vowelmove=3.9 vowelmix=96 heat=30 drive=40 lforate=77 lfodelay=30 lfopitch=24 velamp=40"),
    # ---- Pads
    ("Velvet Rope", "pad", "A dark warm bed for a sparse beat. Everything soft, nothing in the way.",
     "b50 s30 a62 r70 c42 q6 d100 e12 f85 v10",
     "wave1=pulse wave2=saws interval=0 pwm=60 pwmrate=35 sub=40 filterattack=68 filtersustain=50 effect=chorus effectmix=80 effectrate=10 pan=90 drift=60 velamp=35"),
    ("Glass Morning", "pad", "Thin bright air an octave up, for the top of a mix.",
     "b60 s46 a64 r76 c84 q8 d100 e0",
     "wave1=table1 wave2=saws interval=12 table1=f0a00b0070009000 highpass=78 noise=16 noisetone=100 filter=low12 effect=ensemble effectmix=80 effectrate=40 pan=100 lfowave=wander lforate=45 lfocutoff=22 velamp=25"),
    ("Night Bridge", "pad", "Neon pulse waves breathing out of step with each other.",
     "b50 s16 a50 r70 c50 q34 d100 e0 v10",
     "wave1=pulse wave2=pulse fine=10 width1=10 width2=50 pwm=85 pwmrate=52 lfowave=triangle lforate=28 lfocutoff=48 effect=chorus2 effectmix=55 pan=100 drift=50 velamp=30"),
    ("Tape Garden", "pad", "Old chords on a warped cassette. The pitch never quite stands still.",
     "b45 s22 a48 r66 c56 q4 d100 e10 f70 v12",
     "wave1=triangle wave2=saw interval=12 fade2=28 lfowave=wander lforate=62 lfopitch=36 lfoamp=18 noise=17 noisetone=50 crush=26 effect=chorus effectmix=60 effectrate=50 drift=100 pan=70 velamp=40"),
    ("Slow Phase", "pad", "One long sweep that takes half a minute to come round.",
     "b50 s40 a62 r74 c80 q0 d100 e0",
     "wave1=saws wave2=saws interval=7 effect=phaser effectmix=100 effectrate=8 pan=60 drift=50 velamp=25 highpass=30 sub=30"),
    ("Lowlight Drone", "pad", "Two notes in one key, folded and beating. Hold it for a verse.",
     "b50 s26 a74 r80 c46 q28 d100 e0",
     "wave1=sine wave2=saw interval=-12 chord1=7 fold=45 lfowave=wander lforate=30 lfocutoff=60 drive=35 effect=flanger effectmix=50 effectrate=18 drift=100 pan=90 velamp=20"),
    # ---- Bass
    ("Ladder Bass", "bass", "The three-oscillator classic: round, warm, always works.",
     "b50 s14 a2 r20 c34 q16 d62 e34 f44 g12 v18",
     "mode=mono wave1=saw wave2=pulse interval=0 sub=62 subwave=square sustain=70 filtersustain=18 drive=40 velamp=35 drift=25 keytrack=35"),
    ("Reese Fog", "bass", "Wide detuned saws grinding against each other. Jungle and after.",
     "b50 s88 a10 r28 c46 q10 d100 e0 g14 v10",
     "mode=mono wave1=saw wave2=saw filter=notch sub=55 drive=62 effect=phaser effectmix=90 effectrate=46 lfowave=wander lforate=50 lfocutoff=45 velamp=20 drift=60"),
    ("Silver Box", "bass", "Acid. Tie notes to slide, turn CUTOFF while it runs.",
     "b0 s0 a0 r12 c30 q90 d62 e52 f40 g36 v30",
     "mode=legato wave1=saw filter=acid drive=52 sustain=30 filtersustain=0 heat=34 velamp=45 keytrack=20 drift=5"),
    ("Sync Growl", "bass", "Hard sync torn open at the start of each note.",
     "b100 s0 a0 r20 c64 q12 d66 e20 f34 g10 v22",
     "mode=mono wave1=saw wave2=triangle sync=1 interval=14 pitch=30 pitchdecay=76 sub=100 subwave=square fold=36 drive=66 sustain=60 velamp=35"),
    ("Slap FM", "bass", "Round below and metal on the attack, like a thumb on a string.",
     "b0 s0 a0 r20 c70 q6 d54 e18 f22 v35",
     "mode=mono wave1=sine wave2=sine interval=0 fm=58 fade2=58 sub=22 sustain=25 filtersustain=30 click=20 velamp=60 vowelmix=0 drive=20"),
    ("Wobble Room", "bass", "The filter opens and shuts by itself, about three times a second.",
     "b50 s30 a4 r22 c44 q36 d100 e0 g16",
     "mode=mono wave1=pulse wave2=saw interval=-12 sub=60 lforate=71 lfocutoff=80 drive=60 heat=18 velamp=20"),
    ("Rubber Glove", "bass", "A short square with a bounce, for funk and boogie.",
     "b30 s6 a0 r16 c30 q40 d40 e50 f30 g6 v30",
     "mode=mono wave1=pulse width1=35 wave2=saw interval=12 fade2=70 sub=30 sustain=20 filtersustain=0 drive=28 velamp=45"),
    # ---- Sub
    ("Long 808", "sub", "The deep one. A clean sine with a knock, sliding between tied notes.",
     "b0 s0 a0 r44 c56 q0 d76 e30 f16 g44 v15",
     "mode=legato wave1=sine pitch=20 pitchdecay=34 sustain=0 click=14 noisetone=40 drive=48 heat=26 filtersustain=0 velamp=35 drift=0 keytrack=0"),
    ("Octave Floor", "sub", "Two sines, two octaves. Felt more than heard.",
     "b20 s0 a12 r26 c40 q0 d100 e0 g18",
     "mode=legato wave1=sine wave2=triangle sub=75 subwave=sine drive=30 velamp=15 drift=0 keytrack=0"),
    # ---- Keys
    ("Velvet Tines", "keys", "Soulful electric piano that moves from side to side. Hard hits bark.",
     "b45 s0 a0 r42 c68 q4 d78 e18 f40 v40",
     "wave1=sine wave2=table2 table2=f0000090000b0008 interval=0 fm=22 fade2=42 sustain=0 click=10 effect=autopan effectmix=55 effectrate=46 heat=20 velamp=70 filtersustain=10 keytrack=50"),
    ("Funk Clav", "keys", "Strings hit from below. Tight sixteenths, plenty of wrist.",
     "b45 s3 a0 r10 c56 q24 d52 e30 f28 v36",
     "wave1=pulse width1=82 wave2=pulse width2=60 interval=0 sustain=10 click=34 noisetone=95 highpass=40 filter=low12 drive=46 heat=20 filtersustain=20 effect=phaser effectmix=35 effectrate=50 velamp=60"),
    ("Stage Grand", "keys", "The electric grand of the eighties: bright hammer, chorused tail.",
     "b50 s8 a0 r40 c62 q2 d76 e28 f46 v34",
     "wave1=table1 wave2=table2 table1=fedcba9876543210 table2=0d0b0a0908070605 fade2=46 sustain=0 click=30 noisetone=50 effect=chorus2 effectmix=40 pan=50 velamp=70 filtersustain=5 keytrack=60"),
    # ---- Bells
    ("Midnight Bells", "bells", "Dark bells for a cold melody. Out of tune in the right way.",
     "b0 s0 a0 r70 c66 q4 d80 e24 f50 v20",
     "wave1=sine wave2=sine interval=19 fine=42 fm=40 fade2=30 ring=22 sustain=0 chord1=12 effect=chorus effectmix=45 effectrate=20 pan=80 velamp=55 filtersustain=10"),
    ("Ice Ring", "bells", "Two waves multiplied: a cold ring that shimmers above the beat.",
     "b10 s0 a2 r72 c90 q0 d74 e0 v10",
     "wave1=triangle wave2=sine interval=17 fine=35 ring=95 sustain=0 transpose=12 highpass=55 effect=ensemble effectmix=50 effectrate=60 pan=100 velamp=50"),
    # ---- Pluck
    ("Penthouse Harp", "pluck", "A concert harp. Roll the chord upwards.",
     "b38 s6 a0 r62 c52 q4 d70 e30 f38 v30",
     "wave1=triangle wave2=table2 table2=f9b7805040000000 interval=0 sustain=0 fade2=34 click=22 noisetone=40 pan=100 effect=chorus effectmix=18 effectrate=0 velamp=65 filtersustain=0 keytrack=70"),
    ("Glide Pluck", "pluck", "A rich plucked saw with a fast shut filter, for running arpeggios.",
     "b50 s36 a0 r48 c32 q22 d58 e52 f34 v24",
     "wave1=saws wave2=saws interval=12 sustain=0 filtersustain=0 effect=chorus2 effectmix=30 pan=80 velamp=40 highpass=25"),
    ("Koto Rain", "pluck", "A tight string that bends down onto its note.",
     "b25 s4 a0 r40 c60 q16 d56 e30 f24 v34",
     "wave1=pulse width1=86 wave2=sine interval=24 fade2=66 sustain=0 pitch=1.5 pitchdecay=36 click=38 noisetone=100 vowel=violin vowelmix=30 filtersustain=0 velamp=65 pan=60 keytrack=60"),
    # ---- Lead
    ("Seven Saws", "lead", "The wall of saws. Hands in the air.",
     "b50 s62 a4 r46 c88 q2 d100 e0 v8",
     "wave1=saws wave2=saws interval=12 highpass=42 effect=chorus effectmix=30 pan=80 velamp=25 drift=30 noise=8 noisetone=100"),
    ("West Whine", "lead", "The high whistling sine from the coast. Slides everywhere.",
     "b22 s8 a14 r24 c80 q0 d100 e0 g58",
     "mode=legato wave1=sine wave2=saw transpose=24 lforate=77 lfodelay=22 lfopitch=26 effect=chorus effectmix=25 velamp=15 keytrack=30 highpass=30"),
    ("Sync Knife", "lead", "A torn, vocal lead. ENV DECAY sets how long it screams.",
     "b100 s0 a2 r28 c84 q8 d100 e0 f60 g24 v10",
     "mode=mono wave1=saw wave2=sine sync=1 interval=22 pitch=26 pitchdecay=78 lforate=77 lfodelay=26 lfopitch=22 highpass=36 drive=30 effect=chorus2 effectmix=30 velamp=25"),
    ("Silver Flute", "lead", "Breath first, then the note. Overblows when hit hard.",
     "b20 s0 a34 r30 c62 q6 d100 e16 f30 g10 v26",
     "mode=legato wave1=table1 table1=f86a402000000000 wave2=noise filter=low12 noise=20 noisetone=75 pitch=-0.5 pitchdecay=36 lforate=75 lfodelay=28 lfopitch=17 lfoamp=16 click=42 velamp=50 transpose=12 highpass=40"),
    # ---- Stab
    ("Chain Stab", "stab", "A minor chord in one key, closing fast. Send it to the delay.",
     "b50 s24 a0 r40 c36 q30 d50 e44 f32 v24",
     "wave1=saws wave2=pulse interval=-12 chord1=3 chord2=7 chord3=10 sustain=0 filtersustain=0 filter=low12 effect=chorus effectmix=40 pan=60 highpass=34 velamp=40"),
    ("Hoover", "stab", "The vacuum cleaner of 1991. It bends up, wide open.",
     "b50 s74 a10 r40 c82 q6 d100 e0 g30",
     "mode=mono wave1=saws wave2=pulse width2=20 interval=-12 pwm=90 pwmrate=74 chord1=-24 pitch=-9 pitchdecay=58 vowel=speaker vowelmix=45 effect=flanger effectmix=70 effectrate=80 highpass=20 velamp=15 lforate=80 lfopitch=20"),
    ("Orchestra Hit", "stab", "All of them, once. From the first samplers, grain included.",
     "b50 s40 a0 r42 c70 q2 d50 e26 f34 v20",
     "wave1=saws wave2=saws interval=-12 chord1=12 chord2=7 chord3=-5 sustain=0 click=70 noisetone=60 crush=36 vowel=brass vowelmix=32 filtersustain=0 effect=ensemble effectmix=30 velamp=30 pitch=1 pitchdecay=20"),
    # ---- Chip
    ("Handheld Hero", "chip", "A thin pulse from a pocket console, with its wobble.",
     "b0 s0 a0 r8 c100 q0 d64 e0",
     "mode=mono wave1=pulse width1=78 transpose=12 sustain=55 filter=off lfowave=square lforate=80 lfodelay=16 lfopitch=17 crush=40 velamp=20 drift=0"),
    # ---- FX
    ("Red Alert", "fx", "A siren. Hold it, and push the Smart Strip.",
     "b40 s10 a10 r50 c74 q20 d100 e0",
     "mode=mono wave1=triangle wave2=sine interval=0 transpose=12 lfowave=triangle lforate=44 lfopitch=88 drive=55 fold=20 highpass=40 effect=flanger effectmix=40 velamp=10"),
    ("Falling Star", "fx", "A long fall from very high up, with sparks.",
     "b50 s20 a0 r74 c90 q10 d84 e0",
     "wave1=sine wave2=pulse interval=7 pitch=48 pitchdecay=94 ring=60 sustain=0 lfowave=steps lforate=86 lfocutoff=55 effect=flanger effectmix=65 effectrate=60 pan=100 velamp=20"),
]

def pack(name, text):
    """The 128 bytes as hexadecimal digits."""
    with open(os.path.join(ROOT, "src", "engine", "Poly.h"), encoding="utf-8") as f:
        body = re.search(r"enum PolyField : uint8_t \{(.*?)\n\};", f.read(), re.S).group(1)
    fields = [n.lower() for n in re.findall(r"^\s*kPoly(\w+)[,\s]", re.sub(r"//.*", "", body).replace(", k", ",\nk"), re.M)]
    fields = fields[:fields.index("crush") + 1]
    data = bytearray(128)
    for field in SCALES:
        data[fields.index(field)] = 128
    data[96] = data[104] = 0xF0
    for word in (BASE + " " + text).split():
        key, value = word.split("=")
        if key in ("table1", "table2"):
            assert len(value) == 16, name
            at = 96 if key == "table1" else 104
            data[at:at + 8] = bytes.fromhex(value)
            continue
        assert key in fields, f"{name}: {key}"
        kind = key.rstrip("12") if key.startswith("wave") else key
        if kind in NAMES:
            number = NAMES[kind].split().index(value)
            byte = round(number * 255 / 8) if key == "vowel" else number
        elif key in SCALES:
            byte = 128 + round(float(value) * SCALES[key])
        elif key == "sync":
            byte = int(value)
        else:
            byte = round(float(value) * 2.55)
        assert 0 <= byte <= 255, f"{name}: {word}"
        data[fields.index(key)] = byte
    return data.hex()


def knobs(name, text):
    """The 11 knobs as a sound names them."""
    values = {}
    for word in (KNOB_BASE + " " + text).split():
        assert word[0] in KNOBS and 0 <= float(word[1:]) <= 100, f"{name}: {word}"
        values[KNOBS[word[0]]] = float(word[1:]) / 100
    return "".join(f" {n}={v:g}" for n, v in values.items())
