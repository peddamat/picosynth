# Demo songs

18 bundles in `demos/`. Start the simulator with `--bundles demos` from the main folder of the source, then open the
project list (`P`, on the controller `FILE`).

**Nobody has listened to the 15 new songs.** They were balanced by measurement (loudness, peaks, spectra, level per
track), so what is catchy and what is not is still to be decided by ear.

`tools/make_demos.py` writes them all. The three first ones are in that file, the others are one module each in
`tools/demo_songs`. All samples, SoundFonts and DX7 voices are computed there, so nothing is copied from anywhere.
Some modules import instruments from another one, so do not rename or delete one without looking.

To hear them without the program: `demo_test FOLDER` renders every song as a WAV file. Without a folder, as in CI, it
reads and loads all of them but only plays the three first ones.

## The songs

| Song | Style | BPM | Key |
|---|---|---|---|
| Tidal Shelf | House | 118 | A minor |
| Solder and Salt | Electro | 132 | E minor |
| Paper Weather | Slow and swung | 82 | D dorian |
| Glitter Tax | Filter disco, French house | 123 | F# minor |
| Concrete Halo | Techno | 134 | F harmonic minor |
| Kite Season | Liquid drum and bass | 174 | G minor |
| Neon Overpass | Synthwave | 108 | F# minor |
| Save Point Sprint | Chiptune | 150 | D major |
| Zero Voltage | Trap | 140 | F harmonic minor |
| Laundromat Moon | Lo-fi boom bap | 84 | F minor pentatonic |
| Ninety-Cent Strut | Funk | 106 | G dorian |
| Zinc Roof Relay | Reggae into dub | 74 | F# harmonic minor |
| Slow Lanterns | Ambient, downtempo | 66 | D major |
| Veranda Season | Bossa nova | 70 (a step is an eighth) | G major |
| Mango Pulse | Reggaeton | 94 | B minor |
| Masquerade of Moths | Orchestral waltz | 80 (a step is an eighth) | D harmonic minor |
| Velvet Turnstile | UK garage | 132 | G dorian |
| Gold Dust Taxi | Amapiano | 112 | C# minor |

## What to try while a song plays

A project cannot store what is played by hand, so these show the live functions. The steps were worked out from the
source and have not been tried on a device or in the simulator. Pad 1 is bottom left. The song chain changes patterns
by itself: to stay in one place, switch `SONG` off.

| Song | Try |
|---|---|
| Glitter Tax | Hold `PERFORM` for the pad effects: beat repeats, filters, octave, drum break, freeze, delay, solo. Turn `MACRO` 1 up in a drop |
| Concrete Halo | `MACRO` 2 up takes kick and bass away, `MACRO` 4 opens the stereo field. Repeat 1/8, 1/16, 1/16T in a build and let go on the drop |
| Kite Season | `MACRO` 1 closes the break, `MACRO` 2 roughens the bass. Mute track 1 or 2 to hear one drum layer alone |
| Neon Overpass | `NOTE REPEAT` on track 6. `AUTO` and turn `CUTOFF` on track 3, `ERASE` + the knob to clear. `SHIFT` + `DUPLICATE` doubles the drums |
| Save Point Sprint | `NOTE REPEAT` on the chiptune track. Hold a step pad in `STEP` for its page. Turn `EUCLID` on track 8. `VARIATION`, then undo |
| Zero Voltage | Hi-hat rolls with `NOTE REPEAT` at 1/16, 1/16T, 1/32. `EVENTS` on track 5 picks another word |
| Laundromat Moon | `PAD` mode on track 1 plays the 16 slices, `REC` re-chops them. `FIXED VEL` on track 2 picks the snare layer. Smart Strip `NOTES` strums |
| Ninety-Cent Strut | `KEYBOARD` on track 7 to solo. `STEP` on track 3 edits the drums. Smart Strip `MOD` on track 4 as a wah. `TAP` |
| Zinc Roof Relay | `KEYBOARD` on track 5, Smart Strip `PITCH`. Turn up `SEND B` on the chords. Transpose the bass with `SHIFT` + pads 13-16 |
| Slow Lanterns | `SCENE` + pads, with `CHANGE AT` off. `PATTERN` on tracks 4 and 5, which have odd lengths. `STORE NOW`, then save |
| Veranda Season | Change scenes at the half bar. `COPY` and `MOVE TO` on the Song page. Load another SoundFont in `BROWSER`. `SHIFT` + `BUNDLE` |
| Mango Pulse | Jump between build and chorus at the quarter note. Load DX7 `.syx` voices in `BROWSER`. `DUPLICATE` + pad on `PATTERN` |
| Masquerade of Moths | Scenes 7 and 8 are not in the chain. Turn `BANK` on track 6. `LOCK`, change knobs, `LOCK` again |
| Velvet Turnstile | Scene 8 is not in the chain. `BANK` on track 4. Another `ENGINE` on track 3. Another WAV on track 2 keeps the rhythm |
| Gold Dust Taxi | Scene 8 is not in the chain. `INDEX` on the log drum. `BANK` on track 5 changes the singer of the chords |

## Coverage

`demo_test` fails unless the songs together use every engine, all 24 Plaits models, all 12 delay times, all three
Clouds modes, slices, step locks, conditions, ratchets, probability, swing, polymeter, 64 steps, Euclidean fields, the
delay, `Pump`, macros, a DX7 voice, mono loading, trim and a scene outside the chain.

Not in any song:

- **Clouds `FREEZE` on.** A project saved with it loads with silent Clouds, see below. It is one of the pad effects.
- **`follow=`** is stored, but has no effect on the sound yet.
- **Factory sounds.** They cannot be chosen in the program yet (task 10b).

## Found while writing them

None of these is fixed here. The first six were read in the source or measured on the desktop build.

| What | Where |
|---|---|
| Loading a project starts each track on its `pattern=`, not on the patterns of the active scene. The generator now writes `pattern=` to match, and `demo_test` checks it | `App::ApplyProject` |
| `clouds.freeze=on` in a project leaves Clouds silent, because its buffer is empty after loading | |
| `LOCK`, then another `ENGINE`, then `LOCK` puts the old engine's values into the new one. Not reproduced | `App.cpp`, lock handling |
| Plaits `CHIPTUNE` notes never end (already task 10f) | |
| `VARIATION` can switch on an empty step, which plays C3 in any key | |
| Plaits `MODAL` is only in tune with `HARMONICS` at about 0.26 to 0.31 | Upstream model |
| `DAISY DRUM` has no rim sound, note 40 is a second snare | |
| The simulator has no key for `LOCK` | |

## Still to measure

CPU load on the Luckfox. The likely heaviest are `Masquerade of Moths` (8 SoundFont tracks with chords),
`Slow Lanterns` and `Mango Pulse`.
