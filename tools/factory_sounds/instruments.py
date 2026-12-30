"""The factory sounds of SF2: recorded instruments. make_samples.py makes their files, make_sounds.py their entries.

from: folders of VSCO 2 CE, with the keys to take from each. preset: a program of FluidR3.
seconds: kept of a note. held: the loop starts here, for instruments that are bowed or blown. frozen: only the colour of a note,
as an endless pad. step: least distance between recordings, in keys. wide: detune of the two sides, in cents.
"""
import numpy as np

VIOLINS, CELLI = "Strings/Violin Section/", "Strings/Cello Section/"


def lowpass(x, rate, hz):
    s = np.fft.rfft(x)
    f = np.fft.rfftfreq(len(x), 1 / rate)
    return np.fft.irfft(s / np.sqrt(1 + (f / hz) ** 4), len(x))


def tape(x, rate, root):
    """Wow, flutter, dull tops and a little saturation."""
    t = np.arange(len(x)) / rate
    shift = 0.0011 * np.sin(2 * np.pi * 0.7 * t + root) + 0.00012 * np.sin(2 * np.pi * 7.3 * t)
    x = np.interp(t + shift, t, x)
    x = x / (np.max(np.abs(x)) + 1e-9)
    return lowpass(np.tanh(2.2 * x), rate, 3400)


def crushed(x, rate, root):
    """An early sampler: 12 bits at a low rate, without a filter behind it."""
    x = x / (np.max(np.abs(x)) + 1e-9)
    return np.repeat(np.round(x[::3] * 90) / 90, 3)[:len(x)]


def plated(x, rate, root):
    """A long, bright room, by convolution with noise that dies away."""
    n = int(1.6 * rate)
    noise = np.random.default_rng(root).standard_normal(n) * np.exp(-np.arange(n) / (0.32 * rate))
    size = len(x) + n
    wet = np.fft.irfft(np.fft.rfft(x, size) * np.fft.rfft(noise, size), size)
    dry = np.concatenate([x, np.zeros(n)])
    return dry * 0.45 / (np.max(np.abs(x)) + 1e-9) + wet / (np.max(np.abs(wet)) + 1e-9)


def sound(kind, about, **spec):
    return dict(kind=kind, about=about, **spec)


INSTRUMENTS = {
    # Strings
    "Violins": sound("strings", "A violin section, bowed with vibrato.", **{"from": [VIOLINS + "susVib"]}, seconds=2.0, held=0.9, step=5, release=0.35, wide=5, rate=28000),
    "Celli": sound("strings", "A cello section. Deep and warm.", **{"from": [CELLI + "susvib"]}, seconds=2.0, held=0.9, step=7, release=0.4, wide=5),
    "Full Strings": sound("strings", "Celli below, violins above. Plays whole chords.",
                          **{"from": [(CELLI + "susvib", 0, 57), (VIOLINS + "susVib", 60, 127)]}, seconds=1.8, held=0.8, step=6, attack=0.09, release=0.6, wide=8),
    "Plucked Section": sound("strings", "Pizzicato by the whole section.", **{"from": [(CELLI + "pizzT", 0, 56), (VIOLINS + "Pizz", 57, 127)]},
                             seconds=0.7, step=4, release=0.3, wide=4),
    "Short Bows": sound("strings", "Spiccato. For driving eighths.", **{"from": [(CELLI + "spic", 0, 56), (VIOLINS + "Spic", 57, 127)]},
                        seconds=0.6, step=4, release=0.25, wide=4),
    "Shivers": sound("strings", "Violins, tremolo. Something is about to happen.", **{"from": [VIOLINS + "Trem"]}, seconds=2.0, held=0.8, step=5, release=0.3, wide=6),
    "First Chair": sound("strings", "One violin with a lot of vibrato.", **{"from": ["Strings/Solo Violin/Arco Vib"]}, seconds=1.8, held=1.0, step=7, high=100, release=0.2, rate=28000),
    # Plucked
    "Concert Harp": sound("pluck", "A real harp, from the lowest string up.", **{"from": ["Strings/Harp"]}, seconds=1.7, step=9, release=0.9, wide=3),
    "Nylon Strings": sound("pluck", "A classical guitar.", preset=24, seconds=1.5, step=5, release=0.25),
    "Steel Strings": sound("pluck", "A bright acoustic guitar.", preset=25, seconds=1.5, step=5, release=0.25, rate=28000),
    "Hollow Body": sound("pluck", "A jazz guitar with the tone turned down.", preset=26, seconds=1.5, step=5, release=0.2),
    "Palm Mutes": sound("pluck", "A muted electric guitar. Tight lines.", preset=28, seconds=0.7, step=5, release=0.1),
    "Raga": sound("pluck", "A sitar with its buzzing strings.", preset=104, seconds=1.5, step=5, release=0.4),
    "Porch Banjo": sound("pluck", "Dry and quick.", preset=105, seconds=0.9, step=5, release=0.15),
    # Keys
    "Concert Grand": sound("keys", "A grand piano.", preset=0, seconds=2.1, step=9, release=0.3, wide=3, rate=26000),
    "Old Upright": sound("keys", "A small piano in a small room.", **{"from": ["Keys/Upright Nr1"]}, seconds=2.0, step=8, release=0.3, wide=3),
    "Tape Upright": sound("keys", "The same piano from a worn cassette.", **{"from": ["Keys/Upright Nr1"]}, treat=tape, seconds=1.7, step=7, low=40, high=92,
                          rate=16000, release=0.25, wide=6),
    "Suitcase": sound("keys", "An electric piano with real tines.", preset=4, seconds=1.8, step=8, release=0.25, wide=5),
    "Quills": sound("keys", "A harpsichord.", preset=6, seconds=1.4, step=6, release=0.2, rate=28000),
    # Bells
    "Orchestra Bells": sound("bells", "A glockenspiel.", **{"from": ["Percussion/Glock"]}, seconds=1.4, step=4, release=1.0, rate=32000),
    "Rosewood": sound("bells", "A marimba with soft mallets.", **{"from": ["Percussion/Marimba"]}, seconds=0.9, step=5, release=0.6),
    "Bone Bars": sound("bells", "A xylophone. Dry and hard.", **{"from": ["Percussion/Xylo"]}, seconds=0.6, step=5, release=0.4, rate=28000),
    "Night Vibes": sound("bells", "A vibraphone with its motor off.", preset=11, seconds=1.7, step=5, release=0.9, wide=4),
    "Wind-Up Box": sound("bells", "A music box.", preset=10, seconds=1.4, step=5, release=0.9, rate=28000),
    "Island Pans": sound("bells", "Steel drums.", preset=114, seconds=1.1, step=4, release=0.5, wide=4),
    # Organs
    "Stone Church": sound("organ", "A pipe organ in its church.", tune=True, preset=19, seconds=1.7, held=0.8, step=9, release=0.5, wide=4),
    "Paris Reeds": sound("organ", "An accordion.", preset=21, seconds=1.4, held=0.6, step=6, release=0.12),
    # Voices
    "Aah Choir": sound("voice", "A mixed choir, open.", tune=True, preset=52, seconds=1.7, held=0.8, step=8, release=0.5, wide=6),
    "Ooh Choir": sound("voice", "Closed mouths, soft and dark.", preset=53, seconds=1.5, held=0.7, step=6, release=0.4, wide=6),
    # Brass and winds
    "Forest Horn": sound("brass", "One French horn.", **{"from": ["Brass/F Horn/sus"]}, seconds=1.7, held=0.8, step=4, release=0.2),
    "Open Trumpet": sound("brass", "A trumpet, straight at you.", **{"from": ["Brass/Trumpet/sus"]}, seconds=1.5, held=0.7, step=4, release=0.12, rate=28000),
    "Harmon Mute": sound("brass", "A muted trumpet after midnight.", **{"from": ["Brass/Trumpet/harmonM-sus"]}, seconds=1.5, held=0.7, step=4, release=0.12, rate=28000),
    "Concert Flute": sound("brass", "A flute with vibrato.", **{"from": ["Woodwinds/Flute/susvib"]}, seconds=1.7, held=0.9, step=4, release=0.15),
    "Late Tenor": sound("brass", "A tenor saxophone.", preset=66, seconds=1.5, held=0.8, step=5, release=0.12),
    "Bright Alto": sound("brass", "An alto saxophone.", tune=True, preset=65, seconds=1.5, held=0.8, step=5, release=0.12),
    "Black Reed": sound("brass", "A clarinet.", preset=71, seconds=1.4, held=0.7, step=6, release=0.12),
    "Bamboo": sound("brass", "A shakuhachi, more breath than note.", preset=77, seconds=1.5, held=0.8, step=5, release=0.25),
    # Basses
    "Upright Bass": sound("bass", "A double bass, plucked.", preset=32, seconds=1.4, step=5, high=72, release=0.12),
    "Finger Bass": sound("bass", "A bass guitar, played with fingers.", preset=33, seconds=1.4, step=5, high=72, release=0.1),
    "Fretless": sound("bass", "It slides if you let it.", preset=35, seconds=1.5, step=5, high=72, release=0.12),
    "Thumb Bass": sound("bass", "Slapped. Hard on the front.", preset=36, seconds=1.0, step=5, high=72, release=0.08),
    # Guitar solo
    "Valve Lead": sound("lead", "An electric guitar into a hot amplifier.", preset=30, seconds=1.7, held=0.8, step=6, release=0.12, wide=5),
    # What the recordings turn into
    "Frozen Violins": sound("pad", "One moment of a violin section, forever.", **{"from": [VIOLINS + "susVib"]}, frozen=True, seconds=1.9, step=8, rate=24000,
                            attack=0.9, release=1.6, wide=9),
    "Ghost Piano": sound("pad", "What is left in the room after the piano.", **{"from": ["Keys/Upright Nr1"]}, frozen=True, seconds=1.9, step=12, low=36, high=90,
                         rate=20000, attack=0.6, release=2.0, wide=7),
    "Harp Fog": sound("pad", "Every string of the harp at once, far away.", **{"from": ["Strings/Harp"]}, frozen=True, seconds=1.9, step=10, low=40, high=92,
                      rate=20000, attack=1.2, release=2.2, wide=12),
    "Brass Dawn": sound("pad", "Horns behind the hill.", **{"from": ["Brass/F Horn/sus"]}, frozen=True, seconds=1.9, step=6, rate=16000, attack=0.8, release=1.4, wide=10),
    "Backwards": sound("fx", "A piano that runs into its own beginning.", **{"from": ["Keys/Upright Nr1"]}, reverse=True, seconds=1.2, step=9, low=36, high=90,
                       release=0.2, wide=5),
    "Glass Cathedral": sound("fx", "A glockenspiel in a very large room.", **{"from": ["Percussion/Glock"]}, treat=plated, seconds=2.0, step=7, release=1.5, wide=5, rate=28000),
    "Twelve Bit Harp": sound("chip", "The harp in an early sampler.", **{"from": ["Strings/Harp"]}, treat=crushed, seconds=0.9, step=9, low=40, high=92, rate=22050,
                             release=0.4),
}
