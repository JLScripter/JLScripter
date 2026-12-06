#include "std/calc/calc_module.hpp"
#include "runtime/core/module.hpp"
#include "runtime/core/list.hpp"
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>

static void check(bool ok, const std::string &message) {
    if (!ok) throw std::runtime_error(message);
}
int main() {
    try {
        std::unique_ptr<Module> calc(CalcModule::criar());
        Module &root=*calc, &stats=*calc->obter("estatistica").modulo,
            &probability=*calc->obter("probabilidade").modulo,
            &units=*calc->obter("unidades").modulo, &finance=*calc->obter("financeiro").modulo,
            &linear=*calc->obter("algebraLinear").modulo,
            &optimization=*calc->obter("otimizar").modulo;
        unsigned functions=0;
        const auto validate=[&](Module &owner,const char *pt,const char *en,std::size_t minimum,std::size_t maximum,const char *parameters,const char *returns,const char *doc) {
            const auto *spec=owner.especificacao(pt);
            check(spec != nullptr,std::string("Missing Calc FunctionSpec: ")+pt);
            check(spec==owner.especificacao(en),"Calc aliases do not share a schema");
            check(spec->parameters.size()==maximum,"Incorrect Calc maximum arity");
            check(spec->documentation==doc,"Calc documentation was discarded");
            check(spec->returns.documentation==returns && !spec->returns.types.empty(),"Calc return contract was discarded");
            std::istringstream stream(parameters);std::string parameter;
            for(std::size_t i=0;i<maximum;++i) {
                std::getline(stream,parameter,',');
                check(spec->parameters[i].name==parameter,"Calc parameter names diverge from catalog");
                check(spec->parameters[i].required==(i<minimum),"Calc minimum arity is incorrect");
                check(spec->parameters[i].types.empty(),"Calc numeric overloads were restricted by generic metadata");
            }
            for(auto count=minimum;count<=maximum;++count) {
                auto bound=spec->bind(CallArguments{std::vector<Value>(count,Value::null()),{}});
                check(bound.size()==count,"Calc optional parameters changed the handler's arity");
            }
            ++functions;
        };
#define JLS_CALC(scope,id,pt,en,min,max,params,returns,doc) validate(scope,pt,en,min,max,params,returns,doc);
#include "std/calc/calc_functions.def"
#undef JLS_CALC
        auto data=std::make_shared<List>();data->valores={Value::fromNumber(1),Value::fromNumber(2)};
        check(calc->executarNativo("sum",std::vector<Value>{Value::fromOwnedLista(data)}).numero==3,"Legacy sum lost its aggregate behavior");
        check(calc->existeNativo("decimalAleatorio") && calc->existeNativo("randomDecimal"),"Legacy random decimal aliases were lost");
        std::cout << "CALC_METADATA_OK " << functions << '\n';
    } catch(const std::exception &e) {std::cerr<<e.what()<<'\n';return 1;}
}
