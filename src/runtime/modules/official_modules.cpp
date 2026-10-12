#include "runtime/modules/official_modules.hpp"
#include "runtime/modules/module_registry.hpp"
#include "runtime/core/module.hpp"
#include "std/math/math_module.hpp"
#include "std/system/system_module.hpp"
#include "std/whatsapp/whatsapp_module.hpp"
#include "std/watch/watch_module.hpp"
#include "std/api/api_module.hpp"
#include "std/json/json_module.hpp"
#include "std/time/time_module.hpp"
#include "std/connector/connector_module.hpp"
#include "std/mobile/mobile_module.hpp"
#include "std/file/file_module.hpp"
#include "std/env/env_module.hpp"
#include "std/log/log_module.hpp"
#include "std/csv/csv_module.hpp"
#include "std/database/database_module.hpp"
#include "std/crypto/crypto_module.hpp"
#include "std/compress/compress_module.hpp"
#include "std/xml/xml_module.hpp"
#include "std/process/process_module.hpp"
#include "std/net/net_module.hpp"
#include "std/thread/thread_module.hpp"
#include "std/test/test_module.hpp"
#include "std/cli/cli_module.hpp"
#include "std/email/email_module.hpp"
#include "std/image/image_module.hpp"
#include "std/audio/audio_module.hpp"
#include "std/style/style_module.hpp"
#include "std/ui/ui_module.hpp"
#include "std/compiler/compiler_module.hpp"

void registrarModulosOficiais(ModuleRegistry& registry, TimeRuntime& time,
    ModuleCallbackFactory callback, ModuleCallbackFactory isolatedCallback, TimerCallbackFactory timerCallback)
{
    using RawFactory = Module*(*)();
    const std::vector<std::pair<std::string, RawFactory>> simple = {
        {"math", MathModule::criar}, {"api", ApiModule::criar}, {"json", JsonModule::criar},
        {"system", SystemModule::criar}, {"whatsapp", WhatsAppModule::criar}, {"watch", WatchModule::criar},
        {"connector", ConnectorModule::criar}, {"mobile", MobileModule::criar}, {"file", FileModule::criar},
        {"env", EnvModule::criar}, {"log", LogModule::criar}, {"csv", CsvModule::criar},
        {"database", DatabaseModule::criar}, {"crypto", CryptoModule::criar}, {"compress", CompressModule::criar},
        {"xml", XmlModule::criar}, {"process", ProcessModule::criar}, {"email", EmailModule::criar},
        {"image", ImageModule::criar}, {"audio", AudioModule::criar}, {"style", StyleModule::criar}, {"ui", UIModule::criar}
    };
    for (const auto& entry : simple)
        registry.registrar(entry.first, {}, [factory = entry.second] { return std::unique_ptr<Module>(factory()); });
    registry.registrar("compiler", {"compilador"}, [] { return std::unique_ptr<Module>(CompilerModule::criar()); });
    registry.registrar("net", {}, [callback] { return std::unique_ptr<Module>(NetModule::criar(callback)); });
    registry.registrar("test", {}, [callback] { return std::unique_ptr<Module>(TestModule::criar(callback)); });
    registry.registrar("cli", {}, [callback] { return std::unique_ptr<Module>(CliModule::criar(callback)); });
    registry.registrar("thread", {}, [isolatedCallback] { return std::unique_ptr<Module>(ThreadModule::criar(isolatedCallback)); });
    // Globals stay available, but do not silently expand the import surface.
    registry.registrar("time", {"tempo"}, [&time, timerCallback] {
        return std::unique_ptr<Module>(TimeModule::criar(time, timerCallback));
    }, false);
}
