#include "std/compress/archive_service.hpp"
#include "runtime/files/file_service.hpp"
#include "std/common/module_utils.hpp"
#include <algorithm>
#include <archive.h>
#include <archive_entry.h>
#include <array>
#include <clocale>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <openssl/rand.h>
#include <set>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace fs = std::filesystem;
namespace jls::compression {
namespace {
using Files = jls::files::FileService;
// libarchive converts entry names through the C locale. Keep UTF-8 local to
// this Windows thread; do not mutate the process-wide locale of other
// interpreters.
class ArchiveLocale {
#ifdef _WIN32
  int previous;
  std::string name;
#endif
public:
  ArchiveLocale() {
#ifdef _WIN32
    const char *current = std::setlocale(LC_CTYPE, nullptr);
    name = current ? current : "C";
    previous = _configthreadlocale(_ENABLE_PER_THREAD_LOCALE);
    if (previous == -1)
      fail("nao foi possivel habilitar locale da thread.");
    if (!std::setlocale(LC_CTYPE, ".UTF-8")) {
      _configthreadlocale(previous);
      fail("locale UTF-8 indisponivel para libarchive.");
    }
#endif
  }
  ~ArchiveLocale() {
#ifdef _WIN32
    std::setlocale(LC_CTYPE, name.c_str());
    _configthreadlocale(previous);
#endif
  }
};
constexpr std::size_t MiB = 1024 * 1024;
std::string utf8(const fs::path &path) { return path.generic_u8string(); }
void check(int result, archive *handle) {
  if (result != ARCHIVE_OK)
    fail(archive_error_string(handle) ? archive_error_string(handle)
                                      : "falha no libarchive.");
}
struct ReaderDelete {
  void operator()(archive *a) const {
    if (a)
      archive_read_free(a);
  }
};
struct WriterDelete {
  void operator()(archive *a) const {
    if (a)
      archive_write_free(a);
  }
};
using Reader = std::unique_ptr<archive, ReaderDelete>;
using Writer = std::unique_ptr<archive, WriterDelete>;
using Entry = std::unique_ptr<archive_entry, decltype(&archive_entry_free)>;
bool present(const fs::path &path) {
  std::error_code ec;
  const auto status = fs::symlink_status(path, ec);
  if (ec && ec != std::errc::no_such_file_or_directory)
    throw fs::filesystem_error("symlink_status", path, ec);
  return status.type() != fs::file_type::not_found &&
         status.type() != fs::file_type::none;
}
void guard(const fs::path &path) {
  fs::path part;
  for (const auto &component : fs::absolute(path).lexically_normal()) {
    part /= component;
    if (!present(part))
      continue;
    if (fs::is_symlink(fs::symlink_status(part)))
      fail("link preexistente no caminho de destino/origem.");
#ifdef _WIN32
    const auto attributes = GetFileAttributesW(part.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES)
      fail("nao foi possivel verificar o caminho.");
    if (attributes & FILE_ATTRIBUTE_REPARSE_POINT)
      fail("junction/reparse point no caminho.");
#endif
  }
}
// On Windows, keep existing destination ancestors open without
// FILE_SHARE_DELETE. This prevents replacing those directories with junctions
// while committing files.
class DirectoryLocks {
#ifdef _WIN32
  std::map<fs::path, HANDLE> handles;
#endif
public:
  void lock(const fs::path &path) {
    guard(path);
#ifdef _WIN32
    fs::path part;
    for (const auto &component : fs::absolute(path).lexically_normal()) {
      part /= component;
      if (handles.count(part) || !present(part) || !fs::is_directory(part))
        continue;
      HANDLE h = CreateFileW(
          part.c_str(), FILE_READ_ATTRIBUTES,
          FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
          FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
      if (h == INVALID_HANDLE_VALUE)
        fail("nao foi possivel proteger o diretorio de destino.");
      BY_HANDLE_FILE_INFORMATION info{};
      if (!GetFileInformationByHandle(h, &info) ||
          (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
        CloseHandle(h);
        fail("link detectado no diretorio de destino.");
      }
      handles.emplace(part, h);
    }
#endif
  }
  void clear() noexcept {
#ifdef _WIN32
    for (const auto &item : handles)
      CloseHandle(item.second);
    handles.clear();
#endif
  }
  ~DirectoryLocks() { clear(); }
};
class Stage {
public:
  fs::path root;
  bool preserve = false;
  explicit Stage(const fs::path &parent) {
    guard(parent);
    if (!fs::is_directory(parent))
      fail("diretorio pai do destino nao existe.");
    for (int attempt = 0; attempt < 16; ++attempt) {
      std::array<unsigned char, 16> random{};
      if (RAND_bytes(random.data(), static_cast<int>(random.size())) != 1)
        fail("gerador aleatorio indisponivel.");
      std::string name = ".jls-archive-";
      constexpr char hex[] = "0123456789abcdef";
      for (auto c : random) {
        name += hex[c >> 4];
        name += hex[c & 15];
      }
      root = parent / fs::u8path(name);
      if (fs::create_directory(root)) {
        fs::permissions(root, fs::perms::owner_all, fs::perm_options::replace);
        return;
      }
    }
    fail("nao foi possivel criar area temporaria exclusiva.");
  }
  ~Stage() {
    if (!preserve) {
      std::error_code ec;
      fs::remove_all(root, ec);
    }
  }
};
fs::path targetPath(const std::string &text, bool writing) {
  const auto result =
      fs::absolute(Files::local().path(text, writing)).lexically_normal();
  guard(result);
  return result;
}
Bytes load(const fs::path &path, std::size_t limit) {
  guard(path);
  const auto raw = Files::local().readRaw(utf8(path), limit);
  return {raw.begin(), raw.end()};
}
std::string pathKey(const fs::path &path) {
  auto key = utf8(path);
#ifdef _WIN32
  // ASCII case collisions are rejected here; the filesystem catches other case
  // collisions.
  for (auto &c : key)
    if (c >= 'A' && c <= 'Z')
      c = static_cast<char>(c - 'A' + 'a');
#endif
  return key;
}
fs::path relativePath(const std::string &original, const Limits &limits) {
  if (original.empty() || original.size() > 4096 ||
      original.find('\0') != std::string::npos)
    fail("caminho inseguro no arquivo.");
  std::string name = original;
  std::replace(name.begin(), name.end(), '\\', '/');
  if (name[0] == '/' || name.find(':') != std::string::npos)
    fail("caminho inseguro absoluto/Zip Slip.");
  fs::path result;
  std::size_t count = 0, start = 0;
  for (std::size_t i = 0; i <= name.size(); ++i)
    if (i == name.size() || name[i] == '/') {
      const auto part = name.substr(start, i - start);
      start = i + 1;
      if (part == "..")
        fail("caminho inseguro com .. (Zip Slip).");
      if (part.empty() || part == ".")
        continue;
      if (++count > limits.depth)
        fail("profundidade maxima de diretorios excedida.");
      if (part.back() == '.' || part.back() == ' ')
        fail("caminho inseguro com sufixo ambiguo.");
      // FileService validates UTF-8, NUL and Windows device/reserved path
      // components.
      const auto validated = Files::local().path(part);
      result /= validated;
    }
  if (result.empty() || result.has_root_path())
    fail("caminho inseguro no arquivo.");
  return result;
}
void publish(const fs::path &source, const fs::path &target, bool overwrite) {
  guard(target);
  auto service = Files::local();
  if (present(target)) {
    if (!overwrite || !fs::is_regular_file(target))
      fail("destino ja existe; sobrescrita nao autorizada.");
#ifdef _WIN32
    if (!ReplaceFileW(target.c_str(), source.c_str(), nullptr, 0, nullptr,
                      nullptr))
      fail("falha na substituicao atomica do destino.");
#else
    fs::rename(source, target);
#endif
  } else if (!service.move(utf8(source), utf8(target)))
    fail("nao foi possivel publicar o arquivo.");
}
void save(const fs::path &path, const Bytes &data, bool overwrite) {
  DirectoryLocks locks;
  locks.lock(path.parent_path());
  Stage stage(path.parent_path());
  const auto temporary = stage.root / "data";
  Files::local().atomicWrite(
      utf8(temporary),
      std::string_view(reinterpret_cast<const char *>(data.data()),
                       data.size()));
  publish(temporary, path, overwrite);
}
void requireZipDirectory(const Bytes &input) {
  if (input.size() < 4 || input[0] != 'P' || input[1] != 'K')
    return;
  // Streaming ZIP readers may accept a missing central directory. Require a
  // complete EOCD.
  const auto lower = input.size() > 75797 ? input.size() - 75797 : 0;
  for (std::size_t i = input.size(); i-- > lower;) {
    if (input.size() - i >= 22 && input[i] == 'P' && input[i + 1] == 'K' &&
        input[i + 2] == 5 && input[i + 3] == 6) {
      const auto comment =
          std::size_t(input[i + 20]) + (std::size_t(input[i + 21]) << 8);
      const auto end = i + 22 + comment;
      // Older libarchive writers pad the last block with zeroes. Keep those
      // valid archives readable while still requiring an intact EOCD record.
      if (end <= input.size() && input.size() - end <= 10240 &&
          std::all_of(input.begin() + end, input.end(),
                      [](std::uint8_t c) { return c == 0; }))
        return;
    }
  }
  fail("ZIP truncado: diretorio central ausente ou incompleto.");
}
struct Manifest {
  fs::path path;
  bool directory;
};
void commit(Stage &stage, const fs::path &content, const fs::path &destination,
            const std::vector<Manifest> &entries, const Limits &limits,
            Budget &budget) {
  budget.check();
  DirectoryLocks locks;
  locks.lock(destination);
  if (!present(destination)) {
    fs::rename(content, destination);
    return;
  }
  if (!fs::is_directory(destination))
    fail("destino da extracao nao e diretorio.");
  for (const auto &entry : entries) {
    budget.check();
    const auto path = destination / entry.path;
    guard(path);
    locks.lock(path.parent_path());
    if (present(path) &&
        (entry.directory ? !fs::is_directory(path)
                         : !limits.overwrite || !fs::is_regular_file(path)))
      fail("destino ja existe ou tipo de destino incompativel; sobrescrita nao "
           "autorizada.");
  }
  std::vector<fs::path> createdFiles, createdDirs;
  std::vector<std::pair<fs::path, fs::path>> backups;
  try {
    for (const auto &entry : entries) {
      budget.check();
      const auto path = destination / entry.path;
      std::vector<fs::path> missing;
      auto parent = entry.directory ? path : path.parent_path();
      for (auto p = parent; !present(p); p = p.parent_path())
        missing.push_back(p);
      for (auto i = missing.rbegin(); i != missing.rend(); ++i) {
        fs::create_directory(*i);
        createdDirs.push_back(*i);
      }
      locks.lock(parent);
      guard(path);
      if (entry.directory)
        continue;
      if (present(path)) {
        const auto backup =
            stage.root / ("backup-" + std::to_string(backups.size()));
        if (!Files::local().move(utf8(path), utf8(backup)))
          fail("falha ao preservar destino anterior.");
        backups.emplace_back(backup, path);
      }
      publish(content / entry.path, path, false);
      createdFiles.push_back(path);
    }
    budget.check();
  } catch (...) {
    const auto original = std::current_exception();
    locks.clear();
    bool recovered = true;
    for (auto i = createdFiles.rbegin(); i != createdFiles.rend(); ++i) {
      std::error_code ec;
      fs::remove(*i, ec);
      if (ec)
        recovered = false;
    }
    for (auto i = backups.rbegin(); i != backups.rend(); ++i) {
      try {
        if (!Files::local().move(utf8(i->first), utf8(i->second)))
          recovered = false;
      } catch (...) {
        recovered = false;
      }
    }
    for (auto i = createdDirs.rbegin(); i != createdDirs.rend(); ++i) {
      std::error_code ec;
      fs::remove(*i, ec);
      if (ec)
        recovered = false;
    }
    if (!recovered) {
      stage.preserve = true;
      fail("recuperacao incompleta; dados anteriores preservados em " +
           utf8(stage.root));
    }
    std::rethrow_exception(original);
  }
}
struct Output {
  Bytes bytes;
  std::size_t limit;
};
la_ssize_t writeMemory(archive *handle, void *context, const void *data,
                       std::size_t size) {
  auto &out = *static_cast<Output *>(context);
  if (size > out.limit - out.bytes.size()) {
    archive_set_error(handle, ENOMEM, "maxArchiveBytes exceeded");
    return -1;
  }
  try {
    const auto *begin = static_cast<const std::uint8_t *>(data);
    out.bytes.insert(out.bytes.end(), begin, begin + size);
    return static_cast<la_ssize_t>(size);
  } catch (...) {
    archive_set_error(handle, ENOMEM, "allocation failed");
    return -1;
  }
}
} // namespace
Limits options(const Value &value) {
  Limits result;
  FunctionSpec spec;
  spec.name = "compress.options";
  const auto number = [&](const char *name, const char *alias,
                          std::size_t initial, std::size_t maximum) {
    ParameterSpec p(name, {ValueType::NUMBER});
    p.aliases = {alias};
    p.optional(Value::fromNumber(static_cast<double>(initial)));
    p.minimum = 1;
    p.maximum = static_cast<double>(maximum);
    spec.parameters.push_back(p);
  };
  number("maxArchiveBytes", "maximoCompactado", result.input, 1024 * MiB);
  number("maxEntries", "maximoEntradas", result.entries, 100000);
  number("maxBytes", "maximoBytes", result.total, 1024 * MiB);
  number("maxFileBytes", "maximoArquivo", result.file, 1024 * MiB);
  number("maxDepth", "profundidadeMaxima", result.depth, 128);
  number("maxRatio", "expansaoMaxima", result.ratio, 10000);
  number("timeout", "tempoLimite", result.milliseconds, 120000);
  ParameterSpec overwrite("overwrite", {ValueType::BOOLEAN});
  overwrite.aliases = {"sobrescrever"};
  overwrite.optional(Value::fromBoolean(false));
  spec.parameters.push_back(overwrite);
  CallArguments args;
  if (value.tipo != ValueType::NULL_VALUE) {
    if (value.tipo != ValueType::OBJECT || !value.objeto)
      fail("opcoes devem ser objeto.");
    for (const auto &item : value.objeto->itens())
      args.named.emplace(item);
  }
  const auto values = spec.bind(args);
  std::size_t *fields[] = {&result.input,       &result.entries, &result.total,
                           &result.file,        &result.depth,   &result.ratio,
                           &result.milliseconds};
  for (std::size_t i = 0; i < 7; ++i) {
    if (!std::isfinite(values[i].numero) ||
        std::floor(values[i].numero) != values[i].numero)
      fail("limites devem ser inteiros finitos.");
    *fields[i] = static_cast<std::size_t>(values[i].numero);
  }
  result.overwrite = values[7].booleano;
  return result;
}
std::vector<std::string> read(const std::string &source,
                              const std::string *destination,
                              const Limits &limits) {
  ArchiveLocale locale;
  auto data = load(targetPath(source, false), limits.input);
  Budget budget(limits, data.size());
  if (data.size() >= 2 && data[0] == 0x1f && data[1] == 0x8b)
    data = gunzip(data, limits);
  requireZipDirectory(data);
  Reader input(archive_read_new());
  if (!input)
    fail("falha ao criar leitor.");
  archive_read_support_filter_all(input.get());
  archive_read_support_format_all(input.get());
  // GZIP is validated above; do not allow libarchive's filter to bypass CRC
  // checks.
  check(archive_read_open_memory(input.get(), data.data(), data.size()),
        input.get());
  for (int filter = 0; filter < archive_filter_count(input.get()); ++filter)
    if (archive_filter_code(input.get(), filter) == ARCHIVE_FILTER_GZIP)
      fail("gzip aninhado deve ser descompactado explicitamente para validar "
           "cada CRC.");
  const auto target = destination ? targetPath(*destination, true) : fs::path{};
  std::unique_ptr<Stage> stage;
  Writer disk;
  fs::path content;
  DirectoryLocks rootLocks;
  if (destination) {
    rootLocks.lock(target.parent_path());
    stage = std::make_unique<Stage>(target.parent_path());
    content = stage->root / "content";
    fs::create_directory(content);
    disk.reset(archive_write_disk_new());
    if (!disk)
      fail("falha ao criar extrator.");
    check(archive_write_disk_set_options(disk.get(),
                                         ARCHIVE_EXTRACT_SECURE_SYMLINKS |
                                             ARCHIVE_EXTRACT_SECURE_NODOTDOT |
                                             ARCHIVE_EXTRACT_NO_OVERWRITE |
                                             ARCHIVE_EXTRACT_SAFE_WRITES),
          disk.get());
  }
  std::vector<std::string> names;
  std::vector<Manifest> manifest;
  std::set<std::string> seen;
  archive_entry *item = nullptr;
  for (;;) {
    budget.check();
    const auto status = archive_read_next_header(input.get(), &item);
    if (status == ARCHIVE_EOF)
      break;
    check(status, input.get());
    if (names.size() >= limits.entries)
      fail("limite de entradas excedido (maxEntries).");
    const char *name = archive_entry_pathname_utf8(item);
    if (!name)
      fail("nome de entrada nao e UTF-8 valido.");
    const auto path = relativePath(name, limits);
    if (!seen.insert(pathKey(path)).second)
      fail("caminho duplicado no arquivo.");
    const auto type = archive_entry_filetype(item);
    if ((type != AE_IFREG && type != AE_IFDIR) || archive_entry_symlink(item) ||
        archive_entry_hardlink(item))
      fail("link ou tipo de entrada inseguro.");
    const auto declared = archive_entry_size(item);
    if (declared < 0 || static_cast<std::uint64_t>(declared) > limits.file)
      fail("entrada excede maxFileBytes.");
    names.emplace_back(name);
    manifest.push_back({path, type == AE_IFDIR});
    if (destination) {
#ifdef _WIN32
      archive_entry_copy_pathname_w(item, (content / path).c_str());
#else
      const auto absolute = utf8(content / path);
      archive_entry_set_pathname_utf8(item, absolute.c_str());
#endif
      archive_entry_set_perm(item, type == AE_IFDIR ? 0700 : 0600);
      check(archive_write_header(disk.get(), item), disk.get());
    }
    std::array<char, 65536> buffer{};
    std::size_t size = 0;
    for (;;) {
      budget.check();
      const auto count =
          archive_read_data(input.get(), buffer.data(), buffer.size());
      if (count == 0)
        break;
      if (count < 0)
        check(ARCHIVE_FATAL, input.get());
      const auto n = static_cast<std::size_t>(count);
      if (n > limits.file - size)
        fail("entrada excede maxFileBytes.");
      size += n;
      budget.add(n);
      if (destination &&
          archive_write_data(disk.get(), buffer.data(), n) != count)
        check(ARCHIVE_FATAL, disk.get());
    }
    if (type == AE_IFREG && archive_entry_size_is_set(item) &&
        size != static_cast<std::size_t>(declared))
      fail("tamanho da entrada divergente: arquivo corrompido.");
    if (destination)
      check(archive_write_finish_entry(disk.get()), disk.get());
  }
  check(archive_read_close(input.get()), input.get());
  if (destination) {
    check(archive_write_close(disk.get()), disk.get());
    disk.reset();
    budget.check();
    commit(*stage, content, target, manifest, limits, budget);
  }
  return names;
}
void create(const std::string &source, const std::string &destination,
            const Limits &limits) {
  ArchiveLocale locale;
  Budget budget(limits, limits.total);
  budget.check();
  const auto origin = targetPath(source, false),
             target = targetPath(destination, true);
  DirectoryLocks locks;
  locks.lock(target.parent_path());
  if (present(target) && !limits.overwrite)
    fail("destino ja existe; sobrescrita nao autorizada.");
  if (!present(origin) ||
      (!fs::is_directory(origin) && !fs::is_regular_file(origin)))
    fail("origem deve ser arquivo ou diretorio regular.");
  if (fs::is_directory(origin)) {
    auto relative = target.lexically_relative(origin);
    if (!relative.empty() && *relative.begin() != "..")
      fail("destino nao pode ficar dentro da pasta compactada.");
  }
  std::vector<Manifest> entries;
  if (fs::is_regular_file(origin))
    entries.push_back({origin.filename(), false});
  else {
    for (const auto &entry : fs::recursive_directory_iterator(origin)) {
      budget.check();
      relativePath(utf8(entry.path().lexically_relative(origin)), limits);
      guard(entry.path());
      const auto status = entry.symlink_status();
      if (!fs::is_regular_file(status) && !fs::is_directory(status))
        fail("link ou tipo de origem inseguro.");
      if (fs::is_regular_file(status) || fs::is_empty(entry.path()))
        entries.push_back({entry.path().lexically_relative(origin),
                           fs::is_directory(status)});
      if (entries.size() > limits.entries)
        fail("limite de entradas excedido.");
    }
    if (entries.empty())
      entries.push_back({origin.filename(), true});
  }
  Output out{{}, limits.input};
  Writer writer(archive_write_new());
  if (!writer)
    fail("falha ao criar compactador.");
  check(archive_write_set_format_zip(writer.get()), writer.get());
  check(archive_write_set_bytes_per_block(writer.get(), 0), writer.get());
  check(archive_write_set_format_option(writer.get(), "zip", "hdrcharset",
                                        "UTF-8"),
        writer.get());
  check(archive_write_open(writer.get(), &out, nullptr, writeMemory, nullptr),
        writer.get());
  for (const auto &entry : entries) {
    budget.check();
    relativePath(utf8(entry.path), limits);
    Entry item(archive_entry_new(), archive_entry_free);
    if (!item)
      fail("falha ao criar entrada.");
    const auto name = utf8(entry.path) + (entry.directory ? "/" : "");
    archive_entry_set_pathname_utf8(item.get(), name.c_str());
    archive_entry_set_filetype(item.get(),
                               entry.directory ? AE_IFDIR : AE_IFREG);
    archive_entry_set_perm(item.get(), entry.directory ? 0755 : 0644);
    Bytes data;
    if (!entry.directory)
      data = load(fs::is_directory(origin) ? origin / entry.path : origin,
                  limits.file);
    budget.add(data.size());
    archive_entry_set_size(item.get(), static_cast<la_int64_t>(data.size()));
    check(archive_write_header(writer.get(), item.get()), writer.get());
    std::size_t pos = 0;
    while (pos < data.size()) {
      budget.check();
      const auto count =
          archive_write_data(writer.get(), data.data() + pos,
                             std::min<std::size_t>(65536, data.size() - pos));
      if (count <= 0)
        check(ARCHIVE_FATAL, writer.get());
      pos += static_cast<std::size_t>(count);
    }
    check(archive_write_finish_entry(writer.get()), writer.get());
  }
  check(archive_write_close(writer.get()), writer.get());
  save(target, out.bytes, limits.overwrite);
}
std::string gzipFile(const std::string &source, const std::string &destination,
                     bool decompress, const Limits &limits) {
  const auto origin = targetPath(source, false);
  auto target = destination.empty() ? origin : targetPath(destination, true);
  if (destination.empty()) {
    if (decompress)
      target.replace_extension();
    else
      target += ".gz";
  }
  if (origin == target)
    fail("origem e destino devem ser diferentes.");
  auto data = load(origin, limits.input);
  const auto output = decompress ? gunzip(data, limits) : gzip(data, limits);
  save(target, output, limits.overwrite);
  if (!destination.empty())
    return destination;
  auto label = fs::u8path(source);
  if (decompress)
    label.replace_extension();
  else
    label += ".gz";
  return utf8(label);
}
} // namespace jls::compression
