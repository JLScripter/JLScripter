#include "std/ui/ui_dist_format.hpp"
#include <cassert>
int main(){
    const std::string css=".a{content:\"a;{b}\";background:url(data:image/png;base64,abc);color:red}";
    auto f=DistFormat::css(css,true);
    assert(f.find("content: \"a;{b}\"")!=std::string::npos);
    assert(f.find("url(data:image/png;base64,abc)")!=std::string::npos);
    assert(f.find("\n    color: red;\n}")!=std::string::npos);
    assert(DistFormat::css(css,false)==css);
    assert(DistFormat::css("@media (min-width: 2px){.a{color:red}}",true)=="@media (min-width: 2px) {\n    .a {\n        color: red;\n    }\n}\n");
    assert(DistFormat::css(".a{/* x;{} */color:red}",true).find("/* x;{} */")!=std::string::npos);
    assert(DistFormat::css(".a{--x:{a:b};}",true)==".a{--x:{a:b};}");
}
