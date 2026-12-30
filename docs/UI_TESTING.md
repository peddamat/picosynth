# Testing the UI with agents

An agent looks at the two screens and works the controls through the web controller of a
`monad-pico` that is already running, on the Luckfox or in WSL. `tools/ui.py` does this with
[agent-browser](https://github.com/vercel-labs/agent-browser) in headless Chrome.

## Setup

- `monad-pico` serves its page at `http://localhost:8080/` on the owner's PC.
- `tools/ui.py install` downloads agent-browser (pinned version and checksum). Under WSL it is the
  Windows program driving the PC's Chrome, because WSL cannot reach the Windows `localhost`. It uses
  a temporary profile, not the owner's.

## Commands

```bash
tools/ui.py open                    # or: open http://host:port/
tools/ui.py shot /tmp/screens.png   # both screens, 480x272 each, magenta gap between
tools/ui.py page /tmp/page.png      # whole page: lit buttons, pad labels, knob positions
tools/ui.py press arranger          # MK3 names; `tools/ui.py buttons` lists them
tools/ui.py press file --with shift
tools/ui.py hold erase              # until `release erase`; `page` then shows which lights stay on
tools/ui.py hold pad5               # keeps a pad down, for the Step page. Also `release pad5`
tools/ui.py turn 2 0.1              # knob 1-8 under the screens, change as a share of the range
tools/ui.py nav -3                  # 4D encoder; `press nav-push` pushes it
tools/ui.py pad 1                   # also: step 1-16 (SEQ), strip 0.5
tools/ui.py pad 5 --with duplicate  # hold a button meanwhile
tools/ui.py close
```

The board keeps its state between runs. Restart `monad-pico` with `--new` for a known starting point, and do not
save over projects (`shift` + `file`) unless the task is about saving.

To play a sequence of presses and check the result, use `tools/panel.py` from Python: it needs no browser, starts a
program of its own with empty folders, and draws the whole controller with its lights. `tools/manual_lessons.py` shows how.

Without a board, run the Linux build and `open http://localhost:8931/`. It needs no sound card, and
empty folders keep the owner's files out of it:

```bash
mkdir -p /tmp/ui-samples /tmp/ui-projects
~/picosynth-build/picosynth/desktop/monad-pico-web --web --no-audio --port 8931 \
    --samples /tmp/ui-samples --projects /tmp/ui-projects
```

## Screen review

Does each screen make sense, and could it be better? Look at both screens together, in three passes:

1. **Cold read.** An agent that has not seen the code or the mockup says what each element means,
   what each knob will do and what it would press next, and marks each answer as read or guessed.
2. **Fact check.** A second agent, with the source, marks the wrong and the guessed answers. Those
   are the unclear elements.
3. **Critique.** Does anything contradict something else; is the selection and mode obvious; are
   warnings where the eye is; does the same thing look and read the same on every view; is space
   wasted or crowded; what differs from `docs/design/mk3_pico_groovebox.html`.

Each finding names the view, the element, the problem, one proposed change and its severity. The
owner decides what changes. `ui_test <folder>` writes pictures of views without a board, with
made-up data.

## Task testing

- **Task:** a goal in a musician's words, a starting state, a limit on actions and a check the tester
  does not see. For example: put a kick on every beat of track 1; load a sample on track 3 and play
  it; darken the bass and save.
- **Tester:** uses only `tools/ui.py`. Before each action it writes what it expects, and afterwards
  what changed. A wrong expectation is a finding. Run without and then with a control sheet.
- **Repeat** 3 to 5 times and report what recurs.

## Limits

- The page lays the controls out its own way, so how easy something is to find on the MK3 is not
  tested here.
- The agent cannot hear, or feel reach, knob resolution, pad response or latency.
- Screenshots do not tell whether text is legible on the real screens.
- That the tester does not read the source depends on its instructions; nothing enforces it.

## What to test

Workflows, measures, the button assignment review and the findings so far are in
`docs/UI_TEST_PLAN.md`.
