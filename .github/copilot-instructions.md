# picosynth: instructions for Copilot

The full instructions for coding agents are in `AGENTS.md` at the repository root. Read it before
making changes. When reviewing a pull request, check these rules first; breaking them causes
failures that tests catch late or not at all:

- Nothing on the audio thread allocates, locks, does I/O, logs or touches USB. That covers
  `AudioCore::Process`, every `VoiceEngine` method except `Init`, and `TrackStrip`.
- Threads talk only through `SpscRing`, `Snapshot` and the atomics in `App::Model`.
- A UI widget's key includes every value that changes its pixels, and new pages are in `ui_test`.
- An MK3 screen transfer is never cancelled part-way.
- No code from GPL projects (Encdr, maschine-fl), no DaisySP LGPL code, dependencies pinned to commits.
- No ARMv8 instructions in code built for the Cortex-A7, and no POSIX APIs in `src/` outside a
  Linux-only backend.
