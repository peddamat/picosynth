# Files of the factory sounds for `SF2` and `SAMPLER`

The program looks for them in `SAMPLES/FACTORY` on the card first, and then in its own folder (`--factory`, in the image
`/usr/share/picosynth/samples`). A file of the same name on the card replaces the built-in one.
Projects that were made with the built-in one keep it. All tracks together have
28 MB of RAM for samples, and a track keeps its whole file there, so they are small.

| Files | Made by | From | Licence |
|---|---|---|---|
| `*.sf2` | `tools/make_samples.py`, list in `tools/factory_sounds/instruments.py`: `from` is VSCO 2, `preset` is FluidR3 | VSCO 2 Community Edition by Versilian Studios, [sgossner/VSCO-2-CE](https://github.com/sgossner/VSCO-2-CE) at `52ceb823` | CC0 1.0 |
| | | `FluidR3_GM.sf2`, Fluid Release 3 by Frank Wen, from [Debian](https://deb.debian.org/debian/pool/main/f/fluid-soundfont/fluid-soundfont_3.1.orig.tar.gz) | MIT, below |
| `*.wav` | `tools/make_loops.py`, list in `tools/factory_sounds/loops.py` | This project's engines and the instruments above | MIT, and that of FluidR3 where one of its instruments plays |

To make them again, put the recordings into two folders, `RECORDINGS/vsco` and `RECORDINGS/fluidr3`, and run both tools.

## Licence of FluidR3

Copyright (c) 2000-2002, 2008 Frank Wen

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation
files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy,
modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software
is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE
WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT
HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
