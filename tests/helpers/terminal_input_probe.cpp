// Test-only probe of the Windows host's VT input translation. No production
// key logging: the ConPTY harness supplies fixed, non-sensitive test bytes.
#include <windows.h>
#include <iostream>
#include <iomanip>
int main(int argc, char**)
{
    auto input=GetStdHandle(STD_INPUT_HANDLE);DWORD old=0;
    if(!GetConsoleMode(input,&old))return 2;
    SetConsoleCP(CP_UTF8);
    SetConsoleMode(input,(old|ENABLE_EXTENDED_FLAGS|ENABLE_VIRTUAL_TERMINAL_INPUT)&
        ~(ENABLE_PROCESSED_INPUT|ENABLE_LINE_INPUT|ENABLE_ECHO_INPUT|ENABLE_WINDOW_INPUT|ENABLE_QUICK_EDIT_MODE));
    std::cout << "\033[?2004hPROBE_READY\n" << std::flush;
    if(argc>1)
    {
        for(unsigned int attempt=0;attempt<1000;++attempt)
        {
            if(WaitForSingleObject(input,1200)!=WAIT_OBJECT_0)break;
            INPUT_RECORD record{};DWORD count=0;
            if(!ReadConsoleInputW(input,&record,1,&count))break;
            if(record.EventType!=KEY_EVENT)continue;
            const auto& key=record.Event.KeyEvent;
            std::cout << "REC:" << std::hex << key.bKeyDown << ':' << key.wRepeatCount << ':' << key.wVirtualKeyCode << ':' << static_cast<unsigned int>(key.uChar.UnicodeChar) << '\n' << std::flush;
            if(key.bKeyDown && key.uChar.UnicodeChar=='\r')break;
        }
        SetConsoleMode(input,old);return 0;
    }
    for(unsigned int attempt=0;attempt<8;++attempt)
    {
        if(WaitForSingleObject(input,1200)!=WAIT_OBJECT_0)break;
        char data[4096];DWORD count=0;if(!ReadFile(input,data,sizeof(data),&count,nullptr))break;
        std::cout << "HEX:";
        for(DWORD i=0;i<count;++i)std::cout << std::hex << std::setw(2) << std::setfill('0') << static_cast<unsigned int>(static_cast<unsigned char>(data[i]));
        std::cout << "\n" << std::flush;
    }
    SetConsoleMode(input,old);std::cout << "\033[?2004lPROBE_DONE\n";
}
