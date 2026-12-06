#pragma once
#include <string_view>
namespace ApiContract
{
    struct Member {const char *owner,*name,*kind,*result;unsigned minimum,maximum;};
    inline constexpr Member members[]={
#define JLS_API_MEMBER(owner,name,kind,result,min,max,params,doc) {#owner,#name,#kind,#result,min,max},
#include "runtime/http/api_contract.def"
#undef JLS_API_MEMBER
    };
    inline bool contains(std::string_view owner,std::string_view name,std::string_view kind)
    {for(const auto &member:members)if(owner==member.owner&&name==member.name&&kind==member.kind)return true;return false;}
}
