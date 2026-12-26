"""DAISY VA: two oscillators, a sub and a folder for one note at a time. Knobs and patch, all in percent.

Knobs: s=SHAPE (0 triangle, 33 saw, 66 square, 100 thin pulse) t=DETUNE f=FOLD u=SUB | c=CUTOFF q=RESO d=DECAY (100 = as
long as the key) | e=ENV AMT y=ENV DECAY g=GLIDE v=VEL
Patch: the fields of src/engine/Tone.h, see patches.py. lfo1..3 and env1..3 move SHAPE, DETUNE and FOLD.
"""
from . import patches

KNOBS = dict(s="shape", t="detune", f="fold", u="sub", c="cutoff", q="reso", d="decay", e="envamt", y="envdecay",
             g="glide", v="vel")
KNOB_BASE = "s33 t0 f0 u0 c70 q5 d100 e0 y35 g0 v0"
BASE = "release=26 velamp=60 noisetone=80 moddecay=50"

SOUNDS = [
    # ---- Bass
    ("Sub Saw", "bass", "A saw standing on a deep sine. The filter shuts quickly.",
     "s33 t12 f4 u78 c40 q22 d52 e34 y20 v18", "sustain=45 drive=30 filter=low24"),
    ("Fold Growl", "bass", "Each note tears open and folds shut again.",
     "s0 t30 f34 u44 c72 q10 d60 e14 y30 v30", "sustain=60 env3=84 moddecay=54 drive=45"),
    ("Round Square", "bass", "Hollow, dark and long. Sits under a busy beat.",
     "s66 t8 f0 u40 c36 q6 d100 e8 y30 v10", "attack=12 filter=low24 keytrack=40"),
    ("Rubber Line", "bass", "Snaps down onto the note and bounces.",
     "s46 t8 f34 u26 c34 q62 d30 e46 y12 g10 v24", "pitch=7 pitchdecay=24 drive=40 vowel=oo vowelmix=45"),
    ("Tar Fifth", "bass", "A saw and its fifth through a burning amplifier.",
     "s40 t20 f24 u74 c38 q30 d100 e12 y30 g12", "interval=-5 heat=72 crush=24 filter=low24"),
    ("Pocket Phase", "bass", "Moves like a slap through a slow phaser.",
     "s78 t18 f0 u30 c52 q26 d44 e36 y16 v34", "sustain=20 effect=phaser effectmix=80 effectrate=42"),
    ("Machine Room", "bass", "Metal ringing over a low hum. Industrial.",
     "s66 t10 f40 u64 c80 q20 d44 e10 y18", "interval=13 ring=100 drive=40 crush=30 highpass=10"),
    ("Tremor", "bass", "The filter flutters eight times a second.",
     "s50 t30 f8 u62 c42 q40 d100 g18", "lforate=84 lfocutoff=62 drive=45 filter=low24"),
    ("Hollow Log", "bass", "Wood, air and almost no sustain.",
     "s0 t0 f36 u20 c50 q58 d18 e24 y8 v25", "pitch=12 pitchdecay=16 noise=34 noisetone=40 drive=40 vowel=oh vowelmix=55"),
    ("Tape Bass", "bass", "An old record of a bass, flutter included.",
     "s0 t6 f0 u30 c36 q5 d58 e10 y26 v20", "sustain=35 crush=44 lfowave=wander lforate=66 lfopitch=28 noise=22 noisetone=40 heat=50"),
    # ---- Sub
    ("Plain Sub", "sub", "A sine and nothing else.", "s0 t0 f0 u100 c14 q0 d100 g14", "attack=10 filter=low24 velamp=20"),
    ("Dropped Kick", "sub", "A kick drum that can play a tune.",
     "s0 t0 f0 u62 c44 q0 d48 e20 y8", "pitch=24 pitchdecay=38 heat=36 velamp=30"),
    ("Growing Sub", "sub", "Starts as a sine and folds itself into a roar.",
     "s0 t0 f58 u50 c60 q8 d100 g20", "env3=-58 moddecay=78 filter=low24 heat=20"),
    # ---- Lead
    ("Wide Wire", "lead", "Two saws far apart with a chorus between them.",
     "s33 t62 f8 u10 c78 q14 d100 g26 v10", "effect=chorus effectmix=85 effectrate=30 lforate=77 lfodelay=26 lfopitch=20 highpass=26"),
    ("Thin Blade", "lead", "A needle of a pulse, straight through the mix.",
     "s100 t20 f0 u0 c86 q30 d100 g18 v12", "highpass=48 lfo1=-18 lforate=62 drive=25 effect=chorus2 effectmix=25"),
    ("Tri Whistle", "lead", "A soft whistle that slides between notes.",
     "s0 t0 f0 u0 c80 q0 d100 g46", "transpose=12 attack=22 noise=12 noisetone=100 lforate=77 lfodelay=30 lfopitch=24"),
    ("Folded Reed", "lead", "Reedy and bright, somewhere near a shawm.",
     "s0 t10 f66 u0 c70 q18 d100 g14 v26", "attack=24 vowel=eh vowelmix=48 lforate=76 lfodelay=24 lfopitch=20 lfo3=10"),
    ("Fifth Flight", "lead", "Parallel fifths with a long glide. Nineteen seventy-four.",
     "s36 t14 f0 u20 c66 q28 d100 e14 y60 g52", "interval=7 effect=phaser effectmix=60 effectrate=22 filter=low24"),
    ("Broken Radio Lead", "lead", "A lead from a small speaker at the other end of the hall.",
     "s60 t24 f20 u0 c84 q10 d100 g20", "vowel=speaker vowelmix=95 crush=44 heat=48 lfowave=wander lforate=60 lfopitch=22"),
    ("Snake Charm", "lead", "Bends up into each note and shakes at the end.",
     "s88 t6 f44 u0 c62 q52 d100 e18 y40 g30 v18", "pitch=-3 pitchdecay=52 vowel=ee vowelmix=50 lforate=80 lfodelay=40 lfopitch=32"),
    # ---- Pluck
    ("Wire Pluck", "pluck", "A thin string that snaps shut.",
     "s100 t16 f15 u0 c32 q54 d30 e54 y10 v30", "release=36 highpass=30 effect=chorus2 effectmix=20"),
    ("Felt Pluck", "pluck", "Round and soft. Hard hits are brighter.",
     "s0 t10 f0 u0 c50 q4 d64 e14 y22 v46", "interval=12 release=58 attack=8 noise=16 noisetone=30 effect=ensemble effectmix=45 effectrate=20"),
    ("Clock Tick", "pluck", "Very short and dry, for fast patterns.",
     "s66 t0 f30 u0 c52 q60 d13 e44 y4 v20", "highpass=62 release=10 transpose=12 drive=40"),
    ("Glass Chip", "pluck", "Small ringing splinters.",
     "s0 t0 f0 u0 c92 q0 d34 v10", "interval=31 ring=100 transpose=12 release=50 effect=autopan effectmix=60 effectrate=62 highpass=40"),
    # ---- Keys and organ
    ("Hold Organ", "organ", "Two octaves of hollow pipe for as long as the key is down.",
     "s0 t6 f30 u62 c74 q0 d100", "interval=19 effect=rotary effectmix=90 effectrate=80 velamp=10"),
    ("Toy Keys", "keys", "A cheap keyboard with a cheap vibrato. Charming.",
     "s66 t0 f0 u0 c78 q8 d30 e12 y30", "interval=24 sustain=8 lfowave=triangle lforate=79 lfopitch=22 crush=34 highpass=46 release=16"),
    # ---- Brass
    ("Brass Stab", "brass", "Bright at the start, then it settles.",
     "s33 t36 f8 u22 c34 q14 d56 e46 y34 v28", "attack=16 filterattack=32 filtersustain=35 sustain=55 effect=chorus effectmix=50 filter=low24"),
    ("Lone Horn", "brass", "One slow horn across an empty valley.",
     "s22 t4 f6 u10 c38 q8 d100 e20 y70 g20 v22", "attack=46 filterattack=52 filtersustain=70 filter=low24 vowel=brass vowelmix=35 lforate=74 lfodelay=40 lfopitch=18 release=50"),
    # ---- Strings
    ("Bowed Saw", "strings", "A saw bowed on its edge. Eerie and close.",
     "s6 t4 f16 u0 c72 q30 d100 g40", "attack=50 release=50 transpose=12 lforate=78 lfodelay=20 lfopitch=34 vowel=violin vowelmix=60 noise=14 noisetone=90"),
    # ---- Voice
    ("Mono Monk", "voice", "One low voice that opens from oo to ah.",
     "s36 t18 f0 u20 c68 q3 d100 g26", "attack=36 release=46 vowel=ah vowelmix=95 vowelmove=3.9 moddecay=72 lforate=74 lfodelay=30 lfopitch=18 effect=ensemble effectmix=30"),
    ("Robot Says No", "voice", "Vowels picked at random, in a voice made of steel.",
     "s90 t0 f0 u0 c80 q5 d100", "interval=5 ring=50 vowel=ee vowelmix=100 vowelmove=-2 moddecay=46 lfowave=steps lforate=78 lfo1=-60 crush=26 heat=20"),
    # ---- Pad
    ("Slow Swell", "pad", "A single note that takes four seconds to open.",
     "s33 t48 f6 u34 c26 q26 d100 e50 y100", "attack=66 release=72 filterattack=84 filtersustain=80 effect=ensemble effectmix=70 filter=low24"),
    ("Buried Choir", "pad", "Something large humming under the floor.",
     "s14 t40 f26 u60 c44 q4 d100", "attack=70 release=76 vowel=oo vowelmix=75 lfowave=wander lforate=44 lfo3=34 lfocutoff=26 effect=flanger effectmix=55 effectrate=20"),
    # ---- Chip
    ("Pixel Run", "chip", "Jumps an octave twenty times a second. Hold a key.",
     "s66 t0 f0 u0 c100 q0 d100", "filter=off lfowave=square lforate=96 lfopitch=79.4 transpose=6 crush=42 velamp=20 release=8"),
    ("Coin Drop", "chip", "Two short notes and a sparkle.",
     "s80 t0 f0 u0 c100 q0 d28", "filter=off pitch=-5 pitchdecay=18 transpose=24 crush=36 velamp=20"),
    # ---- Percussion
    ("Noise Snare", "perc", "Two waves and a burst. Tune it to the song.",
     "s0 t30 f0 u0 c78 q8 d14 e14 y6 v20", "noise=88 noisetone=95 pitch=10 pitchdecay=20 interval=5 highpass=30 heat=24"),
    ("Tuned Tom", "perc", "A round tom for fills in key.",
     "s0 t10 f0 u44 c50 q16 d28 e16 y10 v20", "pitch=12 pitchdecay=50 noise=36 noisetone=45 drive=50"),
    ("Tin Block", "perc", "Struck metal, shorter than a word.",
     "s66 t0 f0 u0 c84 q36 d15 v20", "interval=16 ring=100 highpass=66 transpose=19 pitch=2 pitchdecay=10 release=20 heat=20"),
    # ---- FX
    ("Laser Rain", "fx", "Falls from the sky and hits the ground.",
     "s60 t20 f30 u0 c88 q20 d44", "pitch=48 pitchdecay=66 effect=flanger effectmix=70 effectrate=50 release=50"),
    ("Climb", "fx", "Rises for as long as you hold it, and shakes harder and harder.",
     "s33 t50 f10 u0 c40 q34 d100 e60 y100", "pitch=-36 pitchdecay=100 filterattack=100 lforate=86 lfodelay=100 lfoamp=70 noise=40 effect=flanger effectmix=60 effectrate=30 release=30"),
    ("Dub Siren", "fx", "A siren for the sound system. Send it into the delay.",
     "s66 t0 f0 u0 c72 q24 d100", "lfowave=triangle lforate=68 lfopitch=84 transpose=12 heat=30 filter=low24 highpass=20"),
    ("Ghost Wind", "fx", "Wind through a gap that nearly has a pitch.",
     "s0 t30 f0 u0 c52 q92 d100", "noise=100 noisetone=100 filter=low24 drive=55 highpass=70 attack=70 release=78 lfowave=wander lforate=55 lfocutoff=60 lfopitch=50 effect=ensemble effectmix=50"),
]

FIELDS = patches.fields_of("Tone.h", "Tone", "kNumToneFields")
FILTERS = "low12 low24 band high notch off"


def pack(name, text):
    return patches.pack(name, BASE + " " + text, FIELDS, FILTERS)


def knobs(name, text):
    return patches.knobs(name, text, KNOBS, KNOB_BASE)
