#include "runtime/core/object.hpp"
#include "std/json/json_parser.hpp"
#include "std/style/style_module.hpp"
#include "std/ui/ui_webview_win32.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <stdexcept>
#include <thread>

namespace {
using Node = std::shared_ptr<UIElement>;
Value str(const char *text) { return Value::fromString(text); }
Node node(const char *type, const char *content = "",
          std::unordered_map<std::string, Value> attrs = {},
          std::vector<Node> children = {}) {
  return std::make_shared<UIElement>(type, content, std::move(attrs),
                                     std::move(children));
}
auto style(std::initializer_list<std::pair<std::string, Value>> properties) {
  Object object;
  for (const auto &property : properties)
    object.definir(property.first, property.second);
  return StyleModule::criarEstilo(&object);
}
void require(bool condition, const std::string &message) {
  if (!condition)
    throw std::runtime_error(message);
}
double number(const Value &value, const char *key) {
  return value.objeto->obter(key).numero;
}
std::string string(const Value &value, const char *key) {
  return value.objeto->obter(key).texto;
}
struct ImageFixture {
  std::filesystem::path folder, path;
  ImageFixture() {
    folder = std::filesystem::temp_directory_path() /
             ("jls-ui-web-image-" +
              std::to_string(
                  std::chrono::steady_clock::now().time_since_epoch().count()));
    require(std::filesystem::create_directory(folder),
            "Cannot create isolated image fixture");
    path = folder / "local.bmp";
    unsigned char bytes[58] = {'B', 'M', 58, 0, 0, 0, 0, 0, 0, 0, 54, 0, 0,
                               0,   40,  0,  0, 0, 1, 0, 0, 0, 1, 0,  0, 0,
                               1,   0,   24, 0, 0, 0, 0, 0, 4, 0, 0,  0};
    bytes[54] = 0;
    bytes[55] = 255;
    bytes[56] = 0;
    std::ofstream output(path, std::ios::binary);
    output.write(reinterpret_cast<const char *>(bytes), sizeof(bytes));
    output.close();
    require(bool(output), "Cannot write real image fixture");
  }
  ~ImageFixture() {
    std::error_code error;
    std::filesystem::remove(path, error);
    std::filesystem::remove(folder, error);
  }
};
} // namespace

int main(int argc, char **argv) {
  try {
    std::string reason;
    require(UIWeb::webViewAvailable(reason), reason);
    ImageFixture image;
    UIWindowSpec spec;
    spec.title = "JLScript WebView V3 Real Test";
    spec.development = false;
    spec.backend = UIBackend::Web;
    spec.viewportWidth = 800;
    spec.viewportHeight = 600;
    auto input = node("input", "",
                      {{"id", str("name")}, {"placeholder", str("Seu nome")}});
    auto title = node("h1", "Olá UI V3",
                      {{"id", str("title")}, {"class", str("title")}});
    auto button = node("button", "Continuar",
                       {{"id", str("action")},
                        {"class", str("action")},
                        {"type", str("button")}});
    auto picture =
        node("img", "",
             {{"id", str("photo")},
              {"src", Value::fromString(image.path.u8string())},
              {"alt", str("Imagem local")},
              {"width", Value::fromStyleLength(48, StyleUnit::PX)},
              {"height", Value::fromStyleLength(48, StyleUnit::PX)}});
    auto cards = node("div", "", {{"class", str("cards")}},
                      {node("card", "A", {{"class", str("cardItem")}}),
                       node("card", "B", {{"class", str("cardItem")}}),
                       node("card", "C", {{"class", str("cardItem")}})});
    auto form = node("form", "", {{"id", str("form")}},
                     {title, input, button, picture, cards});
    spec.root = node("root", "", {},
                     {node("main", "", {{"class", str("container")}}, {form})});
    Object mobile;
    mobile.definir("colunas", str("1fr"));
    Object responsive;
    responsive.definir("mobile", Value::fromObject(&mobile));
    spec.sheet = std::make_shared<StyleSheet>(std::vector<StyleSheet::Rule>{
        {StyleSheet::Selector::Element,
         "body",
         style({{"fundo", str("#101018")},
                {"cor", str("#f5f5fa")},
                {"fonte", str("Segoe UI, sans-serif")}}),
         {}},
        {StyleSheet::Selector::Class,
         "cardItem",
         style({{"fundo", str("#262736")}}),
         {}},
        {StyleSheet::Selector::Element,
         "card",
         style(
             {{"fundo", str("#303050")}, {"borda", str("1px solid #46485c")}}),
         {}},
        {StyleSheet::Selector::Class,
         "container",
         style({{"largura", str("90%")},
                {"maxLargura", Value::fromStyleLength(1200, StyleUnit::PX)},
                {"margem", str("auto")},
                {"padding", Value::fromStyleLength(20, StyleUnit::PX)},
                {"boxSizing", str("border-box")}}),
         {}},
        {StyleSheet::Selector::Class,
         "cards",
         style({{"layout", str("grid")},
                {"colunas", str("repeat(3,1fr)")},
                {"gap", Value::fromStyleLength(16, StyleUnit::PX)},
                {"responsivo", Value::fromObject(&responsive)}}),
         {}},
        {StyleSheet::Selector::Class,
         "title",
         style({{"cor", str("#bd93f9")},
                {"tamanhoFonte", Value::fromStyleLength(32, StyleUnit::PX)}}),
         {}},
        {StyleSheet::Selector::Class,
         "action",
         style({{"fundo", str("#bd93f9")},
                {"raio", Value::fromStyleLength(12, StyleUnit::PX)},
                {"sombra", str("0px 4px 12px #0003")},
                {"transicao", str("background 0.2s ease")}}),
         {}}});
    auto probe = std::make_shared<UIWeb::RendererProbe>();
    if (argc > 1)
      probe->screenshotPath = argv[1];
    const auto owner = std::this_thread::get_id();
    std::map<std::string, int> events;
    bool ownerCorrect = true, done = false;
    int clicks = 0;
    std::string failure;
    auto renderer = UIWeb::createWebViewRenderer(probe);
    for (const auto *type : {"input", "change", "focus", "blur", "keydown",
                             "keyup", "mouseenter", "mouseleave"})
      input->events[type] = [&, type](const Value &event) {
        ownerCorrect &= std::this_thread::get_id() == owner;
        ++events[type];
        require(event.objeto->obter("id").texto == "name",
                "Wrong event element");
      };
    form->events["submit"] = [&](const Value &) {
      ownerCorrect &= std::this_thread::get_id() == owner;
      ++events["submit"];
    };
    button->events["click"] = [&](const Value &) {
      ownerCorrect &= std::this_thread::get_id() == owner;
      ++events["click"];
      ++clicks;
      title->text = "UPDATED_" + std::to_string(clicks);
      renderer->update(spec);
      if (clicks == 1)
        throw std::runtime_error("EXPECTED_CALLBACK_ERROR_KEEP_WINDOW_OPEN");
    };
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(25);
    spec.service = [&] {
      if (std::chrono::steady_clock::now() > deadline) {
        failure = "WebView probe deadline";
        renderer->close();
      }
    };
    const std::string desktop =
        R"JS((()=>{const main=document.querySelector('main').getBoundingClientRect(),cards=[...document.querySelector('.cards').children].map(n=>n.getBoundingClientRect()),img=document.getElementById('photo'),rect=img.getBoundingClientRect();return {stage:0,cardBackground:getComputedStyle(document.querySelector('.cards').firstElementChild).backgroundColor,background:getComputedStyle(document.body).backgroundColor,width:innerWidth,height:innerHeight,color:getComputedStyle(document.getElementById('title')).color,font:getComputedStyle(document.getElementById('title')).fontSize,radius:getComputedStyle(document.getElementById('action')).borderRadius,columns:getComputedStyle(document.querySelector('.cards')).gridTemplateColumns,heading:document.getElementById('title').textContent,margin:getComputedStyle(document.body).marginLeft,left:main.left,mainWidth:main.width,cardWidth:cards[0].width,cardWidth2:cards[1].width,gap:cards[1].left-cards[0].right,natural:img.naturalWidth,imgWidth:rect.width,imgHeight:rect.height};})())JS";
    const std::string inspect =
        R"JS((()=>({stage:2,title:document.getElementById('title').textContent,value:document.getElementById('name').value,caret:document.getElementById('name').selectionStart}))())JS";
    const std::string mobileProbe =
        R"JS((()=>{const main=document.querySelector('main').getBoundingClientRect(),cards=[...document.querySelector('.cards').children].map(n=>n.getBoundingClientRect());return {stage:4,width:innerWidth,height:innerHeight,columns:getComputedStyle(document.querySelector('.cards')).gridTemplateColumns,left:main.left,mainWidth:main.width,firstLeft:cards[0].left,secondLeft:cards[1].left,verticalGap:cards[1].top-cards[0].bottom,value:document.getElementById('name').value};})())JS";
    probe->script = desktop;
    probe->receive = [&](const std::string &result, const auto &execute) {
      try {
        const auto data = jsonParsear(result);
        require(data.tipo == ValueType::OBJECT,
                "Probe result is not object: " + result);
        const auto stage = number(data, "stage");
        if (stage == 0) {
          if (number(data, "natural") == 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            execute(desktop);
            return;
          }
          require(std::abs(number(data, "width") - 800) <= 1 &&
                      std::abs(number(data, "height") - 600) <= 1,
                  "Wrong desktop CSS viewport");
          require(string(data, "color") == "rgb(189, 147, 249)",
                  "CSS color not applied");
          require(string(data, "font") == "32px" &&
                      string(data, "radius") == "12px",
                  "CSS typography/radius not applied");
          require(string(data, "heading") == "Olá UI V3",
                  "Unicode text corrupted");
          require(string(data, "margin") == "8px",
                  "Browser default body margin missing");
          require(string(data, "background") == "rgb(16, 16, 24)",
                  "Preview defaults overrode the program's body CSS");
          require(string(data, "cardBackground") == "rgb(38, 39, 54)",
                  "Custom type selector incorrectly outranked a class");
          const auto columns = string(data, "columns");
          require(std::count(columns.begin(), columns.end(), ' ') == 2,
                  "Grid does not have three desktop columns");
          require(std::abs(number(data, "cardWidth") -
                           number(data, "cardWidth2")) < 1 &&
                      std::abs(number(data, "gap") - 16) < 1,
                  "Actual CSS Grid card sizes/gap are wrong");
          require(std::abs(number(data, "left") -
                           (800 - number(data, "mainWidth")) / 2) < 2,
                  "Container is not centered");
          require(number(data, "natural") == 1 &&
                      std::abs(number(data, "imgWidth") - 48) < 1 &&
                      std::abs(number(data, "imgHeight") - 48) < 1,
                  "Real local image decode/dimensions failed");
          execute(
              R"JS((()=>{const n=document.getElementById('name');n.focus();n.value='Lucas';n.setSelectionRange(2,2);n.dispatchEvent(new Event('input',{bubbles:true}));n.dispatchEvent(new Event('change',{bubbles:true}));n.dispatchEvent(new KeyboardEvent('keydown',{key:'A',keyCode:65,bubbles:true}));n.dispatchEvent(new KeyboardEvent('keyup',{key:'A',keyCode:65,bubbles:true}));n.dispatchEvent(new MouseEvent('mouseenter'));n.dispatchEvent(new MouseEvent('mouseleave'));n.blur();document.getElementById('form').dispatchEvent(new Event('submit',{bubbles:true,cancelable:true}));document.getElementById('action').click();return {stage:1};})())JS");
        } else if (stage == 1)
          execute(inspect);
        else if (stage == 2) {
          if (clicks < 1 || string(data, "title") != "UPDATED_1") {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            execute(inspect);
            return;
          }
          require(
              ownerCorrect && events.size() == 10,
              "Ten DOM events did not execute on the owner thread: owner=" +
                  std::to_string(ownerCorrect) + " events=" + [&] {
                    std::string names;
                    for (const auto &e : events)
                      names += e.first + ":" + std::to_string(e.second) + ",";
                    return names;
                  }());
          require(input->attributes.at("value").texto == "Lucas",
                  "Input state not synchronized");
          require(number(data, "caret") == 2,
                  "Unrelated state update reset input caret");
          execute("document.getElementById('action').click();({stage:3})");
        } else if (stage == 3) {
          if (clicks < 2) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            execute("({stage:3})");
            return;
          }
          require(clicks == 2,
                  "Callback exception closed or duplicated dispatch");
          spec.viewportWidth = 390;
          spec.viewportHeight = 844;
          spec.device = UIDevice::Mobile;
          spec.orientation = UIOrientation::Portrait;
          renderer->update(spec);
          execute(mobileProbe);
        } else if (stage == 4) {
          if (std::abs(number(data, "width") - 390) > 1 ||
              std::abs(number(data, "height") - 844) > 1) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            execute(mobileProbe);
            return;
          }
          const auto columns = string(data, "columns");
          require(std::count(columns.begin(), columns.end(), ' ') == 0,
                  "Mobile media query did not produce one column");
          require(std::abs(number(data, "firstLeft") -
                           number(data, "secondLeft")) < 1 &&
                      std::abs(number(data, "verticalGap") - 16) < 1,
                  "Cards do not stack with the requested gap");
          require(std::abs(number(data, "left") -
                           (390 - number(data, "mainWidth")) / 2) < 2,
                  "Mobile viewport content is not centered");
          require(string(data, "value") == "Lucas",
                  "Responsive update lost input state");
          execute(
              "document.getElementById('name').value='UNSYNCED';({stage:5})");
        } else if (stage == 5) {
          spec.root =
              node("root", "", {},
                   {node("main", "", {},
                         {node("form", "", {},
                               {node("h1", "REPLACED_TREE",
                                     {{"id", str("replacement-title")}}),
                                node("input", "",
                                     {{"id", str("fresh")},
                                      {"value", str("Lucas")}})})})});
          renderer->update(spec);
          execute("({stage:6,value:document.getElementById('fresh')?.value || '"
                  "MISSING',oldGone:!document.getElementById('name')})");
        } else if (stage == 6) {
          if (string(data, "value") == "MISSING") {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            execute(
                "({stage:6,value:document.getElementById('fresh')?.value || '"
                "MISSING',oldGone:!document.getElementById('name')})");
            return;
          }
          require(string(data, "value") == "Lucas" &&
                      data.objeto->obter("oldGone").booleano,
                  "Replacing tree leaked old DOM input state");
          done = true;
          renderer->close();
        } else
          throw std::runtime_error("Unexpected probe stage");
      } catch (const std::exception &error) {
        failure = error.what();
        renderer->close();
      }
    };
    renderer->open(spec);
    require(failure.empty(), failure);
    require(done, "Probe did not finish");
    if (!probe->screenshotPath.empty())
      require(std::filesystem::exists(
                  std::filesystem::u8path(probe->screenshotPath)),
              "Real WebView screenshot missing");

    // A fresh sequential window must not inherit DOM state, styles or
    // callbacks.
    UIWindowSpec second;
    second.title = "JLScript WebView V3 Sequential Test";
    second.development = false;
    second.backend = UIBackend::Web;
    second.viewportWidth = 480;
    second.viewportHeight = 320;
    second.root =
        node("root", "", {},
             {node("h1", "Segunda janela",
                   {{"id", str("second")}, {"class", str("title")}})});
    auto secondProbe = std::make_shared<UIWeb::RendererProbe>();
    auto secondRenderer = UIWeb::createWebViewRenderer(secondProbe);
    bool secondDone = false;
    const auto secondDeadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(15);
    second.service = [&] {
      if (std::chrono::steady_clock::now() > secondDeadline) {
        failure = "Sequential window deadline";
        secondRenderer->close();
      }
    };
    secondProbe->script =
        R"JS((()=>({text:document.getElementById('second').textContent,color:getComputedStyle(document.getElementById('second')).color,width:innerWidth}))())JS";
    secondProbe->receive = [&](const std::string &result, const auto &) {
      try {
        const auto data = jsonParsear(result);
        require(string(data, "text") == "Segunda janela" &&
                    string(data, "color") == "rgb(0, 0, 0)",
                "Style or DOM leaked between windows");
        require(std::abs(number(data, "width") - 480) <= 1,
                "Second window viewport wrong");
        secondDone = true;
      } catch (const std::exception &error) {
        failure = error.what();
      }
      secondRenderer->close();
    };
    secondRenderer->open(second);
    require(failure.empty(), failure);
    require(secondDone && clicks == 2,
            "Sequential lifecycle retained old callbacks");
    std::cout
        << "WEBVIEW_REAL_PASS: real CSS Grid geometry, local image, 390x844 "
           "responsiveness, ten events, owner thread, state, callback "
           "exception, sequential window isolation and clean close.\n";
    return 0;
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
