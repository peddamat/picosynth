# What was on the screens: the log and the marks

For matching a remark ("this page is unclear") with what was on the screens at that moment.

## For the player

**`SHIFT` + `SETTINGS`** marks a moment, on every page and also while playing. The title says `This is mark 8`, and nothing
else changes. A mark is a picture of both screens and the last 60 lines of the log, in `MARKS` on the card. It is there after
the board was switched off too. The last 50 are kept.

## The log

Text in `/tmp/picosynth-use.log`, so in RAM: it does not wear the card, and it is gone when the board is switched off. At
256 KB it starts again, and the one before stays as `.old`.

```
812.4 group C
812.4 = SEQ, track 3 PLAITS 'Glass Tower', pattern A, step 1, octave 2, pads, song 'Night Bus.monad', playing
815.0 knob 2 VELOCITY 96, -0.09
816.2 key 4 UNDO
```

The number is the time in seconds since the start of the board, as in `/proc/uptime`, because its clock is not set. A line
with `=` says which page is open and what it is about. It is written when that changes. Knobs have one line when they rest,
with the value that they ended on and how far they were turned, where 1 is the whole range. Pads that are played have one line together.

## Reading them

`python3 tools/use_log.py fetch FOLDER` reads the last lines and every new mark over the serial console, checks them and
writes a PNG for each mark. It says what time it is now on the board. `show FILE.mark` does the same for a file from the card.

**On the owner's PC** (`tools/mk3_on_pc.sh`) the marks are in `~/monad-data/MARKS` in WSL, not on the board, and the log is
`/tmp/picosynth-use.log` there. If the board has no marks, look here: `python3 tools/use_log.py show COPY/*.mark` on a copy,
because the PNG goes beside the file and the folder belongs to root.

`--log FILE`, `--marks DIR` and `--no-log` of the Linux program change the places or turn it off. The simulator has no log.

## How it works

- The input thread passes its events through a ring to the UI thread, which knows the page and makes the lines
  (`src/app/UseLog.cpp`). The loader thread writes them. The audio thread is not part of it.
- A mark is drawn anew for the state of that moment, as if `SHIFT` were not held. Otherwise the picture would have the names
  of the keys with `SHIFT`, or the Shift page.
- A file is text, then `picture 480 272`, and then for each screen runs of a byte (the length less one) and two bytes
  (RGB565, the low one first).
- Without a card, marks go beside the log and are gone with it.
