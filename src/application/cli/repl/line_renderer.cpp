#include "application/cli/repl/line_renderer.hpp"
#include "application/cli/theme/theme_manager.hpp"
#include "application/cli/console_win32.hpp"
#include <algorithm>

namespace jls::repl
{
    LineRenderer::LineRenderer(std::ostream &output, bool supportsAnsi) : out(output), ansi(supportsAnsi) {}
    std::string LineRenderer::plain(const std::string &value)
    {
        std::string result;
        for (std::size_t i = 0; i < value.size();)
        {
            if (value[i] == '\033')
            {
                ++i;
                if (i < value.size() && value[i] == '[')
                {
                    ++i;
                    while (i < value.size() && !(value[i] >= '@' && value[i] <= '~'))
                        ++i;
                    if (i < value.size())
                        ++i;
                }
                else if (i < value.size() && value[i] == ']')
                {
                    ++i;
                    while (i < value.size() && value[i] != '\a' && !(value[i] == '\033' && i + 1 < value.size() && value[i + 1] == '\\'))
                        ++i;
                    if (i < value.size())
                        i += value[i] == '\a' ? 1 : 2;
                }
            }
            else
                result += value[i++];
        }
        return result;
    }
    void LineRenderer::erase(int columns)
    {
        if (!rendered.visible)
            return;
        if(ansi && columns>0 && columns!=rendered.columns && !paintedWidths.empty()) {
            const int width=std::max(1,columns);
            int cursor=0,total=0;
            for(std::size_t row=0;row<paintedWidths.size();++row) {
                const int physical=std::max(1,(paintedWidths[row]+width-1)/width);
                if(static_cast<int>(row)<rendered.cursorRow)cursor+=physical;
                else if(static_cast<int>(row)==rendered.cursorRow) {
                    const auto column=rendered.cursorColumn;
                    cursor+=column>0 && column==paintedWidths[row] && column%width==0?column/width-1:column/width;
                }
                total+=physical;
            }
            rendered.cursorRow=cursor;rendered.rows=total;rendered.columns=columns;
        }
        if (ansi)
        {
            out << '\r';
            if (rendered.cursorRow)
                out << "\033[" << rendered.cursorRow << 'A';
            out << "\033[2K";
            for (int row = 1; row < rendered.rows; ++row)
                out << "\033[1B\r\033[2K";
            if (rendered.rows > 1)
                out << "\033[" << rendered.rows - 1 << 'A';
        }
        else
            out << '\r' << std::string(static_cast<std::size_t>(std::max(rendered.columns, rendered.cursorColumn)), ' ') << '\r';
        rendered.visible = false;
    }
    void LineRenderer::draw(const std::string &prompt, const LineBuffer &buffer, int columns,
                            const CompletionDisplay &completion, const Highlighter &highlight)
    {
        const auto& source=buffer.text();
        const int width=std::max(8,columns-1);
        const int choiceRows=completion.choices.empty()?0:std::min({6,static_cast<int>(completion.choices.size()),std::max(1,viewportRows-5)})+2;
        const int textRows=std::clamp(viewportRows-choiceRows-3-(completion.search.empty()?0:1),1,6);
        if(source.size()<=static_cast<std::size_t>(width*textRows) && std::count(source.begin(),source.end(),'\n')<textRows) {
            drawView(prompt,buffer,columns,completion,highlight);return;
        }
        // A large pasted block remains pure source, but its presentation is a
        // bounded window around the logical cursor instead of flooding scrollback.
        std::size_t first=buffer.cursor()>8192?buffer.cursor()-8192:0;
        while(first<source.size() && (static_cast<unsigned char>(source[first])&0xC0)==0x80)++first;
        const auto limit=std::min(source.size(),buffer.cursor()+8192);
        std::vector<std::size_t> offsets;
        auto at=first;
        for(;at<limit;) {offsets.push_back(at);at=unicode::next(source,at);}
        offsets.push_back(at);
        const auto middle=static_cast<std::size_t>(std::lower_bound(offsets.begin(),offsets.end(),buffer.cursor())-offsets.begin());
        auto begin=middle,end=middle;int cells=0;
        while(begin>0) {
            const auto piece=source.substr(offsets[begin-1],offsets[begin]-offsets[begin-1]);
            const int cost=piece=="\n"?width:unicode::width(piece);
            if(cells+cost>width*((textRows+1)/2))break;
            cells+=cost;--begin;
        }
        cells=0;
        while(end+1<offsets.size()) {
            const auto piece=source.substr(offsets[end],offsets[end+1]-offsets[end]);
            const int cost=piece=="\n"?width:unicode::width(piece);
            if(cells+cost>width*(textRows/2))break;
            cells+=cost;++end;
        }
        const auto start=offsets[begin],finish=offsets[end];
        const std::string prefix=start?"[...] ":"";
        LineBuffer view;view.set(prefix+source.substr(start,finish-start)+(finish<source.size()?" [...]":""));
        const auto cursor=prefix.size()+buffer.cursor()-start;
        view.replace(cursor,cursor,"");
        auto decoration=completion;
        decoration.brackets.clear();
        for(const auto bracket:completion.brackets)if(bracket>=start && bracket<finish)decoration.brackets.push_back(prefix.size()+bracket-start);
        if(finish<source.size())decoration.ghost.clear();
        drawView(prompt,view,columns,decoration,highlight);
    }
    void LineRenderer::drawView(const std::string &prompt, const LineBuffer &buffer, int columns,
                                const CompletionDisplay &completion, const Highlighter &highlight)
    {
        erase(columns);
        paintedWidths.clear();
        // Reserve the last cell: explicit wrapping avoids the terminal's ambiguous
        // pending-autowrap cursor state (especially after a resize).
        const int width = std::max(8, columns - 1);
        int row = 0, column = 0, cursorRow = 0, cursorColumn = 0;
        out << prompt;
        column = unicode::width(plain(prompt));
        if (column >= width)
        {
            paintedWidths.push_back(column);
            out << "\r\n";
            ++row;
            column = 0;
        }
        std::string segment;
        bool inputStart=true;
        const auto flush = [&]
        { if (!segment.empty()) { out << (highlight ? highlight(segment,inputStart) : segment); segment.clear(); inputStart=false; } };
        for (std::size_t i = 0; i < buffer.text().size();)
        {
            const auto end = unicode::next(buffer.text(), i);
            const auto text = buffer.text().substr(i, end - i);
            const int cells = unicode::width(text);
            if (text == "\n" || (cells && column + cells > width))
            {
                flush();
                paintedWidths.push_back(column);
                out << "\r\n";
                ++row;
                column = 0;
                if (text == "\n")
                {
                    out << ThemeManager::aplicar(ColorToken::Secondary, "...> ");
                    column = 5;
                }
            }
            if (i == buffer.cursor())
            {
                cursorRow = row;
                cursorColumn = column;
            }
            if (text != "\n")
            {
                if(std::find(completion.brackets.begin(),completion.brackets.end(),i)!=completion.brackets.end()) {
                    flush();inputStart=false;out << ThemeManager::aplicar(ColorToken::Selection,text);
                }else segment += text;
                column += cells;
            }
            i = end;
        }
        flush();
        if (buffer.cursor() == buffer.text().size())
        {
            cursorRow = row;
            cursorColumn = column;
        }
        if (!completion.ghost.empty())
        {
            // Ghost text is never wrapped into scrollback and is never source.
            std::string ghost;
            for (std::size_t i = 0; i < completion.ghost.size();)
            {
                const auto end = unicode::next(completion.ghost, i);
                const auto piece = completion.ghost.substr(i, end - i);
                if (column + unicode::width(piece) > width || piece == "\n")
                    break;
                column += unicode::width(piece);
                ghost += piece;
                i = end;
            }
            out << ThemeManager::aplicar(ColorToken::Suggestion, ghost);
        }
        if (!completion.search.empty())
        {
            paintedWidths.push_back(column);
            auto label=unicode::sanitize("(reverse-i-search) "+completion.search);
            while(unicode::width(label)>width && !label.empty())label.resize(unicode::previous(label,label.size()));
            out << "\r\n"
                << ThemeManager::aplicar(ColorToken::Muted, label);
            ++row;
            column = unicode::width(label);
        }
        const auto count = std::min<std::size_t>(static_cast<std::size_t>(std::max(1,std::min(6,viewportRows-5))), completion.choices.size());
        const auto firstChoice = count ? (completion.selected / count) * count : 0;
        if(count) {
            paintedWidths.push_back(column);
            const auto heading="Sugestoes ("+std::to_string(completion.choices.size())+")";
            out<<"\r\n"<<ThemeManager::aplicar(ColorToken::Title,heading);
            ++row;column=unicode::width(heading);
        }
        for (std::size_t i = firstChoice; i < std::min(firstChoice + count, completion.choices.size()); ++i)
        {
            paintedWidths.push_back(column);
            auto label = unicode::sanitize(completion.choices[i]);
            while (unicode::width(label) > width - 3 && !label.empty())
                label.resize(unicode::previous(label, label.size()));
            out << "\r\n"
                << (i == completion.selected ? "> " : "  ")
                << ThemeManager::aplicar(i == completion.selected ? ColorToken::Info : ColorToken::Muted, label);
            ++row;
            column = 2 + unicode::width(label);
        }
        if(count) {
            paintedWidths.push_back(column);
            auto footer=std::to_string(completion.selected+1)+"/"+std::to_string(completion.choices.size())+" | setas: navegar | Enter: aceitar | Esc: fechar";
            while(unicode::width(footer)>width&&!footer.empty())footer.resize(unicode::previous(footer,footer.size()));
            out<<"\r\n"<<ThemeManager::aplicar(ColorToken::Muted,footer);
            ++row;column=unicode::width(footer);
        }
        if (ansi)
        {
            out << '\r';
            if (row > cursorRow)
                out << "\033[" << row - cursorRow << 'A';
            if (cursorColumn)
                out << "\033[" << cursorColumn << 'C';
        }
        rendered = {columns, cursorRow, cursorColumn, row + 1, true};
        paintedWidths.push_back(column);
        out << std::flush;
    }
    void LineRenderer::finish(const std::string &prompt, const LineBuffer &buffer, int columns, const Highlighter &highlight)
    {
        LineBuffer end = buffer;
        end.set(buffer.text());
        draw(prompt, end, columns, {}, highlight);
        out << "\r\n"
            << std::flush;
        rendered.visible = false;
    }
    void LineRenderer::clear()
    {
        if (ansi)
            ConsoleWin32::limparTelaAnsi(out);
        else if (ConsoleWin32::stdoutInterativo())
            ConsoleWin32::limparTela();
        else
            out << '\n';
        rendered.visible = false;
    }
}
