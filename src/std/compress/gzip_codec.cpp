#include "diagnostics/runtime_error.hpp"
#include "runtime/time/time_runtime.hpp"
#include "std/compress/archive_service.hpp"
#include <algorithm>
#include <array>
#include <zlib.h>

namespace jls::compression {
[[noreturn]] void fail(const std::string &message) {
  throw JLRuntimeError(JLErrorCode::ARGUMENT, "ArchiveError: " + message,
                       "compress", {}, {}, {}, {},
                       "Confira a integridade, os limites, os caminhos e a "
                       "origem do arquivo. Sobrescrita exige overwrite: true.");
}
void Budget::check() const {
  if (TimeRuntime::paradaFoiSolicitada())
    fail("operacao cancelada.");
  if (std::chrono::steady_clock::now() - start >
      std::chrono::milliseconds(limits.milliseconds))
    fail("tempo limite excedido.");
}
void Budget::add(std::size_t count) {
  check();
  if (count > limits.total - total)
    fail("limite de bytes descompactados excedido (maxBytes).");
  total += count;
  if (inputSize &&
      (total / inputSize > limits.ratio ||
       (total / inputSize == limits.ratio && total % inputSize != 0)))
    fail("limite de expansao excedido (maxRatio).");
}
namespace {
struct Codec {
  z_stream stream{};
  bool decompress;
  explicit Codec(bool decode) : decompress(decode) {
    const int result =
        decode ? inflateInit2(&stream, 15 + 16)
               : deflateInit2(&stream, Z_DEFAULT_COMPRESSION, Z_DEFLATED,
                              15 + 16, 8, Z_DEFAULT_STRATEGY);
    if (result != Z_OK)
      fail("nao foi possivel iniciar o codec gzip.");
  }
  ~Codec() {
    if (decompress)
      inflateEnd(&stream);
    else
      deflateEnd(&stream);
  }
};
Bytes transform(const Bytes &input, const Limits &limits, bool decode) {
  if (input.size() > limits.input || (decode && input.empty()))
    fail("entrada gzip vazia ou acima de maxArchiveBytes.");
  Codec codec(decode);
  auto &stream = codec.stream;
  Bytes output;
  Budget budget(limits, input.size());
  std::array<std::uint8_t, 65536> chunk{};
  std::size_t position = 0;
  for (;;) {
    budget.check();
    if (stream.avail_in == 0 && position < input.size()) {
      const auto count = std::min<std::size_t>(65536, input.size() - position);
      stream.next_in = const_cast<Bytef *>(input.data() + position);
      stream.avail_in = static_cast<uInt>(count);
      position += count;
    }
    stream.next_out = chunk.data();
    stream.avail_out = static_cast<uInt>(chunk.size());
    const int result =
        decode ? inflate(&stream, Z_NO_FLUSH)
               : deflate(&stream,
                         position == input.size() ? Z_FINISH : Z_NO_FLUSH);
    const auto count = chunk.size() - stream.avail_out;
    if (decode)
      budget.add(count);
    if (count > limits.total - output.size())
      fail("saida gzip excede maxBytes.");
    output.insert(output.end(), chunk.begin(), chunk.begin() + count);
    if (result == Z_STREAM_END) {
      if (!decode || (stream.avail_in == 0 && position == input.size()))
        break;
      // Concatenated RFC 1952 members are legal. Each member's CRC and length
      // are checked.
      if (inflateReset2(&stream, 15 + 16) != Z_OK)
        fail("falha ao reiniciar membro gzip.");
    } else if (result != Z_OK ||
               (count == 0 && stream.avail_in == 0 && position == input.size()))
      fail("gzip corrompido, truncado ou CRC/tamanho invalido.");
  }
  return output;
}
} // namespace
Bytes gzip(const Bytes &data, const Limits &limits) {
  return transform(data, limits, false);
}
Bytes gunzip(const Bytes &data, const Limits &limits) {
  return transform(data, limits, true);
}
} // namespace jls::compression
