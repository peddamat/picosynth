#!/usr/bin/env python3
"""Writes docs/REFERENCE.md and its pictures by opening every screen on the real program.

    tools/make_reference.py            all of it
    tools/make_reference.py --check    only open them, and say whether docs/REFERENCE.md is up to date

The screens are in tools/reference_pages.py. A screen stops the run if another page appears, or the keys above the right
screen have other names. Runs on Linux and WSL, after tools/check.sh built the desktop program, like make_manual.py.
"""
import argparse, copy, glob, os, re, shutil, sys, tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import make_manual
import reference_pages
from make_manual import ROOT, Player, Wrong
from panel import Program

PICTURES = "docs/reference"


def anchor(title):
    return re.sub(r"[^a-z0-9 -]", "", title.lower()).replace(" ", "-")


def table(head, rows):
    return [f"| {head[0]} | {head[1]} |", "|---|---|", *[f"| {a} | {b} |" for a, b in rows], ""]


def section(screen, name):
    lines = [f"### {screen.title}", "", f"**To get there:** {screen.how}", "", screen.about, ""]
    if screen.picture:
        lines += [f"![{screen.title}](reference/{name})", ""]
    if screen.knobs:
        lines += table(("Knob", "What it does"), [(f"{n} `{knob}`", text) for n, knob, text in screen.knobs])
    keys = [(f"{i} `{key}`", text) for i, (key, text) in enumerate(screen.keys or [], 1) if key]
    if keys:
        lines += table(("Key above the right screen", "What it does"), keys)
    if screen.shift_keys:
        lines += table(("With **SHIFT**", "What it does"), [(f"`{key}`", text) for key, text in screen.shift_keys])
    if screen.more:
        lines += table(("Also", "What it does"), screen.more)
    return lines


def prepare(player, setup):
    """What a screen needs to have something to show."""
    if setup == "saved":
        for knob in (0, 5):
            if knob:
                player.turn(knob, -0.2)
            player.hold("Shift")
            player.tap("File")
            player.let_go("Shift")
            player.wait(1.5)
        player.turn(6, 0.3)  # so that the open song differs from the last save
        player.tap("ViewSound")
    elif setup != "missing":
        for action in reference_pages.OPEN_DEMO:
            action(player)


def play(screens, setup, folder, check):
    """Opens these screens one after another on one program. Returns a fault or None."""
    bundles = os.path.join(ROOT, "demos")
    if setup == "missing":  # a copy of the demos, with the files of one song taken away
        bundles = os.path.join(folder, "bundles")
        shutil.copytree(os.path.join(ROOT, "demos"), bundles)
        for kind in ("wav", "sf2"):
            for path in glob.glob(os.path.join(bundles, f"*{reference_pages.DEMO}*", "**", f"*.{kind}"), recursive=True):
                os.remove(path)
    with Program(ROOT, make_manual.program_file(), bundles=bundles) as panel:
        player = Player(panel)
        player.where = "lesson x, preparing"
        try:
            prepare(player, setup)
            for name, screen in screens:
                player.where, player.marks = f"lesson x, {screen.title}", []
                for action in screen.open:
                    action(player)
                wanted = {"page": screen.page}
                if screen.view:
                    wanted["view"] = screen.view
                player.expect(**wanted)
                panel.settle(longest=0.5)
                if screen.keys is not None:
                    shown = panel.state["keys"]
                    listed = [key for key, _ in screen.keys]
                    if [k or "" for k in shown] != listed:
                        player.fail(f"the keys are {shown}, the text says {listed}")
                if screen.picture and not check:
                    make_manual.draw_panel(panel.frozen(), copy.deepcopy(player.marks)).save(
                        os.path.join(ROOT, PICTURES, name), optimize=True)
                for action in screen.close:
                    action(player)
                print(screen.title, flush=True)
        except Wrong as fault:
            return str(fault)
    return None


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    os.makedirs(os.path.join(ROOT, PICTURES), exist_ok=True)
    if not args.check:
        for old in glob.glob(os.path.join(ROOT, PICTURES, "*.png")):
            os.remove(old)

    text = [reference_pages.BEFORE.strip(), ""]
    for part in reference_pages.PARTS:
        links = ", ".join(f"[{s.title}](#{anchor(s.title)})" for s in part.screens)
        text += [f"- **{part.title}:** {links}"]
    text += ["- [Engine knobs](#engine-knobs)", ""]

    jobs, number = {}, 0
    for part in reference_pages.PARTS:
        text += [f"## {part.title}", "", *([part.intro, ""] if part.intro else [])]
        for screen in part.screens:
            number += 1
            name = f"{number:02}-{anchor(screen.title)}.png"
            jobs.setdefault(screen.setup, []).append((name, screen))
            text += section(screen, name)
    text += [reference_pages.AFTER.strip(), ""]

    faults = []
    for setup, screens in jobs.items():
        with tempfile.TemporaryDirectory() as folder:
            faults.append(play(screens, setup, folder, args.check))
    faults = [f for f in faults if f]
    if faults:
        sys.exit("\n".join(faults))
    whole = "\n".join(text)
    path = os.path.join(ROOT, "docs/REFERENCE.md")
    if args.check:
        same = os.path.exists(path) and open(path, encoding="utf-8").read() == whole
        print("every screen opens. docs/REFERENCE.md is " + ("up to date" if same else "NOT up to date"))
        return 0 if same else 1
    with open(path, "w", encoding="utf-8", newline="\n") as out:
        out.write(whole)
    print(f"{number} screens, docs/REFERENCE.md written")
    return 0


if __name__ == "__main__":
    sys.exit(main())
