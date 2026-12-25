#!/usr/bin/env python3
"""Writes presets/factory.sounds. The sounds are designed here, by hand and for this project: knob positions, and for
DX7 the operators of each voice. Trims come from measurements (audio_test sounds FOLDER), see TRIMS below.

usage: python3 tools/make_sounds.py [--levels FILE]   FILE: the output of audio_test sounds, to set the trims anew
"""
import math
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TARGET = -21.5  # loudest 400 ms, dB, the middle of the window of the test

# ---- DAISY VA: shape detune fold sub | cutoff reso decay | envamt envdecay glide vel
ANALOG = [
    ("Sub Saw", "bass", (.33, .12, .05, .75), (.45, .25, .5), (.30, .22, 0, .15), "A saw on a deep sine, closing quickly."),
    ("Fold Growl", "bass", (.33, .25, .35, .70), (.50, .35, .55), (.20, .40, 0, .30), "A folded saw over a heavy sub."),
    ("Square Sub", "bass", (.66, .10, 0, .80), (.42, .15, .6), (.15, .30, 0, .10), "Hollow and round, for long low notes."),
    ("Acid Line", "bass", (.33, 0, .05, .10), (.30, .80, .45), (.45, .22, .30, .30), "Squelchy, with slides between notes."),
    ("Rubber", "bass", (0, .10, .25, .60), (.40, .45, .35), (.40, .12, .20, .20), "A short elastic thump."),
    ("Wide Lead", "lead", (.33, .60, .10, .20), (.75, .20, .8), (0, .35, .30, .10), "Two saws far apart, gliding."),
    ("Pulse Lead", "lead", (1.0, .25, 0, .15), (.70, .40, .75), (.20, .50, .35, .20), "Thin and nasal, cuts through."),
    ("Tri Whistle", "lead", (0, .15, 0, 0), (.85, .10, .8), (0, .35, .45, 0), "A plain soft tone that slides."),
    ("Fold Lead", "lead", (0, .20, .65, .10), (.72, .30, .7), (.25, .45, .20, .30), "Folded triangles, bright and reedy."),
    ("Wire Pluck", "pluck", (1.0, .18, .15, 0), (.35, .55, .28), (.50, .10, 0, .30), "A thin string that snaps shut."),
    ("Soft Pluck", "pluck", (0, .25, .10, .20), (.45, .20, .35), (.35, .18, 0, .40), "Harder hits are brighter."),
    ("Clock Tick", "pluck", (.66, .05, .30, 0), (.30, .65, .12), (.55, .04, 0, .20), "Very short, for fast patterns."),
    ("Slow Swell", "pad", (.33, .45, .08, .30), (.25, .30, 1.0), (.45, .95, .15, .10), "Opens over a long held note."),
    ("Organ Hold", "keys", (.66, .08, 0, .50), (.68, .05, 1.0), (0, .35, 0, .10), "Sustains as long as the key."),
    ("Brass Stab", "keys", (.33, .35, .12, .25), (.38, .25, .5), (.40, .35, 0, .30), "A bright start that settles."),
]

# ---- PLAITS: model harmonics timbre morph | cutoff reso decay
PLAITS = [
    ("Round Bass", "bass", "va-vcf", (.25, .35, .30), (.60, .15, .5), "A filtered bass with a soft edge."),
    ("Phase Bass", "bass", "phase-dist", (.20, .45, .40), (.75, .10, .45), "Nasal and tight."),
    ("Glass Bell", "keys", "modal", (.62, .55, .30), (.95, 0, .75), "A struck glass tone with a long tail."),
    ("Wood Block", "pluck", "modal", (.25, .35, .10), (.90, .05, .3), "Dry and hollow."),
    ("Nylon", "pluck", "string", (.35, .40, .45), (.85, 0, .6), "A soft plucked string."),
    ("Steel Wire", "pluck", "string", (.70, .65, .65), (.95, .10, .7), "A bright string that rings."),
    ("Wide Chord", "pad", "chord", (.45, .55, .55), (.70, .15, .8), "A whole chord on one note."),
    ("Vowel Lead", "lead", "formant", (.55, .45, .50), (.85, .15, .7), "Sings a little."),
    ("Tine Keys", "keys", "2op-fm", (.50, .35, .50), (.85, .05, .65), "Simple FM electric piano."),
    ("Table Sweep", "pad", "wavetable", (.30, .60, .20), (.75, .25, .85), "A moving digital tone."),
    ("Swarm Pad", "pad", "swarm", (.35, .55, .75), (.65, .20, .9), "Many saws at once."),
    ("Harmonics", "keys", "harmonic", (.40, .35, .45), (.90, 0, .7), "Organ-like, built from sines."),
    ("Game Coin", "fx", "chiptune", (.55, .40, .50), (.90, 0, .4), "An arpeggio from an old console."),
    ("Terrain Growl", "bass", "terrain", (.30, .50, .35), (.60, .30, .55), "A rough, shifting low tone."),
    ("Dust", "fx", "particle", (.55, .60, .55), (.80, .35, .7), "Crackles around the note."),
]

MODEL_TEXTS = [
    ("va-vcf", "VA+VCF", "Analog waves with a filter."),
    ("phase-dist", "PH DIST", "Phase distortion, as in old digital synths."),
    ("6op-a", "6-OP A", "32 FM patches, picked by HARMONICS."),
    ("6op-b", "6-OP B", "32 more FM patches on HARMONICS."),
    ("6op-c", "6-OP C", "32 more FM patches on HARMONICS."),
    ("terrain", "TERRAIN", "A wave read off a curved surface."),
    ("strings", "STRINGS", "A string machine with chords."),
    ("chiptune", "CHIPTUNE", "Square waves and arpeggios."),
    ("va", "VA", "Two analog-style oscillators."),
    ("waveshaper", "WSHP", "A triangle bent into new shapes."),
    ("2op-fm", "2-OP FM", "One sine modulating another."),
    ("formant", "FORMANT", "Vowel-like peaks."),
    ("harmonic", "HARMONIC", "Sines added up."),
    ("wavetable", "WAVETBL", "Steps through stored waves."),
    ("chord", "CHORD", "Four-note chords from one note."),
    ("speech", "SPEECH", "Robot voice sounds and words."),
    ("swarm", "SWARM", "A cloud of detuned saws."),
    ("noise", "NOISE", "Filtered, clocked noise."),
    ("particle", "PARTICLE", "Random bursts through filters."),
    ("string", "STRING", "A modelled plucked string."),
    ("modal", "MODAL", "A modelled struck object."),
    ("bassdrum", "BASS DRM", "A kick drum."),
    ("snare", "SNARE", "A snare drum."),
    ("hihat", "HI-HAT", "A hi-hat."),
]

# ---- DAISY DRUM kits: tune length punch noise | cutoff reso decay
KITS = [
    ("Tight Kit", (.50, .20, .70, .45), (.95, .10), "Short and dry."),
    ("Boom Kit", (.38, .85, .45, .40), (.90, .10), "A long low kick."),
    ("Hard Kit", (.52, .45, 1.0, .65), (1.0, .15), "All attack."),
    ("Soft Kit", (.46, .40, .25, .25), (.72, .05), "Muted, for quiet songs."),
    ("High Kit", (.72, .30, .65, .55), (1.0, .10), "Tuned up, small and quick."),
    ("Low Kit", (.22, .60, .60, .40), (.82, .10), "Tuned far down."),
    ("Dust Kit", (.45, .35, .55, .90), (.75, .20), "Noisy snare and hats."),
    ("Clean Kit", (.50, .50, .35, .15), (.95, .05), "Little noise, clear tones."),
    ("Club Kit", (.44, .60, .85, .60), (.96, .10), "For a steady four on the floor."),
    ("Lo-fi Kit", (.55, .30, .60, .70), (.55, .30), "Dull and crunchy on top."),
    ("Snap Kit", (.60, .12, .90, .80), (1.0, .10), "Clicks and snaps."),
    ("Deep Kit", (.30, .75, .30, .30), (.70, .15), "Warm and slow."),
    ("Long Hats", (.50, .90, .55, .75), (.95, .10), "Everything rings on."),
    ("Ring Kit", (.58, .55, .70, .35), (.60, .75), "A filter that whistles with each hit."),
    ("Toy Kit", (.88, .25, .50, .50), (.95, .15), "Very high, like a toy."),
]

# ---- MSFA DX7. An operator: (coarse, fine, detune -7..7, level, rates, levels, velocity 0..7, rate scaling 0..7).
def op(coarse, level, rates=(99, 99, 99, 60), levels=(99, 99, 99, 0), vel=2, fine=0, detune=0, scale=1):
    return (coarse, fine, detune, level, rates, levels, vel, scale)

OFF = op(1, 0)
PLUCK = dict(rates=(95, 40, 30, 55), levels=(99, 70, 0, 0))
KEYS = dict(rates=(95, 35, 25, 60), levels=(99, 80, 0, 0))
HOLD = dict(rates=(80, 50, 40, 55), levels=(99, 95, 92, 0))
SLOW = dict(rates=(45, 40, 30, 40), levels=(99, 95, 90, 0))
SHORT = dict(rates=(99, 65, 45, 70), levels=(99, 40, 0, 0))

# name, category, algorithm 1..32, feedback, operators 1..6, transpose, text
DX7 = [
    ("Soft Tines", "keys", 5, 5, [op(1, 99, **KEYS), op(1, 62, **KEYS), op(1, 94, detune=3, **KEYS),
      op(1, 58, **KEYS), op(1, 80, detune=-3, **KEYS), op(14, 52, vel=5, **SHORT)], 24, "A mellow electric piano."),
    ("Glass Keys", "keys", 5, 3, [op(1, 99, **KEYS), op(3, 66, **SHORT), op(2, 86, **KEYS),
      op(7, 60, **SHORT), op(1, 88, detune=4, **KEYS), op(1, 55, **KEYS)], 24, "Clear, with a glassy start."),
    ("Wood Keys", "keys", 5, 4, [op(1, 99, **PLUCK), op(3, 70, **SHORT), op(1, 92, detune=-2, **PLUCK),
      op(5, 55, **SHORT), op(2, 70, **PLUCK), op(1, 50, **PLUCK)], 24, "Short and woody."),
    ("Six Sines", "keys", 32, 0, [op(1, 99, **HOLD), op(2, 90, **HOLD), op(3, 82, **HOLD),
      op(4, 76, **HOLD), op(6, 68, **HOLD), op(8, 62, **HOLD)], 24, "An organ from six sine waves."),
    ("Funk Keys", "keys", 22, 6, [op(1, 96, **PLUCK), op(3, 76, **SHORT), op(1, 99, **PLUCK),
      op(1, 84, detune=3, **PLUCK), op(2, 70, **PLUCK), op(5, 68, **SHORT)], 24, "Nasal and percussive."),
    ("Deep Bass", "bass", 16, 4, [op(1, 99, rates=(99, 40, 30, 70), levels=(99, 85, 60, 0)),
      op(1, 68, **KEYS), op(0, 66, **KEYS), op(1, 52, **SHORT), OFF, OFF], 12, "Solid and low."),
    ("Pluck Bass", "bass", 16, 6, [op(1, 99, **PLUCK), op(1, 78, **SHORT), op(1, 64, **PLUCK),
      op(3, 60, **SHORT), op(0, 55, **PLUCK), op(2, 50, **SHORT)], 12, "A bite, then round."),
    ("Rubber FM", "bass", 1, 5, [op(1, 99, **HOLD), op(1, 72, rates=(80, 45, 35, 60), levels=(99, 60, 35, 0)),
      op(0, 80, **HOLD), op(1, 50, **KEYS), OFF, OFF], 12, "Holds and growls a little."),
    ("Marimba FM", "pluck", 5, 0, [op(1, 99, rates=(99, 55, 35, 55), levels=(99, 50, 0, 0)),
      op(4, 60, **SHORT), op(1, 80, rates=(99, 60, 35, 55), levels=(99, 40, 0, 0)), op(10, 45, **SHORT),
      OFF, OFF], 24, "Struck wood."),
    ("Kalimba", "pluck", 5, 3, [op(1, 99, **PLUCK), op(5, 58, **SHORT), op(3, 70, **SHORT),
      op(9, 50, **SHORT), op(1, 80, detune=5, **PLUCK), op(2, 40, **SHORT)], 24, "Small metal tongues."),
    ("Silver Bell", "keys", 5, 2, [op(1, 96, rates=(95, 25, 20, 40), levels=(99, 75, 0, 0)),
      op(3, 74, fine=17, rates=(95, 30, 20, 40), levels=(99, 70, 0, 0)),
      op(1, 90, detune=4, rates=(95, 28, 20, 40), levels=(99, 70, 0, 0)),
      op(5, 66, fine=41, rates=(95, 30, 20, 40), levels=(99, 60, 0, 0)),
      op(2, 70, fine=6, rates=(95, 35, 25, 40), levels=(99, 60, 0, 0)), op(9, 55, **KEYS)], 24, "A long ringing bell."),
    ("Warm Pad", "pad", 19, 4, [op(1, 96, **SLOW), op(1, 56, **SLOW), op(1, 40, **SLOW),
      op(1, 90, detune=5, **SLOW), op(2, 80, detune=-5, **SLOW), op(1, 52, **SLOW)], 24, "Fades in, soft edges."),
    ("Air Strings", "pad", 2, 6, [op(1, 99, **SLOW), op(1, 66, **SLOW), op(2, 80, detune=4, **SLOW),
      op(1, 58, detune=-4, **SLOW), op(1, 50, **SLOW), op(3, 45, **SLOW)], 24, "A slow, airy string section."),
    ("Brass Swell", "lead", 22, 6, [op(1, 99, rates=(62, 45, 40, 60), levels=(99, 90, 88, 0)),
      op(1, 74, rates=(52, 40, 35, 60), levels=(99, 80, 70, 0)), op(1, 94, detune=3, **HOLD),
      op(1, 90, detune=-3, **HOLD), op(2, 72, **HOLD), op(1, 70, rates=(55, 40, 35, 60), levels=(99, 82, 75, 0))],
     24, "Opens up like a horn."),
    ("Square Lead", "lead", 1, 7, [op(1, 99, **HOLD), op(2, 64, **HOLD), op(1, 86, detune=4, **HOLD),
      op(2, 58, **HOLD), op(4, 36, **HOLD), op(1, 30, **HOLD)], 24, "Hollow and steady."),
]


def pack(name, algorithm, feedback, ops, transpose):
    out = bytearray(128)
    for i, (coarse, fine, detune, level, rates, levels, vel, scale) in enumerate(reversed(ops)):  # OP6 first
        at = i * 17
        out[at:at + 4] = bytes(rates)
        out[at + 4:at + 8] = bytes(levels)
        out[at + 8] = 39  # break point; no level scaling
        out[at + 12] = (7 + detune) << 3 | scale
        out[at + 13] = vel << 2
        out[at + 14] = level
        out[at + 15] = coarse << 1
        out[at + 16] = fine
    out[102:106] = bytes((99, 99, 99, 99))  # no pitch envelope
    out[106:110] = bytes((50, 50, 50, 50))
    out[110] = algorithm - 1
    out[111] = feedback | 8  # oscillators start together
    out[112] = 35
    out[116] = 1 | 4 << 1 | 3 << 4
    out[117] = transpose
    out[118:128] = name.upper()[:10].ljust(10).encode("ascii")
    return out.hex()


def read_levels(path):
    levels = {}
    with open(path) as f:
        for line in f:
            if line.startswith("level\t"):
                _, engine, name, loudness, peak, trim = line.rstrip("\n").split("\t")[:6]
                levels[(engine, name)] = (float(loudness), float(peak), float(trim))
    return levels


def current_trims(path):
    trims = {}
    if os.path.exists(path):
        with open(path) as f:
            for line in f:
                m = re.match(r'sound engine=(\w+) .*?name="([^"]*)"', line)
                t = re.search(r" trim=(-?[\d.]+)", line)
                if m and t:
                    trims[(m.group(1), m.group(2))] = float(t.group(1))
    return trims


def main():
    path = os.path.join(ROOT, "presets", "factory.sounds")
    trims = current_trims(path)
    if len(sys.argv) == 3 and sys.argv[1] == "--levels":
        for key, (loudness, peak, trim) in read_levels(sys.argv[2]).items():
            wanted = trim + (TARGET - loudness)
            headroom = trim - 20 * math.log10(max(peak, 1e-6)) - 1.5  # peaks stay below -1 dB
            trims[key] = round(max(-12.0, min(12.0, wanted, headroom)) * 2) / 2

    lines = ["monad-sounds 1"]

    def add(engine, category, name, knobs, about, extra=""):
        trim = trims.get((engine, name), 0.0)
        text = f'sound engine={engine} category={category} name="{name}"{knobs}{extra}'
        if trim:
            text += f" trim={trim:g}"
        lines.append(text + f' about="{about}"')

    def knobs(names, values):
        return "".join(f" {n}={v:g}" for n, v in zip(names, values))

    add("daisy", "start", "Init", knobs(("shape", "detune", "fold", "sub", "cutoff", "reso", "decay"),
                                        (.33, .35, .12, .3, .68, .28, .55)), "A plain analog voice to start from.")
    for name, category, engine_knobs, filter_knobs, env, about in ANALOG:
        k = knobs(("shape", "detune", "fold", "sub"), engine_knobs) + knobs(("cutoff", "reso", "decay"), filter_knobs)
        k += "".join(f" {n}={v:g}" for n, v in zip(("envamt", "envdecay", "glide", "vel"), env)
                     if v and (n != "envdecay" or env[0] or env[3]))
        add("daisy", category, name, k, about)

    add("plaits", "start", "Init", " model=va" + knobs(("harmonics", "timbre", "morph", "cutoff", "reso", "decay"),
                                                      (.35, .5, .35, .85, .15, .55)), "Two plain oscillators to start from.")
    for name, category, model, engine_knobs, filter_knobs, about in PLAITS:
        add("plaits", category, name, f" model={model}" + knobs(("harmonics", "timbre", "morph"), engine_knobs) +
            knobs(("cutoff", "reso", "decay"), filter_knobs), about)
    for model, name, about in MODEL_TEXTS:
        add("plaits", "model", name, f" model={model}", about)

    add("drum", "start", "Init", knobs(("tune", "length", "punch", "noise", "cutoff", "reso", "decay"),
                                       (.5, .45, .6, .55, .92, .1, .55)), "An 808 kit: kick on C, snare on D, hats on F and A.")
    for name, engine_knobs, filter_knobs, about in KITS:
        add("drum", "kit", name, knobs(("tune", "length", "punch", "noise"), engine_knobs) +
            knobs(("cutoff", "reso"), filter_knobs) + " decay=0.55", about)

    add("dx7", "start", "Init", " algo=5 ratio=0.5 index=0.5 feedback=6 cutoff=0.9 reso=0.1 decay=0.55",
        "The built-in electric piano.")
    for name, category, algorithm, feedback, ops, transpose, about in DX7:
        add("dx7", category, name, " cutoff=1 reso=0 decay=0.55", about,
            " dx7=" + pack(name, algorithm, feedback, ops, transpose))

    lines.append("end")
    with open(path, "w", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    print(f"{path}: {len(lines) - 2} sounds")


if __name__ == "__main__":
    main()
