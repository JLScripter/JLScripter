#pragma once
#include <string>
#include <cctype>
namespace DistFormat {
// Formatter for generated stylesheets, not an arbitrary CSS parser.
inline std::string css(const std::string& input, bool pretty) {
    if (!pretty) return input;
    std::string out, token; unsigned depth=0, parens=0, brackets=0; char quote=0;
    auto trim=[](std::string s){auto a=s.find_first_not_of(" \t\r\n");if(a==std::string::npos)return std::string{};return s.substr(a,s.find_last_not_of(" \t\r\n")-a+1);};
    auto emit=[&](std::string s){out.append(depth*4,' ');out+=s;out+='\n';};
    auto declaration=[&](){auto s=trim(token);token.clear();if(s.empty())return;auto pos=s.find(':');if(s.rfind("--",0)!=0 && pos!=std::string::npos && s.substr(0,pos).find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789- ") == std::string::npos){s=trim(s.substr(0,pos))+": "+trim(s.substr(pos+1));}emit(s+";");};
    for(size_t i=0;i<input.size();++i){char c=input[i];
        if(c=='\\'){token+=c;if(i+1<input.size())token+=input[++i];continue;}
        if(quote){token+=c;if(c==quote)quote=0;continue;}
        if(c=='\''||c=='"'){quote=c;token+=c;continue;}
        if(c=='/'&&i+1<input.size()&&input[i+1]=='*'){auto end=input.find("*/",i+2);if(end==std::string::npos)return input;token+=input.substr(i,end+2-i);i=end+1;continue;}
        if(c=='(')++parens;else if(c==')'&&parens)--parens;
        if(c=='[')++brackets;else if(c==']'&&brackets)--brackets;
        if(!parens&&!brackets){
            if(c=='{'){auto s=trim(token);token.clear();if(s.empty()||s.rfind("--",0)==0)return input;emit(s+" {");++depth;continue;}
            if(c=='}'){if(!depth)return input;declaration();--depth;emit("}");if(!depth)out+='\n';continue;}
            if(c==';'){declaration();continue;}
        }
        token+=c;
    }
    if(depth||quote||parens||brackets||!trim(token).empty())return input;
    while(!out.empty()&&out.back()=='\n')out.pop_back();
    return out.empty()?out:out+"\n";
}
}
