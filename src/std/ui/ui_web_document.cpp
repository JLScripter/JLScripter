#include "std/ui/ui_web_document.hpp"
#include "std/universal/visual.hpp"
#include "diagnostics/runtime_error.hpp"
#include "runtime/core/list.hpp"
#include "runtime/core/object.hpp"
#include "runtime/files/file_service.hpp"
#include "std/json/json_parser.hpp"
#include "std/json/json_format.hpp"
#include "std/ui/ui_dist_session.hpp"
#include "std/ui/ui_dist_format.hpp"
#include "std/style/style_metadata.hpp"
#include "std/style/style_registry.hpp"
#include "std/style/style_web.hpp"
#include "std/ui/ui_document.hpp"
#include "std/ui/ui_schema.hpp"
#include "std/ui/ui_web_runtime.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <cmath>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <set>
#include <stb_image.h>

thread_local bool UIWeb::distPretty = true;

namespace {
[[noreturn]] void fail(const std::string &message) {
  throw JLRuntimeError(JLErrorCode::ARGUMENT, "UIWebDocumentError: " + message,
                       "ui");
}
Value object(std::initializer_list<std::pair<std::string, Value>> fields = {}) {
  auto result = std::make_shared<Object>();
  for (const auto &item : fields)
    result->definir(item.first, item.second);
  return Value::fromOwnedObject(result);
}
Value list() { return Value::fromOwnedLista(std::make_shared<List>()); }
Value text(const std::string &s) { return Value::fromString(s); }
std::string randomToken() {
  unsigned char bytes[24];
  if (RAND_bytes(bytes, sizeof(bytes)) != 1)
    fail("falha ao gerar token da ponte.");
  std::string out;
  for (auto byte : bytes) {
    out += "0123456789abcdef"[byte >> 4];
    out += "0123456789abcdef"[byte & 15];
  }
  return out;
}
std::string scriptJson(const Value &value) {
  std::string input = value.toJson(), out;
  for (unsigned char c : input) {
    if (c == '<')
      out += "\\u003c";
    else if (c == '>')
      out += "\\u003e";
    else if (c == '&')
      out += "\\u0026";
    else
      out += static_cast<char>(c);
  }
  return out;
}
std::string image(const std::string &path) {
  const auto data =
      jls::files::FileService::local().readRaw(path, 16 * 1024 * 1024);
  std::string mime;
  if (data.size() >= 8 && data.compare(0, 8, "\x89PNG\r\n\x1a\n", 8) == 0)
    mime = "image/png";
  else if (data.size() >= 3 && static_cast<unsigned char>(data[0]) == 255 &&
           static_cast<unsigned char>(data[1]) == 216 &&
           static_cast<unsigned char>(data[2]) == 255)
    mime = "image/jpeg";
  else if (data.size() >= 2 && data.substr(0, 2) == "BM")
    mime = "image/bmp";
  else
    fail("img exige arquivo local PNG/JPEG/BMP; SVG e recursos "
         "remotos nao estao habilitados.");
  int width = 0, height = 0, channels = 0;
  if (!stbi_info_from_memory(
          reinterpret_cast<const unsigned char *>(data.data()),
          static_cast<int>(data.size()), &width, &height, &channels) ||
      width <= 0 || height <= 0 ||
      static_cast<std::uint64_t>(width) * height > 16000000ULL)
    fail("imagem invalida ou acima de 16 megapixels.");
  std::string encoded(4 * ((data.size() + 2) / 3), '\0');
  const auto size =
      EVP_EncodeBlock(reinterpret_cast<unsigned char *>(encoded.data()),
                      reinterpret_cast<const unsigned char *>(data.data()),
                      static_cast<int>(data.size()));
  if (size < 0)
    fail("falha ao codificar imagem.");
  encoded.resize(static_cast<std::size_t>(size));
  return "data:" + mime + ";base64," + encoded;
}
void collect(const std::shared_ptr<UIElement> &node,
             std::vector<std::shared_ptr<UIElement>> &out,
             const UIElement *skip = nullptr) {
  if (node.get() != skip)
    out.push_back(node);
  for (const auto &child : node->children)
    collect(child, out, skip);
}
struct Builder {
  UIWeb::Document &document;
  std::unordered_map<const UIElement *, std::shared_ptr<UIElement>> originals;
  std::shared_ptr<StyleObject> windowStyle;
  std::size_t count = 0, bytes = 0;
  std::set<std::string> utilityClasses;
  std::string utilities;
  bool utilityStyles = false;
  Value node(const std::shared_ptr<UIElement> &source, unsigned depth = 0) {
    if (depth > 64 || ++count > 10000)
      fail("arvore excede 64 niveis ou 10000 elementos.");
    const auto &definition = UIElements::require(source->elementType);
    if ((definition.renderer == UIElements::Renderer::Unsupported && !jls::universal::visualElement(source->elementType)) ||
        source->elementType == "source" || source->elementType == "track")
      fail("elemento nao implementado no backend web seguro: " +
           source->elementType);
    const auto key = "n" + std::to_string(count);
    auto origin = originals.find(source.get());
    document.nodes.emplace(key,
                           origin == originals.end() ? source : origin->second);
    const auto type = definition.canonicalName;
    const auto tag = UIElements::webTagName(type);
    const bool choice =
        type == "checkbox" || type == "radio" || type == "switch";
    auto attrs = object(), events = list(), children = list();
    std::string dimensions;
    const auto cls = source->attributes.find("class");
    if (utilityStyles && cls != source->attributes.end() && cls->second.tipo == ValueType::STRING && utilityClasses.insert(cls->second.texto).second)
      utilities += jls::universal::utilityCss(cls->second.texto);
    if (type == "icon") {
      const auto attr = [&](const std::string &key, const std::string &fallback) {
        auto it = source->attributes.find(key);
        return it == source->attributes.end() ? fallback : it->second.toString();
      };
      const auto svg = jls::universal::iconSvg(jls::universal::icons().count(attr("name", "")) ? attr("name", "") : "warning", attr("color", "#a78bfa"));
      attrs.objeto->definir("src", text(jls::universal::svgData(svg)));
      attrs.objeto->definir("alt", text(attr("ariaLabel", "")));
      dimensions += "width:24px;height:24px;";
    }
    for (const auto &[name, value] : source->attributes) {
      if (name == "style" || (type == "icon" && (name == "name" || name == "color")))
        continue;
      const auto kind = UIElements::attribute(type, name);
      if (!UIElements::validAttributeValue(kind, value))
        fail("atributo invalido: " + name);
      bytes += name.size() +
               (value.tipo == ValueType::STRING ? value.texto.size() : 32);
      if (bytes > 32 * 1024 * 1024 ||
          (value.tipo == ValueType::STRING && value.texto.size() > 65536))
        fail("atributos excedem limite.");
      if (kind == UIElements::AttributeKind::Event)
        fail("eventos devem ser callbacks JLScript.");
      if (kind == UIElements::AttributeKind::Dimension) {
        const auto amount = value.toString() + (value.tipo == ValueType::NUMBER ? "px" : "");
        if (type == "icon" && name == "size") { dimensions += "width:" + amount + ";height:" + amount + ";"; continue; }
        dimensions += name + ":" + amount + ";";
      }
      std::string htmlName = name;
      if (name.rfind("aria", 0) == 0 && name.size() > 4) {
        htmlName = "aria-" + name.substr(4);
        std::transform(htmlName.begin(), htmlName.end(), htmlName.begin(), [](unsigned char c){return static_cast<char>(std::tolower(c));});
      }
      if (name == "ariaLabel")
        htmlName = "aria-label";
      if (name == "ariaDescription")
        htmlName = "aria-description";
      if (name == "tabIndex")
        htmlName = "tabindex";
      if (name == "href" || name == "action") {
        if (value.texto.find('\0') != std::string::npos ||
            value.texto.find('\r') != std::string::npos ||
            value.texto.find('\n') != std::string::npos)
          fail("URL invalida.");
        if (name == "action" && !value.texto.empty())
          fail("form.action nao pode navegar; use submit com callback "
               "JLScript.");
        if (name == "href" && !value.texto.empty() && value.texto[0] != '#' &&
            value.texto.rfind("https://", 0) != 0 &&
            value.texto.rfind("http://", 0) != 0)
          fail("protocolo de link nao permitido.");
      }
      if (name == "src") {
        const auto data = image(value.texto);
        bytes += data.size();
        if (bytes > 32 * 1024 * 1024)
          fail("imagens excedem limite total do documento.");
        attrs.objeto->definir(htmlName, text(data));
      } else if (value.tipo == ValueType::STYLE_LENGTH)
        attrs.objeto->definir(htmlName, text(value.toString()));
      else
        attrs.objeto->definir(htmlName, value);
    }
    if (choice) {
      attrs.objeto->definir("type",
                            text(type == "radio" ? "radio" : "checkbox"));
      if (type == "switch")
        attrs.objeto->definir("role", text("switch"));
    }
    if (type == "input" && attrs.objeto->existe("type") &&
        attrs.objeto->obter("type").texto == "file")
      fail("input file requer seletor de arquivos autorizado, ainda nao "
           "habilitado.");
    for (const auto &[event, callback] : source->events) {
      (void)callback;
      UIElements::attribute(type, event);
      events.lista->adicionar(text(event));
    }
    for (const auto &child : source->children)
      children.lista->adicionar(node(child, depth + 1));
    bytes += source->text.size();
    if (bytes > 32 * 1024 * 1024)
      fail("texto da interface excede limite.");
    std::shared_ptr<StyleObject> direct;
    if (source->textStyle)
      direct = source->textStyle->toUIStyle();
    auto found = source->attributes.find("style");
    if (found != source->attributes.end())
      direct = StyleRegistry::compose(
          direct, std::dynamic_pointer_cast<StyleObject>(found->second.nativo));
    if (source->elementType == "body")
      direct = StyleRegistry::compose(direct, windowStyle);
    const auto style = direct ? StyleWeb::declarations(*direct) : "";
    if (direct) {
      const auto selector = "[data-jls-node=\"" + key + "\"]";
      const auto all = StyleWeb::rules(*direct, selector);
      const auto plain = selector + "{" + style + "}";
      document.css += all.substr(plain.size());
    }
    return object({{"key", text(key)},
                   {"tag", text(tag)},
                   {"type", text(type)},
                   {"text", text(source->text)},
                   {"attrs", attrs},
                   {"events", events},
                   {"children", children},
                   {"style", text(dimensions + style)},
                   {"choice", Value::fromBoolean(choice)}});
  }
};
} // namespace
UIWeb::Document UIWeb::build(const UIWindowSpec &spec,
                             const std::string &sessionToken,
                             const Document *previous) {
  if (sessionToken.size() < 24 || sessionToken.size() > 128 ||
      !std::all_of(sessionToken.begin(), sessionToken.end(),
                   [](unsigned char c) { return std::isxdigit(c); }))
    fail("token de sessao invalido.");
  Document result;
  result.token = randomToken();
  result.url = "https://jls-ui.invalid/" + sessionToken + "/index.html";
  struct Pending {
    std::shared_ptr<UIElement> node;
    const UIElement *parent;
    unsigned depth;
  };
  std::vector<Pending> pending{{spec.root, nullptr, 0}};
  std::set<const UIElement *> seen;
  std::set<std::string> ids;
  while (!pending.empty()) {
    const auto item = std::move(pending.back());
    pending.pop_back();
    if (!item.node || item.depth > 64 || !seen.insert(item.node.get()).second ||
        seen.size() > 10000)
      fail("arvore invalida, ciclica ou excede limites.");
    result.parents.emplace(item.node.get(), item.parent);
    const auto id = item.node->attributes.find("id");
    if (id != item.node->attributes.end() &&
        (id->second.tipo != ValueType::STRING || id->second.texto.empty() ||
         !ids.insert(id->second.texto).second))
      fail("id invalido ou duplicado.");
    for (const auto &child : item.node->children)
      pending.push_back({child, item.node.get(), item.depth + 1});
  }
  auto doc = UIDocument::create(spec.root);
  result.generatedBody = doc.generatedBody;
  // Absolute app.style dimensions configure the native host; applying them a
  // second time as body content-box dimensions adds padding/margin overflow and
  // prevents mobile preview from responding. Explicit body/element rules remain
  // regular CSS, and relative app dimensions retain their CSS meaning.
  auto bodyStyle = spec.style;
  if (bodyStyle) {
    std::vector<std::string> order;
    std::unordered_map<std::string, Value> values;
    for (const auto &key : bodyStyle->order()) {
      const auto &value = bodyStyle->properties().at(key);
      const bool hostSize = (key == "largura" || key == "altura") &&
                            (value.tipo == ValueType::NUMBER ||
                             (value.tipo == ValueType::STYLE_LENGTH &&
                              value.comprimento.unit == StyleUnit::PX));
      if (!hostSize) {
        order.push_back(key);
        values.emplace(key, value);
      }
    }
    bodyStyle = std::make_shared<StyleObject>(
        StyleObject::Kind::Style, std::move(order), std::move(values),
        bodyStyle->metadata());
  }
  Builder builder{result, {}, bodyStyle, 0, 0, {}, {}, false};
  std::vector<std::shared_ptr<UIElement>> source, clones;
  collect(spec.root, source);
  collect(doc.root, clones, doc.generatedBody ? doc.body.get() : nullptr);
  if (source.size() != clones.size())
    fail("mapeamento do documento inconsistente.");
  for (std::size_t i = 0; i < source.size(); ++i)
    builder.originals.emplace(clones[i].get(), source[i]);
  if (doc.generatedBody)
    builder.originals.emplace(doc.body.get(), spec.root);
  result.css = StyleWeb::base() + jls::universal::visualCss() + StyleWeb::registry(spec.registry);
  if (spec.sheet)
    result.css += StyleWeb::sheet(*spec.sheet);
  builder.utilityStyles = spec.utilityStyles;
  auto tree = builder.node(doc.body);
  result.css.insert(StyleWeb::base().size() + jls::universal::visualCss().size(), builder.utilities);
  if (previous && previous->url == result.url &&
      previous->nodes.size() == result.nodes.size() &&
      std::all_of(result.nodes.begin(), result.nodes.end(),
                  [&](const auto &binding) {
                    const auto found = previous->nodes.find(binding.first);
                    return found != previous->nodes.end() &&
                           found->second == binding.second;
                  }))
    result.token = previous->token;
  result.treeJson = scriptJson(tree);
  if (result.css.size() > 4 * 1024 * 1024 ||
      result.css.find('<') != std::string::npos)
    fail("folha CSS excede limite ou contem markup.");
  auto initial =
      object({{"token", text(result.token)},
              {"generatedBody", Value::fromBoolean(result.generatedBody)},
              {"tree", tree},
              {"css", text(result.css)}});
  std::string script = UIWeb::runtimeScript;
  const auto start = script.find("INITIAL_DOCUMENT");
  script.replace(start, 16, scriptJson(initial));
  result.html =
      "<!doctype html><html><head><meta charset=\"utf-8\"><meta "
      "name=\"viewport\" content=\"width=device-width,initial-scale=1\"><meta "
      "http-equiv=\"Content-Security-Policy\" content=\"default-src 'none'; "
      "script-src 'nonce-" +
      sessionToken +
      "'; style-src 'unsafe-inline'; img-src data:; font-src 'none'; "
      "connect-src 'none'; frame-src 'none'; object-src 'none'; base-uri "
      "'none'; form-action "
      "'none'\"><title>JLScript</title></head><body><script nonce=\"" +
      sessionToken + "\">" + script + "</script></body></html>";
  return result;
}
// Offline static distribution: serialize validated model, never include the privileged WebView bridge.
namespace {
std::string htmlEscape(const std::string& in) {
  std::string out;
  for(char c:in) {if(c=='&')out+="&amp;";else if(c=='<')out+="&lt;";else if(c=='>')out+="&gt;";else if(c=='\"')out+="&quot;";else if(c=='\'')out+="&#39;";else out+=c;}
  return out;
}
std::string staticNode(const Value& v, bool pretty=false, unsigned depth=0) {
  const auto& o=*v.objeto;
  auto tag=o.obter("tag").texto, type=o.obter("type").texto;
  if(!o.obter("events").lista->valores.empty())fail("exportacao estatica nao suporta callbacks JLScript: "+type);
  auto text=o.obter("text").texto;
  auto attrs=o.obter("attrs");
  std::string h="<"+tag+" data-jls-node=\""+htmlEscape(o.obter("key").texto)+"\" data-jls-tag=\""+htmlEscape(type)+"\"";
  auto style=o.obter("style").texto;
  if(!style.empty())h+=" style=\""+htmlEscape(style)+"\"";
  for(auto& k:attrs.objeto->ordem()) {
    auto value=attrs.objeto->obter(k);
    if(k=="style" || k=="data-jls-node" || k=="data-jls-tag" || (tag=="textarea" && k=="value"))continue;
    if(value.tipo==ValueType::BOOLEAN){if(value.booleano)h+=" "+k;}
    else h+=" "+k+"=\""+htmlEscape(value.toString())+"\"";
  }
  h+='>';
  if(tag=="textarea" && attrs.objeto->existe("value"))text=attrs.objeto->obter("value").toString();
  if(tag=="img"||tag=="input"||tag=="br"||tag=="hr"||tag=="wbr"||tag=="area"||tag=="col") {
    if(o.obter("choice").booleano)return "<label>"+h+htmlEscape(text)+"</label>";
    return h;
  }
  h+=htmlEscape(text);
  const auto& children=o.obter("children").lista->valores;
  // Only indent known block-only containers; mixed and inline text stay intact.
  const std::set<std::string> blocks={"body","main","section","article","header","footer","nav","aside","div","h1","h2","h3","h4","h5","h6","p","pre","ul","ol","li","blockquote"};
  bool multiline=pretty && text.empty() && !children.empty() && blocks.count(tag);
  for(const auto& child:children) if(!blocks.count(child.objeto->obter("tag").texto)) multiline=false;
  // Do not introduce whitespace inside text-bearing or inline-only containers.
  // A section containing headings and standalone links/icons can be formatted
  // only when its children are all block elements; preserve other layouts.
  for(const auto& child:children) {
    if(multiline) h+="\n"+std::string((depth+1)*4,' ');
    h+=staticNode(child,pretty,depth+1);
  }
  if(multiline) h+="\n"+std::string(depth*4,' ');
  return h+"</"+tag+">";
}
}
std::string UIWeb::staticHtml(const UIWindowSpec& spec) {
  auto doc=build(spec,randomToken());
  const auto tree=jsonParsear(doc.treeJson);
  return "<!doctype html><html><head><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width,initial-scale=1\"><meta http-equiv=\"Content-Security-Policy\" content=\"default-src 'none'; style-src 'unsafe-inline'; img-src data:; form-action 'none'; base-uri 'none'\"><title>"+htmlEscape(spec.title)+"</title><style>"+doc.css+"</style></head>"+staticNode(tree)+"</html>";
}
void UIWeb::writeDistribution(const UIWindowSpec& spec, const std::string& directory) {
  namespace fs=std::filesystem;
  const auto root=fs::u8path(directory);
  auto doc=build(spec,randomToken());
  auto body=staticNode(jsonParsear(doc.treeJson),distPretty,1); // Reject unsupported callbacks explicitly.
  fs::create_directories(root/"assets");
  auto write=[&](const fs::path& path,const std::string& data){
    std::ofstream out(root/path,std::ios::binary|std::ios::trunc);
    out.write(data.data(),static_cast<std::streamsize>(data.size()));out.close();
    if(!out)throw std::runtime_error("DIST: falha ao gravar "+path.u8string());
  };
  write("assets/style.css", DistFormat::css(doc.css,distPretty));
  auto json=[&](const std::string& raw){return JsonFormat::stringify(jsonParsear(raw),distPretty,4)+(distPretty?"\n":"");};
  write("app.json",json(doc.treeJson));
  write("manifest.json",json(R"({"format":"jls-web-static-v2","generator":"JLScript","entry":"index.html","tree":"app.json","stylesheet":"assets/style.css","callbacks":false,"runtime":{"kind":"static","wasm":false}})"));
  const std::string nl=distPretty?"\n":"", i=distPretty?"    ":"";
  write("index.html","<!doctype html>"+nl+"<html>"+nl+i+"<head>"+nl+i+i+"<meta charset=\"utf-8\">"+nl+i+i+"<meta name=\"generator\" content=\"JLScript\">"+nl+i+i+"<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"+nl+i+i+"<meta http-equiv=\"Content-Security-Policy\" content=\"default-src 'none'; style-src 'self' 'unsafe-inline'; img-src data:; form-action 'none'; base-uri 'none'\">"+nl+i+i+"<title>"+htmlEscape(spec.title)+"</title>"+nl+i+i+"<link rel=\"stylesheet\" href=\"assets/style.css\">"+nl+i+"</head>"+nl+i+body+nl+"</html>"+nl);
}
std::string UIWeb::updateScript(const Document &document) {
  return "window.__jlsUpdate({token:" + scriptJson(text(document.token)) +
         ",generatedBody:" + (document.generatedBody ? "true" : "false") +
         ",tree:" + document.treeJson +
         ",css:" + scriptJson(text(document.css)) + "});";
}
std::string UIWeb::previewScript(const UIPreviewSettings &settings) {
  return "window.__jlsPreview(" +
         object({{"defaultMargin", Value::fromBoolean(settings.defaultMargin)},
                 {"automaticBody", Value::fromBoolean(settings.automaticBody)},
                 {"bodyPadding", Value::fromNumber(settings.resetDefaults
                                                       ? 0
                                                       : settings.bodyPadding)},
                 {"showSafeArea", Value::fromBoolean(settings.showSafeArea)},
                 {"safeAreaTop", Value::fromNumber(settings.safeAreaTop)},
                 {"safeAreaRight", Value::fromNumber(settings.safeAreaRight)},
                 {"safeAreaBottom", Value::fromNumber(settings.safeAreaBottom)},
                 {"safeAreaLeft", Value::fromNumber(settings.safeAreaLeft)},
                 {"defaultBackground",
                  Value::fromBoolean(settings.defaultBackground)},
                 {"showGrid", Value::fromBoolean(settings.showGrid)}})
             .toJson() +
         ");";
}
std::optional<UIWeb::Event> UIWeb::parseMessage(const Document &document,
                                                const std::string &source,
                                                const std::string &json) {
  if (source != document.url || json.size() > 65536)
    return std::nullopt;
  try {
    const auto data = jsonParsear(json);
    if (data.tipo != ValueType::OBJECT || !data.objeto ||
        data.objeto->tamanho() != 8)
      return std::nullopt;
    for (const auto *key : {"kind", "token", "node", "event", "value",
                            "checked", "key", "keyCode"})
      if (!data.objeto->existe(key))
        return std::nullopt;
    auto field = [&](const char *key) { return data.objeto->obter(key); };
    for (const auto *key : {"kind", "token", "node", "event", "key"})
      if (field(key).tipo != ValueType::STRING)
        return std::nullopt;
    if (field("kind").texto != "event" ||
        field("token").texto != document.token)
      return std::nullopt;
    Event result;
    result.node = field("node").texto;
    result.type = field("event").texto;
    result.key = field("key").texto;
    const auto node = document.nodes.find(result.node);
    if (node == document.nodes.end() || result.key.size() > 128)
      return std::nullopt;
    const auto &tag = node->second->elementType;
    const bool sync = (result.type == "input" || result.type == "change") &&
                      (tag == "input" || tag == "textarea" || tag == "select" ||
                       tag == "checkbox" || tag == "radio" || tag == "switch");
    if (!node->second->events.count(result.type) && !sync)
      return std::nullopt;
    if (node->second->attributes.count("disabled") &&
        node->second->attributes.at("disabled").booleano)
      return std::nullopt;
    const auto checked = field("checked"), code = field("keyCode"),
               value = field("value");
    if (checked.tipo != ValueType::BOOLEAN || code.tipo != ValueType::NUMBER ||
        !std::isfinite(code.numero) || code.numero < 0 || code.numero > 65535 ||
        code.numero != std::floor(code.numero))
      return std::nullopt;
    result.checked = checked.booleano;
    result.keyCode = static_cast<int>(code.numero);
    const bool multiple = tag == "select" &&
                          node->second->attributes.count("multiple") &&
                          node->second->attributes.at("multiple").booleano;
    if (tag == "select" && ((multiple && value.tipo != ValueType::LISTA) ||
                            (!multiple && value.tipo != ValueType::STRING)))
      return std::nullopt;
    if (value.tipo == ValueType::STRING) {
      if (value.texto.size() > 8192)
        return std::nullopt;
      result.value = value.texto;
    } else if (value.tipo == ValueType::LISTA && value.lista &&
               node->second->elementType == "select" &&
               value.lista->valores.size() <= 256) {
      result.multiple = true;
      for (const auto &v : value.lista->valores) {
        if (v.tipo != ValueType::STRING || v.texto.size() > 8192)
          return std::nullopt;
        result.values.push_back(v.texto);
      }
    } else
      return std::nullopt;
    if (tag == "select") {
      std::set<std::string> options;
      const auto collectOptions =
          [&](const auto &self,
              const std::shared_ptr<UIElement> &item) -> void {
        if (item->elementType == "option")
          options.insert(item->attributes.count("value")
                             ? item->attributes.at("value").toString()
                             : item->text);
        for (const auto &child : item->children)
          self(self, child);
      };
      collectOptions(collectOptions, node->second);
      if (multiple) {
        for (const auto &selected : result.values)
          if (!options.count(selected))
            return std::nullopt;
      } else if (!options.count(result.value) &&
                 !(options.empty() && result.value.empty()))
        return std::nullopt;
    }
    return result;
  } catch (const std::exception &) {
    return std::nullopt;
  }
}
Value UIWeb::eventValue(const Document &document, const Event &event) {
  const auto element = document.nodes.at(event.node);
  Value value = text(event.value);
  if (event.multiple) {
    value = list();
    for (const auto &s : event.values)
      value.lista->adicionar(text(s));
  }
  if (element->elementType == "input" || element->elementType == "textarea")
    element->attributes["value"] = value;
  if (element->elementType == "checkbox" || element->elementType == "radio" ||
      element->elementType == "switch" ||
      (element->elementType == "input" && element->attributes.count("type") &&
       (element->attributes.at("type").texto == "checkbox" ||
        element->attributes.at("type").texto == "radio")))
    element->attributes["checked"] = Value::fromBoolean(event.checked);
  if (element->elementType == "select") {
    const auto visit = [&](const auto &self,
                           const std::shared_ptr<UIElement> &item) -> void {
      if (item->elementType == "option") {
        const auto option = item->attributes.count("value")
                                ? item->attributes.at("value").toString()
                                : item->text;
        item->attributes["selected"] = Value::fromBoolean(
            event.multiple ? std::find(event.values.begin(), event.values.end(),
                                       option) != event.values.end()
                           : option == event.value);
      }
      for (const auto &child : item->children)
        self(self, child);
    };
    visit(visit, element);
  }
  const auto radio = [](const UIElement &item) {
    return item.elementType == "radio" ||
           (item.elementType == "input" && item.attributes.count("type") &&
            item.attributes.at("type").texto == "radio");
  };
  if (radio(*element) && event.checked && element->attributes.count("name") &&
      !element->attributes.at("name").texto.empty()) {
    const auto form = [&](const UIElement *item) {
      while (item) {
        if (item->elementType == "form")
          return item;
        auto found = document.parents.find(item);
        item = found == document.parents.end() ? nullptr : found->second;
      }
      return static_cast<const UIElement *>(nullptr);
    };
    const auto owner = form(element.get());
    for (const auto &[key, other] : document.nodes) {
      (void)key;
      if (other != element && radio(*other) &&
          other->attributes.count("name") &&
          other->attributes.at("name").texto ==
              element->attributes.at("name").texto &&
          form(other.get()) == owner)
        other->attributes["checked"] = Value::fromBoolean(false);
    }
  }
  return object({{"type", text(event.type)},
                 {"tipo", text(event.type)},
                 {"id", text(element->attributes.count("id")
                                 ? element->attributes.at("id").texto
                                 : "")},
                 {"value", value},
                 {"valor", value},
                 {"checked", Value::fromBoolean(event.checked)},
                 {"marcado", Value::fromBoolean(event.checked)},
                 {"key", text(event.key)},
                 {"tecla", text(event.key)},
                 {"keyCode", Value::fromNumber(event.keyCode)}});
}
