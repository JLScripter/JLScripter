#pragma once

#include "../errors/jerror.hpp"
#include "../interpreter/interpreter.hpp"
#include "../runtime/value.hpp"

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
    JLErrorDiagnostic diagnostic{JLErrorCode::INTERNAL, "", "", "", "", 0, 0};
};

class ExecutionEngine
{
public:
    ExecutionResult executeFile(const std::filesystem::path& path, const ExecutionOptions& options = {});
    ExecutionResult executeSource(const std::string& source, const std::string& sourceName,
                                  const ExecutionOptions& options = {});

private:
    Interpreter interpreter;
};
