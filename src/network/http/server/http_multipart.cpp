#include "network/http/server/http_multipart.hpp"
#include "network/http/server/http_protocol.hpp"
#include "network/http/server/uploaded_file.hpp"

#include <stdexcept>

namespace
{
    std::string parameter(const std::string &value, const std::string &name)
    {
        std::size_t position = 0;
        while (position < value.size())
        {
            const std::size_t separator = value.find(';', position);
            std::string item = httpTrim(value.substr(position, separator == std::string::npos ? std::string::npos : separator - position));
            const std::size_t equal = item.find('=');
            if (equal != std::string::npos && httpLower(httpTrim(item.substr(0, equal))) == name)
            {
                std::string result = httpTrim(item.substr(equal + 1));
                if (result.size() >= 2 && result.front() == '"' && result.back() == '"')
                    result = result.substr(1, result.size() - 2);
                return result;
            }
            if (separator == std::string::npos)
                break;
            position = separator + 1;
        }
        return "";
    }
}

MultipartData parseMultipart(const std::string &body, const std::string &contentType,
                             std::size_t maxFields, std::size_t maxFiles, std::size_t maxFieldSize)
{
    const std::string boundaryValue = parameter(contentType, "boundary");
    if (boundaryValue.empty() || boundaryValue.size() > 200 || boundaryValue.find_first_of("\r\n") != std::string::npos)
        throw std::runtime_error("HTTP:400:boundary multipart ausente ou invalido");
    const std::string marker = "--" + boundaryValue;
    MultipartData result;
    std::size_t position = 0;
    std::size_t fields = 0;
    std::size_t files = 0;

    if (body.compare(0, marker.size(), marker) != 0)
        throw std::runtime_error("HTTP:400:corpo multipart nao inicia com boundary");
    position = marker.size();
    for (;;)
    {
        if (body.compare(position, 2, "--") == 0)
            break;
        if (body.compare(position, 2, "\r\n") != 0)
            throw std::runtime_error("HTTP:400:boundary multipart malformado");
        position += 2;
        const std::size_t headerEnd = body.find("\r\n\r\n", position);
        if (headerEnd == std::string::npos || headerEnd - position > 16 * 1024)
            throw std::runtime_error("HTTP:400:cabecalhos multipart invalidos");
        std::unordered_map<std::string, std::string> headers;
        std::size_t linePosition = position;
        while (linePosition < headerEnd)
        {
            const std::size_t lineEnd = body.find("\r\n", linePosition);
            const std::size_t actualEnd = lineEnd == std::string::npos || lineEnd > headerEnd ? headerEnd : lineEnd;
            const std::string line = body.substr(linePosition, actualEnd - linePosition);
            const std::size_t colon = line.find(':');
            if (colon == std::string::npos)
                throw std::runtime_error("HTTP:400:cabecalho multipart invalido");
            headers[httpLower(httpTrim(line.substr(0, colon)))] = httpTrim(line.substr(colon + 1));
            linePosition = actualEnd + 2;
        }
        const auto dispositionIt = headers.find("content-disposition");
        if (dispositionIt == headers.end() || httpLower(dispositionIt->second).find("form-data") == std::string::npos)
            throw std::runtime_error("HTTP:400:Content-Disposition multipart ausente");
        const std::string fieldName = parameter(dispositionIt->second, "name");
        const std::string filename = parameter(dispositionIt->second, "filename");
        if (fieldName.empty())
            throw std::runtime_error("HTTP:400:campo multipart sem nome");
        const std::size_t dataStart = headerEnd + 4;
        const std::size_t next = body.find("\r\n" + marker, dataStart);
        if (next == std::string::npos)
            throw std::runtime_error("HTTP:400:multipart sem boundary final");
        const std::string data = body.substr(dataStart, next - dataStart);
        if (filename.empty())
        {
            if (++fields > maxFields)
                throw std::runtime_error("HTTP:413:multipart excede o limite de campos");
            if (data.size() > maxFieldSize)
                throw std::runtime_error("HTTP:413:campo multipart excede o limite");
            result.fields[fieldName] = data;
        }
        else
        {
            if (++files > maxFiles)
                throw std::runtime_error("HTTP:413:multipart excede o limite de arquivos");
            const std::string type = headers.count("content-type") ? headers["content-type"] : "application/octet-stream";
            result.files[fieldName].push_back(std::make_shared<UploadedFile>(fieldName, filename, type, data));
        }
        position = next + 2 + marker.size();
    }
    return result;
}
