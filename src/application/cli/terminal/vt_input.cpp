#include "application/cli/terminal/terminal_backend.hpp"

#include <algorithm>
#include <utility>

namespace jls::terminal
{
    void VTInputDecoder::feed(const std::string &bytes)
    {
        if (pending.size() + bytes.size() <= 2 * 1024 * 1024)
            pending += bytes;
        else
        {
            pending.clear();
            paste.clear();
            pasting = false;
        }
    }
    bool VTInputDecoder::next(InputEvent &event, bool escapeTimeout)
    {
        if (pasting)
        {
            const auto end = pending.find("\033[201~");
            if (end == std::string::npos)
            {
                if (pending.size() > 6)
                {
                    if (paste.size() < 1024 * 1024)
                        paste += pending.substr(0, pending.size() - 6);
                    pending.erase(0, pending.size() - 6);
                }
                return false;
            }
            paste += pending.substr(0, end);
            pending.erase(0, end + 6);
            pasting = false;
            event = {Key::Paste, std::move(paste)};
            paste.clear();
            return true;
        }
        if (pending.empty())
            return false;
        if (pending.rfind("\033[200~", 0) == 0)
        {
            pending.erase(0, 6);
            pasting = true;
            return next(event);
        }
        if (pending.front() == '\033')
        {
            static const std::pair<const char *, Key> sequences[] = {
                {"\033[1;5D", Key::WordLeft}, {"\033[1;5C", Key::WordRight}, {"\033[A", Key::Up}, {"\033[B", Key::Down}, {"\033[C", Key::Right}, {"\033[D", Key::Left}, {"\033[H", Key::Home}, {"\033[F", Key::End}, {"\033OH", Key::Home}, {"\033OF", Key::End}, {"\033[1~", Key::Home}, {"\033[4~", Key::End}, {"\033[7~", Key::Home}, {"\033[8~", Key::End}, {"\033[3~", Key::Delete}, {"\033[Z", Key::BackTab}};
            bool partial = std::string("\033[200~").rfind(pending, 0) == 0;
            for (const auto &item : sequences)
            {
                const std::string sequence = item.first;
                if (pending.rfind(sequence, 0) == 0)
                {
                    pending.erase(0, sequence.size());
                    event = {item.second, {}};
                    return true;
                }
                partial = partial || sequence.rfind(pending, 0) == 0;
            }
            if (partial && !escapeTimeout)
                return false;
            // Consume unknown complete CSI sequences; never insert terminal controls into source.
            if (pending.size() > 1 && pending[1] == '[')
            {
                std::size_t end = 2;
                while (end < pending.size() && !(pending[end] >= '@' && pending[end] <= '~'))
                    ++end;
                if (end == pending.size() && !escapeTimeout)
                    return false;
                pending.erase(0, std::min(end + 1, pending.size()));
            }
            else
                pending.erase(0, 1);
            event = {Key::Escape, {}};
            return true;
        }
        const unsigned char value = static_cast<unsigned char>(pending.front());
        if (lineFeedPaste && value == '\n')
        {
            pending.erase(0, 1);
            event = {Key::Paste, "\n"};
            return true;
        }
        Key key = Key::Text;
        switch (value)
        {
        case 0:
            key = Key::Complete;
            break;
        case 1:
            key = Key::Home;
            break;
        case 3:
            key = Key::Cancel;
            break;
        case 4:
        case 26:
            key = Key::Eof;
            break;
        case 5:
            key = Key::End;
            break;
        case 8:
        case 127:
            key = Key::Backspace;
            break;
        case 9:
            key = Key::Tab;
            break;
        case 10:
        case 13:
            key = Key::Enter;
            break;
        case 12:
            key = Key::Clear;
            break;
        case 18:
            key = Key::Search;
            break;
        default:
            break;
        }
        if (key != Key::Text || value < 32)
        {
            pending.erase(0, 1);
            event = {value < 32 && key == Key::Text ? Key::Escape : key, {}};
            return true;
        }
        const std::size_t length = value < 0x80 ? 1 : value >= 0xF0 ? 4
                                                  : value >= 0xE0   ? 3
                                                  : value >= 0xC2   ? 2
                                                                    : 1;
        if (pending.size() < length)
            return false;
        event = {Key::Text, pending.substr(0, length)};
        pending.erase(0, length);
        return true;
    }
}
