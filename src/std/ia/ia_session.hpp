#pragma once
#include "std/ia/ia_provider.hpp"

class IaSession final : public NativeObject {
public:
    explicit IaSession(const Value &options);
    bool possuiMetodo(const std::string &name) const override;
    Value executarMetodo(const std::string &name, const std::vector<Value> &args) override;
private:
    std::shared_ptr<IaModel> provider;
    std::string instruction;
    std::vector<std::pair<std::string, std::string>> history;
    double temperature = 0.7;
    int maxTokens = 512, context = 2048, threads = 4;
    Value messages(bool includeSystem) const;
    Value generate(const std::string &prompt, bool regenerate);
};
