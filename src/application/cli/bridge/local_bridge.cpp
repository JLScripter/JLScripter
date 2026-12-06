#include "application/cli/bridge/local_bridge.hpp"
#include "application/cli/bridge/bridge_transport.hpp"
#include "application/cli/system/permission_broker.hpp"
#include "application/cli/console_win32.hpp"
#include "runtime/time/time_runtime.hpp"
#include "network/http/server/http_server.hpp"
#include "jls_version.hpp"
#include <atomic>
#include <iostream>
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <deque>
#include <mutex>
#include <thread>
#include <cctype>
#ifdef _WIN32
#include <windows.h>
#endif

namespace jls::bridge
{
    struct LocalBridge::State
    {
        mutable std::mutex mutex;
        std::condition_variable wake;
        std::thread worker;
        std::atomic<bool> stopping{false}, idle{false}, executing{false}, cancelInput{false};
        BridgeStatus status;
        std::deque<Message> requests;
        std::deque<std::string> output;
        void send(std::string frame)
        {
            std::lock_guard<std::mutex> lock(mutex);
            if (output.size() < 64 && frame.size() < BridgeProtocol::maximumFrame)
                output.push_back(std::move(frame));
            wake.notify_all();
        }
    };
    LocalBridge::LocalBridge() : state(std::make_unique<State>()) {}
    LocalBridge::~LocalBridge()
    {
        state->stopping = true;
        state->wake.notify_all();
        if (state->worker.joinable())
            state->worker.join();
    }
    void LocalBridge::start(bool enabled)
    {
        if (!enabled || state->worker.joinable())
            return;
        const char *pipeEnv = std::getenv("JLS_BRIDGE_PIPE");
        const char *secretEnv = std::getenv("JLS_BRIDGE_TOKEN");
        const char *ownerEnv = std::getenv("JLS_BRIDGE_OWNER_PID");
        if (!pipeEnv || !secretEnv || !ownerEnv)
            return;
        const std::string pipe = pipeEnv, secret = secretEnv, owner = ownerEnv;
#ifdef _WIN32
        // Do not leak the capability token to subprocesses launched by JLScript.
        SetEnvironmentVariableW(L"JLS_BRIDGE_TOKEN", nullptr);
        _putenv_s("JLS_BRIDGE_TOKEN", "");
#else
        unsetenv("JLS_BRIDGE_TOKEN");
#endif
        if (secret.size() != 64 || owner.empty() || owner.size() > 10 ||
            !std::all_of(owner.begin(), owner.end(), [](unsigned char c)
                         { return std::isdigit(c) != 0; }))
            return;
        const auto serverPid = std::strtoul(owner.c_str(), nullptr, 10);
        state->worker = std::thread([this, pipe, secret, serverPid]
                                    {
        try {
        auto transport=BridgeTransport::connectLocalPipe(pipe,serverPid);
        if(!transport)return;
        const auto quote=BridgeProtocol::quote;
        const std::string session=std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
        if(!transport->write("{\"protocolVersion\":1,\"type\":\"hello\",\"runtimeVersion\":\"" JLS_VERSION "\",\"sessionId\":"+quote(session)+",\"token\":"+quote(secret)+",\"capabilities\":[\"runFile\",\"stop\",\"status\"]}\n"))return;
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
        std::string pending;bool authenticated=false;
        while(!state->stopping) {
            std::string data;
            if(!transport->read(data))break;
            pending+=data;if(pending.size()>BridgeProtocol::maximumFrame)break;
            std::size_t end=0;
            while((end=pending.find('\n'))!=std::string::npos) {
                const auto frame=pending.substr(0,end);pending.erase(0,end+1);
                Message message;
                try {message=BridgeProtocol::decode(frame);}catch(const std::exception&){state->stopping=true;break;}
                if(!authenticated) {
                    if(message.type!="hello" || !message.trusted || !BridgeProtocol::sameSecret(message.token,secret) || message.workspace.empty()) {state->stopping=true;break;}
                    const auto workspace=std::filesystem::u8path(message.workspace);
                    std::error_code error;
                    if(!workspace.is_absolute() || !std::filesystem::is_directory(workspace,error)) {state->stopping=true;break;}
                    {std::lock_guard<std::mutex> lock(state->mutex);state->status={true,workspace,session};}
                    authenticated=true;
                    state->send("{\"protocolVersion\":1,\"type\":\"event\",\"event\":\"connected\"}");
                    state->send(std::string("{\"protocolVersion\":1,\"type\":\"event\",\"event\":\"ready\",\"ready\":")+(state->idle?"true":"false")+"}");
                }else if(message.type!="request") {state->stopping=true;break;}
                else if(message.operation=="status") {
                    state->send("{\"protocolVersion\":1,\"type\":\"response\",\"id\":"+quote(message.id)+",\"ok\":true,\"executing\":"+(state->executing?"true":"false")+"}");
                }else if(message.operation=="stop") {
                    if(!message.explicitAction)reply(message,1,"Acao explicita obrigatoria.");
                    else {state->cancelInput=true;TimeRuntime::solicitarParada();HttpServer::solicitarParada();reply(message,0);}
                }else {
                    std::string error;
                    if(!validateRun(message,error))reply(message,1,error);
                    else if(!state->idle || state->executing)reply(message,1,"JLShell ocupado. Conclua ou cancele a entrada atual.");
                    else {
                        bool queued=false;
                        {std::lock_guard<std::mutex> lock(state->mutex);if(state->requests.empty()){state->requests.push_back(message);queued=true;}}
                        if(!queued)reply(message,1,"Ja existe uma execucao pendente.");
                    }
                }
            }
            if(!authenticated && std::chrono::steady_clock::now()>deadline)break;
                    // Cancel only the pending console read of this process, never a
                    // process or another terminal. Retry until execution observes stop:
                    // an input read may begin just after the stop request arrives.
#ifdef _WIN32
            {
                std::lock_guard<std::mutex> executionLock(state->mutex);
                if(state->cancelInput && state->executing) {
                ConsoleWin32::interromperEntrada();
                }
            }
#endif
            std::deque<std::string> output;
            {std::lock_guard<std::mutex> lock(state->mutex);output.swap(state->output);}
            bool sent=true;for(const auto& frame:output)if(!transport->write(frame+"\n")){sent=false;break;}
            if(!sent)break;
            std::unique_lock<std::mutex> lock(state->mutex);
            state->wake.wait_for(lock,std::chrono::milliseconds(20),[this]{return state->stopping || !state->output.empty();});
        }
        transport->close();
        std::lock_guard<std::mutex> lock(state->mutex);state->status.connected=false;state->requests.clear();
        } catch(const std::exception&) {
            std::lock_guard<std::mutex> lock(state->mutex);
            state->status.connected=false;state->requests.clear();state->stopping=true;
        } });
    }
    BridgeStatus LocalBridge::status() const
    {
        std::lock_guard<std::mutex> lock(state->mutex);
        return state->status;
    }
    void LocalBridge::setIdle(bool idle)
    {
        const bool previous = state->idle.exchange(idle);
        if (previous != idle && status().connected)
            state->send(std::string("{\"protocolVersion\":1,\"type\":\"event\",\"event\":\"ready\",\"ready\":") + (idle ? "true" : "false") + "}");
    }
    void LocalBridge::setExecuting(bool running)
    {
        {
            std::lock_guard<std::mutex> lock(state->mutex);
            if (running)
                state->cancelInput = false;
            state->executing = running;
        }
        setIdle(false);
        if (status().connected)
            state->send(std::string("{\"protocolVersion\":1,\"type\":\"event\",\"event\":\"state\",\"executing\":") + (running ? "true" : "false") + "}");
    }
    void LocalBridge::clearScreen()
    {
        if (status().connected)
            state->send("{\"protocolVersion\":1,\"type\":\"event\",\"event\":\"clearScreen\"}");
    }
    bool LocalBridge::take(Message &request, bool idle)
    {
        setIdle(idle);
        std::lock_guard<std::mutex> lock(state->mutex);
        if (state->requests.empty())
            return false;
        request = state->requests.front();
        state->requests.pop_front();
        return true;
    }
    void LocalBridge::reply(const Message &request, int exitCode, const std::string &error)
    {
        state->send("{\"protocolVersion\":1,\"type\":\"response\",\"id\":" + BridgeProtocol::quote(request.id) + ",\"ok\":" + (exitCode == 0 ? "true" : "false") + ",\"exitCode\":" + std::to_string(exitCode) + ",\"error\":" + BridgeProtocol::quote(error) + "}");
    }
    bool LocalBridge::validateRun(const Message &request, std::string &error) const
    {
        const auto current = status();
        if (!current.connected || request.operation != "runFile" || !request.explicitAction)
        {
            error = "Acao local nao autorizada.";
            return false;
        }
        if (request.path.empty() || request.path.find_first_of("\r\n\033") != std::string::npos)
        {
            error = "Caminho invalido.";
            return false;
        }
        const auto path = std::filesystem::u8path(request.path);
        std::error_code code;
        const bool within = system::PermissionBroker::within(path, current.workspace);
        const system::RequestContext context{system::Origin::ExtensionRequest, true, true, within};
        if (!path.is_absolute() || path.extension() != ".jls" ||
            system::PermissionBroker::authorize(context, system::Capability::ExecuteProcess) != system::Decision::Allow ||
            !std::filesystem::is_regular_file(path, code))
        {
            error = "O arquivo .jls deve existir dentro do workspace confiavel.";
            return false;
        }
        return true;
    }
}
