#include "tooling/build/native_project_graph.hpp"

#include "tooling/package/package_artifact.hpp"
#include "tooling/package/package_metadata.hpp"
#include "application/dev/native_build.hpp"

namespace NativeBuild {
bool hasProjectRecipe(const fs::path& root)
{
    return fs::is_regular_file(root / "src/tooling/build/jlshell-sources.txt") &&
           fs::is_regular_file(root / "src/main.cpp") &&
           fs::is_regular_file(root / "installer/version.json");
}

#ifdef _WIN32
namespace {
const fs::path shellMain = "src/application/cli/terminal/standalone_main.cpp";

void ensureDirectory(const fs::path& directory)
{
    if (fs::exists(directory)) {
        const auto attributes = GetFileAttributesW(directory.c_str());
        require(attributes != INVALID_FILE_ATTRIBUTES &&
                !(attributes & FILE_ATTRIBUTE_REPARSE_POINT) && fs::is_directory(directory),
                "Diretorio de build inseguro: " + directory.u8string());
    } else {
        fs::create_directory(directory);
    }
}

fs::path tool(const fs::path& bin, const char* name)
{
    const auto path = bin / name;
    require(fs::is_regular_file(path), "Ferramenta UCRT64 ausente: " + path.u8string());
    return path;
}

std::string argument(const fs::path& path)
{
    return path.generic_u8string();
}

void writeChanged(const fs::path& file, const std::string& content)
{
    if (!fs::is_regular_file(file) || read(file) != content)
        atomicState(file, content);
}

void configure(const fs::path& input, const fs::path& output,
               const std::map<std::string, std::string>& values)
{
    const auto source = jls::packages::readText(input);
    const std::regex placeholder("@([A-Z_]+)@");
    std::string result;
    std::size_t end = 0;
    for (std::sregex_iterator it(source.begin(), source.end(), placeholder), last; it != last; ++it) {
        const auto name = (*it)[1].str();
        const auto found = values.find(name);
        require(found != values.end(), "Metadado sem valor: " + name + " em " + input.u8string());
        result.append(source, end, it->position() - end);
        result += found->second;
        end = it->position() + it->length();
    }
    result.append(source, end, source.size() - end);
    writeChanged(output, result);
}

std::string literal(const std::string& value)
{
    std::string out;
    for (const auto c : value) {
        require(static_cast<unsigned char>(c) >= 32, "Metadado contem caractere de controle");
        if (c == '"' || c == '\\')
            out += '\\';
        out += c;
    }
    return out;
}

std::map<std::string, std::string> versionFields(const fs::path& root, const std::string& profile)
{
    using namespace jls::packages;
    JsonDocument metadata(readText(root / "installer/version.json"));
    const auto version = textField(metadata.value, "version", true);
    const auto build = field(metadata.value, "build");
    std::smatch parts;
    require(std::regex_match(version, parts, std::regex(R"((\d{1,5})\.(\d{1,5})\.(\d{1,5}))")) &&
            build.tipo == ValueType::NUMBER && build.numero >= 0 && build.numero <= 65535 &&
            static_cast<unsigned>(build.numero) == build.numero,
            "Versao ou build invalido em installer/version.json");

    const auto buildType = profile == "release" ? "Release" : profile == "debug" ? "Debug" : "Development";
    const auto icon = literal(argument(root / "installer/icons/jlscript.ico"));
    for (int i = 1; i <= 3; ++i)
        require(std::stoul(parts[i].str()) <= 65535, "Componente da versao excede o limite do Windows");
    return {
        {"JLS_VERSION", version}, {"JLS_VERSION_MAJOR", parts[1]}, {"JLS_VERSION_MINOR", parts[2]},
        {"JLS_VERSION_PATCH", parts[3]}, {"JLS_BUILD", std::to_string(static_cast<unsigned>(build.numero))},
        {"JLS_BUILD_TYPE", buildType}, {"JLS_ARCH", "x64"},
        {"JLS_PUBLISHER", literal(textField(metadata.value, "publisher", true))},
        {"JLS_WEBSITE", literal(textField(metadata.value, "website", true))},
        {"JLS_REPOSITORY", literal(textField(metadata.value, "repository", true))},
        {"JLS_UPDATE_MANIFEST_URL", literal(textField(metadata.value, "updateManifest", true))},
        {"CMAKE_CURRENT_SOURCE_DIR", literal(argument(root))}, {"JLSHELL_WINDOWS_ICON", icon}
    };
}

void append(Strings& into, const Strings& other)
{
    into.insert(into.end(), other.begin(), other.end());
}

std::string gccResponse(const Strings& args)
{
    std::string result;
    for (const auto& arg : args)
        result += "\"" + literal(arg) + "\"\n";
    return result;
}

void execTask(Plan& plan, const std::string& rule, const fs::path& executable,
              const Strings& args, const fs::path& output, Strings inputs = {},
              const fs::path& deps = {}, const std::string& operation = "exec")
{
    Strings recipe{argument(output), argument(executable)};
    append(recipe, args);
    inputs.push_back(argument(executable));
    plan.tasks.push_back({rule, utilityCommand(operation, recipe), false, {argument(output)},
                          std::move(inputs), {}, {}, {}, argument(deps)});
}

void copyTask(Plan& plan, const fs::path& source, const fs::path& destination)
{
    const auto to = argument(destination);
    const auto from = argument(source);
    plan.tasks.push_back({"COPY", utilityCommand("copy_if_different", {".", from, to}),
                          false, {to}, {from}, {}, {}, {}, {}});
}

void verifyWebView(const fs::path& sdk)
{
    using namespace jls::packages;
    JsonDocument doc(readText(sdk / "sdk-manifest.json"));
    const auto files = field(doc.value, "files");
    for (const auto* path : {"build/native/include/WebView2.h", "build/native/x64/WebView2Loader.dll"}) {
        const auto expected = textField(files, path, true);
        require(sha256File(sdk / path) == expected, std::string("SDK WebView2 alterado: ") + path);
    }
}

const Strings windowsLibraries{
    "winhttp", "wininet", "bcrypt", "wintrust", "crypt32", "advapi32", "winmm", "ws2_32",
    "iphlpapi", "psapi", "shell32", "user32", "gdi32", "comctl32", "ole32",
    "oleaut32", "uuid", "comdlg32", "winspool", "kernel32"
};
}
#endif

Plan projectGraph(const fs::path& root, const std::string& target, const std::string& profile)
{
    require(hasProjectRecipe(root), "Receita independente do JLScript nao encontrada");
    require(target == "jls" || target == "jlshell" || target == "jls_sqlite" || target == "all",
            "Alvo nativo desconhecido: " + target + ". Use jls, jlshell, jls_sqlite ou all.");
#ifndef _WIN32
    (void)profile;
    throw std::runtime_error("Receita independente disponivel para Windows x64/UCRT64. Use CMake nesta plataforma.");
#else
    require(profile == "release" || profile == "debug" || profile == "development", "Perfil invalido");
    const bool buildRuntime = target == "all" || target == "jls";
    const bool buildShell = target == "all" || target == "jlshell";
    const bool buildSqlite = buildRuntime || target == "jls_sqlite";
    const wchar_t* configured = _wgetenv(L"JLS_NATIVE_TOOLCHAIN");
    const auto compiler = configured && *configured
        ? (fs::path(configured) / "g++.exe").u8string()
        : ExternalProcess::localizar({"g++.exe"});
    require(!compiler.empty(), "Configure JLS_NATIVE_TOOLCHAIN com a pasta bin do MSYS2 UCRT64.");
    const auto bin = fs::canonical(fs::u8path(compiler)).parent_path();
    const auto cxx = tool(bin, "g++.exe");
    const auto platform = ExternalProcess::executar(cxx.u8string(), {"-dumpmachine"});
    require(platform.iniciado && platform.exitCode == 0 &&
            platform.stdoutText.find("x86_64-w64-mingw32") == 0 &&
            fs::is_regular_file(bin.parent_path() / "lib/libucrt.a"),
            "A receita Windows requer o compilador x64 do MSYS2 UCRT64.");

    const auto base = root / "build-native";
    ensureDirectory(base);
    Plan plan;
    plan.root = root;
    plan.build = base / profile;
    plan.target = target;
    plan.toolchainBin = bin;
    ensureDirectory(plan.build);
    const auto state = plan.build / ".jls-native";
    ensureDirectory(state);
    // Prepare mutable files under the same lock as the executor.
    plan.prepare = [=](Plan& next) {
        const auto generated = next.build / "generated";
        ensureDirectory(generated);
        const auto fields = versionFields(root, profile);
        configure(root / "src/application/cli/jls_version.hpp.in", generated / "jls_version.hpp", fields);

        Strings flags{"-std=c++17", "-Wall", "-Wextra", "-Wpedantic", "-pthread", "-I", argument(root / "src"),
                      "-I", argument(generated)};
        if (profile == "release")
            append(flags, {"-O2", "-DNDEBUG"});
        else if (profile == "debug")
            append(flags, {"-O0", "-g", "-D_DEBUG"});
        else
            append(flags, {"-Og", "-g"});

        const auto sqlite = root / "third_party/sqlite/sqlite-amalgamation-3530400";
        const fs::path archive = "jls_sqlite.a";
        if (buildSqlite) {
            const fs::path object = "obj/sqlite/sqlite3.c.o";
            const fs::path deps = "obj/sqlite/sqlite3.c.d";
            execTask(next, "C_COMPILER", tool(bin, "gcc.exe"),
                {"-O2", "-DSQLITE_THREADSAFE=1", "-DSQLITE_OMIT_LOAD_EXTENSION",
                 "-Wno-stringop-overread", "-MMD", "-MF", argument(deps),
                 "-c", argument(sqlite / "sqlite3.c"), "-o", argument(object)},
                object, {argument(sqlite / "sqlite3.c")}, deps);
            const auto ar = tool(bin, "ar.exe");
            next.tasks.push_back({"ARCHIVE", utilityCommand("archive",
                {argument(archive), "", argument(ar), "rcs", argument(object)}),
                false, {argument(archive)}, {argument(object), argument(ar)}, {}, {}, {}, {}});
        }

        auto linkTarget = [&](const std::string& name, const Strings& sources, const Strings& compileFlags,
                              Strings linkerOptions, const Strings& libraries, const Strings& extraInputs) {
            Strings objects;
            const auto objdir = fs::path("obj") / name;
            for (const auto& source : sources) {
                const auto object = argument(objdir / fs::u8path(source)) + ".o";
                const auto deps = argument(objdir / fs::u8path(source)) + ".d";
                const auto input = argument(root / fs::u8path(source));
                auto args = compileFlags;
                append(args, {"-MMD", "-MF", deps, "-c", input, "-o", object});
                execTask(next, "CXX_COMPILER", cxx, args, fs::u8path(object), {input}, fs::u8path(deps));
                objects.push_back(object);
            }
            const auto rc = generated / (name + "-version.rc");
            const auto res = objdir / "version.rc.o";
            const auto icon = root / "installer/icons/jlscript.ico";
            configure(root / ("installer/windows/" + name + "-version.rc.in"), rc, fields);
            Strings resourceArgs{"--use-temp-file", "-i", argument(rc), "-o", argument(res), "-O", "coff"};
            if (profile == "debug")
                resourceArgs.push_back("-D_DEBUG");
            execTask(next, "RESOURCE", tool(bin, "windres.exe"), resourceArgs,
                     res, {argument(rc), argument(icon)});
            objects.push_back(argument(res));

            const auto exe = name + ".exe";
            const auto rsp = generated / (name + ".rsp");
            Strings args = objects;
            append(args, linkerOptions);
            for (const auto& lib : libraries)
                args.push_back("-l" + lib);
            append(args, {"-o", exe + ".jls-link.exe"});
            writeChanged(rsp, gccResponse(args));
            append(objects, extraInputs);
            objects.push_back(argument(rsp));
            execTask(next, "EXECUTABLE_LINKER", cxx, {"@" + argument(rsp)}, fs::u8path(exe),
                     objects, {}, "publish");
        };

        if (buildRuntime) {
            const auto snapshot = root / "src/tooling/language/generated/native_completion.hpp";
            writeChanged(generated / "native_completion.hpp", jls::packages::readText(snapshot, 32 * 1024 * 1024));
            const auto sdk = root / "third_party/webview2";
            verifyWebView(sdk);
            Strings compileFlags = flags;
            append(compileFlags, {"-fstack-protector-strong", "-DJLS_HAVE_WEBVIEW2=1", "-I", argument(sqlite),
                                  "-isystem", argument(root / "third_party/stb"),
                                  "-isystem", argument(sdk / "build/native/include")});
            Strings sources;
            std::vector<fs::path> unused;
            collect(root, root / "src", sources, unused);
            sources.erase(std::remove(sources.begin(), sources.end(), argument(shellMain)), sources.end());
            std::sort(sources.begin(), sources.end());
            const auto libdir = bin.parent_path() / "lib";
            Strings linkOptions{argument(archive), "-pthread", "-Wl,--dynamicbase,--nxcompat,--high-entropy-va"};
            Strings linkInputs{argument(archive)};
            for (const auto* dependency : {"crypto", "archive", "z", "curl"}) {
                auto lib = libdir / (std::string("lib") + dependency + ".dll.a");
                require(fs::is_regular_file(lib), "Biblioteca UCRT64 ausente: " + lib.u8string());
                linkOptions.push_back(argument(lib));
                linkInputs.push_back(argument(lib));
            }
            linkTarget("jls", sources, compileFlags, linkOptions, windowsLibraries, linkInputs);
            const auto linker = next.tasks.size() - 1;
            auto bundle = [&](const fs::path& source, const fs::path& output) {
                copyTask(next, source, output);
                next.tasks[linker].order.push_back(argument(output));
            };
            std::istringstream dlls(jls::packages::readText(root / "installer/windows/runtime-dlls.txt"));
            std::set<std::string> supplied;
            for (std::string dll; dlls >> dll;) {
                const auto name = fs::u8path(dll);
                require(name.filename() == name && name.extension() == ".dll" && supplied.insert(dll).second,
                        "DLL invalida na lista de distribuicao: " + dll);
                bundle(tool(bin, dll.c_str()), name);
            }
            require(!supplied.empty(), "Lista de DLLs do runtime vazia");
            bundle(sdk / "build/native/x64/WebView2Loader.dll", "WebView2Loader.dll");
            bundle(sdk / "LICENSE.txt", "WebView2-LICENSE.txt");
        }
        if (buildShell) {
            Strings sources;
            std::istringstream list(jls::packages::readText(root / "src/tooling/build/jlshell-sources.txt"));
            for (std::string source; list >> source;) {
                require(source.rfind("src/", 0) == 0 && source.find("..") == std::string::npos &&
                        fs::is_regular_file(root / fs::u8path(source)),
                        "Fonte invalida para JLShell: " + source);
                sources.push_back(std::move(source));
            }
            require(!sources.empty(), "Lista de fontes do JLShell vazia");
            sources.insert(sources.begin(), argument(shellMain));
            linkTarget("jlshell", sources, flags, {"-static", "-pthread"}, {"shell32", "advapi32"}, {});
        }
    };
    return plan;
#endif
}
}
