#pragma once

#include "runtime/core/module.hpp"

#include <string>

// Internal Cloud API transport shared by text, templates and binary media.
// It delegates networking to the existing native HTTP client, not WhatsApp Web.
namespace WhatsAppMedia
{
struct Transport
{
    std::string endpoint;
    std::string token;
};

Value request(const Transport &transport, const std::string &resource,
              const Value &body, const std::string &contentType);
void registerMethods(const Transport &transport, Module &client, Module &messages);
}
