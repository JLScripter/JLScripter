#include "std/email/email_module.hpp"

#include "std/email/smtp_client.hpp"
#include "std/common/module_utils.hpp"
#include "runtime/core/module.hpp"

#include <memory>
#include <stdexcept>

Module *EmailModule::criar()
{
    auto *modulo = new Module("email");
    modulo->definirNativo("smtp", [](const std::vector<Value> &a)
                          {
        ModuleUtils::quantidade(a, 1, 1, "email.smtp");
        if (a[0].tipo != ValueType::OBJECT || !a[0].objeto)
            throw JLRuntimeError(JLErrorCode::ARGUMENT,"ArgumentError: #email.smtp exige objeto de configuração.");
        return Value::fromNative(std::make_shared<SmtpClient>(a[0].objeto)); });
    return modulo;
}
