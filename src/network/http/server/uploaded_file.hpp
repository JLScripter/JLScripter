#pragma once

#include "runtime/core/native_object.hpp"
#include <cstddef>
#include <string>

class UploadedFile final : public NativeObject
{
public:
    UploadedFile(std::string field, std::string filename, std::string contentType, std::string data);

    const std::string &field() const { return fieldName; }
    const std::string &filename() const { return safeFilename; }
    const std::string &contentType() const { return mimeType; }
    const std::string &data() const { return bytes; }

    bool possuiPropriedade(const std::string &name) const override;
    Value obterPropriedade(const std::string &name) const override;
    bool possuiMetodo(const std::string &name) const override;
    Value executarMetodo(const std::string &name, const std::vector<Value> &arguments) override;
    std::string representar() const override;

private:
    std::string fieldName;
    std::string safeFilename;
    std::string mimeType;
    std::string bytes;
};

