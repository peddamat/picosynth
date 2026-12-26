"""PLAITS: 24 models, each with three knobs, and a patch. Knobs in percent:
h=HARMONICS t=TIMBRE o=MORPH | c=CUTOFF q=RESO d=DECAY (100 = as long as the key) | e=ENV AMT y=ENV DECAY g=GLIDE v=VEL
Patch: the fields of src/engine/Tone.h, see patches.py. lfo1..3 and env1..3 move HARMONICS, TIMBRE and MORPH.
struck=1 keeps the model's own pluck. wide=100 puts its two outputs left and right.
"""
from . import patches

KNOBS = dict(h="harmonics", t="timbre", o="morph", c="cutoff", q="reso", d="decay", e="envamt", y="envdecay", g="glide",
             v="vel")
KNOB_BASE = "h35 t50 o35 c100 q0 d100 e0 y35 g0 v0"
BASE = "release=30 velamp=60 moddecay=50"

SOUNDS = [
    # ---- Bass
    ("Phase Bass", "bass", "phase-dist", "Nasal and tight, from the first digital synths.",
     "h22 t30 o46 c74 q12 d56 e12 y14 v20", "sustain=45 env2=46 moddecay=32 heat=20"),
    ("Terrain Growl", "bass", "terrain", "A rough low tone that never repeats itself.",
     "h34 t42 o40 c58 q22 d100 g12", "lfowave=wander lforate=58 lfo2=30 lfo3=26 drive=35 filter=low24"),
    ("Folded Sheet", "bass", "waveshaper", "Metal sheet bent once per note.",
     "h30 t30 o30 c70 q8 d60 e16 y24 v25", "sustain=55 env2=60 moddecay=44 heat=24"),
    ("Dive Bass", "bass", "2op-fm", "Two operators and a fast fall. Hard floors only.",
     "h44 t62 o80 c72 q10 d50 e20 y10 v20", "crush=16 pitch=12 pitchdecay=26 env2=52 moddecay=34 sustain=30 drive=40"),
    ("Liquid Line", "bass", "va-vcf", "A resonant line with its own ladder inside.",
     "h64 t24 o40 c100 q0 d46 g18 v0", "env2=44 moddecay=40 sustain=20 heat=34"),
    ("Growl Vowels", "bass", "formant", "A bass that chews its notes.",
     "h30 t18 o22 c64 q6 d100 g12", "lfowave=triangle lforate=70 lfo2=36 lfo3=24 heat=46 filter=low24"),
    # ---- Strings
    ("Solina Sky", "strings", "strings", "The string machine from left to right, a minor chord on one key.",
     "h30 t62 o40 c84 d100", "attack=54 release=68 wide=100 effect=phaser effectmix=35 effectrate=14 highpass=30"),
    ("One Bow", "strings", "string", "A string kept singing by a bow made of dust.",
     "h32 t58 o90 c74 q4 d100 g20", "attack=44 release=54 vowel=cello vowelmix=42 lforate=76 lfodelay=30 lfopitch=20 effect=ensemble effectmix=30"),
    # ---- Bells
    ("Glass Tower", "bells", "modal", "A tall glass bell and its long shadow.",
     "h74 t52 o78 c96 d100 v0", "struck=1 release=84 effect=chorus effectmix=40 effectrate=10 transpose=12"),
    ("Temple Bowl", "bells", "modal", "A bronze bowl, struck softly and left alone.",
     "h52 t18 o88 c70 d100", "struck=1 release=90 transpose=-5 lforate=62 lfoamp=30 effect=ensemble effectmix=30"),
    ("Clock Chime", "bells", "6op-b", "A mantel clock in another room.",
     "h72 t40 o50 c82 d92", "struck=1 release=80 vowel=speaker vowelmix=25 effect=chorus2 effectmix=30 highpass=30"),
    ("Broken Musicbox", "bells", "harmonic", "Pins missing, spring tired, still trying.",
     "h70 t72 o18 c94 d44", "transpose=12 env1=-30 moddecay=44 lfowave=steps lforate=72 lfopitch=28 crush=36 release=58 highpass=42"),
    # ---- Pluck
    ("Nylon", "pluck", "string", "Soft fingers on a small guitar.",
     "h22 t34 o46 c70 d100 v14", "struck=1 release=64 vowel=cello vowelmix=22"),
    ("Steel Wire", "pluck", "string", "A bright string with a coin instead of a pick.",
     "h42 t84 o66 c100 d100", "struck=1 release=70 highpass=30 effect=chorus2 effectmix=35"),
    ("Sitar Smoke", "pluck", "string", "Buzzes, bends and hangs in the air.",
     "h88 t66 o74 c86 q14 d100", "struck=1 release=78 pitch=-1 pitchdecay=52 effect=flanger effectmix=50 effectrate=18"),
    ("Wood Block", "pluck", "modal", "Dry, hollow, gone.",
     "h26 t38 o20 c78 d60 v10", "struck=1 release=46 pitch=2 pitchdecay=12 heat=20"),
    ("Grain Pluck", "pluck", "formant", "A drop that rings with a vowel inside.",
     "h64 t66 o30 c80 d34", "env2=-46 env1=24 moddecay=38 release=48 effect=autopan effectmix=50 effectrate=60"),
    # ---- Keys and organ
    ("Tine Keys", "keys", "2op-fm", "A small electric piano: one hammer, one tine.",
     "h50 t18 o44 c80 d82 v10", "env2=30 moddecay=36 release=44 aux=18 effect=autopan effectmix=40 effectrate=50"),
    ("Digital Upright", "keys", "6op-a", "Six operators pretending to be a piano, proudly.",
     "h16 t46 o50 c88 d90 v10", "struck=1 release=42 effect=chorus2 effectmix=35 highpass=14"),
    ("Pipe Dream", "organ", "harmonic", "An organ of pure sines with a rotor.",
     "h24 t22 o44 c100 d100", "aux=100 effect=rotary effectmix=90 effectrate=84 velamp=10 attack=8"),
    # ---- Brass
    ("Paper Brass", "brass", "waveshaper", "Trumpets cut from cardboard.",
     "h18 t18 o62 c60 q8 d100 e22 y40 v26", "attack=26 filterattack=36 filtersustain=55 env2=26 moddecay=50 vowel=brass vowelmix=45 effect=chorus effectmix=35"),
    # ---- Voice
    ("Vowel Lead", "voice", "formant", "Sings a line and changes its mouth on the way.",
     "h52 t40 o55 c88 d100 g30", "attack=18 lforate=77 lfodelay=24 lfopitch=24 lfo2=8 env2=-30 moddecay=56"),
    ("Speaking Clock", "voice", "speech", "Says something different on every note. Nobody knows what.",
     "h34 t46 o50 c84 d100", "lfowave=steps lforate=66 lfo3=100 effect=chorus2 effectmix=20 highpass=26"),
    ("Machine Priest", "voice", "speech", "A low synthetic chant in a tiled room.",
     "h8 t14 o30 c62 d100 g24", "attack=46 release=60 transpose=-12 lfowave=wander lforate=54 lfo3=44 effect=ensemble effectmix=75"),
    # ---- Pad
    ("Wide Chord", "pad", "chord", "A minor seventh under one finger.",
     "h36 t40 o64 c70 q8 d100", "attack=50 release=66 lforate=40 lfo3=16 effect=ensemble effectmix=70 filter=low24"),
    ("Table Sweep", "pad", "wavetable", "Walks through a map of waves and never takes the same road.",
     "h26 t48 o46 c78 q14 d100", "attack=56 release=70 lfowave=wander lforate=40 lfo2=60 lfo3=60 effect=chorus effectmix=60"),
    ("Swarm Pad", "pad", "swarm", "Eight saws drifting like birds at dusk.",
     "h42 t62 o92 c56 q10 d100 e16 y90", "attack=62 release=74 aux=34 filterattack=76 filtersustain=60 effect=ensemble effectmix=50"),
    ("Rain Field", "pad", "particle", "Drops falling on tuned glass.",
     "h52 t44 o76 c92 d100", "attack=56 release=74 wide=70 effect=ensemble effectmix=60 lfowave=wander lforate=46 lfo2=20"),
    # ---- Lead
    ("Hard Sync", "lead", "va", "Two waves locked together and pulled apart.",
     "h84 t70 o30 c92 q6 d100 g20", "env2=52 moddecay=62 lforate=77 lfodelay=26 lfopitch=22 vowel=ee vowelmix=48 highpass=34 heat=20"),
    ("Swarm Lead", "lead", "swarm", "A crowd of saws shouting one note.",
     "h64 t88 o92 c94 d100", "highpass=42 heat=18 effect=chorus effectmix=40"),
    ("Terrain Flute", "lead", "terrain", "Rounded hills, played with breath.",
     "h6 t26 o8 c66 d100 g16 v14", "attack=30 transpose=12 lforate=76 lfodelay=24 lfopitch=18 env2=36 moddecay=30"),
    # ---- Stab
    ("House Chord", "stab", "chord", "The one from the warehouse, cut short.",
     "h52 t58 o82 c58 q26 d34 e28 y14", "release=34 effect=chorus2 effectmix=30 highpass=36 drive=20"),
    ("FM Stab", "stab", "6op-c", "Bright digital brass, one hit, done.",
     "h28 t72 o50 c90 d30 v10", "release=30 crush=22 heat=26 effect=chorus effectmix=30"),
    # ---- Chip
    ("Game Over", "chip", "chiptune", "An arpeggio in two octaves from a grey box.",
     "h30 t20 o50 c100 d100", "crush=24 release=14 velamp=20 lfowave=square lforate=91 lfopitch=79.4 transpose=6"),
    ("Triangle Cave", "chip", "chiptune", "The other channel: a stepped triangle for the bass line.",
     "h0 t0 o30 c100 d100", "aux=100 release=10 velamp=20 transpose=-12"),
    # ---- Percussion
    ("Tuned Kick", "perc", "bassdrum", "A kick that stays in key. TIMBRE makes it click.",
     "h20 t42 o48 c100 d100", "struck=1 transpose=-12 release=50 heat=20"),
    ("Zap Snare", "perc", "snare", "A snare that falls like a laser.",
     "h52 t46 o42 c100 d100", "struck=1 pitch=16 pitchdecay=24 release=44"),
    ("Steam Hat", "perc", "hihat", "Metal and steam, open enough to breathe.",
     "h62 t66 o52 c100 d100", "struck=1 release=46 highpass=60 transpose=12"),
    # ---- FX
    ("Geiger Garden", "fx", "particle", "Clicks that find a pitch and lose it.",
     "h84 t22 o24 c96 d100", "wide=100 lfowave=steps lforate=80 lfo1=60 lfo3=50 release=60 transpose=12"),
    ("Tide", "fx", "noise", "Waves on a beach that is slightly in tune.",
     "h48 t52 o56 c70 q12 d100", "wide=100 attack=72 release=80 lfowave=sine lforate=22 lfocutoff=70 lfoamp=60 lfo1=40"),
    ("Lost Signal", "fx", "wavetable", "A station between two stations.",
     "h88 t60 o70 c84 q20 d100", "aux=100 crush=52 lfowave=steps lforate=84 lfo1=70 lfo2=90 lfo3=90 effect=flanger effectmix=60 effectrate=40 highpass=40"),
]

FIELDS = patches.fields_of("Tone.h", "Tone", "kNumToneFields")
FILTERS = "low12 low24 band high notch off"


def pack(name, text):
    return patches.pack(name, BASE + " " + text, FIELDS, FILTERS)


def knobs(name, text):
    return patches.knobs(name, text, KNOBS, KNOB_BASE)
