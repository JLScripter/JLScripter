#pragma once

#include "../../runtime/module.hpp"

// Ponto de entrada da biblioteca oficial #watch.
class WatchModule {
public:
    static Module* criar();
    // Cliente HTTPS compartilhado pela função nativa api(url).
    static Value consultarHttp(const std::string& url);
};
