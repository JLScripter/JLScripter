#pragma once
#include <condition_variable>
#include <mutex>
#include <thread>
#include <iostream>
#include <string>
#include <algorithm>
#include <utility>
#include "application/cli/theme/theme_manager.hpp"
namespace jls::terminal {
class ShellTask {
    std::mutex mutex; std::condition_variable wake; bool stopped=false; std::thread worker;
    bool visible=false, ansi=true;
    std::size_t lineWidth=0;
    std::string message;
public:
    ShellTask(bool enabled, std::string text, int interval=100, bool supportsAnsi=true):visible(enabled),ansi(supportsAnsi),lineWidth(text.size()+4),message(std::move(text)) {
        if(enabled) {
            std::cout<<ThemeManager::aplicar(ColorToken::Info,"/ "+message)<<std::flush;
            worker=std::thread([this,interval]{
            std::unique_lock<std::mutex> lock(mutex);unsigned frame=0;
            while(!wake.wait_for(lock,std::chrono::milliseconds(interval),[this]{return stopped;}))
                std::cout<<'\r'<<(ansi?"\033[2K":"")<<ThemeManager::aplicar(ColorToken::Info,std::string(1,"|/-\\"[(frame++)%4])+" "+message)<<std::flush;
        });
        }
    }
    void update(std::string text){std::lock_guard<std::mutex> lock(mutex);message=std::move(text);lineWidth=std::max(lineWidth,message.size()+4);}
    void stop(){if(worker.joinable()){{std::lock_guard<std::mutex> lock(mutex);stopped=true;}wake.notify_all();worker.join();}if(visible){std::cout<<'\r'<<(ansi?"\033[2K":std::string(lineWidth,' ')+"\r")<<std::flush;visible=false;}}
    ~ShellTask(){stop();}
    ShellTask(const ShellTask&)=delete;ShellTask& operator=(const ShellTask&)=delete;
};
}
