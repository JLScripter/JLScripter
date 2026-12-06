#include "runtime/time/civil_time.hpp"
#include "runtime/time/time_runtime.hpp"
#include "runtime/core/list.hpp"
#include "runtime/core/object.hpp"
#include "std/json/json_format.hpp"
#include "std/json/json_parser.hpp"
#include "diagnostics/runtime_error.hpp"
#include "platform/external_process.hpp"
#include <chrono>
#include <thread>
#ifdef _WIN32
#include <windows.h>
#endif
#include <ctime>
#include <iostream>
#include <stdexcept>
#include <utility>

namespace {
void check(bool condition,const char* message) {
    if(!condition) throw std::runtime_error(message);
}
template<class Function>
void rejects(Function function,const char* expected) {
    try {function();}
    catch(const JLRuntimeError& error) {
        check(std::string(error.what()).find(expected)!=std::string::npos,"Wrong typed error");
        return;
    }
    throw std::runtime_error("Expected typed rejection");
}
std::int64_t localEpoch(int year,int month,int day,int hour,int minute,int second) {
    std::tm date{};
    date.tm_year=year-1900;date.tm_mon=month-1;date.tm_mday=day;
    date.tm_hour=hour;date.tm_min=minute;date.tm_sec=second;date.tm_isdst=-1;
    const auto epoch=std::mktime(&date);
    check(epoch!=static_cast<std::time_t>(-1),"Unable to create local clock fixture");
    return static_cast<std::int64_t>(epoch)*1000;
}
void clockTests() {
    const auto morning=localEpoch(2024,1,15,9,5,3)+7;
    check(jls::time::formatHour(morning)=="09h05min03s","Default hour zero padding");
    check(jls::time::formatHour(morning,"HH:mm:ss")=="09:05:03","Custom hour tokens");
    check(jls::time::formatHour(morning,"HH'h'mm'min'ss's'")=="09h05min03s","Quoted hour literals");
    check(jls::time::formatHour(morning,"HH''mm")=="09'05","Escaped quote literal");
    const auto midnight=localEpoch(2024,1,15,0,0,0);
    check(jls::time::formatHour(midnight)=="00h00min00s","Midnight format");
    const auto lastSecond=localEpoch(2024,12,31,23,59,59);
    const auto nextDay=lastSecond+1000;
    check(jls::time::formatHour(lastSecond)=="23h59min59s","Before year rollover");
    check(jls::time::formatHour(nextDay)=="00h00min00s","After year rollover");
    const auto pt=jls::time::civilDate(morning,false);
    const auto en=jls::time::civilDate(morning,true);
    for(const auto& field: {std::pair<const char*,const char*>{"ano","year"},{"mes","month"},{"dia","day"},{"hora","hour"},{"minuto","minute"},{"segundo","second"},{"milissegundo","millisecond"}}) {
        const auto p=pt.objeto->obter(field.first),e=en.objeto->obter(field.second);
        check(p.tipo==ValueType::NUMBER && e.tipo==ValueType::NUMBER,"Civil fields must stay numeric");
        check(p.numero==e.numero,"PT/EN civil fields differ");
    }
    check(pt.objeto->obter("hora").numero==9 && pt.objeto->obter("milissegundo").numero==7,"Clock fields incorrect");
    const auto january=jls::time::civilDate(nextDay,false);
    check(january.objeto->obter("ano").numero==2025 && january.objeto->obter("mes").numero==1 && january.objeto->obter("dia").numero==1,"Year/day rollover fields");
    for(const auto& pattern:{"","YYYY","HH'x","HH'h'mm'min'ss's"})
        rejects([&]{jls::time::formatHour(morning,pattern);},"TimeFormatError");
}
void jsonTests() {
    auto object=std::make_shared<Object>();
    auto list=std::make_shared<List>();
    const auto obj=Value::fromOwnedObject(object),array=Value::fromOwnedLista(list);
    object->definir("array",array);list->adicionar(obj);
    rejects([&]{JsonFormat::stringify(obj);},"CollectionCycleError");
    rejects([&]{JsonFormat::stringify(array,true,2,true);},"CollectionCycleError");
    list->limpar();object->limpar(); // Break the intentionally constructed ownership cycle.
    object->definir(std::string(1,static_cast<char>(0xff)),Value::null());
    rejects([&]{JsonFormat::stringify(obj);},"ObjectKeyError");
    object->limpar();object->definir("text",Value::fromString(std::string(1,static_cast<char>(0xff))));
    rejects([&]{JsonFormat::stringify(obj);},"ObjectTypeError");
    object->limpar();object->definir("null",Value::null());object->definir("array",array);
    check(JsonFormat::stringify(obj,false,2,true)=="{\"array\":[],\"null\":null}","Sorted nested empty/null JSON");
    rejects([&]{jsonParsear(std::string("\"a\nb\""));},"JSON invalido");
    rejects([&]{jsonParsear("\"\\uD800\"");},"JSON invalido");
    check(jsonParsear("\"\\uD83D\\uDE00\"").texto=="\xf0\x9f\x98\x80","Unicode surrogate pair");
}
void timerTests() {
    TimeRuntime::limparParadaSolicitada();
    TimeRuntime runtime;
    int first=0,second=0;
    std::shared_ptr<TimerHandle> cancelled;
    runtime.depois(0,[&]{++first;cancelled->cancelar();});
    cancelled=runtime.depois(0,[&]{++second;});
    runtime.esperar(0);
    check(first==1 && second==0 && !cancelled->ativo(),"Cancellation must suppress already-selected timer");
    runtime.depois(0,[&]{++first;runtime.esperar(2);});
    runtime.depois(0,[&]{++second;});
    runtime.esperar(5);
    check(first==2 && second==1,"Nested wait lost a selected callback");
    int calls=0,depth=0,maxDepth=0;
    std::shared_ptr<TimerHandle> interval;
    interval=runtime.cada(1,[&]{
        ++depth;if(depth>maxDepth)maxDepth=depth;
        ++calls;runtime.esperar(3);
        if(calls==3) interval->cancelar();
        --depth;
    });
    runtime.aguardarTimers();
    check(calls==3 && maxDepth==1 && !interval->ativo(),"Interval callback recursively reentered itself");
    runtime.depois(0,[]{throw std::runtime_error("callback failure");});
    const auto pending=runtime.depois(0,[&]{++second;});
    bool failed=false;
    try {runtime.esperar(0);} catch(const std::runtime_error& error){failed=std::string(error.what())=="callback failure";}
    check(failed && !pending->ativo() && second==1 && !runtime.temTimersAtivos(),"Callback failure must cancel remaining timers");
    runtime.depois(100,[&]{++second;});
    TimeRuntime::solicitarParada();runtime.esperar(0);
    check(!runtime.temTimersAtivos() && second==1,"Cooperative stop left active timers");
    TimeRuntime::limparParadaSolicitada();
}
void processTests(const std::string& program) {
    // First process creation initializes persistent platform/runtime resources.
    // Measure repeated operations after warming that path, not before first use.
    check(ExternalProcess::executar(program,{"--child-io"},2000).exitCode==7,"Process warmup failed");
#ifdef _WIN32
    DWORD before=0,after=0;
    check(GetProcessHandleCount(GetCurrentProcess(),&before)!=0,"Unable to count process handles");
#endif
    for(int i=0;i<12;++i) {
        const auto result=ExternalProcess::executar(program,{"--child-io"},2000);
        check(result.iniciado && result.exitCode==7,"Child exit code not preserved");
        check(result.stdoutText=="OUT" && result.stderrText=="ERR","Separate output capture failed");
    }
    const auto expired=ExternalProcess::executar(program,{"--child-sleep"},50);
    check(expired.iniciado && expired.timedOut && expired.exitCode==124,"Child timeout failed");
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::milliseconds(50);
    const auto cancelled=ExternalProcess::executar(program,{"--child-sleep"},2000,[&]{return std::chrono::steady_clock::now()>=deadline;});
    check(cancelled.iniciado && cancelled.cancelled && !cancelled.timedOut && cancelled.exitCode==130,"Controlled process cancellation failed");
#ifdef _WIN32
    check(GetProcessHandleCount(GetCurrentProcess(),&after)!=0,"Unable to count remaining handles");
    std::cout<<"Process handles after warmup: "<<before<<" -> "<<after<<'\n';
    check(after<=before,"Repeated capture/timeout/cancellation leaked handles");
#endif
}
}
int main(int argc,char** argv) {
    if(argc==2 && std::string(argv[1])=="--child-io") {std::cout<<"OUT";std::cerr<<"ERR";return 7;}
    if(argc==2 && std::string(argv[1])=="--child-sleep") {std::this_thread::sleep_for(std::chrono::seconds(3));return 0;}
    try {clockTests();jsonTests();timerTests();processTests(argv[0]);std::cout<<"libraries 3/4 deterministic tests passed\n";return 0;}
    catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
