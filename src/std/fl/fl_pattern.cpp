#include "std/fl/fl_pattern.hpp"
#include "std/audio/pitch.hpp"
#include "std/common/module_utils.hpp"
#include <cmath>
#include <sstream>

namespace {
double numeric(const Value &v, double minimum, double maximum, bool whole=false) {
    if (v.tipo!=ValueType::NUMBER || !std::isfinite(v.numero) || v.numero<minimum || v.numero>maximum ||
        (whole && std::floor(v.numero)!=v.numero)) throw std::runtime_error("MusicValueError: valor fora do intervalo.");
    return v.numero;
}
}
FlNote::FlNote(std::shared_ptr<WavAudio> wav, unsigned pos, int key)
    : NativeObject("FlNote"), sample(std::move(wav)), step(pos), pitch(key), root(sample->rootPitch()) {}
bool FlNote::possuiMetodo(const std::string &name) const {
    return name=="tom" || name=="pitch" || name=="volume" || name=="pan";
}
Value FlNote::executarMetodo(const std::string &name,const std::vector<Value> &args) {
    ModuleUtils::quantidade(args,1,1,name);
    if (name=="tom" || name=="pitch") pitch=midiPitch(ModuleUtils::texto(args,0,name));
    else if (name=="volume") volume=numeric(args[0],0,1);
    else if (name=="pan") pan=numeric(args[0],-1,1);
    else return NativeObject::executarMetodo(name,args);
    return Value::null();
}
FlPattern::FlPattern(unsigned count,std::function<bool()> available)
    : NativeObject("FlPattern"), steps(count), audioImported(std::move(available)) {}
unsigned FlPattern::stepCount(const Value &v) {return static_cast<unsigned>(numeric(v,1,4096,true));}
bool FlPattern::possuiMetodo(const std::string &name) const {
    return name=="nota" || name=="note" || name=="notas" || name=="notes" ||
           name=="renderizar" || name=="render" || name=="limpar" || name=="clear";
}
Value FlPattern::executarMetodo(const std::string &name,const std::vector<Value> &args) {
    if (name=="renderizar" || name=="render") {
        ModuleUtils::quantidade(args,0,1,name);
        return Value::fromNative(render(args.empty()?120:numeric(args[0],20,400)));
    }
    if (name=="limpar" || name=="clear") {
        ModuleUtils::quantidade(args,0,0,name); notes.clear(); return Value::null();
    }
    const bool single=name=="nota" || name=="note";
    if (!single && name!="notas" && name!="notes") return NativeObject::executarMetodo(name,args);
    ModuleUtils::quantidade(args,single?3:2,single?3:2,name);
    auto wav=std::dynamic_pointer_cast<WavAudio>(args[0].nativo);
    if (!wav) throw std::runtime_error("MusicSampleError: esperado sample WAV PCM.");
    if (single) {
        const auto pos=static_cast<unsigned>(numeric(args[1],0,steps-1,true));
        auto note=std::make_shared<FlNote>(wav,pos,midiPitch(ModuleUtils::texto(args,2,name)));
        if (notes.size()>=8192) throw std::runtime_error("MusicLimitError: limite de 8192 notas.");
        notes.push_back(note); return Value::fromNative(note);
    }
    const auto sequence=ModuleUtils::texto(args,1,name);
    if (sequence.empty() || sequence.size()>65536) throw std::runtime_error("MusicSequenceError: sequencia vazia ou longa demais.");
    std::istringstream input(sequence);
    std::vector<std::shared_ptr<FlNote>> pending;
    unsigned pos=0;
    std::string word;
    while (input>>word) {
        std::vector<int> chord;
        unsigned repeats=1;
        if (word.front()=='[') {
            word.erase(0,1);
            for (;;) {
                const bool end=!word.empty() && word.back()==']';
                if (end) word.pop_back();
                chord.push_back(midiPitch(word));
                if (chord.size()>32) throw std::runtime_error("MusicLimitError: acorde excede 32 notas.");
                if (end) break;
                if (!(input>>word)) throw std::runtime_error("MusicSequenceError: acorde sem fechamento.");
            }
        } else {
            const auto star=word.find('*');
            if (star!=std::string::npos) {
                const auto count=word.substr(star+1);
                if (count.empty() || count.size()>4 || count.find_first_not_of("0123456789")!=std::string::npos)
                    throw std::runtime_error("MusicSequenceError: repeticao invalida.");
                repeats=static_cast<unsigned>(std::stoul(count)); word.resize(star);
            }
            if (word!="~") chord.push_back(midiPitch(word));
        }
        if (!repeats || repeats>steps-pos) throw std::runtime_error("MusicSequenceError: sequencia excede os passos do pattern.");
        if (pending.size()+notes.size()+repeats*chord.size()>8192) throw std::runtime_error("MusicLimitError: limite de notas.");
        for (unsigned i=0;i<repeats;++i,++pos)
            for (int key:chord) pending.push_back(std::make_shared<FlNote>(wav,pos,key));
    }
    if (!pos) throw std::runtime_error("MusicSequenceError: sequencia vazia.");
    notes.insert(notes.end(),pending.begin(),pending.end());
    return Value::fromNumber(pending.size());
}

std::shared_ptr<WavAudio> FlPattern::render(double bpm) const {
    if (!audioImported || !audioImported())
        throw std::runtime_error("JLS-AUDIO-001: motor indisponivel. Use import [#fl, #audio].");
    constexpr unsigned rate=44100;
    const double samplesPerStep=rate*60.0/(4*bpm);
    const auto total=static_cast<size_t>(std::llround(steps*samplesPerStep));
    if (total>8000000) throw std::runtime_error("MusicLimitError: render excede 8 milhoes de quadros.");
    std::vector<double> mix(total*2);
    std::uint64_t work=0;
    for (const auto &note:notes) {
        const auto &wav=*note->sample;
        const auto start=static_cast<size_t>(std::llround(note->step*samplesPerStep));
        const double advance=static_cast<double>(wav.sampleRate())/rate*std::exp2((note->pitch-note->root)/12.);
        const auto count=static_cast<size_t>(std::min<double>(total-start,std::ceil(wav.frames()/advance)));
        work+=count;
        if (work>64000000) throw std::runtime_error("MusicLimitError: render excede o limite de polifonia.");
        for (size_t i=0;i<count;++i) {
            const double position=i*advance;
            const auto a=std::min<std::uint64_t>(position,wav.frames()-1), b=std::min(a+1,wav.frames()-1);
            for (unsigned c=0;c<2;++c) {
                const unsigned channel=std::min(c,wav.channels()-1);
                double x=wav.sample(a,channel), y=wav.sample(b,channel);
                const auto gain=note->volume*(c==0?1-std::max(0.,note->pan):1+std::min(0.,note->pan));
                mix[(start+i)*2+c]+=(x+(y-x)*(position-a))*gain;
            }
        }
    }
    auto output=std::make_shared<WavAudio>(rate,2,total);
    for (size_t i=0;i<total;++i)
        for (unsigned c=0;c<2;++c) output->setSample(i,c,mix[i*2+c]);
    return output;
}
