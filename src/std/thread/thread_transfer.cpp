#include "std/thread/thread_transfer.hpp"
#include "runtime/core/native_object.hpp"
#include "std/common/module_utils.hpp"
#include <set>
namespace jls::threads {
namespace {
struct Copy {
  std::set<const void *> active;
  std::size_t nodes = 0;
  Value apply(const Value &value, unsigned depth) {
    if (depth > 64 || ++nodes > 100000)
      throw JLRuntimeError(JLErrorCode::ARGUMENT,
                           "ThreadTransferError: resultado excede limites de "
                           "profundidade/tamanho.",
                           "thread");
    if (value.tipo == ValueType::FUNCTION || value.tipo == ValueType::MODULE ||
        (value.tipo == ValueType::NATIVE_OBJECT &&
         (!value.nativo || !value.nativo->threadTransferable())))
      throw JLRuntimeError(JLErrorCode::ARGUMENT,
                           "ThreadTransferError: retorne dados, nao callbacks, "
                           "modulos ou handles confinados ao interpretador.",
                           "thread");
    if (value.tipo != ValueType::OBJECT && value.tipo != ValueType::LISTA)
      return value;
    const void *id = value.tipo == ValueType::OBJECT
                         ? static_cast<void *>(value.objeto)
                         : static_cast<void *>(value.lista);
    if (!id || !active.insert(id).second)
      throw JLRuntimeError(JLErrorCode::ARGUMENT,
                           "ThreadTransferError: resultado ciclico/invalido.",
                           "thread");
    Value result;
    if (value.tipo == ValueType::OBJECT) {
      auto object = std::make_shared<Object>();
      for (const auto &name : value.objeto->ordem())
        object->definir(name, apply(value.objeto->obter(name), depth + 1));
      if (value.objeto->possuiRepresentacao())
        object->definirRepresentacao(value.objeto->representacao());
      if (value.objeto->congelado())
        object->congelar();
      result = Value::fromOwnedObject(object);
    } else {
      auto list = std::make_shared<List>();
      for (const auto &item : value.lista->valores)
        list->adicionar(apply(item, depth + 1));
      result = Value::fromOwnedLista(list);
    }
    active.erase(id);
    return result;
  }
};
} // namespace
Value transferResult(const Value &value) { return Copy{}.apply(value, 0); }
} // namespace jls::threads
