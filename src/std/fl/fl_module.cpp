#include "std/fl/fl_module.hpp"
#include "std/fl/fl_pattern.hpp"
#include "std/common/module_utils.hpp"
#include "runtime/core/module.hpp"
#include <cmath>

namespace {
unsigned steps(const std::vector<Value> &args) {
    if (args.empty()) return 16;
    const auto &options=args.front();
    if (options.tipo!=ValueType::OBJECT) throw std::runtime_error("MusicConfigError: pattern exige um objeto.");
    unsigned count=16;
    for (const auto &[key,value]:options.objeto->itens()) {
        if (key!="passos" && key!="steps") throw std::runtime_error("MusicConfigError: opcao desconhecida: "+key);
        count=FlPattern::stepCount(value);
    }
    return count;
}
class FlProject final : public NativeObject {
    std::function<bool()> audioImported;
    double tempo=120;
    std::vector<std::shared_ptr<FlPattern>> patterns;
    std::shared_ptr<WavAudio> playing;
    std::shared_ptr<WavAudio> render() const {
        if (!audioImported || !audioImported()) throw std::runtime_error("JLS-AUDIO-001: use import [#fl, #audio].");
        if (patterns.empty()) throw std::runtime_error("MusicProjectError: adicione um pattern antes de renderizar.");
        std::vector<std::shared_ptr<WavAudio>> parts;
        std::size_t total=0;
        for (const auto &pattern:patterns) {
            auto part=pattern->render(tempo);
            total+=part->frames();
            if (total>8000000) throw std::runtime_error("MusicLimitError: projeto excede 8 milhoes de quadros.");
            parts.push_back(std::move(part));
        }
        if (parts.size()==1) return parts.front();
        auto output=std::make_shared<WavAudio>(44100,2,total);
        std::size_t offset=0;
        for (const auto &part:parts) {
            for (std::size_t i=0;i<part->frames();++i)
                for (unsigned c=0;c<2;++c) output->setSample(offset+i,c,part->sample(i,c));
            offset+=part->frames();
        }
        return output;
    }
public:
    explicit FlProject(std::function<bool()> available)
        : NativeObject("FlProject"), audioImported(std::move(available)) {}
    bool possuiMetodo(const std::string &name) const override {
        return name=="bpm" || name=="pattern" || name=="add" || name=="adicionar" ||
               name=="renderizar" || name=="render" || name=="tocar" || name=="play" || name=="parar" || name=="stop";
    }
    Value executarMetodo(const std::string &name,const std::vector<Value> &args) override {
        if (name=="bpm") {
            ModuleUtils::quantidade(args,0,1,name);
            if (!args.empty()) {
                const auto value=ModuleUtils::numero(args,0,name);
                if (!std::isfinite(value) || value<20 || value>400) throw std::runtime_error("MusicTempoError: BPM exige valor entre 20 e 400.");
                tempo=value;
            }
            return Value::fromNumber(tempo);
        }
        if (name=="pattern" || name=="add" || name=="adicionar") {
            ModuleUtils::quantidade(args,name=="pattern"?0:1,1,name);
            auto pattern=name=="pattern" ? std::make_shared<FlPattern>(steps(args),audioImported) :
                                          std::dynamic_pointer_cast<FlPattern>(args[0].nativo);
            if (!pattern || patterns.size()>=256) throw std::runtime_error("MusicProjectError: pattern invalido ou limite de 256 atingido.");
            patterns.push_back(pattern); return Value::fromNative(pattern);
        }
        ModuleUtils::quantidade(args,0,0,name);
        if (name=="renderizar" || name=="render") return Value::fromNative(render());
        if (name=="tocar" || name=="play") {
            auto audio=render();
            if (playing) playing->executarMetodo("stop",{});
            audio->executarMetodo("play",{}); playing=audio;
            return Value::null();
        }
        if (name=="parar" || name=="stop") {
            if (playing) { playing->executarMetodo("stop",{}); playing.reset(); }
            return Value::null();
        }
        return NativeObject::executarMetodo(name,args);
    }
};
}
Module *FlModule::criar(std::function<bool()> audioImported) {
    auto modulo=std::make_unique<Module>("fl");
    modulo->definirNativo("criar",[audioImported](const std::vector<Value> &args) {
        ModuleUtils::quantidade(args,0,0,"fl.criar");
        return Value::fromNative(std::make_shared<FlProject>(audioImported));
    });
    modulo->definirAliasNativo("create","criar");
    modulo->definirNativo("pattern",[audioImported](const std::vector<Value> &args) {
        ModuleUtils::quantidade(args,0,1,"fl.pattern");
        return Value::fromNative(std::make_shared<FlPattern>(steps(args),audioImported));
    });
    return modulo.release();
}
