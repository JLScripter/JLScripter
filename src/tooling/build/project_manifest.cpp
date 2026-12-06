#include "tooling/build/project_manifest.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <stdexcept>

namespace fs = std::filesystem;
namespace
{
    std::string trim(std::string value)
    {
        if (value.size() >= 3 && static_cast<unsigned char>(value[0]) == 0xEF &&
            static_cast<unsigned char>(value[1]) == 0xBB && static_cast<unsigned char>(value[2]) == 0xBF)
            value.erase(0, 3);
        const auto useful = [](unsigned char ch)
        { return !std::isspace(ch); };
        value.erase(value.begin(), std::find_if(value.begin(), value.end(), useful));
        value.erase(std::find_if(value.rbegin(), value.rend(), useful).base(), value.end());
        if (value.size() >= 2 && ((value.front() == '"' && value.back() == '"') ||
                                  (value.front() == '\'' && value.back() == '\'')))
            value = value.substr(1, value.size() - 2);
        return value;
    }

    int dimension(const std::string &value, const std::string &key)
    {
        try
        {
            size_t used = 0;
            const int parsed = std::stoi(value, &used);
            if (used != value.size() || parsed < 100 || parsed > 10000)
                throw std::invalid_argument("range");
            return parsed;
        }
        catch (...)
        {
            throw std::runtime_error("ProjectConfigError: '" + key + "' exige inteiro entre 100 e 10000.");
        }
    }
}

JlsProjectManifest ProjectManifest::load(const fs::path &file)
{
    std::ifstream input(file);
    if (!input)
        throw std::runtime_error("ProjectConfigError: não foi possível abrir " + file.u8string() + ".");
    JlsProjectManifest result;
    result.root = fs::absolute(file).parent_path();
    std::string line;
    while (std::getline(input, line))
    {
        const auto comment = line.find('#');
        if (comment != std::string::npos)
            line.resize(comment);
        const auto equals = line.find('=');
        if (equals == std::string::npos)
            continue;
        const std::string key = trim(line.substr(0, equals));
        const std::string value = trim(line.substr(equals + 1));
        if (key == "name" || key == "nome")
            result.name = value;
        else if (key == "entry" || key == "entrada")
            result.entry = fs::u8path(value);
        else if (key == "version" || key == "versao")
            result.version = value;
        else if (key == "device" || key == "dispositivo")
            result.device = value;
        else if (key == "target" || key == "alvo")
            result.target = value;
        else if (key == "orientation" || key == "orientacao")
            result.orientation = value;
        else if (key == "icon" || key == "icone")
            result.icon = value;
        else if (key == "package" || key == "applicationId")
            result.packageId = value;
        else if (key == "width" || key == "largura")
            result.width = dimension(value, key);
        else if (key == "height" || key == "altura")
            result.height = dimension(value, key);
        else
            throw std::runtime_error("ProjectConfigError: campo desconhecido '" + key + "'.");
    }
    if (result.name.empty())
        result.name = result.root.filename().u8string();
    return result;
}

std::optional<JlsProjectManifest> ProjectManifest::find(const fs::path &start)
{
    std::error_code error;
    fs::path current = fs::absolute(start, error);
    if (error)
        return std::nullopt;
    if (fs::is_regular_file(current, error))
        current = current.parent_path();
    while (!current.empty())
    {
        const fs::path candidate = current / "jls.project";
        if (fs::is_regular_file(candidate, error))
            return load(candidate);
        if (current == current.root_path())
            break;
        current = current.parent_path();
    }
    return std::nullopt;
}

void ProjectManifest::save(const fs::path &file, const JlsProjectManifest &manifest)
{
    std::ofstream output(file, std::ios::trunc);
    if (!output)
        throw std::runtime_error("ProjectConfigError: não foi possível criar " + file.u8string() + ".");
    output << "name = \"" << manifest.name << "\"\nentry = \"" << manifest.entry.u8string()
           << "\"\nversion = \"" << manifest.version << "\"\ndevice = \"" << manifest.device
           << "\"\ntarget = \"" << manifest.target << "\"\norientation = \"" << manifest.orientation << "\"\n";
}

fs::path ProjectManifest::resolveEntry(const std::optional<JlsProjectManifest> &manifest,
                                       const std::string &explicitEntry)
{
    if (!explicitEntry.empty())
        return fs::absolute(fs::u8path(explicitEntry));
    if (!manifest)
        throw std::runtime_error("ProjectConfigError: informe app.jls ou execute dentro de um projeto com jls.project.");
    return manifest->root / manifest->entry;
}
