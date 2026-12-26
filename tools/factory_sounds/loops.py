"""The factory sounds of SAMPLER: loops and hits, played by the other engines and then treated like an old record.
make_loops.py renders them. Nothing here is sampled from anyone.

A loop is cut into 16 slices, one for each pad. Drum tracks are written with a letter for each sixteenth, a small one is soft:
K kick, S snare, N second snare, C clap, R rim, H hat, O open hat, A shaker, T M I toms, P Q W percussion, Y crash, D ride.
Other tracks are "step:notes:length:velocity", and each note of a chord gets a track of its own.
"""
DRUMS = dict(K=36, R=37, S=38, C=39, N=40, T=41, H=42, M=43, A=44, I=45, O=46, P=47, Q=48, Y=49, W=50, D=51)

ROOM = dict(clouds_mode="granular", clouds_position=0.3, clouds_size=0.6, clouds_density=0.5, clouds_texture=0.7, clouds_pitch=0,
            clouds_feedback=0.2, clouds_reverb=0.6, clouds_level=0.5)


def loop(kind, about, bpm, bars, *tracks, swing=0, slices=16, **post):
    return dict(kind=kind, about=about, bpm=bpm, bars=bars, tracks=tracks, swing=swing, slices=slices, **post)


def hit(kind, about, seconds, *tracks, **post):
    return dict(kind=kind, about=about, bpm=120, bars=4, tracks=tracks, swing=0, slices=1, seconds=seconds, **post)


def drums(kit, *rows, level=0.9, send=0.0):
    return [("drums", kit, row, level, send) for row in rows]


def part(sound, notes, level=0.7, send=0.0, engine=None, **knobs):
    return [("notes", sound, notes, level, send, engine, knobs)]


LOOPS = {
    # Breaks
    "Dusty Break": loop("kits", "Boom bap from a scratched record. 90 BPM.", 90, 2,
                        *drums("Boom Bap", "K.....k.S..k..K.K.k...K.S.....sk", "H.h.H.h.H.hhH.h.H.h.H.h.H.h.H.o."), swing=0.3, tape=1.0, crackle=0.012),
    "Attic Funk": loop("kits", "A funk drummer in a small room. 104 BPM.", 104, 2,
                       *drums("Studio Dry", "K.K.S..s.sK.S..sK.K.S..s.sk.S.ss", "H.H.H.H.H.H.H.H.H.H.H.H.H.O.H.H."), swing=0.12, tape=0.8),
    "Jungle Cut": loop("kits", "A chopped break at full speed. 168 BPM.", 168, 2,
                       *drums("Jungle Breaks", "K.K.S..s.sK.S..s.sKKS..s.sK.S.S.", "HhH.HhHhH.HhH.O.HhHhH.HhH.HhO.Hh"), crush=0.4),
    "Trap Bars": loop("kits", "Hats that roll, and a lot of air. 140 BPM.", 140, 2,
                      *drums("Trap Machine", "K......K..K.....K..K......K....K", "........C...............C......."),
                      *drums("Trap Machine", "H.h.H.hhH.h.HhhhH.h.H.h.HhHhHHHH", level=0.75)),
    "Warehouse Loop": loop("kits", "A 909 that has run since midnight. 130 BPM.", 130, 1,
                           *drums("909 Warehouse", "K...K...K...K...", "....C.......C..c", "h.O.h.O.h.O.hhO."), crush=0.15),
    "Velvet House": loop("kits", "Deep, with shakers. 122 BPM.", 122, 1,
                         *drums("Deep House", "K...K...K...K...", "aAaAaAaAaAaAaAaA", "..O.C.O...O.C.Or"), swing=0.2),
    "Log Road": loop("kits", "Log drums and shakers. 112 BPM.", 112, 2,
                     *drums("Amapiano Log", "K...K...K...K...K...K...K...K...", "AaaAaaAaAaaAaaAaAaaAaaAaAaaAaaAa",
                            "...P..Q....P.Q.....P..Q...P.Q.W."), swing=0.15),
    "Lagos Loop": loop("kits", "Syncopated and light. 104 BPM.", 104, 2,
                       *drums("Lagos Afro", "K..k..K...K.....K..k..K...K...k.", "...R..R...R.R......R..R...R.R.r.", "AaAaAaAaAaAaAaAaAaAaAaAaAaAaAaAa")),
    "Dembow Loop": loop("kits", "The one everybody knows. 96 BPM.", 96, 1,
                        *drums("Dembow", "K...K...K...K...", "...S..S....S..S.", "h.H.h.H.h.H.h.H.")),
    "Brush Loop": loop("kits", "Brushes, swung. 88 BPM.", 88, 2,
                       *drums("Brushes", "K..s..S..s.sk.S.K..s..S..s.sk.Ss", "D...D..dD...D..dD...D..dD...D.dd"), swing=0.55, tape=0.5),
    "Footwork Loop": loop("kits", "Too fast to stand still. 160 BPM.", 160, 2,
                          *drums("Footwork", "K..K..K.K..K..K.K..K..K.K.KKKKKK", "....C.......C.......C.....C.C...", "h.H.h.H.hHh.H.h.h.H.h.H.hhH.H.HH")),
    "Two Step": loop("kits", "Skips the kick you wait for. 132 BPM.", 132, 2,
                     *drums("909 Garage", "K.....k.....K...K.......k.K.....", "....C.......C..r....C..r....C...", "H.hAH.hAH.hAO.hAH.hAH.hhH.hAO.ha"), swing=0.35),
    # Records that never were
    "Penthouse Soul": loop("strings", "Strings, a grand and a harp, sped up. 84 BPM.", 84, 2,
                           *part("Full Strings", "1:d#4,g4,c5:15:92 17:c4,f4,g#4:9:88 26:d4,g4,b4:7:96", 0.62, 0.3),
                           *part("Concert Grand", "1:c3:8:92 9:g3:7:70 17:f2:8:92 26:g2:7:90", 0.7, 0.1),
                           *part("Concert Harp", "5:c5:3:66 7:d#5:3:70 9:g5:3:76 11:c6:6:80 21:c5:3:66 23:f5:3:72 25:g#5:6:78", 0.55, 0.3),
                           speed=3, tape=0.9, crackle=0.01),
    "Black Motorcade": loop("brass", "Horns in fifths over celli. The boss arrives. 70 BPM.", 70, 2,
                            *part("Forest Horn", "1:c3,g3:6:112 9:d#3,a#3:4:100 13:d3,a3:4:98 17:g#2,d#3:8:112 27:g2,d3:6:104", 0.72, 0.25),
                            *part("Celli", "1:c2,c3:15:100 17:g#2,c3:9:98 26:g2,b2:7:100", 0.6, 0.2),
                            *part("Orchestra Bells", "1:c5:4:80 17:g#4:4:74", 0.4, 0.4), tape=0.6),
    "Rainy Upright": loop("keys", "Four chords on an old piano. 76 BPM.", 76, 2,
                          *part("Old Upright", "1:c3,d#4,g4,a#4:8:84 9:g#2,c4,d#4,g4:8:78 17:f2,g#3,c4,d#4:8:80 25:g2,a#3,d4,f4:8:76", 0.75, 0.2),
                          *part("Old Upright", "7:c5:2:56 15:d#5:2:54 21:g5:3:62 29:f5:2:58", 0.65, 0.25), swing=0.2, tape=1.0, crackle=0.014),
    "Harp Staircase": loop("pluck", "Runs of a harp. 90 BPM.", 90, 2,
                           *part("Concert Harp", "1:c3:4:92 2:d#3:4:76 3:g3:4:78 4:c4:4:80 5:d#4:4:82 6:g4:4:84 7:c5:6:92 11:a#4:4:74 13:g4:4:72 15:d#4:4:70 "
                                 "17:g#2:4:92 18:c3:4:76 19:d#3:4:78 20:g#3:4:80 21:c4:4:82 22:d#4:4:84 23:g#4:6:92 27:g4:4:76 29:d4:4:72 31:b3:4:70", 0.8, 0.3),
                           tape=0.4),
    "Nylon Nights": loop("pluck", "A guitar on a warm terrace. 92 BPM.", 92, 2,
                         *part("Nylon Strings", "1:c3:6:90 3:g3:3:70 4:c4:3:76 5:d#4:3:80 7:g4:4:86 9:f4:2:74 10:d#4:2:72 11:d4:2:76 13:c4:4:74 "
                               "17:g#2:6:90 19:d#3:3:70 20:g#3:3:76 21:c4:3:80 23:d#4:4:86 25:g2:6:88 27:d3:3:72 28:g3:3:74 29:b3:3:80 31:d4:3:84", 0.8, 0.2), swing=0.15),
    "Choir Loft": loop("voice", "A choir, one floor up. 72 BPM.", 72, 2,
                       *part("Aah Choir", "1:c3,g3,d#4:15:92 17:g#2,g#3,c4:8:88 25:g2,g3,b3:8:92", 0.7, 0.4),
                       *part("Ooh Choir", "9:g4:7:70 25:d4:7:74", 0.5, 0.4), speed=2, tape=0.7, crackle=0.008),
    "Last Set": loop("brass", "A tenor saxophone, nobody left to hear it. 80 BPM.", 80, 2,
                     *part("Late Tenor", "3:g3:2:84 5:a#3:2:88 7:c4:5:100 13:d#4:1:80 14:d4:1:78 15:c4:2:84 17:a#3:3:88 21:g3:6:92 29:f3:1:74 30:g3:3:84", 0.8, 0.35),
                     *part("Suitcase", "1:c3,a#3,d#4:14:62 17:f2,g#3,d#4:14:60", 0.5, 0.2), swing=0.3, tape=0.8, crackle=0.012),
    "Dusty Vibes": loop("bells", "Vibes from the back of the shelf. 88 BPM.", 88, 2,
                        *part("Night Vibes", "1:a#4,d5:6:84 7:g4:3:70 11:f4,a#4:5:78 17:g4,c5:6:84 23:d#4:3:72 27:f4,a4:6:80", 0.75, 0.25),
                        *part("Upright Bass", "1:c2:6:96 9:g2:3:80 13:a#2:3:78 17:f2:6:96 25:c2:3:82 29:e2:3:80", 0.75), swing=0.4, tape=1.0, crackle=0.016),
    "Flute Smoke": loop("brass", "A flute that does not hurry. 140 BPM.", 140, 2,
                        *part("Concert Flute", "1:g4:5:92 7:d#5:2:84 9:d5:4:90 13:c5:4:84 17:b4:3:88 21:d5:3:84 25:g4:7:92", 0.8, 0.35), tape=0.5),
    "Suitcase Chords": loop("keys", "Ninths on an electric piano. 86 BPM.", 86, 2,
                            *part("Suitcase", "1:d3,f3,a3,c4:7:90 9:g2,f3,b3,e4:7:86 17:c3,e3,g3,b3:7:88 25:a2,g3,c4,e4:7:86", 0.75, 0.15),
                            *part("Suitcase", "15:e5:1:60 16:d5:1:62 31:g5:2:64", 0.6, 0.2), swing=0.35, tape=0.7),
    "Wound Too Tight": loop("bells", "A music box that will stop soon. 100 BPM.", 100, 2,
                            *part("Wind-Up Box", "1:c5:3:90 3:g5:3:74 5:d#5:3:78 7:g5:3:70 9:d5:3:84 11:g5:3:72 13:b4:3:80 15:g5:3:70 17:c5:3:88 19:g#5:3:74 21:d#5:3:78 "
                                  "23:g#5:3:70 25:c5:3:84 27:f5:3:74 29:b4:3:80 31:d5:3:76", 0.8, 0.3), tape=1.3, crackle=0.01),
    "Walking Home": loop("bass", "A double bass and brushes. 96 BPM.", 96, 2,
                         *part("Upright Bass", "1:c2:4:100 5:d#2:4:88 9:f2:4:92 13:f#2:4:90 17:g2:4:100 21:f2:4:88 25:d#2:4:92 29:d2:3:88 32:b1:1:70", 0.9),
                         *drums("Brushes", "D..dD..dD..dD..dD..dD..dD..dD..d", level=0.4), swing=0.5, tape=0.6),
    # Hits and noises, over the keys
    "Soul Stab": hit("stab", "Strings, horns and a piano, one eighth long.", 1.3, *part("Short Bows", "1:c4,d#4,g4:2:120", 0.7, 0.2),
                     *part("Forest Horn", "1:c3,g3:2:118", 0.7, 0.2), *part("Concert Grand", "1:c2:2:120", 0.8), tape=0.8, crackle=0.01),
    "Minor Ninth": hit("stab", "The chord every deep house record has.", 1.2, *part("Suitcase", "1:c4,d#4,g4,a#4,d5:2:110", 0.55, 0.15), crush=0.4, tape=0.4),
    "Warehouse Chord": hit("stab", "Saws in parallel, from a cheap sampler.", 1.0, *part("Seven Saws", "1:c4,d#4,g4:2:120", 0.6, 0.2), crush=0.8),
    "Choir Shout": hit("voice", "Forty people, one syllable.", 1.4, *part("Aah Choir", "1:c3,g3,c4,d#4,g4:2:120", 0.55, 0.3), tape=0.5),
    "Horn Blast": hit("brass", "A short, wide brass chord.", 1.4, *part("Open Trumpet", "1:c4,g4:3:118", 0.55, 0.25), *part("Forest Horn", "1:c3,g3:3:118", 0.7, 0.25), tape=0.4),
    "Pizz Pop": hit("strings", "A whole section plucks once.", 0.9, *part("Plucked Section", "1:c3,c4,g4,c5:2:118", 0.65, 0.2)),
    "Turnaround": hit("strings", "Strings that arrive backwards.", 2.0, *part("Full Strings", "1:c4,d#4,g4,c5:8:110", 0.6, 0.3), reverse=True, tape=0.5),
    "Reverse Crash": hit("fx", "A cymbal, pulled in.", 1.8, *drums("909 Classic", "Y"), reverse=True),
    "Ceiling Falls": hit("fx", "Taiko, low piano and a gong's worth of air.", 2.6, *drums("Trailer Taiko", "K"), *part("Concert Grand", "1:c1,c2:8:120", 0.7, 0.3),
                         *part("Brass Dawn", "1:c2:6:110", 0.6, 0.4)),
    "Up We Go": hit("fx", "Two seconds of climbing.", 2.0, *part("Climb", "1:c4:16:110", 0.7, 0.2)),
    "Dub Echo": hit("fx", "A siren in a tape loop.", 2.6, *part("Dub Siren", "1:c4:4:110", 0.7, 0.5), tape=1.2, level=0.55),
    "Record Noise": hit("fx", "The run-out groove of an old record.", 3.0, tape=0.2, crackle=0.2),
    "Phone Line": hit("fx", "Somebody hung up.", 1.6, *part("Dial Tone", "1:c4:8:110", 0.7), crush=1.0),
    "Slow Gong": hit("perc", "Temple metal, slowed down.", 3.0, *part("Temple Bowl", "1:c4:8:118", 0.8, 0.3), speed=-7, tape=0.3),
    "Kitchen Hit": hit("perc", "Glass and metal, thrown at once.", 1.0, *drums("Glass Kitchen", "K", "S", "P", "W"), crush=0.2),
    "Night Air": hit("pad", "Frozen violins behind a wet window.", 3.0, *part("Frozen Violins", "1:c4,g4,d5:20:96", 0.6, 0.4), tape=0.6, crackle=0.006),
}
