#include "runtime/time/civil_time.hpp"
#include "runtime/core/object.hpp"
#include <ctime>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <limits>
#include <locale>
#include "diagnostics/runtime_error.hpp"
#include "runtime/text/utf8.hpp"

namespace jls::time
{
    namespace
    {
    std::tm localDate(std::int64_t epochMs)
    {
        auto wholeSeconds=epochMs/1000;
        if (epochMs<0 && epochMs%1000) --wholeSeconds;
        if (static_cast<long double>(wholeSeconds)<std::numeric_limits<std::time_t>::lowest() ||
            static_cast<long double>(wholeSeconds)>std::numeric_limits<std::time_t>::max())
            throw JLRuntimeError(JLErrorCode::ARGUMENT,"TimeRangeError: data fora do intervalo da plataforma.","time");
        const std::time_t seconds = static_cast<std::time_t>(wholeSeconds);
        std::tm local{};
#ifdef _WIN32
        if (localtime_s(&local, &seconds) != 0)
            throw JLRuntimeError(JLErrorCode::ARGUMENT,"TimeRangeError: data fora do intervalo da plataforma.","time");
#else
        if (!localtime_r(&seconds, &local))
            throw JLRuntimeError(JLErrorCode::ARGUMENT,"TimeRangeError: data fora do intervalo da plataforma.","time");
#endif
        return local;
    }
    }

    std::string formatHour(std::int64_t epochMs, const std::string &pattern)
    {
        const auto invalid=[] {
            throw JLRuntimeError(JLErrorCode::ARGUMENT,
                "TimeFormatError: use HH, mm, ss e literais entre aspas simples; limite de 128 bytes.","time.formatHour","pattern");
        };
        if (pattern.empty() || pattern.size()>128 || !jls::utf8::valid(pattern)) invalid();
        const auto local=localDate(epochMs);
        std::ostringstream result;
        result.imbue(std::locale::classic());
        result<<std::setfill('0');
        bool quoted=false;
        for (std::size_t i=0;i<pattern.size();)
        {
            const char c=pattern[i];
            if (c=='\'')
            {
                if (i+1<pattern.size() && pattern[i+1]=='\'') { result<<'\''; i+=2; }
                else { quoted=!quoted; ++i; }
            }
            else if (quoted) { result<<c; ++i; }
            else if (pattern.compare(i,2,"HH")==0) { result<<std::setw(2)<<local.tm_hour; i+=2; }
            else if (pattern.compare(i,2,"mm")==0) { result<<std::setw(2)<<local.tm_min; i+=2; }
            else if (pattern.compare(i,2,"ss")==0) { result<<std::setw(2)<<local.tm_sec; i+=2; }
            else if ((c>='a'&&c<='z')||(c>='A'&&c<='Z')||static_cast<unsigned char>(c)>=128) invalid();
            else { result<<c; ++i; }
        }
        if (quoted) invalid();
        return result.str();
    }

    Value civilDate(std::int64_t epochMs, bool english, bool bilingual)
    {
        const auto local=localDate(epochMs);
        auto result = std::make_shared<Object>();
        const auto field = [&](const char *pt, const char *en, int value)
        {
            result->definir(english ? en : pt, Value::fromNumber(value));
            if (bilingual)
                result->definir(english ? pt : en, Value::fromNumber(value));
        };
        field("ano", "year", local.tm_year + 1900);
        field("mes", "month", local.tm_mon + 1);
        field("dia", "day", local.tm_mday);
        field("hora", "hour", local.tm_hour);
        field("minuto", "minute", local.tm_min);
        field("segundo", "second", local.tm_sec);
        field("milissegundo", "millisecond", static_cast<int>((epochMs % 1000 + 1000) % 1000));
        if (bilingual)
            result->definir("epochMs", Value::fromNumber(static_cast<double>(epochMs)));
        std::ostringstream display;
        display.imbue(std::locale::classic());
        display << std::setfill('0');
        if (english)
            display << std::setw(4) << local.tm_year + 1900 << '-' << std::setw(2) << local.tm_mon + 1 << '-' << std::setw(2) << local.tm_mday;
        else
            display << std::setw(2) << local.tm_mday << '/' << std::setw(2) << local.tm_mon + 1 << '/' << std::setw(4) << local.tm_year + 1900;
        display << ' ' << std::setw(2) << local.tm_hour << ':' << std::setw(2) << local.tm_min << ':' << std::setw(2) << local.tm_sec;
        result->definirRepresentacao(display.str());
        return Value::fromOwnedObject(std::move(result));
    }
}
