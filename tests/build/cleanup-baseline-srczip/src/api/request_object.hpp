#pragma once
#include "../runtime/native_object.hpp"
#include "request.hpp"

class RequestObject final : public NativeObject
{
public:
    explicit RequestObject(Request request) : NativeObject("request"), request(std::move(request)) {}
    const Request& obter() const { return request; }
private:
    Request request;
};
