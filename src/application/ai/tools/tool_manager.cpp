#include "application/ai/tools/tool_manager.hpp"
#include "application/ai/process_runner.hpp"
#include "std/json/json_parser.hpp"
#include "runtime/core/object.hpp"

#include <algorithm>
#include <fstream>
#include <iostream>
#include <sstream>

namespace fs = std::filesystem;

namespace
{
    std::string escaparJson(const std::string &input)
    {
        std::string out;
        for (char c : input)
        {
            switch (c)
            {
            case '"':
                out += "\\\"";
                break;
            case '\\':
                out += "\\\\";
                break;
            case '\b':
                out += "\\b";
                break;
            case '\f':
                out += "\\f";
                break;
            case '\n':
                out += "\\n";
                break;
            case '\r':
                out += "\\r";
                break;
            case '\t':
                out += "\\t";
                break;
            default:
                if (static_cast<unsigned char>(c) < 0x20)
                {
                    char buf[8];
                    snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned char>(c));
                    out += buf;
                }
                else
                {
                    out += c;
                }
                break;
            }
        }
        return out;
    }

    std::string minusculas(std::string str)
    {
        std::transform(str.begin(), str.end(), str.begin(), [](unsigned char c)
                       { return std::tolower(c); });
        return str;
    }
}

ToolManager &ToolManager::instance()
{
    static ToolManager inst;
    return inst;
}

ToolManager::ToolManager()
{
    workspaceRoot = fs::current_path();
}

void ToolManager::setWorkspaceRoot(const fs::path &root)
{
    std::error_code ec;
    workspaceRoot = fs::weakly_canonical(root, ec);
    if (ec || workspaceRoot.empty())
        workspaceRoot = fs::current_path();
}

fs::path ToolManager::getWorkspaceRoot() const
{
    return workspaceRoot;
}

bool ToolManager::isPathAllowed(const fs::path &targetPath, std::string *outError) const
{
    fs::path absPath = targetPath.is_relative() ? (workspaceRoot / targetPath) : targetPath;

    std::error_code ec1, ec2;
    fs::path wsCanon = fs::weakly_canonical(workspaceRoot, ec1);
    fs::path tgtCanon = fs::weakly_canonical(absPath, ec2);

    std::string wsStr = wsCanon.string();
    std::string tgtStr = tgtCanon.string();

    std::replace(wsStr.begin(), wsStr.end(), '\\', '/');
    std::replace(tgtStr.begin(), tgtStr.end(), '\\', '/');

#ifdef _WIN32
    wsStr = minusculas(wsStr);
    tgtStr = minusculas(tgtStr);
#endif

    if (!wsStr.empty() && wsStr.back() != '/')
        wsStr += '/';
    std::string tgtWithSlash = tgtStr + (tgtStr.back() == '/' ? "" : "/");

    if (tgtStr == wsStr || tgtStr + "/" == wsStr || tgtWithSlash.rfind(wsStr, 0) == 0)
    {
        return true;
    }

    if (outError)
        *outError = "Acesso negado: caminho fora do workspace.";
    return false;
}

fs::path ToolManager::resolveInWorkspace(const std::string &pathStr) const
{
    fs::path p(pathStr);
    return p.is_relative() ? (workspaceRoot / p) : p;
}

ToolResult ToolManager::toolCriarPasta(const ToolRequest &req)
{
    ToolResult res;
    res.id = req.id;
    res.tool = req.tool;

    auto it = req.arguments.find("path");
    if (it == req.arguments.end() || it->second.empty())
    {
        res.success = false;
        res.error = "Parametro 'path' obrigatorio para criar_pasta.";
        res.resultJson = "{\"success\": false, \"error\": \"" + res.error + "\"}";
        return res;
    }

    std::string pathStr = it->second;
    fs::path absPath = resolveInWorkspace(pathStr);

    std::string errStr;
    if (!isPathAllowed(absPath, &errStr))
    {
        res.success = false;
        res.error = errStr;
        res.resultJson = "{\"success\": false, \"error\": \"" + errStr + "\"}";
        return res;
    }

    std::error_code ec;
    fs::create_directories(absPath, ec);
    if (ec)
    {
        res.success = false;
        res.error = "Erro ao criar pasta: " + ec.message();
        res.resultJson = "{\"success\": false, \"error\": \"" + res.error + "\"}";
        return res;
    }

    res.success = true;
    res.resultJson = "{\"success\": true, \"path\": \"" + escaparJson(pathStr) + "\"}";
    return res;
}

ToolResult ToolManager::toolCriarArquivo(const ToolRequest &req)
{
    ToolResult res;
    res.id = req.id;
    res.tool = req.tool;

    auto itPath = req.arguments.find("path");
    if (itPath == req.arguments.end() || itPath->second.empty())
    {
        res.success = false;
        res.error = "Parametro 'path' obrigatorio para criar_arquivo.";
        res.resultJson = "{\"success\": false, \"error\": \"" + res.error + "\"}";
        return res;
    }

    std::string pathStr = itPath->second;
    auto itContent = req.arguments.find("content");
    std::string content = (itContent != req.arguments.end()) ? itContent->second : "";

    fs::path absPath = resolveInWorkspace(pathStr);

    std::string errStr;
    if (!isPathAllowed(absPath, &errStr))
    {
        res.success = false;
        res.error = errStr;
        res.resultJson = "{\"success\": false, \"error\": \"" + errStr + "\"}";
        return res;
    }

    std::error_code ec;
    if (absPath.has_parent_path())
    {
        fs::create_directories(absPath.parent_path(), ec);
    }

    std::ofstream out(absPath, std::ios::binary);
    if (!out)
    {
        res.success = false;
        res.error = "Nao foi possivel criar o arquivo: " + pathStr;
        res.resultJson = "{\"success\": false, \"error\": \"" + res.error + "\"}";
        return res;
    }

    out << content;
    out.close();

    res.success = true;
    res.resultJson = "{\"success\": true, \"path\": \"" + escaparJson(pathStr) + "\", \"bytes\": " + std::to_string(content.size()) + "}";
    return res;
}

ToolResult ToolManager::toolLerArquivo(const ToolRequest &req)
{
    ToolResult res;
    res.id = req.id;
    res.tool = req.tool;

    auto itPath = req.arguments.find("path");
    if (itPath == req.arguments.end() || itPath->second.empty())
    {
        res.success = false;
        res.error = "Parametro 'path' obrigatorio para ler_arquivo.";
        res.resultJson = "{\"success\": false, \"error\": \"" + res.error + "\"}";
        return res;
    }

    std::string pathStr = itPath->second;
    fs::path absPath = resolveInWorkspace(pathStr);

    std::string errStr;
    if (!isPathAllowed(absPath, &errStr))
    {
        res.success = false;
        res.error = errStr;
        res.resultJson = "{\"success\": false, \"error\": \"" + errStr + "\"}";
        return res;
    }

    if (!fs::is_regular_file(absPath))
    {
        res.success = false;
        res.error = "Arquivo nao encontrado: " + pathStr;
        res.resultJson = "{\"success\": false, \"error\": \"" + res.error + "\"}";
        return res;
    }

    std::ifstream in(absPath, std::ios::binary);
    if (!in)
    {
        res.success = false;
        res.error = "Nao foi possivel abrir o arquivo para leitura: " + pathStr;
        res.resultJson = "{\"success\": false, \"error\": \"" + res.error + "\"}";
        return res;
    }

    std::stringstream ss;
    ss << in.rdbuf();
    std::string content = ss.str();

    res.success = true;
    res.resultJson = "{\"success\": true, \"path\": \"" + escaparJson(pathStr) + "\", \"content\": \"" + escaparJson(content) + "\"}";
    return res;
}

ToolResult ToolManager::toolListarDiretorio(const ToolRequest &req)
{
    ToolResult res;
    res.id = req.id;
    res.tool = req.tool;

    auto itPath = req.arguments.find("path");
    std::string pathStr = (itPath != req.arguments.end() && !itPath->second.empty()) ? itPath->second : ".";

    fs::path absPath = resolveInWorkspace(pathStr);

    std::string errStr;
    if (!isPathAllowed(absPath, &errStr))
    {
        res.success = false;
        res.error = errStr;
        res.resultJson = "{\"success\": false, \"error\": \"" + errStr + "\"}";
        return res;
    }

    if (!fs::is_directory(absPath))
    {
        res.success = false;
        res.error = "Diretorio nao encontrado: " + pathStr;
        res.resultJson = "{\"success\": false, \"error\": \"" + res.error + "\"}";
        return res;
    }

    std::stringstream jsonItems;
    jsonItems << "[";
    bool primeiro = true;

    std::error_code ec;
    for (const auto &entry : fs::directory_iterator(absPath, ec))
    {
        if (!primeiro)
            jsonItems << ", ";
        primeiro = false;

        std::string name = entry.path().filename().string();
        bool isDir = entry.is_directory();
        uintmax_t size = isDir ? 0 : entry.file_size(ec);

        jsonItems << "{\"name\": \"" << escaparJson(name)
                  << "\", \"is_directory\": " << (isDir ? "true" : "false")
                  << ", \"size\": " << size << "}";
    }
    jsonItems << "]";

    res.success = true;
    res.resultJson = "{\"success\": true, \"path\": \"" + escaparJson(pathStr) + "\", \"items\": " + jsonItems.str() + "}";
    return res;
}

ToolResult ToolManager::toolEditarArquivo(const ToolRequest &req)
{
    ToolResult res;
    res.id = req.id;
    res.tool = req.tool;

    auto itPath = req.arguments.find("path");
    if (itPath == req.arguments.end() || itPath->second.empty())
    {
        res.success = false;
        res.error = "Parametro 'path' obrigatorio para editar_arquivo.";
        res.resultJson = "{\"success\": false, \"error\": \"" + res.error + "\"}";
        return res;
    }

    std::string pathStr = itPath->second;
    auto itContent = req.arguments.find("content");
    std::string newContent = (itContent != req.arguments.end()) ? itContent->second : "";

    fs::path absPath = resolveInWorkspace(pathStr);

    std::string errStr;
    if (!isPathAllowed(absPath, &errStr))
    {
        res.success = false;
        res.error = errStr;
        res.resultJson = "{\"success\": false, \"error\": \"" + errStr + "\"}";
        return res;
    }

    std::ofstream out(absPath, std::ios::binary | std::ios::trunc);
    if (!out)
    {
        res.success = false;
        res.error = "Nao foi possivel abrir o arquivo para edicao: " + pathStr;
        res.resultJson = "{\"success\": false, \"error\": \"" + res.error + "\"}";
        return res;
    }

    out << newContent;
    out.close();

    res.success = true;
    res.resultJson = "{\"success\": true, \"path\": \"" + escaparJson(pathStr) + "\", \"modified\": true}";
    return res;
}

ToolResult ToolManager::toolExecutarComando(const ToolRequest &req)
{
    ToolResult res;
    res.id = req.id;
    res.tool = req.tool;

    auto itCmd = req.arguments.find("command");
    if (itCmd == req.arguments.end() || itCmd->second.empty())
    {
        res.success = false;
        res.error = "Parametro 'command' obrigatorio para executar_comando.";
        res.resultJson = "{\"success\": false, \"error\": \"" + res.error + "\"}";
        return res;
    }

    std::string command = itCmd->second;
    std::string cmdLower = minusculas(command);

    // Verificacao de seguranca contra comandos destrutivos / perigosos
    std::vector<std::string> bloqueados = {
        "format", "rmdir /s", "rm -rf /", "del /f /s /q c:", "diskpart",
        "mkfs", "dd if=", ":(){ :|:& };:", "drop database"};

    for (const auto &b : bloqueados)
    {
        if (cmdLower.find(b) != std::string::npos)
        {
            res.success = false;
            res.error = "Acesso negado: comando perigoso ou nao permitido.";
            res.resultJson = "{\"success\": false, \"error\": \"" + res.error + "\"}";
            return res;
        }
    }

    auto itCwd = req.arguments.find("working_directory");
    std::string cwdStr = (itCwd != req.arguments.end() && !itCwd->second.empty()) ? itCwd->second : ".";

    fs::path absCwd = resolveInWorkspace(cwdStr);
    std::string errStr;
    if (!isPathAllowed(absCwd, &errStr))
    {
        res.success = false;
        res.error = errStr;
        res.resultJson = "{\"success\": false, \"error\": \"" + errStr + "\"}";
        return res;
    }

    ProcessResult pRes = ProcessRunner::executar(command, absCwd.string());

    res.success = (pRes.exitCode == 0);
    if (!pRes.erro.empty())
        res.error = pRes.erro;

    res.resultJson = "{\"success\": " + std::string(res.success ? "true" : "false") +
                     ", \"exit_code\": " + std::to_string(pRes.exitCode) +
                     ", \"stdout\": \"" + escaparJson(pRes.stdoutStr) + "\"" +
                     ", \"stderr\": \"" + escaparJson(pRes.stderrStr) + "\"}";
    return res;
}

ToolResult ToolManager::executeTool(const ToolRequest &req)
{
    if (req.tool == "criar_pasta")
        return toolCriarPasta(req);
    if (req.tool == "criar_arquivo")
        return toolCriarArquivo(req);
    if (req.tool == "ler_arquivo")
        return toolLerArquivo(req);
    if (req.tool == "listar_diretorio")
        return toolListarDiretorio(req);
    if (req.tool == "editar_arquivo")
        return toolEditarArquivo(req);
    if (req.tool == "executar_comando")
        return toolExecutarComando(req);

    ToolResult res;
    res.id = req.id;
    res.tool = req.tool;
    res.success = false;
    res.error = "Ferramenta nao encontrada: " + req.tool;
    res.resultJson = "{\"success\": false, \"error\": \"" + res.error + "\"}";
    return res;
}

ToolResult ToolManager::executeToolJson(const std::string &toolCallJson)
{
    ToolRequest req;
    req.id = "1";

    try
    {
        Value jsonVal = jsonParsear(toolCallJson);
        if (jsonVal.tipo == ValueType::OBJECT && jsonVal.objeto)
        {
            if (jsonVal.objeto->existe("id"))
                req.id = jsonVal.objeto->obter("id").toString();
            if (jsonVal.objeto->existe("tool"))
                req.tool = jsonVal.objeto->obter("tool").toString();

            if (jsonVal.objeto->existe("arguments"))
            {
                Value argsVal = jsonVal.objeto->obter("arguments");
                if (argsVal.tipo == ValueType::OBJECT && argsVal.objeto)
                {
                    for (const auto &kv : argsVal.objeto->itens())
                    {
                        req.arguments[kv.first] = kv.second.toString();
                    }
                }
            }
        }
    }
    catch (const std::exception &e)
    {
        ToolResult res;
        res.success = false;
        res.error = std::string("JSON invalido para chamada de ferramenta: ") + e.what();
        res.resultJson = "{\"success\": false, \"error\": \"" + res.error + "\"}";
        return res;
    }

    return executeTool(req);
}
