#include "tooling/package/package_metadata.hpp"
#include "diagnostics/runtime_error.hpp"
#include <algorithm>
#include <array>
#include <cctype>
#include <regex>
#include <sstream>

namespace jls::packages
{
    namespace
    {
        std::vector<std::string> split(const std::string &value);
        struct Version
        {
            std::array<long long, 3> part{};
            std::string pre;
            int count = 0;
        };
        Version parse(const std::string &value, bool partial)
        {
            static const std::regex pattern(R"(^(0|[1-9][0-9]*)(?:\.(0|[1-9][0-9]*))?(?:\.(0|[1-9][0-9]*))?(?:-([0-9A-Za-z-]+(?:\.[0-9A-Za-z-]+)*))?(?:\+[0-9A-Za-z-]+(?:\.[0-9A-Za-z-]+)*)?$)");
            std::smatch m;
            if (!std::regex_match(value, m, pattern) || (!partial && !m[3].matched))
                throw JLRuntimeError(JLErrorCode::PACKAGE_VERSION, "Versao SemVer invalida: " + value, "packages");
            Version v;
            for (int i = 0; i < 3; ++i)
                if (m[i + 1].matched)
                {
                    try
                    {
                        v.part[i] = std::stoll(m[i + 1]);
                    }
                    catch (...)
                    {
                        throw JLRuntimeError(JLErrorCode::PACKAGE_VERSION, "Versao fora do limite.", "packages");
                    }
                    ++v.count;
                }
            v.pre = m[4];
            for(const auto& item : split(v.pre))
                if(item.size()>1 && item.front()=='0' && std::all_of(item.begin(),item.end(),[](unsigned char c){return std::isdigit(c);}))
                    throw JLRuntimeError(JLErrorCode::PACKAGE_VERSION,"Prerelease SemVer contem zero inicial.","packages");
            return v;
        }
        std::vector<std::string> split(const std::string &value)
        {
            std::vector<std::string> out;
            std::istringstream in(value);
            std::string s;
            while (std::getline(in, s, '.'))
                out.push_back(s);
            return out;
        }
        int compare(const Version &a, const Version &b)
        {
            if (a.part != b.part)
                return a.part < b.part ? -1 : 1;
            if (a.pre == b.pre)
                return 0;
            if (a.pre.empty() || b.pre.empty())
                return a.pre.empty() ? 1 : -1;
            const auto x = split(a.pre), y = split(b.pre);
            for (std::size_t i = 0; i < std::min(x.size(), y.size()); ++i)
            {
                if (x[i] == y[i])
                    continue;
                auto numeric = [](const std::string &s)
                { return std::all_of(s.begin(), s.end(), [](unsigned char c)
                                     { return std::isdigit(c); }); };
                const bool xn = numeric(x[i]), yn = numeric(y[i]);
                if (xn != yn)
                    return xn ? -1 : 1;
                if (xn && x[i].size() != y[i].size())
                    return x[i].size() < y[i].size() ? -1 : 1;
                return x[i] < y[i] ? -1 : 1;
            }
            return x.size() < y.size() ? -1 : 1;
        }
        bool tokenMatches(const Version &v, std::string token)
        {
            if (token == "*" || token == "latest" || token == "x")
                return v.pre.empty();
            std::string op;
            while (!token.empty() && std::string("^~<>=").find(token.front()) != std::string::npos)
            {
                op += token.front();
                token.erase(0, 1);
            }
            const auto wildcard = token.find_first_of("xX*");
            if (wildcard != std::string::npos)
            {
                if(!std::regex_match(token,std::regex("^(?:[0-9]+\\.){0,2}[xX*]$")))
                    throw JLRuntimeError(JLErrorCode::PACKAGE_VERSION,"Wildcard SemVer invalido.","packages");
                if (!op.empty())
                    throw JLRuntimeError(JLErrorCode::PACKAGE_VERSION, "Intervalo SemVer invalido.", "packages");
                token = token.substr(0, wildcard);
                if (!token.empty() && token.back() == '.')
                    token.pop_back();
                if (token.empty())
                    return v.pre.empty();
            }
            Version lower = parse(token, true);
            const int c = compare(v, lower);
            if (op == ">")
                return c > 0;
            if (op == ">=")
                return c >= 0;
            if (op == "<")
                return c < 0;
            if (op == "<=")
                return c <= 0;
            if (op == "=" || (op.empty() && lower.count == 3 && wildcard == std::string::npos))
                return c == 0;
            Version upper = lower;
            upper.pre.clear();
            if (op == "^")
            {
                int i = 0;
                while (i < 2 && lower.part[i] == 0 && i < lower.count - 1)
                    ++i;
                ++upper.part[i];
                for (++i; i < 3; ++i)
                    upper.part[i] = 0;
            }
            else if (op == "~")
            {
                int i = lower.count >= 2 ? 1 : 0;
                ++upper.part[i];
                for (++i; i < 3; ++i)
                    upper.part[i] = 0;
            }
            else if (op.empty())
            {
                int i = lower.count - 1;
                ++upper.part[i];
                for (++i; i < 3; ++i)
                    upper.part[i] = 0;
            }
            else
                throw JLRuntimeError(JLErrorCode::PACKAGE_VERSION, "Operador SemVer invalido: " + op, "packages");
            return c >= 0 && compare(v, upper) < 0;
        }
    }
    bool versionLess(const std::string &a, const std::string &b) { return compare(parse(a, false), parse(b, false)) < 0; }
    bool versionMatches(const std::string &value, const std::string &range)
    {
        const Version version = parse(value, false);
        if (range.empty())
            throw JLRuntimeError(JLErrorCode::PACKAGE_VERSION, "Intervalo de versao vazio.", "packages");
        std::size_t start = 0;
        do
        {
            const auto end = range.find("||", start);
            const auto clause = range.substr(start, end == std::string::npos ? end : end - start);
            std::istringstream stream(clause);
            std::string token;
            bool matches = true, any = false;
            while (stream >> token)
            {
                any = true;
                matches = tokenMatches(version, token) && matches;
            }
            if (any && matches && (version.pre.empty() || clause.find('-') != std::string::npos))
                return true;
            if (end == std::string::npos)
                break;
            start = end + 2;
        } while (true);
        return false;
    }
}
