# Running several agents at once

Only when the owner asks for agents. Do not write these rules out again in a brief: tell each agent to read this file.

## For every agent

- One worktree and one branch each: `tools/worktree.sh new BRANCH` (add the base your brief names). Touch no other
  worktree, and not the main checkout. Remove yours with `tools/worktree.sh done` once your work is pushed.
- Build and test with `tools/check.sh` only. It takes turns with the other agents, as the PC has 3 GB of RAM.
  `quick` or `one` while working, `full` once at the end, in the background.
- A new worktree downloads and compiles everything at its first build. Reuse yours.
- Do not use the board unless the brief says so. Only one connection to its console at a time.
- Commit on your branch, push it and open a PR, unless the brief says otherwise. Merge only if it says so.
- Report in at most 40 lines: what it does, choices you made where the plan was open, existing checks you changed and
  why, test results (say what failed or was not run), and what the owner has to try.

## For the one that starts them

- Before starting, look for work that exists already: `gh pr list`, `git worktree list`, `git log --oneline -15`.
- A brief holds only what differs: the task, the base branch, the files or parts that are this agent's alone, and
  whether it may push and merge. Point to `AGENTS.md`, `docs/CODE_MAP.md` and this file for the rest.
- Give a new agent the facts you already found (files, functions, causes), so that it does not search for them again.
- Split the work so that agents do not edit the same functions. `App.cpp` is where they collide.
