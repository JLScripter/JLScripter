#pragma once
#include "../runtime/native_object.hpp"
#include "response.hpp"

class ResponseObject final : public NativeObject
{
public:
    explicit ResponseObject(Response& response) : NativeObject("response"), response(response) {}
    Response& obter() const { return response; }
private:
    Response& response;
};
