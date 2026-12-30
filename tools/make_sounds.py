#!/usr/bin/env python3
"""Writes presets/factory.sounds. The sounds were designed by hand for this project and are in tools/factory_sounds, a
module for each engine. Their trims come from measurements (audio_test sounds FOLDER) and stay in the written file.

usage: python3 tools/make_sounds.py [--levels FILE]   FILE: the output of audio_test sounds, to set the trims anew
"""
import math
import os
import re
import sys

from factory_sounds import analog, dx7, instruments, kits, loops, plaits, poly

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TARGET = -21.5  # loudest 400 ms, dB, the middle of the window of the test


def read_levels(path):
    levels = {}
    with open(path) as f:
        for line in f:
            if line.startswith("level\t"):
                _, engine, name, loudness, peak, trim = line.rstrip("\n").split("\t")[:6]
                levels[(engine, name)] = (float(loudness), float(peak), float(trim))
    return levels


def read_pads(path):
    pads = {}
    with open(path) as f:
        for line in f:
            if line.startswith("pad\t"):
                _, name, pad, loudness, peak = line.rstrip("\n").split("\t")
                pads.setdefault(name, {})[int(pad)] = (float(loudness), float(peak))
    return pads


def current_kits(path):
    if not os.path.exists(path):
        return {}
    with open(path) as f:
        return dict(re.findall(r'^sound engine=kit .*?name="([^"]*)".*? kit=(\w+)', f.read(), re.M))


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
    trims, before, pads = current_trims(path), current_kits(path), {}
    if len(sys.argv) == 3 and sys.argv[1] == "--levels":
        pads = read_pads(sys.argv[2])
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
    for name, category, about, turned, text in analog.SOUNDS:
        add("daisy", category, name, analog.knobs(name, turned), about, " daisy=" + analog.pack(name, text))

    add("plaits", "start", "Init", " model=va" + knobs(("harmonics", "timbre", "morph", "cutoff", "reso", "decay"),
                                                      (.35, .5, .35, .85, .15, .55)), "Two plain oscillators to start from.")
    for name, category, model, about, turned, text in plaits.SOUNDS:
        add("plaits", category, name, f" model={model}" + plaits.knobs(name, turned), about, " plaits=" + plaits.pack(name, text))

    add("kit", "start", "Init", "", "An 808: kick on pad 1, snare on 3, hats on 7 and 11.")
    for name, about, drums in kits.KITS:
        add("kit", "kits", name, "", about, " kit=" + kits.pack(name, drums, before.get(name), pads.get(name)))

    add("poly", "start", "Init", "", "Two saws and a chorus to start from.")
    for name, category, about, turned, text in poly.SOUNDS:
        add("poly", category, name, poly.knobs(name, turned), about, " poly=" + poly.pack(name, text))

    add("dx7", "start", "Init", " algo=5 ratio=0.5 index=0.5 feedback=6 cutoff=0.9 reso=0.1 decay=0.55",
        "The built-in electric piano.")
    for name, category, algorithm, feedback, transpose, extras, about, operators in dx7.SOUNDS:
        add("dx7", category, name, " cutoff=1 reso=0 decay=0.55", about,
            " dx7=" + dx7.pack(name, algorithm, feedback, transpose, extras, operators))

    for name, spec in instruments.INSTRUMENTS.items():
        turned = {"cutoff": 1, "reso": 0, "decay": 1, **spec.get("knobs", {})}
        add("soundfont", spec["kind"], name, f' file="FACTORY/{name}.sf2"' + knobs(turned, turned.values()), spec["about"])

    for name, spec in loops.LOOPS.items():
        slices = " slices=16" if spec["slices"] > 1 else ""
        add("sampler", spec["kind"], name, f' file="FACTORY/{name}.wav"{slices} cutoff=1 reso=0 decay=1', spec["about"])

    lines.append("end")
    with open(path, "w", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    print(f"{path}: {len(lines) - 2} sounds")


if __name__ == "__main__":
    main()
