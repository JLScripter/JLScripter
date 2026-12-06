#pragma once
#include "runtime/core/native_object.hpp"
#include "runtime/core/value.hpp"
#include <cstdint>
class SqlInteger final : public NativeObject {
public:
  explicit SqlInteger(std::int64_t value)
      : NativeObject("database.int64"), value(value) {}
  bool threadTransferable() const override { return true; }
  const std::int64_t value;
  std::string representar() const override;
  std::string paraJson() const override;
  bool possuiMetodo(const std::string &name) const override;
  Value executarMetodo(const std::string &name,
                       const std::vector<Value> &args) override;
  static std::int64_t parse(const Value &input);
};
Value sqlInteger(std::int64_t value);
