#include "std/whatsapp/whatsapp_media.hpp"

#include "network/http/server/api_functions.hpp"
#include "runtime/core/byte_buffer.hpp"
#include "runtime/core/object.hpp"
#include "std/file/file_module.hpp"
#include "std/json/json_parser.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <filesystem>
#include <stdexcept>
#include <utility>
#include <vector>

namespace {
    struct MediaType {
        const char * mime;
        const char * type;
        std::size_t limit;
    };

    // This is the Cloud API accepted MIME contract, not a codec/conversion table.
    constexpr std::size_t megabyte = 1024 * 1024;
    constexpr MediaType types[] = {
        {
            "audio/aac",
            "audio",
            16 * megabyte
        },
        {
            "audio/mp4",
            "audio",
            16 * megabyte
        },
        {
            "audio/mpeg",
            "audio",
            16 * megabyte
        },
        {
            "audio/amr",
            "audio",
            16 * megabyte
        },
        {
            "audio/ogg",
            "audio",
            16 * megabyte
        },
        {
            "video/mp4",
            "video",
            16 * megabyte
        },
        {
            "video/3gpp",
            "video",
            16 * megabyte
        },
        {
            "image/jpeg",
            "image",
            5 * megabyte
        },
        {
            "image/png",
            "image",
            5 * megabyte
        },
        {
            "text/plain",
            "document",
            100 * megabyte
        },
        {
            "application/pdf",
            "document",
            100 * megabyte
        },
        {
            "application/msword",
            "document",
            100 * megabyte
        },
        {
            "application/vnd.ms-excel",
            "document",
            100 * megabyte
        },
        {
            "application/vnd.ms-powerpoint",
            "document",
            100 * megabyte
        },
        {
            "application/vnd.openxmlformats-officedocument.wordprocessingml.document",
            "document",
            100 * megabyte
        },
        {
            "application/vnd.openxmlformats-officedocument.spreadsheetml.sheet",
            "document",
            100 * megabyte
        },
        {
            "application/vnd.openxmlformats-officedocument.presentationml.presentation",
            "document",
            100 * megabyte
        }
    };

    struct Upload {
        Value data;
        std::string filename;
        std::string mime;
        std::string type;
    };

    [[noreturn]] void fail(const std::string & message) {
        throw std::runtime_error("WhatsAppMediaError: " + message);
    }

    std::string lower(std::string value) {
        std::transform(value.begin(), value.end(), value.begin(),
            [](unsigned char ch) {
                return static_cast < char >(std::tolower(ch));
            });
        return value;
    }

    std::string stringField(const Value & object, const std::vector < std::string > & names) {
        for (const auto & name: names) {
            if (!object.objeto->existe(name))
            continue;
            const auto value = object.objeto->obter(name);
            if (value.tipo != ValueType::STRING)
            fail("'" + name + "' deve ser texto.");
            return value.texto;
        }
        return "";
    }

    std::string inferredMime(const std::string & filename, const std::string & expectedType) {
        const auto extension = lower(std::filesystem::path(filename).extension().string());
        if (extension == ".wav" || extension == ".wave")
        fail("WAV PCM nao e um formato de audio aceito pela Cloud API. Exporte AAC, MP3, AMR ou OGG Opus com um encoder real; trocar a extensao nao converte o audio.");
        if (extension == ".mp3")
        return "audio/mpeg";
        if (extension == ".aac")
        return "audio/aac";
        if (extension == ".m4a")
        return "audio/mp4";
        if (extension == ".amr")
        return "audio/amr";
        if (extension == ".ogg" || extension == ".opus")
        return "audio/ogg";
        if (extension == ".mp4")
        return expectedType == "audio"?"audio/mp4": "video/mp4";
        if (extension == ".3gp")
        return "video/3gpp";
        if (extension == ".jpg" || extension == ".jpeg")
        return "image/jpeg";
        if (extension == ".png")
        return "image/png";
        if (extension == ".txt")
        return "text/plain";
        if (extension == ".pdf")
        return "application/pdf";
        if (extension == ".doc")
        return "application/msword";
        if (extension == ".xls")
        return "application/vnd.ms-excel";
        if (extension == ".ppt")
        return "application/vnd.ms-powerpoint";
        if (extension == ".docx")
        return "application/vnd.openxmlformats-officedocument.wordprocessingml.document";
        if (extension == ".xlsx")
        return "application/vnd.openxmlformats-officedocument.spreadsheetml.sheet";
        if (extension == ".pptx")
        return "application/vnd.openxmlformats-officedocument.presentationml.presentation";
        fail("Nao foi possivel determinar o MIME de '" + filename + "'. Informe mimeType/tipoMime de um formato aceito.");
    }

    const MediaType & mediaType(const std::string & mime) {
        for (const auto & type: types)
        if (mime == type.mime)
        return type;
        fail("MIME '" + mime + "' nao e aceito pela Cloud API implementada. WAV PCM nao e convertido implicitamente.");
    }

    void validateFilename(const std::string & filename) {
        if (filename.empty())
        fail("Bytes exigem filename/nomeArquivo para o upload.");
        for (const unsigned char ch: filename)
        if (ch < 0x20 || ch == 0x7f || ch == '"' || ch == '\\' || ch == '/')
        fail("filename/nomeArquivo deve conter somente o nome do arquivo, sem caminho, aspas ou caracteres de controle.");
    }

    Upload prepareUpload(const Value & source, std::string filename, std::string mime,
        const std::string & expectedType = "") {
        Upload upload;
        if (source.tipo != ValueType::STRING && source.tipo != ValueType::BYTES)
        fail("Upload exige caminho local ou bytes de file.readBytes/lerBytes.");
        if (source.tipo == ValueType::STRING) {
            if (source.texto.empty())
            fail("O caminho local nao pode ser vazio.");
            if (filename.empty())
            filename = std::filesystem::path(source.texto).filename().string();
        }
        validateFilename(filename);
        mime = mime.empty()?inferredMime(filename, expectedType): lower(std::move(mime));
        const auto & type = mediaType(mime);
        if (!expectedType.empty() && expectedType != type.type)
        fail("MIME '" + mime + "' nao corresponde a uma mensagem do tipo '" + expectedType + "'.");

        // Use #file's actual binary implementation and shared ByteBuffer ownership.
        upload.data = source.tipo == ValueType::BYTES?source: FileModule::readBytes(source.texto,
            type.limit);
        if (!upload.data.bytes)
        fail("Buffer de upload invalido.");
        const auto & data = upload.data.bytes->data();
        if (data.empty())
        fail("O arquivo de midia nao pode estar vazio.");
        if (data.size() > type.limit)
        fail("Arquivo excede o limite da Cloud API para " + std::string(type.type) + ".");
        const std::string prefix(data.begin(), data.begin() + std::min < std::size_t >(data.size(),
            8192));
        if (prefix.size() >= 12 && prefix.compare(0, 4, "RIFF") == 0 && prefix.compare(8, 4,
            "WAVE") == 0)
        fail("Os bytes sao WAV PCM, mesmo com outro nome/MIME. E necessario converter com um encoder real antes de enviar como audio.");
        if (mime == "audio/ogg" && prefix.find("OpusHead") == std::string::npos)
        fail("Cloud API aceita OGG somente com codec Opus; o buffer nao contem o cabecalho OpusHead.");
        upload.filename = std::move(filename);
        upload.mime = std::move(mime);
        upload.type = type.type;
        return upload;
    }

    Value uploadMedia(const WhatsAppMedia::Transport & transport, const Upload & upload) {
        static std::atomic < unsigned long long > sequence {
            0
        };
        const auto & data = upload.data.bytes->data();
        std::string boundary;
        do {
            boundary = "JLScriptCloudMedia-" + std::to_string(++sequence);
        } while (std::search(data.begin(), data.end(), boundary.begin(),
            boundary.end()) != data.end());

        const std::string prefix = "--" + boundary + "\r\nContent-Disposition: form-data; name=\"messaging_product\"\r\n\r\nwhatsapp\r\n--" +
        boundary + "\r\nContent-Disposition: form-data; name=\"type\"\r\n\r\n" + upload.mime + "\r\n--" +
        boundary + "\r\nContent-Disposition: form-data; name=\"file\"; filename=\"" + upload.filename +
        "\"\r\nContent-Type: " + upload.mime + "\r\n\r\n";
        const std::string suffix = "\r\n--" + boundary + "--\r\n";
        std::vector < std::uint8_t > body;
        body.reserve(prefix.size() + data.size() + suffix.size());
        body.insert(body.end(), prefix.begin(), prefix.end());
        body.insert(body.end(), data.begin(), data.end());
        body.insert(body.end(), suffix.begin(), suffix.end());
        const auto response = WhatsAppMedia::request(transport, "media",
            Value::fromBytes(std::move(body)),
            "multipart/form-data; boundary=" + boundary);
        if (!response.objeto ||!response.objeto->obter("ok").verdadeiro()) {
            const int status = response.objeto?static_cast < int >(response.objeto->obter("status").numero): 0;
            fail("Upload nao foi aceito (HTTP " + std::to_string(status) + "). Confira token, Phone Number ID, MIME e limites do arquivo; nenhuma mensagem foi enviada.");
        }
        Value parsed;
        try {
            parsed = jsonParsear(response.objeto->obter("corpo").texto);
        }
        catch (const std::exception &) {
            fail("Upload retornou JSON invalido; nenhuma mensagem foi enviada.");
        }
        if (parsed.tipo != ValueType::OBJECT ||!parsed.objeto ||!parsed.objeto->existe("id") ||
            parsed.objeto->obter("id").tipo != ValueType::STRING || parsed.objeto->obter("id").texto.empty())
        fail("Upload nao retornou um id de midia valido; nenhuma mensagem foi enviada.");
        parsed.objeto->definir("mimeType", Value::fromString(upload.mime));
        parsed.objeto->definir("tipoMime", Value::fromString(upload.mime));
        parsed.objeto->definir("filename", Value::fromString(upload.filename));
        parsed.objeto->definir("nomeArquivo", Value::fromString(upload.filename));
        parsed.objeto->definir("size", Value::fromNumber(static_cast < double >(data.size())));
        parsed.objeto->definir("tamanho", Value::fromNumber(static_cast < double >(data.size())));
        return parsed;
    }

    Value mediaReference(const WhatsAppMedia::Transport & transport, const std::string & type,
        const Value & source, const std::string & filename) {
        auto * reference = new Object();
        if (source.tipo == ValueType::STRING &&
            (source.texto.rfind("https://", 0) == 0 || source.texto.rfind("http://", 0) == 0)) {
            reference->definir("link", source);
            return Value::fromObject(reference);
        }
        Value data = source;
        std::string name = filename;
        std::string mime;
        if (source.tipo == ValueType::OBJECT && source.objeto) {
            const std::string id = stringField(source, {
                "id"
                });
            const std::string link = stringField(source, {
                "link",
                "url"
                });
            const std::string path = stringField(source, {
                "path",
                "caminho"
                });
            const bool hasData = source.objeto->existe("data") || source.objeto->existe("dados");
            const int choices =(!id.empty()?1: 0) +(!link.empty()?1: 0) +(!path.empty()?1: 0) +(hasData?1: 0);
            if (choices != 1)
            fail("Midia exige exatamente um de id, link, path/caminho ou data/dados.");
            if (!id.empty())
            reference->definir("id", Value::fromString(id));
            if (!link.empty()) {
                if (link.rfind("https://", 0) != 0 && link.rfind("http://", 0) != 0)
                fail("link/url deve ser uma URL HTTP ou HTTPS publica.");
                reference->definir("link", Value::fromString(link));
            }
            if (!id.empty() ||!link.empty())
            return Value::fromObject(reference);
            data = hasData?source.objeto->obter(source.objeto->existe("data")?"data": "dados"): Value::fromString(path);
            if (name.empty())
            name = stringField(source, {
                "filename",
                "nomeArquivo"
                });
            mime = stringField(source, {
                "mimeType",
                "tipoMime"
                });
        }
        const auto uploaded = uploadMedia(transport, prepareUpload(data, name, mime, type));
        reference->definir("id", uploaded.objeto->obter("id"));
        return Value::fromObject(reference);
    }

    FunctionSpec mediaMessageSpec(const std::string & name, const std::string & alias, bool extra,
        const std::string & extraName, const std::string & extraAlias) {
        FunctionSpec spec;
        spec.name = name;
        spec.aliases = {
            alias
        };
        spec.parameters = {
            ParameterSpec("recipient", {
                ValueType::STRING
                }),
            ParameterSpec("source", {
                ValueType::STRING,
                ValueType::OBJECT,
                ValueType::BYTES
                })
        };
        spec.parameters[0].aliases = {
            "destinatario",
            "para"
        };
        spec.parameters[1].aliases = {
            "origem",
            "midia"
        };
        if (extra) {
            ParameterSpec parameter(extraName, {
                ValueType::STRING
                });
            parameter.aliases = {
                extraAlias
            };
            parameter.optional(Value::fromString(""));
            spec.parameters.push_back(std::move(parameter));
        }
        spec.returns.types = {
            ValueType::OBJECT
        };
        spec.documentation = "Envia midia pela Cloud API: URL, {id}, arquivo local ou {data, filename, mimeType}. Nao cria QR Code.";
        return spec;
    }
}

Value WhatsAppMedia::request(const Transport & transport, const std::string & resource,
    const Value & body, const std::string & contentType) {
    if (transport.token.empty() || transport.endpoint.empty())
    fail("Cliente WhatsApp nao esta configurado.");
    auto * headers = new Object();
    headers->definir("Authorization", Value::fromString("Bearer " + transport.token));
    headers->definir("Content-Type", Value::fromString(contentType));
    return requisicaoValor("POST", transport.endpoint + "/" + resource, body,
        Value::fromObject(headers));
}

void WhatsAppMedia::registerMethods(const Transport & transport, Module & client,
    Module & messages) {
    auto * media = new Module("whatsapp.client.media");
    FunctionSpec upload;
    upload.name = "upload";
    upload.aliases = {
        "carregar"
    };
    upload.parameters = {
        ParameterSpec("source", {
            ValueType::STRING,
            ValueType::BYTES
            }),
        ParameterSpec("filename", {
            ValueType::STRING
            }),
        ParameterSpec("mimeType", {
            ValueType::STRING
            })
    };
    upload.parameters[0].aliases = {
        "origem",
        "dados",
        "caminho"
    };
    upload.parameters[1].aliases = {
        "nomeArquivo"
    };
    upload.parameters[1].optional(Value::fromString(""));
    upload.parameters[2].aliases = {
        "tipoMime"
    };
    upload.parameters[2].optional(Value::fromString(""));
    upload.returns.types = {
        ValueType::OBJECT
    };
    upload.documentation = "Faz upload binario real e retorna {id, mimeType, filename, size}; recebe caminho ou bytes compartilhados de #file.";
    media->definirNativo(std::move(upload), [transport](const std::vector < Value > & arguments) {
        return uploadMedia(transport, prepareUpload(arguments[0], arguments[1].texto,
            arguments[2].texto));
        });
    client.definir("media", Value::fromModule(media));
    client.definir("midia", Value::fromModule(media));

    struct Registration {
        const char * pt;
        const char * en;
        const char * type;
        bool extra;
    };
    const Registration registrations[] = {
        {
            "enviarAudio",
            "sendAudio",
            "audio",
            false
        },
        {
            "enviarVideo",
            "sendVideo",
            "video",
            true
        },
        {
            "enviarImagem",
            "sendImage",
            "image",
            true
        },
        {
            "enviarDocumento",
            "sendDocument",
            "document",
            true
        }
    };
    for (const auto & registration: registrations) {
        const std::string type = registration.type;
        const bool document = type == "document";
        auto spec = mediaMessageSpec(registration.pt, registration.en, registration.extra,
            document?"filename": "caption", document?"nomeArquivo": "legenda");
        messages.definirNativo(std::move(spec), [
            transport,
            type,
            document
            ](const std::vector < Value > & arguments) {
                if (arguments[0].texto.empty()) fail("O destinatario nao pode ser vazio.");
                const std::string extra = arguments.size() == 3?arguments[2].texto: "";
                const auto reference = mediaReference(transport, type, arguments[1],
                    document?extra: "");
                if (!extra.empty()) reference.objeto->definir(document?"filename": "caption",
                    Value::fromString(extra));
                auto * payload = new Object();
                payload->definir("messaging_product", Value::fromString("whatsapp"));
                payload->definir("recipient_type", Value::fromString("individual"));
                payload->definir("to", arguments[0]);
                payload->definir("type", Value::fromString(type));
                payload->definir(type, reference);
                return request(transport, "messages", Value::fromObject(payload),
                    "application/json; charset=utf-8");
            });
    }
}
