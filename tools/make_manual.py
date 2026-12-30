#!/usr/bin/env python3
"""Writes docs/MANUAL.md and its pictures by working through every lesson on the real program.

    tools/make_manual.py            all of it
    tools/make_manual.py --check    only play it, and say whether docs/MANUAL.md is up to date
    tools/make_manual.py 3 4        only these, after the lessons they build on, and write their pictures

The lessons are in tools/manual_lessons.py. A step stops the run if it presses a button whose light is off, or if the
program does not end up where the text says. So the manual cannot describe something that does not work.
Runs on Linux and WSL, after tools/check.sh built the desktop program. No sound, and no file of the owner's is touched.
"""
import argparse, copy, glob, multiprocessing, os, sys, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from PIL import Image, ImageDraw, ImageFont

import manual_lessons
from panel import BRIGHT, DIM, OFF, TRACK_COLORS, Program

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PICTURES = "docs/manual"
OVERLAYS = ("none pad transport pattern sounds file macro step song versions name mute solo snapshot automation copy "
            "erase missing nocard export settings goodbye arpeggio sampling engines learn strip recording").split()
VIEWS = ["sound", "seq", "sampler", "mix"]
PAD_MODES = ["pad", "keyboard", "chords", "step"]


def program_file():
    name = os.path.basename(ROOT)
    for path in (os.environ.get("MONAD_PROGRAM"), f"~/picosynth-build/{name}/desktop/monad-pico-web",
                 os.path.join(ROOT, "build/monad-pico-web")):
        if path and os.path.exists(os.path.expanduser(path)):
            return os.path.expanduser(path)
    sys.exit("Build the program first: tools/check.sh quick web_test")


# --- the picture of the controller. Sizes in pixels, the two screens as they are.

SCALE = 2  # the drawing is made larger and reduced, for smooth edges
W, H = 1168, 852
BODY, KEY, PRINT, MARK = "#17181a", "#2a2c2f", "#8b8f94", "#ffd400"


def font(size, bold=True):
    return ImageFont.truetype("DejaVuSans-Bold.ttf" if bold else "DejaVuSans.ttf", size * SCALE)


def layout():
    """Where everything is, by the name that panel.py uses: (x, y, w, h, printed, printed with SHIFT)."""
    at = {}
    left = [("ViewSound", "CHANNEL", "MIDI"), ("Engine", "PLUG-IN", "Instance"), ("ViewSeq", "ARRANGER", ""),
            ("ViewMix", "MIXER", ""), ("Browser", "BROWSER", "+Plug-In"), ("Sampling", "SAMPLING", ""),
            ("PagePrev", "<", ""), ("PageNext", ">", ""), ("File", "FILE", "Save"), ("Settings", "SETTINGS", ""),
            ("Auto", "AUTO", ""), ("Macro", "MACRO", "Set")]
    for i, (name, text, small) in enumerate(left):
        at[name] = (14 + i % 2 * 82, 16 + i // 2 * 54, 76, 46, text, small)
    for i, name in enumerate(["SoftSound", "SoftSeq", "SoftSampler", "SoftMix", "Action1", "Action2", "Action3", "Action4"]):
        at[name] = (188 + i * 120 + (8 if i > 3 else 0), 16, 104, 18, "", "")
    stack = [("Volume", "VOLUME", "Velocity"), ("Swing", "SWING", "Position"), ("Tempo", "TEMPO", "Tune")]
    for i, (name, text, small) in enumerate(stack):
        at[name] = (178, 420 + i * 42, 78, 36, text, small)
    at["NoteRepeat"] = (264, 420, 88, 78, "NOTE REPEAT", "Arp")
    at["Lock"] = (264, 504, 88, 36, "LOCK", "Ext Lock")
    for i, (name, text) in enumerate([("StripPitch", "PITCH"), ("StripMod", "MOD"), ("StripPerform", "PERFORM"),
                                      ("StripNotes", "NOTES")]):
        at[name] = (14 + i * 86, 556, 80, 26, text, "")
    for i in range(8):
        at[f"Track{i + 1}"] = (14 + i % 4 * 86, 636 + i // 4 * 50, 80, 44, "ABCDEFGH"[i], "")
    lower = [("Restart", "RESTART", "Loop"), ("Erase", "ERASE", "Replace"), ("Tap", "TAP", "Metro"),
             ("Follow", "FOLLOW", "Grid"), ("Play", "PLAY", ""), ("Rec", "REC", "Count-In"), ("Stop", "STOP", ""),
             ("Shift", "SHIFT", "")]
    for i, (name, text, small) in enumerate(lower):
        at[name] = (14 + i % 4 * 86, 742 + i // 4 * 48, 80, 42, text, small)
    centre = [("FixedVel", "FIXED VEL", "16 Vel"), ("Scene", "SCENE", "Section"), ("Pattern", "PATTERN", ""),
              ("Events", "EVENTS", ""), ("Variation", "VARIATION", "Navigate"), ("Duplicate", "DUPLICATE", "Double"),
              ("Select", "SELECT", ""), ("Solo", "SOLO", ""), ("Mute", "MUTE", "Choke")]
    for i, (name, text, small) in enumerate(centre):
        at[name] = (372, 420 + i * 46, 96, 40, text, small)
    for i, (name, text) in enumerate([("PadMode", "PAD MODE"), ("Keyboard", "KEYBOARD"), ("Chords", "CHORDS"),
                                      ("StepMode", "STEP")]):
        at[name] = (492 + i * 167, 420, 157, 28, text, "")
    for pad in range(1, 17):
        at[f"Pad{pad}"] = (492 + (pad - 1) % 4 * 167, 458 + (3 - (pad - 1) // 4) * 94, 157, 86, "", "")
    for knob in range(1, 9):
        at[f"Knob{knob}"] = (180 + (knob - 1) * 120 + 36 + (8 if knob > 4 else 0), 332, 48, 48, "", "")
    at["NavPush"] = (38, 428, 104, 104, "", "")
    at["Strip"] = (14, 590, 338, 30, "", "")
    return at


AT = layout()
SCREENS = [(180, 44), (668, 44)]
SAME_LIGHT = {"SoftSound": "ViewSound", "SoftSeq": "ViewSeq", "SoftSampler": "ViewSampler", "SoftMix": "ViewMix"}
WORDS = ["Undo", "Redo", "", "", "", "", "Nudge <", "Nudge >", "Clear", "Clear Auto", "Copy", "Paste", "Semitone -",
         "Semitone +", "Octave -", "Octave +"]  # the printed words that do something


def mix(color, share, ground="#1c1d1f"):
    a, b = [[int(c[i:i + 2], 16) for i in (1, 3, 5)] for c in (color, ground)]
    return tuple(int(x * share + y * (1 - share)) for x, y in zip(a, b))


def light_color(color):
    return TRACK_COLORS[color] if color < 8 else "#ffffff" if color == 8 else "#ff3838"


def draw_panel(panel, marks=()):
    """marks: (control, what is written next to its number)."""
    s = SCALE
    image = Image.new("RGB", (W * s, H * s), BODY)
    d = ImageDraw.Draw(image)
    box = lambda x, y, w, h: (x * s, y * s, (x + w) * s - 1, (y + h) * s - 1)
    middle = lambda x, y, text, size, fill, bold=True: d.text((x * s, y * s), text, font=font(size, bold), fill=fill, anchor="mm")
    for name, (x, y, w, h, text, small) in AT.items():
        if name.startswith("Pad") and name != "PadMode":
            pad = int(name[3:])
            color, level = panel.pad_light(pad)
            fill = {OFF: "#202124", DIM: mix(light_color(color), .3), BRIGHT: light_color(color)}[level]
            d.rounded_rectangle(box(x, y, w, h), 7 * s, fill=fill, outline="#3a3c40", width=s)
            ink = "#101010" if level == BRIGHT else "#c8c8c8" if level == DIM else "#5c5f63"
            d.text(((x + 8) * s, (y + 6) * s), str(pad), font=font(12), fill=ink)
            if WORDS[pad - 1]:
                d.text(((x + w - 8) * s, (y + 7) * s), WORDS[pad - 1], font=font(9, False), fill=ink, anchor="ra")
            continue
        if name.startswith("Knob"):
            d.ellipse(box(x, y, w, h), fill="#303236", outline="#55585d", width=2 * s)
            d.line(((x + w / 2) * s, (y + 5) * s, (x + w / 2) * s, (y + 17) * s), fill="#d8d8d8", width=3 * s)
            continue
        if name == "NavPush":
            d.ellipse(box(x, y, w, h), fill="#101113", outline="#3a3c40", width=2 * s)
            d.ellipse(box(x + 18, y + 18, w - 36, h - 36), fill="#303236", outline="#55585d", width=2 * s)
            middle(x + w / 2, y + h / 2, "4D", 13, "#d8d8d8")
            continue
        if name == "Strip":
            for i, (color, level) in enumerate(panel.strip_lights()):
                fill = {OFF: "#2a2c2f", DIM: mix(light_color(color), .35), BRIGHT: light_color(color)}[level]
                d.rounded_rectangle(box(x + i * w / 25 + 1, y, w / 25 - 3, 5), 2, fill=fill)
            d.rounded_rectangle(box(x, y + 10, w, h - 10), 4 * s, fill="#0c0d0e", outline="#3a3c40", width=s)
            continue
        color, level = panel.light(SAME_LIGHT.get(name, name))
        lit = light_color(color)
        fill = {OFF: KEY, DIM: mix(lit, .28), BRIGHT: lit}[level]
        ink = {OFF: "#6f7378", DIM: "#f0f0f0", BRIGHT: "#101010"}[level]
        d.rounded_rectangle(box(x, y, w, h), 5 * s, fill=fill, outline="#3a3c40", width=s)
        if not text:
            continue
        size = 10 if w < 90 and len(text) > 7 or len(text) > 9 else 11
        if text == "NOTE REPEAT":
            middle(x + w / 2, y + 26, "NOTE", 11, ink)
            middle(x + w / 2, y + 41, "REPEAT", 11, ink)
        else:
            middle(x + w / 2, y + h / 2 - (5 if small else 0), text, size if len(text) > 1 else 15, ink)
        if small:
            middle(x + w / 2, y + h - 10, small, 9, ink, False)
    image = image.resize((W, H), Image.LANCZOS)
    for i, (x, y) in enumerate(SCREENS):
        image.paste(Image.fromarray(panel.picture(i)), (x, y))
    d = ImageDraw.Draw(image)
    small = ImageFont.truetype("DejaVuSans-Bold.ttf", 14)
    labels = {}  # one control can be used twice, such as turned and then pushed
    for number, (name, note) in enumerate(marks, 1):
        labels.setdefault(name, []).append(f"{number} {note}".strip())
    for name, parts in labels.items():
        x, y, w, h = AT[name][:4]
        d.rounded_rectangle((x - 3, y - 3, x + w + 2, y + h + 2), 8, outline=MARK, width=3)
        label = "  ".join(parts)
        wide = d.textlength(label, font=small) + 14
        left = min(max(2, x - 6), W - wide - 2)
        top = max(2, y - 16)
        d.rounded_rectangle((left, top, left + wide, top + 21), 10, fill=MARK)
        d.text((left + 7, top + 10), label, font=small, fill="black", anchor="lm")
    return reduce(image)


def reduce(image):
    """256 colours, for small files. The ones with a meaning first: a small spot of them must not become another one."""
    fixed = [mix(c, share, "#000000") for c in [*TRACK_COLORS, MARK, "#ff3838", "#38e070", "#ffb020"] for share in (1, .5)]
    common = [c for _, c in sorted(image.getcolors(1 << 20), reverse=True)]
    colors = list(dict.fromkeys([*fixed, *common]))[:256]
    palette = Image.new("P", (1, 1))
    palette.putpalette([part for color in colors for part in color] + [0] * 3 * (256 - len(colors)))
    return image.quantize(palette=palette, dither=Image.Dither.NONE)


# --- playing the lessons

class Wrong(Exception):
    pass


class Player:
    """What a lesson can do with the controller. Every action adds a mark to the next picture."""

    def __init__(self, panel):
        self.panel, self.marks, self.where = panel, [], ""

    def fail(self, text):
        picture = f"/tmp/make_manual_failed_{self.where.split(',')[0][7:]}.png"
        draw_panel(self.panel, self.marks).save(picture)
        raise Wrong(f"{self.where}\n  {text}\n  now: {self.now()}\n  see {picture}")

    def now(self):
        s = self.panel.state
        return {"view": VIEWS[s["view"]], "page": OVERLAYS[s["overlay"]], "track": s["track"] + 1,
                "engine": s["engineName"], "pads": PAD_MODES[s["padMode"]], "playing": s["playing"], "rec": s["rec"],
                "pattern": s["activePat"] + 1, "scene": s["activeScene"] + 1, "song": s["songChain"], "step": s["seqSel"] + 1,
                "note": s["seqNote"], "length": s["seqLen"], "lock": s["lockActive"], "events": s["eventsMode"],
                "auto": s["automation"], "repeat": s["noteRepeat"], "muted": s["muted"], "root": s["root"], "octave": s["octave"],
                "scale": s["scale"], "keys": s["keys"], "steps": [i + 1 for i in range(16) if s["seqMask"] >> i & 1]}

    def mark(self, name, note=""):
        if (name, note) not in self.marks:
            self.marks.append((name, note))

    def lit(self, name):
        end = time.time() + 1.2  # it may blink
        # The 4D encoder has no light, SHIFT is lit only while held, and a dark group button is a muted track.
        while name not in ("NavPush", "Shift") and not name.startswith("Track") and self.panel.light(SAME_LIGHT.get(name, name))[1] == OFF:
            if time.time() > end:
                self.fail(f"the light of {name} is off")
            time.sleep(0.02)

    def tap(self, name, times=1):
        self.panel.settle(quiet=0.08, longest=0.2)
        self.lit(name)
        self.mark(name, f"x{times}" if times > 1 else "")
        for _ in range(times):
            self.panel.press(SAME_LIGHT.get(name, name))
            time.sleep(0.08)

    def hold(self, name):
        self.panel.settle(quiet=0.08, longest=0.2)
        self.lit(name)
        self.mark(name, "HOLD")
        self.panel.down(name)
        time.sleep(0.32)

    def let_go(self, name):
        self.panel.up(name)
        time.sleep(0.08)

    def pad(self, *pads, held=0.08):
        for pad in pads:
            self.mark(f"Pad{pad}")
            self.panel.pad(pad, held=held)
            time.sleep(0.06)

    def pad_hold(self, pad):
        self.mark(f"Pad{pad}", "HOLD")
        self.panel.pad_down(pad)
        time.sleep(0.32)

    def pad_let_go(self, pad):
        self.panel.pad_up(pad)
        time.sleep(0.08)

    def turn(self, knob, amount):
        self.mark(f"Knob{knob}", "TURN")
        self.panel.turn(knob, amount)
        time.sleep(0.05)

    def clicks(self, knob, count):
        """So many entries further on a knob that goes through a list."""
        self.mark(f"Knob{knob}", "TURN")
        for _ in range(abs(count)):
            self.panel.click(knob, 1 if count > 0 else -1)
            time.sleep(0.05)

    def choose(self, knob, what, wanted, direction=1, most=140):
        """Turns a knob one small movement at a time, as one does by eye, until `what` of the state is this."""
        self.mark(f"Knob{knob}", "TURN")
        for _ in range(most):
            if self.now()[what] == wanted:
                return
            self.panel.send(f"et:{knob - 1}:{0.012 * direction}")
            time.sleep(0.04)
        self.fail(f"knob {knob} never got {what} to {wanted}")

    def nav(self, clicks):
        self.mark("NavPush", "TURN")
        self.panel.nav(clicks)

    def nav_to(self, step):
        self.nav(step - self.now()["step"])
        self.expect(step=step)

    def push(self):
        self.panel.settle(quiet=0.08, longest=0.2)
        self.mark("NavPush", "PUSH")
        self.panel.press("NavPush")

    def wait(self, seconds):
        time.sleep(seconds)

    def wait_step(self, step, within=6):
        end = time.time() + within
        while self.panel.state["seqStep"] % self.panel.state["seqLen"] != step - 1:
            if time.time() > end:
                self.fail(f"step {step} never came")
            time.sleep(0.002)

    def play_along(self, hits, held=0.06):
        """hits: (step, pad). Plays them at the right moment, as a hand would, while the pattern runs."""
        for step, pad in hits:
            self.mark(f"Pad{pad}")
            self.wait_step(step)
            self.panel.pad(pad, held=held)

    def expect(self, **wanted):
        end = time.time() + 5  # a pattern waits for the next bar
        while True:
            now = self.now()
            wrong = {k: v for k, v in wanted.items() if now[k] != v}
            if not wrong:
                return
            if time.time() > end:
                self.fail(f"expected {wrong}")
            time.sleep(0.03)


def play(job):
    """Plays lessons that build on each other, on a program of their own. Returns their text, what is to be drawn, and
    a fault or None."""
    numbers, pictures, check = job
    text, shots = {}, []
    with Program(ROOT, program_file(), bundles=os.path.join(ROOT, "demos")) as panel:
        player = Player(panel)
        for number in numbers:
            started, lesson = time.time(), manual_lessons.LESSONS[number]
            lines = [f"## {number}. {lesson.title}", "", f"*{lesson.minutes} minutes.* {lesson.intro}".strip(), ""]
            for i, step in enumerate(lesson.steps, 1):
                player.where, player.marks = f"lesson {number}, step {i}: {step.text[:60]}", []
                name = f"{number:02}-{i:02}.png"
                try:
                    for action in step.do:
                        action(player)
                    if step.picture and number in pictures and not check:
                        panel.settle(longest=0.3)
                        shots.append((name, panel.frozen(), copy.deepcopy(player.marks)))
                    for action in step.after:
                        action(player)
                except Wrong as fault:
                    return text, shots, str(fault)
                lines += [f"{i}. " + step.text.replace("\n", "\n   "), ""]
                if step.picture:
                    lines += [f"   ![{lesson.title}, step {i}](manual/{name})", ""]
            text[number] = lines + ([lesson.end, ""] if lesson.end else [])
            print(f"lesson {number}, {lesson.title}: {len(lesson.steps)} steps, {time.time() - started:.0f} s", flush=True)
    return text, shots, None


def save_picture(shot):
    name, panel, marks = shot
    draw_panel(panel, marks).save(os.path.join(ROOT, PICTURES, name), optimize=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("lessons", nargs="*", type=int)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    lessons = manual_lessons.LESSONS
    wanted = args.lessons or list(range(len(lessons)))
    os.makedirs(os.path.join(ROOT, PICTURES), exist_ok=True)
    if not args.check and not args.lessons:
        for old in glob.glob(os.path.join(ROOT, PICTURES, "[0-9][0-9]-*.png")):
            os.remove(old)
    chains = []  # lessons that need the ones before them
    for number, lesson in enumerate(lessons):
        chains.append([number]) if lesson.fresh else chains[-1].append(number)
    jobs = [([n for n in chain if n <= max(wanted)], wanted, args.check) for chain in chains if set(chain) & set(wanted)]
    with multiprocessing.Pool(len(jobs)) as pool:
        results = pool.map(play, jobs, chunksize=1)
    shots = [shot for _, part, _ in results for shot in part]
    with multiprocessing.Pool(4) as pool:
        pool.map(save_picture, shots, chunksize=1)
    faults = [fault for _, _, fault in results if fault]
    if faults:
        sys.exit("\n".join(faults))
    if args.lessons:
        print("these lessons work. docs/MANUAL.md is only written when all of them are played")
        return 0
    text = {number: lines for part, _, _ in results for number, lines in part.items()}
    whole = "\n".join([manual_lessons.BEFORE.strip(), "", *[line for n in sorted(text) for line in text[n]],
                       manual_lessons.AFTER.strip(), ""])
    path = os.path.join(ROOT, "docs/MANUAL.md")
    if args.check:
        same = os.path.exists(path) and open(path, encoding="utf-8").read() == whole
        print("every step works. docs/MANUAL.md is " + ("up to date" if same else "NOT up to date"))
        return 0 if same else 1
    with open(path, "w", encoding="utf-8", newline="\n") as out:
        out.write(whole)
    print(f"every step works. {len(shots)} pictures, docs/MANUAL.md written")
    return 0


if __name__ == "__main__":
    sys.exit(main())
