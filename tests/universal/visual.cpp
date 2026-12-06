#include "std/universal/visual.hpp"
#include "std/style/style_schema.hpp"
#include "std/ui/ui_schema.hpp"
#include <cassert>
#include <iostream>
int main(){
 using namespace jls::universal;
 assert(icons().size()>=50);
 assert(utilities().size()>=900);
 auto svg=iconSvg("play","#fff");assert(svg.find("<path")!=std::string::npos);
 auto uri=svgData(svg);assert(uri.rfind("data:image/svg+xml;base64,",0)==0);assert((uri.size()-26)%4==0);
 bool rejected=false;try{iconSvg("play","<script>");}catch(...){rejected=true;}assert(rejected);
 rejected=false;try{iconSvg("missing");}catch(...){rejected=true;}assert(rejected);
 auto css=utilityCss("p-6 flex bg-purple-600 hover:scale-105 md:grid-cols-2");
 assert(css.find("padding:24px")!=std::string::npos);assert(css.find("display:flex")!=std::string::npos);
 assert(css.find("#9333ea")!=std::string::npos);assert(css.find("\\:scale-105")!=std::string::npos);assert(css.find("@media(min-width:768px)")!=std::string::npos);
 assert(utilityCss("x{color:red} hover:unknown").empty());
 auto p=StyleSchema::resolve("text-wrap");assert(p.canonical=="textWrap" && !p.nativeSupported);
 assert(StyleSchema::resolve("width").canonical=="largura");assert(StyleSchema::resolve("gridAutoRows").canonical==StyleSchema::resolve("autoRows").canonical);
 assert(UIElements::webTagName("icon")=="img");assert(UIElements::webTagName("sidebar")=="aside");assert(UIElements::attribute("icon","name")==UIElements::AttributeKind::Text);
 rejected=false;try{UIElements::attribute("button","onclick");}catch(...){rejected=true;}assert(rejected);
 std::cout<<"PASS icons="<<icons().size()<<" utility_classes="<<utilities().size()<<" style_names="<<StyleSchema::propertiesForContext("ui").size()<<" elements="<<UIElements::names().size()<<"\n";
}
