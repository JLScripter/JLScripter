#pragma once
#include <string>

namespace jls::text
{
// Language-literal escapes, shared by the lexer and String.unescape.
inline bool decodeEscape(char code,char& value) noexcept
{
    switch(code)
    {
    case 'n':value='\n';return true;
    case 'r':value='\r';return true;
    case 't':value='\t';return true;
    case 'b':value='\b';return true;
    case 'f':value='\f';return true;
    case '0':value='\0';return true;
    case '\\':case '\"':case '\'':value=code;return true;
    default:return false;
    }
}
inline const char* encodeEscape(char value) noexcept
{
    switch(value)
    {
    case '\n':return "\\n";
    case '\r':return "\\r";
    case '\t':return "\\t";
    case '\b':return "\\b";
    case '\f':return "\\f";
    case '\0':return "\\0";
    case '\\':return "\\\\";
    case '\"':return "\\\"";
    case '\'':return "\\'";
    default:return nullptr;
    }
}
}
