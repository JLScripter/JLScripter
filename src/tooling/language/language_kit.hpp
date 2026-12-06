#pragma once

#include <filesystem>
#include <map>
#include <ostream>
#include <set>
#include <string>
#include <vector>

namespace LanguageKit
{
    enum class FeatureStatus
    {
        Ready,
        Partial,
        Planned
    };

    struct OperatorDefinition
    {
        std::string symbol;
        std::string type = "binary";
        int precedence = 10;
        std::string associativity = "left";
    };

    struct Definition
    {
        std::string name;
        std::string extension;
        std::string version = "0.1.0";
        std::string syntax = "brace";
        std::string typing = "dynamic";
        std::string execution = "bytecode";
        std::set<std::string> features;
        std::map<std::string, std::vector<std::string>> keywords;
        std::map<std::string, OperatorDefinition> operators;
        std::string lineComment = "//";
        std::vector<std::string> stringDelimiters{"\"", "'"};
    };

    struct TokenInfo
    {
        std::string type;
        std::string value;
        std::string file;
        int line = 1;
        int column = 1;
        std::size_t start = 0;
        std::size_t end = 0;
    };

    FeatureStatus featureStatus(const std::string &feature);
    std::string featureStatusName(FeatureStatus status);
    std::map<std::string, FeatureStatus> featureMatrix();

    void applyDefaults(Definition &definition);
    void validate(const Definition &definition);
    std::filesystem::path save(const Definition &definition, const std::filesystem::path &root, bool overwrite = false);
    Definition load(const std::string &name, const std::filesystem::path &start);
    std::vector<TokenInfo> tokenize(const Definition &definition, const std::string &source,
                                    const std::string &file = "<memory>");
    int run(const Definition &definition, const std::filesystem::path &sourceFile, std::ostream &output);
}
