#include "std/compress/compress_module.hpp"
#include "runtime/core/module.hpp"
#include "std/common/module_utils.hpp"
#include "std/compress/archive_service.hpp"
#include <cmath>
#include <filesystem>

namespace {
using namespace jls::compression;
Value option(const std::vector<Value> &args, std::size_t index) {
  return args.size() > index ? args[index] : Value{};
}
template <class Operation> Value invoke(Operation operation) {
  try {
    return operation();
  } catch (const std::filesystem::filesystem_error &error) {
    throw JLRuntimeError(JLErrorCode::FILE_OPERATION,
                         "ArchiveIOError: " + std::string(error.what()),
                         "compress");
  }
}
} // namespace
Module *CompressModule::criar() {
  auto *compress = new Module("compress");
  compress->definirNativo("criar", [](const std::vector<Value> &a) {
    return invoke([&] {
      ModuleUtils::quantidade(a, 2, 3, "compress.criar");
      create(ModuleUtils::texto(a, 0, "compress.criar"),
             ModuleUtils::texto(a, 1, "compress.criar"), options(option(a, 2)));
      return Value::fromBoolean(true);
    });
  });
  compress->definirNativo("listar", [](const std::vector<Value> &a) {
    return invoke([&] {
      ModuleUtils::quantidade(a, 1, 2, "compress.listar");
      auto list = std::make_shared<List>();
      for (const auto &name : read(ModuleUtils::texto(a, 0, "compress.listar"),
                                   nullptr, options(option(a, 1))))
        list->adicionar(Value::fromString(name));
      return Value::fromOwnedLista(list);
    });
  });
  compress->definirNativo("extrair", [](const std::vector<Value> &a) {
    return invoke([&] {
      ModuleUtils::quantidade(a, 2, 3, "compress.extrair");
      const auto target = ModuleUtils::texto(a, 1, "compress.extrair");
      read(ModuleUtils::texto(a, 0, "compress.extrair"), &target,
           options(option(a, 2)));
      return Value::fromBoolean(true);
    });
  });
  compress->definirNativo("gzip", [](const std::vector<Value> &a) {
    ModuleUtils::quantidade(a, 1, 3, "compress.gzip");
    return invoke([&] {
      return Value::fromString(gzipFile(
          ModuleUtils::texto(a, 0, "compress.gzip"),
          a.size() > 1 ? ModuleUtils::texto(a, 1, "compress.gzip") : "", false,
          options(option(a, 2))));
    });
  });
  compress->definirNativo("gunzip", [](const std::vector<Value> &a) {
    ModuleUtils::quantidade(a, 1, 3, "compress.gunzip");
    return invoke([&] {
      return Value::fromString(gzipFile(
          ModuleUtils::texto(a, 0, "compress.gunzip"),
          a.size() > 1 ? ModuleUtils::texto(a, 1, "compress.gunzip") : "", true,
          options(option(a, 2))));
    });
  });
  FunctionSpec pack;
  pack.name = "gzipBytes";
  pack.aliases = {"compactarBytes"};
  pack.parameters = {ParameterSpec("data", {ValueType::BYTES})};
  pack.parameters[0].aliases = {"dados"};
  pack.returns.types = {ValueType::BYTES};
  compress->definirNativo(std::move(pack), [](const std::vector<Value> &a) {
    if (!a[0].bytes)
      fail("buffer gzip invalido.");
    Limits limits;
    limits.input = 512U * 1024 * 1024;
    limits.total = 512U * 1024 * 1024;
    return Value::fromBytes(gzip(a[0].bytes->data(), limits));
  });
  FunctionSpec unpack;
  unpack.name = "gunzipBytes";
  unpack.aliases = {"descompactarBytes"};
  unpack.parameters = {ParameterSpec("data", {ValueType::BYTES}),
                       ParameterSpec("maxBytes", {ValueType::NUMBER})};
  unpack.parameters[0].aliases = {"dados"};
  unpack.parameters[1].aliases = {"maximoBytes"};
  unpack.parameters[1].optional(Value::fromNumber(64U * 1024 * 1024));
  unpack.parameters[1].minimum = 0;
  unpack.parameters[1].maximum = 512U * 1024 * 1024;
  unpack.returns.types = {ValueType::BYTES};
  compress->definirNativo(std::move(unpack), [](const std::vector<Value> &a) {
    if (!a[0].bytes || !std::isfinite(a[1].numero) ||
        std::floor(a[1].numero) != a[1].numero)
      fail("buffer ou limite gzip invalido.");
    Limits limits;
    limits.input = 512U * 1024 * 1024;
    limits.total = static_cast<std::size_t>(a[1].numero);
    return Value::fromBytes(gunzip(a[0].bytes->data(), limits));
  });
  compress->definirAliasNativo("create", "criar");
  compress->definirAliasNativo("list", "listar");
  compress->definirAliasNativo("extract", "extrair");
  return compress;
}
