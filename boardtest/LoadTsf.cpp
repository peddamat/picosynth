#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#include "Load.h"
#define TSF_IMPLEMENTATION
#define TSF_NO_STDIO
#include "tsf.h"

namespace {
// Builds the smallest useful SoundFont: one preset, one looped sample.
class Sf2 {
public:
    static std::vector<uint8_t> Make() {
        constexpr int kLength = 4800;
        Sf2 samples, list, file;
        for (int i = 0; i < kLength + 46; ++i)
            samples.U16(i < kLength ? uint16_t(int16_t(12000.0 * std::sin(i * 0.0288) + 6000.0 * std::sin(i * 0.173))) : 0);

        const auto add = [&list](const char* id, const Sf2& body) { list.Chunk(id, body); };
        Sf2 phdr, pbag, pmod, pgen, inst, ibag, imod, igen, shdr;
        for (int i = 0; i < 2; ++i) {  // each list ends with a terminal record
            phdr.Name(i ? "EOP" : "Test"), phdr.U16(0), phdr.U16(0), phdr.U16(uint16_t(i)), phdr.U32(0), phdr.U32(0), phdr.U32(0);
            pbag.U16(uint16_t(i)), pbag.U16(0);
            inst.Name(i ? "EOI" : "Test"), inst.U16(uint16_t(i));
            ibag.U16(uint16_t(i ? 4 : 0)), ibag.U16(0);
        }
        pgen.U16(41), pgen.U16(0), pgen.U32(0);                          // instrument 0
        igen.U16(8), igen.U16(8000), igen.U16(9), igen.U16(60);          // filter cutoff and resonance
        igen.U16(54), igen.U16(1), igen.U16(53), igen.U16(0), igen.U32(0);  // loop, sample 0
        for (int i = 0; i < 10; ++i) pmod.U8(0), imod.U8(0);
        shdr.Name("Test"), shdr.U32(0), shdr.U32(kLength), shdr.U32(200), shdr.U32(kLength - 200), shdr.U32(48000);
        shdr.U8(57), shdr.U8(0), shdr.U16(0), shdr.U16(1);
        shdr.Name("EOS");
        for (int i = 0; i < 26; ++i) shdr.U8(0);
        add("phdr", phdr), add("pbag", pbag), add("pmod", pmod), add("pgen", pgen), add("inst", inst);
        add("ibag", ibag), add("imod", imod), add("igen", igen), add("shdr", shdr);

        Sf2 sdta, body, pdta;
        sdta.Text("sdta"), sdta.Chunk("smpl", samples);
        pdta.Text("pdta"), pdta.data_.insert(pdta.data_.end(), list.data_.begin(), list.data_.end());
        body.Text("sfbk"), body.Chunk("LIST", sdta), body.Chunk("LIST", pdta);
        file.Chunk("RIFF", body);
        return file.data_;
    }

private:
    void U8(uint8_t v) { data_.push_back(v); }
    void U16(uint16_t v) { U8(uint8_t(v)), U8(uint8_t(v >> 8)); }
    void U32(uint32_t v) { U16(uint16_t(v)), U16(uint16_t(v >> 16)); }
    void Text(const char* id) { for (int i = 0; i < 4; ++i) U8(uint8_t(id[i])); }
    void Name(const char* name) {
        char text[20] = {};
        std::strncpy(text, name, 19);
        for (char c : text) U8(uint8_t(c));
    }
    void Chunk(const char* id, const Sf2& body) {
        Text(id), U32(uint32_t(body.data_.size()));
        data_.insert(data_.end(), body.data_.begin(), body.data_.end());
    }
    std::vector<uint8_t> data_;
};

class TsfLoad final : public Load {
public:
    TsfLoad() {
        const auto file = Sf2::Make();
        synth_ = tsf_load_memory(file.data(), int(file.size()));
        if (!synth_) return;
        tsf_set_output(synth_, TSF_STEREO_INTERLEAVED, 48000, 0.0f);
        tsf_set_max_voices(synth_, 4);
    }
    ~TsfLoad() override { tsf_close(synth_); }

    void Run() override {
        if (!synth_) return;
        if (period_++ % 90 == 0) {
            tsf_reset(synth_);
            tsf_note_on(synth_, 0, 45 + period_ / 90 * 5 % 30, 0.8f);
        }
        tsf_render_float(synth_, out_, 128, 0);
    }
    float Peak() const override { return PeakOf(out_, 256); }
    bool Ok() const { return synth_ && tsf_active_voice_count(synth_) == 1; }

private:
    tsf* synth_;
    float out_[256];
    int period_ = 0;
};
}  // namespace

LoadPtr MakeTsf() {
    auto* load = new TsfLoad();
    load->Run();
    if (!load->Ok()) {  // do not report the cost of doing nothing
        delete load;
        return nullptr;
    }
    return LoadPtr(load);
}
