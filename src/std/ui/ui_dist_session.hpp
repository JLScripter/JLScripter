#pragma once
#include <filesystem>
#include <stdexcept>
#include <string>
#include <map>
#include <fstream>
namespace UIWeb {
extern thread_local std::filesystem::path distOutput;
extern thread_local bool distCaptured;
extern thread_local bool distPretty;
extern thread_local std::filesystem::path distSourceRoot;
extern thread_local std::map<std::string,std::string> distSources;
inline void captureSource(const std::filesystem::path& path, const std::string& source) {
 if(distSourceRoot.empty()) return;
 namespace fs=std::filesystem;
 auto rel=fs::canonical(path).lexically_relative(distSourceRoot);
 if(rel.empty() || rel.is_absolute() || *rel.begin()==".." || rel.extension()!=".jls")
  throw std::runtime_error("DIST source: import fora da raiz do projeto");
 auto key=rel.generic_u8string();
 if(distSources.count(key)) return;
 size_t total=source.size(); for(const auto& item:distSources) total+=item.second.size();
 if(total>16*1024*1024 || distSources.size()>=512) throw std::runtime_error("DIST source: limite de fontes excedido");
 distSources.emplace(key,source);
}
struct DistSession {
 explicit DistSession(const std::filesystem::path& path) {
  if(!distOutput.empty()) throw std::runtime_error("DIST: sessao aninhada");
  distOutput=path; distCaptured=false;
 }
 ~DistSession(){distOutput.clear();distCaptured=false;distPretty=true;distSourceRoot.clear();distSources.clear();}
 DistSession(const DistSession&)=delete;
};
}
