"""The screens of docs/REFERENCE.md: how to get to each, and what every control does there.

tools/make_reference.py plays `open`, takes the picture, checks the page and the names of the four keys above the right
screen against the running program, and plays `close`. Names printed on the controller are **bold**, words on the
screens are `like this`.
"""
import time

from manual_lessons import (DEMOS, expect, hold, let_go, nav, pad, pad_hold, pad_let_go, push, tap, turn, wait)


def step(function):
    return lambda player: function(player)


class Screen:
    """keys: (name, what it does) for the four keys above the right screen. None: the page names none.
    knobs: (number, name, what it does). more: (control, what it does). setup: named in make_reference.py."""

    def __init__(self, title, how, about, open=(), close=(), page="none", view=None, keys=None, shift_keys=(), knobs=(),
                 more=(), setup="song", picture=True):
        self.title, self.how, self.about = title, " ".join(how.split()), " ".join(about.split())
        self.open, self.close, self.page, self.view = open, close, page, view
        self.keys, self.shift_keys, self.knobs, self.more = keys, shift_keys, knobs, more
        self.setup, self.picture = setup, picture


class Part:
    def __init__(self, title, intro, screens):
        self.title, self.intro, self.screens = title, " ".join(intro.split()), screens


def record_a_knob(player):
    player.tap("Play")
    player.tap("Auto")
    player.wait_step(1)
    player.turn(5, -0.2)
    player.wait_step(9)
    player.turn(5, 0.2)
    player.tap("Auto")
    player.tap("Stop")
    player.marks = []


def rec_is_lit(player):  # it blinks, and the picture should show it bright
    was = player.panel.light("Rec")[1]
    for _ in range(100):
        now = player.panel.light("Rec")[1]
        if now and not was:
            return
        was = now
        time.sleep(0.02)


def play_loosely(player):  # beside the steps, so that there is something to see
    player.tap("PadMode")
    player.tap("Rec")
    for pad, wait in ((1, 0.0), (3, 0.31), (1, 0.42), (5, 0.28), (3, 0.33), (1, 0.2)):
        time.sleep(wait)
        player.pad(pad)
    player.tap("Rec")
    player.tap("Stop")
    player.tap("StepMode")
    player.marks = []


def pads_are_steps(player):  # as before EVENTS, for the screens that follow
    player.panel.settle(quiet=0.08, longest=0.3)
    if player.panel.state["padMode"] != 3:
        player.tap("StepMode")
        time.sleep(2.2)  # until the title does not say so any more
    player.marks = []


def encoder_right(player):
    player.mark("NavPush", "RIGHT")
    player.panel.press("NextTrack")
    player.panel.settle()


HOME = tap("ViewSound"), expect(page="none", view="sound")
MIX_KNOBS = [(1, "LEVEL", "Loudness of the chosen track"), (2, "PAN", "Left or right"),
             (3, "SEND A", "How much of the track goes to `CLOUDS`"), (4, "SEND B", "How much goes to the `DELAY`")]
MIX_4D = [("4D encoder", "Turn: choose the track. To the left or right: the last or the next effect page. A push does nothing here"),
          ("**A** to **H**", "Choose the track that knobs 1 to 4 are about")]
MIX_KEYS = [("CLOUDS", "The granular effect. Press again for its other four knobs"), ("DELAY", "The delay"),
            ("MASTER", "Returns and meters"), ("PUMP", "Ducking")]


def mix_keys(first):
    return [(first, MIX_KEYS[0][1]), *MIX_KEYS[1:]]


PAD_KEYS = [("PLAY", "Start or stop"), ("ENGINE", "The next engine on this track, at once"),
            ("MUTE", "Mute or unmute this track"),
            ("LEAD", "With `BRAIN` on, each pad becomes a chord that all tracks follow from the next bar")]
PAD_KNOBS = [(1, "ROOT", "The key of the song"), (2, "SCALE", "Its scale"), (3, "CHORD", "The kind of chord on `CHORDS`"),
             (4, "SENSITIVITY", "How hard one has to hit. With **FIXED VEL** on, it is the velocity of every hit"),
             (5, "OCTAVE", "The octave of the pads, the same as **<** and **>**"),
             (6, "BRAIN", "Lets tracks follow the chords"), (7, "FOLLOW", "Whether this track follows. Drums never do"),
             (8, "ENGINE", "Turn to go to the next engine")]
PAD_MORE = [("4D encoder", "Turn: `SCALE`. Push: **FIXED VEL** on or off"),
            ("**PAD MODE**, **KEYBOARD**, **CHORDS**", "The one that is bright opens and closes the page; another changes the pads")]
SEQ_KEYS = [("DOUBLE", "Twice as long, with the notes repeated"), ("CLEAR", "Empty the pattern of this track. Held: all four patterns, of this track or of all"),
            ("REDO", "Put back what `UNDO` took"), ("UNDO", "Take back the last change of notes")]
STEP_KEYS = [("COPY", "Copy this step"), ("PASTE", "Put the copied step here"), ("CLEAR", "Empty this step"),
             ("DONE", "Leave the page (dark while a pad holds it open)")]
STEP_KNOBS = [(1, "NOTE", "The note or drum of the step"), (2, "VELOCITY", "How hard"),
              (3, "NOTE LENGTH", "How long it sounds"), (4, "CHANCE", "How often it plays"),
              (5, "PLAYS", "A condition, such as only on some rounds of the loop"),
              (6, "REPEATS", "Rolls within the step"), (7, "TRICK", "A trick for this step, or `NONE`"),
              (8, "TIMING", "How early or late it plays, or `ON GRID`")]
SETTINGS_KEYS = [("TEST TONE", "A tone of two seconds, to check the output"), ("DEFAULTS", "All settings as they came"),
                 ("SHUT DOWN", "Press twice. Then the power can be pulled"), ("DONE", "Close")]
SETTINGS_MORE = [("4D encoder or knob 1", "Choose `Audio`, `Screens and lights`, `Pads`, `MIDI`, `Card and memory` or "
                  "`About`"), ("**SETTINGS**", "Close. Settings are kept by themselves")]

DEMO = "Tidal Shelf"
OPEN_DEMO = tap("File"), expect(page="file"), nav(DEMOS.index(DEMO)), push, expect(engine="DRUM"), wait(1), expect(page="none")

PARTS = [
    Part("The four views", """The four keys above the left screen choose the view. **CHANNEL**, **ARRANGER** and
         **MIXER** also go to `SOUND`, `SEQ` and `MIX / FX`, and **CHANNEL** closes every page.""", [
        Screen("SOUND", "**CHANNEL**, or the key `SOUND`.",
               """The sound of the chosen track. The left screen has the engine and its own four knobs, the right one the
               filter and amplifier. The knob names change with the engine, see [Engine knobs](#engine-knobs).""",
               open=(*HOME, tap("Track3")), view="sound",
               keys=[("SOUNDS", "The page of sounds, as **BROWSER** does"), ("ENGINE", "The next engine, at once"),
                     ("MORE KNOBS", "The second page of knobs, see the next screen"),
                     ("UNDO", "Take back the last knob, sound or engine change")],
               shift_keys=[("REDO", "Key 4: put it back")],
               knobs=[(1, "engine knob 1", "Here `SHAPE`"), (2, "engine knob 2", "Here `DETUNE`"),
                      (3, "engine knob 3", "Here `FOLD`"), (4, "engine knob 4", "Here `SUB`"),
                      (5, "CUTOFF", "Low-pass filter"), (6, "RESO", "Resonance of the filter"),
                      (7, "DECAY", "How long a note lasts"), (8, "FX SEND", "How much goes to `CLOUDS`")],
               more=[("4D encoder", """Turn: open the sounds, with the next one marked and heard. Push: open the sounds. Hold: the engines.
                      Left and right: another track. For a moment the right screen shows all of them, as in `SEQ`"""),
                     ("**A** to **H**", "Choose a track")]),
        Screen("SOUND, more knobs", "`SOUND`, then the key `MORE KNOBS`.",
               """Four more knobs of the sound. The lit key `MORE KNOBS` goes back. On a kit they are the loudness of the
               groups of drums instead: `KICK`, `SNARE`, `HATS` and `PERC`.""",
               open=(*HOME, tap("Action3")), close=(tap("Action3"), tap("Track1")), view="sound",
               keys=[("SOUNDS", "The page of sounds"), ("ENGINE", "The next engine"), ("MORE KNOBS", "Back to the first four"),
                     ("UNDO", "Take back the last change")],
               knobs=[(1, "ENV AMT", "How far the envelope opens the filter"), (2, "ENV DECAY", "How fast it closes again"),
                      (3, "GLIDE", "Slide from note to note"), (4, "VEL", "How much a harder hit changes")]),
        Screen("SOUND, all tracks", "On `SOUND`, push the 4D encoder to the left or right.",
               """The track before or the next one. So that you see where you are, the right screen shows all eight tracks for
               2 seconds, as `SEQ` does. Touch one of knobs 5 to 8 and `FILTER & AMP` is back at once.""",
               open=(*HOME, encoder_right), close=(tap("Track1"),), view="sound",
               keys=[("SOUNDS", "The page of sounds"), ("ENGINE", "The next engine"), ("MORE KNOBS", "The second page of knobs"),
                     ("UNDO", "Take back the last change")],
               more=[("Knobs 1 to 8", "As on `SOUND`, for the track that is marked now")]),
        Screen("SEQ", "**ARRANGER**, or the key `SEQ`.",
               """The steps of the chosen track on the left, one page of 16. On the right all eight tracks and a circle
               that shows the rhythm, with the note that new steps get in the middle. Drums show how many steps play.""",
               open=(tap("ViewSeq"),), view="seq", keys=SEQ_KEYS,
               knobs=[(1, "STEP", "Choose a step"), (2, "VELOCITY", "Of that step"),
                      (3, "CHANCE", "How often it plays. With **SHIFT**: `PLAYS`, a condition"),
                      (4, "LENGTH", "Steps in the pattern, up to 64. With **SHIFT**: `REPEATS`"),
                      (5, "NOTE LENGTH", "Of that step"), (6, "SWING", "Of the whole song"),
                      (7, "EUCLID", "Spread this many notes evenly"), (8, "ROTATE", "Shift that rhythm")],
               more=[("4D encoder", "Turn: choose a step, and hear it while nothing plays. Push: put a note there or remove it. Up and "
                      "down: choose the track. Held: open the sounds"),
                     ("**<** and **>**", "The octave, or the pages when the pattern is longer than 16 steps. Then **SHIFT** + **<** and **>** "
                      "are the octave"),
                     ("**STEP**", "The pads become the steps. On a track with drums the right screen then shows the 16 drums, and "
                      "knob 5 is `DRUM`: the one that new steps get"), ("**SHIFT** + pads", "Edit the pattern, see the Shift page")]),
        Screen("SAMPLER", "The key `SAMPLER`.",
               """The recording of the chosen track on the left, the files that can be loaded on the right. A track with a
               sample or a SoundFont also has knobs here, as in the picture, see [Engine knobs](#engine-knobs).""",
               open=(tap("Track6"), tap("SoftSampler")), close=(tap("Track1"),), view="sampler",
               keys=[("RECORD", "Open the sampling page"), ("", ""), ("", ""), ("UNDO", "Take back the last change of sound")],
               shift_keys=[("REDO", "Key 4")],
               more=[("4D encoder", "Turn: choose a file. Push: load it. **SHIFT** + push: load it as mono")]),
        Screen("MIX / FX: CLOUDS", "**MIXER**, or the key `MIX / FX`.",
               "The mixer of all eight tracks on the left, one effect on the right.",
               open=(tap("SoftMix"),), view="mix", keys=mix_keys("CLOUDS 1"),
               knobs=MIX_KNOBS + [(5, "POSITION", "Where in the recent sound the grains are taken"), (6, "SIZE", "Length of a grain"),
                                  (7, "DENSITY", "How many grains"), (8, "TEXTURE", "Their shape")], more=MIX_4D),
        Screen("MIX / FX: CLOUDS, second page", "`MIX / FX`, then the key `CLOUDS` again.", "The rest of `CLOUDS`.",
               open=(tap("Action1"),), view="mix", keys=mix_keys("CLOUDS 2"),
               knobs=[(5, "MODE", "`GRANULAR`, `STRETCH` or `LOOP DLY`"), (6, "PITCH", "Of the grains, in semitones"),
                      (7, "FEEDBACK", "Back into itself"), (8, "REVERB", "Room around it")]),
        Screen("MIX / FX: DELAY", "The key `DELAY`.", "An echo in time with the song.",
               open=(tap("Action2"),), view="mix", keys=mix_keys("CLOUDS"),
               knobs=[(5, "TIME", "In note values"), (6, "FEEDBACK", "How long it goes on"),
                      (7, "TONE", "Darker to one side, thinner to the other"), (8, "WIDTH", "How far left and right")]),
        Screen("MIX / FX: MASTER", "The key `MASTER`.", "Meters of the output and the limiter, and the effect returns.",
               open=(tap("Action3"),), view="mix", keys=mix_keys("CLOUDS"),
               knobs=[(5, "CLOUDS", "Loudness of `CLOUDS`"), (6, "DELAY", "Loudness of the delay"),
                      (7, "DLY TO CLD", "Sends the delay into `CLOUDS`"), (8, "FREEZE", "Holds what `CLOUDS` has")]),
        Screen("MIX / FX: PUMP", "The key `PUMP`.",
               """One track, the source, pushes the others down each time it plays. Choose another track than the source to
               set how far that one ducks.""",
               open=(tap("Action4"),), close=(tap("Action1"),), view="mix", keys=mix_keys("CLOUDS"),
               knobs=[(5, "PUMP", "How far the chosen track ducks"), (6, "SOURCE", "The track that pushes"),
                      (7, "RELEASE", "How fast the others come back")]),
    ]),
    Part("Sounds and pads", "Pages that choose what the pads play.", [
        Screen("Sounds", "**BROWSER** or **PLUG-IN**, or the key `SOUNDS`.",
               """All sounds, in tabs by kind. What is marked is loaded for a try: play the pads before you take it. Taking it
               closes the page. The last tabs hold your own sounds and files.""",
               open=(*HOME, tap("Browser")), close=(tap("Browser"),), page="sounds",
               keys=[("USE IT", "Keep the marked sound, and close. It blinks while one is only tried"),
                     ("SAVE MINE", "Save the sound of this track under a name"), ("UNDO", "Back to the sound from before"),
                     ("DONE", "Close. A sound that was only tried goes")],
               shift_keys=[("FAVOURITE", "Key 1: mark or unmark"), ("DELETE", "Key 2: remove one of your own sounds")],
               knobs=[(1, "KIND", "The tab"), (2, "SOUND", "Go through the list"), (3, "ENGINE", "Show one engine only"),
                      (4, "HEAR IT", "`AUTO` plays what you choose"),
                      (5, "KNOBS", "`FROM THE SOUND`, or `KEEP MINE`: the knobs of the track stay as they are. On the files tab: load as "
                       "mono")],
               more=[("4D encoder", "Turn: go through the list. Push: take the sound, and close"),
                     ("**SHIFT** + **BROWSER**", "Hear the file again"), ("Pads", "Play the sound")]),
        Screen("Pad mode: drums or notes", "Hold **PAD MODE**, or press it when it is bright. Otherwise a press only changes the pads.",
               """Every pad is one drum of a kit, or one note of all twelve. The left screen has the key and the velocity,
               the right one says what is on each pad.""",
               open=(*HOME, hold("PadMode")), close=(let_go("PadMode"),), page="pad", keys=PAD_KEYS, knobs=PAD_KNOBS, more=PAD_MORE),
        Screen("Pad mode: keyboard", "Hold **KEYBOARD**, or press it when it is bright.", "Only the notes of the key, from low to high. Coloured pads are the root.",
               open=(hold("Keyboard"),), close=(let_go("Keyboard"),), page="pad", keys=PAD_KEYS, knobs=PAD_KNOBS, more=PAD_MORE),
        Screen("Pad mode: chords", "Hold **CHORDS**, or press it when it is bright.", "One chord of the key on every pad.",
               open=(hold("Chords"),), close=(let_go("Chords"),), page="pad", keys=PAD_KEYS, knobs=PAD_KNOBS, more=PAD_MORE),
        Screen("Lead the tracks", "Press **CHORDS** until its page is there, turn `BRAIN` to `ON`, then the key `LEAD`.",
               """A pad chooses the chord for every track that follows. It changes at the next bar. `LEAD` again, or
               **CHORDS**, ends it.""",
               open=(tap("Chords"), turn(6, 0.05), tap("Action4")), close=(tap("Action4"), turn(6, -0.05), tap("Chords")), page="pad",
               keys=PAD_KEYS),
    ]),
    Part("Steps, patterns and song", "", [
        Screen("Step", "**STEP**, then hold a step pad. The page stays while you hold it.",
               """Everything about one step, with up to four notes. The knobs change all of them together, and `mixed` says
               that they differ. The right screen lists what is locked here: knob values that only this step has, up to
               four.""",
               open=(tap("StepMode"), pad_hold(1)), close=(pad_let_go(1),), page="step", view="seq", keys=STEP_KEYS,
               knobs=STEP_KNOBS,
               more=[("4D encoder", "If the step has several notes: choose the one that the knobs change"),
                     ("Knobs of `SOUND`, `MIX / FX`", "To lock one to a step: in that view, hold the pad of the step and turn it. If the "
                      "pads are not steps, hold **STEP** first"),
                     ("**STEP**", "Pressed: the pads are steps. Pressed again: they are notes. Held: they are steps until you "
                      "let go, and what was there before comes back")]),
        Screen("Events", "**EVENTS**. Press it again, or `DONE`, to finish.",
               """The step page that stays open. The pads are the notes of the marked step. It ends when you press the
               button of a view.""",
               open=(tap("Events"), tap("PadMode"), wait(2.2)), close=(tap("Chords"), tap("Events"), step(pads_are_steps)), page="step", keys=STEP_KEYS, knobs=STEP_KNOBS,
               more=[("4D encoder", "Turn: the next step. Push: put a note there or remove it"),
                     ("Pads", "Bright: a note of the step. A hit on a dark pad adds its note, a short hit on a bright one "
                      "takes it out"),
                     ("Hold a bright pad", "The knobs change this note only")]),
        Screen("Pattern", "**PATTERN**. It closes after a pad, or when pressed again. While you hold **PATTERN** it stays.",
               """Every track has four patterns. The left screen shows them all, the right one the scenes and what a
               change waits for.""",
               open=(tap("Pattern"),), close=(tap("Pattern"),), page="pattern",
               keys=[("MIX 1+2 TO 2", "Make a new pattern from two. The name says which and where to"),
                     ("SAVE FILE", "Save this pattern to a file"), ("LOAD FILE", "Load one"), ("", "")],
               knobs=[(1, "PATTERN", "Which of the four plays"), (2, "LENGTH", "Its steps"),
                      (3, "MUTATE", "How much **VARIATION** changes"), (4, "UNDO", "Left goes back, right goes forward"),
                      (5, "SCENE", "Which scene plays"), (6, "QUANTIZE", "When a change happens"),
                      (7, "COPY TO", "The pattern that a mix is written to"), (8, "MIX BY", "How two patterns are mixed")],
               more=[("Pads 1 to 4", "Choose the pattern of this track")]),
        Screen("Song", "**SCENE** (or **SELECT**). Pressed again it closes. Held, it is gone when you let go of **SCENE**.",
               """Eight scenes. A scene remembers the pattern of every track, and which tracks are muted. With `SONG` on
               they play one after the other.""",
               open=(tap("Scene"),), close=(tap("Scene"),), page="song",
               keys=[("STORE NOW", "Store what plays now in the chosen scene. Asks first if it is in use"),
                     ("COPY", "Copy the scene to a free one. The copy uses the same patterns"),
                     ("CLEAR", "Empty the scene. Asks first"), ("SONG ON", "Play the scenes in order. `SONG` when off")],
               knobs=[(1, "SCENE", "Which one you look at"), (2, "BARS", "How long it lasts in the song"),
                      (3, "IN SONG", "Whether the song plays it"), (4, "CHANGE AT", "When a change of scene happens"),
                      (5, "TRACK", "Which track knobs 6 and 7 are about"), (6, "PATTERN", "Its pattern in this scene"),
                      (7, "MUTED", "Whether it is silent in this scene"), (8, "MOVE TO", "Move the scene to another place")],
               more=[("Pads 1 to 8", "Choose a scene and go to it"), ("4D encoder", "Turn: choose. Push: go to it"),
                     ("**ERASE** + pad", "Empty a scene"), ("**DUPLICATE** + pad", "Store what plays in that scene")]),
    ]),
    Part("While a button is held", """These pages show for as long as the button is down and go when you let go. **MUTE**
         and **SOLO**, pressed shortly, are about the chosen track only.""", [
        Screen("Mute", "Hold **MUTE**.", "The pads are the eight tracks.",
               open=(hold("Mute"),), close=(let_go("Mute"),), page="mute",
               keys=[("ALL ON", "End all mutes and solos"), ("NOW", "Changes happen at once"),
                     ("NEXT BAR", "Changes wait for the next bar"), ("", "")],
               more=[("Pads 1 to 8", "Mute or unmute, as many as you like")]),
        Screen("Solo", "Hold **SOLO**.", "As `MUTE`, but the pads choose what is heard alone.",
               open=(hold("Solo"),), close=(let_go("Solo"),), page="solo",
               keys=[("ALL ON", "End all mutes and solos"), ("NOW", "Changes happen at once"),
                     ("NEXT BAR", "Changes wait for the next bar"), ("", "")],
               more=[("Pads 1 to 8", "Solo a track, or end it")]),
        Screen("Copy", "Hold **DUPLICATE**.", "Shows what is copied and what each target holds.",
               open=(hold("Duplicate"),), close=(let_go("Duplicate"),), page="copy",
               keys=[("PATTERN", "A group button copies the pattern"), ("SOUND", "It copies the sound"),
                     ("BOTH", "It copies both"), ("", "")],
               more=[("Pads 1 to 4", "Copy to that pattern of this track, and go there"),
                     ("**A** to **H**", "Copy to another track"),
                     ("**SHIFT** + **DUPLICATE**", "Not this page: it doubles the pattern")]),
        Screen("Erase", "Hold **ERASE**.", "The pads are the steps. A red one holds something.",
               open=(hold("Erase"),), close=(let_go("Erase"),), page="erase", keys=[("", "")] * 4,
               more=[("Pads", "Empty that step: its note and its locks"),
                     ("A knob", "Turn or touch one that moves by itself to remove its movement"),
                     ("**<** and **>**", "Another page of steps")]),
        Screen("Shift", "Hold **SHIFT** for half a second.",
               """A reminder of the second functions. They work at once, without waiting for this page. The keys above the
               right screen show their second functions, where a page has any. Knobs move in fine steps.""",
               open=(*HOME, tap("ViewSeq"), hold("Shift"), wait(0.8)), close=(let_go("Shift"),), keys=SEQ_KEYS,
               more=[("Pads 1, 2", "Undo, redo"), ("Pads 7, 8", "Move all notes a step earlier or later"),
                     ("Pads 9, 10", "Clear the notes, clear the recorded knobs"),
                     ("Pads 11, 12", "Copy and paste the pattern (on the step page: the step)"),
                     ("Pads 5, 6", "All notes on the grid, or half way to it (`TIGHT` 100 % and 50 %). The same pad again: as "
                                   "played. Dark while every note is on its step"),
                     ("Pads 13 to 16", "Semitone down and up, octave down and up"),
                     ("**FILE**", "Save, from anywhere"), ("**DUPLICATE**", "Double the pattern"),
                     ("**LOCK**", "Restore the knobs at once"), ("**AUTO**", "The page of recorded knobs"),
                     ("**PERFORM**", "Keep the effects on the pads"), ("**MACRO**", "Assign knobs"),
                     ("**NOTE REPEAT**", "The arpeggio"), ("**REC**", "Count-in and click"),
                     ("**TAP**", "The click on or off"), ("**ERASE**", "`REC` adds or replaces")]),
        Screen("Perform", "Hold **PERFORM**. **SHIFT** + **PERFORM** keeps it until the next tap.",
               """Sixteen effects on the pads, for as long as a pad is down. A short tap of **PERFORM** opens
               the effects of the touch strip instead.""",
               open=(*HOME, tap("ViewSeq"), hold("StripPerform"), wait(0.6)), close=(let_go("StripPerform"),),
               keys=SEQ_KEYS,
               more=[("Pads", "The effects, as named on the right screen"), ("Touch strip", "How strong, `AMOUNT`"),
                     ("**<** and **>**", "More effects"), ("**ERASE** + pad", "Remove a recorded effect")]),
        Screen("Touch strip", "Tap **PERFORM**. Another tap closes it.",
               """What the touch strip does: the filters of all tracks from the middle, or one effect for as long as a finger is
               there. Further right is more of it. `PITCH`, `MOD` and `NOTES` beside the strip give it back. While **REC** is on
               and the song plays, the effect is recorded.""",
               open=(*HOME, tap("StripPerform")), close=(tap("StripPerform"),), page="strip", 
               keys=[("", ""), ("", ""), ("", ""), ("DONE", "Close. The choice stays")],
               knobs=[(1, "EFFECT", "Go through the list")],
               more=[("4D encoder", "Turn: go through the list. Push: close"), ("Touch strip", "Try it out"),
                     ("Pads", "Play the sound")]),
    ]),
    Part("Speed, repeat and movement", "", [
        Screen("Tempo and level", "**TEMPO**, **SWING** or **VOLUME**. The same button closes it. Held, it is gone when you let go.",
               "Speed, swing, loudness and note repeat. The button you used decides what the 4D encoder changes.",
               open=(*HOME, tap("Tempo")), close=(tap("Tempo"),), page="transport",
               keys=[("PLAY", "Start or stop"), ("ENGINE", "The next engine"), ("MUTE", "Mute this track"), ("", "")],
               knobs=[(1, "TEMPO", "Beats per minute"), (2, "SWING", "Delays every second step"),
                      (3, "MASTER", "Loudness of the output"), (4, "FOLLOW", "The screens turn to the playing step"),
                      (5, "RATE", "Of note repeat"), (6, "GATE", "Length of a repeated note"),
                      (7, "VELOCITY", "Of a repeated note"), (8, "STRIP", "What the touch strip does")],
               more=[("4D encoder", "Turn: tempo, swing or volume. Push: tap the tempo"),
                     ("**TAP**", "Tap the tempo"), ("**NOTE REPEAT**", "Hold a pad to repeat its note")]),
        Screen("Arpeggio", "**SHIFT** + **NOTE REPEAT**.",
               "The notes of the held pads, one after another. Below, how a chord is strummed.",
               open=(hold("Shift"), tap("NoteRepeat"), let_go("Shift")), close=(tap("NoteRepeat"),), page="arpeggio",
               keys=[("PLAY", "Start or stop"), ("ENGINE", "The next engine"), ("MUTE", "Mute this track"), ("", "")],
               knobs=[(1, "ORDER", "Up, down, both, random, or as played"), (2, "OCTAVES", "How far it climbs"),
                      (3, "HOLD", "Goes on when the pads are let go"), (5, "RATE", "Speed"), (6, "GATE", "Length of a note"),
                      (7, "STRUM", "Time between the notes of a chord"), (8, "STRUM FROM", "Bottom or top")],
               more=[("4D encoder", "Turn: `ORDER`. Push: `HOLD`")]),
        Screen("Macros", "**MACRO**. Pressed again it closes.",
               """Four macros, each a knob that moves up to four others. To give one a knob: **SHIFT** + **MACRO**, then
               turn the knob. **SHIFT** + **MACRO** again takes the next macro.""",
               open=(*HOME, hold("Shift"), tap("Macro"), let_go("Shift"), turn(5, 0.15), turn(6, 0.15), tap("Macro")),
               close=(tap("Macro"),), page="macro",
               keys=[("PLAY", "Start or stop"), ("ENGINE", "The next engine"), ("MUTE", "Mute this track"), ("", "")],
               knobs=[(1, "MACRO 1 to 4", "Knobs 1 to 4 are the four macros"),
                      (5, "DEPTH", "Knobs 5 to 8: how far the chosen macro moves each of its knobs, also backwards")],
               more=[("4D encoder", "Turn: choose a macro. Touching knob 1 to 4 does too"),
                     ("**ERASE** + knob", "Knob 5 to 8 removes that target, knob 1 to 4 all of them")]),
        Screen("Recording notes", "**REC**. Pressed again it ends.",
               """What you play on the pads becomes notes of the pattern, with their timing. While stopped, the first pad starts
               the song and is on step 1. While it plays, recording begins at once.""",
               open=(*HOME, tap("PadMode"), tap("Rec"), step(rec_is_lit)), close=(tap("Rec"), tap("StepMode")), view="sound",
               more=[("Pads", "Up to four notes in a step. How long you hold a pad is the length of its note"),
                     ("**PLAY**", "Counts in and starts. What you play before the first step is not written"),
                     ("**STOP**", "Ends the recording too"),
                     ("**SHIFT** + **TAP**", "The click always, or as the next page says"),
                     ("**SHIFT** + **ERASE**", "`REC` replaces the notes that are there, or adds to them"),
                     ("**SHIFT** + pads 5, 6", "Afterwards: put the notes on the grid, or half way to it"),
                     ("**SHIFT** + pads 1, 3", "Take back all of it, or its last note")]),
        Screen("What REC does", "**SHIFT** + **REC**. Pressed again it closes.",
               """The count-in and the click on the left. On the right the first 16 steps that are shown: the dots are the notes as
               they were played, the squares below are where they sound.""",
               open=(*HOME, step(play_loosely), hold("Shift"), tap("Rec"), let_go("Shift"), turn(5, 0.5)),
               close=(tap("Action4"), hold("Shift"), pad(1), pad(1), let_go("Shift")),
               page="recording",
               keys=[("ADD", "New notes are added to the pattern"),
                     ("REPLACE", "The first round takes the old notes away, from the first hit on"), ("", ""), ("DONE", "Close")],
               knobs=[(1, "CLICK", "Never, while `REC` is on, or always. The count-in is always heard"),
                      (2, "CLICK LEVEL", "How loud. It is never in a sample or an export"),
                      (3, "COUNT IN", "Bars before the first step, after **REC** and **PLAY**"), (4, "TEMPO", "Of the song"),
                      (5, "TIGHT", "How far the notes go to the grid. 0% is as you played. You can turn it back at any time"),
                      (6, "NOTE LENGTH", "As long as you hold the pad, or always the same"),
                      (7, "OVERLAP", "Notes ring on over the next one. Engines with one voice always cut")]),
        Screen("Recorded knobs (automation)", "**SHIFT** + **AUTO**. To record: **AUTO** while it plays.",
               "Every knob that the pattern moves by itself, and its value along the steps.",
               open=(*HOME, step(record_a_knob), hold("Shift"), tap("Auto"), let_go("Shift")),
               close=(tap("Action4"),), page="automation",
               keys=[("CLEAR KNOB", "Remove the movement of the shown knob"), ("CLEAR ALL", "Of all knobs of this pattern"),
                     ("UNDO", "Bring it back"), ("DONE", "Close")],
               knobs=[(1, "KNOB", "Which recorded knob"), (2, "STEP", "Which step"), (3, "VALUE", "Its value there")],
               more=[("A step pad held + touch strip", "Set the value of that step"), ("**ERASE** + pad", "Remove it there")]),
        Screen("Snapshot", "**LOCK** remembers all knobs. **LOCK** again opens this page.",
               "What has moved since, on every track. **SHIFT** + **LOCK** brings everything back at once.",
               open=(*HOME, tap("Lock"), turn(5, -0.2), turn(6, 0.3), tap("Lock")), close=(tap("Action1"),), page="snapshot",
               keys=[("RESTORE", "All knobs back as they were"), ("TRACK ONLY", "Only those of this track"),
                     ("NEW", "Remember the knobs as they are now"), ("KEEP", "Keep the new values and end")],
               knobs=[(1, "TRACK", "Whose changes are listed"), (5, "scroll", "Go through a long list")]),
    ]),
    Part("Recording audio", "", [
        Screen("Sampling", "**SAMPLING**, or the key `RECORD` in `SAMPLER`.",
               "Records the line input or what picosynth plays, onto a track.",
               open=(*HOME, tap("Sampling")), close=(tap("Sampling"),), page="sampling",
               keys=[("KEEP", "Put the take on its track and save it"), ("DISCARD", "Throw it away"), ("", ""),
                     ("DONE", "Leave the page")],
               knobs=[(1, "FROM", "Line input, or the output of picosynth"), (2, "GAIN", "Of the recording"),
                      (3, "START", "At once, at a level, or at the next bar"), (4, "LEVEL", "The level that starts it"),
                      (5, "LENGTH", "Free, or a number of bars"), (6, "TO TRACK", "Where the take goes"),
                      (7, "SLICES", "Cut it into pieces for the pads"), (8, "SAVE AS", "Stereo or mono")],
               more=[("**REC**", "Start, and stop"), ("4D encoder", "Turn: `FROM`. Push: `KEEP`")]),
    ]),
    Part("Songs and files", "", [
        Screen("Files", "**FILE**. Pressed again it closes. **SHIFT** + **FILE** saves without opening it.",
               """Your songs and the demo songs. The right screen shows the tracks of the marked one. The page closes when the song
               is open.""",
               open=(*HOME, tap("File")), page="file",
               keys=[("OPEN", "Open the marked song"), ("SAVE", "Save the open song"), ("NEW", "An empty song, and close. Asks if unsaved"),
                     ("VERSIONS", "Earlier saves of this song")],
               shift_keys=[("EXPORT", "Key 1"), ("SAVE AS NEW", "Key 2: a new name, the old one stays"),
                           ("RENAME", "Key 3"), ("DELETE", "Key 4")],
               knobs=[(1, "PROJECT", "Go through the list. A tap on the knob opens")],
               more=[("4D encoder", """Turn: go through the list. Push: open, and close the page. Hold: open and play. The \
page stays, and turning plays the next one. **SHIFT** + push: save as new""")]),
        Screen("Export", "In Files, **SHIFT** + key 1.", "Writes the open song in a form for a computer.",
               open=(hold("Shift"), tap("Action1"), let_go("Shift")), close=(tap("Action4"),), page="export",
               keys=[("BUNDLE", "The song with its samples"), ("MIDI", "The notes"), ("STEMS", "One audio file per track"),
                     ("BACK", "To Files")]),
        Screen("Name", "In Files, **SHIFT** + key 3 (`RENAME`). Also used to save a sound.",
               "Type a name on the pads, like on an old telephone: hit a pad again for its next letter.",
               open=(hold("Shift"), tap("Action3"), let_go("Shift")), close=(tap("Action4"), tap("File")), page="name",
               keys=[("OK", "Take the name"), ("SPACE", "A space"), ("DELETE", "Remove a letter"), ("CANCEL", "Leave it")],
               knobs=[(1, "LETTER", "Go through all letters"), (2, "PLACE", "Move along the name"),
                      (3, "CASE", "Small or capital")],
               more=[("4D encoder", "Turn: letter. To a side: move. Push: `OK`")]),
        Screen("Versions", "In Files, the key `VERSIONS`.",
               "Every earlier save, and how it differs from the song that is open.",
               open=(tap("File"), tap("Action4")), close=(tap("Action4"), tap("File")), page="versions", setup="saved",
               keys=[("OPEN COPY", "Open it as a new song, and close. Nothing is replaced"), ("", ""), ("", ""), ("BACK", "To Files")],
               knobs=[(1, "VERSION", "Which save")], more=[("4D encoder", "Turn: choose. Push: `OPEN COPY`")]),
        Screen("Missing files", "Comes by itself when a song is opened and a file of it is not there.",
               "Pick another file for each missing one, or go on without.",
               open=(tap("File"), nav(DEMOS.index(DEMO)), push, wait(1.5)), close=(tap("Action3"),), page="missing",
               setup="missing",
               keys=[("USE THIS", "Take the marked file instead"), ("SKIP", "This track stays silent"),
                     ("SKIP ALL", "All of them"), ("", "")],
               knobs=[(1, "FILE", "Which missing file"), (5, "CHOICE", "Which file instead"),
                      (6, "HEAR IT", "`AUTO` plays the choice")],
               more=[("4D encoder", "Turn: choose a file. Push: `USE THIS`")]),
    ]),
    Part("Settings", "**SETTINGS** opens these pages and closes them.", [
        Screen("Settings: Audio", "**SETTINGS**.", "Load of the processor, dropouts, delay and memory.",
               open=(*HOME, tap("Settings")), page="settings", keys=SETTINGS_KEYS,
               knobs=[(5, "BUFFER", "Size of the sound card's buffer, where it can be set")], more=SETTINGS_MORE),
        Screen("Settings: Screens and lights", "Turn the 4D encoder.", "Brightness of the screens.",
               open=(nav(1),), page="settings", keys=SETTINGS_KEYS,
               knobs=[(5, "BACKLIGHT", "Where the controller can set it")]),
        Screen("Settings: Pads", "Turn the 4D encoder.", "How the pads answer.",
               open=(nav(1),), page="settings", keys=SETTINGS_KEYS,
               knobs=[(5, "SENSITIVITY", "How hard one has to hit"), (6, "FIXED VEL", "The velocity with **FIXED VEL** on")]),
        Screen("Settings: MIDI", "Turn the 4D encoder.", "A computer can play the eight tracks on eight channels.",
               open=(nav(1),), page="settings", keys=SETTINGS_KEYS, knobs=[(5, "CHANNEL", "The channel of track A")]),
        Screen("Settings: Card and memory", "Turn the 4D encoder.", "What is free.",
               open=(nav(1),), page="settings", keys=SETTINGS_KEYS),
        Screen("Settings: About", "Turn the 4D encoder.", "The version.",
               open=(nav(1),), close=(tap("Settings"),), page="settings", keys=SETTINGS_KEYS),
        Screen("Safe to unplug", "`SHUT DOWN`, twice.", "Nothing does anything any more. Pull the power.",
               open=(*HOME, tap("Settings"), tap("Action3"), tap("Action3"), wait(0.3)), page="goodbye", setup="last"),
    ]),
]

BEFORE = """
# picosynth: screen by screen

<!-- Written by tools/make_reference.py from tools/reference_pages.py. Do not edit this file by hand. -->

Every screen of picosynth and what each control does on it. To learn the instrument, start with
[the manual](MANUAL.md); this is for looking things up.

**Bold** is printed on the controller, `grey` is a word on a screen. Pads are counted from the bottom left. Knobs are
numbered 1 to 8 from the left, under the two screens. The yellow numbers in a picture show what was pressed to get
there. The four keys above the left screen always choose the view; those above the right screen belong to the page.
"""

AFTER = """
## Engine knobs

Knobs 1 to 4 in `SOUND` (and in `SAMPLER`, for a sample or SoundFont) belong to the engine. Knobs 5 to 8 are
`CUTOFF`, `RESO`, `DECAY` and `FX SEND` on every engine.

| Engine | Knob 1 | Knob 2 | Knob 3 | Knob 4 |
|---|---|---|---|---|
| `KIT` | `TUNE` | `LENGTH` | `TONE` | `PUNCH` |
| `POLY` | `BLEND` | `SPREAD` | `ATTACK` | `RELEASE` |
| `ANALOG` | `SHAPE` | `DETUNE` | `FOLD` | `SUB` |
| `PLAITS` | `MODEL` | `HARMONICS` | `TIMBRE` | `MORPH` |
| `DX7` | `ALGO` | `RATIO` | `INDEX` | `FEEDBACK` |
| `SF2` | `BANK` | `PRESET` | `DETUNE` | `STEREO` |
| `SAMPLER` | `START` | `END` | `SLICES` | `PITCH` |
| `DRUM` (older songs) | `TUNE` | `DECAY` | `PUNCH` | `NOISE` |

## Not shown

Without a card, picosynth first shows a message about it; **PLAY** goes on.

## How this reference was checked

`tools/make_reference.py` opens every screen on the desktop build and stops if a different page appears or the keys
above the right screen have other names than listed. The descriptions of knobs, pads and buttons were written from the
source code and are **not** checked by the script. Nothing was tried on the MK3, and nothing was judged by ear.
"""
