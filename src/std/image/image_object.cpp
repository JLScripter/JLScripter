#include "std/image/image_object.hpp"

#include "std/common/module_utils.hpp"

#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_BMP
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <limits>
#include <stdexcept>
#include <memory>
#include <exception>

namespace
{
constexpr std::uint64_t MAX_PIXELS = 100000000;
int inteiro(const Value &valor, const std::string &nome)
{
    if (valor.tipo != ValueType::NUMBER || !std::isfinite(valor.numero) || valor.numero != std::floor(valor.numero) ||
        valor.numero < std::numeric_limits<int>::min() || valor.numero > std::numeric_limits<int>::max())
        throw std::runtime_error("ArgumentError: #image." + nome + " exige inteiros.");
    return static_cast<int>(valor.numero);
}
std::string extensao(std::filesystem::path caminho)
{
    std::string ext = caminho.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (!ext.empty() && ext.front() == '.') ext.erase(ext.begin());
    return ext;
}
}

ImageObject::ImageObject(const std::string &caminho) : NativeObject("image")
{
    int canais = 0;
    if (!stbi_info(caminho.c_str(), &larguraImagem, &alturaImagem, &canais))
        throw std::runtime_error("#image.abrir não reconheceu a imagem: " + caminho);
    if (larguraImagem <= 0 || alturaImagem <= 0 || static_cast<std::uint64_t>(larguraImagem) * alturaImagem > MAX_PIXELS)
        throw std::runtime_error("#image.abrir bloqueou dimensões inválidas ou grandes demais.");
    std::unique_ptr<unsigned char, decltype(&stbi_image_free)> dados(
        stbi_load(caminho.c_str(), &larguraImagem, &alturaImagem, &canais, 4), &stbi_image_free);
    if (!dados) throw std::runtime_error("#image.abrir falhou: " + std::string(stbi_failure_reason() ? stbi_failure_reason() : "erro desconhecido"));
    pixels.assign(dados.get(), dados.get() + static_cast<std::size_t>(larguraImagem) * alturaImagem * 4);
    formatoImagem = extensao(caminho);
    if (formatoImagem == "jpeg") formatoImagem = "jpg";
}

ImageObject::ImageObject(const std::vector<std::uint8_t>& encoded) : NativeObject("image")
{
    if (encoded.empty() || encoded.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
        throw JLRuntimeError(JLErrorCode::ARGUMENT, "Buffer de imagem vazio ou grande demais.", "image.fromBytes", "data");
    int channels = 0;
    const int size = static_cast<int>(encoded.size());
    if (!stbi_info_from_memory(encoded.data(), size, &larguraImagem, &alturaImagem, &channels) ||
        larguraImagem <= 0 || alturaImagem <= 0 || static_cast<std::uint64_t>(larguraImagem) * alturaImagem > MAX_PIXELS)
        throw JLRuntimeError(JLErrorCode::ARGUMENT, "Imagem binaria invalida ou dimensoes excessivas.", "image.fromBytes", "data");
    std::unique_ptr<unsigned char, decltype(&stbi_image_free)> decoded(
        stbi_load_from_memory(encoded.data(), size, &larguraImagem, &alturaImagem, &channels, 4), &stbi_image_free);
    if (!decoded) throw JLRuntimeError(JLErrorCode::ARGUMENT, "Falha ao decodificar imagem binaria.", "image.fromBytes", "data");
    pixels.assign(decoded.get(), decoded.get() + static_cast<std::size_t>(larguraImagem) * alturaImagem * 4);
    if (encoded.size() >= 8 && encoded[0] == 0x89 && encoded[1] == 'P' && encoded[2] == 'N' && encoded[3] == 'G') formatoImagem = "png";
    else if (encoded.size() >= 2 && encoded[0] == 'B' && encoded[1] == 'M') formatoImagem = "bmp";
    else formatoImagem = "jpg";
}

Value ImageObject::pngBytes() const
{
    struct Output { std::vector<std::uint8_t> bytes; std::exception_ptr error; } output;
    const auto write = [](void* context, void* data, int size) {
        auto& result = *static_cast<Output*>(context);
        if (result.error) return;
        try {
            const auto* begin = static_cast<const std::uint8_t*>(data);
            result.bytes.insert(result.bytes.end(), begin, begin + size);
        } catch (...) { result.error = std::current_exception(); }
    };
    const int ok = stbi_write_png_to_func(write, &output, larguraImagem, alturaImagem, 4, pixels.data(), larguraImagem * 4);
    if (output.error) std::rethrow_exception(output.error);
    if (!ok) throw JLRuntimeError(JLErrorCode::INTERNAL, "Falha ao codificar PNG.", "image.toBytes");
    return Value::fromBytes(std::move(output.bytes));
}

bool ImageObject::possuiPropriedade(const std::string &nome) const { return nome == "largura" || nome == "width" || nome == "altura" || nome == "height" || nome == "formato" || nome == "format"; }
Value ImageObject::obterPropriedade(const std::string &nome) const
{
    if (nome == "largura" || nome == "width") return Value::fromNumber(larguraImagem);
    if (nome == "altura" || nome == "height") return Value::fromNumber(alturaImagem);
    if (nome == "formato" || nome == "format") return Value::fromString(formatoImagem);
    return NativeObject::obterPropriedade(nome);
}
bool ImageObject::possuiMetodo(const std::string &nome) const { return nome == "redimensionar" || nome == "resize" || nome == "cortar" || nome == "crop" || nome == "girar" || nome == "rotate" || nome == "espelhar" || nome == "mirror" || nome == "salvar" || nome == "save" || nome == "toBytes" || nome == "paraBytes"; }

void ImageObject::redimensionar(int novaLargura, int novaAltura)
{
    if (novaLargura <= 0 || novaAltura <= 0 || static_cast<std::uint64_t>(novaLargura) * novaAltura > MAX_PIXELS)
        throw std::runtime_error("#image.redimensionar recebeu dimensões inválidas ou grandes demais.");
    std::vector<unsigned char> saida(static_cast<std::size_t>(novaLargura) * novaAltura * 4);
    for (int y = 0; y < novaAltura; ++y)
    {
        const double sy = (y + 0.5) * alturaImagem / novaAltura - 0.5;
        const int y0 = std::clamp(static_cast<int>(std::floor(sy)), 0, alturaImagem - 1), y1 = std::min(y0 + 1, alturaImagem - 1);
        const double fy = std::clamp(sy - std::floor(sy), 0.0, 1.0);
        for (int x = 0; x < novaLargura; ++x)
        {
            const double sx = (x + 0.5) * larguraImagem / novaLargura - 0.5;
            const int x0 = std::clamp(static_cast<int>(std::floor(sx)), 0, larguraImagem - 1), x1 = std::min(x0 + 1, larguraImagem - 1);
            const double fx = std::clamp(sx - std::floor(sx), 0.0, 1.0);
            for (int c = 0; c < 4; ++c)
            {
                const double a = pixels[(static_cast<std::size_t>(y0) * larguraImagem + x0) * 4 + c] * (1 - fx) + pixels[(static_cast<std::size_t>(y0) * larguraImagem + x1) * 4 + c] * fx;
                const double b = pixels[(static_cast<std::size_t>(y1) * larguraImagem + x0) * 4 + c] * (1 - fx) + pixels[(static_cast<std::size_t>(y1) * larguraImagem + x1) * 4 + c] * fx;
                saida[(static_cast<std::size_t>(y) * novaLargura + x) * 4 + c] = static_cast<unsigned char>(std::lround(a * (1 - fy) + b * fy));
            }
        }
    }
    pixels.swap(saida); larguraImagem = novaLargura; alturaImagem = novaAltura;
}

void ImageObject::cortar(int x, int y, int largura, int altura)
{
    if (x < 0 || y < 0 || largura <= 0 || altura <= 0 ||
        x > larguraImagem || y > alturaImagem ||
        largura > larguraImagem - x || altura > alturaImagem - y)
        throw std::runtime_error("#image.cortar recebeu região fora da imagem.");
    std::vector<unsigned char> saida(static_cast<std::size_t>(largura) * altura * 4);
    for (int linha = 0; linha < altura; ++linha)
        std::copy_n(pixels.begin() + (static_cast<std::size_t>(y + linha) * larguraImagem + x) * 4,
                    static_cast<std::size_t>(largura) * 4, saida.begin() + static_cast<std::size_t>(linha) * largura * 4);
    pixels.swap(saida); larguraImagem = largura; alturaImagem = altura;
}

void ImageObject::girar(int graus)
{
    graus = ((graus % 360) + 360) % 360;
    if (graus != 0 && graus != 90 && graus != 180 && graus != 270)
        throw std::runtime_error("#image.girar suporta ângulos múltiplos de 90 graus.");
    if (graus == 0) return;
    const int novaLargura = graus == 180 ? larguraImagem : alturaImagem;
    const int novaAltura = graus == 180 ? alturaImagem : larguraImagem;
    std::vector<unsigned char> saida(pixels.size());
    for (int y = 0; y < alturaImagem; ++y) for (int x = 0; x < larguraImagem; ++x)
    {
        int nx, ny;
        if (graus == 90) { nx = alturaImagem - 1 - y; ny = x; }
        else if (graus == 180) { nx = larguraImagem - 1 - x; ny = alturaImagem - 1 - y; }
        else { nx = y; ny = larguraImagem - 1 - x; }
        std::copy_n(pixels.begin() + (static_cast<std::size_t>(y) * larguraImagem + x) * 4, 4,
                    saida.begin() + (static_cast<std::size_t>(ny) * novaLargura + nx) * 4);
    }
    pixels.swap(saida); larguraImagem = novaLargura; alturaImagem = novaAltura;
}

void ImageObject::espelhar()
{
    for (int y = 0; y < alturaImagem; ++y) for (int x = 0; x < larguraImagem / 2; ++x)
        for (int c = 0; c < 4; ++c)
            std::swap(pixels[(static_cast<std::size_t>(y) * larguraImagem + x) * 4 + c], pixels[(static_cast<std::size_t>(y) * larguraImagem + (larguraImagem - 1 - x)) * 4 + c]);
}

void ImageObject::salvar(const std::string &caminho) const
{
    const std::filesystem::path destino(caminho);
    if (!destino.parent_path().empty()) std::filesystem::create_directories(destino.parent_path());
    const std::string formato = extensao(destino);
    int ok = 0;
    if (formato == "png") ok = stbi_write_png(caminho.c_str(), larguraImagem, alturaImagem, 4, pixels.data(), larguraImagem * 4);
    else if (formato == "bmp") ok = stbi_write_bmp(caminho.c_str(), larguraImagem, alturaImagem, 4, pixels.data());
    else if (formato == "jpg" || formato == "jpeg") ok = stbi_write_jpg(caminho.c_str(), larguraImagem, alturaImagem, 4, pixels.data(), 90);
    else throw std::runtime_error("#image.salvar suporta PNG, JPEG e BMP.");
    if (!ok) throw std::runtime_error("#image.salvar falhou ao escrever: " + caminho);
}

Value ImageObject::executarMetodo(const std::string &nome, const std::vector<Value> &a)
{
    if (nome == "toBytes" || nome == "paraBytes") { ModuleUtils::quantidade(a, 0, 0, "image." + nome); return pngBytes(); }
    if (nome == "redimensionar" || nome == "resize") { ModuleUtils::quantidade(a, 2, 2, "image." + nome); redimensionar(inteiro(a[0], nome), inteiro(a[1], nome)); return Value::null(); }
    if (nome == "cortar" || nome == "crop") { ModuleUtils::quantidade(a, 4, 4, "image." + nome); cortar(inteiro(a[0], nome), inteiro(a[1], nome), inteiro(a[2], nome), inteiro(a[3], nome)); return Value::null(); }
    if (nome == "girar" || nome == "rotate") { ModuleUtils::quantidade(a, 1, 1, "image." + nome); girar(inteiro(a[0], nome)); return Value::null(); }
    if (nome == "espelhar" || nome == "mirror") { ModuleUtils::quantidade(a, 0, 0, "image." + nome); espelhar(); return Value::null(); }
    if (nome == "salvar" || nome == "save") { ModuleUtils::quantidade(a, 1, 1, "image." + nome); salvar(ModuleUtils::texto(a, 0, "image." + nome)); return Value::fromBoolean(true); }
    return NativeObject::executarMetodo(nome, a);
}
