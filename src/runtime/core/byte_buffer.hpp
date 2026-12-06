#pragma once

#include "runtime/core/native_object.hpp"
#include <cstdint>
#include <vector>

// Immutable binary storage. Copies of Value share storage without mutable aliases
// or references back to scopes, so this ownership cannot introduce cycles.
class ByteBuffer final : public NativeObject
{
public:
    explicit ByteBuffer(std::vector<std::uint8_t> data);
    static std::vector<std::uint8_t> decodeBase64(const std::string& text);
    const std::vector<std::uint8_t>& data() const noexcept { return storage; }
    std::string representar() const override;
    std::string paraJson() const override;
    bool possuiPropriedade(const std::string& name) const override;
    Value obterPropriedade(const std::string& name) const override;
    bool possuiMetodo(const std::string& name) const override;
    Value executarMetodo(const std::string& name, const std::vector<Value>& args) override;
    Value executarMetodoNomeado(const std::string& name, const CallArguments& args) override;

private:
    const std::vector<std::uint8_t> storage;
};
