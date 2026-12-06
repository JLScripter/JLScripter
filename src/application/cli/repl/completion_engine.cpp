#include "application/cli/repl/completion_engine.hpp"
#include <algorithm>
#include <cctype>

namespace jls::repl
{
    namespace
    {
        bool identifier(unsigned char ch) { return std::isalnum(ch) || ch == '_' || ch == '.' || ch == '#' || ch >= 128; }
        unsigned distance(const std::string& a,const std::string& b) {
            std::vector<unsigned> row(b.size()+1);for(unsigned i=0;i<row.size();++i)row[i]=i;
            for(unsigned i=0;i<a.size();++i){unsigned previous=row[0]++;for(unsigned j=0;j<b.size();++j){unsigned old=row[j+1];row[j+1]=std::min({row[j+1]+1,row[j]+1,previous+(a[i]!=b[j])});previous=old;}}return row.back();
        }
    }
    CompletionEngine::CompletionEngine(RuntimeCandidates candidates, std::vector<std::string> names, PackageCandidates localPackages,
                                       std::vector<CliCommand> entries, std::vector<std::string> recent, KindProvider classifier)
        : runtime(std::move(candidates)), packages(std::move(localPackages)), commands(std::move(names)),
          metadata(std::move(entries)), history(std::move(recent)), kind(std::move(classifier)) {}
    CompletionResult CompletionEngine::classify(CompletionResult result, const std::string& prefix)
    {
        const auto entryFor = [&](const std::string& name) -> const CliCommand* {
            for(const auto& entry:metadata)
                if(entry.name==name || entry.name=="jls "+name || std::find(entry.aliases.begin(),entry.aliases.end(),name)!=entry.aliases.end())return &entry;
            return nullptr;
        };
        const auto frequency = [&](const std::string& name) {
            return std::count_if(history.begin(),history.end(),[&](const auto& line){return line==name || line.rfind(name+" ",0)==0;});
        };
        std::sort(result.candidates.begin(),result.candidates.end());
        result.candidates.erase(std::unique(result.candidates.begin(),result.candidates.end()),result.candidates.end());
        std::stable_sort(result.candidates.begin(),result.candidates.end(),[&](const auto& a,const auto& b){
            if((a==prefix)!=(b==prefix))return a==prefix;
            const auto fa=frequency(a),fb=frequency(b);if(fa!=fb)return fa>fb;
            const auto* ea=entryFor(a);const auto* eb=entryFor(b);
            const auto ca=ea?ea->category:"Codigo",cb=eb?eb->category:"Codigo";
            return ca!=cb?ca<cb:a<b;
        });
        for(const auto& candidate:result.candidates) {
            const auto* entry=entryFor(candidate);
            const auto type=entry?"Command":kind?kind(candidate):candidate.front()=='#'?"Module":"Symbol";
            const auto category=entry?entry->category:"Codigo";
            result.kinds.push_back(type);result.categories.push_back(category);
            result.labels.push_back(candidate+"  "+(entry?entry->description:"["+std::string(category)+"]")+
                (entry && entry->deprecated?" (deprecated)":"")+(entry && entry->experimental?" (experimental)":""));
        }
        return result;
    }
    CompletionResult CompletionEngine::completePath(const std::string &source, std::size_t cursor, std::size_t start)
    {
        CompletionResult result{start, cursor, {}};
        const bool quoted = start < source.size() && (source[start] == '"' || source[start] == '\'');
        const char quote = quoted ? source[start] : '"';
        if (quoted)
        {
            const auto closing = source.find(quote, cursor);
            if (closing != std::string::npos)
                result.end = closing + 1;
        }
        const auto typed = source.substr(start + (quoted ? 1 : 0), cursor - start - (quoted ? 1 : 0));
        const auto separator = typed.find_last_of("/\\");
        const auto prefix = separator == std::string::npos ? std::string{} : typed.substr(0, separator + 1);
        const auto partial = separator == std::string::npos ? typed : typed.substr(separator + 1);
        const auto directory = prefix.empty() ? std::filesystem::current_path() : std::filesystem::u8path(prefix);
        const auto time = std::chrono::steady_clock::now();
        if (directory != cachedDirectory || time - cachedAt > std::chrono::seconds(1))
        {
            paths.clear();
            cachedDirectory = directory;
            cachedAt = time;
            std::error_code error;
            auto iterator = std::filesystem::directory_iterator(directory, std::filesystem::directory_options::skip_permission_denied, error);
            for (unsigned int count = 0; !error && iterator != std::filesystem::directory_iterator{} && count < 256; iterator.increment(error), ++count)
                paths.push_back(*iterator);
        }
        for (const auto &entry : paths)
        {
            const auto name = entry.path().filename().u8string();
            if (name.rfind(partial, 0) != 0 || name.find_first_of("\r\n\033\"'") != std::string::npos)
                continue;
            std::error_code error;
            const bool folder = entry.is_directory(error);
            auto value = prefix + name + (folder ? "/" : "");
            const bool needQuote = quoted || value.find(' ') != std::string::npos;
            if (needQuote)
                value = std::string(1, quote) + value + (folder ? "" : std::string(1, quote));
            result.candidates.push_back(value);
        }
        std::stable_sort(result.candidates.begin(), result.candidates.end(), [](const auto &a, const auto &b)
                         {
        const bool jlsA=a.find(".jls")!=std::string::npos,jlsB=b.find(".jls")!=std::string::npos;
        return jlsA!=jlsB ? jlsA : a<b; });
        return result;
    }
    CompletionResult CompletionEngine::complete(const std::string &source, std::size_t cursor)
    {
        cursor = std::min(cursor, source.size());
        CompletionResult result{cursor, cursor, {}};
        const auto input=source.substr(0,cursor);
        // Only the selected command's real options are offered after its name.
        for(const auto& entry:metadata) {
            const auto head=entry.name+" ";
            if(input.rfind(head,0)!=0)continue;
            const auto space=input.find_last_of(" \t");
            const auto partial=input.substr(space+1);
            if(partial.empty() || partial.front()=='-' || entry.name==".system" || entry.name==".preview") {
                result.start=space+1;
                const bool systemArguments=entry.name==".system" && input.substr(head.size()).find(' ')!=std::string::npos;
                for(const auto& option:entry.options)if(option.rfind(partial,0)==0) {
                    if(entry.name==".system" && (systemArguments!=(option.front()=='-')))continue;
                    result.candidates.push_back(option);
                }
                if(!result.candidates.empty()) {
                    result=classify(std::move(result),partial);
                    for(std::size_t i=0;i<result.candidates.size();++i) {
                        result.kinds[i]="Option";result.categories[i]=entry.category;
                        result.labels[i]=result.candidates[i]+"  ["+entry.category+"]";
                    }
                    return result;
                }
            }
        }
        for (const std::string verb : {"install", "uninstall", "update", "search", "info"})
        {
            for (const auto &prefix : std::vector<std::string>{verb + " ", "." + verb + " ", "jls " + verb + " "})
            {
                if (source.rfind(prefix, 0) != 0 || cursor < prefix.size())
                    continue;
                const auto typed = source.substr(prefix.size(), cursor - prefix.size());
                if (typed.find_first_of(" \t") != std::string::npos)
                    return result;
                result.start = prefix.size();
                if (packages)
                    for (const auto &name : packages())
                        if (name.rfind(typed, 0) == 0)
                            result.candidates.push_back(name);
                return result;
            }
        }
        const auto firstSpace = source.find_first_of(" \t");
        const auto command = source.substr(0, firstSpace);
        if (firstSpace != std::string::npos && cursor > firstSpace &&
            (command == ".load" || command == ".run" || command == ".preview" || command == ".cd" || command == ".lint" || command == ".fmt" || command == ".test"))
        {
            auto start = source.find_first_not_of(" \t", firstSpace);
            if (start == std::string::npos)
                start = cursor;
            return completePath(source, cursor, start);
        }
        char quote = 0;
        bool escaped = false, comment = false;
        for (std::size_t i = 0; i < cursor; ++i)
        {
            const char ch = source[i];
            if (quote)
            {
                if (escaped)
                    escaped = false;
                else if (ch == '\\')
                    escaped = true;
                else if (ch == quote)
                    quote = 0;
            }
            else if (ch == '\'' || ch == '"')
                quote = ch;
            else if (ch == '/' && i + 1 < cursor && (source[i + 1] == '/' || source[i + 1] == '*'))
            {
                comment = true;
                break;
            }
        }
        if (quote || comment)
            return result;
        while (result.start && identifier(static_cast<unsigned char>(source[result.start - 1])))
            --result.start;
        while (result.end < source.size() && identifier(static_cast<unsigned char>(source[result.end])))
            ++result.end;
        const auto prefix = source.substr(result.start, cursor - result.start);
        if (prefix.empty()) {
            if(input.empty() || input=="jls ") {
                for(const auto& entry:metadata)if(input.empty()?entry.name.rfind("jls ",0)!=0:entry.name.rfind(input,0)==0)
                    result.candidates.push_back(input.empty()?entry.name:entry.name.substr(input.size()));
                if(metadata.empty())result.candidates=commands;
                return classify(std::move(result),prefix);
            }
            return result;
        }
        const auto dot = prefix.rfind('.');
        if (runtime && prefix.front() != '.')
            for (const auto &candidate : runtime(dot == std::string::npos ? "" : prefix.substr(0, dot)))
                if (candidate.rfind(prefix, 0) == 0)
                    result.candidates.push_back(candidate);
        for (const auto &candidate : commands)
            if (candidate.rfind(source.substr(0, cursor), 0) == 0)
                result.candidates.push_back(candidate.substr(result.start));
        if(result.candidates.empty() && prefix.size()>=4 && dot==std::string::npos && runtime)
            for(const auto& candidate:runtime(""))
                if(candidate.size()<=prefix.size()+1 && distance(prefix,candidate)<=1)result.candidates.push_back(candidate);
        return classify(std::move(result),prefix);
    }
}
