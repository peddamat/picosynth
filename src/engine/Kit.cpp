#include "engine/Kit.h"

#include <algorithm>
#include <cstring>

#include "engine/gpl/KitCircuits.h"

namespace monad {

KitPad PadOf(const EnginePatch& kit, int pad) {
    KitPad p;
    std::memcpy(&p, kit.bytes + size_t(pad & 15) * sizeof p, sizeof p);
    return p;
}

int KitPadOf(int note) { return (note - kKitFirstNote + 48) & 15; }

KitGroup KitGroupOf(int pad) {
    static constexpr KitGroup kGroups[kKitPads] = {
        KitGroup::Kick, KitGroup::Snare, KitGroup::Snare, KitGroup::Snare, KitGroup::Snare, KitGroup::Perc,
        KitGroup::Hats, KitGroup::Perc,  KitGroup::Hats,  KitGroup::Perc,  KitGroup::Hats,  KitGroup::Perc,
        KitGroup::Perc, KitGroup::Hats,  KitGroup::Perc,  KitGroup::Hats};
    return kGroups[pad & 15];
}

const char* KitPadName(int pad) {
    static const char* const kNames[kKitPads] = {"KICK",     "RIM",  "SNARE",  "CLAP",  "SNARE 2", "LOW TOM",
                                                 "HAT",      "MID TOM", "SHAKER", "HI TOM", "OPEN HAT", "PERC 1",
                                                 "PERC 2",   "CRASH", "PERC 3", "RIDE"};
    return kNames[pad & 15];
}

const char* KitPadShortName(int pad) {
    static const char* const kNames[kKitPads] = {"BD", "RS", "SD", "CP", "SD2", "LT", "CH", "MT",
                                                 "SH", "HT", "OH", "P1", "P2",  "CR", "P3", "RD"};
    return kNames[pad & 15];
}

void LimitKit(EnginePatch& kit) {
    for (int pad = 0; pad < kKitPads; ++pad) {
        uint8_t* const p = kit.bytes + size_t(pad) * sizeof(KitPad);
        if (p[0] >= kNumDrumModels) p[0] = kDrumOff;
        p[7] &= 0xF3;
    }
}

const EnginePatch& DefaultKit() {
    static const EnginePatch kit = [] {
        // The 808 as it left the factory, with the levels of 808 Classic in presets/factory.sounds
        constexpr struct { uint8_t model, level, pan, mode; } kPads[kKitPads] = {
            {kDrum808Kick, 192, 128, 0},      {kDrum808Rim, 184, 116, 0},    {kDrum808Snare, 200, 128, 0},
            {kDrum808Clap, 181, 136, 0},      {kDrum808Clave, 175, 150, 0},  {kDrum808TomLow, 175, 96, 0},
            {kDrum808Closed, 169, 140, 1},    {kDrum808TomMid, 172, 128, 0}, {kDrum808Maraca, 172, 104, 0},
            {kDrum808TomHigh, 180, 160, 0},   {kDrum808Open, 161, 140, 1},   {kDrum808CongaLow, 161, 90, 0},
            {kDrum808CongaHigh, 173, 166, 0}, {kDrum808Cymbal, 159, 112, 0}, {kDrum808Bell, 152, 148, 0},
            {kDrum808CongaMid, 158, 128, 0}};
        EnginePatch made;
        made.engine = EngineId::Kit;
        for (int i = 0; i < kKitPads; ++i) {
            const KitPad pad = {kPads[i].model, 128, 128, 128, 128, kPads[i].level, kPads[i].pan, kPads[i].mode};
            std::memcpy(made.bytes + size_t(i) * sizeof pad, &pad, sizeof pad);
        }
        return made;
    }();
    return kit;
}

}  // namespace monad
