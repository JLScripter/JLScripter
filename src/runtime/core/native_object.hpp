#pragma once

#include <memory>
#include <string>
#include <vector>

class Value;
struct CallArguments;

class NativeObject
{
public:
    explicit NativeObject(std::string tipo);
    virtual ~NativeObject() = default;

    const std::string& tipo() const;
    // Native handles are confined unless their implementation explicitly owns
    // everything needed after an isolated interpreter is destroyed.
    virtual bool threadTransferable() const { return false; }
    virtual std::string representar() const;
    virtual std::string paraJson() const;
    virtual bool possuiPropriedade(const std::string& nome) const;
    virtual Value obterPropriedade(const std::string& nome) const;
    virtual bool possuiMetodo(const std::string& nome) const;
    virtual Value executarMetodo(const std::string& nome, const std::vector<Value>& argumentos);
    virtual Value executarMetodoNomeado(const std::string& nome, const CallArguments& argumentos);

private:
    std::string nomeTipo;
};

template <typename T>
class NativeHandle final : public NativeObject
{
public:
    NativeHandle(const std::string& tipo, std::shared_ptr<T> recursoRecebido)
        : NativeObject(tipo), recurso(std::move(recursoRecebido)) {}

    std::shared_ptr<T> obter() const { return recurso; }

private:
    std::shared_ptr<T> recurso;
};
