#pragma once

#include <string>

// Hand a public HTTP(S) URL to the platform's default application.
// Success means the launch request was accepted, never message delivery.
class ExternalUrl
{
public:
    static void open(const std::string &url);
};
