#pragma once

#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <vector>

struct ToolRequest
{
    std::string id;
    std::string tool;
    std::map<std::string, std::string> arguments;
};

struct ToolResult
{
    std::string id;
    std::string tool;
    bool success = false;
    std::string resultJson;
    std::string error;
};

class ToolManager
{
public:
    static ToolManager &instance();

    void setWorkspaceRoot(const std::filesystem::path &root);
    std::filesystem::path getWorkspaceRoot() const;

    bool isPathAllowed(const std::filesystem::path &targetPath, std::string *outError = nullptr) const;
    std::filesystem::path resolveInWorkspace(const std::string &pathStr) const;

    ToolResult executeTool(const ToolRequest &request);
    ToolResult executeToolJson(const std::string &toolCallJson);

private:
    ToolManager();
    std::filesystem::path workspaceRoot;

    ToolResult toolCriarPasta(const ToolRequest &req);
    ToolResult toolCriarArquivo(const ToolRequest &req);
    ToolResult toolLerArquivo(const ToolRequest &req);
    ToolResult toolListarDiretorio(const ToolRequest &req);
    ToolResult toolEditarArquivo(const ToolRequest &req);
    ToolResult toolExecutarComando(const ToolRequest &req);
};
