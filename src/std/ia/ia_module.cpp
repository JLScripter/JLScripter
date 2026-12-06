#include "std/common/productivity.hpp"
#include "std/ia/ia_module.hpp"
#include "std/ia/ia_session.hpp"
#include "std/common/module_utils.hpp"
#include "runtime/core/module.hpp"
#include "runtime/files/file_service.hpp"
#include "std/json/json_parser.hpp"
#include <sstream>
#include <random>
#include <algorithm>
#include <cmath>

Module *IaModule::criar() {
    auto modulo = std::make_unique<Module>("ia");
    modulo->definirNativo("gguf", [](const std::vector<Value> &args) {
        ModuleUtils::quantidade(args, 1, 1, "ia.gguf");
        return Value::fromNative(std::make_shared<IaModel>(IaModel::Backend::Gguf, ModuleUtils::texto(args, 0, "ia.gguf")));
    });
    modulo->definirNativo("ollama", [](const std::vector<Value> &args) {
        ModuleUtils::quantidade(args, 1, 1, "ia.ollama");
        return Value::fromNative(std::make_shared<IaModel>(IaModel::Backend::Ollama, ModuleUtils::texto(args, 0, "ia.ollama")));
    });
    modulo->definirNativo("api", [](const std::vector<Value> &args) {
        ModuleUtils::quantidade(args, 1, 1, "ia.api");
        return Value::fromNative(std::make_shared<IaModel>(IaModel::Backend::Api, ModuleUtils::texto(args, 0, "ia.api")));
    });
    modulo->definirNativo("criar", [](const std::vector<Value> &args) {
        ModuleUtils::quantidade(args, 1, 1, "ia.criar");
        return Value::fromNative(std::make_shared<IaSession>(args[0]));
    });
    modulo->definirAliasNativo("create", "criar");
    modulo->definirAliasNativo("sessao", "criar");
    modulo->definirAliasNativo("session", "criar");
    modulo->definirNativo("modelos", [](const std::vector<Value> &args) {
        ModuleUtils::quantidade(args, 1, 1, "ia.modelos");
        const auto model = std::dynamic_pointer_cast<IaModel>(args[0].nativo);
        if (!model) throw std::runtime_error("IaModelError: esperado um provedor de modelos.");
        return model->models();
    });
    modulo->definirAliasNativo("models", "modelos");
    // JSONL datasets: parse actual rows, reject malformed or non-object records.
    modulo->definirNativo("lerDataset", [](const std::vector<Value>& args) {
        ModuleUtils::quantidade(args,1,1,"ia.lerDataset");
        auto path=ModuleUtils::texto(args,0,"ia.lerDataset");
        auto content=jls::files::FileService::local().readText(path);
        if(content.size()>8*1024*1024)throw std::runtime_error("DatasetError: max 8 MiB");
        std::istringstream in(content);std::string line;std::size_t lineNumber=0;
        auto rows=std::make_shared<List>();
        while(std::getline(in,line)) {++lineNumber;if(line.find_first_not_of(" \t\r")==std::string::npos)continue;
            if(rows->valores.size()>=50000)throw std::runtime_error("DatasetError: max 50000 registros");
            try {auto row=jsonParsear(line);if(row.tipo!=ValueType::OBJECT)throw std::runtime_error("expected object");rows->adicionar(row);}
            catch(const std::exception& e){throw std::runtime_error("DatasetError: linha "+std::to_string(lineNumber)+": "+e.what());}
        }
        if(rows->valores.empty())throw std::runtime_error("DatasetError: vazio");
        return Value::fromOwnedLista(rows);
    });
    modulo->definirNativo("dividirDataset", [](const std::vector<Value>& args) {
        ModuleUtils::quantidade(args,2,3,"ia.dividirDataset");
        if(args[0].tipo!=ValueType::LISTA || !args[0].lista || args[0].lista->valores.size()<2 || args[0].lista->valores.size()>50000)throw std::runtime_error("DatasetError: lista de 2 a 50000 registros");
        auto ratio=ModuleUtils::numero(args,1,"ia.dividirDataset");
        if(!std::isfinite(ratio)||ratio<=0||ratio>=1)throw std::runtime_error("DatasetError: proporcao entre 0 e 1 (exclusivo)");
        double seed=args.size()==3?ModuleUtils::numero(args,2,"ia.dividirDataset"):42;
        if(!std::isfinite(seed)||seed<0||seed>4294967295.||std::floor(seed)!=seed)throw std::runtime_error("DatasetError: seed invalida");
        auto rows=args[0].lista->valores;std::mt19937 rng(static_cast<std::uint32_t>(seed));std::shuffle(rows.begin(),rows.end(),rng);
        auto count=std::clamp(static_cast<size_t>(rows.size()*ratio),size_t(1),rows.size()-1);
        auto train=std::make_shared<List>(),test=std::make_shared<List>();
        for(size_t i=0;i<rows.size();++i)(i<count?train:test)->adicionar(rows[i]);
        auto result=std::make_shared<Object>();result->definir("treino",Value::fromOwnedLista(train));result->definir("teste",Value::fromOwnedLista(test));return Value::fromOwnedObject(result);
    });
    modulo->definirAliasNativo("readDataset","lerDataset");
    modulo->definirAliasNativo("splitDataset","dividirDataset");
    jls::productivity::registerModule(*modulo, "ia");
    return modulo.release();
}
