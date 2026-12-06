#pragma once
// Universal visual primitives. CSS is generated solely from trusted tables.
#include <string>
#include <map>
#include <set>
#include <sstream>
#include <vector>
#include <stdexcept>
#include <cctype>
#include <algorithm>
namespace jls::universal {
inline bool visualElement(const std::string& n) {
 static const std::set<std::string> names={"image","icon","sidebar","navbar","panel","toolbar","tabs","tab","breadcrumb","scrollArea","split","dock","skeleton","toast","statCard","dashboard","chat","message","codeBlock","artifact","thinking","promptInput","modelSelector"};
 return names.count(n)!=0;
}
// Original 24x24 line pictograms, not copies of a third-party icon set.
inline const std::map<std::string,std::string>& icons(){
 static const std::map<std::string,std::string> data={
 {"cpu","M6 6 H18 V18 H6 Z M9 9 H15 V15 H9 Z M9 2 V6 M15 2 V6 M9 18 V22 M15 18 V22 M2 9 H6 M2 15 H6 M18 9 H22 M18 15 H22"},
 {"home","M3 11 12 3 21 11 M5 10 V21 H19 V10 M10 21 V14 H14 V21"},
 {"plus","M12 4 V20 M4 12 H20"},{"minus","M4 12 H20"},{"close","M5 5 L19 19 M19 5 L5 19"},
 {"check","M4 12 L9 17 20 6"},{"arrow-right","M3 12 H21 M14 5 L21 12 14 19"},
 {"arrow-left","M21 12 H3 M10 5 L3 12 10 19"},{"arrow-up","M12 21 V3 M5 10 L12 3 19 10"},
 {"arrow-down","M12 3 V21 M5 14 L12 21 19 14"},{"menu","M3 6 H21 M3 12 H21 M3 18 H21"},
 {"search","M15 15 L21 21 M17 10 A7 7 0 1 1 3 10 A7 7 0 1 1 17 10"},
 {"play","M7 4 L21 12 7 20 Z"},{"pause","M8 4 V20 M16 4 V20"},{"stop","M5 5 H19 V19 H5 Z"},
 {"folder","M3 6 H9 L12 9 H21 V20 H3 Z"},{"file","M5 3 H14 L20 9 V21 H5 Z M14 3 V9 H20"},
 {"code","M8 6 L2 12 8 18 M16 6 L22 12 16 18 M14 3 L10 21"},
 {"terminal","M3 4 H21 V20 H3 Z M6 8 L10 12 6 16 M12 16 H18"},
 {"save","M4 3 H17 L21 7 V21 H3 V3 Z M7 3 V9 H16 V3 M7 21 V14 H17 V21"},
 {"download","M12 3 V15 M6 9 L12 15 18 9 M3 16 V21 H21 V16"},
 {"upload","M12 16 V3 M6 9 L12 3 18 9 M3 16 V21 H21 V16"},
 {"trash","M3 6 H21 M6 6 L7 21 H17 L18 6 M9 6 V3 H15 V6 M10 10 V17 M14 10 V17"},
 {"copy","M8 8 H21 V21 H8 Z M16 8 V3 H3 V16 H8"},
 {"user","M16 7 A4 4 0 1 1 8 7 A4 4 0 1 1 16 7 M4 21 V19 Q4 14 12 14 Q20 14 20 19 V21"},
 {"bot","M4 7 H20 V20 H4 Z M12 7 V3 M9 12 V14 M15 12 V14 M9 17 H15 M2 11 V16 M22 11 V16"},
 {"brain","M12 4 Q6 0 5 7 Q0 9 4 15 Q3 21 9 21 L12 18 L15 21 Q21 21 20 15 Q24 9 19 7 Q18 0 12 4 Z M12 4 V18 M5 7 L9 10 M19 7 L15 10"},
 {"sparkles","M12 2 L14 9 21 12 14 15 12 22 10 15 3 12 10 9 Z M20 2 V6 M18 4 H22"},
 {"message","M3 4 H21 V17 H9 L3 22 Z M7 9 H17 M7 13 H14"},
 {"send","M2 3 L22 12 2 21 6 12 Z M6 12 H22"},
 {"heart","M12 21 L4 13 Q-1 6 5 3 Q9 1 12 6 Q15 1 19 3 Q25 6 20 13 Z"},
 {"star","M12 2 L15 9 22 9 17 14 19 22 12 17 5 22 7 14 2 9 9 9 Z"},
 {"bell","M5 17 H19 L17 14 V9 Q17 4 12 4 Q7 4 7 9 V14 Z M10 21 H14"},
 {"settings","M10 2 H14 L15 5 18 6 21 5 23 9 20 12 23 15 21 19 18 18 15 19 14 22 H10 L9 19 6 18 3 19 1 15 4 12 1 9 3 5 6 6 9 5 Z M15 12 A3 3 0 1 1 9 12 A3 3 0 1 1 15 12"},
 {"database","M3 6 A9 4 0 1 0 21 6 A9 4 0 1 0 3 6 M3 6 V18 A9 4 0 0 0 21 18 V6 M3 12 A9 4 0 0 0 21 12"},
 {"lock","M5 10 H19 V21 H5 Z M8 10 V6 A4 4 0 0 1 16 6 V10"},
 {"shield","M12 2 L21 5 V12 Q21 18 12 22 Q3 18 3 12 V5 Z M7 12 L11 16 17 8"},
 {"image","M3 3 H21 V21 H3 Z M3 17 L8 11 13 16 16 13 21 19 M16 7 H17"},
 {"globe","M22 12 A10 10 0 1 1 2 12 A10 10 0 1 1 22 12 M2 12 H22 M12 2 Q4 12 12 22 Q20 12 12 2"},
 {"monitor","M2 3 H22 V17 H2 Z M12 17 V21 M7 21 H17"},
 {"grid","M3 3 H10 V10 H3 Z M14 3 H21 V10 H14 Z M3 14 H10 V21 H3 Z M14 14 H21 V21 H14 Z"},
 {"layout","M3 3 H21 V21 H3 Z M3 8 H21 M9 8 V21"},
 {"chart","M3 3 V21 H22 M7 17 V13 M12 17 V8 M17 17 V5"},
 {"clock","M22 12 A10 10 0 1 1 2 12 A10 10 0 1 1 22 12 M12 5 V12 L17 15"},
 {"refresh","M20 8 A8 8 0 0 0 4 8 M20 3 V8 H15 M4 16 A8 8 0 0 0 20 16 M4 21 V16 H9"},
 {"info","M22 12 A10 10 0 1 1 2 12 A10 10 0 1 1 22 12 M12 11 V17 M12 7 V8"},
 {"warning","M12 2 L23 21 H1 Z M12 8 V14 M12 17 V18"},
 {"mic","M9 3 Q12 0 15 3 V12 Q12 16 9 12 Z M5 10 V12 Q5 19 12 19 Q19 19 19 12 V10 M12 19 V23"},
 {"volume","M3 9 H7 L13 4 V20 L7 15 H3 Z M16 8 Q21 12 16 16 M19 5 Q26 12 19 19"},
 {"paperclip","M8 15 L16 7 Q19 4 21 7 Q23 10 20 13 L10 23 Q6 25 3 21 Q0 17 4 13 L14 3"},
 {"calendar","M3 5 H21 V21 H3 Z M7 2 V8 M17 2 V8 M3 10 H21"},
 {"mail","M2 4 H22 V20 H2 Z M2 4 L12 12 22 4"}
 };return data;
}
inline std::string iconSvg(const std::string& name,const std::string& color="#a78bfa"){
 auto i=icons().find(name);if(i==icons().end())throw std::runtime_error("IconError: unknown icon: "+name);
 if((color.size()!=4&&color.size()!=7)||color[0]!='#'||!std::all_of(color.begin()+1,color.end(),[](unsigned char c){return std::isxdigit(c);}))throw std::runtime_error("IconError: use #RGB or #RRGGBB");
 return "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 24 24\" fill=\"none\" stroke=\""+color+"\" stroke-width=\"1.7\" stroke-linecap=\"round\" stroke-linejoin=\"round\"><path d=\""+i->second+"\"/></svg>";
}
inline std::string svgData(const std::string& svg){static const char* alphabet="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";std::string out="data:image/svg+xml;base64,";unsigned v=0,bits=0;for(unsigned char c:svg){v=(v<<8)|c;bits+=8;while(bits>=6){bits-=6;out+=alphabet[(v>>bits)&63];}}if(bits)out+=alphabet[(v<<(6-bits))&63];while((out.size()-26)%4)out+='=';return out;}
inline const std::map<std::string,std::string>& utilities(){
 static const auto rules=[](){std::map<std::string,std::string> m={
 {"block","display:block;"},{"hidden","display:none;"},{"flex","display:flex;"},{"grid","display:grid;"},{"inline-flex","display:inline-flex;"},{"flex-row","flex-direction:row;"},{"flex-col","flex-direction:column;"},{"flex-wrap","flex-wrap:wrap;"},{"flex-1","flex:1 1 0%;"},{"flex-none","flex:none;"},{"items-center","align-items:center;"},{"items-start","align-items:flex-start;"},{"items-end","align-items:flex-end;"},{"justify-center","justify-content:center;"},{"justify-between","justify-content:space-between;"},{"justify-end","justify-content:flex-end;"},{"overflow-auto","overflow:auto;"},{"overflow-hidden","overflow:hidden;"},{"overflow-y-auto","overflow-y:auto;"},{"relative","position:relative;"},{"absolute","position:absolute;"},{"fixed","position:fixed;"},{"sticky","position:sticky;"},{"inset-0","inset:0;"},{"w-full","width:100%;"},{"h-full","height:100%;"},{"min-h-screen","min-height:100vh;"},{"max-w-full","max-width:100%;"},{"box-border","box-sizing:border-box;"},{"font-sans","font-family:Inter,Segoe UI,Arial,sans-serif;"},{"font-mono","font-family:JetBrains Mono,Consolas,monospace;"},{"font-serif","font-family:Georgia,serif;"},{"font-bold","font-weight:700;"},{"font-medium","font-weight:500;"},{"font-normal","font-weight:400;"},{"italic","font-style:italic;"},{"text-left","text-align:left;"},{"text-center","text-align:center;"},{"text-right","text-align:right;"},{"truncate","overflow:hidden;text-overflow:ellipsis;white-space:nowrap;"},{"whitespace-pre-wrap","white-space:pre-wrap;"},{"cursor-pointer","cursor:pointer;"},{"select-none","user-select:none;"},{"border","border-width:1px;border-style:solid;"},{"border-none","border:none;"},{"shadow-lg","box-shadow:0 10px 25px rgba(0,0,0,0.25);"},{"shadow-xl","box-shadow:0 18px 50px rgba(0,0,0,0.35);"},{"backdrop-blur-xl","backdrop-filter:blur(20px);"},{"transition-all","transition:all 200ms ease;"},{"scale-105","transform:scale(1.05);"},{"scale-95","transform:scale(0.95);"},{"animate-spin","animation:jls-u-spin 1s linear infinite;"},{"animate-pulse","animation:jls-u-pulse 1.8s ease-in-out infinite;"},{"animate-fade-in","animation:jls-fade 300ms ease-out;"},{"animate-slide-up","animation:jls-u-slide 300ms ease-out;"},{"animate-float","animation:jls-u-float 3s ease-in-out infinite;"},{"glass","background:rgba(30,30,48,0.65);backdrop-filter:blur(16px);border:1px solid rgba(255,255,255,0.12);"},{"skeleton","background:#272738;animation:jls-u-pulse 1.5s ease-in-out infinite;"}};
 const std::vector<int> spaces={0,1,2,3,4,5,6,7,8,9,10,11,12,14,16,20,24,28,32,36,40,44,48,56,64,72,80,96};
 const std::map<std::string,std::vector<std::string>> sizes={{"p",{"padding"}},{"px",{"padding-left","padding-right"}},{"py",{"padding-top","padding-bottom"}},{"pt",{"padding-top"}},{"pb",{"padding-bottom"}},{"pl",{"padding-left"}},{"pr",{"padding-right"}},{"m",{"margin"}},{"mx",{"margin-left","margin-right"}},{"my",{"margin-top","margin-bottom"}},{"mt",{"margin-top"}},{"mb",{"margin-bottom"}},{"ml",{"margin-left"}},{"mr",{"margin-right"}},{"gap",{"gap"}},{"gap-x",{"column-gap"}},{"gap-y",{"row-gap"}},{"w",{"width"}},{"h",{"height"}},{"min-w",{"min-width"}},{"min-h",{"min-height"}},{"max-w",{"max-width"}},{"max-h",{"max-height"}}};
 for(auto& g:sizes)for(int i:spaces){std::string v;for(auto& prop:g.second)v+=prop+":"+std::to_string(i*4)+"px;";m[g.first+"-"+std::to_string(i)]=v;}
 for(int i=1;i<=12;++i){m["grid-cols-"+std::to_string(i)]="grid-template-columns:repeat("+std::to_string(i)+",minmax(0,1fr));";m["col-span-"+std::to_string(i)]="grid-column:span "+std::to_string(i)+" / span "+std::to_string(i)+";";}
 for(int i=0;i<=100;i+=5)m["opacity-"+std::to_string(i)]="opacity:"+std::to_string(i/100.0)+";";
 for(auto& r:std::map<std::string,int>{{"none",0},{"sm",4},{"md",6},{"lg",8},{"xl",12},{"2xl",16},{"3xl",24},{"full",9999}})m["rounded-"+r.first]="border-radius:"+std::to_string(r.second)+"px;";
 m["rounded"]="border-radius:4px;";
 for(auto& r:std::map<std::string,int>{{"xs",12},{"sm",14},{"base",16},{"lg",18},{"xl",20},{"2xl",24},{"3xl",30},{"4xl",36},{"5xl",48},{"6xl",60}})m["text-"+r.first]="font-size:"+std::to_string(r.second)+"px;";
 const std::map<std::string,std::vector<std::string>> palette={
 {"purple",{"#faf5ff","#f3e8ff","#e9d5ff","#d8b4fe","#c084fc","#a855f7","#9333ea","#7e22ce","#6b21a8","#581c87","#3b0764"}},
 {"blue",{"#eff6ff","#dbeafe","#bfdbfe","#93c5fd","#60a5fa","#3b82f6","#2563eb","#1d4ed8","#1e40af","#1e3a8a","#172554"}},
 {"cyan",{"#ecfeff","#cffafe","#a5f3fc","#67e8f9","#22d3ee","#06b6d4","#0891b2","#0e7490","#155e75","#164e63","#083344"}},
 {"red",{"#fef2f2","#fee2e2","#fecaca","#fca5a5","#f87171","#ef4444","#dc2626","#b91c1c","#991b1b","#7f1d1d","#450a0a"}},
 {"green",{"#f0fdf4","#dcfce7","#bbf7d0","#86efac","#4ade80","#22c55e","#16a34a","#15803d","#166534","#14532d","#052e16"}},
 {"zinc",{"#fafafa","#f4f4f5","#e4e4e7","#d4d4d8","#a1a1aa","#71717a","#52525b","#3f3f46","#27272a","#18181b","#09090b"}},
 {"gray",{"#f9fafb","#f3f4f6","#e5e7eb","#d1d5db","#9ca3af","#6b7280","#4b5563","#374151","#1f2937","#111827","#030712"}}};
 const std::vector<int> shades={50,100,200,300,400,500,600,700,800,900,950};
 for(auto& g:palette)for(size_t i=0;i<shades.size();++i)for(auto& k:std::map<std::string,std::string>{{"bg","background-color"},{"text","color"},{"border","border-color"}})m[k.first+"-"+g.first+"-"+std::to_string(shades[i])]=k.second+":"+g.second[i]+";";
 for(auto& k:std::map<std::string,std::string>{{"bg","background-color"},{"text","color"},{"border","border-color"}})for(auto& c:std::map<std::string,std::string>{{"black","#000"},{"white","#fff"},{"transparent","transparent"}})m[k.first+"-"+c.first]=k.second+":"+c.second+";";
 return m;}();return rules;
}
inline std::string utilityCss(const std::string& classes){
 std::istringstream input(classes);std::string token,out;std::set<std::string> seen;
 for(;input>>token;){if(token.size()>100||!seen.insert(token).second||!std::all_of(token.begin(),token.end(),[](unsigned char c){return std::isalnum(c)||c=='-'||c==':';}))continue;
 std::string key=token,pseudo,media,selector;auto split=key.find(':');while(split!=std::string::npos){auto prefix=key.substr(0,split);key.erase(0,split+1);if(prefix=="hover"||prefix=="focus"||prefix=="active"||prefix=="disabled")pseudo+=":"+prefix;else if(prefix=="sm"||prefix=="md"||prefix=="lg"||prefix=="xl")media="@media(min-width:"+std::string(prefix=="sm"?"640":prefix=="md"?"768":prefix=="lg"?"1024":"1280")+"px){";else{key.clear();break;}split=key.find(':');}
 auto found=utilities().find(key);if(found==utilities().end())continue;
 for(char c:token){if(c==':')selector+='\\';selector+=c;}
 out+=media+":where(."+selector+")"+pseudo+"{"+found->second+"}"+(media.empty()?"":"}");
 }return out;
}
inline std::string visualCss(){return R"CSS(
:where([data-jls-tag="sidebar"]){display:flex;flex-direction:column;gap:8px}:where([data-jls-tag="toolbar"]),:where([data-jls-tag="tabs"]),:where([data-jls-tag="navbar"]),:where([data-jls-tag="breadcrumb"]){display:flex;align-items:center;gap:8px}:where([data-jls-tag="split"]){display:flex;min-width:0}:where([data-jls-tag="scrollArea"]){overflow:auto;min-height:0}:where([data-jls-tag="dashboard"]){display:grid;gap:16px}:where([data-jls-tag="chat"]){display:flex;flex-direction:column;gap:12px;overflow:auto}:where([data-jls-tag="message"]){white-space:pre-wrap;overflow-wrap:anywhere}:where([data-jls-tag="codeBlock"]){white-space:pre;overflow:auto;font-family:Consolas,monospace}:where([data-jls-tag="skeleton"]){background:#272738;min-height:16px;border-radius:8px;animation:jls-u-pulse 1.5s ease-in-out infinite}:where([data-jls-tag="icon"]){display:inline-block;vertical-align:middle;flex-shrink:0}:where([data-jls-tag="thinking"]){animation:jls-u-pulse 1.5s ease-in-out infinite}
@keyframes jls-u-spin{to{transform:rotate(360deg)}}@keyframes jls-u-pulse{50%{opacity:0.45}}@keyframes jls-u-slide{from{transform:translateY(10px);opacity:0}to{transform:translateY(0);opacity:1}}@keyframes jls-u-float{50%{transform:translateY(-6px)}}
)CSS";}
}
