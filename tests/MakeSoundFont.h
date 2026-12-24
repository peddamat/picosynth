// Builds a small SoundFont in memory, so tests and boardtest need no files from elsewhere.
//
//   bank 0    0 "Sine"      one looped layer, key 60 plays 480 Hz
//             5 "Stereo"    480 Hz on the left, 960 Hz on the right
//   bank 8    5 "Filter"    like "Stereo", with the low-pass filter on
//   bank 128  0 "Kit"       key 36 only, played once
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

class SoundFontMaker {
public:
    static constexpr int kLength = 4800;   // frames per sample
    static constexpr float kLevel = 16000.0f / 32767.0f;

    static std::string Make() {
        SoundFontMaker m;
        const int sine = m.Instrument({{{kLoop, 1}, {kSample, 0}}});
        const int stereo = m.Instrument({{{kLoop, 1}}, {{kPan, -500}, {kSample, 0}}, {{kPan, 500}, {kSample, 1}}});
        const int filter =
            m.Instrument({{{kCutoff, 9000}, {kLoop, 1}}, {{kPan, -500}, {kSample, 0}}, {{kPan, 500}, {kSample, 1}}});
        const int kit = m.Instrument({{{kKeys, 36 | 36 << 8}, {kSample, 1}}});
        // Not in order, as in many real files.
        m.Preset("Kit", 128, 0, kit), m.Preset("Stereo", 0, 5, stereo);
        m.Preset("Sine", 0, 0, sine), m.Preset("Filter", 8, 5, filter);
        return m.File();
    }

private:
    enum { kCutoff = 8, kPan = 17, kInstrument = 41, kKeys = 43, kSample = 53, kLoop = 54 };
    using Zone = std::vector<std::pair<int, int>>;

    int Instrument(const std::vector<Zone>& zones) {
        Name(inst_, "Instrument"), Put(inst_, ibags_, 2);
        for (const Zone& zone : zones) {
            Put(ibag_, int(igen_.size() / 4), 2), Put(ibag_, 0, 2);
            for (const auto& g : zone) Put(igen_, g.first, 2), Put(igen_, g.second, 2);
            ++ibags_;
        }
        return instruments_++;
    }
    void Preset(const char* name, int bank, int number, int instrument) {
        Name(phdr_, name), Put(phdr_, number, 2), Put(phdr_, bank, 2), Put(phdr_, pbags_, 2);
        for (int i = 0; i < 3; ++i) Put(phdr_, 0, 4);
        Put(pbag_, int(pgen_.size() / 4), 2), Put(pbag_, 0, 2);
        Put(pgen_, kInstrument, 2), Put(pgen_, instrument, 2);
        ++pbags_;
    }
    std::string File() {
        std::string smpl, shdr;
        for (int s = 0; s < 2; ++s) {  // 480 and 960 Hz, both a whole number of times in the loop
            const int start = s * (kLength + 46);
            for (int i = 0; i < kLength + 46; ++i) {
                const double wave = std::sin(6.283185307179586 * (s + 1) * i / 100.0);
                Put(smpl, i < kLength ? int(std::lrint(16000.0 * wave)) : 0, 2);
            }
            Name(shdr, "Sample");
            for (int v : {start, start + kLength, start + 1000, start + 3000, 48000}) Put(shdr, v, 4);
            Put(shdr, 60, 1), Put(shdr, 0, 1), Put(shdr, 0, 2), Put(shdr, 1, 2);
        }
        // Every table ends with a closing record.
        Name(phdr_, "EOP"), Put(phdr_, 0, 4), Put(phdr_, pbags_, 2), phdr_.append(12, '\0');
        Put(pbag_, int(pgen_.size() / 4), 4);
        Name(inst_, "EOI"), Put(inst_, ibags_, 2);
        Put(ibag_, int(igen_.size() / 4), 4);
        Name(shdr, "EOS"), shdr.append(26, '\0');

        const std::string none(10, '\0'), end(4, '\0');
        const std::string tables = Chunk("phdr", phdr_) + Chunk("pbag", pbag_) + Chunk("pmod", none) +
                                   Chunk("pgen", pgen_ + end) + Chunk("inst", inst_) + Chunk("ibag", ibag_) +
                                   Chunk("imod", none) + Chunk("igen", igen_ + end) + Chunk("shdr", shdr);
        // The odd length needs a padding byte, which TinySoundFont by itself does not skip.
        return Chunk("RIFF", "sfbk" + Chunk("LIST", "INFO" + Chunk("INAM", "Odd")) +
                                 Chunk("LIST", "sdta" + Chunk("smpl", smpl)) + Chunk("LIST", "pdta" + tables));
    }

    static void Put(std::string& to, int value, int bytes) {
        for (int i = 0; i < bytes; ++i) to.push_back(char(uint32_t(value) >> (8 * i) & 255u));
    }
    static void Name(std::string& to, const char* name) {
        char text[20] = {};
        std::strncpy(text, name, 19);
        to.append(text, 20);
    }
    static std::string Chunk(const char* id, const std::string& body) {
        std::string s = id;
        Put(s, int(body.size()), 4);
        s += body;
        if (body.size() & 1) s.push_back('\0');
        return s;
    }

    std::string phdr_, pbag_, pgen_, inst_, ibag_, igen_;
    int instruments_ = 0, ibags_ = 0, pbags_ = 0;
};
