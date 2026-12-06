#pragma once
#include "application/dev/universal_manifest.hpp"
#include "tooling/package/package_artifact.hpp"
#include "tooling/build/native_project_graph.hpp"
#include "application/dev/native_build.hpp"
#include "application/cli/terminal/background_process.hpp"
#include <csignal>
#include <functional>

namespace UniversalBuild {
namespace fs=std::filesystem;
using NativeBuild::Strings;
using NativeBuild::require;
inline fs::path runtimeExecutable(){
#ifdef _WIN32
    std::wstring path(32768,L'\0');
    const auto size=GetModuleFileNameW(nullptr,path.data(),static_cast<DWORD>(path.size()));
    require(size&&size<path.size(),"Runtime nao localizado");
    path.resize(size);
    return fs::path(path);
#else
    return fs::canonical("/proc/self/exe");
#endif
}
inline std::string engineIdentity(){
    const auto exe=runtimeExecutable();
    NativeBuild::Hash h;h.add(jls::packages::sha256File(exe));std::map<std::string,std::string> dlls;for(const auto&e:fs::directory_iterator(exe.parent_path()))if(e.is_regular_file()&&e.path().extension()==".dll")dlls.emplace(e.path().filename().u8string(),jls::packages::sha256File(e.path()));for(const auto&v:dlls){h.add(v.first);h.add(v.second);}return h.str();
}
using Dispatch=std::function<int(const Strings&)>;
struct Options { std::string kind,profile,nativeTarget; bool watch=false,once=false,force=false,status=false,all=false,pwa=false,help=false,independent=false,background=false; Strings paths,native; };
inline Options parse(const Strings& args){
    Options o;for(size_t i=2;i<args.size();++i){const auto& a=args[i];
        if(a=="--help"||a=="-h")o.help=true;
        else if(a=="auto"||a=="--watch")o.watch=true;
        else if(a=="--once")o.once=true;
        else if(a=="--force")o.force=true;
        else if(a=="--status"){o.status=true;o.native.push_back(a);}
        else if(a=="--all"){o.all=true;o.native.push_back(a);}
        else if(a=="--pwa")o.pwa=true;
        else if(a=="--independent")o.independent=true;
        else if(a=="--background")o.background=true;
        else if(a=="disc"||a=="dist"||a=="native"||a=="--disc"||a=="--dist"||a=="--native"){
            auto k=a.rfind("--",0)==0?a.substr(2):a;require(o.kind.empty()||o.kind==k,"Escolha um unico backend");o.kind=k;
        }else if(a=="--project"&&i+1<args.size())o.paths.push_back(args[++i]);
        else if(a=="--profile"&&i+1<args.size()){o.profile=args[++i];o.native.insert(o.native.end(),{a,o.profile});}
        else if(a=="--debug"||a=="--release"||a=="--development"){o.profile=a.substr(2);o.native.push_back(a);}
        else if(a=="--target"&&i+1<args.size()){o.nativeTarget=args[++i];o.native.insert(o.native.end(),{a,o.nativeTarget});}
        else if(a=="--parallel"&&i+1<args.size()){o.native.push_back(a);o.native.push_back(args[++i]);}
        else if(a=="--strict"||a=="--verbose"||a=="--fast-cache"||a=="--verify-cache"||a=="--clean")o.native.push_back(a);
        else throw std::runtime_error("Build: opcao desconhecida ou indisponivel: "+a);
    }
    require(o.profile.empty()||o.profile=="release"||o.profile=="debug"||o.profile=="development","Perfil invalido");
    require(!(o.once&&!o.watch),"--once exige auto ou --watch");
    require(!o.background||(!o.watch||o.once),"--background exige um build unico; use --once com auto");
    require(!o.independent||o.kind.empty()||o.kind=="native","--independent exige o backend nativo");
    return o;
}
inline bool entryFile(const fs::path&p){return fs::is_regular_file(p)&&(p.extension()==".jls"||p.extension()==".jlb");}
inline bool reserved(const fs::path&p){auto n=p.filename().u8string();return n==".git"||n==".jls"||n=="node_modules"||n=="build"||n=="build-native"||n=="disc"||n=="dist"||n==".jls-wasm-stage"||n==".jls-dist-stage"||n.rfind(".jls-runner",0)==0||n.rfind("dist_backup_",0)==0;}
struct Project {fs::path root,entry; std::string kind,profile; bool pwa=false,independent=false; std::optional<UniversalManifest::Config> config; std::optional<JlsProjectManifest> legacy;};
inline std::optional<Project> discover(const fs::path&input,const Options&o,bool explicitPath){
    require(fs::exists(input),"Caminho inexistente: "+input.u8string());auto selected=fs::canonical(input);const bool file=fs::is_regular_file(selected);
    require(!file||entryFile(selected),"Selecione diretorio ou arquivo .jls/.jlb");auto dir=file?selected.parent_path():selected;
    auto root=dir;std::optional<UniversalManifest::Config> cfg;std::optional<JlsProjectManifest> legacy;bool imported=false,recipe=false;
    // Never infer a parent project from an arbitrary directory. Explicit source subpaths can select their owning project.
    for(auto p=dir;;p=p.parent_path()){
        auto rel=dir.lexically_relative(p);bool sourceSub=p==dir||(explicitPath&&!rel.empty()&&*rel.begin()=="src");
        auto c=sourceSub?UniversalManifest::load(p):std::optional<UniversalManifest::Config>{};bool n=sourceSub&&fs::is_regular_file(p/"jls-native-build.plan");bool l=sourceSub&&fs::is_regular_file(p/"jls.project");
        const bool r=sourceSub&&NativeBuild::hasProjectRecipe(p);
        if(sourceSub&&(c||l||n||r)){root=p;cfg=c;imported=n;recipe=r;if(l&&!c)legacy=ProjectManifest::load(p/"jls.project");break;}
        if(!explicitPath||p==p.root_path())break;
    }
    Project p;p.root=root;p.config=cfg;p.legacy=legacy;p.kind=o.independent?"native":o.kind.empty()?(cfg?cfg->kind:((imported||recipe)&&!file?"native":"disc")):o.kind;
    p.profile=o.profile.empty()?(cfg?cfg->profile:"release"):o.profile;p.pwa=o.pwa||(cfg&&cfg->pwa);
    if(p.kind=="native"){
        p.independent=o.independent||!imported;
#ifdef _WIN32
        if(recipe&&(o.all||o.nativeTarget=="all"||o.nativeTarget=="jlshell"||o.nativeTarget=="jls_sqlite"||(o.watch&&!o.once)))
            p.independent=true;
#endif
        require(p.independent?recipe:imported,"Receita ou plano nativo ausente nesta raiz: "+root.u8string());
        require(!file,"Build nativo exige um diretorio");require(!p.pwa,"PWA exige DIST");return p;
    }
    if(file)p.entry=selected;
    else if(cfg)p.entry=root/cfg->manifest.entry;
    else if(legacy)p.entry=root/legacy->entry;
    else if(entryFile(root/"app.jls"))p.entry=root/"app.jls";
    else {std::vector<fs::path> choices;for(const auto&e:fs::directory_iterator(root))if(entryFile(e.path()))choices.push_back(e.path());if(choices.empty())return {};require(choices.size()==1,"Entradas ambiguas; selecione um .jls ou defina jlscript.entry");p.entry=choices.front();}
    require(entryFile(p.entry)&&UniversalManifest::inside(root,p.entry),"Entrada ausente ou fora do projeto: "+p.entry.u8string());p.entry=fs::canonical(p.entry);
    require(fs::file_size(p.entry)>0,"Entrada vazia: "+p.entry.u8string());if(p.entry.extension()==".jls"){auto text=jls::packages::readText(p.entry,16*1024*1024);require(text.find_first_not_of(" \t\r\n")!=std::string::npos,"Entrada vazia: "+p.entry.u8string());}
    require(p.kind!="dist"||p.profile=="release","DIST WASM ainda nao suporta perfis debug/development");
    require(p.kind!="disc"||p.profile!="development","DISC ainda nao suporta perfil development; use debug ou release");
    require(!cfg || cfg->platform.empty() || cfg->platform == (p.kind == "dist" ? "wasm" : "windows-x64"),
            "Plataforma do package.json incompativel com " + p.kind);
    require(p.kind=="dist"||!p.pwa,"PWA exige DIST");return p;
}
inline bool linkLike(const fs::path&p){if(fs::is_symlink(fs::symlink_status(p)))return true;
#ifdef _WIN32
    auto a=GetFileAttributesW(p.c_str());return a!=INVALID_FILE_ATTRIBUTES&&(a&FILE_ATTRIBUTE_REPARSE_POINT);
#else
    return false;
#endif
}
inline std::string treeHash(const fs::path&root,bool inputs){
    std::map<std::string,std::string> files;for(auto it=fs::recursive_directory_iterator(root);it!=fs::recursive_directory_iterator();++it){
        const auto p=it->path();if(linkLike(p)){if(inputs){it.disable_recursion_pending();continue;}throw std::runtime_error("Link na distribuicao: "+p.u8string());}
        if(inputs&&reserved(p)){it.disable_recursion_pending();continue;}
        if(it->is_regular_file())files.emplace(p.lexically_relative(root).generic_u8string(),jls::packages::sha256File(p));
    }NativeBuild::Hash h;for(auto&kv:files){h.add(kv.first);h.add(kv.second);}return h.str();
}
inline std::string sourceHash(const Project&p){NativeBuild::Hash h;h.add(treeHash(p.root,true));auto pkgs=p.root/".jls"/"packages";if(fs::is_directory(pkgs)){require(!linkLike(p.root/".jls")&&!linkLike(pkgs),"Pasta de pacotes insegura");h.add(treeHash(pkgs,false));}h.add(p.kind);h.add(p.profile);h.add(p.entry.u8string());h.add(p.pwa?"pwa":"normal");return h.str();}
inline bool validOutput(const fs::path& out,const std::string& kind);
inline std::string watchSignature(const Project& project)
{
    if (project.kind != "native") {
        const auto output = project.root / project.kind;
        return sourceHash(project) + (validOutput(output, project.kind) ? treeHash(output, false) : "missing");
    }
    NativeBuild::Hash hash;
    for (const auto* path : {"src", "installer/icons", "installer/windows", "third_party"}) {
        const auto dir = project.root / path;
        if (fs::is_directory(dir))
            hash.add(treeHash(dir, true));
    }
    hash.add(NativeBuild::fingerprint(project.root / "installer/version.json", true));
    return hash.str();
}
inline bool validOutput(const fs::path&out,const std::string&kind){if(!fs::is_directory(out)||linkLike(out))return false;if(kind=="dist")return fs::is_regular_file(out/"index.html")&&fs::is_regular_file(out/"manifest.json")&&fs::is_regular_file(out/"example.wasm");for(const auto&e:fs::recursive_directory_iterator(out)){if(linkLike(e.path()))return false;if(e.is_regular_file()&&e.path().extension()==".exe"){auto manifest=e.path();manifest+=".build.json";if(fs::is_regular_file(manifest))return true;}}return false;}
inline void ensureOwned(const fs::path&out,const std::string&kind){if(!fs::exists(out)&&!linkLike(out))return;require(!linkLike(out)&&fs::is_directory(out),"Destino inseguro: "+out.u8string());if(kind=="dist")require(fs::is_regular_file(out/"index.html")&&fs::is_regular_file(out/"manifest.json")&&(fs::is_regular_file(out/"build-report.json")||fs::is_regular_file(out/"app.json")),"DIST existente nao reconhecido; preserve manualmente");else {require(validOutput(out,kind),"DISC existente nao reconhecido; preserve manualmente");size_t count=0;for(const auto&e:fs::recursive_directory_iterator(out)){require(!linkLike(e.path()),"Link na distribuicao existente");if(e.is_regular_file()&&e.path().extension()==".exe"){auto m=e.path();m+=".build.json";if(fs::is_regular_file(m))++count;}}require(count==1,"DISC contem varios aplicativos; preserve manualmente antes de substituir");}}
inline void safeStateDir(const fs::path&p){require(!linkLike(p),"Estado do build nao pode ser link: "+p.u8string());fs::create_directories(p);require(!linkLike(p),"Estado do build inseguro");}
inline int buildApp(const Project&p,const Options&o,const Dispatch& dispatch,const std::string& engineId){
    auto base=p.root/".jls", state=base/"universal-build";safeStateDir(base);safeStateDir(state);NativeBuild::Lock lock(state/"lock");
    auto out=p.root/p.kind;auto backup=state/(p.kind+".previous");auto stamp=state/(p.kind+".state");
    require(!fs::exists(backup)&&!linkLike(backup),"Backup anterior presente: "+backup.u8string()+"; confira antes de continuar");require(!linkLike(stamp),"Estado inseguro");
    auto sig=sourceHash(p)+" "+engineId;bool ok=validOutput(out,p.kind);bool same=ok&&NativeBuild::read(stamp)==sig+" "+treeHash(out,false)+"\n";
    std::cout<<"[PROJECT] "<<p.root.u8string()<<" | "<<p.kind<<" | "<<p.profile<<'\n';
    if(o.status){std::cout<<(same?"[CACHE] Atualizado\n":"[PENDENTE] Build necessario\n");return 0;}
    if(same&&!o.force){std::cout<<"[CACHE] Sem mudancas; distribuicao preservada\n";return 0;}
    ensureOwned(out,p.kind);bool moved=false;
    if(fs::exists(out)){fs::rename(out,backup);moved=true;}
    try{NativeBuild::Scope cwd(p.root);JlsProjectManifest m=p.config?p.config->manifest:(p.legacy?*p.legacy:JlsProjectManifest{});m.root=p.root;m.entry=p.entry.lexically_relative(p.root);if(m.name.empty())m.name=p.entry.stem().u8string();UniversalManifest::Active active(m);Strings a{p.kind,p.entry.u8string()};if(p.kind=="dist"){a.insert(a.end(),{"--target","wasm"});if(p.pwa)a.push_back("--pwa");}else a.insert(a.end(),{"--target","windows-x64",p.profile=="debug"?"--debug":"--release"});
        require(dispatch(a)==0,"Backend "+p.kind+" falhou");require(validOutput(out,p.kind),"Artefato ausente/invalido");
        if(p.config){auto metadata=out/"jls-app.json";NativeBuild::write(metadata,UniversalManifest::metadata(*p.config,m.entry,p.kind,p.profile));}
        require(sourceHash(p)+" "+engineId==sig,"Fontes mudaram durante o build; tente novamente");
        NativeBuild::write(stamp,sig+" "+treeHash(out,false)+"\n");
    }catch(...){std::error_code ec;fs::remove_all(out,ec);if(moved){ec.clear();fs::rename(backup,out,ec);if(ec)std::cerr<<"[RECOVERY] Backup preservado em "<<backup.u8string()<<'\n';}throw;}
    if(moved){std::error_code ec;fs::remove_all(backup,ec);if(ec)std::cerr<<"[RECOVERY] Backup mantido: "<<backup.u8string()<<'\n';}
    std::cout<<"[OK] "<<out.u8string()<<'\n';return 0;
}
inline volatile std::sig_atomic_t stop=0;
inline void onSignal(int){stop=1;}
inline int launchBackground(const Strings& args)
{
#ifdef _WIN32
    auto child = args;
    child.erase(std::remove(child.begin(), child.end(), "--background"), child.end());
    child.insert(child.begin(), "--no-color");
    const auto name = "jls-build-" + std::to_string(GetCurrentProcessId()) + "-" +
                      std::to_string(GetTickCount64()) + ".log";
    const auto log = fs::temp_directory_path() / fs::u8path(name);
    const auto pid = BackgroundProcess::launchLogged(runtimeExecutable().u8string(), child, log);
    std::cout << "[BACKGROUND] PID " << pid << " | Log: " << log.u8string() << '\n';
    return 0;
#else
    (void)args;
    throw std::runtime_error("--background disponivel no Windows; use o gerenciador de processos do seu shell.");
#endif
}
inline int execute(const Strings&args,const Dispatch&dispatch,bool color,const std::string&engineId){try{
    auto o=parse(args);if(o.help){std::cout<<"jls run build [--disc|--dist|--native] [auto [disc|dist] [--once]] [--project PATH] [--all] [--force] [--status] [--background]\nNative: --independent --target jls|jlshell|jls_sqlite --parallel auto|N --strict --profile release|debug|development --fast-cache\n";return 0;}
    std::vector<fs::path> paths;if(o.paths.empty())paths.push_back(fs::current_path());else for(auto&s:o.paths)paths.push_back(fs::absolute(fs::u8path(s)));
    auto select=[&](){std::vector<Project> projects;std::set<std::string> seen;auto add=[&](Project p){auto id=NativeBuild::key(p.root)+"|"+p.kind;require(seen.insert(id).second,"Projetos repetidos ou entradas conflitantes na mesma raiz");projects.push_back(std::move(p));};
        for(auto&path:paths){auto p=discover(path,o,!o.paths.empty());if(p)add(*p);else if(o.all&&fs::is_directory(path)){for(const auto&e:fs::directory_iterator(path))if(e.is_directory()&&!reserved(e.path())&&!linkLike(e.path())){auto q=discover(e.path(),o,false);if(q)add(*q);}}else if(!o.paths.empty())throw std::runtime_error("Nenhum projeto compilavel em "+path.u8string());}return projects;};
    auto projects=select();if(projects.empty()){std::cout<<"[INFO] Nenhum projeto compilavel neste diretorio. Nenhuma alteracao.\n";return 0;}
    if(o.background)return launchBackground(args);
    auto run=[&](const Project&p){if(p.kind=="native"){require(!o.force,"Native: use --clean para recompilar");NativeBuild::Scope cwd(p.root);Strings a{"run","build"};a.insert(a.end(),o.native.begin(),o.native.end());if(o.profile.empty()&&p.profile!="release")a.insert(a.end(),{"--profile",p.profile});if(p.independent)return NativeBuild::execute(a,color,[&](const auto& target,const auto& profile){return NativeBuild::projectGraph(p.root,target,profile);});return NativeBuild::execute(a,color);}for(auto&a:o.native)require(a=="--status"||a=="--strict"||a=="--all"||a=="--debug"||a=="--release"||a=="--development"||a=="--profile"||a==o.profile,"Opcao exclusiva do motor nativo: "+a);return buildApp(p,o,dispatch,engineId);};
    int rc=0;if(!o.watch||o.once||o.status){for(const auto&p:projects)rc=std::max(rc,run(p));return rc;}
    // Foreground watcher; serial builds preserve cwd and avoid competing linkers.
    for(const auto&p:projects)require(p.kind!="native"||p.independent,"Watch do plano importado indisponivel; use --independent ou auto --once");
    stop=0;auto previous=std::signal(SIGINT,onSignal);struct Restore{decltype(previous) fn;~Restore(){std::signal(SIGINT,fn);}} restore{previous};
    std::cout<<"[AUTO] Monitorando; Ctrl+C encerra. Alteracoes agrupadas por estabilidade de conteudo.\n";
    std::map<std::string,std::string> attempted,candidate;while(!stop){try{projects=select();for(auto&p:projects){if(stop)break;auto id=NativeBuild::key(p.root)+"|"+p.kind;auto sig=watchSignature(p);if(candidate[id]!=sig){candidate[id]=sig;continue;}if(attempted[id]==sig)continue;attempted[id]=sig;try{if(run(p)==0&&p.kind!="native")attempted[id]=candidate[id]=watchSignature(p);}catch(const std::exception&e){std::cerr<<"[AUTO] "<<e.what()<<'\n';}}}catch(const std::exception&e){std::cerr<<"[AUTO] "<<e.what()<<'\n';}for(int i=0;i<10&&!stop;++i)std::this_thread::sleep_for(std::chrono::milliseconds(100));}return 0;
}catch(const std::exception&e){std::cerr<<"[BUILD] "<<e.what()<<'\n';return 1;}}
}
