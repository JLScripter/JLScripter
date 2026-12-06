#pragma once

#include "diagnostics/jerror.hpp"
#include "runtime/interpreter/interpreter.hpp"
#include "runtime/core/value.hpp"

#include <filesystem>
#include <string>

struct ExecutionOptions
{
    bool waitForAsync = true;
    bool captureLastExpression = false;
    bool verbose = false;
};

struct ExecutionResult
{
    bool success = false;
    bool interrupted = false;
    int exitCode = 1;
    bool hasDisplayValue = false;
    Value value = Value::null();
    std::string source;
    std::string sourceName;
    std::string error;
    JLErrorDiagnostic diagnostic{};
};

class ExecutionEngine
{
public:
    explicit ExecutionEngine(bool restricted = false)
        : restrictedExecution(restricted), interpreter(std::make_unique<Interpreter>(restricted)) {}
    void resetSession();
    void setSessionLimits(std::size_t sourceBytes, std::size_t astNodes);
    std::vector<SessionBinding> sessionBindings() { return interpreter->sessionBindings(); }
    Value sessionValue(const std::string &name) { return interpreter->sessionValue(name); }
    std::vector<std::string> completionCandidates(const std::string &receiver = "") { return interpreter->candidatosCompletamento(receiver); }
    ExecutionResult executeFile(const std::filesystem::path &path, const ExecutionOptions &options = {});
    ExecutionResult executeFileInSession(const std::filesystem::path &path, const ExecutionOptions &options = {});
    ExecutionResult executeSource(const std::string &source, const std::string &sourceName,
                                  const ExecutionOptions &options = {});

private:
    ExecutionResult executeFileInContext(const std::filesystem::path &path, const ExecutionOptions &options);
    std::size_t sourceLimit = 0, nodeLimit = 0, adoptedSourceBytes = 0, adoptedNodes = 0;
    bool restrictedExecution = false;
    std::unique_ptr<Interpreter> interpreter;
};
