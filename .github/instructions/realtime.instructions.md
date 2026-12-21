---
applyTo: "src/engine/**,src/core/**,boardtest/Load*.cpp"
---

This code runs on the real-time audio thread (priority 85, a 2.67 ms deadline on a single
1.2 GHz Cortex-A7). Outside `Init` and constructors:

- No `new`, `malloc`, `std::vector` growth, `std::string`, `std::function` with captures, exceptions,
  locks, `printf`, file or USB access.
- Bounded work per call. No loops whose length depends on user input without a fixed cap.
- Smooth parameter changes (see `Smoother`) so turning a knob does not click.
- After changing anything here, run `audio_test` in `build` (it fails on heap use) and in
  `build-arm` under `qemu-arm`.
