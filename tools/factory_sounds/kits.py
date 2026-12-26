"""KIT: 16 drums each. A drum is the name of its model (src/engine/gpl/KitCircuits.h) and what differs from its design:
t = semitones, d = times as long, o = tone and p = punch (-1..1), v = dB, l = place (-1 left .. 1 right), x = drive (0..15).
"""
import math
import os
import re

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

# In the order of the pads: note 36 is the first. LEVELS is how loud a drum is to the ear, in dB against the kick. What it
# takes for that was measured (audio_test sounds) and is in presets/factory.sounds. v= is the difference from it.
#          KICK RIM SNARE CLAP SNARE2 LOTOM HAT MIDTOM SHAKER HITOM OPEN PERC1 PERC2 CRASH PERC3 RIDE
LEVELS = (0, -13, -4, -6, -7, -6, -13, -6, -16, -7, -10, -10, -10, -9, -11, -12)
PLACES = (0, -.15, 0, .1, .1, -.45, .2, 0, -.35, .45, .2, -.5, .5, -.25, .3, .35)
CHOKES = {6: 1, 10: 1}  # a closed hat ends the open one

KITS = [
    # ---- The machines
    ("808 Classic", "The 808 as it left the factory. Long kick, snappy snare, square-wave metal.", """
     808Kick | 808Rim | 808Snare | 808Clap | 808Clave | 808TomLow | 808Closed | 808TomMid
     808Maraca | 808TomHigh | 808Open | 808CongaLow | 808CongaHigh | 808Cymbal | 808Bell | 808CongaMid"""),
    ("808 Long Boom", "The 808 with its kick opened all the way, for one note per bar.", """
     808Kick d=4 t=-1 o=.2 x=3 | 808Rim t=2 | 808Snare t=1 p=.5 | 808Clap d=1.6 | 808Snare t=-4 o=-.5 d=1.8 | 808TomLow d=2.5
     808Closed d=.7 o=.4 | 808TomMid d=2.5 | 808Maraca o=.4 | 808TomHigh d=2.5 | 808Open d=1.7 o=.3 | 808CongaLow d=2
     808CongaHigh d=2 | 808Cymbal d=1.8 | 808Bell t=-3 | 808Clave"""),
    ("909 Classic", "The house and techno machine: hard kick, noisy snare, crunchy hats.", """
     909Kick d=.55 | 909Rim | 909Snare | 909Clap | 909Snare t=3 d=.6 o=.4 | 909TomLow | 909Closed | 909TomMid
     HatTight o=-.2 | 909TomHigh | 909Open | 808CongaMid | 808Bell | 909Crash | Shaker | 909Ride"""),
    ("909 Warehouse", "The 909 overdriven until the kick is a square. Peak time.", """
     909Kick d=.8 t=-1 x=10 o=.5 p=.5 | 909Rim x=6 t=-3 | 909Snare d=.5 x=6 p=.5 | 909Clap x=5 d=.7 | 909Snare t=-5 x=9 d=.7 | 909TomLow t=-3 x=10 d=.5
     909Closed d=.6 x=4 o=.3 | 909TomMid t=-3 x=10 d=.5 | HatChain d=.5 x=4 | 909TomHigh t=-3 x=10 d=.5 | 909Open d=1.3 x=4 | FmGrowl d=.4 t=5
     Anvil d=.3 v=-3 | 909Crash d=.6 x=3 | FmZap d=.4 v=-4 | 909Ride x=5 o=.3"""),
    ("909 Garage", "Short kick, tight snare and a lot of swing in the hats. Two-step.", """
     909Kick d=.3 t=2 p=.4 | WoodBlock t=-4 d=.6 | 909Snare t=5 d=.4 p=.4 o=.4 | ClapTight | SnareTight t=3 d=.7 | 909TomLow d=.35 t=3
     HatTight d=.8 | 909TomMid d=.35 t=3 | Shaker d=.7 | 909TomHigh d=.35 t=3 | 909Open d=.5 o=.2 | 808Rim t=3
     CrBongo t=3 | 909Crash d=.5 | Bottle t=5 d=.6 | 909Ride d=.5 o=.3"""),
    ("CR Rhythm Box", "The preset box of the late seventies: soft kick, thin metal, bossa nova in a corner.", """
     CrKick | CrRim | CrSnare | CrMetal | CrSnare t=5 d=.6 | CrTom t=-5 | CrClosed | CrTom
     808Maraca o=-.3 | CrTom t=5 | CrOpen | CrConga | CrBongo | CrCymbal | CrBell | CrTambourine"""),
    ("Digital Eighties", "Hard digital drums under gated snares. Big hair, bigger toms.", """
     KickPunch t=2 d=.8 | FmRim | SnareGate | ClapRoom | SnareGate t=4 d=.7 o=.3 | TomAcoustic t=-5 d=1.6 x=5
     909Closed o=.3 d=.8 | TomAcoustic t=0 d=1.6 x=5 | 808Maraca | TomAcoustic t=6 d=1.6 x=5 | 909Open | FmTom t=3 d=1.4
     FmTom t=9 d=1.4 | Crash | 808Bell | Ride"""),
    ("Electro 1983", "Robots at the roller rink: 808 thump, zaps and that cowbell.", """
     KickPunch t=1 d=.6 o=-.5 p=-.3 | 808Rim | FmSnare t=2 d=.8 p=.3 | 808Clap p=.4 | 808Snare t=5 o=.5 p=.7 | FmTom t=-7 d=1.3
     CrClosed o=.3 d=1.3 | FmTom d=1.3 | 808Maraca | FmTom t=7 d=1.3 | 808Open d=.8 | FmZap t=7 d=.5
     FmZap t=-5 d=1.2 | 808Cymbal | 808Bell p=.4 | 808Clave"""),
    # ---- Hip hop and its family
    ("The Boss", "A long tuned 808, a crisp snare and hats made for rolls. Black car, slow lane.", """
     KickTrap d=1.5 x=4 t=-2 | Snap | SnareTrap | ClapRoom p=.3 | 808Rim x=4 t=-2 | Timpani t=-3 v=-1
     HatTight | Taiko t=3 | HatAir v=2 | TomAcoustic t=3 d=1.3 x=3 | HatOpen d=.8 | Triangle v=-3
     808Clave t=-5 | Crash d=1.3 o=-.2 | 808Bell t=-7 d=1.5 | Ride o=-.2"""),
    ("Trap Machine", "Hard short 808 with a click, layered clap and razor hats.", """
     KickTrap d=.6 x=8 p=.6 t=3 | 808Rim t=5 | SnareTrap t=3 p=.4 d=.8 | 808Clap x=4 o=.4 | SnareTrap t=8 d=.5 | 808TomLow x=5 d=1.8 t=-3
     HatTight d=.7 t=4 o=.4 | 808TomMid x=5 d=1.8 | HatAir d=.6 | 808TomHigh x=5 d=1.8 | HatOpen d=.6 o=.4 | Bottle t=7 d=.5
     FmZap t=12 d=.4 v=-3 | 909Crash d=1.2 | Snap t=4 | NoiseFall d=.7 v=-3"""),
    ("Drill Slide", "A low kick made to be slid between notes, a dry snare, restless percussion.", """
     KickTrap d=3 t=-7 p=-.8 o=.7 x=9 | WoodBlock t=3 d=.7 | SnareTight t=5 d=.7 x=5 o=.3 | ClapTight t=-3 | 808Rim t=-3 x=5 | KickTrap t=3 d=.8 x=6
     808Closed d=.45 o=.7 | KickTrap t=8 d=.7 x=6 | Shaker d=.6 o=.4 | KickTrap t=12 d=.6 x=6 | 909Open d=.35 o=.4 | CrBongo t=7 x=3
     Bottle t=-4 d=.7 | Crash d=.6 | Triangle d=.3 v=-3 | Vinyl v=2"""),
    ("Boom Bap", "A dusty kick, a fat snare and crackle from the record it all came from.", """
     KickDust | 909Rim t=-4 x=3 | SnareFat x=6 | ClapRoom o=-.3 x=3 | SnareAcoustic t=-3 x=7 d=.7 | TomAcoustic t=-4 x=5 d=.7
     909Closed o=-.5 x=3 | TomAcoustic x=5 d=.7 | Shaker o=-.5 | TomAcoustic t=5 x=5 d=.7 | HatOpen o=-.6 x=4 d=.9 | Bongo x=5 o=-.3
     Bongo t=5 x=5 o=-.3 | Crash o=-.5 d=.7 | Vinyl v=4 d=2 | Ride o=-.5 d=.8"""),
    ("Lo-Fi Study", "Everything through a tired tape: soft edges, no top, a warm thud.", """
     KickDust t=-3 o=-.7 d=1.3 p=-.4 | WoodBlock t=-7 o=-.7 | SnareBrush t=-2 o=-.5 x=4 d=.6 v=3 | Snap o=-.6 t=-5 | CrSnare t=-6 o=-.7 | CrTom t=-7 o=-.6
     CrClosed o=-.8 v=2 | CrTom t=-2 o=-.6 | Shaker o=-.8 v=2 | CrTom t=3 o=-.6 | CrOpen o=-.8 d=.7 v=1 | Kalimba t=-5 o=-.6
     Kalimba o=-.6 | CrCymbal o=-.7 | Vinyl d=3 v=5 | CrMetal o=-.7 t=-5"""),
    ("Memphis Tape", "A cowbell that carries the tune and a kick recorded far too loud.", """
     808Kick x=15 d=2 t=3 o=.6 | 808Rim x=9 | 808Snare x=12 d=1.4 t=-2 | 808Clap x=11 o=-.4 | SnareTrap x=8 t=-5 | 808TomLow x=12 d=2 t=-5
     CrClosed x=8 o=-.5 | 808TomMid x=12 d=2 t=-5 | CrMetal x=7 t=-3 | 808TomHigh x=12 d=2 t=-5 | 909Open o=-.6 x=8 | 808Bell x=8 v=2
     808Bell x=8 t=3 v=2 | CrCymbal x=7 o=-.4 | 808Bell x=8 t=7 v=2 | 808Bell x=8 t=10 v=2"""),
    # ---- Clubs
    ("Deep House", "A round kick, a wide clap, brushed hats and a shaker that never stops.", """
     KickRound t=-1 d=1.2 o=.2 | 909Rim t=2 o=-.3 | 909Clap d=1.3 o=-.2 | SnareBrush t=3 d=.6 v=2 | Snap | 808CongaLow d=1.2
     HatAir | 808CongaMid d=1.2 | Shaker v=2 | 808CongaHigh d=1.2 | HatAirOpen | WoodBlock t=-5
     Bongo t=3 | 909Crash o=-.3 | CrBell t=-3 d=.6 | 909Ride o=-.3 d=.8"""),
    ("Minimal Click", "Tiny sounds with a lot of air between them.", """
     KickRound d=.45 t=4 p=.6 | FmRim t=9 d=.4 | ChipHat t=-9 d=.6 v=2 | Snap d=.4 t=5 | FmWood t=9 d=.5 | FmTom t=2 d=.25
     HatTight d=.35 t=7 | FmTom t=9 d=.25 | HatAir d=.35 | FmTom t=16 d=.25 | HatAirOpen d=.3 | Bottle t=14 d=.3
     WoodBlock t=12 d=.35 | CrMetal d=.6 t=7 | FmBell t=12 d=.12 | Triangle d=.15 t=5"""),
    ("Berlin Concrete", "Rumbling kick, metal struck in a stairwell, hats like gravel.", """
     KickHard x=5 t=-3 d=1.2 o=-.4 | Anvil t=7 d=.15 | CrSnare x=10 t=-7 d=.7 | 909Clap x=9 o=-.5 d=.6 | SnareGate t=-7 x=6 d=.5 | FmGrowl t=-2 d=.6
     HatChain t=5 d=.35 | FmGrowl t=5 d=.6 | 909Closed o=-.6 x=9 | FmGrowl t=10 d=.5 | HatChain d=1.1 x=4 | Anvil t=-9 d=.6
     Taiko t=4 d=.5 x=9 | NoiseFall d=1.4 x=3 | Bottle t=-9 x=7 | Ride x=9 o=-.2 d=.6"""),
    ("Detroit Night", "909 weight under 808 hats and rolling toms. Machines with a soul.", """
     909Kick d=1.2 t=-3 o=-.5 p=-.4 | 808Clave t=-3 | 808Snare t=-3 o=.6 d=1.6 p=.5 | 808Clap d=1.4 | 808Rim | 909TomLow d=.7
     CrClosed d=1.4 o=-.2 | 909TomMid d=.7 | 808Maraca | 909TomHigh d=.7 | 808Open d=1.2 | 808CongaLow t=3 d=1.6
     808CongaHigh t=3 d=1.6 | 909Crash | FmBell t=-5 d=.3 | 909Ride d=1.4"""),
    ("Jungle Breaks", "A break taken apart: high snare, ghost notes and a ride that pushes.", """
     KickAcoustic t=8 x=5 d=.6 p=.6 o=.4 | SnareAcoustic t=6 d=.35 v=-4 | SnareAcoustic t=9 x=6 p=.4 d=.7 | SnareTight t=9 x=4 | SnareAcoustic t=2 d=.5 v=-6 x=4 | TomAcoustic t=1 x=4 d=.6
     Ride t=9 d=.12 x=4 v=2 | TomAcoustic t=6 x=4 d=.6 | Tambourine d=.6 | TomAcoustic t=11 x=4 d=.6 | HatOpen x=4 | KickTrap d=2.5 t=0 v=3
     Bongo t=9 x=3 d=.6 | Crash t=3 | 808Bell t=9 d=.3 | Ride t=4 x=4 d=.7"""),
    ("Neuro Bass Kit", "Fast modern breaks: a kick like a punch and a snare at two hundred hertz.", """
     KickPunch t=5 x=7 d=.7 p=.5 | FmRim x=6 t=-3 | SnareFat t=4 x=8 p=.4 d=.8 | ClapTight x=6 | FmSnare t=1 x=8 d=.7 | FmTom t=-9 x=8 d=.8
     HatTight x=5 t=-3 | FmTom t=-3 x=8 d=.8 | HatChain t=9 d=.3 | FmTom t=4 x=8 d=.8 | HatOpen d=.6 x=5 | FmGrowl t=-5 d=1.4 v=2
     FmZap t=-9 d=1.6 x=5 | 909Crash x=5 | Anvil t=4 d=.25 x=5 | 909Ride x=7 d=.5"""),
    ("Hardstyle", "A kick that is a bass line too. The rest gets out of its way.", """
     KickHard x=14 t=3 d=1.7 o=.6 p=.5 | 909Rim x=9 t=5 | SnareTrap x=9 t=2 d=1.3 | 909Clap x=9 p=.5 | KickHard x=15 t=8 d=.6 o=.8 | KickHard t=-2 x=14 d=1.6 o=.7
     909Closed x=8 o=.5 | KickHard t=5 x=14 d=1.6 o=.7 | HatAir x=6 | KickHard t=10 x=14 d=1.6 o=.7 | 909Open x=9 d=.7 o=.5 | FmZap t=5 d=2 x=6
     NoiseFall d=2 | Crash x=6 d=1.4 | FmZap t=14 d=.7 x=8 | 909Ride x=9 o=.4"""),
    ("Footwork", "Dry 808s at double time, claps in clusters, toms that talk.", """
     808Kick d=1.6 t=6 x=9 o=.6 p=.4 | 808Rim d=.7 | ClapTight t=4 d=.7 | 808Snare d=.6 t=5 p=.6 | ClapTight t=-5 | 808TomLow d=.6 x=6
     HatAir d=.45 t=4 | 808TomMid d=.6 x=6 | 808Maraca d=.6 | 808TomHigh d=.6 x=6 | 808Open d=.45 | 808CongaMid t=5 x=4 d=.6
     808Bell t=4 d=.3 | 808Cymbal d=.4 | FmWood t=4 | KickTrap d=2.4 t=-1 v=2"""),
    ("Disco Strings Attached", "A dry live kit, handclaps, tambourine and an open hat on every off-beat.", """
     KickAcoustic t=5 d=.6 p=.7 o=.5 | SnareAcoustic t=8 d=.3 v=-3 | SnareTight t=-4 d=1.4 o=-.2 p=.3 | ClapTight d=1.6 | Snap | TomAcoustic t=-2 d=.8
     HatOpen d=.8 o=.2 | TomAcoustic t=3 d=.8 | Tambourine v=3 | TomAcoustic t=8 d=.8 | HatOpen d=1.3 o=-.1 | FmZap t=2 d=.8 v=-2
     808Bell t=2 | Crash | 808CongaHigh o=.3 | Ride o=.2"""),
    # ---- Around the world
    ("Amapiano Log", "The log drum leads. Shakers, rims and very little kick.", """
     KickRound d=.7 v=-3 | 909Rim t=3 | SnareTight t=4 d=.6 v=-3 | ClapTight t=2 v=-1 | WoodBlock t=2 | KickLog v=1
     HatAir d=.8 | KickLog t=5 v=1 | Shaker v=4 d=1.2 | KickLog t=7 v=1 | HatAirOpen d=.7 | KickLog t=12 d=.7 v=1
     808CongaHigh | HatAirOpen d=2.4 t=-3 | CrBell t=5 d=.5 | KickLog t=-5 v=1 d=1.3"""),
    ("Gqom Dark", "Broken kicks and a low drone of toms from the dark side of the hall.", """
     KickPunch t=-3 x=8 d=1.2 o=-.3 | FmRim t=-7 x=5 | SnareTight t=-7 x=6 o=-.4 | 808Clap t=-4 x=7 o=-.4 | FmWood t=-9 x=6 | Taiko x=7 t=2 d=.6
     HatChain t=-4 d=.5 o=-.3 | Taiko x=7 t=6 d=.6 | Shaker o=-.5 t=-5 | Taiko x=7 t=10 d=.5 | 808Open o=-.4 x=5 | FmGrowl t=3 d=1.2 x=4
     Bottle t=-12 x=6 | NoiseFall d=1.2 o=-.3 | FmTom t=-12 x=7 | CrMetal t=-9 x=5"""),
    ("Lagos Afro", "Congas and shakers in front, a soft kick behind, a rim for the snare.", """
     KickRound t=2 d=.6 | 808Clave t=-7 | 909Rim t=1 v=5 | Snap v=1 | SnareTight t=1 d=.7 v=-2 | 808CongaLow o=.4
     Shaker d=.7 o=.3 v=2 | 808CongaMid o=.4 | Shaker d=1.5 v=1 | 808CongaHigh o=.4 | HatAirOpen d=.6 | Tabla t=2 d=.7
     Bongo t=3 | Crash o=-.3 d=.7 | WoodBlock t=-9 d=1.4 | CrBell t=3 d=.7"""),
    ("Dembow", "Reggaeton in one row: heavy kick, snapping snare and timbales.", """
     KickPunch d=1.1 t=-2 x=3 | 808Rim t=-3 x=3 | SnareTight t=6 p=.5 x=3 | ClapTight | SnareTight t=11 d=1.4 o=-.2 | TomAcoustic t=7 d=.7 o=.4
     909Closed d=.7 | TomAcoustic t=12 d=.7 o=.4 | Guiro v=2 | TomAcoustic t=16 d=.6 o=.4 | 909Open d=.4 | 808CongaMid t=-3
     Bongo t=5 | Crash d=.9 | 808Bell t=5 d=.6 | KickTrap d=1.2 t=-1"""),
    ("Dancehall Riddim", "A one-drop that hits like a door. Woodblocks, sirens, space.", """
     KickHard x=2 o=-.6 d=.8 t=1 | WoodBlock d=1.4 v=2 | SnareGate t=7 d=.45 x=3 | 808Clap t=4 | FmSnare t=8 d=.5 | 909TomLow t=5 d=.45 x=4
     CrClosed | 909TomMid t=5 d=.45 x=4 | CrTambourine | 909TomHigh t=5 d=.45 x=4 | CrOpen d=.6 | FmZap t=9 d=2.4
     Bottle | 909Crash d=.8 | FmWood t=-3 v=2 | NoiseFall t=5"""),
    ("Havana Hands", "Congas, bongos, timbales, claves and guiro. No kit in sight.", """
     808CongaLow t=-5 d=1.4 v=2 | 808Clave v=2 | Bongo t=-2 v=2 | WoodBlock t=2 | Bongo t=5 v=1 | TomAcoustic t=8 d=.9 o=.5
     Shaker d=.5 v=3 | TomAcoustic t=13 d=.9 o=.5 | 808Maraca v=4 | TomAcoustic t=17 d=.6 o=.5 | Guiro v=4 d=1.3 | 808CongaMid o=.5
     808CongaHigh o=.5 | Crash t=5 d=.5 | 808Bell t=-1 p=-.3 v=2 | 808Bell t=6 d=.5 v=1"""),
    ("Tabla House", "Tabla strokes from low to high, finger cymbals and a drone of skin.", """
     Tabla t=-9 d=1.6 v=2 | WoodBlock t=7 d=.5 | Tabla t=7 d=.5 o=.5 v=1 | ClapTight o=-.3 | Tabla t=12 d=.4 o=.6 | Tabla t=-5 d=1.2
     Triangle t=4 d=.12 | Tabla d=1.1 | Tambourine d=.8 v=2 | Tabla t=4 d=.9 | Triangle t=4 d=.9 | Bongo t=-4 o=.3
     Bongo t=4 o=.4 | Glass t=-7 d=2.5 | Bottle t=2 | Tambourine d=2.2"""),
    # ---- Stage and studio
    ("Studio Dry", "A well-tuned kit in a dead room. Goes with everything.", """
     KickAcoustic | 909Rim t=5 o=.4 v=1 | SnareAcoustic | ClapRoom d=.6 | SnareFat o=.2 d=.7 | TomAcoustic t=-5
     HatOpen d=.15 o=-.1 | TomAcoustic | HatOpen d=.1 o=-.5 v=2 | TomAcoustic t=5 | HatOpen o=-.1 | Tambourine
     808Bell t=1 o=-.3 | Crash | Shaker | Ride"""),
    ("Brushes", "A trio at midnight. Swishes, a soft kick and a dark ride.", """
     KickAcoustic t=-2 p=-.6 o=-.4 d=1.2 | WoodBlock t=-9 o=-.4 | SnareBrush | SnareBrush d=2 v=-2 | SnareBrush t=3 d=.35 | TomAcoustic t=-3 p=-.7 o=-.4 d=1.2
     HatAir t=0 d=.7 o=-.4 | TomAcoustic t=2 p=-.7 o=-.4 d=1.2 | HatOpen d=.13 o=-.7 v=2 | TomAcoustic t=7 p=-.7 o=-.4 d=1.2 | HatAirOpen o=-.6 | Snap o=-.5
     Triangle d=.6 v=-2 | Crash o=-.5 p=-.8 d=1.3 | Shaker o=-.6 | Ride o=-.3 v=4"""),
    ("Sunday Choir", "A big gospel kit: deep snare, room claps, tambourine on two and four.", """
     KickAcoustic t=-5 d=2 p=.5 o=-.4 | SnareAcoustic t=9 d=.3 v=-2 | SnareFat d=2.2 t=-4 p=.4 | ClapRoom d=1.5 v=2 | SnareAcoustic t=-4 d=1.4 | TomAcoustic t=-7 d=1.8
     Tambourine d=.8 v=4 | TomAcoustic t=-2 d=1.8 | HatOpen d=.2 v=2 | TomAcoustic t=3 d=1.8 | HatOpen d=1.2 | ClapRoom t=4 d=.8
     Snap v=2 | Crash d=1.6 | Triangle | Ride d=1.4 o=.2"""),
    ("Concert Hall", "Timpani, field drum, cymbals and triangle. For the scene with the horses.", """
     Timpani t=-5 v=1 | SnareBrush t=5 o=.4 d=.5 | SnareAcoustic t=-2 d=2.2 p=.4 | WoodBlock t=-3 d=1.3 | SnareBrush d=1.8 o=.3 | Timpani
     Tambourine d=.7 v=3 | Timpani t=5 | Tambourine d=2 v=2 | Timpani t=7 | Triangle v=2 | Taiko t=-3 d=1.6
     Glass t=5 d=2 v=-3 | Crash d=2.2 v=3 | Triangle d=.15 v=2 | Ride d=1.6 o=-.2"""),
    ("Trailer Taiko", "Drums the size of a house. One hit is an event.", """
     Taiko t=-5 d=1.8 x=5 v=2 | WoodBlock t=-12 d=1.5 x=3 v=2 | Taiko t=9 d=.6 x=6 p=.6 | Anvil d=.6 v=-2 | SnareGate t=-9 d=1.6 x=4 | Taiko t=-2 d=1.4 x=3
     WoodBlock t=-5 v=3 | Taiko t=2 d=1.2 x=3 | HatChain t=-7 d=1.4 v=2 | Taiko t=5 d=1.1 x=3 | Tambourine t=-5 d=1.8 v=2 | Timpani t=-7 d=1.4
     FmGrowl t=-9 d=2.4 | Crash t=-5 d=2.5 v=3 | Anvil t=-7 d=1.5 v=-2 | NoiseFall d=2.5"""),
    # ---- Found things and machines that never were
    ("Game Over", "Three channels and a noise generator. All of it fits in two kilobytes.", """
     ChipKick | ChipBlip t=-12 d=.4 | ChipSnare | ChipSnare t=7 d=.6 | ChipSnare t=-7 d=1.4 | ChipTom t=-7
     ChipHat | ChipTom | ChipHat t=-5 d=.6 | ChipTom t=7 | ChipHat t=-2 d=4 | ChipBlip
     ChipBlip t=7 d=1.5 | ChipHat t=-12 d=12 v=2 | ChipBlip t=12 d=.5 | ChipKick t=12 d=2"""),
    ("Glass Kitchen", "Bottles, glasses, a pan lid and a drawer that slams.", """
     Bottle t=-17 d=1.3 p=.5 v=3 | Glass t=5 d=.15 | Pan t=9 d=.3 o=.5 p=.6 v=1 | Bottle t=-5 d=.7 p=.8 | HatChain t=-9 d=1.2 v=3 | Bottle t=-7 d=1.4
     Glass t=12 d=.2 | Bottle t=-2 d=1.4 | HatChain t=4 d=.6 v=2 | Bottle t=3 d=1.4 | Glass d=.7 | Pan t=4 d=1.6
     Pan t=-3 d=1.6 | Anvil t=9 d=1.2 v=-2 | Glass t=7 d=2 | Anvil t=14 d=.6"""),
    ("Scrap Yard", "Chains, anvils and a kick made of sheet metal. Wear gloves.", """
     Anvil t=-24 d=.5 x=9 p=.8 v=3 | Anvil t=5 d=.12 | HatChain t=-14 d=1.6 x=9 v=6 | CrMetal t=-9 x=9 | SnareGate t=-10 x=9 d=.6 | Anvil t=-12 d=.8 x=5
     HatChain t=2 d=.4 x=5 | Anvil t=-5 d=.8 x=5 | HatChain t=-5 d=.9 | Anvil t=2 d=.8 x=5 | HatChain d=2.4 x=5 | FmGrowl t=-7 x=9 d=.8
     FmGrowl t=9 x=9 d=.4 | Anvil d=2.5 t=-3 | Bottle t=-14 x=9 | FmCymbal t=-9 x=5"""),
    ("Music Box Drums", "Kalimba tines, small bells and a heart that beats softly under them.", """
     KickRound t=5 d=.35 o=-.5 p=-.3 | WoodBlock t=9 d=.6 | Kalimba t=12 d=.35 p=.8 v=3 | Snap t=3 d=.6 | Kalimba t=-12 d=.5 p=.7 | Kalimba t=-5
     Triangle t=7 d=.06 v=3 | Kalimba t=0 | Shaker t=7 d=.4 | Kalimba t=4 | Triangle t=7 d=.35 | Kalimba t=7
     Kalimba t=12 | FmBell t=9 d=1.4 v=-3 | FmBell t=4 d=.6 | FmBell t=16 d=.5 v=-2"""),
    ("Broken Radio", "Bursts, zaps and sine blips between two stations.", """
     FmKick t=-2 d=.6 p=.7 x=3 | ChipBlip t=17 d=.15 | FmSnare t=12 d=.35 x=4 | NoiseFall d=.12 t=5 | FmZap t=17 d=.3 | FmGrowl t=12 d=.25
     FmClosed d=.6 | FmGrowl t=19 d=.2 | Vinyl d=.3 v=6 | FmGrowl t=24 d=.2 | FmOpen d=.5 | FmZap t=21 d=.2
     ChipTom t=15 d=.4 | FmCymbal d=.5 | ChipBlip t=24 d=.3 | FmBell t=17 d=.25"""),
    ("FM Laboratory", "All sixteen from two sine waves. Clean, hard and a little unreal.", """
     FmKick | FmRim | FmSnare | FmSnare t=7 d=.4 p=.8 | FmSnare t=-5 d=1.6 | FmTom t=-7
     FmClosed | FmTom | FmClosed t=5 d=.5 | FmTom t=7 | FmOpen | FmWood
     FmWood t=5 | FmCymbal | FmBell d=.6 | FmBell t=7 d=.5"""),
]


def models():
    """The numbers of the models, from the enum in the header."""
    with open(os.path.join(ROOT, "src", "engine", "gpl", "KitCircuits.h"), encoding="utf-8") as f:
        text = f.read()
    body = re.sub(r"//.*", "", re.search(r"enum DrumModel[^{]*\{(.*?)\}", text, re.S).group(1))
    names = [n.strip() for n in body.split(",") if n.strip()]
    return {n[len("kDrum"):]: i for i, n in enumerate(names) if n.startswith("kDrum")}


OTHER_NAMES = {"NoiseFall": "Sweep"}


def byte(x):
    return max(0, min(255, int(round(x))))


LEVEL_BYTE = 5  # of a pad, see KitPad in src/engine/Kit.h


def pack(name, text, before=None, measured=None):
    """before: the kit as it was written last, which has the levels. measured: for each pad how loud it was then, and its
    peak, both in dB against the kick."""
    numbers = models()
    pads = [p.strip() for line in text.strip().splitlines() for p in line.split("|")]
    if len(pads) != 16:
        raise SystemExit(f"{name} has {len(pads)} pads")
    out = bytearray()
    for i, pad in enumerate(pads):
        words = pad.split()
        model = OTHER_NAMES.get(words[0], words[0])
        if model not in numbers:
            raise SystemExit(f"{name}: there is no drum {model}")
        v = dict(t=0, d=1, o=0, p=0, v=0, l=PLACES[i], x=0)
        for w in words[1:]:
            key, value = w.split("=")
            if key not in v:
                raise SystemExit(f"{name}, {model}: {key}?")
            v[key] = float(value)
        out += bytes((numbers[model], byte(128 + 4 * v["t"]), byte(128 + 256 * math.log2(v["d"]) / 6),
                      byte(128 + 127 * v["o"]), byte(128 + 127 * v["p"]), byte(192 + 4 * (LEVELS[i] + v["v"])),
                      byte(128 + 127 * v["l"]), int(v["x"]) << 4 | CHOKES.get(i, 0)))
        old = bytes.fromhex(before)[8 * i:] if before else b""
        if not old or i == 0:
            continue
        # The level that was found stays as long as the drum does
        same = all(old[b] == out[8 * i + b] for b in range(8) if b not in (LEVEL_BYTE, 6))
        level = old[LEVEL_BYTE] if same or measured else out[8 * i + LEVEL_BYTE]
        if measured:
            loudness, peak = measured[i]
            level = byte(level + 4 * min(LEVELS[i] + v["v"] - loudness, -peak))  # no peak above that of the kick
        out[8 * i + LEVEL_BYTE] = level
    return out.hex()
