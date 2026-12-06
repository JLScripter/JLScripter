#include "application/cli/jls_cli.hpp"
#include "application/ai/jlai_engine.hpp"
#include "runtime/execution/execution_engine.hpp"
#include "diagnostics/jerror.hpp"
#include "jls_version.hpp"
#include <filesystem>
#include <iostream>

int JlsCli::ia(const std::vector<std::string>& arguments)
{
    if (arguments.size()==2 && arguments[1]=="capabilities") {
        std::cout << "{\"restrictedExecution\":1,\"version\":\"" JLS_VERSION "\"}\n";
        return 0;
    }
    if (arguments.size()==3 && arguments[1]=="exec-restricted") {
        ExecutionEngine engine(true);
        engine.setSessionLimits(65536,20000);
        const auto result=engine.executeFile(std::filesystem::u8path(arguments[2]));
        if(!result.success) JLError::renderizar(result.diagnostic,result.source);
        return result.exitCode;
    }
    std::vector<std::string> forwarded(arguments.begin()+1,arguments.end());
    if(!forwarded.empty()) {
        if(forwarded[0]=="--status" || forwarded[0]=="-s")forwarded[0]="status";
        if(forwarded[0]=="--help" || forwarded[0]=="-h")forwarded[0]="help";
    }
    return JlaiEngine::executarComando(forwarded);
}
